#!/usr/bin/env python3
"""Actual installed GPT/StyleFS host integration; no guest boot claim."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from install_stylefs import ROOT, SOURCES, install, helper, run_image
from sign_installed_generation import sign
from system_update import raw_public


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def span_digest(path, first, sectors):
    # Hash actual allocated bytes and their positions, not 20 GB of holes.
    end = (first + sectors) * 512
    at = first * 512
    h = hashlib.sha256()
    with path.open("rb") as f:
        while at < end:
            try:
                data = os.lseek(f.fileno(), at, os.SEEK_DATA)
            except OSError as e:
                if e.errno == 6:  # ENXIO
                    break
                raise
            if data >= end:
                break
            stop = min(os.lseek(f.fileno(), data, os.SEEK_HOLE), end)
            h.update(data.to_bytes(8, "little"))
            h.update(stop.to_bytes(8, "little"))
            f.seek(data)
            left = stop - data
            while left:
                chunk = f.read(min(left, 1 << 20))
                require(chunk, "truncated allocated range")
                h.update(chunk)
                left -= len(chunk)
            at = stop
    return h.digest()


def run(efi, out):
    out.mkdir(parents=True, exist_ok=False)
    exe = out / "generation-fixture"
    subprocess.run(["cc", "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                    "-I", ROOT / "include", "-I", ROOT / "third_party/monocypher",
                    ROOT / "tools/installed_generation_fixture.c",
                    *(ROOT / "kernel" / f"{s}.c" for s in
                      (*SOURCES, "installed_update", "installed_manifest", "installed_generation","update_wizard_130")),
                    *(ROOT / "third_party/monocypher" / f"{s}.c" for s in ("monocypher", "monocypher-ed25519")),
                    "-o", exe], check=True)
    disk = out / "generation.raw"
    parts = install(efi, disk, 20_000_000_000, efi.stat().st_size)
    def digest(role):
        return span_digest(disk, *parts[role])
    data = digest(4)
    esp = digest(0)
    with tempfile.TemporaryDirectory(prefix="test-key-", dir=out) as d:
        private = Path(d) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", private], check=True)
        public = out / "public-test-key.bin"
        public.write_bytes(raw_public(private))
        packages = []
        for number in (100, 101, 102):
            package = out / f"build-{number}.supdate"
            sign(efi, package, number, private)
            packages.append(package)
        a, b, c = packages
        bad = out / "tampered.supdate"
        broken = bytearray(b.read_bytes())
        broken[-1] ^= 1
        bad.write_bytes(broken)

        def call(action, pkg, expected=True):
            with disk.open("r+b" if action in ("seed","stage","trial","accept","abort","revert","import","checked-import","wizard","stream-stage","stream-stage-full") else "rb") as f:
                rc = subprocess.run([exe, action, str(f.fileno()), public, pkg],
                                    pass_fds=(f.fileno(),)).returncode
            require(rc == (0 if expected else 1), f"{action}: unexpected status {rc}")
            require(digest(4) == data and digest(0) == esp, "user data or ESP changed")
        call("seed", a)
        call("active", a)
        call("seed", a, False)
        initial_a, initial_b, control = digest(2), digest(3), digest(1)
        call("stage", bad, False)
        require((digest(2), digest(3), digest(1)) == (initial_a, initial_b, control),
                "invalid signature wrote protected state")
        call("stage", b)
        require(digest(2) == initial_a, "staging changed active A")
        call("pending", b)
        call("active", a)
        call("trial", b)
        call("accept", b)
        call("active", b)
        call("previous", a)
        active_b = digest(3)
        call("stage", b, False)
        call("stage", c)
        require(digest(3) == active_b, "second stage changed active B")
        call("trial", c)
        call("abort", c)
        call("active", b)
        call("previous", a, False)
        call("pending", c, False)
        # A later valid generation can be accepted and explicitly reverted.
        dpackage = out / "build-103.supdate"
        sign(efi, dpackage, 103, private)
        call("stage", dpackage)
        call("trial", dpackage)
        call("accept", dpackage)
        call("previous", b)
        call("revert", b)
        call("active", b)
        call("previous", dpackage)
        # Import from an actual user data file, not a direct host buffer.
        imported = out / "build-104.supdate"
        sign(efi, imported, 104, private)
        program = helper(out)
        call("import", imported, False)  # no source file
        call("wizard", imported, False)  # missing package must not allocate or write
        with disk.open("r+b") as f:
            run_image(program,"put-update",f,imported)
        data = digest(4)
        active_b = digest(3)
        # Valid signature alone cannot authorize a different selected package.
        wrong_build=out/"wrong-build.supdate"
        sign(efi,wrong_build,105,private)
        other_efi=out/"other.efi"
        altered=bytearray(efi.read_bytes());altered[-1]^=1
        other_efi.write_bytes(altered)
        wrong_digest=out/"wrong-digest.supdate"
        sign(other_efi,wrong_digest,104,private)
        protected=(digest(1),digest(2),digest(3))
        call("checked-import",wrong_build,False)
        call("checked-import",wrong_digest,False)
        require((digest(1),digest(2),digest(3))==protected,
                "unapproved signed package changed journal or system slot")
        # A signed PE with an authenticated overlay larger than the runtime
        # scratch limit. Only preview, never execute this diagnostic package.
        large_efi=out/"large-preview.efi"
        large_efi.write_bytes(efi.read_bytes())
        with large_efi.open("ab") as f:
            f.truncate(max(large_efi.stat().st_size,2*1024*1024+4096))
        large=out/"large-preview.supdate"
        sign(large_efi,large,106,private)
        with disk.open("r+b") as f:
            run_image(program,"put-update-bad",f,large)
        data=digest(4)
        call("stream-large",large)
        require((digest(1),digest(2),digest(3))==protected,
                "streaming large preview wrote protected partitions")
        call("wizard", imported)
        require(digest(3)==active_b,"import changed active generation")
        call("pending", imported)
        call("trial", imported)
        call("abort", imported)
        call("active", b)
        control = digest(1)
        call("import", imported, False)  # already attempted build
        call("wizard", imported, False)  # no write on rejected replay
        require(digest(1)==control,"replayed import wrote journal")
        # A package as large as the entire inactive partition is valid as
        # a signed envelope but cannot fit its filesystem metadata, much
        # less the retained current/previous extents. Exercise real refusal
        # before PREPARE on the original, tightly sized installation.
        full_efi=out/"full-preview.efi"
        full_efi.write_bytes(efi.read_bytes())
        with full_efi.open("ab") as f:
            f.truncate(parts[2][1]*512-512)
        full=out/"full-preview.supdate"
        sign(full_efi,full,107,private)
        with disk.open("r+b") as f:
            run_image(program,"put-update-full",f,full)
        data=digest(4)
        protected=tuple(digest(i) for i in (1,2,3))
        call("stream-stage-full",full,False)
        require(tuple(digest(i) for i in (1,2,3))==protected,
                "insufficient space changed protected state")

        # Independent larger installation with explicit generation growth
        # budget. Keep all historical tight-slot regression above intact.
        # This is a positive storage test, not execution of an overlay.
        disk=out/"generation-stream.raw"
        parts=install(efi,disk,20_000_000_000,max(large.stat().st_size,efi.stat().st_size)*2)
        data=digest(4);esp=digest(0)
        call("seed",a)
        call("stage",b)
        call("trial",b)
        call("accept",b)
        call("stage",c)
        call("trial",c)
        call("abort",c)
        call("active",b)
        active_b=digest(3)
        with disk.open("r+b") as f:
            run_image(program,"put-update-bad",f,large)
        data=digest(4)
        call("stream-stage",large)
        require(digest(3)==active_b,"stream staging changed active generation")
        call("pending",large)
        call("trial",large)
        call("abort",large)
        call("active",b)
        disk.unlink()
    print("INSTALLED GENERATION HOST PASS: actual StyleFS, signed stage, cold readback, protected data, model trial/accept/abort/revert", flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    run(a.efi.resolve(), a.output.resolve())
