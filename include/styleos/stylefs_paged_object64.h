#ifndef STYLEOS_PAGED_OBJECT64_H
#define STYLEOS_PAGED_OBJECT64_H
#include <styleos/stylefs_paged_pair64.h>
#include <styleos/runtime_table_132.h>
/* Kernel-only scoped object broker. Supervisor supplies exclusive
 * stable read-only or exclusive read-write block layout and authenticated lifetime-unique
 * principal. No raw grants, path discovery or user callbacks in CPL3.
 * Zero-init once; never copy/reset service or reuse its serial. Mount
 * borrows grants/scratch; supervisor retains ownership until unmount.
 * No concurrent calls except callback reentry (explicitly refused). */
enum { PO64_HANDLES=16, PO130_HOLD_RUNS=24 };
enum po64_status { PO64_OK,PO64_INVALID,PO64_DENIED,PO64_STALE,PO64_BUSY,PO64_FULL,PO64_IO,PO64_CORRUPT,PO64_CANCELLED,PO64_UNCERTAIN,PO64_END };
enum { PO64_READ=1u, PO64_WRITE=2u };
struct po64_handle {uint64_t token,principal,id,revision;struct sd64_key key;unsigned rights;};
struct po64_service {
 uint64_t serial,mount_id;bool active,busy,writable;
 struct bs_service *block;struct pp64_layout layout;struct pp64_pair pair;
 struct pp64_stream_workspace *work;
 struct dc64_node *nodes;size_t node_cap;
 struct sfs64_run *runs,*previous;size_t run_cap;
 struct po64_handle handles[PO64_HANDLES]; /* legacy unconfigured profile */
 struct kr132_table dynamic_handles;
 struct pp96_reader *reader;
 struct pp98_writer *writer;
 struct pp131_copy *copy;
 /* Private immutable copy for this mount. No mutation while mounted. */
 uint64_t namespace_root; /* 0 = trusted unrestricted fixed-layout mount */
 uint64_t namespace_parent,namespace_account;
 uint32_t namespace_session;
 size_t hold_count;
 struct sfs64_run held[PO130_HOLD_RUNS];
};
/* Configure once before first mount. Installed broker uses owned, relocatable
 * storage; unconfigured historical callers retain their inline layout. */
bool po64_configure_handles(struct po64_service *,struct kr132_allocator);
static inline unsigned po64_handle_capacity(const struct po64_service *s){return kr132_enabled(&s->dynamic_handles)?s->dynamic_handles.capacity:PO64_HANDLES;}
static inline const struct po64_handle *po64_handle_at(const struct po64_service *s,unsigned i){
 return i<po64_handle_capacity(s)?(kr132_enabled(&s->dynamic_handles)?(const struct po64_handle *)s->dynamic_handles.data:s->handles)+i:0;
}
static inline bool po64_handle_separate(const struct po64_service *s,const void *p,size_t n){return kr132_separate(&s->dynamic_handles,sizeof(struct po64_handle),p,n);}
enum po64_status po64_mount(struct po64_service *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,size_t);
/* Explicit writable mode requires four RW grants and independent prior
 * extent scratch. Existing read-only mount remains unchanged. */
enum po64_status po64_mount_rw(struct po64_service *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t);
/* Trusted supervisor supplies a fence from a valid durable journal
 * and keeps that journal and exclusive pool ownership unchanged for
 * this entire mount. Close all mounts/cursors before changing holds.
 * This API copies the extent list; no caller pointer is retained.
 * Empty fence requires authenticated FREE, not a degraded journal. */
enum po64_status po130_mount_rw_fenced(struct po64_service *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 struct sfs64_inventory);
/* Restricted shared-pool mount. The supervisor authenticates the
 * pool and the managed stable ID of a direct child directory of root 1.
 * All path/namespace/handle admission is limited to this subtree; root 1
 * is not a virtual alias. Callers must use the admitted directory ID.
 * No raw grants or unrestricted mount entrypoint may reach applications.
 * Same exclusive immutable reservation contract as fenced mount. */
enum po64_status po130_mount_subtree(struct po64_service *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 struct sfs64_inventory,uint64_t namespace_root);
/* Trusted one-way narrowing of an exclusive unrestricted RW mount. Caller
 * authenticates account and exact profile ancestry before calling. Old grants
 * and snapshots are revoked; only closing/remounting can widen the scope. */
enum po64_status po132_restrict_profile(struct po64_service *,uint64_t root,
 uint64_t parent,uint64_t account,uint32_t session);
enum po64_status po64_unmount(struct po64_service *);
/* Only supervisor can grant; key and ID/revision verified at grant.
 * A token authorizes exactly one immutable file revision, never parent
 * directory or siblings. Scope does not survive unmount or media loss. */
