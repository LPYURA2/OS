#ifndef STYLEOS_CAPSULE_SESSION_133_H
#define STYLEOS_CAPSULE_SESSION_133_H
#include <styleos/style_capsule_restore_133.h>
#include <styleos/style_capsule_review_133.h>
#include <styleos/native_tea_session_133.h>
/* Supervisor-owned, noncopyable pending review. Zero-initialize before first
 * use; serialize prepare/commit/cancel with authenticated session and storage.
 * All buffers and callbacks are trusted, disjoint, and nonreentrant. No raw
 * user pointers or transferable authority. UI must show exact reviewed data
 * scope and every package before granting consent. A commit attempt consumes
 * the ticket, including refusal; a fresh review is required to retry. */
struct sc133_restore_ticket {
 struct nas133_binding actor;
 struct po64_snapshot snapshot;
 struct sd64_key dest;
 uint64_t total;
 uint8_t key[32];
 struct sc133_manifest manifest;
 bool pending,install;
};
enum po64_status sc133_prepare_restore(struct po64_service *,const struct usr_runtime *,const struct sd64_key *,
 sc133_read,void *,uint64_t,const uint8_t[32],uint8_t *,size_t,
 struct sc133_package_review *,size_t,struct sc133_package_list *,
 bool (*)(void *),void *,struct sc133_restore_ticket *);
void sc133_cancel_restore(struct sc133_restore_ticket *);
enum po64_status sc133_commit_restore(struct po64_service *,const struct usr_runtime *,struct sc133_restore_ticket *,
 sc133_read,void *,uint8_t *,size_t,bool,bool (*)(void *),void *,struct po64_row *);
/* Separate install consent; cannot be used for ordinary tree restore.
 * Commit uses the existing serialized protected-catalog remount. The source
 * must be supervisor-owned and independent of that mount. As with ordinary
 * installation, callers must rebind all file/UI contexts after remount. */
enum po64_status sc133_prepare_install(struct po64_service *,const struct usr_runtime *,
 sc133_read,void *,uint64_t,const uint8_t[32],uint8_t *,size_t,
 struct sc133_package_review *,size_t,struct sc133_package_list *,
 bool (*)(void *),void *,struct sc133_restore_ticket *);
enum po64_status sc133_commit_install(struct po64_service *,const struct usr_runtime *,struct sc133_restore_ticket *,
 sc133_read,void *,uint8_t *,size_t,bool,bool (*)(void *),void *);
/* Private export of exact installed packages and explicitly selected profile
 * files and directory metadata. No recursive collection or automatic secret/
 * permission collection. First package is primary, then selected dependencies.
 * Each selection has an exact profile-relative path (null/zero is allowed
 * only for a direct child of the profile). Directory records contain no data;
 * every intermediate directory must precede its children in the same area.
 * The caller owns immutable selections/paths, independent staging and key.
 * All callbacks must be private, nonreentrant and independent of this mount.
 * Consent covers the complete list, destination and key, not package identity
 * alone. On failure discard staging, never treat it as a valid result.
 * Caller quiesces/rebinds normal contexts as for nas133_load. */
struct sc133_export_file {enum nac133_area area;struct po64_row row;const uint8_t *path;size_t path_bytes;};
/* Logical size from immutable selected metadata, not authenticated catalog
 * admission, consent or disk reservation. Export still validates sources. */
struct sc133_export_measurement {uint64_t records,payload_bytes,archive_bytes,package_scratch;};
enum po64_status sc133_export_measure(const struct nas133_entry *,size_t,
 const struct sc133_export_file *,size_t,bool,struct sc133_export_measurement *);
struct sc133_export_stage {void *storage,*authority;
 bool (*write)(void *,uint64_t,const uint8_t *,size_t);sc133_read read;
 bool (*sign)(void *,const uint8_t[SC133_SIGNED],uint8_t[64]);bool (*cancel)(void *);};
enum po64_status sc133_export_installed(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct nas133_entry *,size_t,const struct sc133_export_file *,size_t,const struct sc133_export_stage *,
 const uint8_t[32],uint8_t *,size_t,bool,struct sc133_manifest *);
/* Portable export generates a fresh, one-use Ed25519 key from trusted entropy,
 * wipes its secret on every exit and embeds only the public key. The key is
 * integrity evidence, not a publisher identity; no secret is persisted or
 * copied to the receiving machine. Storage must still be independent and
 * unpublished. The caller must display origin as unknown unless separately
 * authenticated. No signing callback from the caller is used. */
