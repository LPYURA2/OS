#!/usr/bin/env python3
"""Fresh signed installed guest: OOBE, two users, lock, logout and cold entry.
Only creates its own disposable regular disk. No preseeded account or test kernel.
"""
import argparse
import contextlib
import errno
import hashlib
import os
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time

from install_stylefs import helper, install_signed_pool, run_image, create_shared_data, pool_sizes
from deep_drop_format_fixtures_133 import make_fixtures
from sign_installed_generation import sign
from system_update import raw_public
from tea_package import pack
from sign_tea_133 import sign_tea
from build_native_sample_69 import make as make_native_fixture
from test import firmware_path
from test_desktop_v0 import Desktop
from test_installed_stylefs_guest import complete_serial_lines, require, wait, fnv

VIEW = b"STYLEOS USER VIEW132 "
SESSION = b"STYLEOS USER SESSION132"
DISK_BYTES = 20_000_000_000
TB_BYTES = 1_000_000_000_000
PAGE = 4096
MIB = 1024 * 1024


def session(line):
    m = re.fullmatch(SESSION + rb" account=0x([0-9a-fA-F]+) profile=0x([0-9a-fA-F]+) session=0x([0-9a-fA-F]+)", line)
    require(m, "malformed session receipt")
    result = tuple(int(x, 16) for x in m.groups())
    require(all(result), "invalid session receipt")
    return result


def view(d, name, count=1):
    return wait(d, VIEW + name.encode(), seconds=120, occurrence=count)


def keys(d, *names):
    for name in names:
        d.key(name)


@contextlib.contextmanager
def guest(out, disk, protected=False, memory_mib=4096, peer=None, cpus=1, *, rtc_utc=False, rtc_base=None, iso=None):
    out.mkdir()
    code = firmware_path("OVMF_CODE", "OVMF_CODE")
    var = firmware_path("OVMF_VARS", "OVMF_VARS")
    require(code and var, "OVMF required")
    nvram, uart = out / "vars.fd", out / "serial.log"
    shutil.copyfile(var, nvram)
    command = ["qemu-system-x86_64", "-machine", "q35", "-accel", f"tcg,thread={'multi' if cpus>1 else 'single'}",
               "-smp", str(cpus), "-m", f"{memory_mib}M", "-display", "none", "-vga", "std", "-net", "none",
               "-serial", f"file:{uart}", "-monitor", "none", "-qmp", "stdio", "-no-reboot", "-S",
               "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
               "-drive", f"if=pflash,format=raw,file={nvram}",
               "-device", "piix3-ide,id=styleos-ide,bus=pcie.0,addr=0x5",
               "-blockdev", json.dumps({"driver": "file", "filename": str(disk), "node-name": "install-file"}),
               "-blockdev", json.dumps({"driver": "raw", "file": "install-file", "node-name": "install-raw"}),
               "-device", "ide-hd,id=installed,bus=styleos-ide.1,unit=0,drive=install-raw,bootindex=1"]
    if iso is not None:
        require(iso.is_file() and not iso.samefile(disk),
                "ISO must be independent read-only media")
        require(peer is None, "blank-install test admits only one target disk")
        command += [
            "-blockdev", json.dumps({"driver": "file", "filename": str(iso),
                                     "node-name": "installer-file", "read-only": True}),
            "-blockdev", json.dumps({"driver": "raw", "file": "installer-file",
                                     "node-name": "installer-raw", "read-only": True}),
            "-device", "ide-cd,id=installer,bus=styleos-ide.0,unit=0,"
                       "drive=installer-raw,bootindex=0",
        ]
    if rtc_base is not None:
        require(rtc_utc, "explicit fixture RTC requires UTC convention")
        command += ["-rtc", f"base={rtc_base},clock=host"]
    elif rtc_utc:
        command += ["-rtc", "base=utc,clock=host"]
    if peer is not None:
        require(peer != disk and not peer.samefile(disk), "peer must be an independent disk")
        command += ["-blockdev", json.dumps({"driver": "file", "filename": str(peer), "node-name": "peer-file"}),
                    "-blockdev", json.dumps({"driver": "raw", "file": "peer-file", "node-name": "peer-raw"}),
                    "-device", "ide-hd,id=independent-peer,bus=styleos-ide.1,unit=1,drive=peer-raw,bootindex=2"]
    if cpus>1 and not protected:
        command[1:1] = ["-cpu", "max,vendor=GenuineIntel"]
    if protected:
        # TCG must expose RDRAND for the real guest entropy provider.
        command[1:1] = ["-cpu", "qemu64,+rdrand"]
    # Hosted CI may have less physical RAM/commit allowance than the guest.
    # Large-RAM guests use a disposable, sparse shared file backing:
    # guest physical geometry and all hardware checks stay unchanged.
    # Do not preallocate, retain, or upload guest RAM.
    with contextlib.ExitStack() as cleanup:
        if memory_mib > 4096:
            backing = out / ".guest-ram"
            with backing.open("xb") as f:
                f.truncate(memory_mib * 1024 * 1024)
            cleanup.callback(backing.unlink, missing_ok=True)
            machine = command.index("-machine") + 1
            command[machine] += ",memory-backend=styleos-ram"
            path = str(backing.resolve()).replace(",", ",,")
            command[1:1] = ["-object", f"memory-backend-file,id=styleos-ram,size={memory_mib}M,mem-path={path},share=on,prealloc=off"]
        (out / "command.json").write_text(json.dumps(command, indent=2))
        with (out / "qemu.log").open("wb") as log, subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log) as proc:
            d = Desktop(proc, uart, out)
            try:
                require("QMP" in d.receive(), "QMP handshake")
                d.call("qmp_capabilities")
                d.call("cont")
                require(len(d.call("query-cpus-fast"))==cpus,"QEMU CPU configuration mismatch")
                if cpus>1 and iso is None:
                    wait(d,b"STYLEOS PM132 AP STARTED ",seconds=120)
                    verify_ap_start(complete_serial_lines(uart.read_bytes()),cpus)
                yield d
            finally:
                if proc.poll() is None:
                    try:
                        d.call("quit")
                    except (RuntimeError, BrokenPipeError):
                        pass
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                # Preserve the original QMP/startup exception, rather than
                # masking it during Popen.__exit__ on a terminated guest.
                try:
                    proc.stdin.close()
                except BrokenPipeError:
                    pass


def verify(program, disk, public, pkg):
    with disk.open("rb") as f:
        run_image(program, "verify-pool-signed", f, public, pkg)


def sparse_digest(path):
    """Digest every allocated extent and its position, without reading TB of holes.
    A changed sparse layout is conservatively considered a change too.
    Requires a host filesystem with SEEK_DATA/SEEK_HOLE support; no fake PASS.
    """
    h = hashlib.sha256()
    with path.open("rb", buffering=0) as f:
        size = os.fstat(f.fileno()).st_size
        h.update(size.to_bytes(8, "little"))
        at = 0
        while at < size:
            try:
                start = os.lseek(f.fileno(), at, os.SEEK_DATA)
            except OSError as exc:
                if exc.errno == errno.ENXIO:
                    break
                raise
            end = min(size, os.lseek(f.fileno(), start, os.SEEK_HOLE))
            require(at <= start < end, "invalid sparse extent")
            h.update(start.to_bytes(8, "little") + end.to_bytes(8, "little"))
            f.seek(start)
            left = end - start
            while left:
                data = f.read(min(left, 1024 * 1024))
                require(data, "truncated sparse extent")
                h.update(data)
                left -= len(data)
            at = end
    return h.hexdigest()


def verify_peer(program, peer, public, pkg, digest):
    verify(program, peer, public, pkg)
    require(sparse_digest(peer) == digest, "independent disk modified")
    print("GUEST132 independent 1 TB peer unchanged and signed pool verified PASS", flush=True)


def private_file(d, profile, exists, label, name="zz132.txt"):
    """Use the real native Explorer and its consumed broker receipts.
    Same filename on two independent profiles, then duplicate refusal on cold boot.
    No direct writes, seeded files, debug syscalls or test-only kernel.
    """
    before = complete_serial_lines(d.uart.read_bytes())
    launch_prefix = b"STYLEOS TEA69 LAUNCHED "
    d.key("f7")
    launch = wait(d, launch_prefix, seconds=120,
                  occurrence=1 + sum(l.startswith(launch_prefix) for l in before))
    owner = re.search(rb"pid=(0x[0-9a-f]+)", launch)[1]
    grant = b"STYLEOS SYSTEM EXPLORER GRANT pid=" + owner
    wait(d, grant, seconds=120)
    prefix = b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + owner
    state = wait(d, prefix + b" op=0x000000000000000a", seconds=120)
    require(state.endswith(f" directory=0x{profile:016x}".encode()),
            "native Explorer did not open the authenticated profile")
    park = b"STYLEOS TEA70 PARK pid=" + owner + b" "
    def parked_after(receipt):
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            lines = complete_serial_lines(d.uart.read_bytes())
            if receipt in lines and any(l.startswith(park) for l in lines[lines.index(receipt)+1:]):
                return
            if d.proc.poll() is not None:
                break
            time.sleep(.05)
        raise RuntimeError("Explorer did not park after receipt")
    parked_after(state)
    require(re.fullmatch(r"[a-z0-9]+\.txt",name), "unsupported fixture filename")
    keys(d, "ctrl-n", *("dot" if c=="." else c for c in name), "ret")
    result = wait(d, prefix + b" op=0x0000000000000005", seconds=120)
    expected = 2 if exists else 0
    require(result == prefix + f" op=0x{5:016x} status=0x{expected:016x} directory=0x{profile:016x}".encode(),
            "unexpected native file transaction receipt")
    parked_after(result)
    d.screen(label)
    if exists:
        # Duplicate creation retains the edit dialog; Escape cancels it.
        count=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
        keys(d, "esc");wait(d,park,seconds=120,occurrence=count+1)
    keys(d, "esc")
    wait(d, b"STYLEOS TEA69 RETIRED pid=" + owner + b" ", seconds=120)
    print(f"GUEST132 native private file {label} PASS", flush=True)


def open_idle_explorer(d, profile, another=False):
    prefix = b"STYLEOS TEA69 LAUNCHED "
    before = complete_serial_lines(d.uart.read_bytes())
    if another:
        frame = d.screen("second-explorer-before-start")
        # Session admission resets the real cursor. Open the second process
        # through Start, not a special engineering shortcut.
        d.x, d.y = frame.w // 2, frame.h * 3 // 4
        d.click(60, frame.h - 28)
        wait(d, VIEW + b"START", seconds=120,
             occurrence=1 + sum(l.startswith(VIEW + b"START") for l in before))
        d.click(100, frame.h - 306)
    else:
        keys(d, "f7")
    launch = wait(d, prefix, seconds=120,
                  occurrence=1 + sum(l.startswith(prefix) for l in before))
    pid = re.search(rb"pid=(0x[0-9a-f]+)", launch)[1]
    receipt = wait(d, b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + pid + b" op=0x000000000000000a", seconds=120)
    require(receipt.endswith(f" directory=0x{profile:016x}".encode()), "wrong profile root")
    park = b"STYLEOS TEA70 PARK pid=" + pid + b" "
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        lines = complete_serial_lines(d.uart.read_bytes())
        if receipt in lines and any(l.startswith(park) for l in lines[lines.index(receipt)+1:]):
            return pid
        if d.proc.poll() is not None:
            break
        time.sleep(.05)
    raise RuntimeError("Explorer did not enter input wait")


