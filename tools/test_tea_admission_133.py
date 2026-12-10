"""Exercise open publisher admission with canonical, independently named .tea packages."""
import argparse
from pathlib import Path
import subprocess
from zipfile import ZipFile
from tea_package import pack


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--elf", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    a.output.mkdir(parents=True)
    args = [str(a.elf.resolve())]
    for i in range(17):
        pkg = a.output / f"external-{i}.tea"
        manifest = a.output / f"external-{i}.json"
        pack(pkg, a.elf, f"external.app{i}", f"External {i}", "1.0.0", "x86_64")
        with ZipFile(pkg) as z:
            manifest.write_bytes(z.read("manifest.json"))
        args.extend([str(pkg.resolve()), str(manifest.resolve())])
    for cc in ("gcc", "clang"):
        exe = a.output / (cc + "-admission")
        subprocess.run([cc, "-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror",
                        "-DSTYLEOS_DYNAMIC_RUNTIME_132", "-DSTYLEOS_PM132_NATIVE_EXECUTOR",
                        "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                        "-Iinclude", "-Ithird_party/monocypher",
                        "tests/test_native_tea_admission_133.c", "kernel/native_tea_admission_133.c",
                        "kernel/native_tea_package.c", "kernel/native_tea_elf.c",
                        "third_party/monocypher/monocypher.c", "third_party/monocypher/monocypher-ed25519.c",
                        "-o", str(exe)], check=True)
        result = subprocess.run([str(exe.resolve()), *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (a.output / (cc + "-admission.log")).write_bytes(result.stdout)
        print(result.stdout.decode(), end="", flush=True)
        result.check_returncode()


if __name__ == "__main__":
    main()
