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
from test_reverse_production_delete_240 import verify_recoverable_delete
from test_space_lifecycle_guest_133 import poweroff_live_desktop


def blank(path, size):
    with path.open("xb") as f:
        f.truncate(size)


def check_hardware(desktop, memory_mib, cpus):
    lines = complete_serial_lines(desktop.uart.read_bytes())
    ready = lines.index(b"STYLEOS INSTALL246 CONFIRM READY")
    def record(prefix, pattern):
        selected = [line for line in lines[:ready] if line.startswith(prefix)]
        require(len(selected) == 1, f"missing/duplicate hardware receipt: {prefix!r}")
        match = re.fullmatch(pattern, selected[0])
        require(match, f"invalid hardware receipt: {selected[0]!r}")
        return match
    firmware = record(b"STYLEOS INSTALL249 FIRMWARE ",
                      rb"STYLEOS INSTALL249 FIRMWARE uefi=(\d+) revision=(\d+) secure_boot=([012]) setup_mode=([012])")
    require(2 <= int(firmware[1]) >> 16 and int(firmware[1]) <= 0xffffffff and
            int(firmware[2]) <= 0xffffffff and
            not (firmware[3] == b"2" and firmware[4] == b"2"),
            "invalid firmware observation")
    print(f"INSTALL249 firmware reported UEFI {int(firmware[1]) >> 16}."
          f"{int(firmware[1]) & 65535}, Secure Boot code {firmware[3].decode()}, "
          f"Setup Mode code {firmware[4].decode()} (0=unknown,1=off,2=on)", flush=True)
    cpu = record(b"STYLEOS INSTALL247 CPU ",
                 rb"STYLEOS INSTALL247 CPU vendor=([^ ]{12}) known=(\d+) present=(\d+) enabled=(\d+) cores=(\d+)")
    require(cpu[1] in (b"GenuineIntel", b"AuthenticAMD") and
            int(cpu[2]) == 1 and int(cpu[3]) == cpus and int(cpu[4]) == cpus
            and 0 < int(cpu[5]) <= cpus, "firmware CPU inventory mismatch")
    memory = record(b"STYLEOS INSTALL247 MEMORY ",
                    rb"STYLEOS INSTALL247 MEMORY known=(\d+) conventional=(\d+)")
    capacity = memory_mib * 1048576
    require(int(memory[1]) == 1 and capacity * 3 // 4 < int(memory[2]) <= capacity,
            "firmware memory inventory mismatch")
    display = record(b"STYLEOS INSTALL247 DISPLAY ",
                     rb"STYLEOS INSTALL247 DISPLAY known=(\d+) width=(\d+) height=(\d+)")
    require(int(display[1]) == 1 and int(display[2]) >= 320 and int(display[3]) >= 240,
            "missing firmware display")
    summary = record(b"STYLEOS INSTALL247 PCI SUMMARY ",
                     rb"STYLEOS INSTALL247 PCI SUMMARY complete=(\d+) total=(\d+) storage=(\d+) display=(\d+) network=(\d+) audio=(\d+) usb=(\d+)")
    rows = []
    for line in lines[:ready]:
        if not line.startswith(b"STYLEOS INSTALL247 PCI segment="):
            continue
        row = re.fullmatch(rb"STYLEOS INSTALL247 PCI segment=(\d+) bus=(\d+) device=(\d+) function=(\d+) vendor=(\d+) product=(\d+) class=(\d+) subclass=(\d+) interface=(\d+)", line)
        require(row, "invalid PCI row")
        rows.append(tuple(map(int, row.groups())))
    require(int(summary[1]) == 1 and int(summary[2]) == len(rows) and
            len({r[:4] for r in rows}) == len(rows), "PCI census incomplete")
    require(int(summary[3]) == sum(r[6] == 1 for r in rows) > 0 and
            int(summary[4]) == sum(r[6] == 3 for r in rows) > 0,
            "missing storage/display PCI functions")
    require(int(summary[5]) == sum(r[6] == 2 for r in rows) and
            int(summary[6]) == sum(r[6] == 4 and r[7] in (1, 3) for r in rows) and
            int(summary[7]) == sum(r[6] == 12 and r[7] == 3 for r in rows),
            "PCI categories inconsistent")
    print(f"INSTALL247 firmware hardware inventory: {cpus} CPUs, {memory_mib} MiB configured, "
          f"{len(rows)} PCI functions PASS", flush=True)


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
    with guest(output / "cancel", disk, protected=True, memory_mib=2048, cpus=2, iso=iso) as desktop:
        wait(desktop, b"STYLEOS INSTALL246 CONFIRM READY", seconds=120)
        check_hardware(desktop, 2048, 2)
        desktop.screen("installer-confirm-cancel")
        desktop.key("esc")
        wait(desktop, b"STYLEOS INSTALL246 CANCELLED", seconds=120)
        require(desktop.proc.wait(timeout=120) == 0, "cancel did not power off")
    with disk.open("rb") as f:
        while data := f.read(1024 * 1024):
            require(not any(data), "cancel modified blank target")

    with guest(output / "install", disk, protected=True, iso=iso) as desktop:
        wait(desktop, b"STYLEOS INSTALL246 CONFIRM READY", seconds=120)
        check_hardware(desktop, 4096, 1)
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
    print("INSTALL246 ISO -> blank disk -> poweroff -> no ISO -> ordinary OOBE "
          "-> account and file cold entry PASS", flush=True)

    # Reuse the production Reverse scenario on the actual ISO-installed disk.
    # No host reformat, provisioning or replacement of this disk is allowed.
    reverse_output = output / "installed-reverse"
    reverse_output.mkdir()
    verify_recoverable_delete(reverse_output, disk, public, package, program, alice)
    print("INSTALL251 ISO-installed ordinary Reverse cold restore PASS", flush=True)
    disk.unlink()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(strict=True), args.output.resolve())
