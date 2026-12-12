#ifndef STYLEOS_PAGED_PAIR64_H
#define STYLEOS_PAGED_PAIR64_H
#include <styleos/stylefs_dircommit64.h>
#include <styleos/stylefs_inode_root64.h>
#include <styleos/stylefs_alloc64.h>
/* Separate candidate coordinated paged format. Four disjoint slices on
 * one device; data extents are relative to the data grant, not inode
 * metadata. Trusted serialized supervisor owns all staging and protects
 * both retained snapshots' extents. At most one unpublished epoch per
 * component. No raw restaging after uncertainty. Read-only recovery;
 * guarded data allocation and rollback are separate future work. */
enum pp64_status { PP64_OK,PP64_INVALID,PP64_CORRUPT,PP64_IO,PP64_FULL,PP64_UNCERTAIN,PP64_CANCELLED };
struct pp64_layout {uint64_t owner,receipt,dir,inode,data,dir_sectors,inode_sectors,data_sectors,data_start;};
struct pp64_pair {uint64_t sequence,dir_epoch,inode_epoch;unsigned slot;uint64_t id_floor;};
struct pp64_workspace {
 struct dc64_state dir;
 struct dc64_edit_workspace dw;
 struct ir64_state inode;
 struct ip64_workspace iw;
};
enum pp64_status pp64_mount(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,struct pp64_pair *);
enum pp64_status pp64_commit(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,
 uint64_t expected_sequence,uint64_t dir_epoch,uint64_t inode_epoch,struct pp64_pair *);
/* Recover a consistent selected pair before staging any new transaction.
 * Retire dangling global receipt before discarding unpublished roots.
 * Requires all four exclusive RW grants; never clears selected root.
 * On uncertainty stop and cold reopen. No raw writer or concurrent call. */
enum pp64_status pp64_prepare(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,struct pp64_pair *);
/* Read-only plan for a prepared pair. Protect union of current and prior
 * retained inode roots. Each scratch array has run_cap entries, disjoint.
 * Refuses unpublished newer roots, stale sequence and insufficient slots.
 * No writes/reservation; serialized supervisor must retain exclusivity
 * through subsequent data staging and publication. */
enum pp64_status pp64_plan(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *current,struct sfs64_run *previous,size_t run_cap,
 uint64_t expected_sequence,uint64_t bytes,struct sfs64_run *out,size_t slots,size_t *count);
/* Explicit shared-pool candidate APIs. All spans disjoint; inventories
 * are borrowed until next metadata call. Caller must hold exclusive
 * supervisor ownership across journal publication and allocation.
 * Existing fixed-layout APIs still use no fence. */
enum pp64_status pp130_inventory(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,size_t *current_count,size_t *previous_count);
enum pp64_status pp130_plan_fenced(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_inventory hold,uint64_t bytes,struct sfs64_run *,size_t,size_t *);
enum pp64_status pp130_space_fenced(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_inventory hold,struct sfs64_space *);
/* Read-only allocator space; same validated retained inventory as plan.
 * Does not reserve or retire anything. Refuse unpublished newer roots.
 * No output on failure. Counts free data sectors, not metadata slots. */
enum pp64_status pp116_space(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_space *);
/* Trusted synchronous streaming supervisor; no reentrant callbacks or
 * competing writers. File IDs must be lifetime-unique. One map per file
 * fits one page; more fragmented plans return FULL. Buffers are disjoint.
 * Source failure cancels before publishing. Sink receives provisional
 * bytes and MUST discard on anything other than PP64_OK (CRC verified).
 * Exact sequence and revision guard stale requests. */
enum { PP64_FILE_RUNS=(IP64_MAP_MAX-SFS64_MAP_HEADER)/SFS64_MAP_RECORD };
struct pp64_stream_workspace {
 struct pp64_workspace pair;
 struct ip64_workspace source;
 struct sfs64_run plan[PP64_FILE_RUNS];
 uint8_t transfer[SFS64_WINDOW_BYTES],manifest[IP64_MAP_MAX];
 /* Independent immutable source map during a streaming copy. */
 uint8_t copy_map[IP64_MAP_MAX];
};
typedef bool (*pp64_source)(void *,uint64_t,uint8_t *,size_t);
typedef bool (*pp64_sink)(void *,uint64_t,const uint8_t *,size_t);
enum pp64_status pp64_put(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *current,struct sfs64_run *previous,size_t run_cap,
 uint64_t expected,const struct sd64_key *,uint64_t id,uint64_t revision,uint64_t bytes,
 pp64_source,void *,struct pp64_pair *);