enum po64_status po64_grant(struct po64_service *,uint64_t principal,const struct sd64_key *,
 uint64_t id,uint64_t revision,uint64_t *token);
/* Supervisor alone grants rights for the existing exact file. No create,
 * delete, rename or directory authority follows from a write token. */
enum po64_status po64_grant_access(struct po64_service *,uint64_t principal,const struct sd64_key *,
 uint64_t id,uint64_t revision,unsigned rights,uint64_t *token);
enum po64_status po64_revoke(struct po64_service *,uint64_t principal,uint64_t token);
enum po64_status po64_revoke_owner(struct po64_service *,uint64_t principal);
/* Sink receives provisional bytes; publish destination only on PO64_OK.
 * Kernel callback must not mutate trusted storage or reenter broker. */
enum po64_status po64_read(struct po64_service *,uint64_t principal,uint64_t token,pp64_sink,void *);
/* Resumable trusted object read. Holds exclusive service busy state
 * between steps (ordinary mount/metadata/write/revoke calls refuse).
 * Exact cursor is bound to service, no caller callbacks retained.
 * Metadata begin is synchronous; only data phase has a sector budget.
 * Supervisor must cancel on abandonment. No user ABI or concurrent
 * access to the borrowed block layout. */
enum po64_status po96_begin(struct po64_service *,uint64_t,uint64_t,struct pp96_reader *);
enum po64_status po96_step(struct po64_service *,struct pp96_reader *,pp64_sink,void *,bool *);
enum po64_status po96_cancel(struct po64_service *,struct pp96_reader *);
/* Resumable authorized replacement. One exclusive transaction; only
 * supervisor may use these calls. DONE from step means staged, NOT
 * published. Only commit success changes the file's visible revision. */
enum po64_status po98_begin(struct po64_service *,uint64_t,uint64_t,uint64_t,struct pp98_writer *);
enum po64_status po98_step(struct po64_service *,struct pp98_writer *,pp64_source,void *,bool *);
enum po64_status po98_commit(struct po64_service *,struct pp98_writer *);
enum po64_status po98_cancel(struct po64_service *,struct pp98_writer *);
/* Replace authorized exact revision. A durable commit revokes ALL old
 * handles; supervisor reauthorizes against the new snapshot. Cancellation
 * retains old handles only if the exact committed snapshot revalidates.
 * Uncertain result closes the mount; never retry without recovery.
 * Trusted source only, no user pointers or callback reentry. */
enum po64_status po64_write(struct po64_service *,uint64_t principal,uint64_t token,uint64_t bytes,pp64_source,void *);
/* Supervisor-only directory view for the file picker/Explorer. NOT an
 * application capability: caller must authorize the requested directory.
 * Snapshot references become stale on any mutation or remount. Names
 * are length-delimited UTF-8; all IDs, sizes and revisions are 64 bit.
 * No output changes on failure or end. Root is implicit object 1. */
struct po64_snapshot {uint64_t mount,sequence;};
struct po64_row {
 struct sd64_record entry;
 uint64_t bytes,revision;
};
enum po64_status po64_snapshot(struct po64_service *,struct po64_snapshot *);
/* Kernel supervisor only; denied for restricted profiles. Exact row and
 * full pair checked in one synchronous read, no exported handle. Sink
 * bytes are provisional until PO64_OK, and cannot reenter the service. */
enum po64_status po132_read_record(struct po64_service *,struct po64_snapshot,const struct po64_row *,pp64_sink,void *);
/* Trusted read-only query of allocatable data sectors at exact snapshot.
 * RW uses owned previous scratch (argument NULL). RO caller supplies a
 * disjoint run_cap-sized array. No grants, writes, or user pointers. */
enum po64_status po116_space(struct po64_service *,struct po64_snapshot,struct sfs64_run *,struct sfs64_space *);
/* Read a bounded contiguous page under one full on-disk validation.
 * Rows are private staging until success. On error no count is published. */
enum { PO64_PAGE_MAX=7 };
/* Explorer-visible view hides only exact, ID-bound incomplete copy roots.
 * Raw trusted diagnostic enumeration remains unchanged. Visible ordinals
 * must be used consistently for listing, navigation and edit tickets. */
bool po134_stage_name(const struct sd64_key *);
enum po64_status po134_visible_children(struct po64_service *,struct po64_snapshot,
 uint64_t,uint64_t,struct po64_row *,size_t,size_t *);
enum po64_status po134_visible_child(struct po64_service *,struct po64_snapshot,uint64_t,uint64_t,struct po64_row *);
enum po64_status po64_children(struct po64_service *,struct po64_snapshot,
 uint64_t parent,uint64_t first,struct po64_row *,size_t capacity,size_t *returned);
