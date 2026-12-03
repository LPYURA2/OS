#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/initial-setup-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -Ithird_party/monocypher -c third_party/monocypher/monocypher.c -o "$out/$cc-crypto.o"
 "$cc" -std=c11 "${STYLEOS_SETUP_TEST_OPT:--O1}" -g -Wall -Wextra -Werror -DSTYLEFS_HOST_FORMAT -fsanitize=address,undefined -fno-pie -no-pie -Iinclude -Ithird_party/monocypher tests/test_initial_setup_132.c kernel/{physical_memory_132,initial_setup_132,system_preferences_132,accounts_132,profile_session_132,user_session_runtime,process_runtime,window_service,stylefs_paged_volume64,stylefs_paged_object64,stylefs_paged_stream64,stylefs_paged_pair64,stylefs_inode_root64,stylefs_inode_pages64,stylefs_namespace64,stylefs_dircommit64,stylefs_directory64,stylefs_alloc64,stylefs_map64,stylefs_extent64,block_service}.c "$out/$cc-crypto.o" -o "$out/$cc"
 "$out/$cc" | tee "$out/$cc.log"
 "$out/$cc" --protected | tee "$out/$cc-protected.log"
done
clang --target=x86_64-pc-win32-coff -O2 -ffreestanding -fno-builtin -Wall -Wextra -Werror -Iinclude -c kernel/initial_setup_132.c -o "$out/initial_setup.obj"
