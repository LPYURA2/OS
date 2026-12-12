#ifndef STYLEOS_CAPSULE_RESTORE_133_H
#define STYLEOS_CAPSULE_RESTORE_133_H
#include <styleos/style_capsule_fs_133.h>
#include <styleos/native_tea_registry_104.h>
/* Trusted serialized supervisor. Reader is independent of fs and callbacks
 * never reenter it. Caller provides exclusive package scratch (existing
 * installer extent policy), explicit consent and an independently trusted
 * immutable approval registry. Restore publishes a tree, not an installed
 * catalog entry; no execution or credential/permission transfer. */
enum po64_status sc133_restore_tree(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,sc133_read,void *,uint64_t,const uint8_t[32],
 const struct ntr104_registry *,uint8_t *,size_t,bool,
 bool (*)(void *),void *,struct po64_row *);
/* Internal supervisor primitive: only call after session-bound review and
 * explicit consent to the exact authenticated manifest. No pins/whitelist;
 * every package is revalidated by ordinary .tea admission before publication.
 * Does not register or install any package. Same scoped-tree guarantees. */
enum po64_status sc133_restore_reviewed_tree(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,sc133_read,void *,uint64_t,const uint8_t[32],
 const struct sc133_manifest *,uint8_t *,size_t,bool (*)(void *),void *,struct po64_row *);
#include <styleos/accounts_132.h>
/* Internal protected-mount primitive, not a syscall. Caller authenticates
 * the exact actor, validates/consumes consent, and serializes the mount.
 * One durable rename publishes the packages, settings and data together. */
enum po64_status sc133_publish_capsule(struct po64_service *,const struct ac132_identity *,
 sc133_read,void *,uint64_t,const uint8_t[32],const struct sc133_manifest *,
 uint8_t *,size_t,bool (*)(void *),void *,struct po64_row *);
/* First state-only import into an existing flat installation (schema 1),
 * or exact read-only repeat into a flat installation or live bundle primary.
 * Trusted caller authenticates actor, establishes provider compatibility,
 * serializes unrestricted mount, and consumes exact local review/consent.
 * Source independent of fs. Exact repeat is read-only success. Reject
 * differing or missing selected entries, no merge/overwrite. Live
 * reads resolve only the fully published tree of the current package row.
 * This is not a session ticket, UI, or built-in provider. */
enum po64_status sc133_publish_state_flat(struct po64_service *,struct po64_snapshot,
 const struct ac132_identity *,const struct sc133_state_target *,sc133_read,void *,uint64_t,
 const uint8_t[32],const struct sc133_state_manifest *,bool,bool (*)(void *),void *,struct po64_row *);
/* Explicit supervisor-approved conflict policy. MERGE adds missing entries
 * but refuses differing files; REPLACE_SELECTED applies incoming regular
 * files, retaining all unselected paths. Neither replaces a file with a
 * directory (or vice versa). Caller must quiesce the target and present
 * the exact reviewed manifest and policy before granting consent. */
enum sc133_state_policy {SC133_STATE_EXACT=0,SC133_STATE_MERGE=1,SC133_STATE_REPLACE_SELECTED=2};
enum po64_status sc133_publish_state_policy(struct po64_service *,struct po64_snapshot,
 const struct ac132_identity *,const struct sc133_state_target *,sc133_read,void *,uint64_t,
 const uint8_t[32],const struct sc133_state_manifest *,enum sc133_state_policy,bool,bool (*)(void *),void *,struct po64_row *);
#endif
