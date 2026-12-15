#ifndef STYLEOS_EXPLORER_QUEUE_112_H
#define STYLEOS_EXPLORER_QUEUE_112_H
#include <styleos/explorer_scope_111.h>
#include <styleos/explorer_volume_115.h>
/* Single supervisor-owned queue; no user addresses. Scope lifetime must
 * outlive request; close/reopen only when idle. Serial never reset.
 * Submit/take memory-only; pump may perform synchronous metadata I/O. */
enum { EX112_WIRE_BYTES=296, EX120_EDIT_BYTES=320, EX120_RECEIPT_BYTES=24 };
enum { EX127_PAGE_OP=7, EX127_PAGE_HEADER=32, EX127_PAGE_BYTES=EX127_PAGE_HEADER+PO64_PAGE_MAX*EX112_WIRE_BYTES };
/* Fixed concurrent admissions, with guarded reuse of a stale slot for
 * the same long-lived volume object and a fresh mount identity. */
enum { EX131_VOLUME_SELECT_OP=8, EX140_PREVIEW_OP=9, EX153_STATE_LOAD=10, EX153_STATE_SAVE=11, EX154_PLACES=12, EX160_LOOKUP=13, EX161_PATH=14, EX161_PATH_BYTES=336, EX153_STATE_BYTES=4096 };
/* Preview reads and verifies the whole bounded file before publishing a
 * slice. V1 requests a prefix; V2 uses the formerly reserved u32 offset.
 * No file handle, arbitrary path or unverified bytes escape. */
enum { EX140_REQUEST_BYTES=56, EX140_PREVIEW_MAX=256, EX140_VERIFY_MAX=4096 };
/* V3 verifies up to 64 KiB. Explicit V4 verification uses the same
 * sector-budgeted reader without that preview policy limit. Both retain
 * only 4 KiB and publish nothing before the whole-file CRC is verified. */
enum { EX151_PREFIX=4096, EX151_VERIFY_MAX=65536, EX151_PACKET_BYTES=40+EX151_PREFIX };

struct ex131_volume_slot {
 struct pv64_volume *volume;
 struct sfs64_run *scratch;
 uint64_t generation,mount,root;
 bool edit,recycled;
};
struct ex112_queue {
 struct ex111_scope scope;
 struct pv64_volume *volume; /* trusted visible volume; same object scope */
 struct sfs64_run *volume_ro_scratch;
 struct ex131_volume_slot volumes[EX115_VOLUME_MAX];
 unsigned volume_count,volume_selected;
 struct ex131_volume_slot *volume_heap;
 unsigned volume_capacity;
 struct bs_allocator volume_allocator;
 uint64_t serial,id,ordinal,select_mount;
 unsigned op,state;
 enum po64_status result;
 uint8_t wire[EX161_PATH_BYTES];
 uint8_t edit[EX161_PATH_BYTES];
 struct pp96_reader preview_reader;
 uint64_t preview_token,preview_seen;
 bool preview_cancel;
 /* Version 5: streamed BMP sampling, no full image allocation. */
 uint32_t image_width,image_height,image_offset,image_next,image_bpp;
 uint64_t image_stride;
 bool image_top;
 uint8_t preview_packet[EX151_PACKET_BYTES];
 struct po64_row rows[PO64_PAGE_MAX];
 size_t count;
 struct po131_tree tree;
 struct pp131_copy file;
 struct po131_cross cross;
 /* Exact source ticket captured from scoped COPY or regular-file CUT mark.
  * Never from caller-provided volume/parent/path or bare local ID. */
 struct {
  struct po64_row row;
  struct po64_snapshot at;
  uint64_t ordinal;
  unsigned slot,op;
  bool active;
 } cross_clip;
 bool cross_request,replace_request;
 bool file_request,file_staged,file_cancel;
 bool paused,pause_seen; /* queue-owned, not durable */
 bool search_poll; /* authenticated read-only application worker */
 struct po64_service *state_fs;
 uint64_t state_mount,state_parent,state_root,state_id,state_revision,state_container;
 bool state_loaded;
};
/* Private supervisor resume metadata, not a mount, grant, or app ABI. */
struct ex132_park {
 struct nf85_owner owner;
 uint64_t account,profile,state_id,state_revision;
 struct ex111_path path;
 unsigned volume_slot;
 uint64_t volume_identity; /* device identity, never an old grant or mount */
 bool edit_allowed,state_loaded,selected_edit;
};
/* Rebind only after a serialized, catalog-only transaction on the same personal volume. */
enum po64_status ex133_catalog_rebind(struct ex112_queue *,struct pv64_volume *,struct po64_snapshot);
enum po64_status ex132_capture(struct ex112_queue *,struct ex132_park *);
/* Restore only after a fresh authorized root/volume/state admission. */
enum po64_status ex132_restore(struct ex112_queue *,const struct ex132_park *);
enum po64_status ex112_submit(struct ex112_queue *,uint32_t,uint64_t,uint64_t,unsigned,uint64_t,uint64_t *);
/* Supervisor binds exact mounted volume after successful scoped admission. */
enum po64_status ex132_set_volume_allocator(struct ex112_queue *,struct bs_allocator);
enum po64_status ex117_bind_volume(struct ex112_queue *,struct pv64_volume *,struct sfs64_run *);
/* Supervisor only: append or recycle a stale nonselected, nonprimary slot
 * for the same volume object with a strictly newer mount and generation.
 * Recycled slots require a mount-bound select. No raw discovery/grants. */
