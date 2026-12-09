#ifndef STYLEOS_NATIVE_APP_IMAGE_75_H
#define STYLEOS_NATIVE_APP_IMAGE_75_H
#include <styleos/native_tea_elf.h>
#include <styleos/physical_arena_844.h>
/* Detached preparation only. These are bounded initial-policy limits, not
 * a hardware address-space grant. Existing one-page ABI is unchanged. */
#include <styleos/native_extent_policy.h>
#include <styleos/user_root_846.h>
#define NAI75_CODE_PAGES STYLEOS_NATIVE_CODE_PAGES
#define NAI75_DATA_PAGES STYLEOS_NATIVE_DATA_PAGES
#define NAI75_STACK_PAGES STYLEOS_NATIVE_STACK_PAGES
#define NAI75_MAX_ELF STYLEOS_NATIVE_ELF_MAX_BYTES
#define NAI75_DATA_VA UINT64_C(0x12000000)
#define NAI75_STACK_VA UINT64_C(0x11000000)
struct nai75_layout {
 uint64_t entry;
 uint32_t code_pages,data_pages,stack_pages,total_pages;
 uint32_t code_offset,code_file,data_offset,data_file;
 uint64_t code_mem,data_mem;
 uint64_t code_va,data_va,stack_va;
};
#define NAI75_VM2_OSABI 0xffu
#define NAI75_VM2_ABIVERSION 2u
static inline struct s846_extent nai75_extent(const struct nai75_layout *l){
 return (struct s846_extent){.code=l->code_pages,.data=l->data_pages,.stack=l->stack_pages,.code_va=l->code_va,.data_va=l->data_va,.stack_va=l->stack_va};
}
/* Exactly two ordered PT_LOADs: RX code at fixed code VA, RW data at fixed
 * data VA. No dynamic/interpreter/relocation, no RWX. Stack is zeroed private
 * storage, never sourced from the ELF. In installed PM132, stack_pages=0
 * selects 64 KiB by default or an optional third PT_GNU_STACK (flags RW,
 * no file payload, zero addresses/offset, 4096 alignment, nonzero memsz).
 * Explicit caller stack pages must agree with that header, if present.
 * PM132 VM2 opt-in (EI_OSABI=255, EI_ABIVERSION=2): RX/RW bases come
 * from the ELF, stack is independently placed, and memory lengths are
 * 64-bit. Exact total pages must fit the allocator receipt (uint32_t).
 * Existing v1 binaries and one-page legacy paths retain their ABI.
 * Caller owns immutable input. */
enum nte_status nai75_inspect(const uint8_t *,size_t,const uint8_t[32],
                             unsigned stack_pages,struct nai75_layout *);
/* Trusted safe-root caller must own an unpublished detached lease and
 * serialize against dispatch. Check exact live lease and recompute layout,
 * verify hash before writes. On failure leave lease bytes and result intact.
 * Physical order: code, data, stack. This does not map or execute pages. */
enum nte_status nai75_stage(const struct s844_arena *,struct s844_lease,
 const uint8_t *,size_t,const uint8_t[32],unsigned,struct nai75_layout *);
#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
#include <styleos/native_backing_132.h>
/* Exact detached pair, no live CR3 or dispatch. Inputs and output must be
 * external to both physical and metadata pools, except the dedicated read-only
 * package-source span admitted by nb132_image_source. */
enum nte_status nai75_stage_pm132(const struct nb132_bank *,size_t slot,struct nb132_pair,
 const uint8_t *,size_t,const uint8_t[32],unsigned,struct nai75_layout *);
#endif
#endif
