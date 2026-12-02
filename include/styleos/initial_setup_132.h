#ifndef STYLEOS_INITIAL_SETUP_132_H
#define STYLEOS_INITIAL_SETUP_132_H
#include <styleos/profile_session_132.h>
#include <styleos/system_preferences_132.h>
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
};
enum po64_status os132_probe(struct po64_service *,struct os132_state *);
/* Submit only against the observed snapshot. Preferences are committed before
 * the pending first-admin record. On failure remount/probe explicitly; resume
 * requires the pending user's credentials and the already saved preferences.
 * No output on failure. Ready systems cannot be reinitialized by this API. */
enum po64_status os132_finish(struct po64_service *,struct po64_snapshot,
 struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct sp132_preferences *,
 const struct ac132_login *,struct ac132_identity *);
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
/* locked_session=0 for welcome/switch; otherwise only that locked account
 * may enter. Never trust a display name supplied by the UI. No password
 * retained in a selection; caller wipes its input buffer after submission. */
enum po64_status os132_enter_selected(struct po64_service *,struct usr_runtime *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct os132_selection *,uint32_t locked_session,struct ac132_secret,uint32_t *);
#endif
