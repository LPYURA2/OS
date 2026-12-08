#!/usr/bin/env python3
"""Build the isolated post-EBS x86-64 SMP candidate, never the installed disk."""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path
import shutil
import subprocess
from make_disk import create_disk

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ('boot/x86_64/smp_boot_133.c', 'boot/x86_64/acpi_madt_806.c',
           'boot/x86_64/exit_boot.c', 'kernel/acpi_madt_806.c', 'kernel/owned_low_790.c',
           'kernel/paging.c', 'kernel/physical_memory_132.c', 'kernel/process_runtime.c', 'kernel/process_scheduler.c', 'kernel/fx_context_849.c', 'arch/x86_64/smp_user_133.S', 'arch/x86_64/serial.c', 'arch/x86_64/smp_irq_133.S', 'arch/x86_64/smp_start_133.S')


def irq_site(efi, link_map):
    """Bind the guest RIP interval to the linked executable, not an arbitrary
    UART address. Refuse non-executable or writable spin code."""
    data = efi.read_bytes()
    pe, = struct.unpack_from('<I', data, 0x3c)
    if data[:2] != b'MZ' or data[pe:pe+4] != b'PE\0\0':
        raise ValueError('PE header')
    machine, sections = struct.unpack_from('<HH', data, pe+4)
    opt_len, = struct.unpack_from('<H', data, pe+20)
    opt = pe+24
    if machine != 0x8664 or struct.unpack_from('<H', data, opt)[0] != 0x20b:
        raise ValueError('PE x86-64 required')
    base, = struct.unpack_from('<Q', data, opt+24)
    size, = struct.unpack_from('<I', data, opt+56)
    map_text = link_map.read_text()
    rvas = []
    for name in ('smp133_spin_begin', 'smp133_spin_end'):
        matches = re.findall(r'^\s+0001:[0-9a-fA-F]+\s+'+name+r'\s+([0-9a-fA-F]+)\s+arch_x86_64_smp_irq_133.S.o$', map_text, re.M)
        if len(matches) != 1:
            raise ValueError('missing or duplicate linked IRQ symbol')
        rvas.append(int(matches[0], 16)-base)
    lo, hi = rvas
    if not 0 < lo < hi <= size or hi-lo > 256:
        raise ValueError('invalid linked IRQ bounds')
    for i in range(sections):
        at = opt+opt_len+i*40
        virtual, rva, raw_size, raw_at = struct.unpack_from('<IIII', data, at+8)
        flags, = struct.unpack_from('<I', data, at+36)
        if rva <= lo < hi <= rva+min(virtual,raw_size):
            code = data[raw_at+lo-rva:raw_at+hi-rva]
            if flags & 0x20000000 and not flags & 0x80000000 and len(code)==hi-lo and code[0]==0xfb and code[-1]==0xfa:
                return {'image_size':size,'spin_begin_rva':lo,'spin_end_rva':hi,'spin_sha256':hashlib.sha256(code).hexdigest()}
            break
    raise ValueError('IRQ spin not in linked RX section')


def user_site(efi, link_map):
    """Verify exact position-independent CPL3 payload and trap PCs in RX PE."""
    data = efi.read_bytes()
    pe, = struct.unpack_from('<I', data, 0x3c)
    sections, = struct.unpack_from('<H', data, pe+6)
    opt_len, = struct.unpack_from('<H', data, pe+20)
    opt = pe+24
    base, = struct.unpack_from('<Q', data, opt+24)
    offsets = []
    for name in ('su133_code','su133_exit_pc','su133_fault_pc','su133_code_end','su133_spin_begin','su133_spin_end','su133_ready_pc'):
        m = re.findall(r'^\s+0001:[0-9a-fA-F]+\s+'+name+r'\s+([0-9a-fA-F]+)\s+arch_x86_64_smp_user_133.S.o$', link_map.read_text(), re.M)
        if len(m)!=1: raise ValueError('missing or duplicate CPL3 symbol')
        offsets.append(int(m[0],16)-base)
    lo, ret, fault, hi, spin_lo, spin_hi, ready = offsets
    expected = bytes.fromhex('48 89 44 24 f8 f3 0f 7f 44 24 d0 f3 44 0f 7f 7c 24 c0 d9 7c 24 be 0f ae 5c 24 b8 dd 7c 24 b6 66 48 0f 6e c0 49 89 c3 49 f7 d3 66 4d 0f 6e fb d9 e8 c7 44 24 b0 80 3f 00 00 0f ae 54 24 b0 48 85 d2 75 2b 49 89 c1 49 89 c2 49 f7 d2 cd 81 f3 90 48 83 7c 24 f0 00 74 f6 4d 89 cb 49 f7 d3 4d 39 d3 75 09 49 39 c1 75 04 cd 80 0f 0b 0f 0b 48 8b 02 0f 0b')
    if ret-lo!=106 or fault-lo!=110 or hi-lo!=len(expected) or spin_lo-lo!=78 or spin_hi-lo!=104 or ready!=spin_lo: raise ValueError('CPL3 site offsets')
    for i in range(sections):
        at=opt+opt_len+i*40
        virtual,rva,raw_size,raw_at=struct.unpack_from('<IIII',data,at+8)
        flags,=struct.unpack_from('<I',data,at+36)
        if rva<=lo<hi<=rva+min(virtual,raw_size):
            code=data[raw_at+lo-rva:raw_at+hi-rva]
            if code==expected and flags&0x20000000 and not flags&0x80000000:
                return {'exit_offset':ret-lo,'fault_offset':fault-lo,'spin_begin_offset':spin_lo-lo,'spin_end_offset':spin_hi-lo,'ready_offset':ready-lo,'sha256':hashlib.sha256(code).hexdigest()}
            break
    raise ValueError('CPL3 payload not in verified RX section')


def build(output):
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    cc, linker, objdump = (shutil.which(x) for x in ('clang', 'lld-link', 'objdump'))
    if not all((cc, linker, objdump)):
        raise RuntimeError('clang, lld-link and objdump are required')
    flags = ['--target=x86_64-pc-windows-msvc', '-ffreestanding', '-fno-stack-protector',
             '-fno-builtin', '-mgeneral-regs-only', '-mno-red-zone', '-O2', '-Wall', '-Wextra',
             '-Werror', '-DSTYLEOS_CLEAN_INSTALLED_130', '-DSTYLEOS_DYNAMIC_RUNTIME_132', '-DSTYLEOS_TEST_WIDE_FX_864', '-Iinclude', '-Iboot/x86_64']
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
        'irq_site': irq_site(efi, output / 'kernel.map'),
        'user_site': user_site(efi, output / 'kernel.map'),
        'source_sha256': {s: hashlib.sha256((ROOT / s).read_bytes()).hexdigest() for s in (*SOURCES, 'boot/x86_64/smp_user_133.inc')},
        'artifact_sha256': {s: hashlib.sha256((output / s).read_bytes()).hexdigest() for s in files}}, indent=2) + '\n')
    print('SMP133 separate EFI/RAW build and relocation-free trampoline PASS (not guest execution)')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output', type=Path, required=True)
    build(p.parse_args().output)