/* Trusted exact-name lookup on the validated snapshot. No new capability,
 * no scan of unrelated directory entries, no result on error. */
enum po64_status po159_lookup(struct po64_service *,struct po64_snapshot,const struct sd64_key *,struct po64_row *);
/* Exact validated parent; END at the root of the admitted namespace. */
enum po64_status po132_directory_parent(struct po64_service *,struct po64_snapshot,uint64_t,uint64_t *);
/* Supervisor-only directory route. Prove actual ancestry, visible edges and
 * depth on the current snapshot; return a requested ancestor and a digest of
 * the stable ID chain. No caller-supplied ID grants authority. */
struct po132_route {uint64_t depth,ancestor,child;uint8_t proof[32];};
enum po64_status po132_directory_route(struct po64_service *,struct po64_snapshot,uint64_t root,uint64_t current,uint64_t steps_up,struct po132_route *);
/* Supervisor-only exact path walk. Each component after the first has
 * parent zero, resolved only from the preceding validated directory.
 * One full snapshot validation; no handles or mutation. Missing final
 * component returns END, missing intermediate component is corruption. */
enum po64_status po132_lookup_path(struct po64_service *,struct po64_snapshot,const struct sd64_key *,size_t,struct po64_row *);
/* Serialized read transaction on an unrestricted supervisor mount. The
 * opaque view is borrowed only during the callback; normal APIs remain busy.
 * Stage outputs until the callback and final full validation both succeed.
 * Never retain the view, reenter the service or mutate storage in callbacks. */
struct po132_view;
typedef enum po64_status (*po132_visit)(struct po132_view *,void *);
enum po64_status po132_read_view(struct po64_service *,struct po64_snapshot,po132_visit,void *);
enum po64_status po132_view_lookup(struct po132_view *,const struct sd64_key *,struct po64_row *);
enum po64_status po132_view_children(struct po132_view *,uint64_t,uint64_t,struct po64_row *,size_t,size_t *);
enum po64_status po132_view_record(struct po132_view *,const struct po64_row *,pp64_sink,void *);
/* Memory-only revocation check for queued results between pump and take. */
bool po64_snapshot_available(const struct po64_service *,struct po64_snapshot);
enum po64_status po64_child_at(struct po64_service *,struct po64_snapshot,
 uint64_t parent,uint64_t ordinal,struct po64_row *);
/* Supervisor-only namespace mutation. Caller authorizes both directories
 * and supplies a lifetime-unique new ID on legacy volumes. ID-managed
 * volumes accept zero for automatic allocation, or exact next ID.
 * Exact mount/sequence and old file revision; no overwrite, no implicit
 * directory authority from a file token. All tokens expire on commit.
 * New file is empty. Destination NULL means unlink, otherwise move/rename.
 * No output or user ABI. */
/* Atomic new file with payload: no empty-file intermediate commit.
 * Trusted source only, explicit managed ID allocation, exact snapshot.
 * Output metadata published only after durable successful commit. */
enum po64_status po64_create_file(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,uint64_t bytes,pp64_source,void *,struct po64_row *);
/* Private transient data staging. Only a serialized supervisor may use this
 * plan, hold exclusive ownership across read-only remounts, and publish once
 * at the exact same sequence. Runs are unreferenced in BOTH retained roots;
 * crash/cancel leaves them unreferenced. No durable reservation or user ABI.
 * Publication replans and fences the staging runs for the entire transaction. */
struct po133_transient_stage {
 struct bs_service *block;struct pp64_layout layout;
 uint64_t sequence,bytes;size_t count;
 struct sfs64_run runs[PP64_FILE_RUNS];
};
enum po64_status po133_plan_transient(struct po64_service *,struct po64_snapshot,
 uint64_t,struct po133_transient_stage *);
enum po64_status po133_create_file_staged(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,const struct po133_transient_stage *,pp64_source,void *,struct po64_row *);
enum po64_status po64_create_empty(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,uint64_t new_id);
enum po64_status po64_change_file(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *destination);
/* Supervisor-only directory operations, same snapshot and authorization
 * contract as file operations. No recursive deletion. Caller allocates a
 * lifetime-unique ID. Destination NULL means empty rmdir. */
enum po64_status po64_mkdir(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,uint64_t new_id);
enum po64_status po64_change_directory(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *destination);
/* Supervisor-only Capsule commit on an unrestricted mount. The exact
 * live directory contains settings/data and a private hidden child stage
 * with complete replacement settings/data. One paired receipt switches both
 * trees; the hidden stage retains the old trees for explicit cleanup. The
 * caller authenticates the provider and all staged contents before calling.
 * No automatic retry on uncertainty; no user ABI or grant authority. */
