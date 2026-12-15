#!/usr/bin/env python3
"""True ISO installation, remove ISO, then run ordinary first setup.

No host target provisioning or direct disk writes after initial truncation.
The test's signed media is not a public release or a Secure Boot assertion.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

from build_install_iso_246 import build
from install_stylefs import helper, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import complete_serial_lines, require, wait
from test_users_guest_132 import fresh, guest, private_file, verify
from test_reverse_installed_194 import weekly_login
from test_space_lifecycle_guest_133 import poweroff_live_desktop


def blank(path, size):
    with path.open("xb") as f:
        f.truncate(size)


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(["qemu-system-x86_64", "--version"], text=True)
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version), "requires QEMU 8.2.2")
    public = output / "public.bin"
    package = output / "generation.supdate"
    with tempfile.TemporaryDirectory(prefix="signing-", dir=output) as temp:
        secret = Path(temp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519",
                        "-out", secret], check=True)
        public.write_bytes(raw_public(secret))
        sign(efi, package, 13226, secret)
    iso = build(package, public, output / "StyleOS-install.iso")
    (output / "iso-sha256.txt").write_text(hashlib.sha256(iso.read_bytes()).hexdigest() + "\n")

    # Single small but real disk. The installer computes geometry from
    # the device, not this fixture size; no host-generated target GPT.
    disk = output / "installed.raw"
    size = 1024 * 1024 * 1024
    blank(disk, size)
    with guest(output / "cancel", disk, protected=True, iso=iso) as desktop:
        wait(desktop, b"STYLEOS INSTALL246 CONFIRM READY", seconds=120)
        desktop.screen("installer-confirm-cancel")
        desktop.key("esc")
        wait(desktop, b"STYLEOS INSTALL246 CANCELLED", seconds=120)
        require(desktop.proc.wait(timeout=120) == 0, "cancel did not power off")
    with disk.open("rb") as f:
        while data := f.read(1024 * 1024):
            require(not any(data), "cancel modified blank target")

    with guest(output / "install", disk, protected=True, iso=iso) as desktop:
        wait(desktop, b"STYLEOS INSTALL246 CONFIRM READY", seconds=120)
        desktop.screen("installer-confirm")
        desktop.key("ret")
        wait(desktop, b"STYLEOS INSTALL246 COMPLETE", seconds=600)
        lines = complete_serial_lines(desktop.uart.read_bytes())
        require(b"STYLEOS INSTALL246 RESULT status=0" in lines, "no verified installation")
        desktop.screen("installer-complete")
        desktop.key("ret")
        wait(desktop, b"STYLEOS INSTALL246 POWER OFF", seconds=120)
        require(desktop.proc.wait(timeout=120) == 0, "installer did not power off")

    program = helper(output)
    verify(program, disk, public, package)
    with disk.open("rb") as f:
        run_image(program, "verify-pool-empty-user", f)
    # Both subsequent commands have fresh OVMF variables and no CD device,
    # ISO file or installer boot index. Nothing can fall back to the ISO.
    with guest(output / "disk-first-setup", disk) as desktop:
        command = json.loads((output / "disk-first-setup/command.json").read_text())
        require(not any("installer-raw" in arg or str(iso) in arg for arg in command),
                "ISO still attached")
        alice, _ = fresh(desktop)
    verify(program, disk, public, package)
    with guest(output / "disk-cold-entry", disk) as desktop:
        weekly_login(desktop, alice, "installed-cold-login")
        private_file(desktop, alice[1], True, "installed-cold-file")
        poweroff_live_desktop(desktop, desktop.screen("installed-poweroff"), ())
    verify(program, disk, public, package)
    disk.unlink()
    print("INSTALL246 ISO -> blank disk -> poweroff -> no ISO -> ordinary OOBE "
          "-> account and file cold entry PASS", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(strict=True), args.output.resolve())
