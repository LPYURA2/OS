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
POOL_TYPES = (TYPES[0], TYPES[1], uuid.UUID("7c3921d5-04a2-47d7-b501-3469108d7105"))
POOL_LABELS = ("StyleOS ESP", "StyleOS Boot State", "StyleOS Pool")
SHARED_TYPES = (uuid.UUID("7c3921d5-04a2-47d7-b501-3469108d7106"),)
SHARED_LABELS = ("StyleOS Shared Data",)
SOURCES = ("installed_disk", "stylefs_paged_volume64", "stylefs_paged_object64",
           "stylefs_paged_stream64", "stylefs_paged_pair64", "stylefs_inode_root64",
           "stylefs_inode_pages64", "stylefs_namespace64", "stylefs_dircommit64",
           "stylefs_directory64", "stylefs_alloc64", "stylefs_map64", "stylefs_extent64",
           "block_service")


def helper(directory):
    program = directory / "installed-stylefs"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-DSTYLEFS_HOST_FORMAT", "-I", ROOT / "include",
                    "-I", ROOT / "third_party/monocypher",
                    ROOT / "tools/installed_stylefs_image.c",
                    *(ROOT / "kernel" / f"{name}.c" for name in
                      (*SOURCES, "system_preferences_132", "pool_control_130", "update_reserve_130", "installed_manifest", "pool_generation_130")),
                    *(ROOT / "third_party/monocypher" / f"{name}.c" for name in
                      ("monocypher", "monocypher-ed25519")),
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


def pool_sizes(disk_bytes):
    """Fresh candidate geometry. No fixed A/B or per-generation growth budget."""
    if disk_bytes <= 0 or disk_bytes % SECTOR or disk_bytes > (1 << 63) - 1:
        raise ValueError("invalid disk length")
    total = disk_bytes // SECTOR
    start = make_disk.ESP_START_LBA
    control = start + make_disk.ESP_SECTORS
    pool = control + ALIGN
    remaining = total - 33 - pool
    if remaining < ALIGN:
        raise ValueError("insufficient shared pool capacity")
    return [(start, make_disk.ESP_SECTORS), (control, ALIGN), (pool, remaining)]


def shared_data_sizes(disk_bytes):
    if disk_bytes <= 0 or disk_bytes % SECTOR or disk_bytes > (1 << 63) - 1:
        raise ValueError("invalid disk length")
    remaining = disk_bytes // SECTOR - 33 - ALIGN
    if remaining < ALIGN:
        raise ValueError("insufficient shared data capacity")
    return [(ALIGN, remaining)]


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


def partition_table(f, total, uid, parts, ids, *, pool=False, shared=False):
    if pool and shared:
        raise ValueError("mutually exclusive disk layouts")
    types, labels = ((SHARED_TYPES, SHARED_LABELS) if shared else
                     (POOL_TYPES, POOL_LABELS) if pool else (TYPES, LABELS))
    if len(parts) != len(ids) or len(parts) != len(types):
        raise ValueError("wrong partition count")
    table = bytearray(make_disk.GPT_ENTRY_COUNT * make_disk.GPT_ENTRY_SIZE)
    for i, ((first, size), ident) in enumerate(zip(parts, ids)):
        struct.pack_into("<16s16sQQQ", table, 128*i, types[i].bytes_le,
                         ident.bytes_le, first, first+size-1, 0)
        label = labels[i].encode("utf-16-le")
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


