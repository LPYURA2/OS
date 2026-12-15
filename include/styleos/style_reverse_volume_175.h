#ifndef STYLEOS_STYLE_REVERSE_VOLUME_175_H
#define STYLEOS_STYLE_REVERSE_VOLUME_175_H
#include <styleos/style_reverse_history_173.h>
#include <styleos/pool_boot_context_130.h>
#include <styleos/installed_disk.h>
#include <styleos/rtc_decode.h>
/* This adapter consumes the EXISTING authenticated installed-pool
 * admission, not a new disk authenticator. Inputs are owned by the
 * serialized supervisor (never from an app or a disk record alone).
 * GPT identity is stable across remount/reboot, not cryptographic proof
 * against a cloned physical disk. No support for independent media yet. */
struct rev175_volume_id {uint64_t hi,lo;};
static inline bool rev175_equal(const uint8_t *a,const uint8_t *b){
 unsigned diff=0;for(unsigned i=0;i<16;++i)diff|=a[i]^b[i];return !diff;
}
static inline enum po64_status rev175_bind_system(struct po64_service *fs,struct po64_snapshot at,
 const struct pg130_boot_context *ctx,const uint8_t disk_id[16],uint64_t sectors,
 const struct installed_part *data,const struct installed_part *control,const struct pv64_geometry *geo,
 uint64_t generation,const void *backend_context,struct rev175_volume_id *out){
 if(!fs||!disk_id||!data||!control||!geo||!out||!generation||!pg130_context_shape(ctx))return PO64_INVALID;
 if(!po64_snapshot_available(fs,at)||at.sequence<ctx->fs_sequence)return PO64_STALE;
 if(!fs->writable||fs->hold_count||!fs->block)return PO64_DENIED;
 if(sectors!=ctx->disk_sectors||data->first!=ctx->pool_first||data->sectors!=ctx->pool_sectors||
    !control->first||!control->sectors||control->first>=data->first||control->sectors>data->first-control->first||
    !rev175_equal(disk_id,ctx->disk_id)||!rev175_equal(data->id,ctx->pool_id)||
    !rev175_equal(control->id,ctx->control_id))return PO64_STALE;
 if(geo->start>data->sectors||geo->sectors>data->sectors-geo->start||geo->sectors<2||
    geo->dir_sectors>geo->sectors-2||geo->inode_sectors>geo->sectors-2-geo->dir_sectors)return PO64_STALE;
 const struct pp64_layout *l=&fs->layout;
 const uint64_t n=geo->sectors-2-geo->dir_sectors-geo->inode_sectors;
 if(!n||!geo->data_start||geo->data_start>=n||l->dir_sectors!=geo->dir_sectors||
    l->inode_sectors!=geo->inode_sectors||l->data_sectors!=n||l->data_start!=geo->data_start)return PO64_STALE;
 struct bs_service *b=fs->block;if(b->busy)return PO64_BUSY;
 const uint64_t tokens[]={l->receipt,l->dir,l->inode,l->data};
 const uint64_t starts[]={geo->start,geo->start+2,geo->start+2+geo->dir_sectors,geo->start+2+geo->dir_sectors+geo->inode_sectors};
 const uint64_t lengths[]={2,geo->dir_sectors,geo->inode_sectors,n};
 for(unsigned i=0;i<4;++i){
  const struct bs_grant *found=0;
  if(!tokens[i])return PO64_STALE;
  for(unsigned j=0;j<bs_grant_capacity(b);++j){
   const struct bs_grant *g=bs_grant_at(b,j);
   if(g->token==tokens[i]){if(found)return PO64_CORRUPT;found=g;}
  }
  if(!found||found->owner!=l->owner||found->generation!=generation||
     found->start!=starts[i]||found->length!=lengths[i]||
     found->rights!=(BS_READ|BS_WRITE)||found->device>=bs_device_capacity(b))return PO64_STALE;
  const struct bs_device *d=bs_device_at(b,found->device);
  if(d->generation!=generation||d->backend.context!=backend_context||d->backend.sectors!=data->sectors||
     !d->backend.writable||d->backend.system_media)return PO64_STALE;
  if(d->recovery)return PO64_UNCERTAIN;
 }
 *out=(struct rev175_volume_id){rev169_get(ctx->pool_id,8),rev169_get(ctx->pool_id+8,8)};return PO64_OK;
}
static inline enum po64_status rev175_summary_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *binding,struct po64_snapshot at,void *opaque){
 return rev173_scan(fs,u,at,binding->account,binding->profile,opaque);
}
/* Existing protected catalog excursion, read-only callback. Caller must
 * park brokers BEFORE calling and rebind/retire EVERY old scope afterwards,
 * including failure; never expose the unrestricted mount. */
