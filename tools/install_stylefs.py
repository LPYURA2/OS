#!/usr/bin/env python3
"""Install StyleOS onto a new GPT disk image using its ID-managed paged filesystem."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import uuid
import zlib

import make_disk

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 512
ALIGN = 2048
TYPES = [make_disk.ESP_TYPE_GUID] + [
    uuid.UUID(f"7c3921d5-04a2-47d7-b501-3469108d71{role:02x}") for role in range(1, 5)
]
LABELS = ("StyleOS ESP", "StyleOS Boot State", "StyleOS A", "StyleOS B", "StyleOS Data")
SOURCES = ("installed_disk", "stylefs_paged_volume64", "stylefs_paged_object64",
           "stylefs_paged_stream64", "stylefs_paged_pair64", "stylefs_inode_root64",
           "stylefs_inode_pages64", "stylefs_namespace64", "stylefs_dircommit64",
           "stylefs_directory64", "stylefs_alloc64", "stylefs_map64", "stylefs_extent64",
           "block_service")


def helper(directory):
    program = directory / "installed-stylefs"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-DSTYLEFS_HOST_FORMAT", "-I", ROOT / "include",
                    ROOT / "tools/installed_stylefs_image.c",
                    *(ROOT / "kernel" / f"{name}.c" for name in SOURCES),
                    "-o", program], check=True)
    return program


def rounded(sectors):
    return (sectors + ALIGN - 1) // ALIGN * ALIGN


def sizes(disk_bytes, image_bytes, growth_bytes):
    if disk_bytes <= 0 or disk_bytes % SECTOR or disk_bytes > (1 << 63) - 1:
        raise ValueError("disk length must be a representable whole number of 512-byte sectors")
    if image_bytes <= 0 or growth_bytes < 0:
        raise ValueError("invalid system generation size")
    total = disk_bytes // SECTOR
    # Allow the active and previous file extents to coexist during a staged write.
    # Metadata space is included in each slot, never subtracted from user free space.
    slot = rounded(2 * ((image_bytes + growth_bytes + SECTOR - 1) // SECTOR) + ALIGN)
    start = make_disk.ESP_START_LBA
    parts = []
    for length in (make_disk.ESP_SECTORS, ALIGN, slot, slot):
        parts.append((start, length))
        start += length
    remaining = total - 33 - start
    if remaining < ALIGN:
        raise ValueError("insufficient space for both system generations and the data volume")
    return parts + [(start, remaining)]


def geometry_sector(sectors, ident):
    # Two metadata banks, each containing complete 4 KiB pages. Explicit
    # on-disk widths can evolve independently of this installer's defaults.
    pages_per_bank = max(8, (sectors + 65535) // 65536)
    region = 2 + 16 * pages_per_bank
    if sectors <= 5 + 2 * region:
        raise ValueError("volume cannot hold its metadata and file data")
    header = bytearray(SECTOR)
    struct.pack_into("<8sIIQQQQ16s", header, 0, b"STYPGV01", 1, SECTOR, sectors,
                     region, region, 1, ident.bytes_le)
    struct.pack_into("<I", header, 64, zlib.crc32(header))
    return header


def partition_table(f, total, uid, parts, ids):
    table = bytearray(make_disk.GPT_ENTRY_COUNT * make_disk.GPT_ENTRY_SIZE)
    for i, ((first, size), ident) in enumerate(zip(parts, ids)):
        struct.pack_into("<16s16sQQQ", table, 128*i, TYPES[i].bytes_le,
                         ident.bytes_le, first, first+size-1, 0)
        label = LABELS[i].encode("utf-16-le")
        table[128*i+56:128*i+56+len(label)] = label
    crc = zlib.crc32(table)
    last = total - 1
    for this, other, array in ((1, last, 2), (last, 1, last-32)):
        f.seek(array*SECTOR)
        f.write(table)
        f.seek(this*SECTOR)
        f.write(make_disk._gpt_header(this, other, array, crc, disk_sectors=total, disk_guid=uid))
    f.seek(0)
    f.write(make_disk._protective_mbr(total))


def run_image(program, command, f, *args):
    subprocess.run([program, command, str(f.fileno()), *args],
                   pass_fds=(f.fileno(),), check=True)


def install(efi, output, disk_bytes, growth_bytes, app=None):
    output = Path(output)
    efi = Path(efi)
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    parts = sizes(disk_bytes, efi.stat().st_size, growth_bytes)
    ids = [uuid.uuid4() for _ in parts]
    with tempfile.TemporaryDirectory(prefix=".styleos-install-", dir=output.parent) as d:
        directory = Path(d)
        program = helper(directory)
        boot = make_disk.create_disk(efi, directory/"firmware.img")
        image = directory/"installed.img"
        with image.open("x+b") as f, boot.open("rb") as source:
            f.truncate(disk_bytes)
            partition_table(f, disk_bytes//SECTOR, uuid.uuid4(), parts, ids)
            start, length = parts[0]
            f.seek(start*SECTOR)
            source.seek(start*SECTOR)
            left = length*SECTOR
            while left:
                chunk = source.read(min(left, 1024*1024))
                if not chunk:
                    raise OSError("truncated boot partition")
                if chunk.count(0) == len(chunk):
                    f.seek(len(chunk), os.SEEK_CUR)
                else:
                    f.write(chunk)
                left -= len(chunk)
            for i in (2, 3, 4):
                first, count = parts[i]
                f.seek(first*SECTOR)
                f.write(geometry_sector(count, ids[i])*2)
            f.flush()
            os.fsync(f.fileno())
            run_image(program, "provision", f, efi, *([app] if app else []))
        with image.open("rb") as f:
            run_image(program, "verify", f, efi, *([app] if app else []))
        # No overwrite even if another installer published the pathname mid-run.
        os.link(image, output)
        parent_fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(parent_fd)
        finally:
            os.close(parent_fd)
    return parts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--disk-bytes", type=int, default=20_000_000_000)
    parser.add_argument("--growth-bytes", type=int,
                        help="per-generation growth budget, by default one additional current kernel")
    parser.add_argument("--explorer", type=Path, help="stage this application on the data volume")
    args = parser.parse_args()
    budget = args.growth_bytes if args.growth_bytes is not None else args.efi.stat().st_size
    for label, (first, sectors) in zip(LABELS, install(args.efi, args.output, args.disk_bytes, budget, args.explorer)):
        print(f"{label}: first={first}, sectors={sectors}")
