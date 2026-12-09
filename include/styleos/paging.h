#ifndef STYLEOS_PAGING_H
#define STYLEOS_PAGING_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "styleos/boot_memory.h"

#define PG_PAGE 4096u
#define PG_LARGE_PAGE (UINT64_C(512)*PG_PAGE)
#define PG_TABLE_PAGES 32u
#define PG_TABLE_BYTES (PG_PAGE * PG_TABLE_PAGES)
#define PG_CONTROL_BYTES 4096u
#define PG_DATA_BYTES 4096u
#define PG_MAX_MAPS 16u
#define PG_ALIAS UINT64_C(0x0000400000000000)
#define PG_PROBE (PG_ALIAS + PG_PAGE)
#define PG_INITIAL UINT64_C(0x123456789abcdef0)
#define PG_WRITTEN UINT64_C(0xfedcba9876543210)

enum pg_arch { PG_X86 = 1, PG_ARM = 2 };
enum pg_flags { PG_WRITE = 1, PG_EXEC = 2, PG_DEVICE = 4, PG_KERNEL_LARGE = 8 };
enum pg_error { PG_OK, PG_ARGUMENT, PG_RANGE, PG_ALIGNMENT, PG_OVERFLOW,
    PG_CONFLICT, PG_CAPACITY, PG_WIDTH, PG_RIGHTS, PG_PROBE_MAPPED,
    PG_CONTEXT, PG_PLATFORM };
struct pg_mapping { uint64_t va, pa, bytes; unsigned flags; };
struct pg_plan {
    enum pg_arch arch;
    unsigned pa_bits;
    uint64_t (*tables)[512]; /* Known image-owned mapped storage, not arbitrary PA. */
    uint64_t tables_pa;
    size_t capacity;
    struct pg_mapping maps[PG_MAX_MAPS];
    size_t count;
    uint64_t probe;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    /* Borrowed immutable supervisor-only large mappings; copied plans share
     * this owned boot metadata, never mutate it through a copied plan. */
    const struct pg_mapping *large_prefix;
    size_t large_count;
    /* Pinned ordinary supervisor mappings, independently admitted by the
     * caller. Kept separate from private large RAM and the mutable tail. */
    const struct pg_mapping *ordinary_prefix;
    size_t ordinary_count;
#endif
};
/* Logical order: optional large supervisor prefix, pinned ordinary prefix, then inline
 * image/device/guard mappings. The latter retains its historic small ABI. */
static inline size_t pg_plan_count(const struct pg_plan *p){
    if(!p||p->count>PG_MAX_MAPS)return 0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    if(p->large_count){
        if(!p->large_prefix||(uintptr_t)p->large_prefix%_Alignof(struct pg_mapping)||
           p->large_count>SIZE_MAX/sizeof(struct pg_mapping)||
           p->large_count*sizeof(struct pg_mapping)>UINTPTR_MAX-(uintptr_t)p->large_prefix||
           p->large_count>SIZE_MAX-p->count)return 0;
    }else if(p->large_prefix)return 0;
    if(p->ordinary_count){
        if(!p->ordinary_prefix||(uintptr_t)p->ordinary_prefix%_Alignof(struct pg_mapping)||
           p->ordinary_count>SIZE_MAX/sizeof(struct pg_mapping)||
           p->ordinary_count*sizeof(struct pg_mapping)>UINTPTR_MAX-(uintptr_t)p->ordinary_prefix||
           p->ordinary_count>SIZE_MAX-p->count-p->large_count)return 0;
    }else if(p->ordinary_prefix)return 0;
    return p->count+p->large_count+p->ordinary_count;
#else
    return p->count;
#endif
}
static inline const struct pg_mapping *pg_plan_map(const struct pg_plan *p,size_t i){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    if(i<p->large_count)return &p->large_prefix[i];
    i-=p->large_count;
    if(i<p->ordinary_count)return &p->ordinary_prefix[i];
    i-=p->ordinary_count;
#endif
    return &p->maps[i];
}
/* Exact writable supervisor identity coverage in an independently audited plan.
 * Ordinary borrowed mappings and the inline tail are equivalent; private large
 * mappings, executable pages, devices and aliases are not admitted. */
static inline bool pg_plan_writable_identity(const struct pg_plan *p,uint64_t x,uint64_t n){
    if(!n||n-1>UINT64_MAX-x)return false;
    size_t count=pg_plan_count(p);
    for(size_t i=0;i<count;i++){
        const struct pg_mapping *m=pg_plan_map(p,i);
        if(m->va==m->pa&&m->flags==PG_WRITE&&x>=m->va&&x-m->va<m->bytes&&n<=m->bytes-(x-m->va))return true;
    }
    return false;
}
struct pg_result { uint64_t root; size_t used; enum pg_error error; };
struct pg_lookup { uint64_t pa; unsigned flags; };
/* Detached x64 geometry only: exact number of occupied table prefixes,
 * independent of backing capacity. pg_build still validates physical rights. */
