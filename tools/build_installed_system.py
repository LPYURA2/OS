#!/usr/bin/env python3
"""Build a fresh signed StyleFS installed disk (x86-64 Q35 candidate).

The historical build.py profiles remain available for regression tests.
No implicit key generation, no overwrite, no physical device writes.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from install_stylefs import ROOT, install_signed
from sign_installed_generation import sign
from system_update import raw_public


def check_profile(folder):
    folder=Path(folder)
    receipt=json.loads((folder/"owned-shell-compiler.json").read_text())
    required={"-DSTYLEOS_INSTALLED_STYLEFS=1","-DSTYLEOS_OWNED_SHELL_865=1"}
    if (receipt.get("profile")!="installed-stylefs" or receipt.get("test_sources")!=[] or
            not required.issubset(receipt["flags"])):
        raise ValueError("only the installed paged StyleFS kernel profile is supported")
    sources=receipt["sources"]
    if set(sources)!=set(receipt["source_sha256"]) or any(p.startswith("tests/") for p in sources):
        raise ValueError("unexpected diagnostic source")
    if not {"kernel/installed_disk.c","kernel/installed_update.c",
            "boot/x86_64/trial_watchdog.c"}.issubset(sources):
        raise ValueError("installed kernel missing A/B support")
    for rel in sources:
        path=(ROOT/rel).resolve()
        if not path.is_relative_to(ROOT) or hashlib.sha256(path.read_bytes()).hexdigest()!=receipt["source_sha256"][rel]:
            raise ValueError("source changed after profile receipt")
    return folder/"BOOTX64.EFI"


def install_built(folder, output, build, key, disk_bytes=20_000_000_000, growth_bytes=None):
    """Compose the real installed profile, signing and verified GPT installer.

    For an externally supplied build directory the compiler receipt is a
    consistency check, not cryptographic attestation of the EFI binary.
    Production callers should use the CLI's fresh build path.
    """
    output,key=Path(output),Path(key)
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    efi=check_profile(folder)
    with tempfile.TemporaryDirectory(prefix=".styleos-system-",dir=output.parent) as tmp:
        directory=Path(tmp)
        public=directory/"public.bin"
        public.write_bytes(raw_public(key))
        package=directory/"System.supdate"
        sign(efi,package,build,key)
        budget=package.stat().st_size if growth_bytes is None else growth_bytes
        return install_signed(package,public,output,disk_bytes,budget)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--build",type=int,required=True)
    p.add_argument("--key",type=Path,required=True,help="external Ed25519 private key")
    p.add_argument("--disk-bytes",type=int,default=20_000_000_000)
    p.add_argument("--growth-bytes",type=int)
    a=p.parse_args()
    output=a.output.resolve()
    if a.output.is_symlink() or output.exists():
        raise FileExistsError(a.output)
    key=a.key.resolve(strict=True)
    raw_public(key)
    if not 0<a.build<1<<64:
        p.error("build number must be a positive uint64")
    with tempfile.TemporaryDirectory(prefix=".styleos-build-",dir=output.parent) as tmp:
        directory=Path(tmp)/"kernel"
        subprocess.run([sys.executable,ROOT/"tools/build.py","--arch","x86_64",
                        "--desktop-owned-shell-865","--installed-stylefs","--output",directory],check=True)
        install_built(directory/"x86_64",output,a.build,key,a.disk_bytes,a.growth_bytes)
    print("SIGNED INSTALLED SYSTEM CREATED:",output)


if __name__=="__main__":
    main()