enum po64_status sc133_export_installed_portable(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct nas133_entry *,size_t,const struct sc133_export_file *,size_t,const struct sc133_export_stage *,
 bool (*)(void *,uint8_t *,size_t),void *,uint8_t *,size_t,bool,struct sc133_manifest *,uint8_t[32]);
/* Same-volume portable export to an ordinary file, no archive-sized RAM or
 * second drive. Only trusted, exclusive supervisor; destination, sources,
 * consent, entropy and cancellation are bound to one authenticated session.
 * Uses temporary free sectors and a fenced atomic copy, so disk space for
 * two copies is needed until commit. No overwrite; no raw user grants. */
enum po64_status sc133_export_disk_portable(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct sd64_key *,const struct nas133_entry *,size_t,const struct sc133_export_file *,size_t,
 struct nas133_job_memory,bool (*)(void *,uint8_t *,size_t),void *,bool (*)(void *),void *,uint8_t *,size_t,bool,struct po64_row *);
/* Private selection and export of state from an admitted .tea, whether a
 * direct install or the primary of a restored bundle. Explicitly selected
 * relative paths only; provider/UI must exclude secrets and permissions.
 * Row metadata is private and grants no authority. Each query remounts;
 * caller captures the final snapshot after all queries, quiesces/rebinds.
 * The disk export re-resolves all paths and exact revisions under the
 * protected mount; no executable, package scratch or whole-archive RAM.
 * Schema 1, exact package digest; no cross-version migration or overwrite. */
enum po64_status nas133_state_export_page(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,struct po64_row *,size_t,size_t *);
enum po64_status nas133_state_export_row(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,
 enum nac133_area,const uint8_t *,size_t,struct po64_row *);
enum po64_status sc133_export_state_disk(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct sd64_key *,const struct nas133_entry *,const struct sc133_export_file *,size_t,
 struct nas133_job_memory,bool (*)(void *,uint8_t *,size_t),void *,bool (*)(void *),void *,bool,struct po64_row *);
/* Private selected-file import. Read through the current scoped grant, then
 * keep a stable copy independent of the protected catalog remount. Allocation
 * is resource-sized; a whole archive must fit the supplied private allocator.
 * Initialize to zero, never copy a live ticket. All spans, allocator callbacks
 * and key are trusted/disjoint; the caller owns the exact local consent UI.
 * No application authority or trust in a filename/extension is implied. */
struct sc133_file_ticket {
 struct sc133_restore_ticket review;
 struct po64_row source;
 struct nas133_job_memory memory;
 uint8_t *stage;
 size_t bytes;
};
enum po64_status sc133_prepare_file_install(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct nas133_job_memory,const uint8_t[32],uint8_t *,size_t,struct sc133_package_review *,size_t,
 struct sc133_package_list *,bool (*)(void *),void *,struct sc133_file_ticket *);
void sc133_cancel_file_install(struct sc133_file_ticket *);
enum po64_status sc133_commit_file_install(struct po64_service *,const struct usr_runtime *,struct sc133_file_ticket *,
 uint8_t *,size_t,bool,bool (*)(void *),void *);
/* Independent sequential staging backend. Open creates a private empty object;
 * on failure it returns no handle. Append must write exact sequential bytes,
 * seal completes the object, read provides exact random-access bytes. Discard
 * retires the object on every terminal path. All callbacks are trusted,
 * serialized, non-reentrant and must not use the source/catalog mount. This
 * API does not provide a production disk allocator or persistent key store.
 * No whole-archive allocation; ordinary individual package review still
 * needs the supplied package scratch. Zero-initialize and never copy tickets. */
struct sc133_stream_storage {
 void *ctx;
 enum po64_status (*open)(void *,uint64_t,void **);
 bool (*append)(void *,uint64_t,const uint8_t *,size_t);
 bool (*seal)(void *,uint64_t);
 sc133_read read;
 void (*discard)(void *);
};
struct sc133_stream_ticket {
 struct sc133_restore_ticket review;
 struct po64_row source;
 struct sc133_stream_storage storage;
 void *stage;
 uint64_t bytes;
};
enum po64_status sc133_prepare_stream_install(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct sc133_stream_storage,const uint8_t[32],uint8_t *,size_t,struct sc133_package_review *,size_t,
 struct sc133_package_list *,bool (*)(void *),void *,struct sc133_stream_ticket *);
