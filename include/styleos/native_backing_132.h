#ifndef STYLEOS_NATIVE_BACKING_132_H
#define STYLEOS_NATIVE_BACKING_132_H
#include <styleos/physical_memory_132.h>
#include <styleos/native_extent_policy.h>
#include <styleos/paging.h>
/* Candidate for replacing S844: admitted physical memory and independently owned
 * supervisor metadata, in separate pools or a shared pool.
 * No firmware claim, mapping, CR3 activation or dispatch is performed here.
 * Safe-root; allocator transactions are serialized by the PM132 gate.
 * Caller must coordinate slot ownership and pin aliases across calls; retire
 * only after unmapping and quiescing the corresponding application/root on
 * all CPUs. Slots remain stable. This is not a TLB shootdown mechanism. */
struct nb132_pair {struct pm132_lease image,tables;};
struct nb132_bank {
 struct pm132 *backing;
 struct pm132_table_store metadata;
 struct pm132_lease *leases; /* two consecutive receipts per slot */
 size_t capacity;
 uint32_t owner;
 /* Optional exact former S844 extent, deliberately omitted from children. */
 struct boot_range excluded;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const struct pm132_table_store *image_source;
 struct vm134_bank *vm;
#endif
};
bool nb132_init(struct nb132_bank *,struct pm132 *backing,struct pm132 *metadata,uint32_t owner,uint32_t metadata_owner);
/* Explicit shared-pool mode: independent exact owners, no fixed partition
 * between receipt storage and physical image/table backing. */
bool nb132_init_shared(struct nb132_bank *,struct pm132 *,uint32_t owner,uint32_t metadata_owner);
bool nb132_audit(const struct nb132_bank *);
bool nb132_reserve(struct nb132_bank *,size_t slot,uint32_t image_pages,struct nb132_pair *);
bool nb132_reserve_sized(struct nb132_bank *,size_t,uint32_t,uint32_t,struct nb132_pair *);
/* Configure once, before any backing leases. The root planner must prove
 * an exact non-pool supervisor identity mapping for this range. */
bool nb132_exclude(struct nb132_bank *,struct boot_range);
bool nb132_get(const struct nb132_bank *,size_t slot,struct nb132_pair *);
/* External supervisor records must not alias either pool or its ledger. */
bool nb132_external(const struct nb132_bank *,const void *,size_t,size_t alignment);
/* Read-only ELF source. In the installed profile a single dedicated
 * supervisor package owner may supply an interior span of its sole live
 * allocation. Never accepted by external/output checks. Caller pins it. */
bool nb132_image_source(const struct nb132_bank *,const void *,size_t);
/* Supervisor-only alias of a detached image, never of its table lease.
 * Caller must prove quiescence and not keep the alias after retirement. */
void *nb132_image_alias(const struct nb132_bank *,size_t slot,struct nb132_pair);
bool nb132_retire(struct nb132_bank *,size_t slot,struct nb132_pair);
#endif