enum pp64_status pp64_get(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,
 uint64_t expected,const struct sd64_key *,uint64_t id,uint64_t revision,pp64_sink,void *);
/* Exact full-pair validation for a serialized supervisor read. */
enum pp64_status pp132_get_exact(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,size_t,const struct pp64_pair *,
 const struct sd64_key *,uint64_t,uint64_t,pp64_sink,void *);
/* Only the exclusive supervisor read transaction may reuse already validated
 * roots. No caller-supplied roots or user ABI; key, revision and CRC checked. */
enum pp64_status pp132_read_mounted(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 const struct pp64_pair *,const struct sd64_key *,uint64_t,uint64_t,pp64_sink,void *);
/* Stage 96: resumable trusted read, exclusive stable volume for the
 * entire cursor lifetime. Begin still performs synchronous metadata
 * validation. Step performs at most eight data-sector reads; each sink
 * fragment is provisional until done=true and PP64_OK. No persistent
 * callback or user pointer. Zero initialize once, cancel on abandonment.
 * Never copy a live cursor or allow a competing writer/remount. */
enum { PP96_STEP_SECTORS=8 };
struct pp96_reader {
 struct bs_service *block;struct pp64_layout layout;
 uint64_t offset;size_t map_bytes;uint32_t crc;
 bool active,busy;
 uint8_t manifest[IP64_MAP_MAX];
};
enum pp64_status pp96_begin(struct pp96_reader *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,size_t,
 uint64_t,const struct sd64_key *,uint64_t,uint64_t);
enum pp64_status pp96_step(struct pp96_reader *,pp64_sink,void *,bool *done);
enum pp64_status pp96_cancel(struct pp96_reader *);
/* Stage 98: resumable replacement of an existing exact revision.
 * Exclusive supervisor owns layout, workspace, allocator and cursor for
 * entire lifetime. Metadata preparation/publication still synchronous.
 * Each data step stages and verifies <=8 sectors. No callback retained.
 * Cancellation before publication leaves selected revision intact;
 * uncertain media outcome requires recovery, never automatic retry. */
struct pp98_writer {
 struct bs_service *block;struct pp64_layout layout;
 struct pp64_stream_workspace *work;struct dc64_node *nodes;
 struct sfs64_run *current;size_t node_cap,run_cap,map_bytes,run_count;
 struct pp64_pair pair;struct sfs64_file file;
 uint64_t offset;uint32_t crc;bool active,busy;
 bool create;struct sd64_key destination;
};
enum pp64_status pp98_begin(struct pp98_writer *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t,const struct sd64_key *,uint64_t,uint64_t,uint64_t);
enum pp64_status pp98_step(struct pp98_writer *,pp64_source,void *,bool *);
enum pp64_status pp98_commit(struct pp98_writer *,struct pp64_pair *);
enum pp64_status pp98_cancel(struct pp98_writer *);
/* Trusted exclusive updater: authenticate the staged, unpublished data
 * stream before commit. No metadata publication; sink provisional until
 * successful full CRC. Caller must cancel on authentication failure. */
enum pp64_status pp130_read_staged(struct pp98_writer *,pp64_sink,void *);
/* Publish identical selected inode maps to the other metadata bank and
 * pair receipt, without new data allocation. Only for a trusted
 * authenticated selected root; no rollback to an older generation.
 * This retires the older retained inode inventory after durable commit.
 * On uncertain failure, cold reopen before doing anything else. */
enum pp64_status pp130_checkpoint_inode(struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,size_t,
 uint64_t expected,struct pp64_pair *);
/* Same-volume copy into a new unused key and lifetime-unique ID.
 * Verify source CRC before publishing destination; source unchanged.
 * No reflink, overwrite, user callbacks or whole-file allocation. */
enum pp64_status pp64_copy(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,const struct sd64_key *source,uint64_t source_id,uint64_t revision,uint64_t bytes,
 const struct sd64_key *destination,uint64_t new_id,struct pp64_pair *);
/* Explicit shared-pool data writers. The trusted supervisor must obtain
 * a valid durable hold and keep it immutable under exclusive ownership
 * until completion/cancel (including all resumable steps). Empty fence is
 * only permissible for a validated FREE journal or fixed-layout volume.
 * These are not new user grants; existing fixed-layout wrappers remain. */
enum pp64_status pp130_put_fenced(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *,uint64_t,uint64_t,uint64_t,
 pp64_source,void *,struct pp64_pair *);