void sc133_cancel_stream_install(struct sc133_stream_ticket *);
enum po64_status sc133_commit_stream_install(struct po64_service *,const struct usr_runtime *,struct sc133_stream_ticket *,
 uint8_t *,size_t,bool,bool (*)(void *),void *);
/* Private read-only source from the exact scoped file map. The original
 * remains allocated; the serialized catalog transaction modifies only the
 * protected catalog tree. Same service, grants, snapshot and user epoch
 * are required before commit. No source modification or user dispatch during
 * commit. Full CRC on prepare and signed-payload verification on commit.
 * Zero initialize; ticket, cursor and scratch spans must be trusted, private,
 * and disjoint. No public raw reader, additional disk or archive-sized buffer. */
struct sc133_disk_ticket {
 struct sc133_restore_ticket review;
 struct po64_row source;
 struct po64_service *service;
 struct bs_service *block;
 struct pp64_layout layout;
 size_t map_bytes;
 uint8_t map[IP64_MAP_MAX];
};
enum po64_status sc133_prepare_disk_install(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct pp96_reader *,const uint8_t[32],uint8_t *,size_t,struct sc133_package_review *,size_t,
 struct sc133_package_list *,bool (*)(void *),void *,struct sc133_disk_ticket *);
/* Explicit unknown-origin review only. The embedded key is copied into the
 * exact pending review; do not mark it trusted or approve automatically.
 * Pinned callers keep using sc133_prepare_disk_install with an expected key. */
enum po64_status sc133_prepare_portable_disk_install(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct pp96_reader *,uint8_t *,size_t,struct sc133_package_review *,size_t,struct sc133_package_list *,
 bool (*)(void *),void *,struct sc133_disk_ticket *);
void sc133_cancel_disk_install(struct sc133_disk_ticket *);
enum po64_status sc133_commit_disk_install(struct po64_service *,const struct usr_runtime *,struct sc133_disk_ticket *,
 uint8_t *,size_t,bool,bool (*)(void *),void *);
/* Supervisor-owned resource-sized review for an ordinary v2 file. A
 * stable private row array remains available until commit/cancel; scratch is
 * released after review, reacquired for commit. All callbacks trusted and
 * nonreentrant. This is not a user-facing permission. Cancel at epoch change.
 * The inventory stores exact authenticated names, including all directory
 * records. A user interface must review every entry before approval. */
struct sc133_managed_install {
 struct sc133_disk_ticket disk;struct nas133_job_memory memory;
 struct sc133_shape shape;struct sc133_package_list list;
 struct sc133_package_review *rows;size_t row_bytes,scratch_bytes;
 struct sc133_record_review *records;uint8_t *names;size_t record_bytes,name_bytes;
};
enum po64_status sc133_prepare_managed_install(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct pp96_reader *,struct nas133_job_memory,bool (*)(void *),void *,struct sc133_managed_install *);
void sc133_cancel_managed_install(struct sc133_managed_install *);
/* No IO: verify the pending ticket still belongs to the active scoped mount. */
bool sc133_managed_live(struct po64_service *,const struct usr_runtime *,const struct sc133_managed_install *);
enum po64_status sc133_commit_managed_install(struct po64_service *,const struct usr_runtime *,struct sc133_managed_install *,bool,bool (*)(void *),void *);
/* State-only review for an already admitted flat package (schema 1).
 * Reader is a private source independent of the protected remount. The target
 * must be resolved by a trusted provider, not selected by filename or title.
 * NULL target discovers the authenticated declared identity for UI review;
 * this is NOT provider admission. Commit independently resolves the exact
 * installed package and rejects unavailable or conflicting state.
 * Owns exact review metadata only, sized by an authenticated stream. Cancel
 * on session/snapshot retirement. Commit consumes the ticket on every path;
 * callers quiesce/rebind exactly as for ordinary installation. No user ABI. */
struct sc133_state_ticket {
 struct nas133_binding actor;struct po64_snapshot snapshot;
 struct po64_service *service;struct sc133_state_manifest manifest;
 struct nas133_job_memory memory;uint64_t total;uint8_t key[32];
 struct sc133_record_review *records;uint8_t *names;size_t record_bytes,name_bytes;
 bool pending;
};
enum po64_status sc133_prepare_state_flat(struct po64_service *,const struct usr_runtime *,
 const struct sc133_state_target *,sc133_read,void *,uint64_t,struct nas133_job_memory,
 bool (*)(void *),void *,struct sc133_state_ticket *);
