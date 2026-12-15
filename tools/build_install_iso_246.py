#!/usr/bin/env python3
"""Build a signed, self-contained UEFI installation ISO.

The embedded sparse image contains the installed loader's ESP only.
The target GPT, StyleFS and signed generation are created by the guest.
The explicit public key is part of the trusted installer build.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

import make_disk
from build_installed_boot import build as build_loader
from install_stylefs import ROOT, SOURCES
from make_desktop_iso import create_iso


def c_array(out, name, data):
    out.write(f"static const uint8_t {name}[] = {{\n")
    for at in range(0, len(data), 24):
        out.write("    " + ",".join(f"0x{v:02x}" for v in data[at:at+24]) + ",\n")
    out.write("};\n")


def payload(package, public, esp, output):
    # The independent 64 MiB ESP is compactly encoded in physical order;
    # no preformatted StyleFS pool or target GPT is embedded.
    packed = bytearray()
    extents = []
    digest = hashlib.sha512()
    with esp.open("rb") as stream:
        stream.seek(make_disk.ESP_START_LBA * 512)
        for i in range(make_disk.ESP_SECTORS):
            data = stream.read(512)
            if len(data) != 512:
                raise ValueError("truncated installed ESP")
            digest.update(data)
            if not any(data):
                continue
            if extents and extents[-1][0] + extents[-1][1] == i * 512:
                extents[-1][1] += 512
            else:
                extents.append([i * 512, 512, len(packed)])
            packed.extend(data)
    if not extents:
        raise ValueError("empty installed ESP")
    with output.open("x", encoding="ascii") as out:
        c_array(out, "installer_public", public.read_bytes())
        c_array(out, "installer_esp_hash", digest.digest())
        c_array(out, "installer_generation", package.read_bytes())
        c_array(out, "installer_esp_bytes", packed)
        out.write("static const struct installer_extent installer_extents[] = {\n")
        for first, length, offset in extents:
            out.write(f"    {{{first},{length},{offset}}},\n")
        out.write("};\n")


def build(package, public, output):
    package = package.resolve(strict=True)
    public = public.resolve(strict=True)
    output = output.resolve()
    if output.exists() or output == package or output == public:
        raise ValueError("installation ISO output must be new")
    key = public.read_bytes()
    if len(key) != 32 or not any(key):
        raise ValueError("explicit raw Ed25519 public key required")
    if not package.is_file() or package.stat().st_size < 640:
        raise ValueError("signed generation required")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".install-iso-", dir=output.parent) as temp:
        directory = Path(temp)
        loader = build_loader(public, directory / "loader", single_pool=True)
        esp = make_disk.create_disk(loader, directory / "esp-carrier.raw")
        payload(package, public, esp, directory / "installer_payload.h")
        vendor = ROOT / "third_party/monocypher"
        sources = [ROOT / "installer/uefi_install.c", ROOT / "installer/install_core.c",
                   ROOT / "installer/hardware_inventory.c", ROOT / "kernel/acpi_madt_806.c",
                   ROOT / "kernel/runtime.c", ROOT / "arch/x86_64/serial.c",
                   *(ROOT / "kernel" / f"{s}.c" for s in
                     (*SOURCES, "pool_control_130", "update_reserve_130",
                      "installed_manifest", "pool_generation_130")),
                   vendor / "monocypher.c", vendor / "monocypher-ed25519.c"]
        objects = []
        for i, source in enumerate(sources):
            obj = directory / f"{i}.obj"
            subprocess.run(["clang", "--target=x86_64-pc-win32-coff", "-std=c11", "-O2",
                            "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
                            "-mno-red-zone", "-mno-sse", "-mno-mmx", "-msoft-float",
                            "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
                            "-mno-stack-arg-probe", "-DSTYLEOS_PAGED_GUEST_34",
                            "-DSTYLEOS_SINGLE_POOL_BOOT_130", "-DSTYLEFS_HOST_FORMAT",
                            "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include",
                            "-I", ROOT / "boot/x86_64", "-I", vendor, "-I", directory,
                            "-c", source, "-o", obj], check=True)
            objects.append(obj)
        efi = directory / "BOOTX64.EFI"
        subprocess.run(["lld-link", "/subsystem:efi_application", "/entry:efi_main",
                        "/machine:x64", "/nodefaultlib", "/timestamp:0", "/fixed:no",
                        "/dynamicbase", "/nxcompat", "/out:" + str(efi), *objects], check=True)
        create_iso(efi, output)
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generation", type=Path, required=True)
    parser.add_argument("--public", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    print(build(args.generation, args.public, args.output))
