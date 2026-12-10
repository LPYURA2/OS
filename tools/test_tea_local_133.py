"""Canonical unsigned package review, local consent, and loader policy."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from zipfile import ZipFile, ZipInfo, ZIP_STORED
from tea_package import pack


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--elf", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    a.output.mkdir(parents=True)
    paths = []
    for i in range(18):
        pkg = a.output / f"local-{i}.tea"
        pack(pkg, a.elf, f"local.app{i}", 'Пример \\"' if i == 17 else f"Local {i}", "1.0.0", "x86_64")
        paths.append(str(pkg.resolve()))
    with ZipFile(paths[0]) as z:
        m = json.loads(z.read("manifest.json"))
        elf = z.read(m["entry"])
    bad_elf = bytearray(elf)
    bad_elf[18] = 183  # wrong ISA, but correctly hashed below
    for label, meta, data in (
        ("permissions", dict(m, permissions=["admin"]), elf),
        ("manifest", dict(m, id="invalid"), elf),
        ("hash", dict(m, sha256="0" * 64), elf),
        ("elf", dict(m, sha256=hashlib.sha256(bad_elf).hexdigest()), bad_elf),
    ):
        dest = a.output / (label + ".tea")
        with ZipFile(dest, "x", allowZip64=False) as z:
            for name, blob in (("manifest.json", (json.dumps(meta, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode()), (m["entry"], data)):
                zi = ZipInfo(name, date_time=(2000, 1, 1, 0, 0, 0))
                zi.compress_type = ZIP_STORED
                zi.external_attr = 0o100644 << 16
                z.writestr(zi, blob)
        paths.append(str(dest.resolve()))
    for cc in ("gcc", "clang"):
        exe = a.output / (cc + "-local")
        subprocess.run([cc, "-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror", "-DSTYLEOS_DYNAMIC_RUNTIME_132", "-DSTYLEOS_PM132_NATIVE_EXECUTOR", "-fsanitize=address,undefined", "-fno-pie", "-no-pie", "-ffunction-sections", "-Wl,--gc-sections", "-Iinclude", "tests/test_native_tea_local_133.c", "kernel/native_tea_local_133.c", "kernel/native_tea_package.c", "kernel/native_tea_elf.c", "kernel/native_app_image_75.c", "-o", str(exe)], check=True)
        result = subprocess.run([str(exe.resolve()), *paths], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (a.output / (cc + "-local.log")).write_bytes(result.stdout)
        print(result.stdout.decode(), end="", flush=True)
        result.check_returncode()


if __name__ == "__main__":
    main()