def create_shared_data(output, disk_bytes):
    """Explicitly create a new shared data disk, never format existing media.

    This is the same ID-managed paged StyleFS as the system pool, without
    accounts, ESP, CONTROL or boot generation. Mounting is a separate policy.
    """
    output = Path(output)
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    parts = shared_data_sizes(disk_bytes)
    disk_id, part_id = uuid.uuid4(), uuid.uuid4()
    with tempfile.TemporaryDirectory(prefix=".styleos-data-", dir=output.parent) as tmp:
        directory = Path(tmp)
        program = helper(directory)
        image = directory / "data.raw"
        with image.open("x+b") as f:
            f.truncate(disk_bytes)
            partition_table(f, disk_bytes // SECTOR, disk_id, parts, [part_id], shared=True)
            f.seek(parts[0][0]*SECTOR)
            f.write(geometry_sector(parts[0][1], part_id)*2)
            f.flush()
            os.fsync(f.fileno())
            run_image(program, "provision-shared-data", f)
        with image.open("rb") as f:
            run_image(program, "verify-shared-empty", f)
        os.link(image, output)
        parent_fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(parent_fd)
        finally:
            os.close(parent_fd)
    return parts


def install(efi, output, disk_bytes, growth_bytes, app=None):
    """Historical direct EFI diagnostic profile; not a signed A/B release."""
    return _install(Path(efi), Path(output), disk_bytes, growth_bytes, app)


def generation_helper(directory):
    program = directory / "install-generation"
    vendor = ROOT / "third_party/monocypher"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I", ROOT / "include", "-I", vendor,
                    ROOT / "tools/installed_generation_install.c",
                    *(ROOT / "kernel" / f"{name}.c" for name in
                      (*SOURCES, "installed_update", "installed_manifest", "installed_generation")),
                    vendor / "monocypher.c", vendor / "monocypher-ed25519.c",
                    "-o", program], check=True)
    return program


def install_signed(package, public, output, disk_bytes, growth_bytes, app=None):
    """Build trusted ESP from supplied public key and publish only verified A."""
    from build_installed_boot import build
    import stat
    output, package, public = map(Path, (output, package, public))
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    if not stat.S_ISREG(package.stat().st_mode) or package.stat().st_size < 640:
        raise ValueError("expected a regular signed generation package")
    with tempfile.TemporaryDirectory(prefix=".styleos-signed-", dir=output.parent) as d:
        directory = Path(d)
        # A single key snapshot binds the generated ESP and verification.
        trusted = directory / "public.bin"
        trusted.write_bytes(public.read_bytes())
        loader = build(trusted, directory / "loader")
        return _install(loader, output, disk_bytes, growth_bytes, app, package, trusted)


def install_signed_pool(package, public, output, disk_bytes, *, preferences=None):
    """Fresh signed ESP + CONTROL + one StyleFS pool; no A/B slots.

    The output path appears only after verification of the private image.
    The public key is supplied by the installer operator, not the package.
    This does not install to a raw device or provide Secure Boot.
    """
    from build_installed_boot import build
    import stat
    output, package, public = map(Path, (output, package, public))
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    if not stat.S_ISREG(package.stat().st_mode) or package.stat().st_size < 640:
        raise ValueError("expected a regular signed generation package")
    # Freeze package and trust anchor for this one installation. Copy in
    # bounded chunks to the private directory rather than into RAM.
    with tempfile.TemporaryDirectory(prefix=".styleos-pool-", dir=output.parent) as d:
        directory = Path(d)
        trusted = directory / "public.bin"
        trusted.write_bytes(public.read_bytes())
        snapshot = directory / "generation.supdate"
        with package.open("rb") as src, snapshot.open("xb") as dst:
            import shutil
            shutil.copyfileobj(src, dst, 1024*1024)
        loader = build(trusted, directory / "loader", single_pool=True)
        return _install(loader, output, disk_bytes, 0, package=snapshot,
                        public=trusted, single_pool=True, preferences=preferences)


