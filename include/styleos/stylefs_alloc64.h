#ifndef STYLEOS_ALLOC64_H
#define STYLEOS_ALLOC64_H
#include <styleos/stylefs_map64.h>
/* Trusted allocator planning, not a disk reservation or a transaction.
 * Each list is the complete physically sorted inventory of one validated
 * snapshot, including other reserved data runs. Runs within a snapshot
 * must not overlap. Sharing between current and previous is allowed;
 * their union remains unavailable. Caller serializes planning and retains
 * exclusive ownership through durable commit/cancel. Arrays immutable and
 * disjoint from output; no user pointers or untrusted counts. */
struct sfs64_inventory {const struct sfs64_run *runs;size_t count;};
enum sfs64_alloc_status {SFS64_ALLOC_OK,SFS64_ALLOC_INVALID,SFS64_ALLOC_FULL,SFS64_ALLOC_OUTPUT};
struct sfs64_space {uint64_t free_sectors,largest_run;size_t gaps;};
enum sfs64_alloc_status sfs64_space_query(uint64_t capacity,uint64_t data_start,
    struct sfs64_inventory current,struct sfs64_inventory previous,struct sfs64_space *);
 /* First fit over free gaps, in physical order. Full plan or no publication.
  * Required run count returned on OK/OUTPUT only, and output unchanged on
  * failure. NULL with zero slots supports sizing. Zero byte file needs no run.
  * No artificial file-size cap beyond 64-bit bytes and available capacity. */
enum sfs64_alloc_status sfs64_allocate(uint64_t capacity,uint64_t data_start,
    struct sfs64_inventory current,struct sfs64_inventory previous,uint64_t bytes,
    struct sfs64_run *out,size_t slots,size_t *count);
/* Temporary update capacity plan over the union of live and retained
 * snapshot extents. Existing active/rollback generation extents must
 * already occur in the inventories; do not charge them a second time.
 * Each new allocation is sector-rounded independently. A local package
 * already on disk has download_bytes=0. This is a read-only pool-level
 * plan, not authority to allocate a file, write media or release a root.
 * Exclusive allocator ownership and durable reservation publication are
 * still required. File extent/metadata constraints must be checked by
 * the consuming transaction. All output spans are disjoint from inputs.
 * On FULL/INVALID no outputs change; OUTPUT returns only needed_runs. */
struct sfs64_update_budget {
    uint64_t download_bytes,generation_bytes,cow_bytes,migration_bytes;
};
struct sfs64_update_plan {
    uint64_t download_sectors,generation_sectors,cow_sectors,migration_sectors;
    uint64_t free_before,reserved_sectors,free_after;
};
enum sfs64_alloc_status sfs64_plan_update(uint64_t capacity,uint64_t data_start,
    struct sfs64_inventory current,struct sfs64_inventory previous,
    struct sfs64_update_budget budget,struct sfs64_run *out,size_t slots,
    size_t *needed_runs,struct sfs64_update_plan *plan);
/* Shared-pool ordinary allocation excludes the union of current,
 * retained and durably held extents. Trusted immutable inventories. */
enum sfs64_alloc_status sfs64_space_fenced(uint64_t,uint64_t,struct sfs64_inventory,
    struct sfs64_inventory,struct sfs64_inventory,struct sfs64_space *);
enum sfs64_alloc_status sfs64_allocate_fenced(uint64_t,uint64_t,struct sfs64_inventory,
    struct sfs64_inventory,struct sfs64_inventory,uint64_t,struct sfs64_run *,size_t,size_t *);
/* Preserve ordinary first-fit when it fits. If it exceeds a nonzero
 * manifest budget, retry using the minimum number of largest holes.
 * Inventories and output obey the same trusted immutable/disjoint contract.
 * OUTPUT: no writes to the output runs; count reports required slots.
 * With zero slots, retain the original first-fit sizing convention. */
enum sfs64_alloc_status sfs64_allocate_fenced_compact(
    uint64_t,uint64_t,struct sfs64_inventory,struct sfs64_inventory,
    struct sfs64_inventory,uint64_t,struct sfs64_run *,size_t,size_t *);
#endif
