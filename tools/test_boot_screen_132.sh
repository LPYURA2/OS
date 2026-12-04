#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/boot-screen-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -DSTYLEOS_INSTALLED_STYLEFS -DSTYLEOS_CLEAN_INSTALLED_130 -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_boot_screen_132.c kernel/{desktop_draw,desktop_display}.c -o "$out/$cc"
 "$out/$cc" "$out/$cc-preview.ppm" | tee "$out/$cc.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -DSTYLEOS_INSTALLED_STYLEFS -DSTYLEOS_CLEAN_INSTALLED_130 -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_welcome_screen_132.c kernel/{desktop_draw,desktop_display,acpi_madt_806}.c -o "$out/$cc-welcome"
 "$out/$cc-welcome" "$out/$cc-welcome.ppm" | tee "$out/$cc-welcome.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -DSTYLEOS_INSTALLED_STYLEFS -DSTYLEOS_CLEAN_INSTALLED_130 -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_start_menu_132.c kernel/{desktop_draw,desktop_display}.c -o "$out/$cc-start"
 "$out/$cc-start" "$out/$cc-start" | tee "$out/$cc-start.log"
done
for page in {0..6}; do cmp "$out/gcc-start-$page-preview.ppm" "$out/clang-start-$page-preview.ppm"; done
cmp "$out/gcc-preview.ppm" "$out/clang-preview.ppm"
cmp "$out/gcc-welcome.ppm" "$out/clang-welcome.ppm"
