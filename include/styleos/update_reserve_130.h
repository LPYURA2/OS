#ifndef STYLEOS_UPDATE_RESERVE_130_H
#define STYLEOS_UPDATE_RESERVE_130_H
#include <styleos/stylefs_alloc64.h>

/* Candidate shared-pool journal, not the installed GPT selector. Two
 * caller-protected 512-byte metadata sectors, outside all data extents.
 * Caller owns exclusive allocator and boot-root authority; all pointers
 * trusted and disjoint. No SDK or raw app grants. CRC detects torn writes,
 * not hostile storage. A single good copy is read-only, never allocatable.
 * Maximum 24 runs per hold in v1; refuse fragmentation beyond this bound. */
enum { UR130_RUNS=24 };
enum ur130_phase { UR130_FREE,UR130_HELD,UR130_ACCEPTED,UR130_ABORTED };
struct ur130_geometry {uint8_t pool[16];uint64_t capacity,start;};
struct ur130_io {
    void *context;
    bool (*read)(void *,unsigned,uint8_t [512]);
    bool (*write)(void *,unsigned,const uint8_t [512]);
    bool (*flush)(void *);
};
struct ur130_state {
    uint64_t sequence,transaction,epoch,old_root,new_root;
    unsigned phase,count;
    struct sfs64_run runs[UR130_RUNS];
};
struct ur130_journal {
    struct ur130_geometry geometry;
    struct ur130_io io;
    struct ur130_state state;
    unsigned copy;
    bool valid,writable;
};
bool ur130_initialize(struct ur130_journal *,const struct ur130_geometry *,const struct ur130_io *);
bool ur130_open(struct ur130_journal *,const struct ur130_geometry *,const struct ur130_io *);
bool ur130_hold(struct ur130_journal *,uint64_t transaction,uint64_t epoch,
                uint64_t old_root,uint64_t new_root,struct sfs64_inventory,
                struct sfs64_inventory,struct sfs64_update_budget);
/* Only after independently authenticated durable boot/root decision.
 * These inputs describe that decision; this module cannot authenticate it.
 * ACCEPTED requires a newer epoch. ABORTED may use the same epoch only
 * after exclusive supervisor recovery proves no published candidate and
 * no retained metadata references held extents. No release on HELD,
 * stale transaction/epoch, or wrong active root. */
bool ur130_resolve(struct ur130_journal *,uint64_t transaction,uint64_t epoch,
                   uint64_t active_root,bool accepted);
bool ur130_release(struct ur130_journal *,uint64_t transaction,uint64_t epoch,uint64_t active_root);
/* Never use an empty fence as fallback on failure. Even after release,
 * committed/retained extents remain protected by the ordinary inventories. */
bool ur130_fence(const struct ur130_journal *,struct sfs64_inventory *);
#endif