static __attribute__((noinline,unused)) enum po64_status rev175_scoped_summary(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *binding,struct po64_snapshot at,struct rev173_summary *out){
 if(!out)return PO64_INVALID;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 struct rev173_summary result;
 enum po64_status rc=sp133_catalog_scoped_query(fs,u,binding,at.sequence,rev175_summary_query,&result);
 if(rc==PO64_OK)*out=result;
 return rc;
}
/* Dedicated mutation entry points on the existing authenticated gate.
 * Caller owns exclusive parked brokers and a freshly admitted volume ID;
 * no arbitrary callback or untrusted application pointer is accepted.
 * Known pending history returns BUSY with profile retained, real uncertain
 * publication retires the mount. Rebind every scope after return. */
enum po64_status rev177_scoped_move(struct po64_service *,const struct usr_runtime *,
 const struct sp133_catalog_binding *,struct po64_snapshot,struct rev175_volume_id,
 const struct po64_row *,const struct sd64_key *);
/* Retain a regular file under the operation's private system key. The
 * original identity and bytes remain intact; normal latest undo restores it.
 * Same trusted admission/rebind contract as rev177_scoped_move. */
enum po64_status reverse_scoped_retain_file(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct po64_row *);
/* Dated variants remain supervisor-only. A nonzero timestamp must come
 * from a trusted UTC clock at the operation admission, never an application
 * or file timestamp. Zero deliberately preserves the undated route. */
enum po64_status reverse_scoped_move_at(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct po64_row *,
    const struct sd64_key *, uint64_t created_at);
enum po64_status reverse_scoped_retain_file_at(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct po64_row *, uint64_t created_at);
enum po64_status reverse_scoped_record_barrier_at(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t created_at);
enum po64_status rev177_scoped_undo(struct po64_service *,const struct usr_runtime *,
 const struct sp133_catalog_binding *,struct po64_snapshot,struct rev175_volume_id,uint64_t expected);
/* Persist a conservative undo boundary BEFORE an unsupported mutation.
 * A failed/cancelled mutation may leave the boundary; never remove it
 * without proof. The caller must order it with actual ordinary actions. */
/* Reports a policy-authorized no-write boundary only after the protected
 * excursion has completed. The caller must still verify restricted rebind. */
enum po64_status reverse_scoped_boundary(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t created_at, bool *history_disabled);
enum po64_status reverse_scoped_record_barrier(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id);
/* Reclaim one exact retained file whose operation is already behind the
 * durable undo boundary. No new boundary, no live-history removal.
 * The successful receipt reports logical payload bytes, not free sectors.
 * Caller must park brokers, authenticate the volume and rebind scopes. */
enum po64_status reverse_scoped_reclaim_expired(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t operation, uint64_t *payload_bytes);
/* Confirm an exact reviewed history tail, then clear it durably before
 * freeing any payload. A clear marker preserves monotonic operation IDs.
 * Cleanup removes one retired record per supervisor step; END means done. */
enum po64_status reverse_scoped_clear_history(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t expected_last, bool confirmed,
    uint64_t *clear_id);
enum po64_status reverse_scoped_clear_step(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t clear_id, uint64_t *payload_bytes);
/* Exact logical payload accounting, separate from allocator free sectors.
 * Pending data is never counted as eligible for cleanup. Read-only gate. */
struct reverse_storage_usage {
    uint64_t retained_files, retained_bytes, expired_bytes, pending_bytes;
    uint64_t history_entries, journal_records, journal_bytes;
    uint64_t clear_id, cleanup_records, free_sectors;
};
enum po64_status reverse_scoped_storage_usage(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, struct reverse_storage_usage *);
/* Read one newest-first history entry for the trusted management UI.
 * Both reviewed IDs and the current snapshot must match. A candidate is
 * only the latest committed entry on the admitted volume with no pending
 * operation; the undo provider must still verify the actual file state.
 * Internal record only: never serialize protected keys to applications.
 * Caller parks brokers and rebinds every scope after the gate returns. */
struct reverse_history_entry {
    struct rev169_record record;
    bool undo_candidate;
};
enum po64_status reverse_scoped_history_entry(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t expected_last, uint64_t expected_clear,
    uint64_t newest_offset, struct reverse_history_entry *);
/* Presentation-only data for the existing management interface. No
 * filesystem keys, object IDs, profile IDs or protected path components.
 * Names are length-delimited; render as literal text, never markup.
 * A generic boundary does not identify which unsupported action occurred. */
enum reverse_display_kind {
    REVERSE_DISPLAY_FILE_ACTION,
    REVERSE_DISPLAY_MOVE,
    REVERSE_DISPLAY_DELETE,
    REVERSE_DISPLAY_BOUNDARY,
};
/* Actual retained-file availability is distinct from the historical
 * COMMITTED phase. An older deletion may have been recovered or reclaimed. */
