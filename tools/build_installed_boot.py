#!/usr/bin/env python3
"""Build the independent signed-generation EFI loader, not a kernel profile."""
import argparse
from pathlib import Path
import subprocess

from install_stylefs import ROOT, SOURCES


def build(public, output, *, single_pool=False):
    key = Path(public).read_bytes()
    if len(key) != 32 or not any(key):
        raise ValueError("raw Ed25519 public key required")
    output = Path(output)
    output.mkdir(parents=True, exist_ok=False)
    (output / "installed_boot_key.h").write_text(
        "static const unsigned char installed_boot_key[32]={" +
        ",".join(str(x) for x in key) + "};\n")
    vendor = ROOT / "third_party/monocypher"
    sources = [ROOT / "boot/x86_64/installed_boot.c", ROOT / "boot/x86_64/trial_watchdog.c", ROOT / "arch/x86_64/serial.c",
               ROOT / "kernel/runtime.c",
               *(ROOT / "kernel" / f"{s}.c" for s in
                 (*SOURCES, "installed_update", "installed_manifest", "installed_generation",
                  *(("pool_control_130", "update_reserve_130", "pool_generation_130") if single_pool else ()))),
               vendor / "monocypher.c", vendor / "monocypher-ed25519.c"]
    objects = []
    for i, source in enumerate(sources):
        obj = output / f"{i}.obj"
        subprocess.run(["clang", "--target=x86_64-pc-win32-coff", "-std=c11", "-O2",
                        "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
                        "-mno-red-zone", "-mno-sse", "-mno-mmx", "-msoft-float",
                        "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
                        "-mno-stack-arg-probe", "-DSTYLEOS_PAGED_GUEST_34=1",
                        *(["-DSTYLEOS_SINGLE_POOL_BOOT_130=1"] if single_pool else []),
                        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include",
                        "-I", ROOT / "boot/x86_64", "-I", vendor, "-I", output,
                        "-c", source, "-o", obj], check=True)
        objects.append(obj)
    efi = output / "BOOTX64.EFI"
    subprocess.run(["lld-link", "/subsystem:efi_application", "/entry:efi_main",
                    "/machine:x64", "/nodefaultlib", "/timestamp:0", "/fixed:no",
                    "/dynamicbase", "/nxcompat", "/out:" + str(efi), *objects], check=True)
    return efi


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--public", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--single-pool", action="store_true", help="isolated single-pool diagnostic loader")
    a = p.parse_args()
    build(a.public.resolve(), a.output.resolve(), single_pool=a.single_pool)
