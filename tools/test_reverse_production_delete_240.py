#!/usr/bin/env python3
"""Regression for ordinary recoverable deletion, on a disposable installed disk."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from install_stylefs import helper, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import require
from test_reverse_installed_194 import (
    absent_document, check_document, cold_delete_after_move,
    management_close, management_frames, management_open, policy_wait,
    rename_document, weekly_login,
)
from test_space_lifecycle_guest_133 import poweroff_live_desktop
from test_users_guest_132 import DISK_BYTES, fresh, guest, verify


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(["qemu-system-x86_64", "--version"], text=True)
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version), "requires QEMU 8.2.2")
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

    expected = output / "expected-audit.txt"
    expected.write_bytes(b"abc")
    with guest(output / "fresh", disk) as desktop:
        alice, _ = fresh(desktop)
    verify(program, disk, public, package)

    with guest(output / "create-audit", disk) as desktop:
        weekly_login(desktop, alice, "production-audit-login")
        identity = rename_document(desktop, alice[1], "audit.txt")
        poweroff_live_desktop(desktop, desktop.screen("audit-created"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)

    with guest(output / "delete-audit", disk) as desktop:
        # Existing real Explorer test cancels first, then confirms ordinary Delete.
        cold_delete_after_move(desktop, alice, identity)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")

    with guest(output / "cold-history", disk) as desktop:
        weekly_login(desktop, alice, "production-cold-history-login")
        frame = management_open(desktop)
        policy_wait(desktop, 0, lambda f: f == (1, 1, 0, 0))
        require(frame[0] == 1 and frame[1] == 0 and frame[2] > 0
                and frame[3] == expected.stat().st_size and frame[4] == 0
                and frame[8] == 1 and frame[9] == 2,
                "ordinary Delete lost its retained payload or history")
        desktop.screen("audit-retained-after-cold-boot")
        require(management_frames(desktop)[-1] == frame, "cold review changed")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("audit-review-poweroff"), ())
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")
    print("REVERSE240 normal image: ordinary Delete retained audit.txt after cold boot PASS",
          flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(), args.output.resolve())
