#ifndef STYLEOS_PHYSICAL_ARENA_844_H
#define STYLEOS_PHYSICAL_ARENA_844_H
#include <styleos/boot_memory.h>
#include <stdbool.h>
#include <styleos/native_extent_policy.h>
/* Historical narrow profiles retain 16 pages. The owned runtime must
 * budget actual maximum extents for every supported process slot, not
 * merely three pages per slot. This EFI-reserved pool is a transitional
 * contiguous allocator, NOT a dynamic system-wide physical page manager. */
#ifdef STYLEOS_KERNEL_CAPACITY_32
#define S844_NATIVE_SLOTS 32u
#define S844_MAX_APP_PAGES (STYLEOS_NATIVE_CODE_PAGES+STYLEOS_NATIVE_DATA_PAGES+STYLEOS_NATIVE_STACK_PAGES)
#define S844_PAGES (S844_NATIVE_SLOTS*S844_MAX_APP_PAGES)
#else
#define S844_PAGES 16u
#endif
#define S844_BYTES (S844_PAGES*BOOT_MEMORY_PAGE)
struct s844_lease { uint64_t pa,generation; uint32_t owner,pages; };
struct s844_arena {
 uint64_t base,next;
 struct s844_lease slots[S844_PAGES];
 bool ready;
#ifdef STYLEOS_OWNED_SHELL_865
 /* Current table and temporary replacement during serialized growth. */
 struct s844_lease session_storage[2];
 size_t session_bytes[2];
#endif
};
/* Metadata must be zero-initialized before first init and kept outside arena.
 * Single CPU, kernel-only, serialized calls. The caller must own and map the
 * entire identity arena RW/NX/WB BEFORE init. No general RAM discovery or
 * mapping, no revocation of previously copied kernel pointers, no DMA claim. */
bool s844_init(struct s844_arena *,uint64_t base);
bool s844_acquire(struct s844_arena *,uint32_t owner,uint32_t pages,struct s844_lease *);
/* Verify current ownership without mutating the arena or its pages. */
bool s844_lease_live(const struct s844_arena *,struct s844_lease);
bool s844_release(struct s844_arena *,uint32_t owner,struct s844_lease);
bool s844_count(const struct s844_arena *,unsigned *);
#ifdef STYLEOS_OWNED_SHELL_865
/* Owned-root-only session backing; not a general heap. The entire arena is
 * absent from child roots except individually admitted native extents.
 * Call exclusively on the serialized safe root. Exact lease/size retirement. */
void *s844_session_allocate(struct s844_arena *,size_t bytes);
bool s844_session_release(struct s844_arena *,void *,size_t bytes);
/* In-place resize only, exact prior size, no mutation on refusal. */
bool s844_session_resize(struct s844_arena *,void *,size_t old_bytes,size_t new_bytes);
bool s844_session_matches(const struct s844_arena *,const void *,size_t bytes);
bool s844_native_count(const struct s844_arena *,unsigned *);
#endif
/* Snapshot of the verified allocator: free pages and largest contiguous
 * span are distinct. Refusal leaves the caller's output unchanged. */
struct s844_stats { unsigned total,used,free,largest_run; };
bool s844_stats(const struct s844_arena *,struct s844_stats *);
bool s844_efi_proof(const struct boot_memory_evidence *,const struct boot_info *,
 struct boot_range,struct boot_range *,uint64_t *);
#endif