def guest_multi_drop(d, target, source):
    """Real pointer gesture between separately admitted shipping Explorers.
    No direct syscall injection, mock destination, or host disk write.
    """
    def parked_after(pid, line):
        marker = b"STYLEOS TEA70 PARK pid=" + pid + b" "
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            lines = complete_serial_lines(d.uart.read_bytes())
            if line in lines and any(l.startswith(marker) for l in lines[max(i for i,l in enumerate(lines) if l==line)+1:]): return
            if d.proc.poll() is not None: break
            time.sleep(.05)
        raise RuntimeError("Explorer did not park after receipt")
    prefix = b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + source
    def action(op, *names):
        marker=prefix+f" op=0x{op:016x} status=0x0000000000000000".encode()
        before=sum(l.startswith(marker) for l in complete_serial_lines(d.uart.read_bytes()))
        keys(d,*names)
        parked_after(source,wait(d,marker,seconds=120,occurrence=before+1))
    action(0xc,"ctrl-j")
    action(2,"1")
    # The fresh Documents directory contains the single document made above.
    action(5,"f2","ctrl-a",*["dot" if c=="." else c for c in "drop133.txt"],"ret")
    frame=d.screen("deep-drop-two-windows")
    def result(pid, op, ident, value):
        deadline=time.monotonic()+120
        while time.monotonic()<deadline:
            lines=complete_serial_lines(d.uart.read_bytes())
            for line in lines:
                if not line.startswith(b"STYLEOS DD72 CALL pid="+pid+b" "):continue
                fields=dict(re.findall(rb"([a-z]+)=0x([0-9a-f]+)",line))
                if all(int(fields.get(k,b"-1"),16)==v for k,v in ((b"op",op),(b"id",ident),(b"status",0),(b"result",value))):return line
            if d.proc.poll() is not None:break
            time.sleep(.05)
        raise RuntimeError("missing authenticated Deep Drop terminal receipt")
    for i,confirmed in enumerate((False,True),1):
        before=complete_serial_lines(d.uart.read_bytes())
        # The second window is at (240,160), first at (80,80). One
        # click selects, then drag from its first row into the exposed left
        # strip of the recipient, exactly as with a user's mouse.
        d.click(440,320);d.button(True);d.move(120,220);d.button(False)
        picker=b"STYLEOS DD133 PICKER READY"
        wait(d,picker,seconds=120,occurrence=1+sum(l.startswith(picker) for l in before))
        lines=complete_serial_lines(d.uart.read_bytes())[len(before):]
        create=next((l for l in lines if l.startswith(b"STYLEOS DD72 CALL pid="+target+b" ") and b" op=0x000000000000012b " in l and b" status=0x0000000000000000 " in l),None)
        require(create,"recipient did not request Save from its own process")
        ident=int(re.search(rb" id=0x([0-9a-f]+)",create)[1],16)
        d.screen(f"deep-drop-picker-{i}");keys(d,"ret" if confirmed else "esc")
        send=result(source,0x126,ident,int(confirmed));recv=result(target,0x12a,ident,int(confirmed))
        parked_after(source,send);parked_after(target,recv)
    print("GUEST133 Deep Drop actual pointer gesture, picker Escape and dual durable receipts PASS",flush=True)
    # The source and destination remain genuine independent windows. Make a
    # second empty file inside Documents and transfer it to a minimized target.
    d.click(800, 200)
    # The first copy advanced the shared filesystem snapshot. Refresh the
    # source's exact directory before attempting a new namespace edit.
    park = b"STYLEOS TEA70 PARK pid=" + source + b" "
    n = sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
    keys(d, "f5"); wait(d, park, seconds=120, occurrence=n+1)
    action(5, "ctrl-n", *["dot" if c=="." else c for c in "empty133.txt"], "ret")
    # There are two native tasks and no open legacy windows. The first is
    # the recipient. Task buttons are laid out in the existing five-slot panel.
    step = min(160, (frame.w - 252) // 5)
    task = (164 + (step - 4) // 2, frame.h - 28)
    before = complete_serial_lines(d.uart.read_bytes())
    activate = b"STYLEOS DD73 TASK ACTIVATE"
    minimize = b"STYLEOS DD73 TASK MINIMIZE"
    d.click(*task)
    wait(d, activate, seconds=120, occurrence=1+sum(l.startswith(activate) for l in before))
    park = b"STYLEOS TEA70 PARK pid=" + target + b" "
    n = sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
    keys(d, "f5"); wait(d, park, seconds=120, occurrence=n+1)
    d.click(*task)
    wait(d, minimize, seconds=120, occurrence=1+sum(l.startswith(minimize) for l in before))
    # Sorted Documents: drop133.txt then empty133.txt. Select the second row.
    d.click(440, 352)
    before = complete_serial_lines(d.uart.read_bytes())
    d.button(True);d.move(*task);d.key("esc");d.button(False)
    d.screen("deep-drop-empty-gesture-cancelled")
    gesture = b"STYLEOS DD73 TASK-GESTURE"
    require(not any(l.startswith(gesture) for l in complete_serial_lines(d.uart.read_bytes())[len(before):]),
            "Escape published a cancelled drag")
    before = complete_serial_lines(d.uart.read_bytes())
    d.move(440,352);d.button(True);d.move(*task);d.button(False)
    wait(d,gesture,seconds=120,occurrence=1+sum(l.startswith(gesture) for l in before))
    picker = b"STYLEOS DD133 PICKER READY"
    wait(d,picker,seconds=120,occurrence=1+sum(l.startswith(picker) for l in before))
    lines=complete_serial_lines(d.uart.read_bytes())[len(before):]
    create=next((l for l in lines if l.startswith(b"STYLEOS DD72 CALL pid="+target+b" ") and b" op=0x000000000000012b " in l and b" status=0x0000000000000000 " in l),None)
    require(create,"restored recipient did not request Save from its own process")
    ident=int(re.search(rb" id=0x([0-9a-f]+)",create)[1],16)
    keys(d,"ret")
    send=result(source,0x126,ident,1);recv=result(target,0x12a,ident,1)
    parked_after(source,send);parked_after(target,recv)
    print("GUEST133 Start launch, Escape before release and empty file to minimized Explorer PASS",flush=True)


def guest_binary_cross_drop(d, b, protected=False, label="binary"):
    """Two real disks, real native processes, ordinary gesture, system Save.
    Only the original binary fixture is imported offline before boot.
    """
    initial_welcome(d); keys(d, "down", "ret")
    if protected:
        view(d, "SECRET"); keys(d, "t", "e", "a", "7", "ret")
    bob = session(wait(d, SESSION, seconds=120))
    require(bob[:2] == b[:2], "wrong cross-volume actor")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)
    target = open_idle_explorer(d, b[1])
    source = open_idle_explorer(d, b[1], another=True)
    require(source != target, "cross-volume source not independent")
    wait(d, b"STYLEOS SHARED132 MOUNT ", seconds=120)
    park = b"STYLEOS TEA70 PARK pid=" + source + b" "
    prefix = b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + source
    for op, key in ((0xc, "ctrl-j"), (2, "6")):
        marker = prefix + f" op=0x{op:016x} status=0x0000000000000000".encode()
        lines = complete_serial_lines(d.uart.read_bytes())
        keys(d, key)
        receipt = wait(d, marker, seconds=120, occurrence=1+sum(l.startswith(marker) for l in lines))
        lines = complete_serial_lines(d.uart.read_bytes())
        count = sum(l.startswith(park) for l in lines[:lines.index(receipt)+1])
        wait(d, park, seconds=120, occurrence=count+1)
    d.screen("binary-cross-source")
    before = complete_serial_lines(d.uart.read_bytes())
    d.click(440,320); d.button(True); d.move(120,220); d.button(False)
    picker = b"STYLEOS DD133 PICKER READY"
    wait(d, picker, seconds=120, occurrence=1+sum(l.startswith(picker) for l in before))
    lines = complete_serial_lines(d.uart.read_bytes())[len(before):]
    create = next((l for l in lines if l.startswith(b"STYLEOS DD72 CALL pid="+target+b" ") and b" op=0x000000000000012b " in l and b" status=0x0000000000000000 " in l), None)
    require(create, "cross-volume recipient did not request Save")
    ident = int(re.search(rb" id=0x([0-9a-f]+)",create)[1],16)
    keys(d, "end")  # Select the separately admitted shared-disk root.
    d.screen("binary-cross-shared-picker")
    keys(d, "ret")
    for pid, op in ((source,0x126),(target,0x12a)):
        marker = b"STYLEOS DD72 CALL pid="+pid+b" "
        deadline = time.monotonic()+180
        receipt = None
        while time.monotonic()<deadline and d.proc.poll() is None:
            lines = complete_serial_lines(d.uart.read_bytes())
            for line in lines[len(before):]:
                if not line.startswith(marker): continue
                fields = dict(re.findall(rb"([a-z]+)=0x([0-9a-f]+)",line))
                if all(int(fields.get(k,b"-1"),16)==v for k,v in ((b"op",op),(b"id",ident),(b"status",0),(b"result",1))):
                    receipt=line; break
            if receipt: break
            time.sleep(.05)
        require(receipt, "missing authenticated cross-volume terminal receipt")
        park = b"STYLEOS TEA70 PARK pid="+pid+b" "
        count = sum(l.startswith(park) for l in lines[:lines.index(receipt)+1])
        wait(d, park, seconds=120, occurrence=count+1)
    keys(d, "ctrl-alt-q"); view(d, "APPS_LOGOUT"); keys(d, "ret")
    explorer_transition(d, "LOGOUT", source, bob[2]); explorer_transition(d, "LOGOUT", target, bob[2])
    welcome_ordinal(d, 3, 0)
    wait(d, b"STYLEOS SHARED132 RETIRED", seconds=120)
    print(f"GUEST133 {label} cross-volume Deep Drop via real picker and two authenticated receipts PASS",flush=True)


def catalog_refresh_ready(lines, pid):
    """A pre-F5 park is not completion of the requested refresh."""
    delivered = b"STYLEOS TEA70 INPUT-COUNTS pid=" + pid + b" "
    frame = b"STYLEOS NATIVE FRAME pid=" + pid + b" "
    park = b"STYLEOS TEA70 PARK pid=" + pid + b" "
    wake = b"STYLEOS TEA70 WAKE pid=" + pid + b" "
    state = 0
    for line in lines:
        if line.startswith(delivered) and line.endswith(b" kind=0x0000000000000001 code=0x000000000000003f"):
            state = 1
        elif state >= 1 and line.startswith(frame):
            state = 2 if b" status=0x0000000000000000 " in line else 1
        elif state == 2 and line.startswith(park):
            state = 3
        elif state == 3 and line.startswith(wake):
            state = 2
    return state == 3


def catalog_live_input(lines, pid, gen, code):
    """Ordinary clients poll nonblocking INPUT, not the approved PARK path."""
    prefix = b"STYLEOS TEA70 INPUT-COUNTS pid=" + pid + b" gen=" + gen + b" "
    terminal = b"STYLEOS NATIVE TERMINAL pid=" + pid + b" gen=" + gen + b" "
    suffix = f" kind=0x0000000000000001 code=0x{code:016x}".encode()
    return (any(line.startswith(prefix) and line.endswith(suffix) for line in lines)
            and not any(line.startswith(terminal) for line in lines))


def catalog_exit_ready(lines, pid, gen, root, code=0x10, require_ack=False):
    """Require the actual close input and exact successfully retired identity."""
    input_prefix = b"STYLEOS TEA70 INPUT-COUNTS pid=" + pid + b" gen=" + gen + b" "
    terminal = b"STYLEOS NATIVE TERMINAL pid=" + pid + b" gen=" + gen + b" root=" + root
    release = b"STYLEOS PM132 ROOT RELEASE "
    ack_prefix = b"STYLEOS TEA133 CLOSE ACK pid=" + pid + b" gen=" + gen + b" root=" + root + b" request="
    q = freed = ack = False
    for line in lines:
        if line.startswith(input_prefix) and line.endswith(f" kind=0x0000000000000001 code=0x{code:016x}".encode()):
            q = True
        elif q and line.startswith(ack_prefix) and re.fullmatch(re.escape(ack_prefix)+rb"0x[0-9a-f]{16} decision=0x0000000000000001", line):
            ack = line[len(ack_prefix):len(ack_prefix)+18] != b"0x0000000000000000"
        elif q and line.startswith(release) and b" root=" + root + b" " in line:
            freed = not require_ack or ack
        elif line.startswith(terminal + b" "):
            return q and freed and line == terminal + b" state=0x0000000000000004"
    return False


def catalog_wait_until(d, start, predicate, label):
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        lines = complete_serial_lines(d.uart.read_bytes())
        for line in lines[start:]:
            require(b" FAIL " not in line, line.decode(errors="replace"))
        if predicate(lines[start:]):
            return
        if d.proc.poll() is not None:
            break
        time.sleep(.05)
    print(d.uart.read_bytes()[-12000:].decode(errors="replace"), flush=True)
    raise RuntimeError(label)


def guest_catalog_install(d, b, protected=False, expected_signed=True):
    initial_welcome(d); keys(d, "down", "ret")
    if protected:
        view(d, "SECRET"); keys(d, "t", "e", "a", "7", "ret")
    bob = session(wait(d, SESSION, seconds=120))
    require(bob[:2] == b[:2], "wrong catalog actor")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)
    pid = open_idle_explorer(d, b[1])
    park = b"STYLEOS TEA70 PARK pid=" + pid + b" "
    prefix = b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + pid
    for op, key in ((0xc, "ctrl-j"), (2, "6")):
        marker = prefix + f" op=0x{op:016x} status=0x0000000000000000".encode()
        lines = complete_serial_lines(d.uart.read_bytes())
        keys(d, key)
        receipt = wait(d, marker, seconds=120, occurrence=1+sum(l.startswith(marker) for l in lines))
        lines = complete_serial_lines(d.uart.read_bytes())
        count = sum(l.startswith(park) for l in lines[:lines.index(receipt)+1])
        wait(d, park, seconds=120, occurrence=count+1)
    review = b"STYLEOS TEA133 REVIEW status=0x0000000000000000"
    install = b"STYLEOS TEA133 INSTALL status="
    keys(d, "ret"); wait(d, review, seconds=120)
    signature = b"STYLEOS TEA133 SIGNATURE VALID (publisher unverified)"
    if expected_signed:
        wait(d, signature, seconds=120)
    d.screen("catalog-review")
    keys(d, "ret", "esc"); wait(d, b"STYLEOS TEA133 CANCEL", seconds=120)
    require(not any(l.startswith(install) for l in complete_serial_lines(d.uart.read_bytes())), "cancel or Enter repetition installed package")
    keys(d, "ret"); wait(d, review, seconds=120, occurrence=2)
    d.screen("catalog-confirm")
    keys(d, "ctrl-ret"); wait(d, install+b"0x0000000000000000", seconds=120)
    if not expected_signed:
        require(signature not in d.uart.read_bytes(), "unsigned package reported a valid signature")
    d.screen("catalog-installed")
    keys(d, "esc")
    before = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "f5")
    catalog_wait_until(d, before, lambda lines: catalog_refresh_ready(lines, pid),
                       "Explorer did not complete F5 and return to input wait")
    keys(d, "ctrl-alt-q"); view(d, "APPS_LOGOUT"); keys(d, "ret")
    explorer_transition(d, "LOGOUT", pid, bob[2]); welcome_ordinal(d, 3, 0)
    print("GUEST133 protected catalog UI: review, repeated Enter refusal, cancel, explicit install, logout PASS", flush=True)


def catalog_open_external(d, b, protected=False):
    """Cold boot, real Start menu selection, external native process frame."""
    initial_welcome(d); keys(d, "down", "ret")
    if protected:
        view(d, "SECRET"); keys(d, "t", "e", "a", "7", "ret")
    bob = session(wait(d, SESSION, seconds=120))
    require(bob[:2] == b[:2], "wrong catalog launch actor")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)
    frame = d.screen("catalog-launch-desktop")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(60, frame.h - 28); view(d, "START")
    d.click(100, frame.h - 138)
    wait(d, b"STYLEOS START132 APPS", seconds=120)
    marker = b"STYLEOS TEA133 CATALOG ENTRY ordinal=0x0000000000000000 "
    wait(d, marker, seconds=120)
    # One combined list: four built-ins followed by the installed app.
    d.screen("catalog-launch-menu")
    keys(d, "up", "ret")
    receipt = wait(d, b"STYLEOS TEA133 CATALOG LAUNCH ", seconds=120)
    pid = re.search(rb"pid=(0x[0-9a-f]+)", receipt)[1]
    require(receipt.endswith(f"session=0x{bob[2]:016x}".encode()), "launch crossed user session")
    launch = wait(d, b"STYLEOS TEA69 LAUNCHED pid=" + pid + b" ", seconds=120)
    match = re.fullmatch(rb"STYLEOS TEA69 LAUNCHED pid=" + pid + rb" gen=(0x[0-9a-f]+) root=(0x[0-9a-f]+) window=0x[0-9a-f]+", launch)
    require(match, "missing exact launched process identity")
    gen, root = match.groups()
    owner = b"STYLEOS TEA133 PACKAGE OWNER pid=" + pid + b" gen=" + gen + b" root=" + root
    require(owner in d.uart.read_bytes().splitlines(), "missing verified installed package association")
    require(d.uart.read_bytes().splitlines().count(b"STYLEOS CAPSULE133 QUEUE-READY") == 1,
            "missing or duplicate installed Capsule queue initialization")
    frame_receipt = wait(d, b"STYLEOS NATIVE FRAME pid=" + pid + b" gen=" + gen + b" root=" + root + b" ", seconds=120)
    require(b" status=0x0000000000000000 " in frame_receipt and frame_receipt.endswith(b" first=0x00000000002579a1"), "external package did not render its own frame")
    d.screen("catalog-launch-frame")
    return bob, pid, gen, root, frame


def guest_capsule_consent(d, pid, gen, root, restored=False):
    """Real external process, actual trap/consent and validated receipt.
    Flat-installed app must not acquire restored data even after approval.
    No injected or synthetic Capsule filesystem contents in this test.
    """
    identity = b" pid=" + pid + b" gen=" + gen + b" root=" + root
    shown = b"STYLEOS CAPSULE133 REVIEW SHOWN id="
    decision = b"STYLEOS CAPSULE133 DECISION id="
    receipt = b"STYLEOS CAPSULE133 WIRE TAKE" + identity + b" request="
    for ordinal, approve, color, status in ((1, False, 0x367aa2, 8), (2, True, 0x57b675 if restored else 0x357a52, 0 if restored else 2)):
        before = len(complete_serial_lines(d.uart.read_bytes()))
        d.click(150,145); keys(d,"c")
        line = wait(d, shown, seconds=120, occurrence=1 if ordinal==1 else 2)
        match = re.fullmatch(re.escape(shown)+rb"([0-9]+) page=0 last=0",line)
        require(match, "Capsule review must begin with a nonfinal rendered path page")
        token=match[1]
        d.screen(f"capsule-consent-{ordinal}-first")
        keys(d,"ret","ctrl-ret")
        require(not any(l.startswith(decision+token+b" ") for l in complete_serial_lines(d.uart.read_bytes())[before:]),"nonfinal page or plain Enter approved")
        if approve:
            keys(d,"right")
            wait(d,shown+token+b" page=32 last=1",seconds=120)
            d.screen("capsule-consent-last")
            keys(d,"ctrl-ret")
        else:
            keys(d,"esc")
        wait(d,decision+token+f" approve={int(approve)} status=0".encode(),seconds=120)
        request=f"0x{int(token):016x}".encode()
        wait(d,receipt+request+f" status=0x{status:016x} bytes=0x{12 if status==0 else 0:016x}".encode(),seconds=120)
        catalog_wait_until(d,before,lambda lines: any(l.startswith(b"STYLEOS NATIVE FRAME"+identity+b" ") and l.endswith(f" first=0x{color:016x}".encode()) and b" status=0x0000000000000000 " in l for l in lines),"external process did not validate the exact Capsule receipt and unchanged output tail")
    print("GUEST133 Capsule SDK: actual external caller, invalid spans, paged local review, plain/early Enter refusal, cancel, " + ("restored exact read" if restored else "approved flat-scope denial") + ", one-shot receipt and intact output tail PASS",flush=True)


