"""Read-only replay against the two exact published stage 126 media artifacts."""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import time
from pathlib import Path
from contextlib import nullcontext
from zipfile import ZipFile

from irq_trace_accept_859 import HEADER
from native_desktop_acceptance import events
from native_forced_stop_verify import records
from test import firmware_path
from test_deep_drop_guest import Run
from test_desktop_v0 import Desktop
from test_explorer_app_125_guest import TAG, SERIAL
from test_stylefs_paged_guest_34 import fixture, host_idle_sample, N, START, read_sector

APP_ROOT = "build/x86_64/"
ISO_HASH = "2d9bbe75cbd0e0080fa995d8ebf5008e0a8eca788ae51d594c9befda2597780f"
APP_HASH = "28dd6f6b69a49bbd846474a6c4f396d0ed5327480f438cff196075e7ca0a58ed"
TEXT = b"STYLEOS NATIVE TEXT-CALL"
TEXT_KEYS = ("pid", "gen", "root", "window", "bytes", "status", "generation")
PARK = b"STYLEOS TEA70 PARK"
CALL = b"STYLEOS EXPLORER114 CALL"
CALL_KEYS = ("pid", "op", "status", "value")


def region(frame, bounds):
    left, top, right, bottom = bounds
    assert 0 <= left < right <= frame.w and 0 <= top < bottom <= frame.h
    return b"".join(
        frame.pixels[(y * frame.w + left) * 3 : (y * frame.w + right) * 3]
        for y in range(top, bottom)
    )


