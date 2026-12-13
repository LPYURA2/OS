#ifndef STYLEOS_SPACE_CATALOG_133_H
#define STYLEOS_SPACE_CATALOG_133_H
#include <styleos/style_space_133.h>
#include <styleos/user_session_runtime.h>
/* Supervisor only: freeze the active authenticated scope before retiring its
 * file brokers and remounting the SAME pool unrestricted. Keep runtime and
 * storage serialized until the operation completes; never accept this ticket
 * or any raw row from an application. No account or directory choice in UI.
 * Lock/switch invalidates the ticket; each operation rechecks account record.
 * Caller must re-restrict before resuming untrusted file services. */
struct sp133_catalog_binding {uint64_t account,profile,epoch;uint32_t session;};
enum po64_status sp133_catalog_bind(struct po64_service *,const struct usr_runtime *,struct sp133_catalog_binding *);
/* Page of at most PO64_PAGE_MAX, no total catalog count quota. Read-only
 * lookup never creates directories. Exact snapshot for all page/read calls. */
enum po64_status sp133_catalog_list(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,
 struct po64_snapshot,uint64_t,struct po64_row *,size_t,size_t *);
/* Exact name lookup, same account and snapshot, never creates roots. */
enum po64_status sp133_catalog_find(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,
 struct po64_snapshot,const uint8_t *,size_t,struct po64_row *);
/* Explicit create or replace exact reviewed row (same snapshot). Names are
 * canonical StyleFS UTF-8 bytes. First save may create empty catalog dirs;
 * cancellation/failure never publishes partial snapshot or replaces old one.
 * Captures must be frozen from this same bound session before remount. */
enum po64_status sp133_catalog_save(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,
 struct po64_snapshot,const uint8_t *,size_t,const struct po64_row *,const struct sp133_capture_window *,size_t,bool (*)(void *),void *);
/* Atomic update of the exact reviewed row through the protected mount gate.
 * No write or close on stale revision; callers rebind before acting. */
enum po64_status sp133_catalog_scoped_update(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,uint64_t,const struct po64_row *,const struct sp133_capture_window *,size_t);
/* Read only the exact row from the bound account. Sink bytes provisional;
 * verify the complete STYSPC01 envelope before any restoration/dispatch. */
enum po64_status sp133_catalog_read(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,
 struct po64_snapshot,const struct po64_row *,pp64_sink,void *);
/* Explicit confirmed rename/delete of exact reviewed snapshot only. NULL
 * name with zero length deletes the Space record, never its app documents. */
enum po64_status sp133_catalog_change(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,
 struct po64_snapshot,const struct po64_row *,const uint8_t *,size_t,bool consent);
/* Serialized read-only excursion through the same authenticated mount gate.
 * The callback may only inspect the bound catalog. It runs before re-restrict;
 * consumers must not dispatch applications until the function returns OK. */
typedef enum po64_status (*sp133_catalog_query)(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,struct po64_snapshot,void *);
enum po64_status sp133_catalog_scoped_query(struct po64_service *,const struct usr_runtime *,const struct sp133_catalog_binding *,uint64_t sequence,sp133_catalog_query,void *);
#endif
