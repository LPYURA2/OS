#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/profile-session-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O0 -g -Wall -Wextra -Werror -DSTYLEFS_HOST_FORMAT -fsanitize=address,undefined -fno-pie -no-pie -Iinclude -Isdk/native/include -Ithird_party/monocypher tests/test_profile_session_132.c kernel/{style_space_133,style_space_catalog_133,native_window_channel,system_preferences_132,accounts_132,profile_session_132,user_session_runtime,process_runtime,window_service,explorer_scope_111,explorer_volume_115,explorer_queue_112,native_file_85,stylefs_paged_volume64,stylefs_paged_object64,stylefs_paged_stream64,stylefs_paged_pair64,stylefs_inode_root64,stylefs_inode_pages64,stylefs_namespace64,stylefs_dircommit64,stylefs_directory64,stylefs_alloc64,stylefs_map64,stylefs_extent64,block_service}.c third_party/monocypher/{monocypher,monocypher-ed25519}.c -o "$out/$cc"
 "$out/$cc" | tee "$out/$cc.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -DSTYLEFS_HOST_FORMAT -fsanitize=address,undefined -fno-pie -no-pie -Iinclude -Isdk/native/include tests/test_storage_capacity_132.c kernel/{physical_memory_132,process_runtime,window_service,user_session_runtime,explorer_scope_111,explorer_volume_115,explorer_queue_112,native_file_85,stylefs_paged_volume64,stylefs_paged_object64,stylefs_paged_stream64,stylefs_paged_pair64,stylefs_inode_root64,stylefs_inode_pages64,stylefs_namespace64,stylefs_dircommit64,stylefs_directory64,stylefs_alloc64,stylefs_map64,stylefs_extent64,block_service}.c -o "$out/$cc-storage"
 "$out/$cc-storage" | tee "$out/$cc-storage.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Isdk/native/include tests/test_explorer_app_123.c sdk/native/graphics.c -o "$out/$cc-explorer"
 "$out/$cc-explorer" | tee "$out/$cc-explorer.log"
done
for name in profile_session_132 stylefs_paged_object64 explorer_scope_111; do
 clang --target=x86_64-pc-win32-coff -O2 -ffreestanding -fno-builtin -Wall -Wextra -Werror -Iinclude -Isdk/native/include -Ithird_party/monocypher -c "kernel/$name.c" -o "$out/$name.obj"
done
