#!/usr/bin/env python3
"""Wide journal and stream through real post-EBS LBA48; disposable fixture."""
import argparse
import hashlib
import json
import shutil
import subprocess
import time
from pathlib import Path
from test import ROOT, firmware_path
from test_desktop_v0 import Desktop
from block_fixture_856_verify import CONTROLLER, DEVICE, controller_identity, tree_device
from guest_fixture_857 import verify_legacy_io
from legacy_ports_857 import verify_ready
from bmdma_857_verify import verify_bar

BOUNDARY = 1 << 28
TAG = b"STYLEOS-SFS34-PRIVATE-V1".ljust(512, b"\0")
SERIAL = "STYLEOS-SFS34-DATA"
SENTINEL = b"PROTECTED-LOW-LBA".ljust(512, b"\x9a")
def require(ok, why):
    if not ok:
        raise RuntimeError(why)
def run(*args):
    subprocess.run(list(map(str, args)), check=True)
def host_idle_sample(proc,seconds):
    # Linux /proc counts the entire QEMU process, not guest CPU time or RAM.
    import os
    def sample():
        require(proc.poll() is None,"QEMU exited during idle sample")
        stat=Path(f"/proc/{proc.pid}/stat").read_text().rsplit(")",1)[1].split()
        return time.monotonic_ns(),int(stat[11])+int(stat[12]),int(stat[21])
    hz=os.sysconf("SC_CLK_TCK")
    page=os.sysconf("SC_PAGE_SIZE")
    before=sample()
    time.sleep(seconds)
    after=sample()
    wall=(after[0]-before[0])/1e9
    cpu=(after[1]-before[1])/hz
    require(wall>=seconds and cpu>=0,"host timing accounting")
    return {"wall_seconds":wall,"qemu_cpu_seconds":cpu,
            "qemu_cpu_percent_one_host_core":100*cpu/wall,
            "qemu_rss_before_bytes":before[2]*page,"qemu_rss_after_bytes":after[2]*page}
def marker(slot):
    return bytes((i*37+slot*91+13)&255 for i in range(512))
def read_sector(p, lba):
    with p.open("rb") as f:
        f.seek(lba*512)
        return f.read(512)

