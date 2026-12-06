#!/usr/bin/env python3
"""Real QEMU/OVMF execution from the single signed pool, diagnostic child only."""
import argparse
import json
import os
import re
import time
from pathlib import Path
import shutil
import subprocess
import tempfile

import make_disk
from build_installed_boot import build
from install_stylefs import ROOT, helper, run_image, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public
from test import firmware_path
from test_desktop_v0 import Desktop
from test_installed_stylefs_guest import (wait, complete_serial_lines, require, stats, fnv,
                                         capture_pool_progress, durable_phases)
from test_users_guest_132 import (guest, fresh, initial_welcome, welcome_ordinal, view,
                                  keys, session, SESSION, private_file, open_idle_explorer)
from test_installed_pool_130 import provision_pool, invoke, disk_digest
from test_installed_generation import span_digest


def child(out, build_number):
    source = out / f"child-{build_number}.c"
    source.write_text('#include "exit_boot.h"\n#include "pool_context_capture_130.h"\n#include <styleos/arch.h>\n'
                      'EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){'
                      'struct boot_info info={0};arch_console_init();'
                      'struct efi_guid g={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};'
                      'void *p=0;'
                      'if(table->boot_services->handle_protocol(image,&g,&p)!=EFI_SUCCESS||'
                      '!pg130_capture(table,p))return EFI_DEVICE_ERROR;'
                      'EFI_STATUS r=styleos_exit_boot_services(table->boot_services,image,&info);'
                      'if(r!=EFI_SUCCESS)return r;'
                      'const struct pg130_boot_context *c=installed_pool_boot_context();'
                      f'if(!c||c->build!={build_number})arch_halt();'
                      f'arch_puts("STYLEOS POOL CONTEXT EBS {build_number}\\n");'
                      f'arch_puts("STYLEOS POOL CHILD EBS {build_number}\\n");arch_halt();}}\n')
    objects = []
    for src in (source, ROOT/"arch/x86_64/serial.c", ROOT/"boot/x86_64/exit_boot.c", ROOT/"boot/x86_64/pool_context_capture_130.c", ROOT/"kernel/runtime.c"):
        obj = out/f"{build_number}-{src.stem}.obj"
        subprocess.run(["clang","--target=x86_64-pc-win32-coff","-ffreestanding","-fno-builtin",
                        "-fno-stack-protector","-mno-red-zone","-mno-sse","-Wall","-Wextra","-Werror",
                        "-I",ROOT/"include","-I",ROOT/"boot/x86_64","-c",src,"-o",obj],check=True)
        objects.append(obj)
    efi = out/f"child-{build_number}.efi"
    subprocess.run(["lld-link","/subsystem:efi_application","/entry:efi_main","/machine:x64",
                    "/nodefaultlib","/out:"+str(efi),*objects],check=True)
    return efi