enum po64_status ex156_submit_select(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
enum po64_status ex131_admit_volume(struct ex112_queue *,struct pv64_volume *,struct sfs64_run *,uint64_t,bool);
/* Submit copies exact validated command. No I/O or retained user address.
 * Operation 5 is edit; operation 6 is refresh via ordinary submit. */
enum po64_status ex120_submit_edit(struct ex112_queue *,uint32_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
enum po64_status ex140_submit_preview(struct ex112_queue *,uint32_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
/* Supervisor chooses a profile directory on the trusted primary volume.
 * State is untrusted metadata, never a path or capability supplied by the app. */
enum po64_status ex153_bind_state(struct ex112_queue *,uint64_t);
/* Supervisor-only portable preferences for the authenticated scoped profile.
 * Scratch is private EX153_STATE_BYTES storage. The caller serializes the
 * filesystem, authenticates the session and prevents concurrent Explorer
 * writers. Only the two actual appearance bits are exposed; local IDs and
 * history remain inside the target's existing record. No user ABI. */
enum po64_status ex153_portable_preferences(struct po64_service *,struct po64_snapshot,
 uint8_t *,uint32_t *,bool *);
enum po64_status ex153_apply_preferences(struct po64_service *,struct po64_snapshot,
 uint8_t *,uint32_t,bool,bool);
/* Legacy: bind the parent of the profile. Authenticated scope: bind the
 * exact admitted profile root; V2 places omit its inaccessible ancestors. */
enum po64_status ex154_bind_places(struct ex112_queue *,uint64_t);
/* Exact current-directory key query, canonical 320-byte packet. */
enum po64_status ex160_submit_lookup(struct ex112_queue *,uint32_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
/* 4 capture, 5 restore from admitted root, 6 follow one verified edge.
 * Restore/follow accept a locator, not a permission; packet is copied. */
enum po64_status ex161_submit_path(struct ex112_queue *,uint32_t,uint64_t,uint64_t,unsigned,const uint8_t *,size_t,uint64_t *);
enum po64_status ex154_submit_places(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t *);
enum po64_status ex153_submit_state(struct ex112_queue *,uint32_t,uint64_t,uint64_t,bool,const uint8_t *,size_t,uint64_t *);
/* Extract a pending same-volume move only from the copied, authenticated
 * edit packet. Request remains pending and unconsumed; no remount here.
 * Caller must revalidate exact request ID/owner and serialized admission
 * before committing, and must never fall back after an uncertain result. */
enum po64_status ex178_queue_plan(struct ex112_queue *,uint64_t,struct ex178_move_plan *);
/* Trusted outer supervisor only, no application entry. The callback
 * exclusively owns admission, protected commit, profile re-restriction
 * and rebind of all windows. A successful dispatch must never be followed
 * by an ordinary pump of that request. END only before invoking callback.
 * BUSY with an unchanged snapshot means deferred, not a terminal receipt. */
typedef enum po64_status (*explorer_tracked_move_handler)(void *,const struct ex178_move_plan *);
enum po64_status explorer_dispatch_tracked_move(struct ex112_queue *,uint64_t,explorer_tracked_move_handler,void *);

/* Candidate for an ordinary creation preceded by a durable undo boundary.
 * The synchronous supervisor callback records only the boundary and
 * restores every restricted scope. No application execution or queue
 * pumping may occur inside it. The original edit packet is never changed.
 * END means not a creation; BUSY means deferred only before publication.
 * history_disabled is an explicit trusted receipt, set only on success
 * after policy admission and a no-write restricted remount. */
typedef enum po64_status (*explorer_history_barrier_handler)(
    void *, struct nf85_owner, struct po64_snapshot, bool *history_disabled);
enum po64_status explorer_dispatch_barrier_create(
    struct ex112_queue *, uint64_t, explorer_history_barrier_handler, void *);
/* Supervisor scheduling adapter. A deferred tracked edit stays pending.
 * With a handler, only clipboard marks may fall back from the move planner
 * to the ordinary edit worker. Unsupported mutations are rejected until
 * a durable barrier route exists. Existing cursor owners and non-edit
 * requests keep their worker; do not activate this candidate in the
 * installed desktop until all mutation routes are covered. */
bool explorer_pump_with_tracking(struct ex112_queue *,
                                  explorer_tracked_move_handler, void *);
/* Extended candidate: independent trusted move and boundary callbacks.
 * The boundary callback must defer while other brokers cannot be parked;
 * unsupported mutations still fail closed. No installed activation. */
bool explorer_pump_with_history(struct ex112_queue *,
    explorer_tracked_move_handler, void *,
    explorer_history_barrier_handler, void *);
/* Opt-in retained-file route. The trusted move callback must understand
 * retain_file plans; directory deletion still uses the history boundary. */
bool explorer_pump_with_reverse(struct ex112_queue *,
    explorer_tracked_move_handler, void *,
    explorer_history_barrier_handler, void *);
bool ex112_pump(struct ex112_queue *);
enum po64_status ex112_take(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t,uint8_t *,size_t);
/* True for the exact live owner of a pending worker or its terminal
 * receipt. No I/O or state change. */
enum po64_status ex135_search_poll(struct ex112_queue *,uint32_t,uint64_t,uint64_t,bool);
bool ex131_poll_input(const struct ex112_queue *,uint32_t,uint64_t,uint64_t);
enum { EX131_PROGRESS_BYTES=40 };
enum po64_status ex131_progress(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t,uint8_t *,size_t);
enum po64_status ex131_cancel(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status ex131_pause(struct ex112_queue *,uint32_t,uint64_t,uint64_t,uint64_t,bool);
void ex112_discard(struct ex112_queue *); /* trusted process retirement; retains serial */
#endif
