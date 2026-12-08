#!/usr/bin/env python3
"""Build the isolated post-EBS x86-64 SMP candidate, never the installed disk."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
from make_disk import create_disk

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ('boot/x86_64/smp_boot_133.c', 'boot/x86_64/acpi_madt_806.c',
           'boot/x86_64/exit_boot.c', 'kernel/acpi_madt_806.c', 'kernel/owned_low_790.c',
           'kernel/paging.c', 'arch/x86_64/serial.c', 'arch/x86_64/smp_start_133.S')


def build(output):
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    cc, linker, objdump = (shutil.which(x) for x in ('clang', 'lld-link', 'objdump'))
    if not all((cc, linker, objdump)):
        raise RuntimeError('clang, lld-link and objdump are required')
    flags = ['--target=x86_64-pc-windows-msvc', '-ffreestanding', '-fno-stack-protector',
             '-fno-builtin', '-mgeneral-regs-only', '-mno-red-zone', '-O2', '-Wall', '-Wextra',
             '-Werror', '-DSTYLEOS_CLEAN_INSTALLED_130', '-Iinclude', '-Iboot/x86_64']
    objects = []
    for source in SOURCES:
        obj = output / (source.replace('/', '_') + '.o')
        subprocess.run([cc, *flags, '-c', source, '-o', str(obj)], cwd=ROOT, check=True)
        objects.append(obj)
    # The low SIPI page is copied verbatim; no relocation may target this object.
    reloc = subprocess.check_output([objdump, '-r', str(objects[-1])], text=True)
    (output / 'trampoline-relocations.txt').write_text(reloc)
    if 'RELOCATION RECORDS' in reloc:
        raise RuntimeError('SIPI object contains relocations')
    efi = output / 'BOOTX64.EFI'
    subprocess.run([linker, '/subsystem:efi_application', '/entry:efi_main', '/machine:x64',
                    '/nodefaultlib', '/timestamp:0', '/fixed:no', '/dynamicbase', '/nxcompat',
                    '/out:' + str(efi), '/map:' + str(output / 'kernel.map'), *map(str, objects)], check=True)
    create_disk(efi, output / 'smp133.img')
    files = ['BOOTX64.EFI', 'smp133.img']
    (output / 'build.json').write_text(json.dumps({
        'profile': 'isolated-smp133-not-installed', 'flags': flags,
        'source_sha256': {s: hashlib.sha256((ROOT / s).read_bytes()).hexdigest() for s in SOURCES},
        'artifact_sha256': {s: hashlib.sha256((output / s).read_bytes()).hexdigest() for s in files}}, indent=2) + '\n')
    print('SMP133 separate EFI/RAW build and relocation-free trampoline PASS (not guest execution)')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output', type=Path, required=True)
    build(p.parse_args().output)
