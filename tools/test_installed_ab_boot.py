#!/usr/bin/env python3
"""Real EFI launch, post-EBS health acceptance, and cold rollback."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from install_stylefs import ROOT, install_signed, helper, run_image
from build_installed_system import install_built, check_profile
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import boot, fnv, protected_digest, require
from test_installed_generation import span_digest


def run(efi, fixture, out):
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix="boot-test-key-", dir=out) as tmp:
        private = Path(tmp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", private], check=True)
        public = out / "test-public.bin"
        public.write_bytes(raw_public(private))
        a, b, c = out / "a.supdate", out / "b.supdate", out / "c.supdate"
        sign(efi, a, 200, private)
        sign(efi, b, 201, private)
        # A genuinely distinct signed EFI which deliberately never acknowledges.
        stub = out / "stuck.c"
        stub.write_text('#include "efi.h"\n#include <styleos/arch.h>\n'
                        'EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){'
                        '(void)image;(void)table;arch_console_init();'
                        'arch_puts("STYLEOS AB TEST STUCK\\n");for(;;)__asm__ volatile("pause");}\n')
        objects = []
        for src in (stub, ROOT / "arch/x86_64/serial.c"):
            obj = out / (src.stem + ".obj")
            subprocess.run(["clang","--target=x86_64-pc-win32-coff","-ffreestanding","-fno-builtin",
                            "-fno-stack-protector","-mno-red-zone","-mno-sse","-Wall","-Wextra","-Werror",
                            "-I",ROOT/"include","-I",ROOT/"boot/x86_64","-c",src,"-o",obj],check=True)
            objects.append(obj)
        stuck = out / "stuck.efi"
        subprocess.run(["lld-link","/subsystem:efi_application","/entry:efi_main","/machine:x64",
                        "/nodefaultlib","/out:"+str(stuck),*objects],check=True)
        sign(stuck,c,202,private)
        post = out / "post-ebs.c"
        post.write_text('#include "exit_boot.h"\n#include <styleos/arch.h>\n'
                        'EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){'
                        'struct boot_info info={0};arch_console_init();'
                        'EFI_STATUS r=styleos_exit_boot_services(table->boot_services,image,&info);'
                        'if(r!=EFI_SUCCESS)return r;'
                        'arch_puts("STYLEOS AB TEST POST-EBS STUCK\\n");arch_halt();}\n')
        objects=[]
        for src in (post,ROOT/"arch/x86_64/serial.c",ROOT/"boot/x86_64/exit_boot.c",ROOT/"kernel/runtime.c"):
            obj=out/("post-"+src.stem+".obj")
            subprocess.run(["clang","--target=x86_64-pc-win32-coff","-ffreestanding","-fno-builtin",
                            "-fno-stack-protector","-mno-red-zone","-mno-sse","-Wall","-Wextra","-Werror",
                            "-I",ROOT/"include","-I",ROOT/"boot/x86_64","-c",src,"-o",obj],check=True)
            objects.append(obj)
        post_efi=out/"post-ebs.efi"
        subprocess.run(["lld-link","/subsystem:efi_application","/entry:efi_main","/machine:x64",
                        "/nodefaultlib","/out:"+str(post_efi),*objects],check=True)
        dpackage=out/"d.supdate"
        sign(post_efi,dpackage,203,private)
        returned=out/"return.c"
        returned.write_text('#include "efi.h"\n#include <styleos/arch.h>\n'
                            'EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){'
                            '(void)image;(void)table;arch_console_init();'
                            'arch_puts("STYLEOS AB TEST RETURN\\n");return EFI_DEVICE_ERROR;}\n')
        objects=[]
        for src in (returned,ROOT/"arch/x86_64/serial.c"):
            obj=out/("return-"+src.stem+".obj")
            subprocess.run(["clang","--target=x86_64-pc-win32-coff","-ffreestanding","-fno-builtin",
                            "-fno-stack-protector","-mno-red-zone","-mno-sse","-Wall","-Wextra","-Werror",
                            "-I",ROOT/"include","-I",ROOT/"boot/x86_64","-c",src,"-o",obj],check=True)
            objects.append(obj)
        returned_efi=out/"returned.efi"
        subprocess.run(["lld-link","/subsystem:efi_application","/entry:efi_main","/machine:x64",
                        "/nodefaultlib","/out:"+str(returned_efi),*objects],check=True)
        epackage=out/"e.supdate"
        sign(returned_efi,epackage,204,private)
        disk = out / "boot.raw"
        require(check_profile(efi.parent)==efi,"wrong installed kernel profile")
        parts = install_built(efi.parent,disk,200,private,20_000_000_000,2*efi.stat().st_size)
        # A diagnostic receipt must fail before an installer can publish a disk.
        wrong_profile=out/"wrong-profile"
        wrong_profile.mkdir()
        import json
        receipt=json.loads((efi.parent/"owned-shell-compiler.json").read_text())
        receipt["profile"]="owned-shell-candidate"
        (wrong_profile/"owned-shell-compiler.json").write_text(json.dumps(receipt))
        try:
            check_profile(wrong_profile)
        except ValueError:
            pass
        else:
            raise RuntimeError("diagnostic profile admitted as installed kernel")
        # Rejected signature must not publish even a partial bootable image.
        broken = out / "bad-initial.supdate"
        damaged = bytearray(a.read_bytes())
        damaged[104] ^= 1
        broken.write_bytes(damaged)
        rejected = out / "rejected.raw"
        try:
            install_signed(broken, public, rejected, 20_000_000_000, efi.stat().st_size)
        except subprocess.CalledProcessError:
            require(not rejected.exists(), "failed installation published an image")
        else:
            raise RuntimeError("tampered initial generation installed")
        try:
            install_signed(a, public, disk, 20_000_000_000, efi.stat().st_size)
        except FileExistsError:
            pass
        else:
            raise RuntimeError("existing disk was replaced")

        def call(action, pkg):
            with disk.open("r+b") as f:
                subprocess.run([fixture, action, str(f.fileno()), public, pkg],
                               pass_fds=(f.fileno(),), check=True)

        def evidence(mode, name, marker, pci_watchdog=False,mailbox_restart=False):
            result = boot(out / name, disk, parts, mode,pci_watchdog=pci_watchdog,
                          mailbox_restart=mailbox_restart)
            log = (out / name / "serial.log").read_bytes()
            require(marker in log, f"missing signed loader marker: {marker!r}")
            require(b"STYLEOS x86_64 ExitBootServices OK" in log, "no actual kernel handoff")
            require(b"STYLEOS AB CONTEXT READY" in log,"no installed update trust context")
            require(b"STYLEOS AB STREAM READY" in log,"no admitted private streaming workspaces")
            return result

        call("active", a)
        # Archive the exact pristine installed disk before destructive tests.
        # GNU tar preserves sparse holes, not a 20 GB dense archive.
        (out/"TEST-IMAGE.txt").write_text(
            "StyleOS 130 signed installed GPT disk, 20 GB logical size.\n"
            "Temporary CI key; NOT a production release or a Secure Boot trust anchor.\n"
            "QEMU Q35, OVMF, IDE disk. No physical hardware or VirtualBox acceptance.\n"
            "Extract with GNU tar --sparse -xzf signed-installed-test.tar.gz.\n")
        subprocess.run(["tar","--sparse","-czf",out/"signed-installed-test.tar.gz",
                        "-C",out,"boot.raw","test-public.bin","TEST-IMAGE.txt"],check=True)
        evidence("draft", "active", b"STYLEOS AB ACTIVE 200")
        import re
        def view(name,active,previous,high):
            log=(out/name/"serial.log").read_bytes()
            rows=[line for line in log.splitlines() if line.startswith(b"STYLEOS AB VIEW ")]
            require(len(rows)==1,"missing coherent in-kernel update view")
            got={k.decode():int(v,16) for k,v in re.findall(rb"([a-z]+)=0x([0-9a-fA-F]+)",rows[0])}
            require(got==dict(active=active,previous=previous,high=high,phase=0,submit=1,cancel=0),
                    "wrong in-kernel update view: "+repr(got))
        view("active",200,0,200)
        program=helper(out)
        bad_preview=out/"bad-preview.supdate"
        corrupt=bytearray(b.read_bytes());corrupt[104]^=1
        bad_preview.write_bytes(corrupt)
        with disk.open("r+b") as source_disk:
            run_image(program,"put-update",source_disk,b)
            run_image(program,"put-update-bad",source_disk,bad_preview)
        before_preview=tuple(span_digest(disk,*part) for part in parts)
        preview=boot(out/"preview",disk,parts,"update-preview",
                     preview_build=201,preview_bytes=b.stat().st_size)
        require(preview["receipt"]["active"]==200,"wrong active generation during preview")
        require(before_preview==tuple(span_digest(disk,*part) for part in parts),
                "guest preview changed protected or user partitions")
        view("preview",200,0,200)
        # Separate disposable clone: prove staging from the real GUI without
        # replacing the established EFI-mailbox acceptance path below.
        gui_disk=out/"gui-stage.raw"
        subprocess.run(["cp","--sparse=always","--reflink=auto",disk,gui_disk],check=True)
        gui_before=tuple(span_digest(gui_disk,*part) for part in parts)
        boot(out/"gui-stage",gui_disk,parts,"update-prepare",
             preview_build=201,preview_bytes=b.stat().st_size)
        require(all(gui_before[i]==span_digest(gui_disk,*parts[i]) for i in (0,2,4)),
                "GUI stage changed ESP, active generation or user data")
        with gui_disk.open("rb") as f:
            subprocess.run([fixture,"active",str(f.fileno()),public,a],pass_fds=(f.fileno(),),check=True)
            subprocess.run([fixture,"pending",str(f.fileno()),public,b],pass_fds=(f.fileno(),),check=True)
        # Later retains a real durable candidate. Boot the clone without
        # submitting a mailbox request or staging it from the host.
        boot(out/"gui-trial",gui_disk,parts,"draft-cold",pci_watchdog=True)
        gui_log=(out/"gui-trial"/"serial.log").read_bytes()
        require(b"STYLEOS AB TRIAL 201" in gui_log and b"STYLEOS AB ACCEPTED" in gui_log and
                b"STYLEOS AB PCI WATCHDOG DISARMED" in gui_log and
                b"STYLEOS AB IMPORT STAGED" not in gui_log,
                "GUI-prepared generation did not boot and accept directly")
        view("gui-trial",201,200,201)
        with gui_disk.open("rb") as f:
            subprocess.run([fixture,"active",str(f.fileno()),public,b],pass_fds=(f.fileno(),),check=True)
            subprocess.run([fixture,"previous",str(f.fileno()),public,a],pass_fds=(f.fileno(),),check=True)
        require(all(gui_before[i]==span_digest(gui_disk,*parts[i]) for i in (0,2,4)),
                "GUI trial changed ESP, previous generation or user data")
        require(b"STYLEOS AB STREAM STAGED" in (out/"gui-stage"/"serial.log").read_bytes(),
                "GUI did not exercise the streaming backend")
        gui_disk.unlink()
        # Explicit reboot button acceptance on another pristine clone,
        # independent of the existing Later and mailbox regressions.
        reboot_disk=out/"gui-reboot.raw"
        subprocess.run(["cp","--sparse=always","--reflink=auto",disk,reboot_disk],check=True)
        reboot_before=tuple(span_digest(reboot_disk,*part) for part in parts)
        boot(out/"gui-reboot",reboot_disk,parts,"update-reboot",pci_watchdog=True,
             preview_build=201,preview_bytes=b.stat().st_size)
        log=(out/"gui-reboot"/"serial.log").read_bytes()
        pos=-1
        for marker in (b"STYLEOS AB LOADER",b"STYLEOS AB STREAM STAGED",b"STYLEOS AB WIZARD STAGED",
                       b"STYLEOS AB WIZARD FRAME screen-dec=4",b"STYLEOS DESKTOP REBOOT",
                       b"STYLEOS AB LOADER",b"STYLEOS AB TRIAL 201",b"STYLEOS AB ACCEPTED",
                       b"STYLEOS AB PCI WATCHDOG DISARMED"):
            pos=log.find(marker,pos+1)
            require(pos>=0,f"missing ordered GUI reboot receipt {marker!r}")
        require(log.count(b"STYLEOS AB LOADER")==2 and
                b"STYLEOS AB IMPORT STAGED" not in log and
                b"STYLEOS AB ROLLBACK" not in log and b"STYLEOS AB REBOOT DEFERRED" not in log,
                "unexpected mailbox, rollback or deferred restart")
        with reboot_disk.open("rb") as f:
            subprocess.run([fixture,"active",str(f.fileno()),public,b],pass_fds=(f.fileno(),),check=True)
            subprocess.run([fixture,"previous",str(f.fileno()),public,a],pass_fds=(f.fileno(),),check=True)
        require(all(reboot_before[i]==span_digest(reboot_disk,*parts[i]) for i in (0,2,4)),
                "GUI reboot changed ESP, previous generation or DATA")
        reboot_disk.unlink()
        # Separate spacious signed installation. Use the same genuine GUI
        # consent path, with a signed diagnostic overlay beyond 2 MiB.
        # Authenticate and inspect pending, never execute the overlay.
        large_efi=out/"gui-large.efi"
        large_efi.write_bytes(efi.read_bytes())
        with large_efi.open("ab") as f:
            f.truncate(max(large_efi.stat().st_size,2*1024*1024+4096))
        large=out/"gui-large.supdate"
        sign(large_efi,large,205,private)
        large_disk=out/"gui-large.raw"
        large_parts=install_signed(a,public,large_disk,20_000_000_000,2*large.stat().st_size)
        with large_disk.open("r+b") as source_disk:
            run_image(program,"put-update",source_disk,large)
            run_image(program,"put-update-bad",source_disk,bad_preview)
        large_before=tuple(span_digest(large_disk,*part) for part in large_parts)
        boot(out/"gui-large",large_disk,large_parts,"update-prepare",
             preview_build=205,preview_bytes=large.stat().st_size)
        require(b"STYLEOS AB STREAM STAGED" in (out/"gui-large"/"serial.log").read_bytes(),
                "large GUI stage did not exercise streaming backend")
        require(all(large_before[i]==span_digest(large_disk,*large_parts[i]) for i in (0,2,4)),
                "large GUI stage changed ESP, active or DATA")
        with large_disk.open("rb") as f:
            subprocess.run([fixture,"active",str(f.fileno()),public,a],pass_fds=(f.fileno(),),check=True)
            subprocess.run([fixture,"pending",str(f.fileno()),public,large],pass_fds=(f.fileno(),),check=True)
        large_disk.unlink()
        data = span_digest(disk, *parts[4])
        esp = span_digest(disk, *parts[0])
        active = span_digest(disk, *parts[2])
        call("request", b)
        evidence("draft-cold", "trial", b"STYLEOS AB TRIAL 201",pci_watchdog=True,mailbox_restart=True)
        healthy=(out/"trial"/"serial.log").read_bytes()
        # A mailbox update must be durably staged, then actually reset
        # and start a fresh firmware loader before trial. No QMP reset.
        pos=-1
        for marker in (b"STYLEOS AB LOADER",b"STYLEOS AB IMPORT STREAM BEGIN",
                       b"STYLEOS AB IMPORT STAGED",b"STYLEOS AB IMPORT RESTART",
                       b"STYLEOS AB COLD RESTART",b"STYLEOS AB LOADER",
                       b"STYLEOS AB GENERATION VERIFIED 201",b"STYLEOS AB TRIAL JOURNAL DURABLE",
                       b"STYLEOS AB TRIAL 201",b"STYLEOS AB PCI WATCHDOG ARMED",
                       b"STYLEOS AB ACCEPTED"):
            pos=healthy.find(marker,pos+1)
            require(pos>=0,f"missing ordered mailbox restart marker {marker!r}")
        require(healthy.count(b"STYLEOS AB LOADER")==2 and
                healthy.count(b"STYLEOS AB IMPORT STAGED")==1 and
                b"STYLEOS AB ROLLBACK" not in healthy,
                "unexpected extra reset, repeated import or rollback during healthy mailbox trial")
        require(b"STYLEOS AB IMPORT STAGED" in healthy and b"STYLEOS AB PCI WATCHDOG ARMED" in healthy and
                b"STYLEOS AB PCI WATCHDOG DISARMED" in healthy and b"STYLEOS AB ACCEPTED" in healthy,
                "actual desktop did not acknowledge and disarm independent watchdog")
        require(active == span_digest(disk, *parts[2]), "trial overwrote previous generation")
        call("active", b)
        call("previous", a)
        view("trial",201,200,201)
        evidence("draft-cold", "accepted-cold", b"STYLEOS AB ACTIVE 201")
        view("accepted-cold",201,200,201)
        active_b = span_digest(disk, *parts[3])
        call("stage", c)
        boot(out / "watchdog",disk,parts,"draft-cold",automatic_watchdog=True)
        log = (out / "watchdog" / "serial.log").read_bytes()
        markers = [b"STYLEOS AB TRIAL 202", b"STYLEOS AB WATCHDOG ARMED",
                   b"STYLEOS AB TEST STUCK", b"STYLEOS AB ROLLBACK", b"STYLEOS AB ACTIVE 201"]
        pos = -1
        for marker in markers:
            pos = log.find(marker,pos+1)
            require(pos>=0,f"missing ordered watchdog marker {marker!r}")
        evidence("draft-cold", "rollback", b"STYLEOS AB ACTIVE 201")
        require(b"STYLEOS AB ACTIVE 201" in (out / "rollback" / "serial.log").read_bytes(),
                "rollback did not launch prior active generation")
        require(data == span_digest(disk, *parts[4]) and esp == span_digest(disk, *parts[0]) and
                active_b == span_digest(disk, *parts[3]), "protected bytes changed")
        call("active", b)
        call("stage",dpackage)
        boot(out/"post-watchdog",disk,parts,"draft-cold",automatic_watchdog=True,
             pci_watchdog=True,post_ebs=True)
        log=(out/"post-watchdog"/"serial.log").read_bytes()
        pos=-1
        for marker in (b"STYLEOS AB TRIAL 203",b"STYLEOS AB PCI WATCHDOG ARMED",
                       b"STYLEOS AB TEST POST-EBS STUCK",b"STYLEOS AB ROLLBACK",b"STYLEOS AB ACTIVE 201"):
            pos=log.find(marker,pos+1)
            require(pos>=0,f"missing ordered post-EBS marker {marker!r}")
        require(data==span_digest(disk,*parts[4]) and esp==span_digest(disk,*parts[0]) and
                active_b==span_digest(disk,*parts[3]),"post-EBS rollback changed protected bytes")
        call("active",b)
        call("stage",epackage)
        boot(out/"returned",disk,parts,"draft-cold",automatic_watchdog=True,returned_candidate=True)
        log=(out/"returned"/"serial.log").read_bytes()
        pos=-1
        for marker in (b"STYLEOS AB TRIAL 204",b"STYLEOS AB TEST RETURN",
                       b"STYLEOS AB CANDIDATE RETURNED",b"STYLEOS AB ROLLBACK",
                       b"STYLEOS AB COLD RESTART",b"STYLEOS AB ACTIVE 201"):
            pos=log.find(marker,pos+1)
            require(pos>=0,f"missing ordered returned-EFI marker {marker!r}")
        require(data==span_digest(disk,*parts[4]) and esp==span_digest(disk,*parts[0]) and
                active_b==span_digest(disk,*parts[3]),"returned EFI rollback changed protected bytes")
        call("active",b)
        view("returned",201,0,204)
        require(b"STYLEOS AB CONTEXT READY" in log,"no trust context after returned EFI reset")
        print("INSTALLED AB BOOT PASS: signed EFI, post-EBS accept, independent pre/post-EBS watchdog reset, returned EFI cold restart, unchanged active/ESP/data",
              flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--fixture", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    run(a.efi.resolve(), a.fixture.resolve(), a.output.resolve())