enum reverse_retained_state {
    REVERSE_RETAINED_NOT_APPLICABLE,
    REVERSE_RETAINED_MISSING,
    REVERSE_RETAINED_AVAILABLE,
    REVERSE_RETAINED_NAME_CONFLICT,
    REVERSE_RETAINED_UNAVAILABLE,
};
enum { REVERSE_RECOVERY_NAME_MAX = 40 };
struct reverse_history_display {
    uint64_t id, bytes;
    enum rev169_phase phase;
    enum reverse_display_kind kind;
    enum reverse_retained_state retained_state;
    bool undo_candidate;
    uint16_t before_length, after_length, recovery_length;
    uint8_t before_name[SD64_NAME], after_name[SD64_NAME];
    uint8_t recovery_name[REVERSE_RECOVERY_NAME_MAX];
};
/* Common read-only eligibility check for presentation and supervisor admission.
 * This is not authorization: the provider must still verify identity, policy,
 * current journal tail and destination before committing. */
static inline bool reverse_history_can_undo(const struct reverse_history_display *entry)
{
    return entry && entry->id && entry->undo_candidate &&
        entry->phase == REV169_COMMITTED &&
        (entry->kind == REVERSE_DISPLAY_MOVE ||
         (entry->kind == REVERSE_DISPLAY_DELETE &&
          entry->retained_state == REVERSE_RETAINED_AVAILABLE));
}

enum po64_status reverse_scoped_history_display(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, uint64_t expected_last, uint64_t expected_clear,
    uint64_t newest_offset, struct reverse_history_display *);
/* Internal controller review, never a public application capability.
 * Sequence changes invalidate a review even if the history tail ID did
 * not change (for example after undo). A remount alone does not. */
struct reverse_management_review {
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    uint64_t sequence, last_id, clear_id;
};
static inline bool reverse_management_review_matches(
    const struct reverse_management_review *review,
    const struct sp133_catalog_binding *binding, struct rev175_volume_id volume,
    uint64_t sequence)
{
    return review && binding && sequence && review->sequence == sequence &&
        review->binding.account == binding->account &&
        review->binding.profile == binding->profile &&
        review->binding.session == binding->session &&
        review->binding.epoch == binding->epoch &&
        review->volume.hi == volume.hi && review->volume.lo == volume.lo;
}
/* Explicit recovery of a retained deletion with an occupied original name.
 * The reviewed destination must be absent and in the original directory.
 * This is a new non-undoable action, not a way to skip the undo boundary.
 * A durable barrier precedes the atomic same-volume move; an interrupted
 * attempt may leave that barrier, but never overwrites a live file.
 * Trusted controller only; park and rebind all brokers as for other gates. */
enum po64_status reverse_reviewed_recover_as(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct reverse_management_review *,
    uint64_t operation, const struct sd64_key *destination, bool confirmed);

/* Confirm only the reviewed history, and advance a previously confirmed
 * cleanup by one durable record. Refresh the review after every success.
 * No background policy or automatic cleanup is installed by these APIs. */
enum po64_status reverse_reviewed_clear(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct reverse_management_review *,
    bool confirmed, uint64_t *clear_id);
enum po64_status reverse_reviewed_clear_step(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, const struct reverse_management_review *,
    uint64_t *payload_bytes);
/* Protected, per-profile preference. Missing record preserves the current
 * unlimited-history default. Setting a preference does not itself delete
 * data or activate a recorder; activation/expiry are separate lifecycle
 * operations. No policy is exposed through application IPC. */
enum reverse_retention_mode {
    REVERSE_RETENTION_UNLIMITED = 1,
    REVERSE_RETENTION_WEEK = 2,
    REVERSE_RETENTION_DISABLED = 3,
};
static inline bool reverse_retention_valid(enum reverse_retention_mode mode)
{
    return mode == REVERSE_RETENTION_UNLIMITED ||
           mode == REVERSE_RETENTION_WEEK ||
           mode == REVERSE_RETENTION_DISABLED;
}
/* Zero timestamps are unknown, not old. A backwards clock must never
 * expire an entry. Callers must establish clock trust before using this
 * pure predicate; it is not permission to reclaim a journal record. */
static inline bool reverse_retention_expired(enum reverse_retention_mode mode,
                                             uint64_t created, uint64_t now)
{
    return mode == REVERSE_RETENTION_WEEK && created && now >= created &&
           now - created >= UINT64_C(7) * 24 * 60 * 60;
}
/* Pure conversion; UTC authority is established by the supervisor, not
 * inferred from valid calendar fields or a local display offset. A clock
 * value of zero is reserved for unknown history dates. No output on refusal. */
