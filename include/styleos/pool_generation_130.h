#ifndef STYLEOS_POOL_GENERATION_130_H
#define STYLEOS_POOL_GENERATION_130_H
#include <styleos/pool_control_130.h>
#include <styleos/installed_manifest.h>
#include <styleos/pool_boot_context_130.h>

/* Trusted exclusive single-pool supervisor, independent of host files,
 * firmware and UI. The caller owns a zero-initialized workspace and a
 * pc130_control opened against this exact device for the entire call.
 * No concurrent mounts, callbacks into the supervisor, or application
 * block grants. Source and key remain stable. An uncertain failure
 * requires cold recovery, never a blind retry. No boot authority here. */
/* Installed profile: shared boot/update/desktop/host admission budget.
 * A 20 GiB default pool has fewer than 656 directory pages per bank;
 * each holds at most 14 objects, so the node budget exceeds that bank's
 * theoretical namespace limit. Keep extent budget independent.
 * Bounded scratch, not a change to the disk format or unlimited capacity. */
enum { PG130_NODES=16384, PG130_RUNS=32768 };
struct pg130_workspace {
    struct pp64_stream_workspace work;
    struct dc64_node nodes[PG130_NODES];
    struct sfs64_run runs[PG130_RUNS],previous[PG130_RUNS];
    struct bs_service block;
    /* Persistent, caller-owned mounts and writer: not on the kernel stack.
     * Retain the broker's monotonic serial across every close/reopen. */
    struct pv64_volume volume;
    struct pp98_writer writer;
    /* Private immutable import map, separate from writer scratch. */
    uint8_t import_map[IP64_MAP_MAX];
};
struct pg130_source { im_read read; void *context; uint64_t size; };
enum pg130_boundary { PG130_HELD, PG130_DATA, PG130_STAGED,
    PG130_COMMITTED, PG130_ACCEPTED, PG130_CHECKPOINT, PG130_RELEASED };
struct pg130_report {
    uint64_t transaction,old_build,new_build,free_before,free_after,retired_sectors;
    uint64_t retired_previous_only; /* obsolete extents already outside selected root */
    unsigned run_count,phase;
};
/* Optional synchronous observation of already-completed durable
 * boundaries. Report is provisional until the call succeeds; no I/O
 * or state mutation from observer. Host crash fixture may exit here. */
typedef void (*pg130_observer)(void *,enum pg130_boundary,const struct pg130_report *);
/* Authenticate the fixed root IDs and exact canonical signed file using
 * one snapshot on a trusted unrestricted mount. User file content or
 * presence is not an update admission requirement. Outputs only on success. */
bool pg130_roots(struct po64_service *,struct po64_snapshot *);
bool pg130_selected(struct po64_service *,const uint8_t [32],
                    struct po64_row *,struct im_manifest *,struct po64_snapshot *);
bool pg130_replace(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                   const struct pg130_source *,struct pg130_report *,pg130_observer,void *);
bool pg130_recover(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                   struct pg130_report *);
/* Boot-only, read-only after recovery. Caller supplies an allocator and
 * matching release; allocation remains private until the exact copied
 * envelope is authenticated. max_bytes bounds the full envelope, not FS.
 * On failure outputs are unchanged and any provisional buffer is released. */
typedef bool (*pg130_allocate)(void *,size_t,uint8_t **);
typedef void (*pg130_free)(void *,uint8_t *);
struct pg130_selection {uint64_t sequence,object,revision;};
bool pg130_load(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                size_t max_bytes,pg130_allocate,pg130_free,void *,
                uint8_t **,size_t *,struct im_manifest *,struct pg130_selection *);
bool pg130_context_make(const struct pc130_control *,uint64_t disk_sectors,uint64_t parent,
                        const uint8_t [32],const struct im_manifest *,const struct pg130_selection *,
                        struct pg130_boot_context *);
/* Cold, read-only re-admission against a freshly opened, exclusive
 * device. The public key is trusted only if obtained from the copied
 * loader context, not from disk or an application. No mount escapes. */
bool pg130_context_match(struct pg130_workspace *,struct pc130_control *,uint64_t disk_sectors,
                         const struct pg130_boot_context *);
/* Live supervisor re-admission: exact sequence from the retired trusted
 * Data mount, with the original authenticated system receipt and unchanged
 * FREE journal. Does not fabricate or modify the boot receipt. */
bool pg130_running_match(struct pg130_workspace *,struct pc130_control *,uint64_t,
                         const struct pg130_boot_context *,uint64_t sequence);
/* Startup admission only: freshly opened control, copied trusted context,
 * exclusive device, zero-initialized caller-owned volume. No simultaneous
 * unrestricted mount. The control and workspace remain live and immutable
 * for the mount lifetime. Caller retires with pv64_close + bs_detach using
 * the saved attachment generation. After any uncertain failure cold recovery
 * is mandatory. Do not reuse the boot receipt after filesystem mutation. */
bool pg130_mount_data(struct pg130_workspace *,struct pc130_control *,uint64_t disk_sectors,
                      const struct pg130_boot_context *,uint64_t owner,struct pv64_volume *);
/* Exact user-selected source in Data/Обновления. The approval is a
 * value receipt, not a capability; revalidate on explicit install.
 * A changed source, selected generation, volume or sequence is stale.
 * No source deletion and no concurrent mounts. No RAM-sized file buffer. */
struct pg130_approval {
    struct po64_row source;
    struct im_manifest active,candidate;
    uint64_t sequence,journal_sequence,transaction;
    uint8_t disk_id[16],pool_id[16];
};
bool pg130_preview_data(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                         const struct sd64_key *,struct pg130_approval *);
bool pg130_install_data(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                         const struct pg130_approval *,struct pg130_report *,pg130_observer,void *);
#endif
