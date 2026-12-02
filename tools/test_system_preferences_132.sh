#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/system-preferences-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -DSTYLEFS_HOST_FORMAT -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_system_preferences_132.c kernel/{system_preferences_132,stylefs_paged_volume64,stylefs_paged_object64,stylefs_paged_stream64,stylefs_paged_pair64,stylefs_inode_root64,stylefs_inode_pages64,stylefs_namespace64,stylefs_dircommit64,stylefs_directory64,stylefs_alloc64,stylefs_map64,stylefs_extent64,block_service}.c -o "$out/$cc"
 "$out/$cc" | tee "$out/$cc.log"
done
clang --target=x86_64-pc-win32-coff -O2 -ffreestanding -fno-builtin -Wall -Wextra -Werror -Iinclude -c kernel/system_preferences_132.c -o "$out/system_preferences.obj"
