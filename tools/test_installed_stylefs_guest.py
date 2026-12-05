#!/usr/bin/env python3
"""Boot an installed GPT disk directly, edit a real file, then check a cold boot."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import time
from pathlib import Path

from install_stylefs import helper, run_image, sizes
from test import firmware_path
from test_desktop_v0 import Desktop


def require(value, message):
    if not value:
        raise RuntimeError(message)


def complete_serial_lines(data):
    # The guest emits serial receipts one byte at a time. A final partial
    # line may already start with a valid marker but lack essential fields.
    return [line.removesuffix(b"\r") for line in data.split(b"\n")[:-1]]


def durable_phases(data):
    marker=b"STYLEOS POOL WIZARD DURABLE "
    phases=[]
    for line in complete_serial_lines(data):
        if line.startswith(marker):
            value=re.fullmatch(rb"phase=0x([0-9a-fA-F]+)",line[len(marker):])
            require(value is not None,"malformed durable phase receipt")
            phases.append(int(value[1],16))
    return phases


def check_serial_framing():
    marker=b"STYLEFS INSTALLED DATA "
    receipt=marker+b"first=0x1 sectors=0x2 disk-sectors=0x3 writable=0x1"
    data=b"earlier\r\n"+receipt+b"\r\n"
    for cut in range(len(b"earlier\r\n"),len(data)):
        require(not any(line.startswith(marker) for line in complete_serial_lines(data[:cut])),
                "partial serial receipt accepted")
    require(complete_serial_lines(data)==[b"earlier",receipt],"complete serial receipt lost")
    require(complete_serial_lines(data+b"STYLEOS AB FAIL")==[b"earlier",receipt],
            "partial failure marker accepted")
    require(complete_serial_lines(data+receipt+b"\n")==[b"earlier",receipt,receipt],
            "repeated serial receipt lost")
    prefix=b"STYLEOS POOL WIZARD DURABLE phase=0x"
    receipts=b"".join(prefix+f"{i:016x}".encode()+b"\r\n" for i in (2,3,4,5))
    require(durable_phases(receipts)==[2,3,4,5],"padded durable phases lost")
    require(durable_phases(receipts[:-1])==[2,3,4],"partial durable receipt accepted")


def wait(d, marker, seconds=50, occurrence=1):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        # Sample process state before reading: a clean reset can terminate
        # QEMU between polls, with the final complete receipt already on disk.
        returncode = d.proc.poll()
        lines = complete_serial_lines(d.uart.read_bytes()) if d.uart.exists() else []
        for line in reversed(lines):
            if b" FAIL " in line:
                raise RuntimeError(line.decode(errors="replace"))
        if returncode is not None and returncode != 0:
            break
        found = [line for line in lines if line.startswith(marker)]
        if len(found) >= occurrence:
            return found[occurrence-1]
        if returncode is not None:
            break
        time.sleep(.05)
    if d.uart.exists():
        # Keep the precise failure boundary in the Actions job log, even
        # without downloading the artifact. The complete log is retained.
        print(d.uart.read_bytes()[-12000:].decode(errors="replace"),flush=True)
    raise RuntimeError(f"missing {marker!r} in {d.uart}")


def wait_mailbox_stage(d):
    # A slow legacy firmware transfer may exceed the old total 110 s.
    # Preserve a 110 s no-progress limit; extend only for new successful
    # I/O receipts or completed durable phases, with a hard 300 s cap.
    start=time.monotonic()
    last=start
    count=phase=0
    while d.proc.poll() is None and time.monotonic()-start<300 and time.monotonic()-last<110:
        lines=complete_serial_lines(d.uart.read_bytes()) if d.uart.exists() else []
        if any(b" FAIL " in line or line.startswith(b"STYLEOS AB IMPORT REFUSED") for line in lines):
            raise RuntimeError("legacy mailbox reported a failure")
        if b"STYLEOS AB IMPORT STAGED" in lines:
            phases=[int(m[1]) for line in lines
                    if (m:=re.fullmatch(rb"STYLEOS AB IMPORT PHASE ([1-5])",line))]
            require(phases==[1,2,3,4,5],"wrong ordered legacy import phases")
            return
        reads=[int(m[1]) for line in lines
               if (m:=re.fullmatch(rb"STYLEOS AB IMPORT IO ([0-9]+)",line))]
        phases=[int(m[1]) for line in lines
                if (m:=re.fullmatch(rb"STYLEOS AB IMPORT PHASE ([1-5])",line))]
        n=max(reads,default=0)
        p=max(phases,default=0)
        if n>count or p>phase:
            last=time.monotonic()
            count,phase=n,p
        time.sleep(.1)
    if d.uart.exists():
        print(d.uart.read_bytes()[-12000:].decode(errors="replace"),flush=True)
    raise RuntimeError(f"legacy mailbox stage incomplete: last I/O={count}, phase={phase}, elapsed={time.monotonic()-start:.1f}s")


def capture_pool_progress(d,ox,oy):
    # Actual VGA frame from the running installer, not a reconstructed
    # mockup. Require a partial gold bar with a remaining unfilled tail.
    end=time.monotonic()+45
    while time.monotonic()<end and d.proc.poll() is None:
        frame=d.screen("progress")
        if (frame.contains_color(ox+128,oy+214,1,1,bytes.fromhex("d2a162")) and
            frame.contains_color(ox+778,oy+214,1,1,bytes.fromhex("1f1e1e"))):
            return
        if d.uart.exists() and b"STYLEOS POOL WIZARD PUBLISHED" in d.uart.read_bytes():
            break
        time.sleep(.1)
    raise RuntimeError("actual partial update progress frame not captured")


def stats(d):
    matches = [b["stats"] for b in d.call("query-blockstats") if b.get("qdev") in
               ("installed", "/machine/peripheral/installed")]
    require(len(matches) == 1, "installed disk QMP accounting")
    return matches[0]


def fnv(data):
    value = 14695981039346656037
    for byte in data:
        value = (value ^ byte) * 1099511628211 & ((1 << 64)-1)
    return f"{value:016x}".encode()


def keys(d, sequence):
    for key in sequence:
        d.key(key)


def boot(out, disk, parts, mode, automatic_watchdog=False, pci_watchdog=False, post_ebs=False,
         returned_candidate=False, preview_build=None, preview_bytes=None, mailbox_restart=False,
         single_pool=False):
    out.mkdir()
    code = firmware_path("OVMF_CODE", "OVMF_CODE")
    var = firmware_path("OVMF_VARS", "OVMF_VARS")
    require(code and var, "OVMF required")
    nvram = out/"vars.fd"
    shutil.copyfile(var, nvram)
    uart = out/"serial.log"
    command = ["qemu-system-x86_64", "-machine", "q35", "-accel", "tcg,thread=single",
               "-smp", "1", "-m", "4096M" if single_pool else "128M", "-display", "none", "-vga", "std", "-net", "none",
               "-serial", f"file:{uart}", "-monitor", "none", "-qmp", "stdio", "-no-reboot", "-S",
               "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
               "-drive", f"if=pflash,format=raw,file={nvram}",
               "-device", "piix3-ide,id=styleos-ide,bus=pcie.0,addr=0x5",
               "-blockdev", json.dumps({"driver":"file","filename":str(disk),"node-name":"install-file"}),
               "-blockdev", json.dumps({"driver":"raw","file":"install-file","node-name":"install-raw"}),
               "-device", "ide-hd,id=installed,bus=styleos-ide.1,unit=0,drive=install-raw,bootindex=1"]
    if pci_watchdog:
        command += ["-device","i6300esb,bus=pcie.0,addr=0x6","-watchdog-action","reset"]
    require(not mailbox_restart or (mode=="draft-cold" and pci_watchdog and not automatic_watchdog),
            "mailbox restart requires isolated healthy trial")
    require(mode!="update-reboot" or (pci_watchdog and not automatic_watchdog and not mailbox_restart),
            "wizard reboot requires an isolated healthy trial with watchdog")
    if automatic_watchdog or mailbox_restart or mode in ("update-reboot","pool-reboot","pool-update-reboot"):
        command.remove("-no-reboot")
    (out/"command.json").write_text(json.dumps(command, indent=2))
    with (out/"qemu.log").open("wb") as log, subprocess.Popen(command, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=log) as proc:
        d = Desktop(proc, uart, out)
        try:
            require("QMP" in d.receive(), "QMP handshake")
            d.call("qmp_capabilities")
            d.call("cont")
            if automatic_watchdog:
                require(mode=="draft-cold","automatic watchdog requires cold data check")
                wait(d,b"STYLEOS AB WATCHDOG ARMED",seconds=110)
                if returned_candidate:
                    wait(d,b"STYLEOS AB TEST RETURN",seconds=110)
                    wait(d,b"STYLEOS AB COLD RESTART",seconds=110)
                elif post_ebs:
                    require(pci_watchdog,"post-EBS test requires independent device")
                    wait(d,b"STYLEOS AB PCI WATCHDOG ARMED",seconds=110)
                    wait(d,b"STYLEOS AB TEST POST-EBS STUCK",seconds=110)
                else:
                    wait(d,b"STYLEOS AB TEST STUCK",seconds=110)
                # Never issue QMP system_reset. The watchdog itself must reset.
                wait(d,b"STYLEOS AB ROLLBACK",seconds=150)
            elif mailbox_restart:
                wait_mailbox_stage(d)
                wait(d,b"STYLEOS AB IMPORT RESTART",seconds=110)
                wait(d,b"STYLEOS AB COLD RESTART",seconds=110)
                wait(d,b"STYLEOS AB LOADER",seconds=110,occurrence=2)
                wait(d,b"STYLEOS AB PCI WATCHDOG ARMED",seconds=110)
            elif mode=="ab-stall":
                wait(d,b"STYLEOS AB TEST STUCK",seconds=110)
                d.call("stop")
                return dict(mode=mode)
            row = wait(d, b"STYLEFS INSTALLED DATA ", seconds=110)
            fields = {k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)", row)}
            first, count = parts[-1]
            require(fields.get("first")==first and fields.get("sectors")==count and
                    fields.get("disk-sectors")==disk.stat().st_size//512 and
                    fields.get("writable")==int(mode!="degraded"), "wrong admitted data geometry: "+repr(row))
            wait(d,b"STYLEOS FILE88 BOOT-STATE ready")
            if single_pool:
                wait(d,b"STYLEOS POOL CONTEXT COPIED")
                wait(d,b"STYLEOS POOL DATA READY ")
                wait(d,b"STYLEOS POOL FILE SERVICES READY")
            ready=wait(d,b"STYLEOS S863 READY ")
            baseline = stats(d)
            if mode=="pool-fresh":
                require(single_pool and len(parts)==3,"fresh single-pool geometry")
                wait(d,b"STYLEOS SYSTEM EXPLORER READY")
                pointer={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",ready)}
                d.x,d.y=pointer["x"],pointer["y"]
                d.click(50,60) # actual desktop Explorer shortcut
                grant=wait(d,b"STYLEOS SYSTEM EXPLORER GRANT ")
                launch=wait(d,b"STYLEOS TEA69 LAUNCHED ")
                owner=re.search(rb"pid=(0x[0-9a-f]+)",grant)[1]
                require(owner==re.search(rb"pid=(0x[0-9a-f]+)",launch)[1],"wrong Explorer owner")
                wait(d,b"STYLEOS SYSTEM EXPLORER FOCUSED")
                wait(d,b"STYLEOS TEA70 PARK pid="+owner+b" ")
                deadline=time.monotonic()+40
                while time.monotonic()<deadline:
                    try:
                        frame=d.screen("fresh-native-explorer")
                        frame.check(700,420,"171f2c")
                        frame.check(90,285,"101822")
                        for y in (229,261,293):
                            require(frame.contains_color(268,y,234,20,bytes.fromhex("f3f0e9")),"real root rows not visible")
                        break
                    except (AssertionError,RuntimeError,ValueError):
                        time.sleep(.1)
                else:raise RuntimeError("installed native Explorer frame missing")
                # Reopen while running: focus the same window, no second PID.
                d.key("f7")
                wait(d,b"STYLEOS SYSTEM EXPLORER FOCUSED",occurrence=2)
                require(sum(l.startswith(b"STYLEOS TEA69 LAUNCHED ") for l in complete_serial_lines(uart.read_bytes()))==1,"duplicate Explorer process")
                d.key("esc") # native window must have keyboard focus without mouse assistance
                retired=wait(d,b"STYLEOS TEA69 RETIRED ")
                require(b"pid="+owner in retired,"wrong retired Explorer")
                d.key("f7")
                second=wait(d,b"STYLEOS TEA69 LAUNCHED ",occurrence=2)
                second_owner=re.search(rb"pid=(0x[0-9a-f]+)",second)[1]
                require(second_owner!=owner,"relaunch reused PID")
                wait(d,b"STYLEOS SYSTEM EXPLORER GRANT ",occurrence=2)
                wait(d,b"STYLEOS SYSTEM EXPLORER FOCUSED",occurrence=3)
                wait(d,b"STYLEOS TEA70 PARK pid="+second_owner+b" ")
                d.key("esc")
                retired=wait(d,b"STYLEOS TEA69 RETIRED ",occurrence=2)
                require(b"pid="+second_owner in retired,"wrong second retired Explorer")
                keys(d,["f2","ret"])
                wait(d,b"SFS42 ENTER DIRECTORY")
                d.screen("fresh-desktop")
                d.call("stop")
                require(stats(d)["wr_bytes"]==baseline["wr_bytes"]==0,"fresh boot wrote disk")
                return dict(mode=mode,receipt=fields)
            if mode in ("pool-profile","pool-profile-cold"):
                require(single_pool,"profile acceptance needs the signed installed pool")
                wait(d,b"STYLEOS SYSTEM EXPLORER READY")
                pointer={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",ready)}
                d.x,d.y=pointer["x"],pointer["y"]
                d.key("f7")
                launch=wait(d,b"STYLEOS TEA69 LAUNCHED ")
                owner=re.search(rb"pid=(0x[0-9a-f]+)",launch)[1]
                wait(d,b"STYLEOS SYSTEM EXPLORER FOCUSED")
                wait(d,b"STYLEOS TEA70 PARK pid="+owner+b" ")
                def receipt(op,status,directory,occurrence=1,settle=False):
                    prefix=b"STYLEOS SYSTEM EXPLORER RECEIPT pid="+owner
                    prefix+=f" op=0x{op:016x} status=0x{status:016x} directory=0x{directory:016x}".encode()
                    row=wait(d,prefix,occurrence=occurrence)
                    if settle:
                        end=time.monotonic()+40
                        while time.monotonic()<end:
                            lines=complete_serial_lines(uart.read_bytes())
                            indices=[i for i,line in enumerate(lines) if line.startswith(prefix)]
                            if len(indices)>=occurrence and any(line.startswith(b"STYLEOS TEA70 PARK pid="+owner+b" ") for line in lines[indices[occurrence-1]+1:]):break
                            time.sleep(.05)
                        else:raise RuntimeError("no exact-owner park after profile receipt")
                    return row
                def theme(color,label):
                    end=time.monotonic()+40
                    while time.monotonic()<end:
                        try:
                            frame=d.screen(label);frame.check(700,420,color);return
                        except (AssertionError,RuntimeError,ValueError):time.sleep(.1)
                    raise RuntimeError("installed Explorer theme not visible: "+label)
                # The real installer creates Data=3, Users=5, profile=6,
                # Updates=7, Downloads=8, Documents=9. No fixtures added.
                if mode=="pool-profile":
                    receipt(10,10,3) # absent settings is PO64_END
                    theme("171f2c","profile-default")
                    # Installed profile sidebar, exact client origin (80,80).
                    d.click(100,80+184+8);receipt(12,0,3)
                    receipt(2,0,5);receipt(2,0,6);receipt(2,0,9,settle=True)
                    d.key("ctrl-d");receipt(11,0,9,settle=True)
                    d.click(410,160);receipt(11,0,9,occurrence=2,settle=True)
                    theme("494541","profile-alternate")
                else:
                    receipt(10,0,3)
                    theme("494541","profile-restored")
                    d.key("alt-1")
                    receipt(2,0,5);receipt(2,0,6);receipt(2,0,9,settle=True)
                # From inside Documents, go to the actual system Updates folder.
                d.click(100,80+184+6*26+8);receipt(12,0,9)
                receipt(2,0,7,settle=True)
                d.screen("profile-updates")
                d.key("esc")
                retired=wait(d,b"STYLEOS TEA69 RETIRED ")
                require(b"pid="+owner in retired,"wrong profile Explorer retirement")
                d.call("stop");end=stats(d)
                require((end["wr_bytes"]>baseline["wr_bytes"])==(mode=="pool-profile"),"profile write accounting")
                return dict(mode=mode,receipt=fields)
            if mode=="pool-reboot":
                require(single_pool,"pool reboot requires signed single-pool kernel")
                pointer={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",ready)}
                d.x,d.y=pointer["x"],pointer["y"]
                def menu_restart():
                    d.click(80,770)
                    d.click(100,650)
                # Refusal while a document is dirty; no reset or writes.
                keys(d,["f3","ctrl-n","x"])
                menu_restart()
                require(b"STYLEOS S863 RESET REQUEST Q35" not in uart.read_bytes(),"dirty document reset")
                require(stats(d)["wr_bytes"]==baseline["wr_bytes"],"dirty restart wrote disk")
                keys(d,["ctrl-s"])
                wait(d,b"SFS129 DOCUMENT SAVE PASS")
                menu_restart()
                wait(d,b"STYLEOS S863 RESET REQUEST Q35",seconds=50)
                wait(d,b"STYLEOS POOL LOADER",seconds=110,occurrence=2)
                wait(d,b"STYLEOS POOL CONTEXT COPIED",seconds=110,occurrence=2)
                wait(d,b"STYLEOS POOL DATA READY ",seconds=110,occurrence=2)
                wait(d,b"STYLEOS POOL FILE SERVICES READY",seconds=110,occurrence=2)
                wait(d,b"STYLEOS S863 READY ",seconds=110,occurrence=2)
                d.screen("after-reboot");d.call("stop")
                return dict(mode=mode,reset=True)
            if mode in ("update-preview","update-prepare","update-reboot","pool-update-reboot"):
                prepares=mode!="update-preview"
                require(preview_build is not None and preview_bytes is not None,"missing preview expectation")
                pointer={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",ready)}
                d.x,d.y=pointer["x"],pointer["y"]
                # Native admitted mode is 1280x800; panel 54 px, modal 872x510.
                ox,oy=(1280-872)//2,(800-54-510)//2
                def primary():
                    if prepares:
                        d.click(ox+800,oy+480)
                    else:
                        d.key("ret")
                require(b"STYLEOS AB PREVIEW " not in uart.read_bytes(),"update ran without user input")
                # Root contains Apps, Users, Обновления. In the latter Bad sorts before Update.
                keys(d,["f2","down","down","ret"])
                wait(d,b"SFS42 ENTER DIRECTORY")
                d.key("ret")
                wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=0")
                d.screen("source")
                require(b"STYLEOS AB PREVIEW " not in uart.read_bytes(),"opening source verified without consent")
                primary()
                wait(d,b"STYLEOS AB PREVIEW REFUSED",seconds=110)
                wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=5")
                d.screen("failed")
                after_bad=stats(d)
                require(after_bad["wr_bytes"]==baseline["wr_bytes"],"bad package wrote disk")
                keys(d,["esc","down","ret"])
                wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=0",occurrence=2)
                primary()
                row=wait(d,b"STYLEOS AB PREVIEW VERIFIED ",seconds=110)
                got={k.decode():int(v) for k,v in re.findall(rb"([a-z]+)-dec=([0-9]+)",row)}
                require(got.get("candidate")==preview_build and got.get("bytes")==preview_bytes,
                        "wrong verified package: "+repr(row))
                wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=1")
                d.screen("verified")
                primary()
                wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=2")
                d.screen("changes")
                require(stats(d)["wr_bytes"]==baseline["wr_bytes"],"changes screen wrote disk")
                # Ordinary Enter on Changes must never grant preparation.
                d.key("ret")
                require(stats(d)["wr_bytes"]==baseline["wr_bytes"] and
                        b"STYLEOS AB WIZARD STAGED" not in uart.read_bytes(),
                        "implicit preparation without explicit action")
                if prepares:
                    d.click(ox+800,oy+480)
                    if mode=="pool-update-reboot":
                        capture_pool_progress(d,ox,oy)
                        wait(d,b"STYLEOS POOL WIZARD PUBLISHED",seconds=180)
                        require(durable_phases(uart.read_bytes())==[2,3,4,5],
                                "missing, repeated or out-of-order durable phase")
                    wait(d,b"STYLEOS AB WIZARD STAGED",seconds=180)
                    wait(d,b"STYLEOS AB WIZARD FRAME screen-dec=4")
                    d.screen("ready")
                    if mode=="pool-update-reboot":
                        require(single_pool and stats(d)["wr_bytes"]>baseline["wr_bytes"],"pool install did not write")
                        d.click(ox+800,oy+480)
                        wait(d,b"STYLEOS S863 RESET REQUEST Q35",seconds=50)
                        wait(d,b"STYLEOS POOL LOADER",seconds=110,occurrence=2)
                        wait(d,b"STYLEOS POOL CONTEXT COPIED",seconds=110,occurrence=2)
                        second=wait(d,b"STYLEOS POOL DATA READY ",seconds=110,occurrence=2)
                        values={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",second)}
                        require(values.get("build")==preview_build and values.get("root")==3,
                                "wrong updated signed build: "+repr(second))
                        wait(d,b"STYLEOS POOL FILE SERVICES READY",seconds=110,occurrence=2)
                        wait(d,b"STYLEOS S863 READY ",seconds=110,occurrence=2)
                        d.screen("after-reboot");d.call("stop")
                        return dict(mode=mode,receipt=got,reset=True)
                    if mode=="update-reboot":
                        # Check the durable stage before the explicit reboot.
                        # No QMP reset, no host staging, no mailbox request.
                        require(stats(d)["wr_bytes"]>baseline["wr_bytes"],"stage did not write disk")
                        d.click(ox+800,oy+480)
                        wait(d,b"STYLEOS DESKTOP REBOOT",seconds=50)
                        wait(d,b"STYLEOS AB LOADER",seconds=110,occurrence=2)
                        wait(d,b"STYLEOS AB TRIAL "+str(preview_build).encode(),seconds=110)
                        wait(d,b"STYLEOS AB ACCEPTED",seconds=110)
                        wait(d,b"STYLEOS AB PCI WATCHDOG DISARMED",seconds=110)
                        second=wait(d,b"STYLEFS INSTALLED DATA ",seconds=110,occurrence=2)
                        actual={k.decode():int(v,16) for k,v in re.findall(rb"([a-z-]+)=0x([0-9a-fA-F]+)",second)}
                        require(actual.get("first")==first and actual.get("sectors")==count and
                                actual.get("disk-sectors")==disk.stat().st_size//512 and
                                actual.get("writable")==1,"wrong post-reboot DATA geometry")
                        wait(d,b"STYLEOS FILE88 BOOT-STATE ready",seconds=110,occurrence=2)
                        wait(d,b"STYLEOS S863 READY ",seconds=110,occurrence=2)
                        # Verify both actual documents from the original generation.
                        keys(d,["f2","down","ret"])
                        wait(d,b"SFS42 ENTER DIRECTORY",occurrence=2)
                        d.key("ret");wait(d,b"SFS42 ENTER DIRECTORY",occurrence=3)
                        keys(d,["down","ret"]);wait(d,b"SFS42 ENTER DIRECTORY",occurrence=4)
                        d.key("ret");wait(d,b"SFS43 TEXT OPEN "+fnv(b"abcg"))
                        keys(d,["f2","down","ret"]);wait(d,b"SFS43 TEXT OPEN "+fnv(b"def"))
                        d.screen("after-reboot");d.call("stop")
                        return dict(mode=mode,receipt=got,reset=True)
                    d.click(ox+650,oy+480)
                    wait(d,b"STYLEOS AB WIZARD LATER")
                else:
                    require(b"STYLEOS AB WIZARD STAGED" not in uart.read_bytes(),"preview staged an update")
                d.call("stop");end=stats(d)
                require(end["rd_bytes"]>baseline["rd_bytes"],"preview must read real disk")
                require((end["wr_bytes"]>baseline["wr_bytes"])==prepares,"wrong write accounting")
                return dict(mode=mode,receipt=got,rd_bytes=end["rd_bytes"]-baseline["rd_bytes"],
                            wr_bytes=end["wr_bytes"]-baseline["wr_bytes"])
            if mode in ("draft","draft-cold"):
                if mode=="draft":
                    keys(d,["f3","ctrl-n","a","b","c","ctrl-s"])
                    wait(d,b"SFS129 DOCUMENT SAVE PASS")
                    keys(d,["f5","ctrl-n","d","e","f","ctrl-s"])
                    wait(d,b"SFS129 NOTE SAVE PASS")
                    # Switch back and save the document a second time.
                    keys(d,["f3","g","ctrl-s"])
                    wait(d,b"SFS129 DOCUMENT SAVE PASS",occurrence=2)
                else:
                    # Actual provisioned hierarchy: Users/1/Документы.
                    keys(d,["f2","down","ret"])
                    wait(d,b"SFS42 ENTER DIRECTORY")
                    d.key("ret");wait(d,b"SFS42 ENTER DIRECTORY",occurrence=2)
                    keys(d,["down","ret"]);wait(d,b"SFS42 ENTER DIRECTORY",occurrence=3)
                    d.key("ret");wait(d,b"SFS43 TEXT OPEN "+fnv(b"abcg"))
                    keys(d,["f2","down","ret"]);wait(d,b"SFS43 TEXT OPEN "+fnv(b"def"))
                d.screen(mode);d.call("stop");end=stats(d)
                numbers={k:end[k]-baseline[k] for k in ("rd_bytes","wr_bytes","rd_operations","wr_operations")}
                require(numbers["wr_bytes"]>0 if mode=="draft" else numbers["wr_bytes"]==0,"draft write accounting")
                return dict(mode=mode,receipt=fields,**numbers)
            d.key("f2")
            d.key("ret")  # Apps is first in this freshly installed root.
            wait(d,b"SFS42 ENTER DIRECTORY")
            if mode == "edit":
                keys(d,["ctrl-n","z","dot","t","x","t","ret"])
                wait(d,b"SFS46 CREATE PASS")
                keys(d,["ctrl-r","y","dot","t","x","t","ret"])
                wait(d,b"SFS46 RENAME PASS")
                d.key("ret")
                wait(d,b"SFS43 TEXT OPEN "+fnv(b""))
                keys(d,["a","b","c","ctrl-s"])
                wait(d,b"SFS44 SAVE PASS")
            else:
                d.key("ret")
                wait(d,b"SFS43 TEXT OPEN "+fnv(b"abc"))
                if mode == "degraded":
                    keys(d,["a","ctrl-s"])
                    wait(d,b"SFS43 EDIT REFUSED")
                elif mode == "delete":
                    keys(d,["alt-f4","f2","delete","ret"])
                    wait(d,b"SFS46 DELETE PASS")
            d.screen(mode)
            d.call("stop")
            end = stats(d)
            numbers = {k:end[k]-baseline[k] for k in ("rd_bytes","wr_bytes","rd_operations","wr_operations")}
            require(numbers["wr_bytes"]>0 if mode in ("edit","delete") else numbers["wr_bytes"]==0,
                    "unexpected guest write accounting")
            return dict(mode=mode, receipt=fields, **numbers)
        finally:
            if proc.poll() is None:
                try:
                    d.call("quit")
                except (BrokenPipeError,RuntimeError):
                    pass
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
            d.ready.close()


def protected_digest(disk, parts):
    # Every byte of the ESP, update reserve, both generation slots and GPT.
    h = hashlib.sha256()
    first = parts[-1][0]
    with disk.open("rb") as src:
        remaining = (first+2)*512
        while remaining:
            data = src.read(min(1<<20,remaining))
            require(data, "truncated protected span")
            remaining -= len(data)
            h.update(data)
        src.seek(-33*512,2)
        h.update(src.read())
    return h.hexdigest()


def main():
    check_serial_framing()
    p = argparse.ArgumentParser()
    p.add_argument("--disk",type=Path,required=True)
    p.add_argument("--efi",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    args=p.parse_args()
    disk=args.disk.resolve()
    out=args.output.resolve()
    out.mkdir(parents=True,exist_ok=False)
    require(subprocess.check_output(["qemu-system-x86_64","--version"],text=True).startswith(
            "QEMU emulator version 8.2.2 "), "validated QEMU 8.2.2 required")
    efi_bytes=args.efi.stat().st_size
    parts=sizes(disk.stat().st_size,efi_bytes,efi_bytes)
    program=helper(out)
    initial=protected_digest(disk,parts)
    expected=out/"expected.txt"
    expected.write_bytes(b"abc")
    results=[]
    doc=out/"document.txt";doc.write_bytes(b"abcg")
    note=out/"note.txt";note.write_bytes(b"def")
    for mode in ("draft","draft-cold"):
        results.append(boot(out/mode,disk,parts,mode))
        require(protected_digest(disk,parts)==initial,"protected disk data changed by drafts")
        with disk.open("rb") as f:
            run_image(program,"verify",f,args.efi)
            run_image(program,"check",f,"Users/1/Документы","Документ-12.txt",doc)
            run_image(program,"check",f,"Users/1/Документы","Заметка-13.txt",note)
    for mode in ("edit","cold","degraded","delete"):
        # Damage one geometry copy, on this disposable disk only. The surviving
        # copy allows reading but conveys no authority to change file data.
        with disk.open("r+b") as f:
            f.seek(parts[-1][0]*512)
            if mode=="degraded":
                header=f.read(512)
                f.seek(-512,1)
                f.write(bytes(512))
            elif mode=="delete":
                f.write(header)
        # Account for the deliberate host-side header change, but never allow
        # the guest to alter protected bytes, including in degraded mode.
        before_boot=protected_digest(disk,parts)
        if mode!="degraded":
            require(before_boot==initial,"protected disk data changed before boot")
        results.append(boot(out/mode,disk,parts,mode))
        require(protected_digest(disk,parts)==before_boot,"protected disk data changed during boot")
        with disk.open("rb") as f:
            run_image(program,"verify",f,args.efi)
            # Unrelated namespace edits, recovery and deletion must not damage
            # either draft committed during the first guest run.
            run_image(program,"check",f,"Users/1/Документы","Документ-12.txt",doc)
            run_image(program,"check",f,"Users/1/Документы","Заметка-13.txt",note)
            if mode=="delete":
                run_image(program,"absent",f,"Apps","y.txt")
            else:
                run_image(program,"check",f,"Apps","y.txt",expected)
            run_image(program,"absent",f,"Apps","z.txt")
    (out/"results.json").write_text(json.dumps(results,indent=2)+"\n")
    print("INSTALLED STYLEFS GUEST PASS",flush=True)


if __name__=="__main__":
    main()
