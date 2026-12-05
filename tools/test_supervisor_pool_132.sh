#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/supervisor-pool-132}
mkdir -p "$out"
for cc in gcc clang; do
 flags=(-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude)
 "$cc" "${flags[@]}" tests/test_pool_read_window_132.c -o "$out/$cc-pool-read-window"
 "$out/$cc-pool-read-window" | tee "$out/$cc-pool-read-window.log"
 "$cc" "${flags[@]}" tests/test_ata_runtime_48.c kernel/{ata_runtime_48,ata_diag_857}.c -o "$out/$cc-ata48"
 "$out/$cc-ata48" | tee "$out/$cc-ata48.log"
 "$cc" "${flags[@]}" tests/test_paging.c kernel/paging.c -o "$out/$cc-paging"
 "$out/$cc-paging" | tee "$out/$cc-paging.log"
 "$cc" "${flags[@]}" tests/test_paging_x86.c -o "$out/$cc-inherited"
 "$out/$cc-inherited" | tee "$out/$cc-inherited.log"
 "$cc" "${flags[@]}" tests/test_apic_root_842.c kernel/{apic_root_842,paging,cache_policy_800}.c -o "$out/$cc-apic"
 "$out/$cc-apic" | tee "$out/$cc-apic.log"
 "$cc" "${flags[@]}" tests/test_desktop_gop_850.c kernel/{desktop_gop_850,desktop_root_850,desktop_display,pci_aperture_795,cache_policy_800,cache_pagewalk_801,apic_root_842,paging}.c -o "$out/$cc-desktop"
 "$out/$cc-desktop" | tee "$out/$cc-desktop.log"
 "$cc" "${flags[@]}" tests/test_user_root_846.c kernel/{user_root_846,paging,apic_root_842,cache_policy_800,physical_arena_844}.c -o "$out/$cc-user"
 "$out/$cc-user" | tee "$out/$cc-user.log"
 "$cc" "${flags[@]}" tests/test_supervisor_pool_132.c boot/x86_64/{physical_pool_132,physical_claim_132}.c kernel/{physical_memory_132,physical_mapping_132,physical_arena_844,paging}.c -o "$out/$cc-reserve"
 "$out/$cc-reserve" | tee "$out/$cc-reserve.log"
 "$out/$cc-reserve" insufficient | tee "$out/$cc-reserve-insufficient.log"
 "$out/$cc-reserve" large | tee "$out/$cc-reserve-large.log"
 "$out/$cc-reserve" fallback | tee "$out/$cc-reserve-fallback.log"
 "$cc" "${flags[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections -DSTYLEOS_PM132_NATIVE_EXECUTOR -DSTYLEOS_DYNAMIC_RUNTIME_132 -DSTYLEOS_DYNAMIC_BACKING_CANDIDATE_132 -DSTYLEOS_CLEAN_INSTALLED_130 -DSTYLEOS_OWNED_SHELL_865 -DSTYLEOS_LIVE_VOLUME_39 tests/test_supervisor_regions_132.c boot/x86_64/{physical_pool_132,physical_claim_132}.c kernel/{physical_memory_132,physical_mapping_132,physical_arena_844,paging}.c -o "$out/$cc-regions"
 "$out/$cc-regions" | tee "$out/$cc-regions.log"
 "$cc" "${flags[@]}" -DSTYLEFS_HOST_FORMAT -DSTYLEOS_SINGLE_POOL_BOOT_130 tests/test_stylefs_scratch_132.c kernel/{stylefs_paged_volume64,stylefs_paged_object64,stylefs_paged_stream64,stylefs_paged_pair64,stylefs_inode_root64,stylefs_inode_pages64,stylefs_namespace64,stylefs_dircommit64,stylefs_directory64,stylefs_alloc64,stylefs_map64,stylefs_extent64,block_service}.c -o "$out/$cc-stylefs-scratch"
 "$out/$cc-stylefs-scratch" | tee "$out/$cc-stylefs-scratch.log"
done
bash tools/test_physical_claim_132.sh "$out/claims"
bash tools/test_physical_memory_132.sh "$out/allocator"
