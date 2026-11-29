#!/usr/bin/env python3
"""Real EFI launch from signed A/B StyleFS and reset rollback (no health accept)."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from build_installed_boot import build
from install_stylefs import install
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import boot, fnv, protected_digest, require
from test_installed_generation import span_digest


def run(efi, fixture, out):
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix="boot-test-key-", dir=out) as tmp:
        private = Path(tmp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", private], check=True)
        public = out / "test-public.bin"
        public.write_bytes(raw_public(private))
        loader = build(public, out / "loader")
        a, b = out / "a.supdate", out / "b.supdate"
        sign(efi, a, 200, private)
        sign(efi, b, 201, private)
        disk = out / "boot.raw"
        parts = install(loader, disk, 20_000_000_000, 2 * efi.stat().st_size)

        def call(action, pkg):
            with disk.open("r+b") as f:
                subprocess.run([fixture, action, str(f.fileno()), public, pkg],
                               pass_fds=(f.fileno(),), check=True)

        def evidence(mode, name, marker):
            result = boot(out / name, disk, parts, mode)
            log = (out / name / "serial.log").read_bytes()
            require(marker in log, f"missing signed loader marker: {marker!r}")
            require(b"STYLEOS x86_64 ExitBootServices OK" in log, "no actual kernel handoff")
            return result

        call("seed", a)
        evidence("draft", "active", b"STYLEOS AB ACTIVE 200")
        data = span_digest(disk, *parts[4])
        esp = span_digest(disk, *parts[0])
        active = span_digest(disk, *parts[2])
        call("stage", b)
        evidence("draft-cold", "trial", b"STYLEOS AB TRIAL 201")
        evidence("draft-cold", "rollback", b"STYLEOS AB ROLLBACK")
        require(b"STYLEOS AB ACTIVE 200" in (out / "rollback" / "serial.log").read_bytes(),
                "rollback did not launch prior active generation")
        require(data == span_digest(disk, *parts[4]) and esp == span_digest(disk, *parts[0]) and
                active == span_digest(disk, *parts[2]), "protected bytes changed")
        call("active", a)
        print("INSTALLED AB BOOT PASS: signed actual EFI, cold trial and reset rollback, unchanged active/ESP/data",
              flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--fixture", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    run(a.efi.resolve(), a.fixture.resolve(), a.output.resolve())
