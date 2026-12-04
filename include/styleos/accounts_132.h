#ifndef STYLEOS_ACCOUNTS_132_H
#define STYLEOS_ACCOUNTS_132_H
#include <styleos/stylefs_paged_object64.h>
/* Trusted, serialized account supervisor only. No direct CPL3 entry point.
 * System/Accounts and Data/Users must be protected from untrusted edits.
 * Until that ACL and the authentication UI are wired, do NOT enable this
 * module in the installed guest. */
enum { AC132_NAME_MAX=128, AC132_PASSWORD_MAX=1024, AC132_WORK_BYTES=64*1024*1024 };
enum ac132_role { AC132_STANDARD=1, AC132_ADMIN=2 };
struct ac132_secret {const uint8_t *bytes; size_t length;};
struct ac132_login {const char *name; struct ac132_secret password;};
struct ac132_identity {uint64_t account_id,profile_id; enum ac132_role role; bool has_password;};
/* Caller supplies exclusively owned aligned scratch and real trusted entropy.
 * No fallback PRNG. Passwordless local accounts need no entropy or scratch.
 * Caller must wipe its input buffers after use. */
struct ac132_crypto {void *work; size_t work_bytes; bool (*entropy)(void *,uint8_t *,size_t);void *ctx;};
/* One trusted gate per local authentication broker, not one per user/app.
 * Monotonic milliseconds, not wall time. Reboot resets this in-memory gate. */
struct ac132_gate {uint64_t last_ms,until_ms; unsigned failures; bool used;};
/* NULL actor: first account only, administrator. Later creation requires
 * reauthentication of a complete administrator. A durable pending record
 * is not a login; resume verifies the pending account's own credentials.
 * On any storage failure, stop and recover/remount before explicit resume. */
enum po64_status ac132_create(struct po64_service *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct ac132_login *actor,const struct ac132_login *new_user,
 enum ac132_role,struct ac132_identity *);
enum po64_status ac132_resume(struct po64_service *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct ac132_login *,struct ac132_identity *);
enum po64_status ac132_authenticate(struct po64_service *,struct ac132_gate *,uint64_t,
 const struct ac132_crypto *,const struct ac132_login *,struct ac132_identity *);
/* No password or verifier is returned. Output unchanged on failure. */
/* Trusted login/setup enumeration at exact snapshot; never returns secrets. */
struct ac132_summary {struct ac132_identity identity; bool ready; char name[AC132_NAME_MAX+1];};
enum po64_status ac132_list(struct po64_service *,struct po64_snapshot,uint64_t,struct ac132_summary *);
/* Trusted synchronous scan. No caller-supplied root IDs, secrets, or
 * grants. Visitor receives a borrowed summary, must not reenter storage.
 * Stage aggregate results and publish only after PO64_OK. */
typedef bool (*ac132_visitor)(void *,const struct ac132_summary *);
enum po64_status ac132_scan(struct po64_service *,struct po64_snapshot,ac132_visitor,void *);
/* Compose into an already validated unrestricted read view. All lookups
 * and record reads use this view's exact snapshot; no alternate filesystem
 * or snapshot may be passed. Publish only after outer view succeeds. */
enum po64_status ac132_scan_view(struct po132_view *,ac132_visitor,void *);
/* Reauthenticate own account; empty replacement removes password. */
enum po64_status ac132_change_password(struct po64_service *,struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct ac132_login *,struct ac132_secret);
/* Reauthenticate admin, verify target ID, preserve last ready admin. Runtime
 * must invalidate cached privilege decisions before admitting commands. */
enum po64_status ac132_change_role(struct po64_service *,struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct ac132_login *,const char *,uint64_t,enum ac132_role);
#endif