void sc133_cancel_state_flat(struct sc133_state_ticket *);
bool sc133_state_flat_live(struct po64_service *,const struct usr_runtime *,const struct sc133_state_ticket *);
enum po64_status sc133_commit_state_flat(struct po64_service *,const struct usr_runtime *,struct sc133_state_ticket *,
 sc133_read,void *,bool,bool (*)(void *),void *);
/* Scoped ordinary-file variant. The verified extent map remains private and
 * the source allocated through the serialized protected remount. A snapshot
 * change invalidates consent. No archive-sized stage, no raw client reader. */
struct sc133_state_disk_ticket {struct sc133_disk_ticket disk;struct sc133_state_ticket state;};
enum po64_status sc133_prepare_state_disk(struct po64_service *,const struct usr_runtime *,const struct po64_row *,
 struct pp96_reader *,const struct sc133_state_target *,struct nas133_job_memory,
 bool (*)(void *),void *,struct sc133_state_disk_ticket *);
void sc133_cancel_state_disk(struct sc133_state_disk_ticket *);
bool sc133_state_disk_live(struct po64_service *,const struct usr_runtime *,const struct sc133_state_disk_ticket *);
enum po64_status sc133_commit_state_disk(struct po64_service *,const struct usr_runtime *,struct sc133_state_disk_ticket *,
 bool,bool (*)(void *),void *);
/* Explicit conflict mode is part of the one-shot local confirmation. Old
 * callers retain EXACT behavior. No public SDK or implicit overwrite. */
enum po64_status sc133_commit_state_flat_policy(struct po64_service *,const struct usr_runtime *,struct sc133_state_ticket *,
 sc133_read,void *,enum sc133_state_policy,bool,bool (*)(void *),void *);
enum po64_status sc133_commit_state_disk_policy(struct po64_service *,const struct usr_runtime *,struct sc133_state_disk_ticket *,
 enum sc133_state_policy,bool,bool (*)(void *),void *);
/* Actual built-in Explorer preference provider, schema 1. Stable identity
 * independent of .tea digest or local disk. Explicit target only at review;
 * the generic catalog UI/commit must not grant this provider authority.
 * Export to private stage via existing signed envelope; caller owns durable
 * publication, key custody and cleanup. Import requires trusted supervisor
 * evidence that all target Explorer instances are closed (not user input),
 * exact one-shot review and the same authenticated scoped profile. */
extern const struct sc133_state_target sc133_explorer_target;
bool sc133_is_explorer_target(const struct sc133_state_target *);
enum po64_status sc133_export_explorer_preferences(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 struct nas133_job_memory,const struct sc133_export_ops *,const uint8_t[32],struct sc133_state_manifest *);
/* Publish only the saved Explorer appearance to an ordinary, new profile file. */
enum po64_status sc133_export_explorer_disk(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct sd64_key *,struct nas133_job_memory,bool (*)(void *,uint8_t *,size_t),void *,bool (*)(void *),void *,bool,struct po64_row *);
/* Deferred Explorer review contains identity and source metadata only, never consent,
 * an extent map or a grant. Reprepare from current disk after all instances exit. */
struct sc133_explorer_deferred {struct nas133_binding actor;struct po64_row source;uint8_t digest[64],key[32];bool pending;};
bool sc133_explorer_deferred_live(struct po64_service *,const struct usr_runtime *,const struct sc133_explorer_deferred *);
enum po64_status sc133_defer_explorer_state(struct po64_service *,const struct usr_runtime *,struct sc133_state_disk_ticket *,struct sc133_explorer_deferred *);
enum po64_status sc133_resume_explorer_state(struct po64_service *,const struct usr_runtime *,struct sc133_explorer_deferred *,struct pp96_reader *,struct nas133_job_memory,bool,struct sc133_state_disk_ticket *);
/* Read-only comparison of the authenticated incoming appearance and current
 * saved preferences. Output is valid only for this live ticket/snapshot. */
struct sc133_explorer_preview {uint32_t current,incoming;bool present;};
enum po64_status sc133_preview_explorer_state_disk(struct po64_service *,const struct usr_runtime *,struct sc133_state_disk_ticket *,struct sc133_explorer_preview *);
enum po64_status sc133_commit_explorer_state_disk(struct po64_service *,const struct usr_runtime *,struct sc133_state_disk_ticket *,
 enum sc133_state_policy,bool,bool,bool (*)(void *),void *);
#endif
