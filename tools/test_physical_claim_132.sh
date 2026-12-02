#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/physical-claim-132}
mkdir -p "$out"
for cc in gcc clang; do
 flags=(-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude)
 "$cc" "${flags[@]}" tests/test_physical_mapping_132.c kernel/physical_mapping_132.c -o "$out/$cc-map"
 "$out/$cc-map" | tee "$out/$cc-map.log"
 "$cc" "${flags[@]}" tests/test_physical_claim_132.c boot/x86_64/physical_claim_132.c kernel/{physical_memory_132,physical_mapping_132,physical_arena_844}.c -o "$out/$cc-claim"
 "$out/$cc-claim" | tee "$out/$cc-claim.log"
done
clang --target=x86_64-pc-win32-coff -ffreestanding -fno-builtin -O2 -Wall -Wextra -Werror -Iinclude -c boot/x86_64/physical_claim_132.c -o "$out/physical_claim.obj"
clang --target=x86_64-pc-win32-coff -ffreestanding -fno-builtin -O2 -Wall -Wextra -Werror -Iinclude -c kernel/physical_mapping_132.c -o "$out/physical_mapping.obj"
