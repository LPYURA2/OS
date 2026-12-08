#!/usr/bin/env python3
"""Observe actual firmware CPU topology in the unmodified installed EFI.
Stop at the discovery receipt; this is not boot or SMP execution acceptance.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import time
from test import firmware_path

MARKER = b"STYLEOS HW132 CPU "


def verify(line, cpus, packages, cores):
    if not line.startswith(MARKER) or not line.endswith(b" smp=disabled"):
        raise ValueError("missing CPU inventory receipt")
    fields = {}
    for token in line[len(MARKER):].split()[:-1]:
        match = re.fullmatch(rb"([a-z-]+)=0x([0-9a-f]{16})", token)
        if not match or match[1] in fields:
            raise ValueError("malformed or duplicate CPU inventory field")
        fields[match[1]] = int(match[2], 16)
    expected = {b"mp-status": 0, b"madt-known": 1, b"madt-enabled": cpus,
                b"present": cpus, b"enabled": cpus, b"healthy-enabled": cpus,
                b"packages": packages, b"cores": cores, b"madt-count-agrees": 1,
                b"madt-ids": 1, b"live-bsp": 1}
    if (set(fields) != set(expected) | {b"hypervisor-bit", b"bsp-id"}
            or any(fields[key] != value for key, value in expected.items())
            or fields[b"hypervisor-bit"] not in (0, 1)):
        raise ValueError(f"firmware topology disagrees: {fields!r}, expected {expected!r}")
    return {key.decode(): value for key, value in fields.items()}


def verify_contract():
    fields = {b"hypervisor-bit": 1, b"mp-status": 0, b"madt-known": 1,
              b"madt-enabled": 4, b"present": 4, b"enabled": 4,
              b"healthy-enabled": 4, b"packages": 2, b"cores": 4,
              b"bsp-id": 0, b"madt-count-agrees": 1,
              b"madt-ids": 1, b"live-bsp": 1}

    def receipt(values):
        return MARKER + b" ".join(k + ("=0x%016x" % v).encode()
                                  for k, v in values.items()) + b" smp=disabled"

    verify(receipt(fields), 4, 2, 4)
    for key in (b"madt-ids", b"live-bsp", b"madt-count-agrees", b"mp-status", b"present"):
        bad = dict(fields)
        bad[key] = 2
        try:
            verify(receipt(bad), 4, 2, 4)
        except ValueError:
            continue
        raise AssertionError(f"invalid receipt accepted: {key!r}")
    print("CPU132 guest verifier: valid and five invalid receipts PASS", flush=True)


def run(disk, output):
    verify_contract()
    q = shutil.which("qemu-system-x86_64")
    code = firmware_path("OVMF_CODE", "OVMF_CODE")
    var = firmware_path("OVMF_VARS", "OVMF_VARS")
    if not q or not code or not var:
        raise RuntimeError("QEMU and OVMF are mandatory")
    output.mkdir(parents=True, exist_ok=False)
    # Guest sees the topology, not the host processor configuration.
    for packages, cores_per_package, threads in ((1, 1, 1), (1, 4, 1), (2, 2, 1), (1, 2, 2)):
        cpus = packages * cores_per_package * threads
        d = output / f"p{packages}-c{cores_per_package}-t{threads}"
        d.mkdir()
        nvram, uart = d / "vars.fd", d / "serial.log"
        shutil.copyfile(var, nvram)
        cmd = [q, "-machine", "q35", "-accel", "tcg,thread=single", "-cpu", "max,vendor=GenuineIntel",
               "-smp", f"{cpus},sockets={packages},cores={cores_per_package},threads={threads}",
               "-m", "512M", "-display", "none", "-vga", "std", "-net", "none",
               "-serial", f"file:{uart}", "-monitor", "none", "-no-reboot",
               "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
               "-drive", f"if=pflash,format=raw,file={nvram}",
               "-drive", f"if=none,id=styleos,format=raw,readonly=on,file={disk}",
               "-device", "virtio-blk-pci,drive=styleos,bootindex=1"]
        (d / "command.json").write_text(json.dumps(cmd, indent=2))
        with (d / "qemu.log").open("wb") as log, subprocess.Popen(cmd, stdout=log, stderr=log) as vm:
            try:
                deadline = time.monotonic() + 90
                while time.monotonic() < deadline:
                    raw = uart.read_bytes() if uart.exists() else b""
                    lines = [line.rstrip(b"\r") for line in raw.split(b"\n")[:-1]]
                    matches = [line for line in lines if line.startswith(MARKER)]
                    if matches:
                        if len(matches) != 1:
                            raise RuntimeError("unexpected repeated discovery receipt")
                        result = verify(matches[0], cpus, packages, packages * cores_per_package)
                        (d / "result.json").write_text(json.dumps(result, indent=2) + "\n")
                        print(f"CPU132 real firmware inventory PASS {cpus} logical CPUs, {packages} packages, "
                              f"{packages * cores_per_package} cores; SMP disabled", flush=True)
                        break
                    if vm.poll() is not None or any(b" FAIL " in line for line in lines):
                        raise RuntimeError(f"guest stopped before discovery: {raw[-4000:]!r}")
                    time.sleep(.05)
                else:
                    raise RuntimeError(f"no complete CPU discovery receipt: {d}")
            finally:
                if vm.poll() is None:
                    vm.terminate()
                    try:
                        vm.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        vm.kill()
                        vm.wait()


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--raw", required=True, type=Path)
    p.add_argument("--output", required=True, type=Path)
    a = p.parse_args()
    run(a.raw.resolve(), a.output.resolve())
