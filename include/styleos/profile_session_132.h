#ifndef STYLEOS_PROFILE_SESSION_132_H
#define STYLEOS_PROFILE_SESSION_132_H
#include <styleos/accounts_132.h>
#include <styleos/user_session_runtime.h>
/* Trusted supervisor only. No raw mount/application access. Caller has
 * stopped interactive brokers and retired old requests before lock/remount.
 * Existing processes are preserved, but old volume receipts are invalid.
 * Open only on an unrestricted exclusive RW pool with no active session.
 * On success the same mount is irreversibly narrowed to the authenticated
 * profile, and the session is selected. On error do not expose the mount.
 * No administrative elevation follows from opening a session. */
enum po64_status ac132_enter_session(struct po64_service *,struct usr_runtime *,
 struct ac132_gate *,uint64_t,const struct ac132_crypto *,const struct ac132_login *,
 uint32_t *session);
#endif
