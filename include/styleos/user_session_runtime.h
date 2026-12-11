#ifndef STYLEOS_USER_SESSION_RUNTIME_H
#define STYLEOS_USER_SESSION_RUNTIME_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <styleos/process_runtime.h>
#include <styleos/window_service.h>

/* Kernel-only preparation for per-user desktops; not an authentication API.
 * Do NOT accept account ids or inspect grants from untrusted app code. */
enum { USR_INLINE_SESSIONS = 4 };
/* Trusted kernel allocator, serialized with the runtime. Allocation returns
 * suitably aligned, disjoint memory or NULL; release cannot fail. */
struct usr_allocator {
    void *context;
    void *(*allocate)(void *,size_t);
    void (*release)(void *,void *,size_t);
    /* Optional in-place resize. False leaves old storage and contents intact.
     * Success preserves min(old,new) bytes; new bytes are cleared by runtime. */
    bool (*resize)(void *,void *,size_t,size_t);
};
enum usr_status {
    USR_OK = 0, USR_INVALID, USR_DENIED, USR_FULL,
    USR_MISSING, USR_BUSY, USR_STALE, USR_EXHAUSTED
};
enum usr_state { USR_CLOSED = 0, USR_LOCKED = 1, USR_ACTIVE = 2 };
struct usr_session {
    uint32_t id;
    uint64_t account_id; /* opaque authenticated identity, NOT a password */
    enum usr_state state;
};
/* Verified installed-package identity; only the trusted launch path records it. */
struct usr_package_identity {uint64_t root,bytes;uint8_t sha[32];};
struct usr_owner {
    uint32_t pid, session_id;
    uint64_t scheduler_handle; /* trusted kernel evidence, never sent to UI */
    struct usr_package_identity package; /* zero unless verified installed launch */
};
struct usr_process_row {
    uint32_t pid, parent_pid;
    enum pr_state state;
    char label[PR_LABEL_BYTES]; /* no handles, CR3 roots, or fake metrics */
};
struct usr_runtime {
    struct pr_table *processes;
    struct ws_service *windows;
    uint32_t next_session;
    uint32_t selected_session;
    uint64_t selection_epoch; /* changes on lock or switching; never reused */
    bool ready;
    struct usr_session *sessions;
    size_t session_capacity;
    struct usr_allocator allocator;
    struct usr_session inline_sessions[USR_INLINE_SESSIONS];
    struct kr132_table dynamic_owners;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
    struct usr_owner owners[1];
#else
    struct usr_owner owners[PR_MAX_PROCESSES];
#endif
};
static inline unsigned usr_owner_capacity(const struct usr_runtime *s){return kr132_enabled(&s->dynamic_owners)?s->dynamic_owners.capacity:(unsigned)(sizeof s->owners/sizeof s->owners[0]);}
static inline struct usr_owner *usr_owner_records(struct usr_runtime *s){return kr132_enabled(&s->dynamic_owners)?s->dynamic_owners.data:s->owners;}
static inline const struct usr_owner *usr_owner_records_const(const struct usr_runtime *s){return kr132_enabled(&s->dynamic_owners)?s->dynamic_owners.data:s->owners;}

/* Broker scratch/output must never overlap relocated kernel-owned metadata. */
static inline bool usr_storage_separate(const struct usr_runtime *u,const void *p,size_t n){
 return u&&u->processes&&u->windows&&u->sessions&&p&&n<=UINTPTR_MAX-(uintptr_t)p&&
  u->session_capacity<=SIZE_MAX/sizeof(*u->sessions)&&
  (uintptr_t)u->sessions<=UINTPTR_MAX-u->session_capacity*sizeof(*u->sessions)&&
  ((uintptr_t)p+n<=(uintptr_t)u->sessions||(uintptr_t)u->sessions+u->session_capacity*sizeof(*u->sessions)<=(uintptr_t)p)&&
  kr132_separate(&u->dynamic_owners,sizeof(struct usr_owner),p,n)&&
  kr132_separate(&u->processes->dynamic_processes,sizeof(struct pr_entry),p,n)&&
  kr132_separate(&u->windows->dynamic_windows,sizeof(struct ws_window),p,n);
}
/* Refuse dirty runtime state; never transform shell session ids into PID. */
enum usr_status usr_init(struct usr_runtime *, struct pr_table *, struct ws_service *);
/* Install once before any session has been issued. A runtime without an
 * allocator has only its bootstrap storage. The runtime cannot be copied or
 * relocated after initialization. usr_find pointers are borrowed until next
 * session mutation. */
enum usr_status usr_set_allocator(struct usr_runtime *,struct usr_allocator);
/* All session selection/creation functions are called by trusted kernel/auth
 * broker only; they do NOT authenticate the account or enforce file ACLs. */
enum usr_status usr_create(struct usr_runtime *, uint64_t authenticated_account_id,
                           uint32_t *session_id);
enum usr_status usr_select(struct usr_runtime *, uint32_t session_id);
enum usr_status usr_lock(struct usr_runtime *);
enum usr_status usr_close(struct usr_runtime *, uint32_t session_id);
/* Register ONLY a live scheduler-admitted native user PID and its REAL handle.
 * The parent, when present, must belong to the same user session. */
enum usr_status usr_bind(struct usr_runtime *, uint32_t session_id,
                         uint32_t pid, uint64_t authenticated_handle);
/* Kernel-only principal for brokers. The scheduler handle MUST come from
 * trusted runtime evidence, not from an application packet. Account identity
 * does not imply administrator privileges. Background services may resolve
 * a locked session; interactive brokers must require the active session.
 * Output is unchanged on denial. */
struct usr_principal {
    uint64_t account_id;
    uint32_t session_id;
};
enum usr_status usr_resolve_principal(const struct usr_runtime *, uint32_t pid,
    uint64_t scheduler_handle, bool require_active, struct usr_principal *out);
/* Supervisor only, under existing runtime serialization. The digest and
 * length must come from the verified bytes actually launched. Never accept
 * them from client IPC. A record is immutable for the lifetime of the owner;
 * neither an ordinary child nor a similarly named process inherits it. */
enum usr_status usr_record_package(struct usr_runtime *,uint32_t,uint64_t,uint64_t,const uint8_t[32],uint64_t);
enum usr_status usr_resolve_package(const struct usr_runtime *,uint32_t,uint64_t,uint64_t,struct usr_package_identity *,struct usr_principal *);
/* Preserve live apps across shell/compositor restart; drop dead bindings only
 * AFTER their windows are reaped. No cross-session window fallback. */
size_t usr_reconcile(struct usr_runtime *);
size_t usr_visible_windows(const struct usr_runtime *, struct ws_window *output,
                           size_t capacity);
/* Read-only process snapshot: a live caller sees own session only. Higher
 * privilege is intentionally NOT accepted as a user-supplied argument. */
enum usr_status usr_processes(const struct usr_runtime *, uint32_t caller_pid,
                              struct usr_process_row *output, size_t capacity,
                              size_t *total);
const struct usr_session *usr_find(const struct usr_runtime *,uint32_t session_id);
/* Empty boot singleton; never creates a fake profile or native process. */
enum usr_status usr_global_start(void);
const struct usr_runtime *usr_global(void);
#endif