def audit(bundle, fixture_tool, out):
    if not __debug__:
        raise RuntimeError("Audit replay requires Python assertions")
    out = out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    iso, app, volume, raw = [
        out / name
        for name in ("verified.iso", "Explorer.tea", "slice.raw", "audit.raw")
    ]
    # GitHub downloads expand artifacts. The same two hashes also permit a local ZIP.
    with nullcontext(bundle) if bundle.is_dir() else ZipFile(bundle) as source:
        for path, entry, digest in [
            (iso, "StyleOS-owned-shell-865.iso", ISO_HASH),
            (app, "explorer-app-125/Explorer.tea", APP_HASH),
        ]:
            name = APP_ROOT + entry
            data = (
                (source / name).read_bytes()
                if isinstance(source, Path)
                else source.read(name)
            )
            assert hashlib.sha256(data).hexdigest() == digest
            path.write_bytes(data)
    subprocess.run([fixture_tool, "newtea125", volume, app], check=True)
    fixture(raw, N, volume, TAG)
    nvram = out / "vars.fd"
    shutil.copyfile(firmware_path("OVMF_VARS", "OVMF_VARS"), nvram)
    serial, trace = out / "serial.log", out / "interrupts.log"
    cmd = [
        "qemu-system-x86_64",
        "-machine",
        "q35",
        "-accel",
        "tcg,thread=single",
        "-smp",
        "1",
        "-m",
        "128M",
        "-display",
        "none",
        "-vga",
        "std",
        "-net",
        "none",
        "-serial",
        f"file:{serial}",
        "-qmp",
        "stdio",
        "-monitor",
        "none",
        "-no-reboot",
        "-S",
        "-drive",
        f'if=pflash,format=raw,readonly=on,file={firmware_path("OVMF_CODE","OVMF_CODE")}',
        "-drive",
        f"if=pflash,format=raw,file={nvram}",
        "-boot",
        "order=d,strict=on",
        "-cdrom",
        str(iso),
        "-device",
        "piix3-ide,id=styleos-ide,bus=pcie.0,addr=0x5",
        "-drive",
        f"if=none,id=data,format=raw,file={raw}",
        "-device",
        f"ide-hd,id=s856-disk,bus=styleos-ide.1,unit=0,drive=data,serial={SERIAL}",
        "-d",
        "int,guest_errors",
        "-D",
        str(trace),
    ]
    require_version = subprocess.check_output(
        [cmd[0], "--version"], text=True
    ).splitlines()[0]
    assert require_version.startswith("QEMU emulator version 8.2.2 ")
    summary = {
        "qemu": require_version,
        "package_sha256": APP_HASH,
        "iso_sha256": ISO_HASH,
    }
    with (out / "qemu.log").open("wb") as err, subprocess.Popen(
        cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err
    ) as proc:
        try:
            d = Desktop(proc, serial, out)
            assert "QMP" in d.receive()
            d.call("qmp_capabilities")
            d.call("cont")
            r = Run(d, serial, out)
            r.line(b"STYLEOS DESKTOP READY")
            d.call(
                "input-send-event",
                events=[{"type": "rel", "data": {"axis": "x", "value": 20}}],
            )
            r.line(b"SFS39 INPUT READ PASS")
            d.key("f2")
            r.line(b"SFS42 ROOT ROWS")
            d.key("down")
            d.key("down")
            d.key("ret")
            r.line(b"SFS42 ENTER DIRECTORY")
            d.key("ret")
            owner = r.receipt(
                b"STYLEOS TEA69 LAUNCHED", ("pid", "gen", "root", "window")
            )
            pid, gen = owner["pid"], owner["gen"]

            def parked():
                r.receipt(PARK, ("pid", "gen"), pid=pid, gen=gen)

            def changed_frame(runs):
                return r.receipt(
                    TEXT,
                    TEXT_KEYS,
                    pid=pid,
                    gen=gen,
                    root=owner["root"],
                    window=0,
                    status=0,
                    bytes=12 + runs * 280,
                )

            def click(x, y, runs):
                point = events(r.lines())[-1]
                d.x, d.y = point["x"], point["y"]
                r.mark()
                d.click(x, y)
                changed_frame(runs)
                parked()

            def visible(name, matches):
                deadline = time.monotonic() + 10
                while time.monotonic() < deadline and proc.poll() is None:
                    if matches(d.screen(name)):
                        return
                    time.sleep(0.05)
                raise RuntimeError(f"Expected visible pixels in {name}")

            def properties_visible(frame):
                # Digest of the inspected published x.txt property rows, outside the pointer.
                data = region(frame, (267, 219, 660, 370))
                return (
                    hashlib.sha256(data).hexdigest()
                    == "4a9ddb6a691d2e9cf96d14dff9da4dd3f1ea90a1cc1b38713ce706a871a9b8e6"
                )

            def disk():
                return next(
                    v["stats"]
                    for v in d.call("query-blockstats")
                    if v.get("qdev", "").endswith("s856-disk")
                )

            changed_frame(23)
            parked()
            r.mark()
            t0 = disk()
            idle = host_idle_sample(proc, 10)
            t1 = disk()
            idle_lines = r.lines()[r.point :]
            summary["idle"] = {
                **idle,
                "app_text_frames": len(records(idle_lines, TEXT, TEXT_KEYS)),
                "explorer_calls": len(records(idle_lines, CALL, CALL_KEYS)),
                "reads": t1["rd_operations"] - t0["rd_operations"],
            }
            click(290, 265, 23)
            # A printable key with no action in this view must not change the list.
            # Count any complete window publication even if the pixels are identical.
            list_before = d.screen("list-before-key")
            r.mark()
            d.key("a")
            parked()
            publications = records(r.lines()[r.point :], TEXT, TEXT_KEYS)
            summary["unhandled_key_text_bytes"] = [
                v["bytes"]
                for _, v in publications
                if v["pid"] == pid and v["status"] == 0
            ]
            list_bounds = (263, 185, 700, 445)
            visible(
                "list-after-key",
                lambda frame: region(frame, list_bounds)
                == region(list_before, list_bounds),
            )
            r.mark()
            d.key("ret")
            changed_frame(17)
            parked()
            click(258, 160, 18)
            visible("properties-before-f10", properties_visible)
            r.mark()
            d.key("f10")
            r.line(b"STYLEOS DESKTOP SHELL RESTART")
            # The button closes the existing properties view. The same process
            # can then reopen it on the previously selected x.txt.
            click(258, 160, 17)
            click(258, 160, 18)
            visible("properties-after-f10", properties_visible)
            summary["f10_same_owner_and_file_properties"] = True
            click(258, 160, 17)
            r.mark()
            d.key("f6")
            r.until(
                lambda lines: any(
                    l in (b"STYLEOS DESKTOP INPUT RU", b"STYLEOS DESKTOP INPUT EN")
                    for l in lines
                ),
                "global F6",
            )
            summary["f6_language_in_shell"] = True
            summary["f6_app_text_frames"] = len(
                records(r.lines()[r.point :], TEXT, TEXT_KEYS)
            )
            click(420, 161, 17)
            visible(
                "button-theme",
                lambda frame: region(frame, (700, 420, 701, 421))
                == bytes.fromhex("46423d"),
            )
            summary["theme_button_warm"] = True
            click(420, 161, 17)
            # Exact QMP read difference for refresh of the three-row approved root.
            mark = disk()
            r.mark()
            click(106, 160, 23)
            r.receipt(CALL, CALL_KEYS, pid=pid, op=0x146, status=0)
            end = disk()
            summary["refresh_three_root_rows"] = {
                k: end[k] - mark[k] for k in ("rd_operations", "rd_bytes", "wr_bytes")
            }
            r.mark()
            d.key("f5")
            r.until(
                lambda lines: any(e["key"] == 0x3F for e in events(lines)),
                "F5 key processed",
            )
            summary["f5_app_refresh_calls"] = sum(
                v["op"] == 0x146
                for _, v in records(r.lines()[r.point :], CALL, CALL_KEYS)
            )
            d.call("stop")
            summary["disk_writes"] = disk()["wr_bytes"]
            summary["owner"] = owner
            d.call("quit")
            assert proc.wait(timeout=15) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait(timeout=15)
    traced = trace.read_text()
    headers = list(HEADER.finditer(traced))
    calls = []
    for i, m in enumerate(headers):
        if m[5] != "3" or m[2] != "80" or m[4] != "1":
            continue
        block = traced[
            m.start() : headers[i + 1].start() if i + 1 < len(headers) else len(traced)
        ]
        root = int(re.search(r"\bCR3=([0-9a-fA-F]+)", block)[1], 16)
        if root != owner["root"]:
            continue
        calls.append(int(re.search(r"\bRAX=([0-9a-fA-F]+)", block)[1], 16))
    serial_calls = [
        v["op"] for _, v in records(r.lines(), CALL, CALL_KEYS) if v["pid"] == pid
    ]
    assert [op for op in calls if 0x140 <= op <= 0x146] == serial_calls and serial_calls
    summary["matched_directory_syscalls"] = len(serial_calls)
    summary["confirmed_int80_in_app_root"] = len(calls)
    assert summary["disk_writes"] == 0
    assert b"".join(read_sector(raw, x) for x in range(START, N)) == volume.read_bytes()
    raw.unlink()
    (out / "audit.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary), flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("bundle", type=Path)
    p.add_argument("fixture_tool", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    audit(args.bundle, args.fixture_tool, args.output)