def guest_capsule_write_or_cold_read(d,pid,gen,root,write):
    """Independent proof of actual write, no overwrite and cold readback."""
    identity=b" pid="+pid+b" gen="+gen+b" root="+root
    shown=b"STYLEOS CAPSULE133 REVIEW SHOWN id="
    decision=b"STYLEOS CAPSULE133 DECISION id="
    receipt=b"STYLEOS CAPSULE133 WIRE TAKE"+identity+b" request="
    cases=(("w",False,8,0x667aa2,0),("w",True,0,0x65b675,0),
           ("w",True,2,0x657a52,0)) if write else (("r",True,0,0x75b675,16),)
    for ordinal,(key,approve,status,color,copied) in enumerate(cases,1):
        lines=complete_serial_lines(d.uart.read_bytes());before=len(lines)
        occurrence=1+sum(l.startswith(shown) for l in lines)
        d.click(150,145);keys(d,key)
        line=wait(d,shown,seconds=120,occurrence=occurrence)
        match=re.fullmatch(re.escape(shown)+rb"([0-9]+) page=0 last=0",line)
        require(match,"write/read review did not start at first page");token=match[1]
        d.screen(f"capsule-{'write' if write else 'cold-read'}-{ordinal}-first")
        keys(d,"ret","ctrl-ret")
        require(not any(l.startswith(decision+token+b" ") for l in complete_serial_lines(d.uart.read_bytes())[before:]),"incomplete write/read consent")
        if approve:
            keys(d,"right");wait(d,shown+token+b" page=32 last=1",seconds=120)
            d.screen(f"capsule-{'write' if write else 'cold-read'}-{ordinal}-last");keys(d,"ctrl-ret")
        else:keys(d,"esc")
        wait(d,decision+token+f" approve={int(approve)} status=0".encode(),seconds=120)
        request=f"0x{int(token):016x}".encode()
        wait(d,receipt+request+f" status=0x{status:016x} bytes=0x{copied:016x}".encode(),seconds=120)
        catalog_wait_until(d,before,lambda lines: any(l.startswith(b"STYLEOS NATIVE FRAME"+identity+b" ") and l.endswith(f" first=0x{color:016x}".encode()) and b" status=0x0000000000000000 " in l for l in lines),"missing exact write/read receipt proof frame")
    print("GUEST133 Capsule SDK: "+("cancelled create, exact copied input write, duplicate create denied" if write else "cold fresh-process exact readback of committed data")+", one-shot receipt and intact output tail PASS",flush=True)


def guest_capsule_write(d,b,protected=False):
    bob,pid,gen,root,frame=catalog_open_external(d,b,protected)
    guest_capsule_write_or_cold_read(d,pid,gen,root,True)
    before=len(complete_serial_lines(d.uart.read_bytes()))
    keys(d,"ctrl-alt-q");view(d,"CLOSE_APPS");keys(d,"ret")
    catalog_wait_until(d,before,lambda lines: catalog_exit_ready(lines,pid,gen,root,0x3e,require_ack=True),"write fixture did not close normally")
    wait(d,b"STYLEOS USER CLOSE_APPS132 COMPLETE action=0x0000000000000002",seconds=120)
    welcome_ordinal(d,3,0)


def guest_catalog_launch(d, b, protected=False, restored=False):
    bob, pid, gen, root, frame = catalog_open_external(d, b, protected)
    # A third-party client is not admitted to the historical blocking-input
    # registry. Prove real input delivery instead of waiting for a PARK that
    # cannot occur. Also prove that cancellation leaves the same app alive.
    before = len(complete_serial_lines(d.uart.read_bytes()))
    d.click(150, 145); keys(d, "a")
    catalog_wait_until(d, before, lambda lines: catalog_live_input(lines, pid, gen, 0x1e),
                       "external app did not consume initial ordinary input")
    guest_capsule_consent(d,pid,gen,root,restored=restored)
    if restored:guest_capsule_write_or_cold_read(d,pid,gen,root,False)
    before = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "ctrl-alt-q"); view(d, "CLOSE_APPS"); keys(d, "esc")
    wait(d, b"STYLEOS USER CLOSE_APPS132 CANCELLED session=" + f"0x{bob[2]:016x}".encode(), seconds=120)
    after_cancel = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "esc"); d.click(150, 145); keys(d, "a")
    catalog_wait_until(d, after_cancel, lambda lines: catalog_live_input(lines, pid, gen, 0x1e),
                       "cancelled logout did not preserve the external app")
    # The fixture declines the next request after receiving D. The app must
    # remain alive and the exact pending action must be cancelled by SDK.
    start = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "d")
    catalog_wait_until(d, start, lambda lines: catalog_live_input(lines, pid, gen, 0x20),
                       "external app did not consume decline fixture input")
    keys(d, "ctrl-alt-q"); view(d, "CLOSE_APPS", 2)
    require(not any(l.startswith(b"STYLEOS TEA133 CLOSE REQUEST") for l in complete_serial_lines(d.uart.read_bytes())[before:]), "cancel sent close request")
    keys(d, "ret")
    wait(d, b"STYLEOS USER CLOSE_APPS132 ABORTED", seconds=120)
    ack = b"STYLEOS TEA133 CLOSE ACK pid="+pid+b" gen="+gen+b" root="+root+b" request="
    rejected = [line for line in complete_serial_lines(d.uart.read_bytes())[start:] if re.fullmatch(re.escape(ack)+rb"0x[0-9a-f]{16} decision=0x0000000000000002", line)]
    require(len(rejected)==1, "missing exact SDK decline")
    rejected_token = rejected[0][len(ack):len(ack)+18]
    before = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "esc"); d.click(150,145); keys(d, "a")
    catalog_wait_until(d, before, lambda lines: catalog_live_input(lines, pid, gen, 0x1e),
                       "SDK decline did not preserve the same external process")
    before = len(complete_serial_lines(d.uart.read_bytes()))
    keys(d, "ctrl-alt-q"); view(d, "CLOSE_APPS", 3); keys(d, "ret")
    wait(d, b"STYLEOS TEA133 CLOSE REQUEST pid="+pid+b" session="+f"0x{bob[2]:016x}".encode()+b" status=0x0000000000000000", seconds=120, occurrence=2)
    catalog_wait_until(d, before, lambda lines: catalog_exit_ready(lines, pid, gen, root, 0x3e, require_ack=True),
                       "external app did not consume close and exit normally with exact root release")
    accepted = [line for line in complete_serial_lines(d.uart.read_bytes())[before:] if re.fullmatch(re.escape(ack)+rb"0x[0-9a-f]{16} decision=0x0000000000000001", line)]
    require(len(accepted)==1 and accepted[0][len(ack):len(ack)+18]!=rejected_token, "SDK reused previous request")
    wait(d, b"STYLEOS USER CLOSE_APPS132 COMPLETE action=0x0000000000000002", seconds=120)
    welcome_ordinal(d, 3, 0)
    keys(d, "down", "ret")
    if protected:
        view(d, "SECRET", 2); keys(d, "t", "e", "a", "7", "ret")
    reopened = session(wait(d, SESSION, seconds=120, occurrence=2))
    require(reopened[:2] == b[:2] and reopened[2] != bob[2], "automatic logout did not return to same account with new session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120)
    # Login resets the guest cursor; QMP relative motion must use that origin.
    frame = d.screen("catalog-reopened-desktop")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    # Remove through the same list, with separate review and explicit consent.
    d.click(60, frame.h - 28); view(d, "START", 2)
    d.click(100, frame.h - 138)
    wait(d, b"STYLEOS START132 APPS", seconds=120, occurrence=2)
    keys(d, "up", "delete")
    review = b"STYLEOS START132 REMOVE REVIEW"
    remove = b"STYLEOS TEA133 REMOVE status="
    wait(d, review, seconds=120)
    d.screen("catalog-remove-review")
    keys(d, "ret", "esc")
    wait(d, b"STYLEOS START132 APPS", seconds=120, occurrence=3)
    require(not any(l.startswith(remove) for l in complete_serial_lines(d.uart.read_bytes())), "cancel or unselected Enter removed package")
    keys(d, "up", "delete"); wait(d, review, seconds=120, occurrence=2)
    keys(d, "up", "ret")
    wait(d, remove+b"0x0000000000000000", seconds=120)
    wait(d, b"STYLEOS START132 APPS", seconds=120, occurrence=4)
    d.screen("catalog-removed")
    keys(d, "esc", "esc", "ctrl-alt-q"); welcome_ordinal(d, 5, 0)
    print("GUEST133 external installed app cold Start launch, authenticated process frame, SDK decline/save, automatic logout, remove/cancel PASS", flush=True)



def guest_catalog_terminal(d, a, b, action, protected=False):
    """Live ordinary app, cooperative close, then the original terminal action."""
    bob, pid, gen, root, frame = catalog_open_external(d, b, protected)
    before = len(complete_serial_lines(d.uart.read_bytes()))
    d.click(150, 145); keys(d, "a")
    catalog_wait_until(d, before, lambda lines: catalog_live_input(lines, pid, gen, 0x1e),
                       "external app did not consume input before terminal action")
    before = len(complete_serial_lines(d.uart.read_bytes()))
    if action == 4:
        keys(d, "ctrl-alt-s")
    else:
        d.click(60, frame.h - 28); view(d, "START", 2)
        keys(d, "up", "ret")
        wait(d, b"STYLEOS START132 POWER", seconds=120)
        if action == 5:
            keys(d, "down")
        keys(d, "ret")
    view(d, "CLOSE_APPS"); d.screen("catalog-terminal-review"); keys(d, "ret")
    wait(d, b"STYLEOS TEA133 CLOSE REQUEST pid="+pid+b" session="+f"0x{bob[2]:016x}".encode()+b" status=0x0000000000000000", seconds=120)
    catalog_wait_until(d, before, lambda lines: catalog_exit_ready(lines, pid, gen, root, 0x3e, require_ack=True),
                       "terminal action did not obtain exact normal process retirement")
    wait(d, b"STYLEOS USER CLOSE_APPS132 COMPLETE action="+f"0x{action:016x}".encode(), seconds=120)
    if action == 4:
        welcome_ordinal(d, 3, 0); keys(d, "ret")
        alice = session(wait(d, SESSION, seconds=120, occurrence=2))
        require(alice[:2] == a[:2] and alice[2] != bob[2], "switch did not select distinct authenticated profile")
        wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120)
        d.screen("catalog-switched-desktop")
        keys(d, "ctrl-alt-q"); welcome_ordinal(d, 4, 0)
    else:
        if action == 5:
            view(d, "POWEROFF"); d.screen("catalog-poweroff-confirm"); keys(d, "ret")
        marker = b"STYLEOS S863 POWEROFF REQUEST Q35" if action == 5 else b"STYLEOS S863 RESET REQUEST Q35"
        wait(d, marker, seconds=120)
        require(d.proc.wait(timeout=120) == 0, "guest terminal action did not exit cleanly")
    print(f"GUEST133 live external app cooperative close and original terminal action {action} PASS", flush=True)


def portable_capsule_fixture(external, output):
    # Host-produced portable archive only; the installed OS must independently
    # verify, review and install it. No protected catalog is preseeded.
    def record(kind, flags, name, data=b""):
        name=name.encode("utf-8")
        return struct.pack("<IIQQ",kind,flags,len(name),len(data))+name+data
    payload=b"".join((record(1,0,"External.tea",external.read_bytes()),
        record(4,1,"projects"),record(4,1,"projects/independent"),
        record(4,0,"projects/independent/external-document.txt",b"capsule-data")))
    header=b"STYCAP02"+struct.pack("<IIQQ",2,0x8664,4,len(payload))+hashlib.sha512(payload).digest()
    require(len(header)==96,"wrong portable fixture header")
    with tempfile.TemporaryDirectory(prefix="capsule-guest-sign-") as temp:
        path=Path(temp);key=path/"key.pem";message=path/"message";sig=path/"sig"
        subprocess.run(["openssl","genpkey","-algorithm","ED25519","-out",str(key)],check=True)
        message.write_bytes(header)
        subprocess.run(["openssl","pkeyutl","-sign","-rawin","-inkey",str(key),"-in",str(message),"-out",str(sig)],check=True)
        output.write_bytes(header+sig.read_bytes()+payload+raw_public(key))


def guest_capsule_import(d,b,protected=False,review_pages=((1,0),(2,0),(3,0),(3,32))):
    initial_welcome(d);keys(d,"down","ret")
    if protected:
        view(d,"SECRET");keys(d,"t","e","a","7","ret")
    bob=session(wait(d,SESSION,seconds=120));require(bob[:2]==b[:2],"wrong Capsule actor")
    wait(d,b"STYLEOS DESKTOP READY",seconds=120);pid=open_idle_explorer(d,b[1])
    park=b"STYLEOS TEA70 PARK pid="+pid+b" ";prefix=b"STYLEOS SYSTEM EXPLORER RECEIPT pid="+pid
    for op,key in ((0xc,"ctrl-j"),(2,"6")):
        marker=prefix+f" op=0x{op:016x} status=0x0000000000000000".encode()
        lines=complete_serial_lines(d.uart.read_bytes());keys(d,key)
        receipt=wait(d,marker,seconds=120,occurrence=1+sum(l.startswith(marker) for l in lines))
        lines=complete_serial_lines(d.uart.read_bytes());count=sum(l.startswith(park) for l in lines[:lines.index(receipt)+1])
        wait(d,park,seconds=120,occurrence=count+1)
    review=b"STYLEOS CAPSULE133 IMPORT REVIEW status=0x0000000000000000"
    shown=b"STYLEOS CAPSULE133 IMPORT PAGE token=";commit=b"STYLEOS CAPSULE133 IMPORT COMMIT status="
    for attempt in (1,2):
        start=len(complete_serial_lines(d.uart.read_bytes()))
        keys(d,"ret")
        def reviewed(log):
            for line in log:
                if line.startswith(b"STYLEOS CAPSULE133 IMPORT REVIEW status="):
                    require(line.startswith(review),"Capsule import refused: "+line.decode(errors="replace"))
                    return True
            return False
        try:
            catalog_wait_until(d,start,reviewed,"missing Capsule import review")
        except RuntimeError:
            d.screen(f"capsule-import-{attempt}-refusal")
            raise
        first=wait(d,shown,seconds=120,occurrence=attempt)
        token=re.fullmatch(re.escape(shown)+rb"(0x[0-9a-f]{16}) record=0x0000000000000000 offset=0x0000000000000000",first)
        require(token,"wrong first import page");token=token[1]
        d.screen(f"capsule-import-{attempt}-first");keys(d,"ret","ctrl-ret")
        require(not any(l.startswith(commit) for l in complete_serial_lines(d.uart.read_bytes())),"early consent imported capsule")
        if attempt==1:
            keys(d,"esc");wait(d,b"STYLEOS CAPSULE133 IMPORT CANCEL",seconds=120);continue
        for record,offset in review_pages:
            keys(d,"right");wait(d,shown+token+f" record=0x{record:016x} offset=0x{offset:016x}".encode(),seconds=120)
            if (record,offset)!=review_pages[-1]:
                keys(d,"ctrl-ret");require(not any(l.startswith(commit) for l in complete_serial_lines(d.uart.read_bytes())),"incomplete review imported capsule")
        d.screen("capsule-import-final");keys(d,"ctrl-ret");wait(d,commit+b"0x0000000000000000",seconds=120)
        keys(d,"esc")
    before=len(complete_serial_lines(d.uart.read_bytes()));keys(d,"f5")
    catalog_wait_until(d,before,lambda lines:catalog_refresh_ready(lines,pid),"Explorer did not rebind after Capsule import")
    keys(d,"ctrl-alt-q");view(d,"APPS_LOGOUT");keys(d,"ret");explorer_transition(d,"LOGOUT",pid,bob[2]);welcome_ordinal(d,3,0)
    print("GUEST133 Capsule actual selected-file import: cancel, exact rendered pages, early approval refusal, commit and Explorer rebind PASS",flush=True)


def catalog_fixture(out, external):
    # A disposable real graphical app, not shipped in the OS. Use the existing
    # native fixture builder, add the current ABI's writable zero-fill segment.
    folder = out / "catalog-fixture"; folder.mkdir()
    make_native_fixture(folder, 0, "External", 0x2579a1, frame_size=(640, 400), close_on_alt_f4=True, close_ack=True, capsule_probe=True)
    elf = folder / "External.elf"
    blob = bytearray(elf.read_bytes()); require(len(blob) <= 8192, "fixture code extent")
    blob.extend(bytes(8192-len(blob)))
    struct.pack_into("<H", blob, 56, 2)
    struct.pack_into("<IIQQQQQQ", blob, 120, 1, 6, 8192, 0x12000000, 0, 0, 4096, 4096)
    elf.write_bytes(blob)
    pack(external, elf, "local.guest133", "Guest test application", "1.0.0", "x86_64")