def _install(efi, output, disk_bytes, growth_bytes, app=None, package=None, public=None,
             *, single_pool=False, preferences=None):
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    signed = package is not None
    if signed != (public is not None):
        raise ValueError("package and public key must be paired")
    if single_pool and (not signed or app is not None or growth_bytes):
        raise ValueError("single-pool requires a signed generation without slot budget")
    if preferences is not None:
        if not single_pool or len(preferences) != 4:
            raise ValueError("preferences require fresh signed pool")
        language, keyboard, region, offset = preferences
        if (language not in ("en", "ru") or keyboard not in ("en", "ru") or
                not isinstance(region, str) or len(region) != 2 or
                any(c < "A" or c > "Z" for c in region) or
                type(offset) is not int or not -720 <= offset <= 840):
            raise ValueError("invalid system preferences")
    parts = pool_sizes(disk_bytes) if single_pool else sizes(
        disk_bytes, (package if signed else efi).stat().st_size, growth_bytes)
    ids = [uuid.uuid4() for _ in parts]
    with tempfile.TemporaryDirectory(prefix=".styleos-install-", dir=output.parent) as d:
        directory = Path(d)
        program = helper(directory)
        generation = generation_helper(directory) if signed and not single_pool else None
        boot = make_disk.create_disk(efi, directory/"firmware.img")
        image = directory/"installed.img"
        with image.open("x+b") as f, boot.open("rb") as source:
            f.truncate(disk_bytes)
            partition_table(f, disk_bytes//SECTOR, uuid.uuid4(), parts, ids, pool=single_pool)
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
            for i in ((2,) if single_pool else (2, 3, 4)):
                first, count = parts[i]
                f.seek(first*SECTOR)
                f.write(geometry_sector(count, ids[i])*2)
            f.flush()
            os.fsync(f.fileno())
            if single_pool:
                run_image(program, "provision-pool-empty-user", f)
                run_image(program, "verify-pool-empty-user", f)
                if preferences is not None:
                    run_image(program, "provision-pool-preferences", f, *map(str, preferences))
                run_image(program, "seed-pool-signed", f, public, package)
            elif signed:
                run_image(program, "provision-empty", f, *([app] if app else []))
                run_image(program, "verify-empty", f, *([app] if app else []))
                run_image(generation, "seed", f, public, package)
            else:
                run_image(program, "provision", f, efi, *([app] if app else []))
        with image.open("rb") as f:
            if single_pool:
                run_image(program, "verify-pool-signed", f, public, package)
                run_image(program, "verify-pool-empty-user", f)
                if preferences is not None:
                    run_image(program, "verify-pool-preferences", f, *map(str, preferences))
            elif signed:
                run_image(generation, "verify", f, public, package)
            else:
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
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--efi", type=Path, help="direct EFI diagnostic only")
    mode.add_argument("--generation", type=Path, help="signed STYUPD02 generation")
    mode.add_argument("--shared-data", action="store_true", help="create a new explicitly shared data-only StyleFS disk")
    parser.add_argument("--public", type=Path, help="trusted raw Ed25519 public key for signed install")
    parser.add_argument("--single-pool", action="store_true", help="signed ESP + CONTROL + one StyleFS pool")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--disk-bytes", type=int, default=20_000_000_000)
    parser.add_argument("--growth-bytes", type=int,
                        help="per-generation growth budget, by default one additional current kernel")
    parser.add_argument("--explorer", type=Path, help="stage this application on the data volume")
    parser.add_argument("--preferences", nargs=4, metavar=("LANG", "KEYBOARD", "REGION", "UTC_MINUTES"),
                        help="optional initial system preferences for fresh single pool")
    args = parser.parse_args()
    preferences = None
    if args.preferences is not None:
        if not args.single_pool:
            parser.error("--preferences requires --single-pool")
        try:
            preferences = (*args.preferences[:3], int(args.preferences[3]))
        except ValueError:
            parser.error("UTC_MINUTES must be an integer")
    if (args.generation is None) != (args.public is None):
        parser.error("--generation and --public must be supplied together")
    if args.shared_data:
        if args.single_pool or args.public or args.growth_bytes is not None or args.explorer or args.preferences:
            parser.error("--shared-data does not take system generation, key, growth or app options")
        for label, (first, sectors) in zip(SHARED_LABELS, create_shared_data(args.output, args.disk_bytes)):
            print(f"{label}: first={first}, sectors={sectors}")
        raise SystemExit(0)
    budget = args.growth_bytes if args.growth_bytes is not None else (args.generation or args.efi).stat().st_size
    if args.single_pool:
        if not args.generation or args.growth_bytes is not None or args.explorer:
            parser.error("--single-pool needs --generation and --public; no A/B growth budget or app staging")
        parts = install_signed_pool(args.generation, args.public, args.output, args.disk_bytes, preferences=preferences)
    elif args.generation:
        parts = install_signed(args.generation, args.public, args.output, args.disk_bytes, budget, args.explorer)
    else:
        parts = install(args.efi, args.output, args.disk_bytes, budget, args.explorer)
    for label, (first, sectors) in zip(POOL_LABELS if args.single_pool else LABELS, parts):
        print(f"{label}: first={first}, sectors={sectors}")
