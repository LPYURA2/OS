#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/rtc-calendar-132}
mkdir -p "$out"
for cc in gcc clang; do
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_rtc_calendar_132.c kernel/{rtc_decode,rtc_acquire,rtc_cmos_854,rtc_owner_854,rtc_runtime_863}.c -o "$out/$cc"
 "$out/$cc" | tee "$out/$cc.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_rtc_runtime_863.c kernel/{rtc_decode,rtc_acquire,rtc_cmos_854,rtc_owner_854,rtc_runtime_863}.c -o "$out/$cc-runtime"
 "$out/$cc-runtime" | tee "$out/$cc-runtime.log"
 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-pie -no-pie -Iinclude tests/test_pointer_clock_863.c kernel/{pointer_clock_863,monotonic_855}.c -o "$out/$cc-pointer"
 "$out/$cc-pointer" | tee "$out/$cc-pointer.log"
done
bash tools/test_rtc_854_host.sh | tee "$out/legacy.log"