def boot(out, disk, marker, *, expected=None, recovered=False):
    out.mkdir()
    code, var = firmware_path("OVMF_CODE","OVMF_CODE"), firmware_path("OVMF_VARS","OVMF_VARS")
    require(code and var,"OVMF required")
    nvram = out/"vars.fd"
    shutil.copyfile(var,nvram)
    uart = out/"serial.log"
    command = ["qemu-system-x86_64","-machine","q35","-accel","tcg,thread=single",
               "-smp","1","-m","128M","-display","none","-net","none","-vga","std",
               "-serial",f"file:{uart}","-monitor","none","-qmp","stdio","-no-reboot","-S",
               "-drive",f"if=pflash,format=raw,readonly=on,file={code}",
               "-drive",f"if=pflash,format=raw,file={nvram}",
               "-device","piix3-ide,id=styleos-ide,bus=pcie.0,addr=0x5",
               "-blockdev",json.dumps({"driver":"file","filename":str(disk),"node-name":"install-file"}),
               "-blockdev",json.dumps({"driver":"raw","file":"install-file","node-name":"install-raw"}),
               "-device","ide-hd,id=installed,bus=styleos-ide.1,unit=0,drive=install-raw,bootindex=1"]
    (out/"command.json").write_text(json.dumps(command,indent=2))
    with (out/"qemu.log").open("wb") as log, subprocess.Popen(command,stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,stderr=log) as proc:
        d=Desktop(proc,uart,out)
        try:
            require("QMP" in d.receive(),"QMP handshake")
            d.call("qmp_capabilities")
            d.call("cont")
            wait(d,marker,seconds=110)
            d.call("stop")
            lines=complete_serial_lines(uart.read_bytes())
            require(b"STYLEOS POOL LOADER" in lines,"wrong loader")
            if expected is not None:
                number=str(expected).encode()
                receipts=[b"STYLEOS POOL LOADER"]
                if recovered: receipts.append(b"STYLEOS POOL RECOVERED "+number)
                else: require(not any(l.startswith(b"STYLEOS POOL RECOVERED ") for l in lines),
                              "unexpected recovery write path")
                receipts.extend([b"STYLEOS POOL VERIFIED "+number,b"STYLEOS POOL START "+number,
                                 b"STYLEOS POOL CONTEXT EBS "+number,b"STYLEOS POOL CHILD EBS "+number])
                pos=-1
                for receipt in receipts:
                    pos=lines.index(receipt,pos+1)
                require(sum(l.startswith(b"STYLEOS POOL CHILD EBS ") for l in lines)==1,"wrong child")
            else:
                require(not any(l.startswith((b"STYLEOS POOL START ",b"STYLEOS POOL CHILD EBS "))
                                for l in lines),"refused child executed")
        finally:
            try: d.call("quit")
            except (RuntimeError,BrokenPipeError): pass
            try: proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


def clone(src,dst):
    subprocess.run(["cp","--sparse=always","--reflink=auto",src,dst],check=True)


