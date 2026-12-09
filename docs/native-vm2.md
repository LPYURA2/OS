# Native VM2 — candidate ABI, 132.133

VM2 is opt-in. The old native ABI and Explorer packages are unchanged. A
VM2 image is an ELF64 x86-64 ET_EXEC with EI_OSABI=255, EI_ABIVERSION=2.
The SDK packer can mark a linked ELF with `tea_package.py pack --vm2`.
It marks and hashes the payload; it does not relocate machine code.
Use two ordered page-aligned PT_LOAD segments, RX (flags 5), RW (flags 6),
with independent aligned virtual addresses, file offsets after headers,
non-overlapping file extents, and entry in file-backed RX. Optional third
PT_GNU_STACK has RW flags, zero addresses/offset/filesz, page alignment,
and a nonzero memsz. Default initial stack is 64 KiB, at the top of the
lower canonical 47-bit address range with a page left unmapped above it.
All three rounded spans need a page of guard on both sides; no overlap
with another span, a supervisor mapping, IST, or the desktop GOP map.

The loader uses 64-bit segment memory lengths, but existing allocation
receipts represent at most UINT32_MAX pages in total. The actual initial
image remains a contiguous physical lease, constrained by free runs.
File payloads and .tea packages remain ZIP32; Python's ZIP32 writer has
its own limit. There is no claim of arbitrary-size file support.

    python tools/tea_package.py pack --vm2 --out App.tea --elf App.elf \
        --id styleos.app --name App --version 1.0.0 --arch x86_64
    python tools/tea_package.py verify App.tea

VM2 does not yet provide runtime allocation/free, automatic stack growth,
or separately allocated stacks for each new thread. The existing thread
ABI partitions the initial stack. Existing broker wire limits and approval
policy remain. This is an experimental compatibility extension, not a
completed general-purpose virtual memory subsystem.

Host tests construct real detached mappings for 17 MiB RX and stack and
validate >4 GiB BSS headers; they do not allocate >4 GiB in one process.
The disposable capacity CI workload executes beyond the old RX boundary,
uses a high-address stack and writes high-address RW data. QEMU must pass
before adoption; no such test is embedded in the ordinary clean build.
