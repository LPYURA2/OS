#!/usr/bin/env python3
"""Sign an installed StyleFS generation. Private key stays external."""
import argparse
import hashlib
import os
from pathlib import Path
import stat
import struct
import subprocess
import tempfile

from system_update import raw_public

HEADER = 512
MAX_U64 = (1 << 64) - 1


def sign(efi, output, build, key):
    if not 0 < build <= MAX_U64:
        raise ValueError("build must be positive uint64")
    raw_public(key)
    output = Path(output)
    with tempfile.TemporaryDirectory(prefix=".styleos-sign-", dir=output.parent) as tmp:
        temp = Path(tmp)
        package = temp / "generation"
        digest = hashlib.sha512()
        with Path(efi).open("rb") as src, package.open("x+b") as dst:
            info = os.fstat(src.fileno())
            if not stat.S_ISREG(info.st_mode) or not 128 <= info.st_size <= MAX_U64 - HEADER:
                raise ValueError("invalid EFI size")
            dst.write(bytes(HEADER))
            total = 0
            while chunk := src.read(1024 * 1024):
                total += len(chunk)
                if total > info.st_size:
                    raise ValueError("EFI changed during copy")
                digest.update(chunk)
                dst.write(chunk)
            if total != info.st_size:
                raise ValueError("EFI changed during copy")
            dst.seek(HEADER)
            dos = dst.read(64)
            pe = struct.unpack_from("<I", dos, 60)[0]
            if dos[:2] != b"MZ" or not 64 <= pe <= total - 94:
                raise ValueError("invalid PE header")
            dst.seek(HEADER + pe)
            p = dst.read(94)
            machine, sections = struct.unpack_from("<HH", p, 4)
            optional = struct.unpack_from("<H", p, 20)[0]
            if (p[:4] != b"PE\0\0" or machine != 0x8664 or not sections or
                    not 70 <= optional <= total - pe - 24 or
                    struct.unpack_from("<H", p, 24)[0] != 0x20b or
                    struct.unpack_from("<H", p, 92)[0] != 10):
                raise ValueError("expected x86-64 PE32+ EFI application")
            manifest = struct.pack("<8sIIQQII64s", b"STYUPD02", 2, 0x8664,
                                   build, total, 1, 1, digest.digest())
            assert len(manifest) == 104
            msg, sig = temp / "manifest", temp / "signature"
            msg.write_bytes(manifest)
            subprocess.run(["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", str(key),
                            "-in", str(msg), "-out", str(sig)], check=True)
            signature = sig.read_bytes()
            if len(signature) != 64:
                raise ValueError("invalid signature size")
            dst.seek(0)
            dst.write((manifest + signature).ljust(HEADER, b"\0"))
            dst.flush()
            os.fsync(dst.fileno())
        os.link(package, output)
        parent = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(parent)
        finally:
            os.close(parent)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--build", type=int, required=True)
    p.add_argument("--key", type=Path, required=True)
    a = p.parse_args()
    sign(a.efi, a.output, a.build, a.key)