enum po64_status po133_swap_state(struct po64_service *,struct po64_snapshot,
 const struct po64_row *live,const struct po64_row *stage);
/* Explicit, atomic recursive removal. Scope and exact directory row are
 * checked independently of the caller; empty-rmdir contract stays intact. */
enum po64_status po162_remove_tree(struct po64_service *,struct po64_snapshot,const struct po64_row *);
/* Exact snapshot/source row, unused destination key and new lifetime-unique
 * ID. Supervisor authorizes both paths. No implicit file-token authority. */
enum po64_status po64_copy_file(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *,uint64_t new_id);
/* Exclusive trusted copy cursor. Exact scoped source/destination and snapshot.
 * Only the registered cursor can advance/commit/cancel; supervisor only.
 * Cancellation revalidates the selected root, so may perform disk I/O. */
enum po64_status po131_file_begin(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *,struct pp131_copy *);
enum po64_status po131_file_replace_begin(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *,struct pp131_copy *);
enum po64_status po131_file_step(struct po64_service *,struct pp131_copy *,bool *);
enum po64_status po131_file_commit(struct po64_service *,struct pp131_copy *);
enum po64_status po131_file_cancel(struct po64_service *,struct pp131_copy *);
/* Trusted cross-volume copy: both services remain exclusively pinned,
 * independent workspaces, exact source and destination snapshots.
 * Only destination receives writes. No source deletion, implicit overwrite,
 * auto-retry or reconnect authority. Step/commit/cancel supervisor-only. */
struct po131_cross {
 struct pp131_copy file;
 struct po64_service *source,*destination;
 struct po64_snapshot from,to;
 bool active;
};
enum po64_status po131_cross_begin(struct po131_cross *,struct po64_service *,struct po64_snapshot,
 const struct po64_row *,struct po64_service *,struct po64_snapshot,const struct sd64_key *);
enum po64_status po131_cross_replace_begin(struct po131_cross *,struct po64_service *,struct po64_snapshot,
 const struct po64_row *,struct po64_service *,struct po64_snapshot,const struct sd64_key *);
enum po64_status po131_cross_step(struct po131_cross *,bool *);
enum po64_status po131_cross_commit(struct po131_cross *);
enum po64_status po131_cross_cancel(struct po131_cross *);
/* Bounded synchronous tree copy. Source is never modified. Build a distinct
 * staging directory; publish requested name only after all child commits.
 * Failure after staging returns UNCERTAIN; recover/refresh, never auto-retry.
 * Larger trees require the future resumable transfer service. */
enum { PO131_TREE_MAX=16, PO131_TREE_BYTES=1024*1024 };
/* Trusted cursor, zero-init before begin. Between steps the snapshot is
 * exact; unrelated writes invalidate the job. No user pointer retained.
 * Each successful step commits at most one object or the final rename.
 * Progress counts durably staged objects/bytes, NOT final publication. */
struct po131_walk {uint64_t source,target,ordinal;};
struct po131_tree {
 struct po64_service *service,*source;
 struct po64_snapshot at,from;
 struct sd64_key stage,destination;
 /* Ascend using the validated source/destination parent graph. No fixed
  * stack: the trusted cursor stores only the current directory pair. */
 struct po131_walk cursor;
 uint64_t source_root,first,bytes_total,bytes_done;
 unsigned depth,total,done;
 bool active,streamed;
};
enum po64_status po131_tree_begin(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *,struct po131_tree *);
/* Streamed admission is bounded by the validated volume graph, path
 * inventory, 32-bit wire count and 64-bit byte total, not demo quotas. */
enum po64_status po131_tree_stream_begin(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *,struct po131_tree *);
enum po64_status po131_tree_step(struct po64_service *,struct po131_tree *);
/* Streamed variant borrows a separate, zero-initialized file cursor and
 * staged flag. Cancel active file at supervisor boundary before abandon. */
enum po64_status po131_tree_stream_step(struct po64_service *,struct po131_tree *,struct pp131_copy *,bool *);
/* Cross-volume tree shares the staging/preflight machinery. Source
 * snapshot stays fixed; destination advances only at durable commits.
 * Caller must cancel an active child before abandoning the tree. */
enum po64_status po131_cross_tree_begin(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,struct po64_service *,struct po64_snapshot,const struct sd64_key *,struct po131_tree *);
enum po64_status po131_cross_tree_step(struct po131_tree *,struct po131_cross *,bool *);
void po131_tree_abandon(struct po131_tree *); /* leaves incomplete staging, never final */
enum po64_status po131_copy_tree(struct po64_service *,struct po64_snapshot,
 const struct po64_row *,const struct sd64_key *);
#endif