N=4096*(1<<21)
CAP=512
START=N-CAP
PAYLOAD=bytes((i*37+(i//512)*91+13)&255 for i in range(1041))
def fixture(p,n,volume,tag=TAG,corrupt=False):
    with p.open("xb") as f:
        f.truncate(n*512)
        f.seek(0);f.write(tag)
        f.seek((n-CAP)*512)
        metadata=volume.read_bytes()
        f.write((b"X"+metadata[1:]) if corrupt else metadata)
        f.seek((BOUNDARY-1)*512);f.write(SENTINEL)
def export_check(tool,raw,folder):
    image=folder/"verify.raw"
    with raw.open("rb") as q:
        q.seek(START*512);image.write_bytes(q.read(CAP*512))
    result=folder/"export.bin"
    run(tool,"get",image,result)
    require(result.read_bytes()==PAYLOAD,"independent host export mismatch")
    image.unlink()
def build(folder, n):
    folder.mkdir()
    require(n==4096*(1<<21),"fixed 4TiB profile")
    run("python3", ROOT/"tools/build.py", "--arch", "x86_64",
        "--desktop-owned-shell-865", "--paged-guest-34", "--output", folder)
    manifest=json.loads((folder/"x86_64/owned-shell-compiler.json").read_text())
    require(manifest["profile"]=="paged-guest-34" and
            "-DSTYLEOS_PAGED_GUEST_34=1" in manifest["flags"] and
            "kernel/ata_runtime_48.c" in manifest["sources"],"profile proof")
    return folder/"x86_64/StyleOS-owned-shell-865.iso"
def boot(folder, iso, raw, n, serial, receipt, expected_writes, fw, live=False, save44=False, cold44=False, namespace46=None, tea69=None, tea_stop_only=False, native_file88=False, file_probe92=False, file_probe94=False, file_probe103=False, cold103=False, install107=False, installed107=False, explorer_probe121=False, explorer_app125_pages=0, explorer_edit131=False, explorer_cold131=False, dual_raw=None):
    folder.mkdir()
    uart = folder/"debug.log"; nvram = folder/"OVMF_VARS.fd"
    shutil.copyfile(fw[1], nvram)
    cmd = ["qemu-system-x86_64", "-machine", "q35", "-accel", "tcg,thread=single",
           "-smp", "1", "-m", "128M", "-display", "none", "-vga", "std", "-net", "none",
           "-serial", f"file:{uart}", "-monitor", "none", "-qmp", "stdio",
           "-no-reboot", "-S", "-drive", f"if=pflash,format=raw,readonly=on,file={fw[0]}",
           "-drive", f"if=pflash,format=raw,file={nvram}", "-boot", "order=d,strict=on",
           "-cdrom", str(iso), "-device", "piix3-ide,id=styleos-ide,bus=pcie.0,addr=0x5",
           "-blockdev", json.dumps({"driver":"file","filename":str(raw),"node-name":"s18-file"}),
           "-blockdev", json.dumps({"driver":"raw","file":"s18-file","node-name":"s18-disk"}),
           "-device", f"ide-hd,id={DEVICE},bus={CONTROLLER}.1,unit=0,drive=s18-disk,serial={serial}"]
    peer="s133-peer"
    if dual_raw is not None:
        require(explorer_app125_pages and not explorer_edit131 and not explorer_cold131,"separate dual acceptance")
        cmd += ["-blockdev",json.dumps({"driver":"file","filename":str(dual_raw),"node-name":"s133-file"}),
                "-blockdev",json.dumps({"driver":"raw","file":"s133-file","node-name":"s133-disk"}),
                "-device",f"ide-hd,id={peer},bus={CONTROLLER}.1,unit=1,drive=s133-disk,serial=STYLEOS-SFS50-PEER"]
    (folder/"command.json").write_text(json.dumps(cmd, indent=2))
    with (folder/"qemu.log").open("wb") as err:
        proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err)
        d = Desktop(proc, uart, folder)
        try:
            require("QMP" in d.receive(), "QMP greeting")
            d.call("qmp_capabilities")
            def snapshot(label):
                o = {}
                for key, method, kw in [
                    ("status","query-status",{}), ("pci","query-pci",{}),
                    ("blocks","query-block",{}), ("nodes","query-named-block-nodes",{}),
                    ("qtree","human-monitor-command",{"command-line":"info qtree"}),
                    ("mtree","human-monitor-command",{"command-line":"info mtree -f -o"}),
                    ("stats","query-blockstats",{"query-nodes":False})]:
                    o[key] = d.call(method, **kw)
                (folder/(label+".json")).write_text(json.dumps(o, indent=2))
                require(o["status"].get("running") is False, "not paused")
                devices = [x for bus in o["pci"] if bus["bus"]==0 for x in bus["devices"]]
                ide = [x for x in devices if x.get("qdev_id")==CONTROLLER]
                require(len(ide)==1 and controller_identity(ide[0]), "wrong controller")
                tree_device(o["qtree"],peer if dual_raw is not None else None); verify_legacy_io(o["mtree"])
                blocks = [x for x in o["blocks"] if x.get("qdev") in (DEVICE,"/machine/peripheral/"+DEVICE)]
                require(len(blocks)==1, "wrong attachment")
                ins = blocks[0]["inserted"]
                require(ins["node-name"]=="s18-disk" and ins["image"]["virtual-size"]==n*512
                        and ins["drv"]=="raw" and not ins["ro"], "wrong raw geometry")
                nodes = [x for x in o["nodes"] if x.get("node-name") in ("s18-file","s18-disk")]
                require(len(nodes)==2 and all(x.get("file")==str(raw) and not x.get("ro") for x in nodes),
                        "wrong backing path")
                stats = [x["stats"] for x in o["stats"] if x.get("qdev") in (DEVICE,"/machine/peripheral/"+DEVICE)]
                require(len(stats)==1, "wrong stats")
                if dual_raw is not None:
                    attached=[x for x in o["blocks"] if x.get("qdev") in (peer,"/machine/peripheral/"+peer)]
                    require(len(attached)==1,"peer attachment")
                    i=attached[0]["inserted"]
                    require(i["node-name"]=="s133-disk" and i["image"]["virtual-size"]==n*512 and i["drv"]=="raw" and not i["ro"],"peer geometry")
                    pnodes=[x for x in o["nodes"] if x.get("node-name") in ("s133-file","s133-disk")]
                    require(len(pnodes)==2 and all(x.get("file")==str(dual_raw) and not x.get("ro") and x.get("image",{}).get("virtual-size")==n*512 for x in pnodes),"peer backing path")
                    require(raw.resolve()!=dual_raw.resolve(),"distinct backing paths")
                    for x in o["nodes"]:
                        if x.get("file")==str(dual_raw):require(x.get("node-name") in ("s133-file","s133-disk"),"peer alias")
                        if x.get("file")==str(raw):require(x.get("node-name") in ("s18-file","s18-disk"),"master alias")
                    pst=[x["stats"] for x in o["stats"] if x.get("qdev") in (peer,"/machine/peripheral/"+peer)]
                    require(len(pst)==1,"peer stats")
                    o["peer_stats"]=pst[0]
                    (folder/(label+".json")).write_text(json.dumps(o,indent=2))
                return o,stats[0]
            pre,disk_stats_before = snapshot("prelaunch")
            d.call("cont")
            deadline = time.monotonic()+180
            while time.monotonic()<deadline and proc.poll() is None:
                if uart.exists():
                    lines=uart.read_bytes().splitlines(keepends=True)
                    failures=[x for x in lines if b" FAIL " in x and x.endswith(b"\n")]
                    require(not failures,"guest fail-stop: "+repr(failures))
                    if live and any(x.rstrip(b"\r\n")==b"STYLEOS DESKTOP READY" and x.endswith(b"\n") for x in lines) and any(x.startswith(b"STYLEOS S863 READY ") and x.endswith(b"\n") for x in lines):
                        break
                    if not live and any(x.startswith(b"SFS34 ") and x.endswith(b"\n") for x in lines):
                        break
                time.sleep(.05)
            else:
                raise RuntimeError("no guest receipt")
            if live and receipt=="SFS39 MOUNT PASS":
                require(b"SFS39 DESKTOP READ PASS" in uart.read_bytes().splitlines(),
                        "mounted object not readable before input")
                if native_file88:
                    # The first interactive-ready receipt is the barrier,
                    # not an eventual successful bind after input.
                    lines=uart.read_bytes().splitlines()
                    ready=[i for i,x in enumerate(lines) if x==b"STYLEOS NATIVE FILE88 READY"]
                    queue=[i for i,x in enumerate(lines) if x==b"STYLEOS NATIVE FILE90 QUEUE-READY"]
                    state=[i for i,x in enumerate(lines) if x==b"STYLEOS FILE88 BOOT-STATE ready"]
                    desk=[i for i,x in enumerate(lines) if x.startswith(b"STYLEOS S863 READY ")]
                    require(len(ready)==len(queue)==len(state)==1 and bool(desk) and ready[0]<queue[0]<state[0]<desk[0],
                            "native file service not ready at first interactive desktop barrier")
                # A single relative mouse event, not an absolute-coordinate helper.
                d.call("input-send-event", events=[{"type":"rel","data":{"axis":"x","value":20}}])
                # Desktop.wait_uart prepends STYLEOS DESKTOP; this receipt
                # belongs to the volume service, so match the full line.
                deadline=time.monotonic()+40
                while time.monotonic()<deadline and proc.poll() is None:
                    lines=uart.read_bytes().splitlines()
                    require(not any(b" FAIL " in x for x in lines),"guest failure after input")
                    if b"SFS39 INPUT READ PASS" in lines and any(x.startswith(b"STYLEOS S863 EVENT ") for x in lines):
                        break
                    time.sleep(.05)
                else:
                    raise RuntimeError("live volume input receipt missing")
                d.key("f2")
                deadline=time.monotonic()+40
                while time.monotonic()<deadline and proc.poll() is None:
                    lines=uart.read_bytes().splitlines()
                    require(not any(b" FAIL " in x for x in lines),"guest failure opening Explorer")
                    if b"SFS41 EXPLORER ROWS" in lines:
                        break
                    time.sleep(.05)
                else:
                    raise RuntimeError("Explorer did not render mounted file rows")
                def wait_exact(marker, count=1):
                    deadline=time.monotonic()+40
                    while time.monotonic()<deadline and proc.poll() is None:
                        lines=uart.read_bytes().splitlines()
                        require(not any(b" FAIL " in x for x in lines),"guest failure navigating Explorer")
                        if lines.count(marker)>=count:
                            return
                        time.sleep(.05)
                    raise RuntimeError("missing navigation marker "+repr(marker))
                wait_exact(b"SFS42 ROOT ROWS")
                d.key("down")
                if install107 or installed107:d.key("down") # Apps sorts before a
                d.key("ret")
                wait_exact(b"SFS42 ENTER DIRECTORY")
                wait_exact(b"SFS42 CHILD ROWS")
                if namespace46=="create":
                    d.key("ctrl-n")
                    for key in ("z","dot","t","x","t"): d.key(key)
                    d.key("ret")
                    wait_exact(b"SFS46 CREATE PASS")
                    d.key("down")
                    d.key("ctrl-r")
                    for key in ("y","dot","t","x","t"): d.key(key)
                    d.key("ret")
                    wait_exact(b"SFS46 RENAME PASS")
                elif namespace46=="delete":
                    d.key("down")
                    d.key("delete")
                    d.key("esc")
                    d.key("delete")
                    d.key("ret")
                    wait_exact(b"SFS46 DELETE PASS")
                # Open the real nested text file, verify the editor's
                # content hash, then prove editing is blocked in RO mode.
                digest=14695981039346656037
                original=b"StyleOS: paged file read test.\nSecond line.\n"
                for byte in (b"a"+original if cold44 else original):
                    digest=((digest^byte)*1099511628211)&((1<<64)-1)
                d.key("ret")
                wait_exact(("SFS43 TEXT OPEN %016x"%digest).encode())
                if save44:
                    d.key("a")
                    d.key("ctrl-s")
                    wait_exact(b"SFS44 SAVE PASS")
                elif not cold44 and not cold103 and not namespace46 and not file_probe94 and not file_probe103 and not install107 and not installed107 and not explorer_probe121 and not explorer_app125_pages:
                    d.key("a")
                    wait_exact(b"SFS43 EDIT REFUSED")
                d.key("f2")
                d.key("backspace")
                wait_exact(b"SFS42 UP DIRECTORY")
                wait_exact(b"SFS42 ROOT ROWS",2)
                if install107:
                    # Root contains Apps, a, d, e. Explicit confirmation,
                    # then delete the original through normal Explorer.
                    d.key("down");d.key("down");d.key("down");d.key("ret")
                    wait_exact(b"SFS42 ENTER DIRECTORY",2)
                    d.key("ctrl-i");wait_exact(b"STYLEOS TEA107 INSTALL ARMED")
                    d.key("esc")
                    require(b"STYLEOS TEA107 INSTALL PASS" not in uart.read_bytes(),"cancel installed package")
                    d.key("ctrl-i");wait_exact(b"STYLEOS TEA107 INSTALL ARMED",2)
                    d.key("ret");wait_exact(b"STYLEOS TEA107 INSTALL PASS")
                    d.key("delete");d.key("ret");wait_exact(b"SFS46 DELETE PASS")
                    rows=uart.read_bytes().splitlines()
                    require(rows.count(b"STYLEOS TEA107 INSTALL PASS")==1 and
                            not any(x.startswith(b"STYLEOS TEA69 LAUNCHED ") for x in rows),"install must not launch")
                if tea69 is not None:
                    # Installed package lives under Apps (first root row).
                    # When also installing, stay in this VM and return from e.
                    if install107 and installed107:
                        d.key("backspace");wait_exact(b"SFS42 UP DIRECTORY",2)
                        wait_exact(b"SFS42 ROOT ROWS",3)
                    elif not installed107:
                        d.key("down");d.key("down")
                    d.key("ret")
                    wait_exact(b"SFS42 ENTER DIRECTORY",3 if install107 and installed107 else 2)
                    if explorer_cold131:
                        # Independent cold mount check13120 has authenticated
                        # stage ID16, Explorer.tea ID6 and completed d ID11.
                        # The incomplete .style-copy-* sorts before the package.
                        # Select the actual package, not the staging directory;
                        # keep the subsequent real launch/identity checks intact.
                        d.key("down")
                    def wait_prefix(marker,count=1):
                        deadline=time.monotonic()+40
                        while time.monotonic()<deadline and proc.poll() is None:
                            # The serial file can end halfway through a receipt.
                            # Only use complete lines; keep the original raw UART.
                            from uart_receipts import complete_lines as complete_tea_lines
                            rows=complete_tea_lines(uart.read_bytes())
                            require(not any(b" FAIL " in x for x in rows),"TEA guest failure")
                            matches=[x for x in rows if x.startswith(marker)]
                            if len(matches)>=count:return matches[count-1]
                            time.sleep(.05)
                        raise RuntimeError("missing TEA receipt "+repr(marker))
                    if tea69:
                        from native_desktop_acceptance import events
                        from uart_receipts import complete_lines
                        from native_forced_stop_verify import records
                        from statistics import median
                        seen_pids=set()
                        seen_windows=set()
                        timings=[]
                        expected=[]
                        if not tea_stop_only:
                            idle={"before_cycles":host_idle_sample(proc,60)}
                            for cycle in range(1,101):
                                if cycle>1:
                                    # F2 clears stale native focus and restores Explorer.
                                    d.key("f2")
                                started=time.monotonic_ns()
                                d.key("ret")
                                file=wait_prefix(b"STYLEOS TEA69 STYLEFS id=",cycle)
                                require(b" id=0x0000000000000006 " in file and b" revision=0x0000000000000001 " in file,"exact selected file")
                                launch=wait_prefix(b"STYLEOS TEA69 LAUNCHED ",cycle)
                                frame=wait_prefix(b"STYLEOS NATIVE FRAME ",cycle)
                                pid=launch.split()[3]
                                pid_num=int(pid.split(b"=")[1],16)
                                window=launch.split()[-1]
                                require(pid in frame.split() and pid_num not in seen_pids and window not in seen_windows,"fresh application identity")
                                seen_pids.add(pid_num);seen_windows.add(window)
                                wait_prefix(b"STYLEOS TEA70 RESOURCES ",2*cycle-1)
                                observed=events(complete_lines(uart.read_bytes()))
                                require(bool(observed),"guest pointer coordinates unavailable")
                                d.x,d.y=observed[-1]["x"],observed[-1]["y"]
                                count=len(observed)
                                d.click(350,130)
                                deadline=time.monotonic()+40
                                while time.monotonic()<deadline and proc.poll() is None:
                                    observed=events(complete_lines(uart.read_bytes()))
                                    if len(observed)>count and (observed[-1]["x"],observed[-1]["y"])==(350,130) and not observed[-1]["buttons"]:
                                        break
                                    time.sleep(.05)
                                else:
                                    raise RuntimeError("native focus click receipt missing")
                                if cycle in (1,100):
                                    visible=d.screen("tea69-file-visible" if cycle==1 else "tea70-file-visible-last")
                                    visible.check(281,81,"976332");visible.check(439,199,"976332")
                                input_ready=time.monotonic_ns()
                                if cycle==1:
                                    def received(kind,code):
                                        deadline=time.monotonic()+40
                                        while time.monotonic()<deadline and proc.poll() is None:
                                            rows=records(complete_lines(uart.read_bytes()),b"STYLEOS TEA70 INPUT-COUNTS",
                                                ("pid","gen","empty","delivered","other","kind","code"))
                                            matches=[v for _,v in rows if v["pid"]==pid_num and v["kind"]==kind and v["code"]==code]
                                            if matches:return matches[-1]
                                            time.sleep(.05)
                                        raise RuntimeError("missing authenticated input counter")
                                    # Actual consumption of pointer release, not merely QMP submission.
                                    poll_before=received(3,0)
                                    poll_start=time.monotonic_ns()
                                    idle["one_app_no_input"]=host_idle_sample(proc,10)
                                closed_start=time.monotonic_ns()
                                d.key("q")
                                retired=wait_prefix(b"STYLEOS TEA69 RETIRED ",cycle)
                                require(pid in retired.split() and window in retired.split(),"exact process retirement")
                                wait_prefix(b"STYLEOS TEA70 RESOURCES ",2*cycle)
                                ended=time.monotonic_ns()
                                if cycle==1:
                                    poll_after=received(1,0x10)
                                    require(poll_after["gen"]==poll_before["gen"] and
                                            poll_after["empty"]>=poll_before["empty"] and
                                            poll_after["delivered"]==poll_before["delivered"]+1 and
                                            poll_after["other"]==poll_before["other"],"idle input counters")
                                    elapsed=(ended-poll_start)/1e9
                                    delta=poll_after["empty"]-poll_before["empty"]
                                    require(delta<=1,"more than one empty request during event wait")
                                    lines=complete_lines(uart.read_bytes())
                                    parks=records(lines,b"STYLEOS TEA70 PARK",("pid","gen"))
                                    wakes=records(lines,b"STYLEOS TEA70 WAKE",("pid","gen"))
                                    require(any(v["pid"]==pid_num for _,v in parks) and any(v["pid"]==pid_num for _,v in wakes),"actual park/wake receipts missing")
                                    idle["guest_input_poll_baseline"]={"before":poll_before,"after":poll_after,
                                        "empty_requests":delta,"host_observed_seconds":elapsed,
                                        "empty_requests_per_host_second":delta/elapsed,
                                        "scope":"same process between consumed release and Q, includes host boundary overhead; not guest CPU usage"}
                                expected.extend([(1,pid_num,1,3,1,1,1),(2,pid_num,0,0,0,0,0)])
                                resources=records(complete_lines(uart.read_bytes()),b"STYLEOS TEA70 RESOURCES",
                                    ("phase","pid","resident","pages","owners","windows","ports"))
                                require([tuple(v.values()) for _,v in resources]==expected,"StyleFS TEA resource release")
                                timings.append({"cycle":cycle,"launch_to_input_ms":(input_ready-started)/1e6,
                                                "close_to_release_ms":(ended-closed_start)/1e6})
                            idle["after_cycles"]=host_idle_sample(proc,60)
                            (folder/"host-idle-baseline.json").write_text(json.dumps({
                                "scope":"Linux host QEMU TCG process only; not guest CPU or RAM; no input during samples",
                                "samples":idle},indent=2)+"\n")
                            def stats(key):
                                values=sorted(t[key] for t in timings)
                                return {"median":median(values),"p95":values[94],"max":values[-1]}
                            (folder/"native-resource-accounting.json").write_text(json.dumps({
                                "scope":"native leased user pages only; QEMU host timing includes QMP/input and occasional screenshot",
                                "page_bytes":4096,"cycles":100,"snapshots":[v for _,v in resources],
                                "timings":timings,"launch_to_input_ms":stats("launch_to_input_ms"),
                                "close_to_release_ms":stats("close_to_release_ms")},indent=2)+"\n")
                        # A separate 101st application is forcibly stopped
                        # while parked, through the actual two-step Processes UI.
                        # Keep the 100 normal lifecycle measurements intact.
                        prior_cycles=0 if tea_stop_only else 100
                        if prior_cycles:d.key("f2")
                        d.key("ret")
                        launch=wait_prefix(b"STYLEOS TEA69 LAUNCHED ",prior_cycles+1)
                        if installed107:
                            file=wait_prefix(b"STYLEOS TEA69 STYLEFS id=")
                            require(b" id=0x0000000000000008 " in file and b" revision=0x0000000000000001 " in file,"installed copy identity")
                        pid_num=int(launch.split()[3].split(b"=")[1],16)
                        gen=int(launch.split()[4].split(b"=")[1],16)
                        require(pid_num not in seen_pids,"fresh stop-test PID")
                        deadline=time.monotonic()+40
                        while time.monotonic()<deadline and proc.poll() is None:
                            lines=complete_lines(uart.read_bytes())
                            parks=records(lines,b"STYLEOS TEA70 PARK",("pid","gen"))
                            if any(v=={"pid":pid_num,"gen":gen} for _,v in parks):break
                            time.sleep(.05)
                        else:raise RuntimeError("stop-test app never parked")
                        if explorer_app125_pages:
                            child_runs=26 if explorer_cold131 else 17
                            # One bounded read of the actual three-row root, verified in the composed image below.
                            calls=[v for _,v in records(lines,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                            wanted=[(0x147,0),(0x143,0),(0x14e,2)]
                            require([(v["op"],v["status"]) for v in calls if v["status"]!=4]==wanted,"Explorer real root enumeration and absent profile state grant")
                            grants=records(lines,b"STYLEOS EXPLORER125 GRANT",("pid",))
                            require([v for _,v in grants]==[{"pid":pid_num}],"Explorer exact read scope")
                            texts=records(lines,b"STYLEOS NATIVE TEXT-CALL",("pid","gen","root","window","bytes","status","generation"))
                            require(any(v["pid"]==pid_num and v["status"]==0 and v["bytes"]==12+23*280 for _,v in texts),"Explorer actual text layer")
                            # Check the composed window, not just successful traps.
                            deadline=time.monotonic()+40
                            while time.monotonic()<deadline and proc.poll() is None:
                                try:
                                    shot=d.screen("explorer-125-visible")
                                    shot.check(700,420,"171f2c")
                                    shot.check(90,285,"101822")
                                    for y in (229,261,293):
                                        require(shot.contains_color(268,y,234,20,bytes.fromhex("f3f0e9")),"visible directory name in each real row")
                                    break
                                except (AssertionError,RuntimeError,ValueError):
                                    time.sleep(.1)
                            else:raise RuntimeError("Explorer composed window missing")
                            # Real input routing through the native window. Each click
                            # requires a fresh successful text receipt before proceeding.
                            def click_explorer(x,y,expected_runs,label):
                                old=len(records(complete_lines(uart.read_bytes()),b"STYLEOS NATIVE TEXT-CALL",("pid","gen","root","window","bytes","status","generation")))
                                ev=events(complete_lines(uart.read_bytes()))
                                require(bool(ev),"pointer origin")
                                d.x,d.y=ev[-1]["x"],ev[-1]["y"]
                                d.click(x,y)
                                deadline=time.monotonic()+40
                                while time.monotonic()<deadline and proc.poll() is None:
                                    lines=complete_lines(uart.read_bytes())
                                    rows=records(lines,b"STYLEOS NATIVE TEXT-CALL",("pid","gen","root","window","bytes","status","generation"))
                                    parks=records(lines,b"STYLEOS TEA70 PARK",("pid","gen"))
                                    if len(rows)>old and rows[-1][1]["pid"]==pid_num and rows[-1][1]["status"]==0 and rows[-1][1]["bytes"]==12+expected_runs*280 and any(i>rows[-1][0] and v["pid"]==pid_num for i,v in parks):
                                        d.screen(label);return
                                    time.sleep(.05)
                                raise RuntimeError("missing Explorer navigation frame: "+label)
                            text_marker=b"STYLEOS NATIVE TEXT-CALL"
                            text_keys=("pid","gen","root","window","bytes","status","generation")
                            def refresh_stats():
                                return next(row["stats"] for row in d.call("query-blockstats")
                                            if row.get("qdev","").endswith(DEVICE))
                            def checked_key(key, expect_frame):
                                old=complete_lines(uart.read_bytes())
                                old_frames=len(records(old,text_marker,text_keys))
                                # Drain the previous frame before sending a new key.
                                deadline=time.monotonic()+20
                                while time.monotonic()<deadline:
                                    old=complete_lines(uart.read_bytes())
                                    previous=records(old,text_marker,text_keys)
                                    parks=records(old,b"STYLEOS TEA70 PARK",("pid","gen"))
                                    if previous and any(i>previous[-1][0] and v["pid"]==pid_num for i,v in parks):break
                                    time.sleep(.025)
                                else:raise RuntimeError("previous Explorer frame did not park")
                                old_frames=len(previous)
                                d.key(key)
                                deadline=time.monotonic()+20
                                while time.monotonic()<deadline:
                                    log=complete_lines(uart.read_bytes())
                                    tail=log[len(old):]
                                    frames=records(tail,text_marker,text_keys)
                                    parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                    if len(frames)==int(expect_frame) and any(v["pid"]==pid_num and (not frames or i>frames[-1][0]) for i,v in parks):break
                                    time.sleep(.025)
                                else:raise RuntimeError("Explorer did not produce expected frame/park after "+key)
                                frames=records(log,text_marker,text_keys)[old_frames:]
                                require(len(frames)==int(expect_frame),"unexpected frames after "+key)
                                if frames:require(frames[0][1]["pid"]==pid_num and frames[0][1]["status"]==0,"frame owner")
                                return [v for _,v in records(log[len(old):],b"STYLEOS EXPLORER114 CALL",("pid","op","status","value"))]
                            if dual_raw is not None:
                                require(len(records(lines,b"STYLEOS EXPLORER133 PEER MOUNT",("generation","sectors","sequence")))==1,"actual peer mount receipt")
                                def dual_key(key,label,wanted=None,expected_runs=None):
                                    old=complete_lines(uart.read_bytes())
                                    old_frames=len(records(old,text_marker,text_keys))
                                    d.key(key)
                                    deadline=time.monotonic()+60
                                    while time.monotonic()<deadline and proc.poll() is None:
                                        log=complete_lines(uart.read_bytes())
                                        tail=log[len(old):]
                                        calls=[v for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                        actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4 and v["op"]!=0x148]
                                        frames=records(log,text_marker,text_keys)[old_frames:]
                                        parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                        if frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and any(v["pid"]==pid_num for _,v in parks) and (wanted is None or actual==wanted) and (expected_runs is None or frames[-1][1]["bytes"]==12+expected_runs*280):
                                            d.screen(label)
                                            return actual
                                        time.sleep(.025)
                                    raise RuntimeError("dual Explorer "+label+": "+repr(actual))
                                mark=[(0x145,0),(0x143,0),(0x147,0),(0x143,0)]
                                listing=[(0x144,0),(0x143,0)]*3 # volume count, then both slots
                                select=[(0x14b,0),(0x143,0),(0x147,0),(0x143,0)]
                                # Launch may leave the native window without keyboard
                                # focus until a real primary pointer action, as in the
                                # existing one-device guest test. Select d then a.
                                click_explorer(290,265,23,"dual-focus-d")
                                click_explorer(290,233,23,"dual-focus-a")
                                # Select a on master, then switch to peer root.
                                dual_key("ctrl-c","dual-mark-file",mark)
                                dual_key("tab","dual-computer",listing)
                                dual_key("down","dual-peer-selected",[])
                                dual_key("ret","dual-peer-open",select)
                                dual_key("ctrl-v","dual-file-paste",[])
                                dual_key("backspace","dual-file-clear",[])
                                dual_key("q","dual-file-name",[])
                                dual_key("ret","dual-file-complete",mark)
                                # Switch to master, select d, and copy full tree.
                                dual_key("tab","dual-back-computer",listing)
                                dual_key("ret","dual-master-open",select)
                                dual_key("down","dual-select-d",[])
                                dual_key("ctrl-c","dual-mark-directory",mark)
                                dual_key("tab","dual-computer-again",listing)
                                dual_key("down","dual-peer-again",[])
                                dual_key("ret","dual-peer-root",select)
                                dual_key("ctrl-v","dual-tree-paste",[])
                                dual_key("backspace","dual-tree-clear",[])
                                dual_key("t","dual-tree-name",[])
                                dual_key("ret","dual-tree-complete",mark)
                                lines=complete_lines(uart.read_bytes())
                                print("EXPLORER133 actual two-disk UI file/tree transfer PASS",flush=True)
                                # Actual scoped search across both disks; three
                                # x.txt matches: master d, peer d, peer copied t.
                                def both_writes():
                                    return tuple(sorted((x.get("qdev",""),x["stats"]["wr_bytes"]) for x in d.call("query-blockstats") if x.get("qdev","").endswith((DEVICE,peer))))
                                frozen=both_writes()
                                require(len(frozen)==2,"search exact two devices")
                                dual_key("tab","search133-computer",listing)
                                dual_key("ctrl-f","search135-open",[])
                                for i,k in enumerate("txt"):dual_key(k,"search135-query-"+str(i),[])
                                scan=dual_key("ret","search135-three-results",expected_runs=24)
                                require(scan[0]==(0x14c,0) and scan[-1]==(0x14c,0) and scan.count((0x14c,0))==2,"search worker on/off")
                                require(scan.count((0x14b,0))==2 and scan.count((0x141,0))==4 and scan.count((0x142,0))==4 and all(status==0 for _,status in scan),"search traverses both admitted roots")
                                dual_key("down","search135-second-hit",[])
                                dual_key("down","search135-third-hit",[])
                                # Graph-backed locator restores the full verified parent
                                # chain, then captures the current path after a fresh
                                # listing. The same 17-run frame and zero writes
                                # remain mandatory; no legacy ordinal replay.
                                dual_key("ret","search135-locate-peer-clone",[(0x14b,0),(0x143,0),(0x14e,0),(0x143,0),(0x147,0),(0x143,0),(0x14e,0),(0x143,0)],17)
                                require(both_writes()==frozen,"search or selection wrote disk")
                                print("EXPLORER135 actual Computer search PASS: three nested matches, two devices, verified graph path, no writes",flush=True)
                                lines=complete_lines(uart.read_bytes())
                            else:
                                # Same real root, two app-local palettes, no filesystem writes or requests.
                                before_theme=refresh_stats()
                                before_theme_calls=len(records(complete_lines(uart.read_bytes()),b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")))
                                click_explorer(410,160,23,"explorer-13119-alternate")
                                shot=d.screen("explorer-13119-alternate-verified")
                                shot.check(700,420,"494541");shot.check(90,285,"302d2a")
                                for y in (229,261,293):
                                    require(shot.contains_color(268,y,234,20,bytes.fromhex("f4efe8")),"alternate theme visible real row")
                                click_explorer(410,160,23,"explorer-13119-system")
                                shot=d.screen("explorer-13119-system-verified")
                                shot.check(700,420,"171f2c");shot.check(90,285,"101822")
                                require(refresh_stats()["wr_bytes"]==before_theme["wr_bytes"],"theme wrote data")
                                require(len(records(complete_lines(uart.read_bytes()),b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")))==before_theme_calls,"theme triggered file request")
                                print("EXPLORER13119 both actual local palettes PASS",flush=True)
                                # Actual alternate layout, same three real objects.
                                # No namespace requests or writes just to switch view.
                                before_view=refresh_stats()
                                require(not checked_key("ctrl-l",True),"tile toggle performed file request")
                                deadline=time.monotonic()+10
                                while time.monotonic()<deadline:
                                    shot=d.screen("explorer-13138-tiles")
                                    if all(shot.contains_color(x,260,124,20,bytes.fromhex("f3f0e9")) for x in (272,420,568)):break
                                    time.sleep(.05)
                                else:raise RuntimeError("actual tile names missing")
                                require(not checked_key("ctrl-l",True),"list toggle performed file request")
                                require(refresh_stats()["wr_bytes"]==before_view["wr_bytes"],"view toggle wrote data")
                                print("EXPLORER138 actual list/tile switch PASS",flush=True)
                                click_explorer(290,265,23,"explorer-126-selected")
                                before_refresh=refresh_stats()
                                refreshed=checked_key("f5",True)
                                after_refresh=refresh_stats()
                                reads=after_refresh["rd_operations"]-before_refresh["rd_operations"]
                                require(0<reads<716 and before_refresh["wr_bytes"]==after_refresh["wr_bytes"],"bounded refresh I/O")
                                require([(v["op"],v["status"]) for v in refreshed if v["status"]!=4]==[(0x147,0),(0x143,0)],"F5 routed to Explorer")
                                require(not checked_key("a",False),"unassigned key triggered a filesystem request")
                                (folder/"refresh-127.json").write_text(json.dumps({"reads":reads,"bytes":after_refresh["rd_bytes"]-before_refresh["rd_bytes"],"writes":after_refresh["wr_bytes"]-before_refresh["wr_bytes"],"unhandled_frames":0})+"\n")
                                # Root: a, d, e. Select d and enter; then back,
                                # forward, properties on x.txt, and actual volume.
                                d.key("ret")
                                wait_prefix(b"STYLEOS NATIVE TEXT-CALL ",3)
                                deadline=time.monotonic()+40
                                while time.monotonic()<deadline:
                                    rows=records(complete_lines(uart.read_bytes()),b"STYLEOS NATIVE TEXT-CALL",("pid","gen","root","window","bytes","status","generation"))
                                    if rows and rows[-1][1]["pid"]==pid_num and rows[-1][1]["bytes"]==12+child_runs*280 and rows[-1][1]["status"]==0:break
                                    time.sleep(.05)
                                else:raise RuntimeError("Explorer child view")
                                shot=d.screen("explorer-126-child")
                                if explorer_cold131:
                                    # TEXT-CALL acknowledges the buffer, not the
                                    # compositor's completion of the pixel copy.
                                    deadline=time.monotonic()+10
                                    while not all(shot.contains_color(268,y,234,20,bytes.fromhex("f3f0e9")) for y in (229,261,293,325)):
                                        require(time.monotonic()<deadline,"cold boot visible file row")
                                        time.sleep(.05)
                                        shot=d.screen("explorer-126-child")
                                    print("EXPLORER13123 cold four composed rows PASS",flush=True)
                                click_explorer(92,125,23,"explorer-126-back")
                                click_explorer(138,125,child_runs,"explorer-126-forward")
                                # The original x.txt is the first row in both
                                # normal and cold fixtures. Wait for the exact
                                # owner's final frame and subsequent PARK.
                                before_preview=refresh_stats()
                                def preview_key(key,wanted):
                                    old=complete_lines(uart.read_bytes())
                                    d.key(key)
                                    deadline=time.monotonic()+40
                                    while time.monotonic()<deadline and proc.poll() is None:
                                        tail=complete_lines(uart.read_bytes())[len(old):]
                                        calls=[(v["op"],v["status"]) for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num and v["status"]!=4]
                                        frames=records(tail,text_marker,text_keys)
                                        parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                        if calls==wanted and frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and any(i>frames[-1][0] and v["pid"]==pid_num for i,v in parks):return
                                        time.sleep(.025)
                                    raise RuntimeError("actual preview input: "+repr(calls))
                                preview_key("ret",[(0x14d,0),(0x143,0)])
                                deadline=time.monotonic()+10
                                while time.monotonic()<deadline:
                                    shot=d.screen("explorer-13142-preview")
                                    if all(shot.contains_color(276,y,420,20,bytes.fromhex("f3f0e9")) for y in (248,271)):break
                                    time.sleep(.05)
                                else:raise RuntimeError("actual preview text not composed")
                                preview_key("esc",[])
                                after_preview=refresh_stats()
                                require(after_preview["rd_bytes"]>before_preview["rd_bytes"] and after_preview["wr_bytes"]==before_preview["wr_bytes"],"preview I/O evidence")
                                print("EXPLORER142 actual verified text preview and zero writes PASS",flush=True)
                                before_history=refresh_stats()
                                preview_key("ctrl-h",[])
                                # Re-open from history by admitted root, exact
                                # ancestor IDs and exact file revision. Every
                                # page/enter/preview has its own broker receipt.
                                preview_key("1",[(0x142,0),(0x143,0),
                                    (0x147,0),(0x143,0),(0x147,0),(0x143,0),(0x147,0),(0x143,0),
                                    (0x141,0),(0x143,0),(0x147,0),(0x143,0),
                                    (0x147,0),(0x143,0),(0x147,0),(0x143,0),(0x14d,0),(0x143,0)])
                                deadline=time.monotonic()+10
                                while time.monotonic()<deadline:
                                    shot=d.screen("explorer-13146-recent-preview")
                                    if all(shot.contains_color(276,y,420,20,bytes.fromhex("f3f0e9")) for y in (248,271)):break
                                    time.sleep(.05)
                                else:raise RuntimeError("recent file preview not composed")
                                preview_key("esc",[])
                                require(refresh_stats()["wr_bytes"]==before_history["wr_bytes"],"recent navigation wrote disk")
                                print("EXPLORER146 actual recent file exact replay PASS",flush=True)
                                property_runs=20+(child_runs-14)//3
                                click_explorer(260,160,property_runs,"explorer-126-properties")
                                saved=d.screen("explorer-127-before-restart")
                                d.key("f10");wait_prefix(b"STYLEOS DESKTOP SHELL RESTART")
                                click_explorer(260,160,child_runs,"explorer-127-after-restart-close")
                                click_explorer(260,160,property_runs,"explorer-127-after-restart-properties")
                                deadline=time.monotonic()+10
                                while time.monotonic()<deadline:
                                    frame=d.screen("explorer-127-after-restart")
                                    if all(frame.pixels[(y*frame.w+267)*3:(y*frame.w+660)*3]==saved.pixels[(y*saved.w+267)*3:(y*saved.w+660)*3] for y in range(219,435)):break
                                    time.sleep(.05)
                                else:raise RuntimeError("file properties changed across F10")
                                click_explorer(260,160,child_runs,"explorer-126-properties-close")
                                click_explorer(95,235,15,"explorer-126-volume")
                                click_explorer(95,205,23,"explorer-126-root")
                                lines=complete_lines(uart.read_bytes())
                                calls=[v for _,v in records(lines,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                # Initial navigation/forward plus the separately
                                # attested recent-file replay adds one enter/up.
                                require(sum(v["op"]==0x141 and v["status"]==0 for v in calls)==3 and sum(v["op"]==0x142 and v["status"]==0 for v in calls)==3 and any(v["op"]==0x144 and v["status"]==0 for v in calls),"real scoped navigation and volume requests")
                                (folder/"explorer-125.json").write_text(json.dumps({"pid":pid_num,"calls":calls,"text":[v for _,v in records(lines,b"STYLEOS NATIVE TEXT-CALL",("pid","gen","root","window","bytes","status","generation"))]},indent=2)+"\n")
                                # Actual right-button press, no primary capture and no disk mutation.
                                before_context=refresh_stats()
                                old=len(records(complete_lines(uart.read_bytes()),text_marker,text_keys))
                                ev=events(complete_lines(uart.read_bytes()))
                                d.x,d.y=ev[-1]["x"],ev[-1]["y"]
                                # Select a, not the later edit target d. The following
                                # left-click must still prove a real selection change.
                                d.move(290,233)
                                d.call("input-send-event",events=[{"type":"btn","data":{"button":"right","down":True}}])
                                time.sleep(.1)
                                d.call("input-send-event",events=[{"type":"btn","data":{"button":"right","down":False}}])
                                deadline=time.monotonic()+20
                                while time.monotonic()<deadline:
                                    log=complete_lines(uart.read_bytes())
                                    frames=records(log,text_marker,text_keys)[old:]
                                    if frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0:break
                                    time.sleep(.05)
                                else:raise RuntimeError("actual right button menu missing")
                                d.screen("explorer-13113-context")
                                require(len(frames)==1,"right press repeated")
                                require(not checked_key("esc",True),"context dismissal issued filesystem call")
                                require(refresh_stats()["wr_bytes"]==before_context["wr_bytes"],"context menu changed volume")
                                print("EXPLORER13113 actual secondary button menu PASS",flush=True)
                                print("EXPLORER125 independent application root rows and composed window PASS",flush=True)
                                if explorer_edit131:
                                    require([v for _,v in records(lines,b"STYLEOS EXPLORER131 EDIT GRANT",("pid",))]==[{"pid":pid_num}],"exact explicit mutation grant")
                                    click_explorer(290,265,23,"explorer-131-select-d")
                                    checked_key("ret",True)
                                    def edit_key(key,label):
                                        old=complete_lines(uart.read_bytes())
                                        d.key(key)
                                        deadline=time.monotonic()+40
                                        while time.monotonic()<deadline and proc.poll() is None:
                                            log=complete_lines(uart.read_bytes())
                                            tail=log[len(old):]
                                            frames=records(tail,text_marker,text_keys)
                                            parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                            # A frame alone does not delimit an input transaction.
                                            # Require the owner to park AFTER the fresh frame.
                                            if frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and any(i>frames[-1][0] and v["pid"]==pid_num for i,v in parks):
                                                d.screen(label)
                                                return [v for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                            time.sleep(.05)
                                        raise RuntimeError("no mutation frame: "+label)
                                    def commit(label):
                                        calls=edit_key("ret",label)
                                        actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4]
                                        require(actual==[(0x145,0),(0x143,0),(0x147,0),(0x143,0)],"exact durable edit and reload: "+repr(actual))
                                    edit_key("ctrl-n","explorer-131-create-dialog")
                                    edit_key("z","explorer-131-create-name")
                                    commit("explorer-131-created")
                                    edit_key("down","explorer-131-select-z")
                                    edit_key("f2","explorer-131-rename-dialog")
                                    edit_key("backspace","explorer-131-clear-name")
                                    edit_key("y","explorer-131-rename-name")
                                    commit("explorer-131-renamed")
                                    edit_key("down","explorer-131-select-y")
                                    edit_key("delete","explorer-131-delete-dialog")
                                    require(not edit_key("esc","explorer-131-cancel-delete"),"cancel caused I/O")
                                    edit_key("delete","explorer-131-delete-confirm")
                                    commit("explorer-131-deleted")
                                    edit_key("ctrl-n","explorer-131-recreate-dialog")
                                    edit_key("z","explorer-131-recreate-name")
                                    commit("explorer-131-recreated")
                                    # Real collision: a duplicate z must not alter media.
                                    edit_key("ctrl-n","explorer-131-conflict-dialog")
                                    edit_key("z","explorer-131-conflict-name")
                                    before_conflict=refresh_stats()
                                    calls=edit_key("ret","explorer-131-conflict")
                                    actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4]
                                    require(actual==[(0x145,0),(0x143,2),(0x14e,0),(0x143,0)],"exact collision refusal and lookup")
                                    require(refresh_stats()["wr_bytes"]==before_conflict["wr_bytes"],"collision wrote data")
                                    require(not edit_key("esc","explorer-131-conflict-skip"),"skip caused I/O")
                                    def start_paused(label):
                                        old=complete_lines(uart.read_bytes())
                                        old_frames=len(records(old,text_marker,text_keys))
                                        d.key("ctrl-ret")
                                        deadline=time.monotonic()+40
                                        while time.monotonic()<deadline and proc.poll() is None:
                                            log=complete_lines(uart.read_bytes())
                                            tail=log[len(old):]
                                            calls=[v for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                            pairs=[(v["op"],v["status"]) for v in calls]
                                            parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                            if (0x145,0) in pairs and (0x14a,0) in pairs and (0x148,0) in pairs and any(v["pid"]==pid_num for _,v in parks):break
                                            time.sleep(.025)
                                        else:raise RuntimeError("actual staged pause: "+repr(pairs))
                                        require(not any(v["op"]==0x143 and v["status"]!=4 for v in calls),"paused job completed prematurely")
                                        frozen=refresh_stats()
                                        time.sleep(.35)
                                        require(refresh_stats()["wr_bytes"]==frozen["wr_bytes"],"paused transfer wrote data")
                                        d.screen(label)
                                        return old,old_frames,frozen["wr_bytes"]
                                    def finish_file_transfer(key,label,wanted):
                                        old=complete_lines(uart.read_bytes())
                                        d.key(key)
                                        deadline=time.monotonic()+40
                                        while time.monotonic()<deadline and proc.poll() is None:
                                            log=complete_lines(uart.read_bytes())
                                            tail=log[len(old):]
                                            calls=[v for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                            actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4 and v["op"]!=0x148]
                                            frames=records(tail,text_marker,text_keys)
                                            parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                            if actual==wanted and frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and any(i>frames[-1][0] and v["pid"]==pid_num for i,v in parks):break
                                            time.sleep(.025)
                                        else:raise RuntimeError("single file transfer receipt: "+repr(actual))
                                        d.screen(label)
                                    # The selected x.txt is the original nonempty source.
                                    edit_key("ctrl-shift-c","explorer-131-copy-dialog")
                                    for j in range(5):edit_key("backspace","explorer-131-copy-clear-"+str(j))
                                    edit_key("z","explorer-131-copy-name-1")
                                    edit_key("z","explorer-131-copy-name-2")
                                    _,_,frozen=start_paused("explorer-13125-file-paused")
                                    finish_file_transfer("esc","explorer-13125-file-cancelled",[(0x149,0),(0x143,8),(0x147,0),(0x143,0)])
                                    require(refresh_stats()["wr_bytes"]==frozen,"paused file cancellation wrote data")
                                    # Recreate the same request, proving cancellation did not publish zz.
                                    edit_key("ctrl-shift-c","explorer-13125-file-retry")
                                    for j in range(5):edit_key("backspace","explorer-13125-retry-clear-"+str(j))
                                    edit_key("z","explorer-13125-retry-name-1")
                                    edit_key("z","explorer-13125-retry-name-2")
                                    start_paused("explorer-13125-file-paused-again")
                                    finish_file_transfer("ctrl-p","explorer-131-copied",[(0x14a,0),(0x143,0),(0x147,0),(0x143,0)])
                                    print("EXPLORER13125 actual file pause, cancel and resume PASS",flush=True)
                                    # Clipboard source captured from actual listing, then navigate.
                                    def mark(key,label):
                                        before=refresh_stats()
                                        calls=edit_key(key,label)
                                        require([(v["op"],v["status"]) for v in calls if v["status"]!=4]==[(0x145,0),(0x143,0),(0x147,0),(0x143,0)],"source capture receipt")
                                        require(refresh_stats()["wr_bytes"]==before["wr_bytes"],"capture changed disk")
                                    mark("ctrl-c","explorer-13112-copy-source")
                                    edit_key("backspace","explorer-13112-root")
                                    edit_key("ctrl-v","explorer-13112-paste-root")
                                    finish_file_transfer("ret","explorer-13112-copied-root",[(0x145,0),(0x143,0),(0x147,0),(0x143,0)])
                                    for j in range(3):edit_key("down","explorer-13112-root-select-"+str(j))
                                    mark("ctrl-x","explorer-13112-cut-source")
                                    edit_key("down","explorer-13112-select-d")
                                    edit_key("ret","explorer-13112-enter-d")
                                    edit_key("ctrl-v","explorer-13112-paste-child")
                                    for j in range(5):edit_key("backspace","explorer-13112-move-clear-"+str(j))
                                    edit_key("z","explorer-13112-move-name-1")
                                    edit_key("x","explorer-13112-move-name-2")
                                    commit("explorer-13112-moved-child")
                                    # Move populated directory d, first proving self-cycle refusal.
                                    edit_key("backspace","explorer-13114-root")
                                    edit_key("down","explorer-13114-select-d")
                                    mark("ctrl-x","explorer-13114-cut-directory")
                                    edit_key("down","explorer-13114-reselect-d")
                                    edit_key("ret","explorer-13114-enter-source")
                                    edit_key("ctrl-v","explorer-13114-cycle-dialog")
                                    before_cycle=refresh_stats()
                                    calls=edit_key("ret","explorer-13114-cycle-refused")
                                    actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4]
                                    require(actual==[(0x145,0),(0x143,2),(0x14e,0),(0x143,10),(0x147,0),(0x143,0)],"directory cycle refusal: "+repr(actual))
                                    require(refresh_stats()["wr_bytes"]==before_cycle["wr_bytes"],"cycle wrote data")
                                    edit_key("backspace","explorer-13114-parent")
                                    edit_key("down","explorer-13114-select-d-again")
                                    edit_key("down","explorer-13114-select-e")
                                    edit_key("ret","explorer-13114-enter-e")
                                    edit_key("ctrl-v","explorer-13114-paste-directory")
                                    edit_key("backspace","explorer-13114-clear-directory-name")
                                    edit_key("0","explorer-13114-new-directory-name")
                                    commit("explorer-13114-directory-in-e")
                                    # First row now 0, containing all original children.
                                    mark("ctrl-x","explorer-13114-cut-directory-back")
                                    edit_key("backspace","explorer-13114-root-again")
                                    edit_key("ctrl-v","explorer-13114-paste-back")
                                    edit_key("backspace","explorer-13114-clear-temp-name")
                                    edit_key("d","explorer-13114-restore-name")
                                    commit("explorer-13114-directory-restored")
                                    edit_key("down","explorer-13115-select-d")
                                    mark("ctrl-c","explorer-13115-copy-tree")
                                    edit_key("down","explorer-13115-reselect-d")
                                    edit_key("down","explorer-13115-select-e")
                                    edit_key("ret","explorer-13115-enter-e")
                                    edit_key("ctrl-v","explorer-13115-paste-tree")
                                    old,old_frames,_=start_paused("explorer-13120-paused")
                                    d.key("ctrl-p")
                                    deadline=time.monotonic()+60
                                    progress_seen=False
                                    while time.monotonic()<deadline and proc.poll() is None:
                                        log=complete_lines(uart.read_bytes())
                                        calls=[v for _,v in records(log[len(old):],b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                        if any(v["op"]==0x148 and v["status"]==0 for v in calls) and not progress_seen:
                                            d.screen("explorer-13117-progress")
                                            progress_seen=True
                                        actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4 and v["op"]!=0x148]
                                        frames=records(log,text_marker,text_keys)[old_frames:]
                                        parks=records(log,b"STYLEOS TEA70 PARK",("pid","gen"))
                                        if actual==[(0x145,0),(0x14a,0),(0x14a,0),(0x143,0),(0x147,0),(0x143,0)] and frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and frames[-1][1]["bytes"]==12+20*280 and any(i>frames[-1][0] and v["pid"]==pid_num for i,v in parks):break
                                        time.sleep(.025)
                                    else:raise RuntimeError("tree transfer final receipt/frame: "+repr(actual))
                                    require(progress_seen and len(frames)>=2,"real transfer progress query and frames")
                                    d.screen("explorer-13115-tree-copied")
                                    print("EXPLORER13117 real progress protocol PASS",flush=True)
                                    print("EXPLORER13120 actual pause and resume PASS",flush=True)
                                    # New independent copy, staged but never published. The
                                    # already verified successful copy and original remain.
                                    edit_key("backspace","explorer-13120-root")
                                    edit_key("down","explorer-13120-select-source")
                                    mark("ctrl-c","explorer-13120-mark-source")
                                    edit_key("down","explorer-13120-select-d")
                                    edit_key("down","explorer-13120-select-e")
                                    edit_key("ret","explorer-13120-enter-e")
                                    edit_key("ctrl-v","explorer-13120-paste")
                                    edit_key("backspace","explorer-13120-clear-name")
                                    edit_key("q","explorer-13120-cancel-name")
                                    _,_,frozen_writes=start_paused("explorer-13120-staged-cancel")
                                    old=complete_lines(uart.read_bytes())
                                    d.key("esc")
                                    deadline=time.monotonic()+40
                                    while time.monotonic()<deadline and proc.poll() is None:
                                        log=complete_lines(uart.read_bytes())
                                        tail=log[len(old):]
                                        calls=[v for _,v in records(tail,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                                        actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4 and v["op"]!=0x148]
                                        parks=records(tail,b"STYLEOS TEA70 PARK",("pid","gen"))
                                        frames=records(tail,text_marker,text_keys)
                                        if actual==[(0x149,0),(0x143,8),(0x147,0),(0x143,0)] and any(v["pid"]==pid_num for _,v in parks) and frames and frames[-1][1]["pid"]==pid_num and frames[-1][1]["status"]==0 and frames[-1][1]["bytes"]==12+20*280:break
                                        time.sleep(.025)
                                    else:raise RuntimeError("real cancel terminal receipt: "+repr(actual))
                                    require(refresh_stats()["wr_bytes"]==frozen_writes,"cancel/reload wrote to disk")
                                    d.screen("explorer-13120-cancelled")
                                    print("EXPLORER13120 staged cancellation and no further writes PASS",flush=True)
                                    print("EXPLORER13134 actual UI excludes incomplete stage; exact two ordinary rows PASS",flush=True)
                                    lines=complete_lines(uart.read_bytes())
                                    print("EXPLORER131 actual UI create rename cancel delete recreate PASS",flush=True)
                        if file_probe92:
                            calls=records(lines,b"STYLEOS FILE92 CALL",("pid","op","status","value"))
                            calls=[v for _,v in calls if v["pid"]==pid_num]
                            wanted=[(0x130,2),(0x131,2),(0x130,0),(0x132,1)]
                            require([(v["op"],v["status"]) for v in calls[:4]]==wanted,"file probe admission/invalid span")
                            tail=calls[4:-2]
                            require(len(tail)>=2 and all(v["op"]==0x132 and v["status"]==4 for v in tail[:-2]) and
                                    [(v["op"],v["status"]) for v in tail[-2:]]==[(0x132,0),(0x132,2)],"file probe completion")
                            expected_file=b"StyleOS: paged file read test.\nSecond line.\n"
                            require(tail[-2]["value"]==len(expected_file)<<32 and calls[2]["value"]!=0,"file probe byte count")
                            require([(v["op"],v["status"]) for v in calls[-2:]]==[(0x135,0),(0x132,0)] and
                                    calls[-2]["value"]>calls[2]["value"] and calls[-1]["value"]==len(expected_file)<<32,
                                    "atomic read wait completion without busy poll")
                            wait_id=calls[-2]["value"]
                            for marker in (b"STYLEOS FILE97 BEGIN",b"STYLEOS FILE97 END"):
                                matches=[v["request"] for _,v in records(lines,marker,("request",))]
                                require(matches==[calls[2]["value"],wait_id],"queued read step receipts")
                            for marker in (b"STYLEOS FILE95 PARK",b"STYLEOS FILE95 WAKE"):
                                matches=[v for _,v in records(lines,marker,("pid","gen","request")) if v["pid"]==pid_num]
                                require(matches==[{"pid":pid_num,"gen":gen,"request":wait_id}],"exact file wait receipt")
                            require(next(i for i,x in enumerate(lines) if x.startswith(b"STYLEOS FILE95 PARK "))<
                                    next(i for i,x in enumerate(lines) if x.startswith(b"STYLEOS FILE95 WAKE ")),"file wait receipt order")
                            pixels=records(lines,b"STYLEOS NATIVE PIXEL",("pid","gen","root","window","rgb","status"))
                            require(any(v["pid"]==pid_num and v["rgb"]==0x976332 and v["status"]==0 for _,v in pixels),"client byte comparison marker absent")
                            (folder/"file-probe-92.json").write_text(json.dumps({"pid":pid_num,"calls":calls,"bytes":len(expected_file)},indent=2)+"\n")
                            ex=[v for _,v in records(lines,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                            observed=[(v["op"],v["status"]) for v in ex if v["status"]!=4]
                            wanted=[(0x142,0),(0x143,2),(0x140,0),(0x143,1),(0x143,0),(0x143,2),
                                    (0x141,0),(0x143,0),(0x140,0),(0x143,0),(0x143,2),
                                    (0x140,0),(0x143,10),(0x141,0),(0x143,2),(0x142,0),(0x143,0),
                                    (0x144,0),(0x143,1),(0x143,0),(0x143,2),(0x144,0),(0x143,10)]
                            require(observed==wanted,"Explorer 114 exact directory syscall sequence")
                            ids=[v["value"] for v in ex if v["op"]!=0x143 and v["status"]==0]
                            require(len(ids)==9 and all(ids[i]>ids[i-1] for i in range(1,len(ids))),"Explorer request identity")
                            require(len([v for _,v in records(lines,b"STYLEOS EXPLORER114 GRANT",("pid",)) if v["pid"]==pid_num])==1,"Explorer grant identity")
                            (folder/"explorer-114.json").write_text(json.dumps({"pid":pid_num,"calls":ex},indent=2)+"\n")
                            print("EXPLORER114 CPL3 directory wire, navigation, denial and one-shot completion PASS",flush=True)
                            print("EXPLORER117 CPL3 real volume, wrong size and enumeration end PASS",flush=True)
                            print("Native file 92 CPL3 read, invalid span, read-only denial, exact content and one-shot completion PASS",flush=True)
                        if explorer_probe121:
                            ex=[v for _,v in records(lines,b"STYLEOS EXPLORER114 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                            observed=[(v["op"],v["status"]) for v in ex if v["status"]!=4]
                            wanted=[(0x146,0),(0x143,0),(0x145,1),(0x145,0),(0x143,0),(0x145,3),
                                    (0x140,0),(0x143,0),(0x145,0),(0x143,0),(0x140,0),(0x143,0),
                                    (0x145,0),(0x143,0),(0x145,0),(0x143,0),(0x140,0),(0x143,0)]
                            require(observed==wanted,"Explorer 121 exact mutation syscall sequence")
                            grants=records(lines,b"STYLEOS EXPLORER121 GRANT",("pid",))
                            require([v for _,v in grants]==[{"pid":pid_num}],"Explorer 121 grant identity")
                            pixels=records(lines,b"STYLEOS NATIVE PIXEL",("pid","gen","root","window","rgb","status"))
                            require(any(v["pid"]==pid_num and v["rgb"]==0x976332 and v["status"]==0 for _,v in pixels),"mutation client comparison marker")
                            (folder/"explorer-121.json").write_text(json.dumps({"pid":pid_num,"calls":ex},indent=2)+"\n")
                            print("EXPLORER121 CPL3 create rename delete recreate PASS",flush=True)
                        if file_probe94:
                            calls=[v for _,v in records(lines,b"STYLEOS FILE92 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                            require([(v["op"],v["status"]) for v in calls[:4]]==[(0x134,0),(0x134,10),(0x131,1),(0x136,0)],"write probe approval and submission")
                            require(calls[0]["value"] and calls[3]["value"],"grant and request IDs")
                            tail=calls[4:]
                            require([(v["op"],v["status"]) for v in tail]==[(0x132,0),(0x132,2),(0x131,2)],"durable completion without busy poll and revocation")
                            for marker in (b"STYLEOS FILE95 PARK",b"STYLEOS FILE95 WAKE"):
                                matches=[v for _,v in records(lines,marker,("pid","gen","request")) if v["pid"]==pid_num]
                                require(matches==[{"pid":pid_num,"gen":gen,"request":calls[3]["value"]}],"exact write wait receipt")
                            require(next(i for i,x in enumerate(lines) if x.startswith(b"STYLEOS FILE95 PARK "))<
                                    next(i for i,x in enumerate(lines) if x.startswith(b"STYLEOS FILE95 WAKE ")),"write wait receipt order")
                            require(tail[-3]["value"]==0,"write completion result")
                            phases=[]
                            for marker in (b"STYLEOS FILE99 BEGIN",b"STYLEOS FILE99 STAGED",b"STYLEOS FILE99 END"):
                                matches=[(i,v["request"]) for i,v in records(lines,marker,("request",))]
                                require(len(matches)==1 and matches[0][1]==calls[3]["value"],"queued write phase receipt")
                                phases.append(matches[0][0])
                            require(phases[0]<phases[1]<phases[2],"queued write phase order")
                            pixels=records(lines,b"STYLEOS NATIVE PIXEL",("pid","gen","root","window","rgb","status"))
                            require(any(v["pid"]==pid_num and v["rgb"]==0x976332 and v["status"]==0 for _,v in pixels),"save client success marker absent")
                            (folder/"file-probe-94.json").write_text(json.dumps({"pid":pid_num,"calls":calls},indent=2)+"\n")
                        if file_probe103:
                            calls=[v for _,v in records(lines,b"STYLEOS FILE92 CALL",("pid","op","status","value")) if v["pid"]==pid_num]
                            actual=[(v["op"],v["status"]) for v in calls if v["status"]!=4]
                            wanted=[(0x134,0),(0x137,0),(0x139,1)]+[(0x139,0)]*3+[(0x139,10),(0x13e,0),(0x13e,2),(0x138,0)]+[(0x13a,0)]*3+[(0x13b,0),(0x13f,0),(0x13f,2),(0x137,2)]
                            require(actual==wanted,"stream probe exact syscall sequence")
                            require([v["value"] for v in calls if v["op"]==0x139 and v["status"]==0]==[4096,4096,1],"stream read byte counts")
                            require(all(v["value"]==0 for v in calls if v["op"] in (0x13e,0x13f) and v["status"]==0),"stream final result")
                            pixels=records(lines,b"STYLEOS NATIVE PIXEL",("pid","gen","root","window","rgb","status"))
                            require(any(v["pid"]==pid_num and v["rgb"]==0x976332 and v["status"]==0 for _,v in pixels),"stream byte verification marker")
                            (folder/"file-probe-103.json").write_text(json.dumps({"pid":pid_num,"calls":calls,"bytes":8193},indent=2)+"\n")
                        snapshot_count=sum(x==b"STYLEOS PROCESSES END" for x in lines)
                        d.key("f8");wait_exact(b"STYLEOS PROCESSES END",snapshot_count+1)
                        from native_process_view_02 import decimal,ROW,HEADER,END
                        lines=complete_lines(uart.read_bytes())
                        end=max(i for i,x in enumerate(lines) if x==END)
                        snapshot_start=max(i for i,x in enumerate(lines[:end]) if x.startswith(HEADER+b" "))
                        values=[decimal(x,ROW,(b"pid",b"group",b"state",b"ticks",b"bytes")) for x in lines[snapshot_start+1:end]]
                        require(len(values)==1 and values[0][0]==pid_num and values[0][2]==3,"Processes must show actual waiting PID")
                        d.key("down");d.key("delete")
                        arm=wait_prefix(b"STYLEOS PROCESSES ARM ")
                        require(arm==f"STYLEOS PROCESSES ARM pid={pid_num}".encode(),"confirmation target mismatch")
                        # Wait for the Delete input/render boundary before Enter.
                        deadline=time.monotonic()+40
                        while time.monotonic()<deadline and proc.poll() is None:
                            lines=complete_lines(uart.read_bytes())
                            ev=events(lines)
                            if ev and ev[-1]["key"]==0x153 and ev[-1]["writes"]>0:break
                            time.sleep(.05)
                        else:raise RuntimeError("stop confirmation not rendered")
                        d.key("ret")
                        stop=wait_prefix(b"STYLEOS PROCESSES STOP ")
                        require(stop==f"STYLEOS PROCESSES STOP pid={pid_num} status=0 remaining=0".encode(),"waiting process stop refusal")
                        wait_prefix(b"STYLEOS TEA70 WAIT-RETIRED ")
                        wait_prefix(b"STYLEOS TEA69 RETIRED ",prior_cycles+1)
                        wait_prefix(b"STYLEOS TEA70 RESOURCES ",2*(prior_cycles+1))
                        lines=complete_lines(uart.read_bytes())
                        resources=records(lines,b"STYLEOS TEA70 RESOURCES",("phase","pid","resident","pages","owners","windows","ports"))
                        require([tuple(v.values()) for _,v in resources]==expected+[(1,pid_num,1,explorer_app125_pages if explorer_app125_pages else 4 if file_probe103 else 3,1,1,1),(2,pid_num,0,0,0,0,0)],"forced waiting cleanup")
                        require(bool(explorer_app125_pages)==any(v["pid"]==pid_num for _,v in records(lines,b"STYLEOS TEA70 WAKE",("pid","gen"))),"unexpected input wake evidence")
                        waiting_retired=records(lines,b"STYLEOS TEA70 WAIT-RETIRED",("pid","gen","wait-gen","wait-window"))
                        require([tuple(v.values()) for _,v in waiting_retired]==[(pid_num,gen,0,0)],"wait broker retirement")
                        (folder/"waiting-stop.json").write_text(json.dumps({"pid":pid_num,"gen":gen,"state_before":3,"status":0,"resources":[v for _,v in resources[-2:]]},indent=2)+"\n")
                    else:
                        d.key("ret")
                        wait_exact(b"STYLEOS TEA69 STYLEFS REFUSED")
                        # Another ordinary input must still be processed.
                        d.key("backspace");wait_exact(b"SFS42 UP DIRECTORY",2)
                        rows=uart.read_bytes().splitlines()
                        require(not any(x.startswith((b"STYLEOS TEA69 LAUNCHED ",b"STYLEOS NATIVE FRAME ")) for x in rows),"invalid package executed")
            d.call("stop")
            o, final = snapshot("final")
            verify_ready(o,peer if dual_raw is not None else None)
            bar = [x for bus in o["pci"] for x in bus["devices"] if x.get("qdev_id")==CONTROLLER][0]["regions"]
            require(len(bar)==1,"BAR count")
            verify_bar(o["pci"],o["mtree"],bar[0]["address"])
            rows = [x for x in uart.read_bytes().splitlines() if x.startswith(b"SFS39 " if live else b"SFS34 ")]
            expected=[receipt.encode()]
            if live and receipt=="SFS39 MOUNT PASS":
                expected += [b"SFS39 DESKTOP READ PASS",b"SFS39 INPUT READ PASS"]
            require(rows==expected, "unexpected guest result "+repr(rows))
            if live:
                require(b"STYLEOS DESKTOP READY" in uart.read_bytes() and b"STYLEOS NATIVE RUNTIME READY" in uart.read_bytes(),"live desktop missing")
            require(b"STYLEOS S863S DMA-AFTER " in uart.read_bytes() and b"STYLEOS S863S BAR4 " in uart.read_bytes(), "missing owned-root DMA admission receipts")
            require(not any(b" FAIL " in x for x in uart.read_bytes().splitlines()),"kernel failure receipt")
            written=final["wr_bytes"]-disk_stats_before["wr_bytes"]
            require(written>0 if explorer_edit131 or save44 or file_probe94 or file_probe103 or explorer_probe121 or install107 or namespace46 in ("create","delete") else written==expected_writes, "write byte count")
            require(final["unmap_bytes"]==disk_stats_before["unmap_bytes"], "unexpected unmap")
            if expected_writes or explorer_edit131 or save44 or file_probe94 or file_probe103 or explorer_probe121 or install107 or namespace46 in ('create','delete'):
                require(final["flush_operations"]-disk_stats_before["flush_operations"]>=2, "flush evidence")
            for k in ("failed_wr_operations","invalid_wr_operations","failed_flush_operations","invalid_flush_operations"):
                require(final.get(k,0)==disk_stats_before.get(k,0), k)
            peer_written=0
            if dual_raw is not None:
                p0,p1=pre["peer_stats"],o["peer_stats"]
                peer_written=p1["wr_bytes"]-p0["wr_bytes"]
                require(peer_written>0 and p1["flush_operations"]>p0["flush_operations"],"peer durable writes")
                require(p1["unmap_bytes"]==p0["unmap_bytes"],"peer unmap")
                for k in ("failed_wr_operations","invalid_wr_operations","failed_flush_operations","invalid_flush_operations"):
                    require(p1.get(k,0)==p0.get(k,0),"peer "+k)
            d.call("quit")
            require(proc.wait(timeout=20)==0, "QEMU exit")
        finally:
            d.ready.close()
            if proc.poll() is None:
                proc.kill(); proc.wait()
    result={"receipt":receipt,"written_bytes":written,"sectors":n}
    if dual_raw is not None:result["peer_written_bytes"]=peer_written
    return result

def main():
    p=argparse.ArgumentParser();p.add_argument("--output",type=Path,required=True)
    out=p.parse_args().output.resolve();out.mkdir(parents=True,exist_ok=False)
    require(subprocess.check_output(["qemu-system-x86_64","--version"],text=True).startswith("QEMU emulator version 8.2.2 "), "unvalidated QEMU")
    fw=(firmware_path("OVMF_CODE","OVMF_CODE"),firmware_path("OVMF_VARS","OVMF_VARS"))
    require(all(fw),"OVMF missing")
    tool=out/"paged-fixture"
    run("gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-DSTYLEFS_HOST_FORMAT","-I",ROOT/"include",
        ROOT/"tools/stylefs_paged_fixture_34.c",
        *[ROOT/("kernel/"+s+".c") for s in ("stylefs_paged_stream64","stylefs_paged_pair64","stylefs_inode_root64","stylefs_inode_pages64","stylefs_namespace64","stylefs_dircommit64","stylefs_directory64","stylefs_alloc64","stylefs_map64","stylefs_extent64","block_service")],"-o",tool)
    volume=out/"provision.raw";run(tool,"new",volume)
    iso=build(out/"build",N)
    raw=out/"disk.raw";fixture(raw,N,volume)
    results=[]
    for name,receipt,writes in (("write","SFS34 WRITE PASS",46*512),("cold","SFS34 COLD PASS",0)):
        results.append(boot(out/name,iso,raw,N,SERIAL,receipt,writes,fw))
        require(raw.stat().st_size==N*512 and read_sector(raw,0)==TAG and read_sector(raw,BOUNDARY-1)==SENTINEL,"protected disk changed")
        export_check(tool,raw,out/name)
    raw.unlink()
    for name,n,serial,tag,corrupt,receipt in (
        ("foreign-serial",N,"FOREIGN-SFS34",TAG,False,"SFS34 REFUSE identity"),
        ("foreign-tag",N,SERIAL,b"X"*512,False,"SFS34 REFUSE tag"),
        ("wrong-capacity",N//2,SERIAL,TAG,False,"SFS34 REFUSE identity"),
        ("bad-metadata",N,SERIAL,TAG,True,"SFS34 REFUSE metadata")):
        raw=out/(name+".raw");fixture(raw,n,volume,tag,corrupt)
        before=hashlib.sha256(b"".join(read_sector(raw,x) for x in range(n-CAP,n))).digest()
        results.append(boot(out/name,iso,raw,n,serial,receipt,0,fw))
        require(before==hashlib.sha256(b"".join(read_sector(raw,x) for x in range(n-CAP,n))).digest() and read_sector(raw,BOUNDARY-1)==SENTINEL,"refused disk changed")
        raw.unlink()
    volume.unlink()
    (out/"results.json").write_text(json.dumps(results,indent=2)+"\n")
    print("STYLEFS 34 PAGED GUEST PASS: real high-LBA mkdir, cancelled create, put, rename, cold reopen, host export and four refusals")
if __name__=="__main__":main()
