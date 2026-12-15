#!/usr/bin/env python3
"""Reproduce the ordinary ISO/blank disk blocker without host installation.

This is a blocking diagnostic, not installation acceptance. It must not
return success merely because the desktop EFI booted or rejected the disk.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import time

from test_installed_stylefs_guest import complete_serial_lines, require, stats
from test_users_guest_132 import DISK_BYTES, guest

KNOWN_FAILURE = b"132-signed-user-pool-required"


def probe(iso, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(["qemu-system-x86_64", "--version"], text=True)
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version), "requires QEMU 8.2.2")
    disk = output / "blank.raw"
    with disk.open("xb") as image:
        image.truncate(DISK_BYTES)
    # No host formatter, signed-pool helper, seeded account or GPT. The
    # newly truncated regular file reads as zero across its entire length.
    with disk.open("rb") as image:
        require(image.read(1024 * 1024) == bytes(1024 * 1024), "not blank")
        image.seek(-1024 * 1024, 2)
        require(image.read() == bytes(1024 * 1024), "not blank tail")

    result = "no installer completion; ordinary ISO startup not accepted"
    with guest(output / "iso-blank", disk, iso=iso) as desktop:
        deadline = time.monotonic() + 180
        while time.monotonic() < deadline:
            lines = complete_serial_lines(desktop.uart.read_bytes()) if desktop.uart.exists() else []
            failure = next((line for line in lines if KNOWN_FAILURE in line), None)
            if failure is not None:
                result = "reproduced blocker: " + failure.decode(errors="replace")
                break
            failure = next((line for line in lines if b" FAIL " in line), None)
            if failure is not None:
                result = "different guest failure: " + failure.decode(errors="replace")
                break
            if any(line.startswith((b"STYLEOS USER VIEW132 CHOICE",
                                     b"STYLEOS DESKTOP READY")) for line in lines):
                result = "reached setup/desktop from ISO; disk-only install still unproved"
                break
            if desktop.proc.poll() is not None:
                result = f"guest exited before installer proof: {desktop.proc.returncode}"
                break
            time.sleep(.1)
        if desktop.proc.poll() is None:
            try:
                desktop.screen("iso-blank-stop")
                accounting = stats(desktop)
                (output / "disk-stats.json").write_text(json.dumps(accounting, indent=2))
            except (RuntimeError, OSError) as exc:
                print(f"failure evidence unavailable: {exc}", flush=True)
        if desktop.uart.exists():
            print(desktop.uart.read_bytes()[-12000:].decode(errors="replace"), flush=True)
    (output / "result.txt").write_text(result + "\n")
    raise RuntimeError(result + "; positive installation acceptance remains blocked")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    probe(args.iso.resolve(strict=True), args.output.resolve())