def guest_text_object_drop(d, b, text, protected=False):
    """Transfer actual preview text to a shipping Explorer search field.
    The typed reference and the dropped text must render identically; no
    keyboard entry into the recipient is used between the offer and proof.
    """
    initial_welcome(d); keys(d, "down", "ret")
    if protected:
        view(d, "SECRET"); keys(d, "t", "e", "a", "7", "ret")
    bob = session(wait(d, SESSION, seconds=120))
    require(bob[:2] == b[:2], "wrong text-object actor")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)

    def lines():
        return complete_serial_lines(d.uart.read_bytes())

    def park_after(pid, action):
        marker = b"STYLEOS TEA70 PARK pid=" + pid + b" "
        n = sum(l.startswith(marker) for l in lines())
        action()
        wait(d, marker, seconds=120, occurrence=n+1)

    def downloads(pid):
        prefix = b"STYLEOS SYSTEM EXPLORER RECEIPT pid=" + pid
        for op, key in ((0xc, "ctrl-j"), (2, "6")):
            marker = prefix + f" op=0x{op:016x} status=0x0000000000000000".encode()
            n = sum(l.startswith(marker) for l in lines())
            park_after(pid, lambda: keys(d, key))
            wait(d, marker, seconds=120, occurrence=n+1)

    def field(frame):
        # Primary window (80,80); search input rect (196,140,420,28).
        require(frame.w >= 696 and frame.h >= 248, "clipped primary search field")
        return b"".join(frame.pixels[3*(y*frame.w+276):3*(y*frame.w+696)]
                        for y in range(220,248))

    target = open_idle_explorer(d, b[1]); downloads(target)
    park_after(target, lambda: keys(d, "ctrl-f"))
    empty = field(d.screen("text-empty"))
    for c in text.decode("ascii"):
        park_after(target, lambda c=c: keys(d, "dot" if c == "." else c))
    reference = field(d.screen("text-keyboard-reference"))
    require(reference != empty, "typing did not change search field")
    park_after(target, lambda: keys(d, "esc"))
    park_after(target, lambda: keys(d, "ctrl-f"))
    require(field(d.screen("text-reset")) == empty, "search reset not empty")

    source = open_idle_explorer(d, b[1], another=True)
    require(source != target, "text source is not independent")
    downloads(source)
    # Downloads contains the previously verified binary fixture and the
    # new zz-text133.txt source. Select the second row, then open preview.
    park_after(source, lambda: d.click(440, 352))
    park_after(source, lambda: keys(d, "ret"))
    d.screen("text-source-preview")
    before = len(lines())
    d.move(440, 334); d.button(True); d.move(120, 220); d.button(False)
    marker = b"STYLEOS DD72 CALL pid=" + source + b" "
    deadline = time.monotonic() + 120
    ident = 0
    while time.monotonic() < deadline and d.proc.poll() is None:
        for line in lines()[before:]:
            if not line.startswith(marker): continue
            f = dict(re.findall(rb"([a-z]+)=0x([0-9a-f]+)", line))
            if int(f.get(b"op", b"-1"),16) == 0x110 and int(f.get(b"status", b"-1"),16) == 0:
                ident = int(f[b"result"],16); break
        if ident: break
        time.sleep(.05)
    require(ident, "preview did not publish an authenticated text offer")
    # Focus the recipient through its exposed strip. Pending text is not
    # inserted until the user expressly accepts it with Enter.
    park_after(target, lambda: d.click(120, 220))
    require(field(d.screen("text-before-consent")) == empty, "text inserted without consent")
    park_after(target, lambda: keys(d, "ret"))
    calls = []
    for line in lines()[before:]:
        if not line.startswith(b"STYLEOS DD72 CALL pid=" + target + b" "): continue
        f = dict(re.findall(rb"([a-z]+)=0x([0-9a-f]+)", line))
        if int(f.get(b"id", b"-1"),16) == ident and int(f.get(b"status", b"-1"),16) == 0:
            calls.append((int(f[b"op"],16), int(f[b"result"],16)))
    require(calls == [(0x111,0),(0x112,len(text)),(0x113,0)], "wrong text accept/read/finish sequence")
    actual = field(d.screen("text-after-drop"))
    require(actual == reference and actual != empty, "dropped query differs from typed reference")
    print("GUEST133 independent text offer, explicit consent, exact search-field rendering and byte count PASS",flush=True)
    keys(d, "ctrl-alt-q"); view(d, "APPS_LOGOUT"); keys(d, "ret")
    explorer_transition(d, "LOGOUT", source, bob[2]); explorer_transition(d, "LOGOUT", target, bob[2])
    welcome_ordinal(d, 3, 0)


def explorer_transition(d, action, pid, sid):
    marker = b"STYLEOS USER EXPLORER132 " + action.encode() + b" pid=" + pid + f" session=0x{sid:016x}".encode()
    require(wait(d, marker, seconds=120) == marker, "wrong parked Explorer identity")


def close_resumed_explorer(d, pid):
    # F7 must focus the existing native process, not launch a replacement.
    before = complete_serial_lines(d.uart.read_bytes())
    focused = b"STYLEOS SYSTEM EXPLORER FOCUSED"
    keys(d, "f7")
    wait(d, focused, seconds=120, occurrence=1 + sum(l.startswith(focused) for l in before))
    keys(d, "esc")
    wait(d, b"STYLEOS TEA69 RETIRED pid=" + pid + b" ", seconds=120)
    after = complete_serial_lines(d.uart.read_bytes())
    require(not any(l.startswith(b"STYLEOS TEA69 LAUNCHED ") for l in after[len(before):]),
            "return to profile launched a replacement Explorer")


