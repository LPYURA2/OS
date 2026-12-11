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
#endif
