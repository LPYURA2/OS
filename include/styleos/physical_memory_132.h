#ifndef STYLEOS_PHYSICAL_MEMORY_132_H
#define STYLEOS_PHYSICAL_MEMORY_132_H
#include <styleos/boot_memory.h>
#include <stdbool.h>
/* Trusted kernel-only allocator. Regions must already be exclusively owned,
 * mapped RW/NX WB and excluded from user roots; this API DOES NOT grant RAM
 * from diagnostic firmware candidates. Metadata is external, supervisor-only.
 * Public PM132 and NB132 operations serialize ledger/store transactions.
 * Callers must own/pin payloads and keep control, descriptors and receipt
 * inputs stable; no direct concurrent access to mutable metadata.
 * No NMI entry, no relocation while leases are live, and no active mapping
 * retirement without cross-CPU quiescence. */
struct pm132_page { uint64_t generation; uint32_t owner, pages; };
struct pm132_region {
 uint64_t pa, pages;
 void *mapping;
 struct pm132_page *ledger;
 size_t ledger_bytes;
};
struct pm132 { const struct pm132_region *regions; size_t count; uint64_t next, total, used; bool ready;
 /* Monotonic initialized ledger prefix. For eager pools this equals total.
  * Each lazy region has an independent initialized prefix. The single-region
  * compatibility API uses the aggregate directly. */
 uint64_t initialized; bool lazy; uint64_t *initialized_regions;
};
struct pm132_lease { uint64_t pa, generation; uint32_t owner, pages; };
struct pm132_stats { uint64_t total, used, free, largest_run; };
/* Region descriptors immutable while allocator active. Metadata storage must
 * cover one ledger entry per page. No compile-time region or total page cap. */
bool pm132_init(struct pm132 *,const struct pm132_region *,size_t);
/* Same exclusive ownership / mapping contract, one contiguous region.
 * Entire ledger and data span remain excluded from external outputs.
 * Uninitialized metadata is never read, and is overwritten before a lease
 * is published. Only the initialized prefix participates in inventory. */
bool pm132_init_lazy(struct pm132 *,const struct pm132_region *);
/* Caller owns n separate writable counters outside every managed region,
 * ledger and control object; counters remain private for the pool lifetime. */
bool pm132_init_lazy_many(struct pm132 *,const struct pm132_region *,size_t,uint64_t *);
/* Trusted supervisor placement; same full inventory proof as ordinary acquire. */
bool pm132_acquire_region(struct pm132 *,size_t,uint32_t owner,uint32_t pages,struct pm132_lease *);
bool pm132_acquire(struct pm132 *,uint32_t owner,uint32_t pages,struct pm132_lease *);
bool pm132_live(const struct pm132 *,struct pm132_lease);
bool pm132_release(struct pm132 *,uint32_t owner,struct pm132_lease);
/* Atomically validate and scrub a nonempty distinct set of live leases.
 * Caller must first retire every hardware mapping and pin. No partial
 * release on invalid input; receipt storage remains caller-owned. */
bool pm132_release_many(struct pm132 *,uint32_t,const struct pm132_lease *,size_t);
bool pm132_stats(const struct pm132 *,struct pm132_stats *);
/* Full inventory proof for one owner with arbitrarily many live leases.
 * Vacant receipts must be completely zero; no duplicate, stale, foreign or
 * unrepresented page may pass. Receipt storage is trusted and external. */
bool pm132_owner_matches(const struct pm132 *,uint32_t,const struct pm132_lease *,size_t);
/* In-place resize of an exact live lease. Growth must be adjacent; failure
 * changes neither ledger nor receipt. Newly admitted and released pages
 * are scrubbed. A fresh generation invalidates every older receipt. */
bool pm132_resize(struct pm132 *,uint32_t owner,struct pm132_lease *,uint32_t pages);
/* One relocatable kernel table backed by a dedicated, already admitted pool.
 * Two live receipts are allowed only while moving the table; not a limit
 * on table records. Metadata is outside the pool. Serialized transactions;
 * the caller must pin the table across payload use and resize/release. */
struct pm132_table_store {
 struct pm132 *pool;
 uint32_t owner;
 struct pm132_lease leases[2];
 size_t bytes[2];
 bool shared;
};
bool pm132_table_start(struct pm132_table_store *,struct pm132 *,uint32_t owner);
/* Different kernel tables share an admitted pool without fixed per-table
 * quotas. Each owner is exclusive and all its ledger pages must match. */
bool pm132_table_start_shared(struct pm132_table_store *,struct pm132 *,uint32_t owner);
void *pm132_table_allocate(struct pm132_table_store *,size_t);
bool pm132_table_release(struct pm132_table_store *,void *,size_t);
bool pm132_table_resize(struct pm132_table_store *,void *,size_t,size_t);
bool pm132_table_matches(const struct pm132_table_store *,const void *,size_t);
/* Same-pool receipt table: exact separately owned storage is proved before
 * reading any entries. The table must be the sole live receipt of its owner.
 * No borrowed pointer survives a serialized resize or release. Callers must
 * protect the table lifetime across separate API calls. */
bool pm132_owner_matches_table(const struct pm132 *,uint32_t owner,const struct pm132_table_store *,const struct pm132_lease *,size_t);
/* Verify a group of shared stores with one physical ledger inventory. */
struct pm132_table_binding {const struct pm132_table_store *store;const void *data;size_t bytes;};
bool pm132_tables_match(const struct pm132 *,const struct pm132_table_binding *,size_t);
/* Shared post-ExitBootServices evidence check for an explicitly reserved
 * LoaderData range. NOT a transfer: caller still needs actual allocation
 * receipt, ownership of live dependencies and audited supervisor mappings. */
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Exactly three firmware-owned low pages, only for the AP bootstrap. */
bool pm132_efi_sipi_proof(const struct boot_memory_evidence *,const struct boot_info *,
 struct boot_range,struct boot_range *,uint64_t *);
#endif
bool pm132_efi_reserved_proof(const struct boot_memory_evidence *,const struct boot_info *,
 struct boot_range,struct boot_range *,uint64_t *);
#endif