def fresh(d, protected=False):
    wait(d, b"STYLEOS ATA48 SECTOR IO READY", seconds=120)
    view(d, "CHOICE"); keys(d, "2")
    view(d, "CHOICE", 2); keys(d, "2")
    view(d, "FIELD"); keys(d, "d", "e", "ret")
    view(d, "FIELD", 2); keys(d, "0", "ret")
    view(d, "FIELD", 3); keys(d, "a", "l", "i", "c", "e", "ret")
    view(d, "PROTECTION"); keys(d, "1")
    view(d, "CONFIRM"); d.screen("setup-confirm"); keys(d, "ret")
    wait(d, b"STYLEOS FIRST USER132 READY", seconds=180)
    view(d, "WELCOME"); d.screen("welcome-first"); keys(d, "ret")
    a = session(wait(d, SESSION, seconds=120))
    wait(d, b"STYLEOS DESKTOP READY", seconds=120); d.screen("desktop-first")
    private_file(d, a[1], False, "alice-create")
    keys(d, "ctrl-alt-l")
    view(d, "LOCK"); d.screen("locked-first"); keys(d, "ret")
    require(session(wait(d, SESSION, seconds=120, occurrence=2)) == a, "unlock changed identity")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120)
    keys(d, "ctrl-alt-q")
    view(d, "WELCOME", 2); keys(d, "insert")
    view(d, "FIELD", 4); keys(d, "b", "o", "b", "ret")
    view(d, "ROLE"); keys(d, "1")
    view(d, "PROTECTION", 2); keys(d, "2" if protected else "1")
    if protected:
        view(d, "SECRET"); keys(d, "t", "e", "a", "7", "ret")
        view(d, "SECRET", 2); keys(d, "t", "e", "a", "7", "ret")
    view(d, "CONFIRM", 2); keys(d, "ret")
    wait(d, b"STYLEOS USER CREATE132 OK", seconds=180)
    view(d, "NOTICE"); keys(d, "ret")
    view(d, "WELCOME", 3); keys(d, "down")
    view(d, "WELCOME", 4); d.screen("welcome-second"); keys(d, "ret")
    if protected:
        view(d, "SECRET", 3); keys(d, "t", "e", "a", "7", "ret")
    b = session(wait(d, SESSION, seconds=120, occurrence=3))
    require(a[0] != b[0] and a[1] != b[1] and a[2] != b[2], "second user did not get distinct session/profile")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=2); d.screen("desktop-second")
    private_file(d, b[1], False, "bob-create")
    if protected:
        keys(d, "ctrl-alt-l")
        view(d, "SECRET", 4); d.screen("protected-lock"); keys(d, "esc")
        view(d, "SECRET", 5); keys(d, "t", "e", "a", "7", "ret")
        require(session(wait(d, SESSION, seconds=120, occurrence=4)) == b,
                "protected unlock changed identity")
        wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=3)
    keys(d, "ctrl-alt-q")
    view(d, "WELCOME", 5)
    frame = d.screen("welcome-restart")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(950 * frame.w // 1024, 706 * frame.h // 768)
    view(d, "RESTART"); keys(d, "ret")
    # -no-reboot means the genuine guest reset terminates the VM. Do not
    # use a host reset to conceal a failed guest reset implementation.
    require(d.proc.wait(timeout=120) == 0, "guest reset did not exit cleanly")
    require(b"STYLEOS S863 RESET REQUEST Q35" in complete_serial_lines(d.uart.read_bytes()), "no guest restart receipt")
    return a, b


def welcome_ordinal(d, count, ordinal):
    line = view(d, "WELCOME", count)
    match = re.fullmatch(VIEW + rb"WELCOME ordinal=0x([0-9a-fA-F]+)", line)
    require(match and int(match[1], 16) == ordinal, "wrong account chooser ordinal")


def initial_welcome(d):
    try:
        wait(d, b"STYLEOS ATA48 SECTOR IO READY", seconds=120)
        welcome_ordinal(d, 1, 0)
    except RuntimeError:
        # Diagnostic only: retain the original failure and deadline.
        # QMP status and disk counters distinguish an exited guest from
        # a live guest stalled in its storage path. No guest memory dump.
        print(f"COLD132 process returncode={d.proc.poll()}", flush=True)
        if d.proc.poll() is None:
            for command in ("query-status", "query-blockstats"):
                try:
                    print(f"COLD132 {command}: {json.dumps(d.call(command))}", flush=True)
                except (RuntimeError, OSError) as exc:
                    print(f"COLD132 {command} unavailable: {exc}", flush=True)
            try:
                # Only instruction/stack/root locations, no general registers
                # or guest memory (which may contain account material).
                for sample in range(2):
                    registers = d.call("human-monitor-command", **{"command-line": "info registers"})
                    locations = re.findall(r"\b(?:RIP|RSP|CR3)=[0-9a-fA-F]+", registers)
                    print(f"COLD132 CPU {sample}: {' '.join(locations)}", flush=True)
                    time.sleep(.25)
            except (RuntimeError, OSError, TypeError) as exc:
                print(f"COLD132 CPU locations unavailable: {exc}", flush=True)
            try:
                d.screen("cold-welcome-failure")
            except (RuntimeError, OSError, ValueError) as exc:
                print(f"COLD132 screenshot unavailable: {exc}", flush=True)
        raise


def cold(d, a, b, protected=False, multi_explorer=False):
    initial_welcome(d)
    # The cold chooser is now rendered before the optional monotonic
    # calibration finishes. Protected operations must still use an actual
    # validated clock (the existing password/retry tests remain unchanged).
    lines = complete_serial_lines(d.uart.read_bytes())
    first_welcome = next(i for i, line in enumerate(lines) if line.startswith(VIEW + b"WELCOME"))
    require(b"STYLEOS S863T POINTER CALIBRATION PENDING" in lines[:first_welcome],
            "installed clock calibration not deferred")
    require(not any(line.startswith(b"STYLEOS S863T EDGE") for line in lines[:first_welcome]),
            "clock calibration delayed initial chooser")
    d.screen("welcome-cold")
    require(not any(l.startswith(VIEW + b"CHOICE") for l in complete_serial_lines(d.uart.read_bytes())), "cold boot restarted setup")
    keys(d, "ret")
    first = session(wait(d, SESSION, seconds=120))
    require(first[:2] == a[:2], "first account/profile not durable")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)
    private_file(d, a[1], True, "alice-cold-duplicate")
    keys(d, "ctrl-alt-q"); view(d, "WELCOME", 2); keys(d, "down")
    view(d, "WELCOME", 3); keys(d, "ret")
    extra = 0
    if protected:
        view(d, "SECRET"); keys(d, "n", "o", "ret")
        wait(d, b"STYLEOS USER AUTH132 DENIED", seconds=120)
        view(d, "NOTICE"); d.screen("wrong-password-denied")
        history = complete_serial_lines(d.uart.read_bytes())
        require(sum(line.startswith(SESSION) for line in history) == 1,
                "wrong password published a session")
        # Respect the genuine first-failure retry delay; do not reset the gate.
        time.sleep(1.2)
        keys(d, "ret"); welcome_ordinal(d, 4, 1); keys(d, "ret")
        view(d, "SECRET", 2); keys(d, "t", "e", "a", "7", "ret")
        extra = 1
    second = session(wait(d, SESSION, seconds=120, occurrence=2))
    require(second[:2] == b[:2], "second account/profile not durable")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120); d.screen("desktop-cold-second")
    private_file(d, b[1], True, "bob-cold-duplicate")
    keys(d, "ctrl-alt-q"); welcome_ordinal(d, 4 + extra, 0)
    # Exercise both chooser directions after a real reboot, and verify
    # that the standard account cannot even start account creation.
    keys(d, "down"); welcome_ordinal(d, 5 + extra, 1)
    keys(d, "up"); welcome_ordinal(d, 6 + extra, 0)
    keys(d, "down"); welcome_ordinal(d, 7 + extra, 1)
    before = complete_serial_lines(d.uart.read_bytes())
    keys(d, "insert")
    view(d, "NOTICE", 1 + extra)
    d.screen("standard-create-denied")
    keys(d, "ret"); welcome_ordinal(d, 8 + extra, 0)
    after = complete_serial_lines(d.uart.read_bytes())
    require(after[:len(before)] == before, "cold serial history changed")
    new = after[len(before):]
    require(not any(line.startswith((SESSION, VIEW + b"FIELD", VIEW + b"ROLE",
                                      b"STYLEOS USER CREATE132 OK")) for line in new),
            "standard account reached privileged account creation or a new session")
    print("GUEST132 cold chooser navigation and standard creation denial PASS", flush=True)
    # Both profiles have ended their earlier sessions. Exercise actual switch
    # (not sign-out) and assert that returning to each keeps its identity.
    count = 8 + extra
    keys(d, "ret")
    alice = session(wait(d, SESSION, seconds=120, occurrence=3))
    require(alice[:2] == a[:2] and alice[2] != first[2], "sign-out did not end previous Alice session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=2)
    frame = d.screen("desktop-before-start")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(60, frame.h - 28)
    view(d, "START")
    d.screen("start-main")
    # Main box starts at h-434; click the profile, then the real flyout.
    d.click(100, frame.h - 400)
    wait(d, b"STYLEOS START132 PROFILE", seconds=120)
    d.screen("start-profile")
    d.click(410, frame.h - 406)
    wait(d, b"STYLEOS START132 PERSONAL", seconds=120)
    d.screen("start-personal")
    keys(d, "esc")
    d.click(100, frame.h - 138)
    wait(d, b"STYLEOS START132 APPS", seconds=120)
    d.screen("start-applications")
    keys(d, "esc")
    d.click(100, frame.h - 98)
    wait(d, b"STYLEOS START132 POWER", seconds=120)
    d.screen("start-power")
    keys(d, "esc")
    d.click(100, frame.h - 400)
    wait(d, b"STYLEOS START132 PROFILE", seconds=120, occurrence=2)
    d.click(410, frame.h - 280)
    view(d, "LOCK", 1)
    frame = d.screen("lock-switch")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(920 * frame.w // 1024, 706 * frame.h // 768)
    wait(d, b"STYLEOS USER LOCK132 SWITCH", seconds=120)
    welcome_ordinal(d, count + 1, 0)
    keys(d, "down"); welcome_ordinal(d, count + 2, 1); keys(d, "ret")
    if protected:
        view(d, "SECRET", 3); keys(d, "t", "e", "a", "7", "ret")
    bob = session(wait(d, SESSION, seconds=120, occurrence=4))
    require(bob[:2] == b[:2] and bob[2] != second[2], "sign-out did not end previous Bob session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=3)
    if multi_explorer:
        # Ordinary text editor creates a nonempty source, not a preseeded fixture.
        close = b"STYLEOS DESKTOP WINDOW CLOSE"
        n = sum(l.startswith(close) for l in complete_serial_lines(d.uart.read_bytes()))
        keys(d, "f3", "ctrl-n", "a", "b", "c", "ctrl-s")
        wait(d, b"SFS129 DOCUMENT SAVE PASS", seconds=180)
        keys(d, "alt-f4"); wait(d, close, seconds=120, occurrence=n+1)
    bpid = open_idle_explorer(d, b[1])
    peer_pid = open_idle_explorer(d, b[1], another=True) if multi_explorer else None
    if peer_pid:
        require(peer_pid != bpid, "second window did not get independent process")
        guest_multi_drop(d, bpid, peer_pid)
    d.screen("bob-explorer-before-switch")
    keys(d, "ctrl-alt-s"); explorer_transition(d, "PARK", bpid, bob[2])
    if peer_pid: explorer_transition(d, "PARK", peer_pid, bob[2])
    welcome_ordinal(d, count + 3, 0); keys(d, "ret")
    require(session(wait(d, SESSION, seconds=120, occurrence=5)) == alice, "switch did not retain Alice session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=4)
    apid = open_idle_explorer(d, a[1]); require(apid != bpid, "shared Explorer process")
    d.screen("alice-explorer-before-switch")
    keys(d, "ctrl-alt-s"); explorer_transition(d, "PARK", apid, alice[2]); welcome_ordinal(d, count + 4, 0)
    keys(d, "down"); welcome_ordinal(d, count + 5, 1); keys(d, "ret")
    if protected:
        view(d, "SECRET", 4); keys(d, "t", "e", "a", "7", "ret")
    require(session(wait(d, SESSION, seconds=120, occurrence=6)) == bob, "switch did not retain Bob session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=5)
    explorer_transition(d, "RESUME", bpid, bob[2])
    if peer_pid: explorer_transition(d, "RESUME", peer_pid, bob[2])
    d.screen("bob-explorer-resumed")
    # Sign out with Bob's Explorer open while Alice's process stays parked.
    keys(d, "ctrl-alt-q"); view(d, "APPS_LOGOUT"); d.screen("logout-confirm"); keys(d, "esc")
    wait(d, b"STYLEOS USER LOGOUT132 CANCELLED", seconds=120)
    before = complete_serial_lines(d.uart.read_bytes())
    require(not any(l.startswith(b"STYLEOS TEA69 RETIRED pid=" + bpid + b" ") for l in before),
            "cancelled logout retired Bob's Explorer")
    if peer_pid:
        require(not any(l.startswith(b"STYLEOS TEA69 RETIRED pid=" + peer_pid + b" ") for l in before), "cancelled logout retired second Explorer")
    keys(d, "ctrl-alt-q"); view(d, "APPS_LOGOUT", 2); keys(d, "ret")
    explorer_transition(d, "LOGOUT", bpid, bob[2])
    if peer_pid:
        explorer_transition(d, "LOGOUT", peer_pid, bob[2])
        print("GUEST133 independent Explorer windows: park, switch, resume, cancelled and confirmed logout PASS", flush=True)
    welcome_ordinal(d, count + 6, 0)
    require(not any(l.startswith(b"STYLEOS TEA69 RETIRED pid=" + apid + b" ")
                    for l in complete_serial_lines(d.uart.read_bytes())), "logout retired Alice's parked Explorer")
    frame = d.screen("parked-restart")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(950 * frame.w // 1024, 706 * frame.h // 768)
    view(d, "RESTART"); keys(d, "ret")
    view(d, "PARKED_RESTART"); d.screen("parked-restart-confirm"); keys(d, "esc")
    view(d, "NOTICE", 2 + extra); keys(d, "ret")
    welcome_ordinal(d, count + 7, 0)
    keys(d, "ret")
    require(session(wait(d, SESSION, seconds=120, occurrence=7)) == alice, "cancelled reset lost parked session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120, occurrence=6)
    explorer_transition(d, "RESUME", apid, alice[2]); d.screen("alice-explorer-resumed")
    print("GUEST132 independent native Explorer processes retained across switch PASS", flush=True)
    keys(d, "ctrl-alt-s"); welcome_ordinal(d, count + 8, 0)
    frame = d.screen("parked-restart-again")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(950 * frame.w // 1024, 706 * frame.h // 768)
    view(d, "RESTART", 2); keys(d, "ret")
    view(d, "PARKED_RESTART", 2); keys(d, "ret")
    explorer_transition(d, "TERMINAL", apid, alice[2])
    require(d.proc.wait(timeout=120) == 0, "confirmed parked reset did not exit cleanly")
    require(b"STYLEOS S863 RESET REQUEST Q35" in complete_serial_lines(d.uart.read_bytes()), "no guest restart receipt")
    print("GUEST132 clean switch, retained session IDs, cancelled and confirmed parked restart PASS", flush=True)
    if protected:
        print("GUEST132 protected creation, lock/cancel/unlock, cold wrong/correct password PASS", flush=True)


def poweroff(d, a):
    initial_welcome(d)
    keys(d, "ret")
    alice = session(wait(d, SESSION, seconds=120))
    require(alice[:2] == a[:2], "shutdown boot lost profile identity")
    wait(d, b"STYLEOS DESKTOP READY", seconds=120)
    pid = open_idle_explorer(d, a[1])
    keys(d, "ctrl-alt-l"); view(d, "LOCK")
    frame = d.screen("lock-poweroff")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(980 * frame.w // 1024, 706 * frame.h // 768)
    view(d, "PARKED_POWEROFF"); d.screen("poweroff-cancel"); keys(d, "esc")
    view(d, "NOTICE"); keys(d, "ret"); view(d, "LOCK", 2); keys(d, "ret")
    require(session(wait(d, SESSION, seconds=120, occurrence=2)) == alice,
            "cancelled poweroff lost locked session")
    wait(d, b"STYLEOS USER DESKTOP132 READY", seconds=120)
    explorer_transition(d, "RESUME", pid, alice[2])
    keys(d, "ctrl-alt-s"); welcome_ordinal(d, 2, 0)
    frame = d.screen("chooser-poweroff")
    d.x, d.y = frame.w // 2, frame.h * 3 // 4
    d.click(980 * frame.w // 1024, 706 * frame.h // 768)
    view(d, "PARKED_POWEROFF", 2); d.screen("poweroff-confirm"); keys(d, "ret")
    explorer_transition(d, "TERMINAL", pid, alice[2])
    require(d.proc.wait(timeout=120) == 0, "guest shutdown did not exit cleanly")
    require(b"STYLEOS S863 POWEROFF REQUEST Q35" in complete_serial_lines(d.uart.read_bytes()), "no guest poweroff receipt")
    print("GUEST132 lock cancellation, retained session and actual guest poweroff PASS", flush=True)


def root_lifecycle(lines, minimum_peak, spans):
    """Check real supervisor lease receipts against launched process roots.
    No allocator capacity inference from this small guest scenario."""
    live, owners, retired = {}, {}, set()
    peak = last = launches = 0
    table_pages = []
    receipt_capacity = capacity_events = 0
    pending_capacity = False
    for line in lines:
        if pending_capacity:
            match = re.fullmatch(rb"STYLEOS PM132 ROOT-RECEIPTS capacity=0x([0-9a-f]+)", line)
            require(match, "missing root receipt capacity")
            receipt_capacity = int(match[1], 16)
            require(all(i < receipt_capacity for i in live) and bool(live) == bool(receipt_capacity),
                    "root receipt capacity inconsistent with live slots")
            pending_capacity = False
            capacity_events += 1
            continue
        require(not line.startswith(b"STYLEOS PM132 ROOT-RECEIPTS"), "orphan root receipt capacity")
        if line.startswith(b"STYLEOS PM132 ROOT "):
            pending_capacity = True
            match = re.fullmatch(rb"STYLEOS PM132 ROOT (ACQUIRE|RELEASE) slot=0x([0-9a-f]+) root=0x([0-9a-f]+) gen=0x([0-9a-f]+) pages=0x([0-9a-f]+)", line)
            require(match, "malformed root table receipt")
            action = match[1]
            slot, root, generation, pages = (int(match[i], 16) for i in range(2, 6))
            require(root and not root % PAGE and generation and pages > 0 and
                    sum(pa <= root and root + pages * PAGE <= pa + count * PAGE
                        for pa, count in spans) == 1, "invalid root table receipt or outside admitted RAM")
            if action == b"ACQUIRE":
                require(slot not in live and all(root + pages*4096 <= v[0] or v[0]+v[2]*4096 <= root for v in live.values()) and generation > last,
                        "overlapping or stale root table lease")
                live[slot] = (root, generation, pages)
                last = generation
                table_pages.append(pages)
                peak = max(peak, len(live))
            else:
                require(live.get(slot) == (root, generation, pages), "wrong root table released")
                del live[slot]
                for pid, binding in list(owners.items()):
                    if binding == (root, generation):
                        retired.add(pid)
                        del owners[pid]
        elif line.startswith(b"STYLEOS TEA69 LAUNCHED "):
            match = re.search(rb"pid=0x([0-9a-f]+) gen=0x[0-9a-f]+ root=0x([0-9a-f]+)", line)
            require(match, "missing process root receipt")
            pid, root = (int(match[i], 16) for i in (1, 2))
            found = [v for v in live.values() if v[0] == root]
            require(len(found) == 1 and pid not in owners and pid not in retired,
                    "process root lacks a unique live table lease")
            binding = found[0][:2]
            require(binding not in owners.values(), "two processes share table lease")
            owners[pid] = binding
            launches += 1
        elif line.startswith(b"STYLEOS USER EXPLORER132 "):
            match = re.fullmatch(rb"STYLEOS USER EXPLORER132 (PARK|RESUME|LOGOUT|TERMINAL) pid=0x([0-9a-f]+) session=0x[0-9a-f]+", line)
            if match:
                pid = int(match[2], 16)
                if match[1] in (b"PARK", b"RESUME"):
                    require(pid in owners, "park/resume lost process root table lease")
                else:
                    require(pid in retired and pid not in owners, "terminal operation did not release root table lease")
    require(launches >= minimum_peak and peak >= minimum_peak and not live and not owners,
            "guest root table leases not fully reclaimed or missing concurrent roots")
    require(not pending_capacity and capacity_events and receipt_capacity == 0,
            "dynamic root receipt storage not fully reclaimed")
    require(table_pages, "missing actual child table leases")
    print(f"GUEST132 child table leases: min={min(table_pages)} max={max(table_pages)} pages", flush=True)
    return launches, peak


def verify_cpu_roster(lines):
    fw = [x for x in lines if x.startswith(b"STYLEOS HW132 CPU ")]
    roster = [re.fullmatch(rb"STYLEOS PM132 CPU ROSTER count=0x([0-9a-f]+) bsp=0x([0-9a-f]+)", x)
              for x in lines if x.startswith(b"STYLEOS PM132 CPU ROSTER ")]
    require(len(fw)==len(roster)==1 and roster[0], "missing CPU roster receipt")
    fields = dict(re.findall(rb"([a-z-]+)=0x([0-9a-f]+)", fw[0]))
    count, bsp = (int(x,16) for x in roster[0].groups())
    require(all(fields.get(k)==b"0000000000000001" for k in (b"madt-known",b"madt-ids",b"live-bsp")) and
            fields.get(b"mp-status")==b"0000000000000000" and count>0 and
            all(k in fields and int(fields[k],16)==count for k in (b"enabled",b"healthy-enabled",b"madt-enabled")) and
            b"bsp-id" in fields and int(fields[b"bsp-id"],16)==bsp,
            "owned CPU roster differs from firmware evidence")
    return count


def verify_ap_start(lines, cpus):
    require(cpus>1 and verify_cpu_roster(lines)==cpus,"firmware roster size differs from configured CPUs")
    fw=next(x for x in lines if x.startswith(b"STYLEOS HW132 CPU "))
    bsp=int(re.search(rb" bsp-id=0x([0-9a-f]+)",fw)[1],16)
    active=[re.fullmatch(rb"STYLEOS S851 ACTIVE root=0x([0-9a-f]+) .+",x) for x in lines if x.startswith(b"STYLEOS S851 ACTIVE ")]
    require(len(active)==1 and active[0],"missing active installed root")
    root=int(active[0][1],16)
    rows=[re.fullmatch(rb"STYLEOS PM132 AP PARKED lane=0x([0-9a-f]+) id=0x([0-9a-f]+) root=0x([0-9a-f]+)",x) for x in lines if x.startswith(b"STYLEOS PM132 AP PARKED ")]
    require(len(rows)==cpus-1 and all(rows),"missing hardware AP receipt")
    values=[tuple(int(x,16) for x in row.groups()) for row in rows]
    require([lane for lane,_,_ in values]==list(range(1,cpus)) and len({cpu for _,cpu,_ in values}|{bsp})==cpus and all(r==root and cpu<255 for _,cpu,r in values),"AP identity/root mismatch")
    done=[re.fullmatch(rb"STYLEOS PM132 AP STARTED count=0x([0-9a-f]+) dispatch=disabled",x) for x in lines if x.startswith(b"STYLEOS PM132 AP STARTED ")]
    require(len(done)==1 and done[0] and int(done[0][1],16)==cpus,"missing completed AP bootstrap receipt")
    print(f"GUEST132 {cpus} CPUs reached installed root; {cpus-1} APs parked (application SMP not proved)",flush=True)


def verify_ap_native_returns(lines, cpus):
    prefix=b"STYLEOS PM132 AP NATIVE RETURN "
    rows=[re.fullmatch(rb"STYLEOS PM132 AP NATIVE RETURN lane=0x([0-9a-f]+) pid=0x([0-9a-f]+) dispatch=0x([0-9a-f]+) vector=0x([0-9a-f]+) frame=0x([0-9a-f]+)",x) for x in lines if x.startswith(prefix)]
    require(cpus>1 and rows and all(rows),"missing real AP native return")
    seen=set();last=0
    for row in rows:
        lane,pid,dispatch,vector,frame=(int(x,16) for x in row.groups())
        base=0x400000003000+lane*9*PAGE
        offset=0 if vector in (128,0x50) else 3*PAGE
        require(0<lane<cpus and pid and dispatch>last and (dispatch-1)%cpus==lane and
                vector in (0,1,6,13,14,128,0x50) and frame==base+offset+PAGE-16-176,
                "invalid AP native return identity or real IST")
        seen.add(lane);last=dispatch
    require(seen==set(range(1,cpus)),"not every AP executed an actual application slice")
    print(f"GUEST132 {len(seen)} APs returned real native application slices; overlap verified separately",flush=True)

def verify_native_waves(lines, cpus):
    groups=[]
    for line in lines:
        if line.startswith(b"STYLEOS PM132 NATIVE WAVE "):
            h=re.fullmatch(rb"STYLEOS PM132 NATIVE WAVE count=0x([0-9a-f]+) first=0x([0-9a-f]+)",line)
            require(h is not None,"malformed native wave header")
            n,first=(int(x,16) for x in h.groups())
            require(2<=n<=cpus and first>0,"invalid native wave size")
            groups.append((n,first,[]))
        elif line.startswith(b"STYLEOS PM132 WAVE RETURN "):
            r=re.fullmatch(rb"STYLEOS PM132 WAVE RETURN lane=0x([0-9a-f]+) pid=0x([0-9a-f]+) dispatch=0x([0-9a-f]+) vector=0x([0-9a-f]+) begin=0x([0-9a-f]+) end=0x([0-9a-f]+)",line)
            require(groups and r is not None,"orphan or malformed native wave return")
            groups[-1][2].append(tuple(int(x,16) for x in r.groups()))
    overlap=False;last=0
    for n,first,rows in groups:
        require(len(rows)==n and first>last and len({r[1] for r in rows})==n,"incomplete or duplicate wave")
        for k,(lane,pid,dispatch,vector,begin,end) in enumerate(rows):
            require(pid and dispatch==first+k and lane==(dispatch-1)%cpus and vector in (0,1,6,13,14,128,0x50) and 0<begin<end,"invalid native wave identity or interval")
        last=first+n-1
        if n==cpus and all(r[3]==0x50 for r in rows) and max(r[4] for r in rows)<min(r[5] for r in rows):
            overlap=True
    require(overlap,"no full CPU wave with overlapping timer-delimited native intervals")
    print(f"GUEST132 {cpus} CPU native wave overlap PASS (QEMU TSC evidence)",flush=True)

def verify_thread_waves(lines, cpus):
    groups=[]
    for line in lines:
        if line.startswith(b"STYLEOS PM132 THREAD WAVE "):
            h=re.fullmatch(rb"STYLEOS PM132 THREAD WAVE pid=0x([0-9a-f]+) dispatch=0x([0-9a-f]+) count=0x([0-9a-f]+)",line)
            require(h is not None,"malformed thread wave header")
            pid,dispatch,n=(int(x,16) for x in h.groups())
            require(pid and dispatch and 2<=n<=cpus,"invalid thread wave owner or size")
            groups.append((pid,dispatch,n,[]))
        elif line.startswith(b"STYLEOS PM132 THREAD RETURN "):
            r=re.fullmatch(rb"STYLEOS PM132 THREAD RETURN lane=0x([0-9a-f]+) tid=0x([0-9a-f]+) vector=0x([0-9a-f]+) begin=0x([0-9a-f]+) end=0x([0-9a-f]+)",line)
            require(groups and r is not None,"orphan or malformed thread return")
            groups[-1][3].append(tuple(int(x,16) for x in r.groups()))
    overlap=False;last=0
    for pid,dispatch,n,rows in groups:
        require(dispatch>last and len(rows)==n and len({r[0] for r in rows})==n and len({r[1] for r in rows})==n,"incomplete or duplicate sibling return")
        last=dispatch
        for lane,tid,vector,begin,end in rows:
            require(0<=lane<cpus and vector in (0,1,6,13,14,128,0x50) and 0<begin<end,"invalid sibling interval")
        if any(max(a[3],b[3])<min(a[4],b[4]) for i,a in enumerate(rows) for b in rows[i+1:]):
            overlap=True
    require(overlap,"no overlapping native siblings of one process")
    print("GUEST132 same-process thread wave overlap PASS (QEMU TSC evidence)",flush=True)

def verify_regions(lines, require_multiple=False, memory_mib=None):
    headers = [re.fullmatch(rb"STYLEOS PM132 REGIONS count=0x([0-9a-f]+) unmapped-pages=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 REGIONS ")]
    require(len(headers) == 1 and headers[0], "missing region inventory")
    count, excluded = (int(x, 16) for x in headers[0].groups())
    rows = [re.fullmatch(rb"STYLEOS PM132 REGION pa=0x([0-9a-f]+) pages=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 REGION ") and not x.startswith(b"STYLEOS PM132 REGION LEASE ")]
    require(count >= (2 if require_multiple else 1) and len(rows) == count and all(rows), "physical regions missing")
    spans = sorted(tuple(int(x,16) for x in row.groups()) for row in rows)
    require(all(pa and pages and pa % 4096 == 0 for pa,pages in spans), "invalid physical region")
    require(all(pa+pages*4096<=next_pa for (pa,pages),(next_pa,_) in zip(spans,spans[1:])), "overlapping regions")
    runtime = [re.fullmatch(rb"STYLEOS NATIVE RUNTIME READY slots=0x[0-9a-f]+ pages=0x([0-9a-f]+) root=0x[0-9a-f]+", x) for x in lines if x.startswith(b"STYLEOS NATIVE RUNTIME READY")]
    require(len(runtime)==1 and runtime[0] and int(runtime[0].group(1),16)==sum(pages for _,pages in spans), "allocator total mismatch")
    boot = [re.fullmatch(rb"STYLEOS PM132 BOOT TABLES apic=0x([0-9a-f]+) apic-pages=0x([0-9a-f]+) desktop=0x([0-9a-f]+) desktop-pages=0x([0-9a-f]+) pool-end=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 BOOT TABLES ")]
    require(len(boot)==1 and boot[0], "missing exact boot table storage receipt")
    apic, apic_pages, desktop, desktop_pages, pool_end = (int(x,16) for x in boot[0].groups())
    require(apic and desktop and apic_pages and desktop_pages and apic%4096==desktop%4096==0 and pool_end==apic and apic+apic_pages*4096==desktop, "overlapping or invalid boot tables")
    end=desktop+desktop_pages*4096
    require(sum(pa+pages*4096==pool_end for pa,pages in spans)==1 and all(pa+pages*4096<=apic or pa>=end for pa,pages in spans), "boot tables leaked into allocatable pool")
    s842=[re.search(rb" low-table=0x([0-9a-f]+) low-used=0x([0-9a-f]+) ",x) for x in lines if x.startswith(b"STYLEOS S842 READY ")]
    s850=[re.search(rb" detached=0x([0-9a-f]+) source=0x([0-9a-f]+) used=0x([0-9a-f]+) ",x) for x in lines if x.startswith(b"STYLEOS S850 ROOT ")]
    require(len(s842)==len(s850)==1 and s842[0] and s850[0] and tuple(int(x,16) for x in s842[0].groups())==(apic,apic_pages) and tuple(int(x,16) for x in s850[0].groups())==(desktop,apic,desktop_pages), "boot storage differs from actual exact root sizes")
    active=[re.search(rb" root=0x([0-9a-f]+)$",x) for x in lines if x.startswith(b"STYLEOS NATIVE RUNTIME READY ")]
    require(len(active)==1 and active[0] and int(active[0].group(1),16)==desktop, "dynamic desktop root not active")
    print(f"GUEST132 PM132 boot tables {apic_pages}+{desktop_pages} pages, active root and pool exclusion PASS",flush=True)
    print(f"GUEST132 PM132 regions={count} total={sum(pages for _,pages in spans)*4096//1048576} MiB unmapped={excluded} pages PASS", flush=True)
    if memory_mib is not None:
        verify_memory_budget(spans, excluded, memory_mib)
        verify_claim_accounting(lines, spans, excluded, apic, apic_pages+desktop_pages, memory_mib, verify_cpu_roster(lines))
        if memory_mib >= 65536:
            require(apic_pages > 32 and desktop_pages > 32, "64 GiB did not exercise the expanded boot roots")
    return spans


def verify_claim_accounting(lines, spans, excluded, apic, table_pages, memory_mib, cpu_count=0):
    prefix=b"STYLEOS PM132 CLAIM "
    rows=[re.fullmatch(rb"pa=0x([0-9a-f]+) pages=0x([0-9a-f]+) control=0x([0-9a-f]+) ledger=0x([0-9a-f]+) auth=0x([0-9a-f]+) tables=0x([0-9a-f]+) managed=0x([0-9a-f]+) unmapped=0x([0-9a-f]+)",x[len(prefix):])
          for x in lines if x.startswith(prefix)]
    require(rows and all(rows),"missing or malformed physical claim accounting")
    claims=[tuple(int(x,16) for x in row.groups()) for row in rows]
    managed=[];claimed=controls=ledgers=auths=tables=lost=0
    # Control includes the ordinary mapping vector, both alignment slacks,
    # and exactly one uint32 APIC ID per admitted firmware processor.
    ap_maps=2+5*(cpu_count-1) if cpu_count>1 else 0
    expected_control=(48+16*32+14+4*cpu_count+32*ap_maps+97*(len(claims)-1)+PAGE-1)//PAGE
    for i,(pa,pages,control,ledger,auth,table,usable,unmapped) in enumerate(claims):
        require(pa and pa%(2*MIB)==0 and pages and pages*PAGE%(2*MIB)==0 and pa+pages*PAGE<=2**64-1,
                "invalid firmware claim geometry")
        require(control+ledger+auth+table+usable+unmapped==pages,"unaccounted claim pages")
        if i==0:
            require(control==expected_control and auth==64*MIB//PAGE and table==table_pages and usable and not unmapped and
                    pa+(pages-table)*PAGE==apic,"primary claim does not contain exact KDF and boot tables")
        else:
            require(not control and not auth and not table,"unexpected secondary KDF or tables")
        if unmapped:
            require(i and unmapped==pages and not (ledger or auth or table or usable),"partially lost claim")
        else:
            require(usable and ledger==(pages-control-table+256)//257,"incorrect physical ledger reservation")
            managed.append((pa+(control+ledger+auth)*PAGE,usable))
        claimed+=pages;controls+=control;ledgers+=ledger;auths+=auth;tables+=table;lost+=unmapped
    ordered=sorted((pa,pa+pages*PAGE) for pa,pages,*_ in claims)
    require(all(end<=start for (_,end),(start,_) in zip(ordered,ordered[1:])),"overlapping firmware claims")
    require(sorted(managed)==sorted(spans) and lost==excluded,"claim/allocator inventory mismatch")
    require(claimed*PAGE<=memory_mib*MIB,"claimed more than configured RAM")
    print(f"GUEST132 exact claims pages={claimed} control={controls} ledger={ledgers} auth={auths} tables={tables} managed={sum(n for _,n in spans)} unmapped={lost} outside-claims={memory_mib*MIB//PAGE-claimed} PASS",flush=True)


def verify_memory_budget(spans, excluded, memory_mib):
    # Acceptance target for the supported Q35/OVMF matrix, NOT an allocator cap.
    # Session memory excludes firmware, kernel, KDF, metadata and boot tables.
    installed = memory_mib * MIB
    admitted = sum(count * PAGE for _, count in spans)
    require(excluded == 0, "reserved RAM left unmapped")
    require(0 < admitted <= installed and admitted * 10 >= installed * 9,
            "less than 90 percent of configured Q35 RAM is in PM132, or invalid total")
    if memory_mib >= 65536:
        require(any(pa >= 32 * 1024 * MIB or pa + count * PAGE > 32 * 1024 * MIB
                    for pa, count in spans), "64 GiB configuration has no high physical RAM")
    print(f"GUEST132 RAM configured={memory_mib} MiB admitted={admitted // MIB} MiB outside-session={((installed-admitted)+MIB-1)//MIB} MiB PASS", flush=True)


def verify_region_access(lines, spans):
    prefix = b"STYLEOS PM132 REGION LEASE "
    rows = [re.fullmatch(rb"STYLEOS PM132 REGION LEASE index=0x([0-9a-f]+) pa=0x([0-9a-f]+)", x)
            for x in lines if x.startswith(prefix)]
    require(len(rows) == len(spans) and all(rows), "missing individual physical region access receipts")
    receipts = [tuple(int(x, 16) for x in row.groups()) for row in rows]
    require({i for i, _ in receipts} == set(range(len(spans))), "duplicate physical region access index")
    matched = []
    for _, pa in receipts:
        require(pa % PAGE == 0, "unaligned physical region access receipt")
        indices = [i for i, (start, count) in enumerate(spans) if start <= pa < start + count * PAGE]
        require(len(indices) == 1, "physical access outside admitted RAM")
        matched += indices
    require(len(set(matched)) == len(spans), "not all admitted regions exercised")
    print(f"GUEST132 exact allocation/write/release receipts for {len(spans)} regions PASS", flush=True)


def verify_adaptive_pool(lines, minimum_mib=256):
    matches = [re.fullmatch(rb"STYLEOS NATIVE RUNTIME READY slots=0x[0-9a-f]+ pages=0x([0-9a-f]+) root=0x[0-9a-f]+", x) for x in lines if x.startswith(b"STYLEOS NATIVE RUNTIME READY")]
    require(len(matches) == 1 and matches[0], "missing adaptive PM132 capacity receipt")
    pages = int(matches[0].group(1), 16)
    require(pages * 4096 >= minimum_mib * 1024 * 1024, "physical pool still below adaptive target")
    print(f"GUEST132 adaptive PM132: {pages} pages ({pages*4096//1048576} MiB) PASS", flush=True)


def verify_no_legacy_arena(lines, memory_mib):
    require(b"STYLEOS PM132 LEGACY ARENA ABSENT" in lines, "native boot still depends on legacy arena")
    verify_adaptive_pool(lines)
    spans = verify_regions(lines, memory_mib=memory_mib)
    require(b"STYLEOS PM132 LAZY LEDGER READY" in lines, "installed allocator did not enable lazy ledger")
    require(not any(x.startswith((b"STYLEOS S844 RESERVE", b"STYLEOS S844 ADMIT", b"STYLEOS S858 ARENA")) for x in lines),
            "legacy firmware reservation or runtime arena present")
    return spans


def verify_root_lifecycle(d, minimum_peak, memory_mib):
    lines = complete_serial_lines(d.uart.read_bytes())
    spans = verify_no_legacy_arena(lines, memory_mib)
    scratch = [re.fullmatch(rb"STYLEOS PM132 STYLEFS SCRATCH nodes=0x([0-9a-f]+) runs=0x([0-9a-f]+) bytes=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 STYLEFS SCRATCH ")]
    split = [re.fullmatch(rb"STYLEOS PM132 STYLEFS SPLIT nodes=0x([0-9a-f]+) runs=0x([0-9a-f]+) previous=0x([0-9a-f]+) node-bytes=0x([0-9a-f]+) run-bytes=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 STYLEFS SPLIT ")]
    require(len(scratch)==len(split)==1 and scratch[0] and split[0], "missing split scratch receipt")
    n, r, total = (int(x, 16) for x in scratch[0].groups())
    nodes, runs, previous, nb, rb = (int(x, 16) for x in split[0].groups())
    require(n and r and nb and rb and nb+2*rb==total, "invalid scratch geometry")
    extents = sorted((p,p+((b+4095)//4096)*4096) for p,b in ((nodes,nb),(runs,rb),(previous,rb)))
    require(all(p and p%4096==0 for p,_ in extents) and all(e<=p for (_,e),(p,_) in zip(extents,extents[1:])), "overlapping scratch leases")
    regions = [re.fullmatch(rb"STYLEOS PM132 REGION pa=0x([0-9a-f]+) pages=0x([0-9a-f]+)",x) for x in lines if x.startswith(b"STYLEOS PM132 REGION ") and not x.startswith(b"STYLEOS PM132 REGION LEASE ")]
    physical = [(int(m[1],16),int(m[1],16)+int(m[2],16)*4096) for m in regions]
    require(all(sum(a<=p and e<=b for a,b in physical)==1 for p,e in extents), "scratch outside admitted regions")
    print(f"GUEST132 StyleFS split scratch {nb}+{rb}+{rb} bytes, disjoint owned leases PASS",flush=True)
    launches, peak = root_lifecycle(lines, minimum_peak, spans)
    require(b"STYLEOS PM132 NATIVE EXECUTOR READY" in lines, "PM132 executor not active")
    require(b"STYLEOS PM132 CAPACITY BEGIN" not in lines, "test workload in ordinary system")
    require(b"STYLEOS PM132 DYNAMIC SERVICES BOUND" in lines, "dynamic runtime not bound")
    require(b"STYLEOS PM132 SCHEDULER BOUND" in lines, "dynamic scheduler not bound")
    schedule_caps = []
    for line in lines:
        if line.startswith(b"STYLEOS PM132 SCHEDULER CAP "):
            match = re.fullmatch(rb"STYLEOS PM132 SCHEDULER CAP ([0-9a-f]{8}) ([0-9a-f]{8})", line)
            require(match, "malformed scheduler capacity receipt")
            schedule_caps.append(tuple(int(x, 16) for x in match.groups()))
    require(schedule_caps and all(max(c[i] for c in schedule_caps) >= minimum_peak for i in range(2)) and
            schedule_caps[-1] == (0, 0), "dynamic scheduler/context capacity or reclamation missing")
    require(b"STYLEOS PM132 SAFE RETURN OWNER VERIFIED" in lines, "safe-root registry reauthentication missing")
    require(b"STYLEOS PM132 CPU-LOCAL ENTRY SAFE RETURN" in lines, "CPU-local installed entry receipt missing")
    require(b"STYLEOS PM132 FX SAFE COMMIT VERIFIED" in lines, "safe-root FP commit missing")
    fp_live, fp_peak, fp_generation, fp_capacity = {}, 0, 0, 0
    for line in lines:
        if line.startswith(b"STYLEOS PM132 FX ") and not line.startswith(b"STYLEOS PM132 FX SAFE "):
            match = re.fullmatch(rb"STYLEOS PM132 FX (BIND|RELEASE) slot=0x([0-9a-f]+) gen=0x([0-9a-f]+) capacity=0x([0-9a-f]+)", line)
            require(match, "malformed FP table receipt")
            slot, gen, fp_capacity = (int(match[i], 16) for i in range(2, 5))
            if match[1] == b"BIND":
                require(slot not in fp_live and gen > fp_generation, "duplicate or stale FP bind")
                fp_live[slot], fp_generation = gen, gen
                fp_peak = max(fp_peak, len(fp_live))
            else:
                require(fp_live.get(slot) == gen, "wrong FP context released")
                del fp_live[slot]
            require(all(i < fp_capacity for i in fp_live), "FP table capacity lost live slot")
    require(fp_peak >= minimum_peak and not fp_live and fp_capacity == 0, "FP table not fully reclaimed")
    caps = []
    for line in lines:
        if line.startswith(b"STYLEOS PM132 DYNAMIC CAP "):
            match = re.fullmatch(rb"STYLEOS PM132 DYNAMIC CAP ([0-9a-f]{8}) ([0-9a-f]{8}) ([0-9a-f]{8}) ([0-9a-f]{8})", line)
            require(match, "malformed dynamic capacity receipt")
            caps.append(tuple(int(x, 16) for x in match.groups()))
    require(caps and all(max(c[i] for c in caps) > 0 for i in range(4)), "not all dynamic services exercised")
    require(caps[-1] == (0, 0, 0, 0), "dynamic services not fully reclaimed")
    parks = []
    for line in lines:
        if line.startswith(b"STYLEOS PM132 PARK TABLE "):
            match = re.fullmatch(rb"STYLEOS PM132 PARK TABLE capacity=0x([0-9a-f]+) used=0x([0-9a-f]+)", line)
            require(match, "malformed parked table receipt")
            capacity, used = (int(x, 16) for x in match.groups())
            require(used <= capacity and (used or not capacity), "invalid parked table storage")
            parks.append((capacity, used))
    if any(line.startswith(b"STYLEOS USER EXPLORER132 PARK ") for line in lines):
        require(parks and max(used for _, used in parks) >= minimum_peak and parks[-1] == (0, 0),
                "parked table lifetime or reclamation missing")
    print(f"GUEST132 PM132 root leases launches={launches} peak={peak} fully reclaimed PASS", flush=True)
    return launches, peak


def shared_roundtrip(d, profile, copy, retain=False):
    if copy:
        keys(d,"f3","ctrl-n","a","b","c","ctrl-s")
        wait(d,b"SFS129 DOCUMENT SAVE PASS",seconds=180)
    pid=open_idle_explorer(d,profile)
    wait(d,b"STYLEOS SHARED132 MOUNT ",seconds=120)
    prefix=b"STYLEOS SYSTEM EXPLORER RECEIPT pid="+pid
    park=b"STYLEOS TEA70 PARK pid="+pid+b" "
    def parked_after(receipt):
        deadline=time.monotonic()+180
        while time.monotonic()<deadline:
            lines=complete_serial_lines(d.uart.read_bytes())
            if receipt in lines and any(l.startswith(park) for l in lines[lines.index(receipt)+1:]):return
            if d.proc.poll() is not None:break
            time.sleep(.05)
        raise RuntimeError("Explorer did not park after shared-volume receipt")
    if copy:
        keys(d,"ctrl-j")
        parked_after(wait(d,prefix+b" op=0x000000000000000c status=0x0000000000000000",seconds=180))
        keys(d,"1")
        parked_after(wait(d,prefix+b" op=0x0000000000000002 status=0x0000000000000000",seconds=180))
        keys(d,"ctrl-c")
        parked_after(wait(d,prefix+b" op=0x0000000000000005 status=0x0000000000000000",seconds=180))
    before=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
    keys(d,"tab");wait(d,park,seconds=180,occurrence=before+1)
    before=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
    keys(d,"down");wait(d,park,seconds=180,occurrence=before+1)
    keys(d,"ret")
    parked_after(wait(d,b"STYLEOS SHARED132 SELECT pid="+pid+b" slot=0x0000000000000001 ",seconds=180))
    if copy:
        keys(d,"ctrl-v","ctrl-a","s","h","a","r","e","d","dot","t","x","t","ret")
        parked_after(wait(d,prefix+b" op=0x0000000000000005 status=0x0000000000000000 directory=0x0000000000000001",seconds=240))
    else:
        keys(d,"ctrl-n","s","h","a","r","e","d","dot","t","x","t","ret")
        parked_after(wait(d,prefix+b" op=0x0000000000000005 status=0x0000000000000002 directory=0x0000000000000001",seconds=180))
        # Escape cancels the duplicate-name dialog. A screenshot is not an
        # input-wait acknowledgment; a global switch must not race this wake.
        before=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
        keys(d,"esc");wait(d,park,seconds=180,occurrence=before+1)
    d.screen("shared-volume")
    if retain:
        return pid
    keys(d,"esc")
    wait(d,b"STYLEOS TEA69 RETIRED pid="+pid+b" ",seconds=120)
    wait(d,b"STYLEOS SHARED132 RETIRED",seconds=120)


def single_volume_capacity(lines, pid, disk_bytes):
    """The broker's visible block span is the GPT pool, not the raw disk."""
    catalog=b"STYLEOS S87 CATALOG pid="+pid+b" "
    prefix=b"STYLEOS S87 VOLUME pid="+pid+b" "
    catalogs=[line for line in lines if line.startswith(catalog)]
    rows=[line for line in lines if line.startswith(prefix)]
    require(catalogs and all(line==catalog+b"count=0x0000000000000001" for line in catalogs),
            "one physical disk must expose one usable volume")
    require(rows, "missing consumed volume receipt")
    fields=(b"slot",b"count",b"writable",b"volume",b"visible",b"free",b"largest")
    pattern=prefix+b" ".join(k+b"=0x([0-9a-f]{16})" for k in fields)
    expected=pool_sizes(disk_bytes)[2][1]*512
    for row in rows:
        m=re.fullmatch(pattern,row);require(m,"malformed volume receipt")
        slot,count,writable,total,visible,free,largest=(int(x,16) for x in m.groups())
        require((slot,count,writable)==(0,1,1) and visible==expected and total==expected-1024,
                "incorrect system pool geometry or catalog")
        require(0<largest<=free<=total and free%512==largest%512==0,"invalid allocator free bytes")
    return free


def system_pool_space(d, profile, disk_bytes):
    pid=open_idle_explorer(d,profile)
    park=b"STYLEOS TEA70 PARK pid="+pid+b" "
    before=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
    keys(d,"tab")
    wait(d,b"STYLEOS S87 VOLUME pid="+pid+b" ",seconds=180)
    wait(d,park,seconds=180,occurrence=before+1)
    free=single_volume_capacity(complete_serial_lines(d.uart.read_bytes()),pid,disk_bytes)
    d.screen("system-disk-capacity-"+pid.decode())
    keys(d,"esc");wait(d,b"STYLEOS TEA69 RETIRED pid="+pid+b" ",seconds=120)
    return free


def single_data_acceptance(out,disk,identities,memory_mib,disk_bytes,cpus=1):
    # Use only the system disk; both accounts create non-empty documents
    # via the actual UI. Same pool capacity is visible across profiles.
    prior=None
    for ordinal,(identity,text) in enumerate(zip(identities,(b"abc",b"def"))):
        with guest(out/f"single-write-{ordinal}",disk,memory_mib=memory_mib,cpus=cpus) as d:
            initial_welcome(d)
            if ordinal:keys(d,"down");welcome_ordinal(d,2,ordinal)
            keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120))[:2]==identity[:2],"wrong system-disk writer")
            wait(d,b"STYLEOS DESKTOP READY",seconds=120)
            before=system_pool_space(d,identity[1],disk_bytes)
            if prior is not None:require(before<=prior,"second profile reported private or enlarged free space")
            keys(d,"f3","ctrl-n",*(chr(c) for c in text),"ctrl-s")
            wait(d,b"SFS129 DOCUMENT SAVE PASS",seconds=180)
            after=system_pool_space(d,identity[1],disk_bytes)
            require(before-after>=512,"nonempty document did not consume common pool space")
            prior=after
            print(f"GUEST132 single-disk profile {ordinal}: free before={before} after={after} PASS",flush=True)
    for ordinal,(identity,text) in enumerate(zip(identities,(b"abc",b"def"))):
        with guest(out/f"single-read-{ordinal}",disk,memory_mib=memory_mib,cpus=cpus) as d:
            initial_welcome(d)
            if ordinal:keys(d,"down");welcome_ordinal(d,2,ordinal)
            keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120))[:2]==identity[:2],"wrong system-disk reader")
            wait(d,b"STYLEOS DESKTOP READY",seconds=120)
            # Fresh private root has zz132.txt, Видео, Документы; the latter
            # holds exactly the document created through the editor above.
            keys(d,"f2","down","down","ret");wait(d,b"SFS42 ENTER DIRECTORY",seconds=180)
            keys(d,"ret");wait(d,b"SFS43 TEXT OPEN "+fnv(text),seconds=180)
            d.screen("single-private-document")
    print("GUEST132 single 1 TB system disk: exact volume geometry, both profiles use common space, distinct cold bytes PASS",flush=True)


def endurance_acceptance(out,disk,identity,memory_mib,cycles,seconds,cpus=1):
    # Normal installed kernel, one continuous VM, real native file transactions
    # and locks, then an independent cold guest for the duplicate checks.
    names=[f"endurance{i:02d}.txt" for i in range(cycles)]
    with guest(out/"endurance",disk,memory_mib=memory_mib,cpus=cpus) as d:
        initial_welcome(d);keys(d,"ret")
        actor=session(wait(d,SESSION,seconds=120))
        require(actor[:2]==identity[:2],"wrong endurance actor")
        wait(d,b"STYLEOS DESKTOP READY",seconds=120)
        start=time.monotonic()
        for i,name in enumerate(names):
            private_file(d,actor[1],False,f"endurance-write-{i:02d}",name)
            keys(d,"ctrl-alt-l");view(d,"LOCK",i+1);keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120,occurrence=i+2))==actor,"endurance lock changed actor")
            wait(d,b"STYLEOS USER DESKTOP132 READY",seconds=120,occurrence=i+1)
            # Space operations over a minimum elapsed interval. Do not pause,
            # reset or restart the guest to make it appear stable.
            deadline=start+seconds*(i+1)/cycles
            while time.monotonic()<deadline:
                require(d.proc.poll() is None and d.call("query-status").get("running") is True,"endurance guest stopped")
                time.sleep(min(5,max(0,deadline-time.monotonic())))
        elapsed=time.monotonic()-start
        require(elapsed>=seconds,"endurance elapsed time too short")
        launches,_=verify_root_lifecycle(d,1,memory_mib)
        require(launches==cycles,"endurance launch/reclaim count mismatch")
        print(f"GUEST132 continuous {elapsed:.1f}s, {cycles} native create/close and lock/unlock cycles PASS",flush=True)
    before=sparse_digest(disk)
    with guest(out/"endurance-cold",disk,memory_mib=memory_mib,cpus=cpus) as d:
        initial_welcome(d);keys(d,"ret")
        require(session(wait(d,SESSION,seconds=120))[:2]==identity[:2],"wrong cold endurance actor")
        wait(d,b"STYLEOS DESKTOP READY",seconds=120)
        for i,name in enumerate(names):private_file(d,identity[1],True,f"endurance-cold-{i:02d}",name)
        verify_root_lifecycle(d,1,memory_mib)
    require(sparse_digest(disk)==before,"cold duplicate checks changed persistent disk")
    print(f"GUEST132 endurance cold {cycles} files, duplicate refusal and unchanged disk PASS",flush=True)


def main(efi, out, protected=False, capacity_only=False, memory_mib=4096, disk_bytes=DISK_BYTES, dual_1tb=False, shared_1tb=False, single_data=False, endurance_cycles=0, endurance_seconds=0, cpus=1, multi_explorer=False):
    out.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(["qemu-system-x86_64", "--version"], text=True)
    (out / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version), "acceptance requires QEMU 8.2.2")
    disk, public, pkg = out / "installed.raw", out / "test-public.bin", out / "system.supdate"
    with tempfile.TemporaryDirectory(prefix="signing-", dir=out) as tmp:
        key = Path(tmp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", key], check=True)
        public.write_bytes(raw_public(key))
        sign(efi, pkg, 13226, key)
    install_signed_pool(pkg, public, disk, disk_bytes)
    require(disk.stat().st_size == disk_bytes, "disk geometry")
    peer = None
    if dual_1tb:
        require(disk_bytes == TB_BYTES and not capacity_only, "dual disk scenario requires two 1 TB disks")
        peer = out / "independent.raw"
        install_signed_pool(pkg, public, peer, TB_BYTES)
        require(peer.stat().st_size == TB_BYTES and not peer.samefile(disk), "independent peer geometry")
        peer_digest = sparse_digest(peer)
    if shared_1tb:
        require(disk_bytes==TB_BYTES and not dual_1tb and not capacity_only and not protected,"shared disk scenario requires ordinary 1 TB system")
        peer=out/"shared.raw";create_shared_data(peer,TB_BYTES)
        require(peer.stat().st_size==TB_BYTES,"shared disk geometry")
    if single_data:require(disk_bytes==TB_BYTES and not protected and not capacity_only and not dual_1tb and not shared_1tb,"single-data scenario requires one ordinary 1 TB system disk")
    require((endurance_cycles==endurance_seconds==0) or (single_data and 2<=endurance_cycles<=99 and endurance_seconds>=60),"endurance requires the ordinary single disk scenario and positive bounded test parameters")
    if capacity_only:
        with guest(out / "capacity", disk, protected, memory_mib, cpus=cpus) as d:
            wait(d, b"STYLEOS PM132 CAPACITY PASS", seconds=900)
            lines = complete_serial_lines(d.uart.read_bytes())
            if cpus>1:
                verify_ap_native_returns(lines,cpus)
                verify_native_waves(lines,cpus)
                verify_thread_waves(lines,cpus)
            spans = verify_no_legacy_arena(lines, memory_mib)
            require(len(spans) >= 2, "multiple physical regions required")
            verify_region_access(lines, spans)
            require(b"STYLEOS PM132 EVERY REGION ALLOCATED AND RECLAIMED" in lines, "physical placement across regions not proved")
            require(b"STYLEOS PM132 PROCESS PANEL 40 ROWS PASS" in lines, "process panel paging not proved")
            require(b"STYLEOS PM132 USER THREADS PASS" in lines, "real process-local user threads not proved")
            require(b"STYLEOS PM132 LARGE ELF WORKSPACE PASS" in lines, "large native image or workspace reclaim not proved")
            require(b"STYLEOS PM132 MULTI-PT AND SHARED PACKAGE PASS" in lines, "multi-PT user mapping or shared package workspace not proved")
            require(b"STYLEOS PM132 VM2 LARGE RX STACK AND HIGH DATA PASS" in lines, "VM2 high address, >16 MiB code/stack execution and reclaim not proved")
            require(b"STYLEOS PM132 VM HEAP LIVE ALLOC PROTECT FREE RECLAIM PASS" in lines, "live anonymous memory calls, permissions and reclaim not proved")
            require(b"STYLEOS PM132 MANAGED THREAD STACKS PASS" in lines, "independent managed worker stacks not proved")
            require(b"STYLEOS PM132 DYNAMIC BROKER BUFFER PASS" in lines, "dynamic buffer copy not proved")
            require(b"STYLEOS PM132 VM RESERVE COMMIT LIVE PASS" in lines, "live reserve/commit and retirement not proved")
            require(b"STYLEOS PM132 80 MIB LEASE RECLAIMED" in lines, "physical lease beyond old pool not proved")
            executed = [re.fullmatch(rb"STYLEOS PM132 CAPACITY EXECUTED slot=0x([0-9a-f]+) pid=0x([0-9a-f]+) ticks=0x([0-9a-f]+) counter=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 CAPACITY EXECUTED")]
            require(len(executed) == 40 and all(executed), "40 execution receipts required")
            receipts = [tuple(int(x,16) for x in m.groups()) for m in executed]
            require({r[0] for r in receipts} == set(range(40)) and len({r[1] for r in receipts}) == 40 and all(r[2] and r[3] for r in receipts), "real timer and private data proof")
            require(any(re.fullmatch(rb"STYLEOS PM132 CAPACITY PASS executed=0x0*28 reclaimed=0x0*1", x) for x in lines), "complete reclaim receipt")
        print("GUEST132 PM132 40 simultaneous real CPL3 processes PASS", flush=True)
        return
    program = helper(out)
    with guest(out / "fresh", disk, protected, memory_mib=memory_mib, peer=peer, cpus=cpus) as d:
        a, b = fresh(d, protected)
        lines = complete_serial_lines(d.uart.read_bytes())
        receipts = [re.fullmatch(rb"STYLEOS PM132 STYLEFS SCRATCH nodes=0x([0-9a-f]+) runs=0x([0-9a-f]+) bytes=0x([0-9a-f]+)", x) for x in lines if x.startswith(b"STYLEOS PM132 STYLEFS SCRATCH")]
        require(len(receipts)==1 and receipts[0], "missing geometry-backed StyleFS scratch receipt")
        nodes, runs, scratch = (int(x,16) for x in receipts[0].groups())
        if disk_bytes >= 500_000_000_000: require(nodes>16384 and runs>32768, "old StyleFS workspace ceiling")
        print(f"GUEST132 StyleFS geometry: disk={disk_bytes} nodes={nodes} runs={runs} scratch={scratch} PASS", flush=True)
        verify_root_lifecycle(d, 1, memory_mib)
        if cpus>1:verify_ap_native_returns(complete_serial_lines(d.uart.read_bytes()),cpus)
    verify(program, disk, public, pkg)
    if shared_1tb:
        with guest(out / "shared-copy", disk, memory_mib=memory_mib, peer=peer, cpus=cpus) as d:
            initial_welcome(d);keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120))[:2]==a[:2],"wrong copy actor")
            wait(d,b"STYLEOS DESKTOP READY",seconds=120)
            shared_roundtrip(d,a[1],True)
        expected=out/"shared-expected.txt";expected.write_bytes(b"abc")
        with peer.open("rb") as f:run_image(program,"check-shared-file",f,"shared.txt",str(expected))
        before=sparse_digest(peer)
        with guest(out / "shared-cold", disk, memory_mib=memory_mib, peer=peer, cpus=cpus) as d:
            initial_welcome(d);keys(d,"down","ret")
            require(session(wait(d,SESSION,seconds=120))[:2]==b[:2],"wrong cold actor")
            wait(d,b"STYLEOS DESKTOP READY",seconds=120)
            pid=shared_roundtrip(d,b[1],False,retain=True)
            original=session(wait(d,SESSION,seconds=120))
            selected=wait(d,b"STYLEOS SHARED132 SELECT pid="+pid+b" slot=0x0000000000000001 ")
            count=sum(l.startswith(VIEW+b"WELCOME") for l in complete_serial_lines(d.uart.read_bytes()))
            retired=sum(l.startswith(b"STYLEOS SHARED132 RETIRED") for l in complete_serial_lines(d.uart.read_bytes()))
            keys(d,"ctrl-alt-s");explorer_transition(d,"PARK",pid,original[2]);welcome_ordinal(d,count+1,0)
            wait(d,b"STYLEOS SHARED132 RETIRED",seconds=120,occurrence=retired+1)
            keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120,occurrence=2))[:2]==a[:2],"wrong switched actor")
            wait(d,b"STYLEOS USER DESKTOP132 READY",seconds=120)
            keys(d,"ctrl-alt-s");welcome_ordinal(d,count+2,0)
            keys(d,"down");welcome_ordinal(d,count+3,1);keys(d,"ret")
            require(session(wait(d,SESSION,seconds=120,occurrence=3))==original,"shared window lost session identity")
            explorer_transition(d,"RESUME",pid,original[2])
            resumed=wait(d,b"STYLEOS SHARED132 RESUME pid="+pid+b" slot=0x0000000000000001 ",seconds=120)
            require(selected.rsplit(b"=",1)[1]!=resumed.rsplit(b"=",1)[1],"stale shared generation reused")
            wait(d,b"STYLEOS USER DESKTOP132 READY",seconds=120,occurrence=2)
            d.screen("shared-resumed")
            # The restored app must consume a fresh listing before using its
            # old client-side receipt. Test an actual post-resume operation.
            lines=complete_serial_lines(d.uart.read_bytes())
            focused=b"STYLEOS SYSTEM EXPLORER FOCUSED"
            keys(d,"f7");wait(d,focused,seconds=120,occurrence=1+sum(l.startswith(focused) for l in lines))
            park=b"STYLEOS TEA70 PARK pid="+pid+b" "
            count_park=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
            keys(d,"f5");wait(d,park,seconds=120,occurrence=count_park+1)
            marker=b"STYLEOS SYSTEM EXPLORER RECEIPT pid="+pid+b" op=0x0000000000000005 status=0x0000000000000002 directory=0x0000000000000001"
            keys(d,"ctrl-n","s","h","a","r","e","d","dot","t","x","t","ret")
            wait(d,marker,seconds=180,occurrence=2)
            lines=complete_serial_lines(d.uart.read_bytes())
            exact=[i for i,line in enumerate(lines) if line.startswith(marker)]
            require(len(exact)==2,"ambiguous resumed duplicate receipt")
            count_park=sum(l.startswith(park) for l in lines[:exact[1]+1])
            wait(d,park,seconds=180,occurrence=count_park+1)
            count_park=sum(l.startswith(park) for l in complete_serial_lines(d.uart.read_bytes()))
            keys(d,"esc");wait(d,park,seconds=180,occurrence=count_park+1)
            close_resumed_explorer(d,pid)
            wait(d,b"STYLEOS SHARED132 RETIRED",seconds=120,occurrence=retired+2)
            print("GUEST132 shared-volume switch: same Explorer and account, new mount generation, exact retirement PASS",flush=True)
        with peer.open("rb") as f:run_image(program,"check-shared-file",f,"shared.txt",str(expected))
        require(sparse_digest(peer)==before,"duplicate refusal changed shared disk")
        verify(program,disk,public,pkg)
        print("GUEST132 shared 1 TB data: two mounted volumes, cross-volume copy, cold bytes and duplicate refusal PASS",flush=True)
        return
    with guest(out / "cold", disk, protected, memory_mib=memory_mib, peer=peer, cpus=cpus) as d:
        cold(d, a, b, protected, multi_explorer)
        verify_root_lifecycle(d, 3 if multi_explorer else 2, memory_mib)
    verify(program, disk, public, pkg)
    if multi_explorer:
        expected = out / "deep-drop-expected.txt"; expected.write_bytes(b"abc")
        with disk.open("rb") as f:
            run_image(program, "check-pool-profile-copy", f, public, str(expected), str(b[1]), "drop133.txt")
        print("GUEST133 Deep Drop original and destination independently reopened from disk, exact bytes PASS", flush=True)
        empty = out / "deep-drop-empty-expected.txt"; empty.write_bytes(b"")
        with disk.open("rb") as f:
            run_image(program, "check-pool-profile-copy", f, public, str(empty), str(b[1]), "empty133.txt")
        print("GUEST133 Deep Drop empty original and copy independently reopened, zero bytes PASS", flush=True)
    if multi_explorer:
        binary = out / "binary133-expected.bin"
        binary.write_bytes(bytes((i * 37 + (i >> 8) * 19) & 255 for i in range(131073)))
        shared_drop = out / "deep-drop-shared.raw"
        create_shared_data(shared_drop, DISK_BYTES)
        with disk.open("r+b") as f:
            run_image(program, "put-pool-profile-fixture", f, public, str(binary), str(b[1]), "binary133.bin")
        with shared_drop.open("rb") as f:
            run_image(program, "verify-shared-empty", f)
        with guest(out / "binary-cross-drop", disk, protected, memory_mib=memory_mib, peer=shared_drop, cpus=cpus) as d:
            guest_binary_cross_drop(d, b, protected)
            verify_root_lifecycle(d, 2, memory_mib)
        with disk.open("rb") as f:
            run_image(program, "check-pool-profile-fixture", f, public, str(binary), str(b[1]), "binary133.bin")
        with shared_drop.open("rb") as f:
            run_image(program, "check-shared-file", f, "binary133.bin", str(binary))
        print("GUEST133 131073 binary bytes independently reopened on both disks PASS",flush=True)
        verify(program, disk, public, pkg)
        text = b"binary133.bin"
        text_source = out / "text133-expected.txt"; text_source.write_bytes(text)
        with disk.open("r+b") as f:
            run_image(program, "put-pool-profile-fixture", f, public, str(text_source), str(b[1]), "zz-text133.txt")
        with guest(out / "text-object-drop", disk, protected, memory_mib=memory_mib, cpus=cpus) as d:
            guest_text_object_drop(d, b, text, protected)
            verify_root_lifecycle(d, 2, memory_mib)
        with disk.open("rb") as f:
            run_image(program, "check-pool-profile-fixture", f, public, str(text_source), str(b[1]), "zz-text133.txt")
        print("GUEST133 text preview source independently reopened, exact bytes PASS",flush=True)
        verify(program, disk, public, pkg)
        # Reuse the accepted file gesture, not a special media transport.
        # Each fixture is imported only on the source disk. The guest is
        # responsible for creating the destination, through real pointer input.
        for media in make_fixtures(out / "format-fixtures"):
            name = media.name
            with disk.open("r+b") as f:
                run_image(program, "put-pool-profile-fixture", f, public, str(media), str(b[1]), name)
            with guest(out / ("format-" + media.suffix[1:]), disk, protected,
                       memory_mib=memory_mib, peer=shared_drop, cpus=cpus) as d:
                guest_binary_cross_drop(d, b, protected, label=name)
                verify_root_lifecycle(d, 2, memory_mib)
            with disk.open("rb") as f:
                run_image(program, "check-pool-profile-fixture", f, public, str(media), str(b[1]), name)
            with shared_drop.open("rb") as f:
                run_image(program, "check-shared-file", f, name, str(media))
            print(f"GUEST133 format {name}: {media.stat().st_size} bytes, both disks exact, sha256={hashlib.sha256(media.read_bytes()).hexdigest()} PASS",flush=True)
            verify(program, disk, public, pkg)
    if multi_explorer:
        unsigned = out / "000-a.tea"
        signed = out / "000-install.tea"
        catalog_fixture(out, unsigned)
        with tempfile.TemporaryDirectory(prefix="tea-guest-sign-") as temp:
            key = Path(temp) / "key.pem"
            subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", str(key)], check=True)
            sign_tea(unsigned, signed, key)
        # Add unsigned only after removing signed. Its name sorts before the
        # remaining download, so opening the first row selects the new source.
        for expected_signed, external, prefix in ((True, signed, ""), (False, unsigned, "unsigned-")):
            kind = "signed" if expected_signed else "unsigned"
            with disk.open("r+b") as f:
                run_image(program, "put-pool-profile-fixture", f, public, str(external), str(b[1]), external.name)
            with guest(out / (prefix + "catalog-install"), disk, protected, memory_mib=memory_mib, cpus=cpus) as d:
                guest_catalog_install(d, b, protected, expected_signed=expected_signed)
                verify_root_lifecycle(d, 1, memory_mib)
            name = f"{b[0]:016x}-{b[1]:016x}/{hashlib.sha256(external.read_bytes()).hexdigest()}.tea"
            with disk.open("rb") as f:
                run_image(program, "check-pool-installed-app", f, public, str(external), str(b[1]), name)
            print(f"GUEST133 {kind} protected installed package cold exact bytes PASS", flush=True)
            for action in (4, 3, 5):
                with guest(out / (prefix + f"catalog-terminal-{action}"), disk, protected, memory_mib=memory_mib, cpus=cpus) as d:
                    guest_catalog_terminal(d, a, b, action, protected)
                    verify_root_lifecycle(d, 1, memory_mib)
                with disk.open("rb") as f:
                    run_image(program, "check-pool-installed-app", f, public, str(external), str(b[1]), name)
                    run_image(program, "check-pool-profile-fixture", f, public, str(external), str(b[1]), external.name)
            with guest(out / (prefix + "catalog-launch"), disk, protected, memory_mib=memory_mib, cpus=cpus) as d:
                guest_catalog_launch(d, b, protected)
                verify_root_lifecycle(d, 1, memory_mib)
            with disk.open("rb") as f:
                run_image(program, "absent-pool-installed-app", f, public, str(external), str(b[1]), name)
                run_image(program, "check-pool-profile-fixture", f, public, str(external), str(b[1]), external.name)
            with disk.open("rb") as f:
                run_image(program, "check-pool-profile-fixture", f, public, str(out / "format-fixtures" / "a3-document.docx"), str(b[1]), "a3-document.docx")
            print(f"GUEST133 {kind} removed protected entry absent on cold disk, original download and unrelated DOCX exact PASS", flush=True)
            verify(program, disk, public, pkg)
        capsule=out/"000-0.capsule";portable_capsule_fixture(unsigned,capsule)
        with disk.open("r+b") as f:
            run_image(program,"put-pool-profile-fixture",f,public,str(capsule),str(b[1]),capsule.name)
        with guest(out/"capsule-import",disk,protected,memory_mib=memory_mib,cpus=cpus) as d:
            guest_capsule_import(d,b,protected);verify_root_lifecycle(d,1,memory_mib)
        with guest(out/"capsule-restored-write",disk,protected,memory_mib=memory_mib,cpus=cpus) as d:
            guest_capsule_write(d,b,protected);verify_root_lifecycle(d,1,memory_mib)
        with guest(out/"capsule-restored-launch",disk,protected,memory_mib=memory_mib,cpus=cpus) as d:
            guest_catalog_launch(d,b,protected,restored=True);verify_root_lifecycle(d,1,memory_mib)
        with disk.open("rb") as f:
            run_image(program,"check-pool-profile-fixture",f,public,str(capsule),str(b[1]),capsule.name)
        verify(program,disk,public,pkg)
    with guest(out / "poweroff", disk, protected, memory_mib=memory_mib, peer=peer, cpus=cpus) as d:
        poweroff(d, a)
        verify_root_lifecycle(d, 1, memory_mib)
    verify(program, disk, public, pkg)
    if peer is not None:
        verify_peer(program, peer, public, pkg, peer_digest)
        # Both signed disks can independently serve as the system disk; this
        # does NOT establish simultaneous mount or cross-volume copying.
        original = sparse_digest(disk)
        with guest(out / "peer-fresh", peer, protected, memory_mib=memory_mib, peer=disk, cpus=cpus) as d:
            fresh(d, protected)
            verify_root_lifecycle(d, 1, memory_mib)
        verify_peer(program, disk, public, pkg, original)
        verify(program, peer, public, pkg)
        print("GUEST132 two independent 1 TB disks: boot/use each as primary, peer preservation PASS (not concurrent mount)", flush=True)
    if single_data:
        single_data_acceptance(out,disk,(a,b),memory_mib,disk_bytes,cpus)
        verify(program,disk,public,pkg)
        if endurance_cycles:
            endurance_acceptance(out,disk,a,memory_mib,endurance_cycles,endurance_seconds,cpus)
            verify(program,disk,public,pkg)
    print("GUEST132 PASS: fresh setup, lock/unlock, logout, distinct second user, guest reset, cold account identity, guest poweroff and signed generation", flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--protected", action="store_true", help="exercise a password-protected second account with TCG RDRAND")
    p.add_argument("--capacity-only", action="store_true", help="requires separate CI-only kernel")
    p.add_argument("--memory-mib", type=int, default=4096, help="configured guest RAM in MiB")
    p.add_argument("--disk-bytes",type=int,default=DISK_BYTES,choices=(DISK_BYTES,200_000_000_000,500_000_000_000,TB_BYTES))
    p.add_argument("--dual-1tb",action="store_true",help="two independently signed 1 TB disks, verify unmounted peer preservation")
    p.add_argument("--shared-1tb",action="store_true",help="system and explicitly shared data volume, each 1 TB")
    p.add_argument("--single-data",action="store_true",help="one 1 TB system disk, both profiles share its actual allocator capacity")
    p.add_argument("--endurance-cycles",type=int,default=0,help="normal installed native create/close and lock/unlock cycles")
    p.add_argument("--endurance-seconds",type=int,default=0,help="minimum uninterrupted active guest time")
    p.add_argument("--cpus",type=int,default=1,help="configured logical CPUs; AP startup is not application SMP")
    p.add_argument("--multi-explorer", action="store_true", help="installed two-window Deep Drop and session lifecycle")
    args = p.parse_args()
    if args.cpus<=0: p.error("CPU count must be positive")
    if args.memory_mib <= 0: p.error("RAM must be positive")
    main(args.efi.resolve(), args.output.resolve(), args.protected, args.capacity_only, args.memory_mib,args.disk_bytes,args.dual_1tb,args.shared_1tb,args.single_data,args.endurance_cycles,args.endurance_seconds,args.cpus,args.multi_explorer)
