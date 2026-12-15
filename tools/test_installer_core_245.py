#!/usr/bin/env python3
"""Exercise the actual standalone installer core against fresh regular disks.

The ESP payload is the loader partition only; the target is never populated
by the host installer. The core itself lays out and formats every target.
This is NOT ISO boot or firmware target selection acceptance.
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

import make_disk
from build_installed_boot import build
from install_stylefs import ROOT, SOURCES, helper, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import require


def compile_core(output, cc):
    vendor = ROOT / "third_party/monocypher"
    program = output / f"{cc}-installer-core"
    sources = [ROOT / "installer/install_core.c",
               ROOT / "tools/installer_core_fixture_245.c",
               *(ROOT / "kernel" / f"{name}.c" for name in
                 (*SOURCES, "pool_control_130", "update_reserve_130",
                  "installed_manifest", "pool_generation_130")),
               vendor / "monocypher.c", vendor / "monocypher-ed25519.c"]
    subprocess.run([cc, "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                    "-DSTYLEFS_HOST_FORMAT", "-DSTYLEOS_SINGLE_POOL_BOOT_130",
                    "-I", ROOT / "include", "-I", vendor, *sources, "-o", program],
                   check=True)
    return program


def blank(path, size):
    with path.open("xb") as f:
        f.truncate(size)


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def verify_installed_release(verifier, disk, public, package, esp):
    """Independently verify the signed release, empty user pool and loader."""
    with disk.open("rb") as installed:
        run_image(verifier, "verify-pool-signed", installed, public, package)
        run_image(verifier, "verify-pool-empty-user", installed)
        installed.seek(make_disk.ESP_START_LBA * 512)
        with esp.open("rb") as expected:
            for chunk in iter(lambda: expected.read(1024 * 1024), b""):
                require(installed.read(len(chunk)) == chunk, "durable ESP mismatch")


def check_second_release(program, verifier, output, compiler, package, esp, public):
    """Use the same compiled installer and trust key for another signed build."""
    disk = output / f"{compiler}-second-release.raw"
    blank(disk, 192 * 1024 * 1024)
    subprocess.run([program, "install", disk, package, esp, public], check=True)
    verify_installed_release(verifier, disk, public, package, esp)
    disk.unlink()
    print(f"INSTALL250 {compiler} second signed release, unchanged installer, "
          "different disk geometry PASS", flush=True)


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    public = output / "public.bin"
    package = output / "generation.supdate"
    next_package = output / "next-generation.supdate"
    with tempfile.TemporaryDirectory(dir=output, prefix="signing-") as directory:
        secret = Path(directory) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", secret],
                       check=True)
        public.write_bytes(raw_public(secret))
        sign(efi, package, 13226, secret)
        sign(efi, next_package, 13227, secret)
    require(digest(package) != digest(next_package), "signed releases must differ")
    loader = build(public, output / "loader", single_pool=True)
    raw = make_disk.create_disk(loader, output / "loader-carrier.raw")
    esp = output / "esp.img"
    with raw.open("rb") as src, esp.open("xb") as dst:
        src.seek(make_disk.ESP_START_LBA * 512)
        left = make_disk.ESP_SECTORS * 512
        while left:
            data = src.read(min(left, 1024 * 1024))
            require(data, "truncated ESP payload")
            dst.write(data)
            left -= len(data)
    raw.unlink()
    verifier = helper(output)
    for cc in ("gcc", "clang"):
        program = compile_core(output, cc)
        # 128 MiB is a fixture, not a production disk size.
        for mode, status in (("cancel", 1), ("bad-key", 3), ("bad-esp", 3),
                             ("nonblank", 5), ("small", 4), ("interrupted", 7),
                             ("install", 0)):
            disk = output / f"{cc}-{mode}.raw"
            blank(disk, (32 if mode == "small" else 128) * 1024 * 1024)
            if mode == "nonblank":
                # Nonblank data deep in the disk, not a partition signature.
                with disk.open("r+b") as f:
                    f.seek(96 * 1024 * 1024)
                    f.write(b"preserve-me")
            before = digest(disk)
            result = subprocess.run([program, mode, disk, package, esp, public],
                                    text=True, capture_output=True)
            print(result.stdout, end="", flush=True)
            print(result.stderr, end="", flush=True)
            require(result.returncode == status, f"{cc} {mode}: wrong result")
            if status in (1, 3, 4, 5):
                require("writes=0" in result.stdout and digest(disk) == before,
                        "preflight refusal changed disk")
            elif mode == "interrupted":
                # The early failure must not create an admissible GPT.
                with disk.open("rb") as f:
                    require(f.read(512) == bytes(512), "early failure published MBR")
            else:
                verify_installed_release(verifier, disk, public, package, esp)
                print(f"INSTALL245 {cc} signed generation, roots, ESP independent verification PASS",
                      flush=True)
            disk.unlink()
        check_second_release(program, verifier, output, cc, next_package, esp, public)
    print("INSTALL245 actual blank-disk provisioning core PASS; ISO not yet tested", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(strict=True), args.output.resolve())