static inline bool reverse_calendar_to_utc_seconds(
    const struct rtc_calendar_132 *calendar, bool trusted_utc, uint64_t *out)
{
    if (!calendar || !out || !trusted_utc || calendar->year < 1970 ||
        calendar->year > 9999 || calendar->month < 1 || calendar->month > 12 ||
        !calendar->day || calendar->hour > 23 || calendar->min > 59 ||
        calendar->sec > 59) {
        return false;
    }
    const unsigned year = calendar->year;
    const unsigned prior = year - 1;
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    static const uint16_t month_start[] = {
        0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365
    };
    const unsigned month = calendar->month;
    const unsigned length = month_start[month] - month_start[month - 1] +
                            (unsigned)(month == 2 && leap);
    if (calendar->day > length) {
        return false;
    }
    const unsigned leap_days = prior / 4 - prior / 100 + prior / 400 - 477;
    const uint64_t days = (uint64_t)(year - 1970) * 365 + leap_days +
                          month_start[month - 1] +
                          (unsigned)(month > 2 && leap) + calendar->day - 1;
    const uint64_t seconds = days * UINT64_C(86400) +
        (uint64_t)calendar->hour * 3600 + (uint64_t)calendar->min * 60 +
        calendar->sec;
    if (!seconds) {
        return false;
    }
    *out = seconds;
    return true;
}
enum po64_status reverse_scoped_retention_get(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    enum reverse_retention_mode *);
enum po64_status reverse_scoped_retention_set(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    enum reverse_retention_mode expected, enum reverse_retention_mode desired,
    bool confirmed);
/* Read-only expiry review, not deletion authority. The eligible interval
 * is a contiguous prefix of visible history. Unknown dates and other
 * volumes stop that prefix; any pending record or contradictory clock
 * ordering prevents a successful review. The caller must establish UTC
 * trust before requesting one. Recheck all facts before any future commit. */
struct reverse_expiry_review {
    struct reverse_management_review history;
    uint64_t now, through_id, eligible_count;
};
enum po64_status reverse_scoped_expiry_review(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, bool trusted_utc, uint64_t now,
    struct reverse_expiry_review *);
/* Revalidate an exact review at the current trusted UTC time and publish
 * one durable prefix boundary. It does not erase payloads; the existing
 * bounded clear-step route can resume reclamation using the returned ID. */
enum po64_status reverse_scoped_expiry_commit(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, bool trusted_utc, uint64_t now,
    const struct reverse_expiry_review *, uint64_t *retired_through);
/* One serialized weekly maintenance operation: either publish an expiry
 * boundary or reclaim one already retired record. No manual-clear resume,
 * no action outside WEEK mode, no trust in application-supplied time.
 * The caller still owns clock admission and broker parking/rebind. */
struct reverse_maintenance_result {
    uint64_t retired_through, reclaimed_bytes;
    bool boundary_published;
};
enum po64_status reverse_scoped_weekly_step(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    struct rev175_volume_id, bool trusted_utc, uint64_t now,
    struct reverse_maintenance_result *);
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Trusted desktop-only entries. Not application syscalls. */
/* Internal installed adapter; no scheduling or clock authority is implied. */
enum po64_status s133_reverse_weekly_maintenance(
    bool trusted_utc, uint64_t now, struct reverse_maintenance_result *);
enum po64_status s133_reverse_summary(struct rev175_volume_id *,struct rev173_summary *);
enum po64_status s133_reverse_undo(uint64_t expected);
enum po64_status s133_reverse_management_review(
    struct reverse_management_review *, struct reverse_storage_usage *);
enum po64_status s133_reverse_management_policy(
    const struct reverse_management_review *, enum reverse_retention_mode *);
enum po64_status s133_reverse_management_set_policy(
    const struct reverse_management_review *, enum reverse_retention_mode expected,
    enum reverse_retention_mode desired, bool confirmed);
enum po64_status s133_reverse_management_entry(
    const struct reverse_management_review *, uint64_t newest_offset,
    struct reverse_history_display *);
/* Trusted shell chord. Capture the latest operation in a fresh authenticated
 * review, then use the same guarded mutation as the Management controller. */
enum po64_status s133_reverse_global_undo(void);
/* Trusted UI: only an exact reviewed latest committed move or retained deletion. */
enum po64_status s133_reverse_management_restore(
    const struct reverse_management_review *, uint64_t expected_id);
enum po64_status s133_reverse_management_recover_as(
    const struct reverse_management_review *, uint64_t expected_id,
    const uint8_t *name, uint16_t length);
enum po64_status s133_reverse_management_clear(
    const struct reverse_management_review *, bool confirmed, uint64_t *clear_id);
enum po64_status s133_reverse_management_clear_step(
    const struct reverse_management_review *, uint64_t *payload_bytes);
#endif
#endif
