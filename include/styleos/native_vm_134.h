#ifndef STYLEOS_NATIVE_VM_134_H
#define STYLEOS_NATIVE_VM_134_H
#include <styleos/physical_memory_132.h>
#include <styleos/paging.h>
/* All operations run at the quiescent supervisor boundary. The original
 * root and generation stay stable. Additional user mappings occupy only
 * unused lower-canonical top-level slots. A detached complete replacement
 * is prepared before switching those links; all CPUs must already have
 * left the child root, with PCID/PGE disabled, before any mutation/release. */
enum vm134_status { VM134_OK, VM134_INVALID, VM134_NO_MEMORY, VM134_INTEGRITY };
struct vm134_row { uint64_t root,gen,base,bytes,va; unsigned kind,flags; };
struct vm134_bank {
 struct pm132 *pool;
 struct pm132_table_store metadata,receipts,scratch;
 struct vm134_row *rows;
 struct pm132_lease *leases;
 size_t capacity;
 uint32_t owner;
 struct boot_range excluded;
};
bool vm134_open(struct vm134_bank *,struct pm132 *,uint32_t,uint32_t,uint32_t,uint32_t);
bool vm134_exclude(struct vm134_bank *,struct boot_range);
bool vm134_audit(const struct vm134_bank *);
/* Audit supplementary mappings and return the exact top-level skip mask
 * for the existing base-root walk. The original plan remains immutable. */
bool vm134_root_check(const struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t mask[4]);
/* Exact committed user buffer. NULL scratch preflights only. All spans
 * belong to one allocation; copy across physical runs after full validation. */
bool vm134_buffer(const struct vm134_bank *,const struct pg_plan *,uint64_t,uint64_t,void *,size_t,bool);
bool vm134_present(const struct vm134_bank *,uint64_t root,uint64_t gen);
uint64_t vm134_resident(const struct vm134_bank *,uint64_t root,uint64_t gen);
enum vm134_status vm134_allocate(struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t bytes,uint64_t *base);
enum vm134_status vm134_reserve(struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t bytes,uint64_t *base);
enum vm134_status vm134_commit(struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t base,uint64_t bytes);
enum vm134_status vm134_release(struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t base);
enum vm134_status vm134_protect(struct vm134_bank *,const struct pg_plan *,uint64_t gen,uint64_t base,bool writable);
enum vm134_status vm134_clear(struct vm134_bank *,const struct pg_plan *,uint64_t gen);
#endif