enum pp64_status pp130_begin_fenced(struct pp98_writer *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *,uint64_t,uint64_t,uint64_t);
enum pp64_status pp130_copy_fenced(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *,uint64_t,uint64_t,uint64_t,
 const struct sd64_key *,uint64_t,struct pp64_pair *);
 /* Exclusive trusted copy cursor; no competing writer, remount or workspace reuse.
 * Begin/commit metadata are synchronous. Small files keep the eight-sector
 * step; large files (>=1 MiB) use a bounded 64-sector step. Each sector
 * still has its original flush/readback contract; no backend batching.
 * The new destination is published only on successful full CRC and commit. */
enum { PP131_LARGE_STEP_SECTORS=64, PP131_LARGE_FILE_BYTES=1024*1024 };
struct pp131_copy {
 struct pp98_writer writer;
 struct bs_service *source_block;
 struct pp64_layout source_layout;
 bool cross,replace;
 size_t source_bytes;
 uint8_t source_manifest[IP64_MAP_MAX];
};
enum pp64_status pp131_copy_begin_fenced(struct pp131_copy *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t,struct sfs64_inventory,const struct sd64_key *,uint64_t,uint64_t,uint64_t,const struct sd64_key *,uint64_t);
/* Explicit file replacement keeps destination ID and increments its exact
 * revision. The prior destination remains selected until paired commit. */
enum pp64_status pp131_replace_begin_fenced(struct pp131_copy *,struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t,struct sfs64_inventory,const struct sd64_key *,uint64_t,uint64_t,uint64_t,const struct sd64_key *,uint64_t,uint64_t);
/* Trusted independent-volume constructor. Source map must be freshly
 * exported from the authenticated selected inode root. Caller retains
 * exclusive source/destination grants and workspaces through commit/cancel.
 * Copies the manifest into the cursor, never retains a scratch pointer. */
enum pp64_status pp131_cross_begin_fenced(struct pp131_copy *,struct bs_service *,const struct pp64_layout *,
 const uint8_t *,size_t,uint64_t,uint64_t,
 struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t,struct sfs64_inventory,const struct sd64_key *,uint64_t,uint64_t);
enum pp64_status pp131_cross_replace_begin_fenced(struct pp131_copy *,struct bs_service *,const struct pp64_layout *,
 const uint8_t *,size_t,uint64_t,uint64_t,
 struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,struct sfs64_run *,size_t,
 uint64_t,struct sfs64_inventory,const struct sd64_key *,uint64_t,uint64_t,uint64_t);
enum pp64_status pp131_copy_step(struct pp131_copy *,bool *);
enum pp64_status pp131_copy_commit(struct pp131_copy *,struct pp64_pair *);
enum pp64_status pp131_copy_cancel(struct pp131_copy *);
/* Guarded mkdir, rename/move, empty rmdir and unlink. File deletion
 * retires its map and name in one paired commit; no secure erase. The
 * exact sequence and revision must match. Directory revision is zero.
 * Caller supplies lifetime-unique IDs and serializes exclusive grants. */
enum pp64_status pp64_edit(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,
 uint64_t expected,const struct dc64_edit *,uint64_t revision,struct pp64_pair *);
/* Capsule state transaction: exchange two matched pairs of directory targets
 * without changing their keys, file maps or IDs. Rows are ordered live
 * settings, live data, staged settings, staged data. Staging parent is a
 * direct child of the live parent; caller proves its private ownership. */
enum pp64_status pp133_swap_state(struct bs_service *,const struct pp64_layout *,struct pp64_stream_workspace *,
 struct dc64_node *,size_t,struct sfs64_run *,size_t,uint64_t,const struct sd64_record [4],struct pp64_pair *);
/* Explicit recursive removal: directory records and file maps are filtered
 * from the same validated snapshot and published by one paired receipt.
 * No per-child unlink commits; old or complete new tree after recovery. */
enum pp64_status pp162_remove_tree(struct bs_service *,const struct pp64_layout *,
 struct pp64_stream_workspace *,struct dc64_node *,size_t,struct sfs64_run *,size_t,
 uint64_t,const struct sd64_record *,struct pp64_pair *);
/* id_floor=0 denotes legacy caller-allocated format. For a newly
 * provisioned ID-managed volume, nonzero floor is durable, root=1;
 * every creation must use floor+1. No fallback to an older ID receipt
 * on detected damage. This does not protect arbitrary image rollback. */
#ifdef STYLEFS_HOST_FORMAT
enum pp64_status pp64_provision_ids(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,struct pp64_pair *);
enum pp64_status pp64_provision(struct bs_service *,const struct pp64_layout *,struct pp64_workspace *,
 struct dc64_node *,size_t node_cap,struct sfs64_run *,size_t run_cap,struct pp64_pair *);
#endif
#endif
