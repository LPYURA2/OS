#!/usr/bin/env python3
"""Disposable installed Reverse candidate, not a shipping image or full acceptance."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from install_stylefs import helper, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import complete_serial_lines, require, wait
from test_users_guest_132 import (
    DISK_BYTES, SESSION, fresh, guest, initial_welcome, keys, private_file,
    session, verify,
)

BARRIER = b"STYLEOS REVERSE194 BARRIER"
EDIT = b"STYLEOS SYSTEM EXPLORER RECEIPT"


def assert_barrier_receipts(lines, expected_profiles):
    """Prove successful protected publication preceded each native receipt."""
    barriers = []
    successful_creates = []
    for index, line in enumerate(lines):
        if line.startswith(BARRIER):
            fields = re.fullmatch(
                BARRIER + rb" pid=0x([0-9a-f]+) profile=0x([0-9a-f]+)"
                rb" session=0x([0-9a-f]+) before=0x([0-9a-f]+)"
                rb" after=0x([0-9a-f]+)", line,
            )
            require(fields, "malformed barrier evidence")
            pid, profile, sid, before, after = (
                int(value, 16) for value in fields.groups()
            )
            require(pid and profile and sid and before < after,
                    "no durable history advance")
            barriers.append((index, pid, profile))
        elif line.startswith(EDIT):
            fields = re.fullmatch(
                EDIT + rb" pid=0x([0-9a-f]+) op=0x0*5"
                rb" status=0x0+ directory=0x([0-9a-f]+)", line,
            )
            if fields:
                successful_creates.append(
                    (index, int(fields[1], 16), int(fields[2], 16))
                )
    require([entry[2] for entry in barriers] == expected_profiles,
            "wrong profile or number of protected boundaries")
    require(len(successful_creates) == len(barriers),
            "missing or unprotected native create")
    for barrier, receipt in zip(barriers, successful_creates):
        require(barrier[0] < receipt[0] and barrier[1:] == receipt[1:],
                "create receipt did not follow its own boundary")


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(
        ["qemu-system-x86_64", "--version"], text=True
    )
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version),
            "acceptance requires QEMU 8.2.2")
    disk = output / "installed.raw"
    public = output / "test-public.bin"
    package = output / "system.supdate"
    with tempfile.TemporaryDirectory(prefix="signing-", dir=output) as temp:
        secret = Path(temp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519",
                        "-out", secret], check=True)
        public.write_bytes(raw_public(secret))
        sign(efi, package, 13226, secret)
    install_signed_pool(package, public, disk, DISK_BYTES)
    program = helper(output)

    with guest(output / "fresh", disk) as desktop:
        alice, bob = fresh(desktop)
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()),
            [alice[1], bob[1]],
        )
    verify(program, disk, public, package)

    with guest(output / "cold", disk) as desktop:
        initial_welcome(desktop)
        keys(desktop, "ret")
        require(session(wait(desktop, SESSION, seconds=120))[:2] ==
                alice[:2], "cold profile mismatch")
        wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
        private_file(desktop, alice[1], True, "cold-duplicate")
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()), []
        )
        private_file(desktop, alice[1], False, "cold-new-file",
                     name="reverse194.txt")
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()), [alice[1]]
        )
    verify(program, disk, public, package)
    print("REVERSE194 installed candidate: two profiles, durable boundary "
          "before native create, cold duplicate refusal, new create PASS",
          flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(), args.output.resolve())
