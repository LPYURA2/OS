#ifndef STYLEOS_INITIAL_SETUP_132_H
#define STYLEOS_INITIAL_SETUP_132_H
#include <styleos/profile_session_132.h>
#include <styleos/system_preferences_132.h>
#include <styleos/stylefs_paged_volume64.h>
/* Trusted setup/login supervisor, serialized, protected unrestricted pool.
 * No additional completion flag: preferences + a ready administrator are
 * the durable truth. No automatic desktop admission or fallback account. */
enum os132_phase { OS132_NEW=1, OS132_RESUME, OS132_READY };
struct os132_state {
 struct po64_snapshot snapshot;
 enum os132_phase phase;
 bool has_preferences;
 struct sp132_preferences preferences;
 struct ac132_summary pending;
 /* Display previews from this exact successful probe, not an account limit. */
 uint64_t ready_count;
 struct ac132_summary preview[2];
};
enum po64_status os132_probe(struct po64_service *,struct os132_state *);
/* Submit only against the observed snapshot. Preferences are committed before
 * the pending first-admin record. On failure remount/probe explicitly; resume
 * requires the pending user's credentials and the already saved preferences.
 * No output on failure. Ready systems cannot be reinitialized by this API. */
enum po64_status os132_finish(struct po64_service *,struct po64_snapshot,
 struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct sp132_preferences *,
 const struct ac132_login *,struct ac132_identity *);
/* Supervisor-only progress code; no credentials, names or account data.
 * The reported stage identifies the operation that returned the status.
 * The optional stage output is independent of the identity result. */
enum os132_finish_stage {
 OS132_FINISH_VALIDATE=1, OS132_FINISH_PROBE, OS132_FINISH_SNAPSHOT,
 OS132_FINISH_PREF_READ, OS132_FINISH_PREF_COMMIT, OS132_FINISH_CREATE,
 OS132_FINISH_RESUME, OS132_FINISH_IDENTITY, OS132_FINISH_DONE
};
enum po64_status os132_finish_diagnose(struct po64_service *,struct po64_snapshot,
 struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct sp132_preferences *,
 const struct ac132_login *,struct ac132_identity *,enum os132_finish_stage *);
/* Login-screen admission for configured systems; use this instead of direct
 * ac132_enter_session from the future setup/login supervisor. Does not
 * grant administrative privileges or expose the trusted mount. */
enum po64_status os132_enter(struct po64_service *,struct usr_runtime *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct ac132_login *,uint32_t *);
/* Trusted welcome/lock screen selection. Enumerate only ready profiles using
 * a zero-based ready-account ordinal, without a fixed-size account array.
 * Selection is tied to the exact durable snapshot and account ID. */
struct os132_selection {
 struct po64_snapshot snapshot;
 uint64_t ordinal;
 struct ac132_summary account;
};
enum po64_status os132_select(struct po64_service *,struct po64_snapshot,uint64_t,struct os132_selection *);
/* Display-only selection from a successful supervisor probe of the same
 * live snapshot. Never substitutes for fresh authorization at entry/create. */
enum po64_status os132_select_probed(struct po64_service *,const struct os132_state *,uint64_t,struct os132_selection *);
/* locked_session=0 for welcome/switch; otherwise only that locked account
 * may enter. Never trust a display name supplied by the UI. No password
 * retained in a selection; caller wipes its input buffer after submission. */
enum po64_status os132_enter_selected(struct po64_service *,struct usr_runtime *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct os132_selection *,uint32_t locked_session,struct ac132_secret,uint32_t *);
/* Cold boot inspection: borrow an already authenticated device exclusively,
 * mount read-only, validate exact generation sequence and retire the mount
 * before publishing the phase. This is not a login or a grant to the UI.
 * Caller may use legacy engineering mode ONLY for OS132_NEW. On any failure
 * (including retirement) no output is published; do not expose Data. */
enum po64_status os132_boot_inspect(struct pv64_volume *,struct bs_service *,uint64_t generation,uint64_t owner,
 const struct pv64_geometry *,struct pp64_stream_workspace *,struct dc64_node *,size_t,
 struct sfs64_run *,size_t,uint64_t sequence,enum os132_phase *);
/* Supervisor admission predicate; no inferred account or fallback session. */
uint32_t os132_bound_session(const struct po64_service *,const struct usr_runtime *);
/* Shared initial setup field validation, no automatic choice of region or offset. */
bool os132_setup_region(const char *,uint8_t out[2]);
bool os132_setup_offset(const char *,int16_t *);
bool os132_setup_name(const char *);
/* Set-1 key with 0x400 shift bit; UTF-8 bytes for the supported RU/EN layouts. */
size_t os132_setup_key_utf8(unsigned key,bool russian,uint8_t out[3]);
/* Serialized supervisor transition. Logout refuses live process owners;
 * lock preserves them. All filesystem cursors must already be idle.
 * On a retirement error the session stays locked; never resume the old UI. */
enum po64_status os132_leave(struct pv64_volume *,struct usr_runtime *,bool logout,uint64_t *sequence,uint32_t *locked);
/* Terminal restart preparation. Caller has serialized all app/file work and
 * performed the platform's durable flush. Refuse any parked session or live
 * owner, including a process without a window. No power I/O in this module. */
enum po64_status os132_machine_ready(const struct pv64_volume *,const struct usr_runtime *);
enum po64_status os132_machine_retire(struct pv64_volume *,struct usr_runtime *);
/* Explicitly confirmed terminal operation. Caller guarantees all parked
 * shell state is clean; no live process owner may be terminated here. */
/* Preflight only: does not grant permission to retire live processes. */
enum po64_status os132_machine_storage_ready(const struct pv64_volume *,const struct usr_runtime *,bool allow_parked);
/* Exact optional shared-data mount admitted by the supervisor. Read-only
 * preflight; it must be closed before normal terminal retirement. */
enum po64_status os132_machine_storage_ready_extra(const struct pv64_volume *,const struct usr_runtime *,bool allow_parked,const struct pv64_volume *);
enum po64_status os132_machine_ready_confirmed(const struct pv64_volume *,const struct usr_runtime *,bool allow_parked);
enum po64_status os132_machine_retire_confirmed(struct pv64_volume *,struct usr_runtime *,bool allow_parked);
/* Account creation from the signed-in selection screen requires a fresh
 * administrator selection and reauthentication, not a UI-supplied role. */
enum po64_status os132_create_selected(struct po64_service *,struct usr_runtime *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct os132_selection *,struct ac132_secret,const struct ac132_login *,enum ac132_role,struct ac132_identity *);
#endif
