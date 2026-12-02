#!/usr/bin/env python3
"""Offline installer integration: real signed pool, no guest execution."""
import argparse
import subprocess
import tempfile
from pathlib import Path
from install_stylefs import helper, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public


def test(efi, size):
    with tempfile.TemporaryDirectory(prefix="styleos-pref132-") as temp:
        d = Path(temp)
        private, public = d / "private.pem", d / "public.bin"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", private], check=True)
        public.write_bytes(raw_public(private))
        initial, update = d / "initial.supdate", d / "update.supdate"
        sign(efi, initial, 1, private)
        sign(efi, update, 2, private)
        private.unlink()
        disk = d / "installed.raw"
        preferences = ("ru", "en", "DE", 60)
        install_signed_pool(initial, public, disk, size, preferences=preferences)
        assert disk.stat().st_size == size
        program = helper(d)
        def run(action, args, expected=0, writable=False):
            with disk.open("r+b" if writable else "rb") as f:
                result = subprocess.run([program, action, str(f.fileno()), *map(str, args)],
                                        pass_fds=(f.fileno(),))
            assert result.returncode == expected, (action, result.returncode)
        before = disk.stat().st_mtime_ns
        run("provision-pool-preferences", ("en", "ru", "GB", 0), 1, True)
        run("verify-pool-preferences", ("en", "ru", "GB", 0), 1)
        run("verify-pool-preferences", ("ru", "en", "DE", 841), 1)
        run("verify-pool-preferences", preferences)
        assert disk.stat().st_mtime_ns == before
        run("update-pool-signed", (public, update), writable=True)
        run("verify-pool-signed", (public, update))
        run("verify-pool-preferences", preferences)
        print("SP132 installer: fresh signed pool, cold preferences, refusal, signed update preservation PASS", flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--disk-bytes", type=int, default=256 * 1024 * 1024)
    a = p.parse_args()
    test(a.efi, a.disk_bytes)
