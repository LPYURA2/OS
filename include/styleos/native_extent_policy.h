#ifndef STYLEOS_NATIVE_EXTENT_POLICY_H
#define STYLEOS_NATIVE_EXTENT_POLICY_H
#include <stdbool.h>
#include <stdint.h>
/* Bounded native ABI v1. Fixed virtual segments remain in separate 2 MiB
 * subtrees. Total physical arena capacity is unchanged; allocation can fail.
 * Legacy single-page loader still uses its own stricter contract. */
/* Maxima are admission policy, not reserved per-app allocations.
 * A smaller executable still receives only its declared rounded extents. */
#define STYLEOS_NATIVE_CODE_PAGES 24u
#define STYLEOS_NATIVE_DATA_PAGES 16u
#define STYLEOS_NATIVE_STACK_PAGES 4u
#define STYLEOS_NATIVE_ELF_MAX_BYTES 131072u
#define STYLEOS_NATIVE_PACKAGE_MAX_BYTES 139264u
/* PM132 installs exact-sized leases, not per-slot reserves. Each v1
 * segment begins at a 2 MiB boundary, and the audited user subtree permits
 * precisely one PT (512 4 KiB leaves). Do not apply legacy arena quotas
 * to that path; requests beyond this address geometry still fail closed.
 * Encoded sizes use the installed format-width checks below. */
#if defined(STYLEOS_PM132_NATIVE_EXECUTOR)
#define STYLEOS_RUNTIME_SEGMENT_PAGES (512u)
#define STYLEOS_RUNTIME_CODE_PAGES STYLEOS_RUNTIME_SEGMENT_PAGES
#define STYLEOS_RUNTIME_DATA_PAGES STYLEOS_RUNTIME_SEGMENT_PAGES
#define STYLEOS_RUNTIME_STACK_PAGES STYLEOS_RUNTIME_SEGMENT_PAGES
#else
#define STYLEOS_RUNTIME_CODE_PAGES STYLEOS_NATIVE_CODE_PAGES
#define STYLEOS_RUNTIME_DATA_PAGES STYLEOS_NATIVE_DATA_PAGES
#define STYLEOS_RUNTIME_STACK_PAGES STYLEOS_NATIVE_STACK_PAGES
#endif
/* The installed loader no longer imposes the historical encoded byte
 * quotas. ELF layout offsets and the .tea v1 approval length are uint32_t.
 * Actual input storage and physical page admission remain authoritative.
 * Legacy fixture profiles retain their historic bounds. */
static inline bool styleos_elf_size_valid(uint64_t bytes){
#if defined(STYLEOS_PM132_NATIVE_EXECUTOR)
 return bytes&&bytes<=UINT32_MAX;
#else
 return bytes&&bytes<=STYLEOS_NATIVE_ELF_MAX_BYTES;
#endif
}
static inline bool styleos_package_size_valid(uint64_t bytes){
#if defined(STYLEOS_PM132_NATIVE_EXECUTOR)
 return bytes>=22&&bytes<=UINT32_MAX;
#else
 return bytes>=22&&bytes<=STYLEOS_NATIVE_PACKAGE_MAX_BYTES;
#endif
}
#endif