size_t pg_x64_table_demand(const struct pg_plan *);
struct pg_result pg_build(const struct pg_plan *);
/* Explicit caller-attested x86 storage sized by geometry, not the legacy
 * image table budget. No allocation or hardware activation here. */
struct pg_result pg_build_sized(const struct pg_plan *);
/* Verify exact builder-order table identities, without a 32-bit bitmap.
 * Leaf permissions/cache and absence of extra entries require full audit. */
bool pg_x64_table_order(const struct pg_plan *,size_t used);
enum pg_error pg_lookup(const struct pg_plan *, uint64_t va, struct pg_lookup *);
/* Explicit sized counterpart: storage capacity must already be attested. */
enum pg_error pg_lookup_sized(const struct pg_plan *, uint64_t va, struct pg_lookup *);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Pre-transition identity proof of a slice of the actual LoaderData claim. */
struct pg_experiment;
enum pg_error arch_paging_attest_reserved_writable(struct pg_experiment *,struct boot_range);
enum pg_error arch_paging_attest_sipi_writable(struct pg_experiment *,struct boot_range);
#endif
/* Explicit x86 vector path. The caller owns maps and attests its entire
 * lifetime and storage; p->count must be zero. No inline mapping limit.
 * These helpers do not allocate, publish a root or grant physical authority. */
size_t pg_x64_table_demand_vector(const struct pg_mapping *,size_t count);
struct pg_result pg_build_sized_vector(const struct pg_plan *,const struct pg_mapping *,size_t count);
bool pg_x64_table_order_vector(const struct pg_plan *,const struct pg_mapping *,size_t count,size_t used);
enum pg_error pg_lookup_sized_vector(const struct pg_plan *,const struct pg_mapping *,size_t count,uint64_t va,struct pg_lookup *);
const char *pg_error_name(enum pg_error);
struct pg_storage { struct boot_range tables, control, data; };
enum pg_error pg_admit_layout(const struct boot_memory_evidence *,
    const struct pg_storage *, struct boot_range pool, struct boot_range metadata);

/* Direct installed-root route: no table storage is admitted here, only
 * control/data. The final root must use independently admitted PM132 pages. */
enum pg_error pg_admit_direct_layout(const struct boot_memory_evidence *,
    const struct pg_storage *, struct boot_range pool, struct boot_range metadata);

/* Only compiled into new experimental profiles. All three objects are disjoint
 * from the boot pool; active tables are never returned to an allocator. */
extern uint64_t styleos_paging_tables[PG_TABLE_PAGES][512];
extern uint64_t styleos_paging_data[PG_DATA_BYTES / sizeof(uint64_t)];
struct pg_experiment {
    struct pg_plan plan;
    struct pg_result result;
    const struct boot_memory_evidence *evidence;
    uint64_t data_pa;
    uint64_t old_root, before_mode, after_mode;
};
union pg_control {
    struct pg_experiment state;
    unsigned char bytes[PG_CONTROL_BYTES];
};
extern union pg_control styleos_paging_control;
void paging_hex(uint64_t);
void paging_range(const char *, uint64_t, uint64_t);
_Noreturn void paging_fail(const char *);
void paging_experiment(const struct boot_memory_evidence *);
/* Prepare validates platform configuration and adds only critical mappings.
 * Activate consumes a completely validated result, then reads hardware state. */
enum pg_error arch_paging_prepare(struct pg_experiment *);
#ifdef STYLEOS_PROVISIONED_STORAGE_864
enum pg_error arch_paging_finish_owned_prepare_864(struct pg_experiment *);
#endif
#ifndef STYLEOS_OWNED_SHELL_865
enum pg_error arch_paging_activate(struct pg_experiment *);
#endif
#ifdef STYLEOS_TEST_FRAME_GRANTS
/* Actual inherited CR3 walk; image-owned, WB, present, writable identity only.
 * No guest-owned page mapping or general physical-memory allocator. */
enum pg_error arch_paging_inventory_inherited(struct pg_experiment *);
#endif
#if defined(STYLEOS_TEST_FRAME_GRANTS) || defined(STYLEOS_OWNED_SHELL_865)
enum pg_error arch_paging_attest_image_writable(struct pg_experiment *,
                                                uint64_t va, uint64_t bytes);
#endif
/* Dedicated x86-only hardware test: restore a pre-verified inherited CR3.
 * This is not a general kernel root switcher. */
#if defined(STYLEOS_TEST_PAGING_ROUNDTRIP) || defined(STYLEOS_TEST_FRAME_GRANTS)
enum pg_error arch_paging_restore(struct pg_experiment *);
#endif
void arch_paging_fault(uint64_t probe);
#endif