def profile_login(d, identity, ordinal=0):
    initial_welcome(d)
    if ordinal:
        keys(d,"down");welcome_ordinal(d,2,ordinal)
    keys(d,"ret")
    require(session(wait(d,SESSION,seconds=120))[:2]==identity[:2],"wrong authenticated profile")
    wait(d,b"STYLEOS DESKTOP READY",seconds=120)
    ready=wait(d,b"STYLEOS S863 READY ",seconds=120)
    pointer={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",ready)}
    d.x,d.y=pointer["x"],pointer["y"]


def profile_documents(d, create=False):
    baseline=stats(d)["wr_bytes"]
    if create:
        keys(d,"f3","ctrl-n","a","b","c","ctrl-s")
        wait(d,b"SFS129 DOCUMENT SAVE PASS")
        keys(d,"f5","ctrl-n","d","e","f","ctrl-s")
        wait(d,b"SFS129 NOTE SAVE PASS")
        keys(d,"f3","g","ctrl-s")
        wait(d,b"SFS129 DOCUMENT SAVE PASS",occurrence=2)
    else:
        # zz132.txt, Видео, Документы: exact UTF-8 sorted personal root.
        keys(d,"f2","down","down","ret")
        wait(d,b"SFS42 ENTER DIRECTORY")
        keys(d,"ret");wait(d,b"SFS43 TEXT OPEN "+fnv(b"abcg"))
        keys(d,"f2","down","ret");wait(d,b"SFS43 TEXT OPEN "+fnv(b"def"))
    d.screen("documents")
    require((stats(d)["wr_bytes"]>baseline)==create,"document write accounting")


def downloads(d):
    # The profile is freshly entered, no settings file exists yet.
    # zz132.txt, Видео, Документы, Загрузки.
    keys(d,"f2","down","down","down","ret")
    wait(d,b"SFS42 ENTER DIRECTORY")


def profile_wizard(d, preview_bytes):
    baseline=stats(d)["wr_bytes"]
    downloads(d)
    ox,oy=(1280-872)//2,(800-54-510)//2
    def primary(): d.click(ox+800,oy+480)
    keys(d,"ret");wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=0")
    require(b"STYLEOS AB PREVIEW " not in d.uart.read_bytes(),"verified without consent")
    primary();wait(d,b"STYLEOS AB PREVIEW REFUSED",seconds=110)
    wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=5")
    require(stats(d)["wr_bytes"]==baseline,"corrupt source wrote disk")
    d.screen("bad-package")
    keys(d,"esc","down","ret");wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=0",occurrence=2)
    primary();row=wait(d,b"STYLEOS AB PREVIEW VERIFIED ",seconds=110)
    got={k.decode():int(v) for k,v in re.findall(rb"([a-z]+)-dec=([0-9]+)",row)}
    require(got.get("candidate")==405 and got.get("bytes")==preview_bytes,"wrong candidate")
    wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=1");d.screen("verified")
    primary();wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=2");d.screen("changes")
    keys(d,"ret")
    require(stats(d)["wr_bytes"]==baseline and b"STYLEOS AB WIZARD STAGED" not in d.uart.read_bytes(),
            "implicit preparation wrote disk")
    primary();capture_pool_progress(d,ox,oy)
    wait(d,b"STYLEOS POOL WIZARD PUBLISHED",seconds=180)
    require(durable_phases(d.uart.read_bytes())==[2,3,4,5],"incorrect durable phases")
    wait(d,b"STYLEOS AB WIZARD STAGED",seconds=180)
    wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=4");d.screen("ready")
    require(stats(d)["wr_bytes"]>baseline,"no actual update writes")
    # The guest can reset on the press, before the release reaches QMP.
    # Only a final release transport closure is tolerated; the exact UART
    # reset receipt and clean process exit remain mandatory below.
    d.move(ox+800,oy+480);d.button(True)
    try:
        d.button(False)
    except BrokenPipeError:
        pass
    except RuntimeError as exc:
        if str(exc)!="QMP closed":raise
    wait(d,b"STYLEOS S863 RESET REQUEST Q35",seconds=50)
    require(d.proc.wait(timeout=120)==0,"wizard did not reset the guest")


def profile_theme(d, profile, expected_directory=None):
    baseline=stats(d)["wr_bytes"]
    pid=open_idle_explorer(d,profile)
    prefix=b"STYLEOS SYSTEM EXPLORER RECEIPT pid="+pid
    park=b"STYLEOS TEA70 PARK pid="+pid+b" "
    def receipt(op,status,directory=None,occurrence=1):
        marker=prefix+f" op=0x{op:016x} status=0x{status:016x} directory=".encode()
        if directory is not None: marker+=f"0x{directory:016x}".encode()
        row=wait(d,marker,seconds=120,occurrence=occurrence)
        until=time.monotonic()+120
        while time.monotonic()<until:
            lines=complete_serial_lines(d.uart.read_bytes())
            indices=[i for i,l in enumerate(lines) if l.startswith(marker)]
            if len(indices)>=occurrence and any(l.startswith(park) for l in lines[indices[occurrence-1]+1:]):break
            time.sleep(.05)
        else: raise RuntimeError("no exact-owner park after profile receipt")
        return int(row.rsplit(b"=",1)[1],16)
    def theme(color,label):
        until=time.monotonic()+40
        while time.monotonic()<until:
            try:
                d.screen(label).check(700,420,color);return
            except (AssertionError,RuntimeError,ValueError):time.sleep(.1)
        raise RuntimeError("profile theme not visible: "+label)
    if expected_directory is None:
        receipt(10,10,profile);theme("171f2c","default")
        d.click(100,80+184+8);receipt(12,0,profile)
        directory=receipt(2,0)
        require(directory!=profile,"Documents did not open")
        keys(d,"ctrl-d");receipt(11,0,directory)
        d.click(410,160);receipt(11,0,directory,2);theme("494541","alternate")
    else:
        receipt(10,0,profile);theme("494541","restored")
        keys(d,"alt-1");directory=receipt(2,0,expected_directory)
    keys(d,"esc");wait(d,b"STYLEOS TEA69 RETIRED pid="+pid+b" ",seconds=120)
    require((stats(d)["wr_bytes"]>baseline)==(expected_directory is None),"settings write accounting")
    return directory


def main(out, kernel):
    out.mkdir(parents=True,exist_ok=False)
    program=helper(out)
    with tempfile.TemporaryDirectory(prefix="keys-",dir=out) as tmp:
        key_directory=Path(tmp)
        key=key_directory/"key.pem"
        foreign=key_directory/"foreign.pem"
        for k in (key,foreign):
            subprocess.run(["openssl","genpkey","-algorithm","ED25519","-out",k],check=True)
        public=out/"test-public.bin"
        public.write_bytes(raw_public(key))
        other=out/"foreign-public.bin"
        other.write_bytes(raw_public(foreign))
        a,b,wrong=out/"a.supdate",out/"b.supdate",out/"foreign.supdate"
        aefi,befi=child(out,401),child(out,402)
        sign(aefi,a,401,key)
        sign(befi,b,402,key)
        sign(befi,wrong,402,foreign)
        installed_a,installed_b,installed_c=out/"kernel-a.supdate",out/"kernel-b.supdate",out/"kernel-c.supdate"
        sign(kernel,installed_a,403,key)
        sign(kernel,installed_b,404,key)
        sign(kernel,installed_c,405,key)
    loader=build(public,out/"loader",single_pool=True)
    firmware=make_disk.create_disk(loader,out/"firmware.raw")
    disk=out/"pool.raw"
    parts,_=provision_pool(program,disk,256*1024*1024)
    def esp_install(target):
        with target.open("r+b") as f, firmware.open("rb") as src:
            start,count=parts[0]
            f.seek(start*512);src.seek(start*512)
            remaining=count*512
            while remaining:
                chunk=src.read(min(remaining,1<<20))
                require(chunk,"short ESP")
                if any(chunk): f.write(chunk)
                else: f.seek(len(chunk),os.SEEK_CUR)
                remaining-=len(chunk)
            f.flush();os.fsync(f.fileno())
    esp_install(disk)
    invoke(program,disk,public,"seed-pool-signed",a)
    pristine=disk_digest(disk)
    boot(out/"initial",disk,b"STYLEOS POOL CHILD EBS 401",expected=401)
    require(disk_digest(disk)==pristine,"FREE boot wrote disk")
    for cut,expected,package in (("held",401,a),("committed",402,b)):
        target=out/f"{cut}.raw"
        clone(disk,target)
        invoke(program,target,public,"interrupt-pool-signed",b,cut,expected=77)
        esp_before=span_digest(target,*parts[0])
        boot(out/cut,target,f"STYLEOS POOL CHILD EBS {expected}".encode(),expected=expected,recovered=True)
        invoke(program,target,public,"verify-pool-signed",package)
        with target.open("rb") as f: run_image(program,"verify-pool-fixture",f)
        require(span_digest(target,*parts[0])==esp_before,"recovery modified ESP")
        after=disk_digest(target)
        boot(out/f"{cut}-cold",target,f"STYLEOS POOL CHILD EBS {expected}".encode(),expected=expected)
        require(disk_digest(target)==after,"second boot wrote disk")
        target.unlink()
    rejected=out/"degraded.raw"
    clone(disk,rejected)
    with rejected.open("r+b") as f:
        f.seek(parts[1][0]*512)
        require(f.read(1)==b"S","wrong journal")
        f.seek(parts[1][0]*512);f.write(b"X");f.flush();os.fsync(f.fileno())
    before=disk_digest(rejected)
    boot(out/"degraded",rejected,b"STYLEOS POOL REFUSE JOURNAL")
    require(disk_digest(rejected)==before,"degraded boot wrote disk")
    rejected.unlink()
    rejected=out/"foreign.raw"
    provision_pool(program,rejected,256*1024*1024)
    esp_install(rejected)
    invoke(program,rejected,other,"seed-pool-signed",wrong)
    before=disk_digest(rejected)
    boot(out/"foreign",rejected,b"STYLEOS POOL REFUSE RECOVERY")
    require(disk_digest(rejected)==before,"wrong-key boot wrote disk")
    rejected.unlink()
    disk.unlink()
    print("SINGLE POOL EFI PASS: distinct signed post-EBS children, pre/post commit recovery, cold FREE, degraded and wrong-key refusal",flush=True)
    # Real installed kernel, not the small diagnostic EFI child. Empty
    # profile uses the normal documented Users/1/Документы navigation.
    actual=out/"desktop.raw"
    # Use the actual installer, not only the manually assembled fixture.
    # Refusal with a foreign key must never publish an output file.
    bad_install=out/"rejected-install.raw"
    try:
        install_signed_pool(installed_a,other,bad_install,256*1024*1024)
    except subprocess.CalledProcessError:
        require(not bad_install.exists(),"invalid install published image")
    else:
        raise RuntimeError("foreign-key install succeeded")
    parts=install_signed_pool(installed_a,public,actual,256*1024*1024)
    initial_digest=disk_digest(actual)
    try:
        install_signed_pool(installed_b,public,actual,256*1024*1024)
    except FileExistsError:
        require(disk_digest(actual)==initial_digest,"existing image changed")
    else:
        raise RuntimeError("installer overwrote existing image")
    print("SINGLE POOL INSTALLER PASS: private signed seed, cold verify, wrong key and existing file refusal",flush=True)
    def protected():
        return tuple(span_digest(actual,*part) for part in parts[:2])
    original=protected()
    with guest(out/"desktop-setup",actual) as d:
        alice,bob=fresh(d)
    require(protected()==original,"user setup changed ESP or CONTROL")
    with guest(out/"desktop-write",actual) as d:
        profile_login(d,alice);profile_documents(d,True)
    require(protected()==original,"user writes changed ESP or CONTROL")
    invoke(program,actual,public,"verify-pool-signed",installed_a)
    before=disk_digest(actual)
    with guest(out/"desktop-cold",actual) as d:
        profile_login(d,alice);profile_documents(d)
    require(disk_digest(actual)==before,"cold read wrote disk")
    invoke(program,actual,public,"update-pool-signed",installed_b)
    invoke(program,actual,public,"verify-pool-signed",installed_b)
    before=disk_digest(actual)
    with guest(out/"desktop-updated",actual) as d:
        profile_login(d,alice);profile_documents(d)
    require(disk_digest(actual)==before and protected()[0]==original[0],"updated read wrote disk")
    # Real update files in two different authenticated profiles.
    damaged=out/"kernel-c-bad.supdate"
    content=bytearray(installed_c.read_bytes());content[-1]^=1;damaged.write_bytes(content)
    ap,bp=str(alice[1]),str(bob[1])
    invoke(program,actual,public,"put-pool-bad-package",damaged,ap)
    invoke(program,actual,public,"put-pool-user-package",installed_c,ap)
    invoke(program,actual,public,"put-pool-user-package",installed_c,bp)
    before=disk_digest(actual)
    with guest(out/"desktop-standard-denied",actual) as d:
        profile_login(d,bob,1);baseline=stats(d)["wr_bytes"]
        downloads(d);keys(d,"ret")
        wait(d,b"STYLEOS POOL WIZARD USER DENIED")
        require(b"STYLEOS AB WIZARD FRAME" not in d.uart.read_bytes() and
                stats(d)["wr_bytes"]==baseline,"standard user received update authority")
    require(disk_digest(actual)==before,"standard user refusal wrote disk")
    before_esp=protected()[0]
    with guest(out/"desktop-wizard",actual) as d:
        profile_login(d,alice);profile_wizard(d,installed_c.stat().st_size)
    require(protected()[0]==before_esp,"wizard changed ESP")
    invoke(program,actual,public,"verify-pool-signed",installed_c)
    invoke(program,actual,public,"verify-pool-bad-package",damaged,ap)
    invoke(program,actual,public,"verify-pool-user-package",installed_c,ap)
    invoke(program,actual,public,"verify-pool-user-package",installed_c,bp)
    before=disk_digest(actual)
    with guest(out/"desktop-updated-cold",actual) as d:
        profile_login(d,alice);profile_documents(d)
        # The clean installed profile never publishes the old unrestricted
        # Data mount. Require the exact signed EFI build and post-EBS pool
        # admission, in order, before the authenticated profile is published.
        lines=complete_serial_lines(d.uart.read_bytes())
        markers=[b"STYLEOS POOL VERIFIED 405",b"STYLEOS POOL START 405",b"STYLEOS USER POOL132 VERIFIED"]
        require(all(lines.count(marker)==1 for marker in markers),"missing or ambiguous cold signed generation")
        require([line for line in lines if line.startswith((b"STYLEOS POOL VERIFIED ",b"STYLEOS POOL START "))]==markers[:2],"wrong cold signed generation")
        require(lines.index(markers[0])<lines.index(markers[1])<lines.index(markers[2])<next(i for i,line in enumerate(lines) if line.startswith(SESSION)),"invalid cold signed admission order")
    with guest(out/"desktop-bob-cold",actual) as d:
        profile_login(d,bob,1);private_file(d,bob[1],True,"bob-after-update")
    require(disk_digest(actual)==before,"cold verification wrote disk")
    print("SINGLE POOL GUI UPDATE PASS: admin consent, corrupt and standard refusal, cold signed generation, both profiles preserved",flush=True)
    before_profile=protected()
    with guest(out/"desktop-profile-write",actual) as d:
        profile_login(d,alice);directory=profile_theme(d,alice[1])
    require(protected()==before_profile,"Explorer settings changed ESP/CONTROL")
    before=disk_digest(actual)
    with guest(out/"desktop-profile-cold",actual) as d:
        profile_login(d,alice);profile_theme(d,alice[1],directory)
    require(disk_digest(actual)==before,"cold settings wrote disk")
    invoke(program,actual,public,"verify-pool-signed",installed_c)
    print("SINGLE POOL EXPLORER PROFILE PASS: personal pin/theme and cold restore",flush=True)
    actual.unlink()
    print("SINGLE POOL DESKTOP PASS: real kernel, scoped profiles, document and note persistence across signed update",flush=True)
    # Generate a separate fresh 20 GB signed image, using the very same
    # installer. Publish only after a real no-write desktop boot.
    release=out/"StyleOS-20GB.raw"
    release_parts=install_signed_pool(installed_c,public,release,20_000_000_000)
    require(release.stat().st_size==20_000_000_000 and len(release_parts)==3,
            "wrong installed release geometry")
    with guest(out/"desktop-fresh-20gb",release) as d:
        view(d,"CHOICE");d.screen("fresh-setup");d.call("stop")
        require(stats(d)["wr_bytes"]==0,"fresh OOBE wrote disk before consent")
    invoke(program,release,public,"verify-pool-signed",installed_c)
    with release.open("rb") as f: run_image(program,"verify-pool-empty-user",f)
    (out/"BUILD-NOTES.txt").write_text(
        "StyleOS clean installed development image, 20 GB logical disk.\n"
        "No embedded sample packages, no fixture user files.\n"
        "QEMU Q35/OVMF, development CI signing key; not production Secure Boot.\n"
        "Extract with GNU tar --sparse -xzf styleos-clean-installed-20gb.tar.gz.\n"
        "Native Explorer.tea is embedded in the signed generation; desktop shortcut or F7 opens it.\n"
        "The existing recovery file interface remains available with F2.\n")
    subprocess.run(["tar","--sparse","-czf",str(out/"styleos-clean-installed-20gb.tar.gz"),
                    "-C",str(out),release.name,public.name,"BUILD-NOTES.txt"],check=True)
    release.unlink()
    print("SINGLE POOL 20GB IMAGE PASS: fresh signed install, real cold OOBE, zero guest writes",flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--kernel",type=Path,required=True)
    a=p.parse_args()
    main(a.output.resolve(),a.kernel.resolve())
