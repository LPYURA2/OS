#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/session-arena-132}
mkdir -p "$out"
for cc in gcc clang; do
 flags=(-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude -DSTYLEOS_KERNEL_CAPACITY_32 -DSTYLEOS_OWNED_SHELL_865)
 "$cc" "${flags[@]}" tests/test_session_arena_132.c kernel/{physical_arena_844,physical_memory_132,user_session_runtime,process_runtime,window_service}.c -o "$out/$cc-sessions"
 "$out/$cc-sessions" | tee "$out/$cc-sessions.log"
 "$cc" "${flags[@]}" tests/test_native_app_root_75.c kernel/{user_root_846,paging,apic_root_842,cache_policy_800,physical_arena_844}.c -o "$out/$cc-roots"
 "$out/$cc-roots" | tee "$out/$cc-roots.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 tests/test_native_app_root_75.c kernel/{user_root_846,paging,apic_root_842,cache_policy_800,physical_arena_844}.c -o "$out/$cc-pool-roots"
 "$out/$cc-pool-roots" | tee "$out/$cc-pool-roots.log"
 "$cc" -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_physical_arena_844.c kernel/physical_arena_844.c -o "$out/$cc-legacy"
 "$out/$cc-legacy" | tee "$out/$cc-legacy.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 tests/test_native_window_channel.c kernel/{native_window_channel,user_session_runtime,process_runtime,window_service}.c -o "$out/$cc-installed-ipc"
 "$out/$cc-installed-ipc" | tee "$out/$cc-installed-ipc.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 -DSTYLEOS_DYNAMIC_RUNTIME_132 -DSTYLEOS_INSTALLED_STYLEFS tests/test_dynamic_services_132.c kernel/{physical_memory_132,process_runtime,window_service,user_session_runtime,native_window_channel,process_api,process_view,process_inspector,native_desktop_bridge,desktop_draw,desktop_display}.c -o "$out/$cc-dynamic"
 "$out/$cc-dynamic" | tee "$out/$cc-dynamic.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 -DSTYLEOS_DYNAMIC_RUNTIME_132 tests/test_dynamic_fx_132.c kernel/{physical_memory_132,fx_context_849}.c -o "$out/$cc-dynamic-fx"
 "$out/$cc-dynamic-fx" | tee "$out/$cc-dynamic-fx.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 -DSTYLEOS_DYNAMIC_RUNTIME_132 tests/test_dynamic_scheduler_132.c kernel/{physical_memory_132,process_runtime,process_scheduler}.c -o "$out/$cc-dynamic-scheduler"
 "$out/$cc-dynamic-scheduler" | tee "$out/$cc-dynamic-scheduler.log"
 "$cc" "${flags[@]}" -DSTYLEOS_CLEAN_INSTALLED_130 -DSTYLEOS_DYNAMIC_RUNTIME_132 tests/test_dynamic_bank_132.c kernel/{runtime_bank_862,physical_memory_132,process_runtime,process_scheduler,desktop_process_runtime,window_service,process_api,process_view,process_inspector,runtime_tick_860,process_entry_847,process_trap_847,user_copy_772}.c -o "$out/$cc-dynamic-bank"
 "$out/$cc-dynamic-bank" | tee "$out/$cc-dynamic-bank.log"
 "$cc" "${flags[@]}" -DSTYLEOS_DYNAMIC_BACKING_CANDIDATE_132 tests/test_native_backing_132.c kernel/physical_memory_132.c -o "$out/$cc-native-backing"
 "$out/$cc-native-backing" | tee "$out/$cc-native-backing.log"
 "$cc" "${flags[@]}" -DSTYLEOS_DYNAMIC_RUNTIME_132 -DSTYLEOS_DYNAMIC_BACKING_CANDIDATE_132 tests/test_dynamic_roots_132.c kernel/{native_app_image_75,native_tea_elf,physical_memory_132,user_root_846,paging,apic_root_842,cache_policy_800,physical_arena_844,runtime_bank_862,process_runtime,process_scheduler,desktop_process_runtime,window_service,process_api,process_view,process_inspector,runtime_tick_860,process_entry_847,process_trap_847,user_copy_772,fx_context_849}.c -o "$out/$cc-dynamic-roots"
 "$out/$cc-dynamic-roots" | tee "$out/$cc-dynamic-roots.log"
 "$cc" "${flags[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections -DSTYLEOS_INTEGRATED_RUNTIME_864 -DSTYLEOS_PM132_NATIVE_EXECUTOR -DSTYLEOS_DYNAMIC_RUNTIME_132 -DSTYLEOS_DYNAMIC_BACKING_CANDIDATE_132 tests/test_dynamic_roots_132.c kernel/{native_app_image_75,native_tea_elf,physical_memory_132,user_root_846,paging,apic_root_842,cache_policy_800,physical_arena_844,runtime_bank_862,process_runtime,process_scheduler,desktop_process_runtime,window_service,process_api,process_view,process_inspector,runtime_tick_860,process_entry_847,process_trap_847,user_copy_772,fx_context_849}.c -o "$out/$cc-dynamic-roots-prefix"
 "$out/$cc-dynamic-roots-prefix" | tee "$out/$cc-dynamic-roots-prefix.log"
 "$cc" "${flags[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections -DSTYLEOS_DYNAMIC_RUNTIME_132 -DSTYLEOS_INTEGRATED_RUNTIME_864 -DSTYLEOS_TEST_DYNAMIC_IMAGE_BANK_132 tests/test_native_app_context_75.c kernel/{runtime_bank_862,physical_memory_132,desktop_process_runtime,process_scheduler,process_runtime,window_service,runtime_tick_860,process_entry_847,user_copy_772}.c -o "$out/$cc-dynamic-expanded"
 "$out/$cc-dynamic-expanded" | tee "$out/$cc-dynamic-expanded.log"
done
