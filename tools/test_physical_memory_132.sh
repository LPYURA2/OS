#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/physical-memory-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_physical_memory_132.c kernel/physical_memory_132.c -o "$out/$cc"
 "$out/$cc" | tee "$out/$cc.log"
 "$cc" -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude -pthread -DSTYLEOS_DYNAMIC_BACKING_CANDIDATE_132 tests/test_physical_memory_smp_133.c kernel/physical_memory_132.c -o "$out/$cc-smp"
 "$out/$cc-smp" | tee "$out/$cc-smp.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_physical_arena_844.c kernel/physical_arena_844.c -o "$out/$cc-proof"
 "$out/$cc-proof" | tee "$out/$cc-proof.log"
done
clang --target=x86_64-pc-win32-coff -ffreestanding -fno-builtin -O2 -Wall -Wextra -Werror -Iinclude -c kernel/physical_memory_132.c -o "$out/physical_memory.obj"
