#ifndef STYLEOS_NATIVE_TEA_CATALOG_133_H
#define STYLEOS_NATIVE_TEA_CATALOG_133_H
#include <styleos/accounts_132.h>
#include <styleos/native_tea_local_133.h>
/* Trusted supervisor, exclusive unrestricted mount of the system pool.
 * Caller MUST authenticate actor for this operation. Account validation
 * below checks persistent identity, not authentication. Scratch is private,
 * exclusive and separate from all service storage and other arguments.
 * User/profile mounts cannot read or modify the protected catalog.
 * Ordinary v1 ZIP or signed envelope. unsigned_only selects the exact
 * reviewed kind (true unsigned, false signed); consent is mandatory for both. */
enum po64_status nac133_install(struct po64_service *,const struct ac132_identity *,
 const struct po64_row *,const uint8_t[32],bool,bool,uint8_t *,size_t);
/* Private import of immutable reviewed package bytes from an authenticated
 * archive. Same admission and ordinary flat catalog publication as install.
 * Caller owns disjoint scratch; consent binds exact digest and signed kind.
 * Does not accept a client pointer or confer launch authority. */
enum po64_status nac133_install_reviewed_bytes(struct po64_service *,const struct ac132_identity *,
 const uint8_t[32],bool,bool,const uint8_t *,size_t);
/* Load and revalidate the exact installed bytes into trusted scratch;
 * success is NOT permission to run as a different account. On failure wipe
 * scratch, leave review unchanged. No global registry mutation. */
enum po64_status nac133_load(struct po64_service *,const struct ac132_identity *,
 const uint8_t[32],uint8_t *,size_t,struct nta133_review *,size_t *);
enum po64_status nac133_remove(struct po64_service *,const struct ac132_identity *,const uint8_t[32],bool);
/* Protected catalog ordinal, never an authorization to launch. */
enum po64_status nac133_entry_at(struct po64_service *,const struct ac132_identity *,uint64_t,uint8_t[32],uint64_t *);
/* Supervisor-only protected Capsule publication helpers. The caller has
 * authenticated this exact identity, verified the capsule and obtained
 * local consent. Target creates empty catalog roots, never an app entry. */
struct sd64_key nac133_package_key(uint64_t,const uint8_t[32]);
enum po64_status nac133_capsule_target(struct po64_service *,const struct ac132_identity *,const uint8_t[64],struct sd64_key *);
enum po64_status nac133_package_absent(struct po64_service *,const struct ac132_identity *,const uint8_t[32]);
/* Exact flat package row and revision, protected per-account state root.
 * Creating roots is not permission to publish state. Never user-callable. */
enum po64_status nac133_state_flat_destination(struct po64_service *,const struct ac132_identity *,
 const uint8_t[32],bool,struct sd64_key *);
/* Resolve the live protected state root for a flat package or bundle primary.
 * Creation applies to flat provider roots only; bundle roots already exist. */
enum po64_status nac133_state_destination(struct po64_service *,const struct ac132_identity *,
 const uint8_t[32],bool,struct sd64_key *);
/* Supervisor-only Capsule data operations. Never expose a raw catalog mount,
 * inode ID, or caller-selected package identity to an application. SHA must
 * identify the installed primary package in the authenticated account;
 * dependencies have no implicit access. A flat installation can publish its own
 * initial private tree on the first explicitly approved create; no state
 * is inherited from a removed package. Path is relative to
 * settings or data, length-delimited UTF-8 (no absolute/parent/staging paths).
 * Buffers, path, result and identity are trusted disjoint private storage.
 * Read returns an independently verified range and exact file revision.
 * A write creates only when id/revision are both zero; otherwise replacement
 * requires the exact existing ID and revision. No implicit overwrite. */
enum nac133_area { NAC133_SETTINGS=1, NAC133_DATA=2 };
/* Pure syntax check, no namespace lookup or file access. */
bool nac133_data_path_valid(const uint8_t *,size_t);
struct nac133_data_version {uint64_t id,revision,bytes;size_t copied;};
/* Private metadata of an explicitly selected portable path. Resolves only
 * the current primary's protected settings/data area; not a user grant. */
/* Private page of explicitly scoped portable state. A null/zero path denotes
 * the selected application's area root. Never accepts an arbitrary inode. */
enum po64_status nac133_state_export_page(struct po64_service *,const struct ac132_identity *,const uint8_t[32],
 enum nac133_area,const uint8_t *,size_t,uint64_t,struct po64_row *,size_t,size_t *);
enum po64_status nac133_state_export_row(struct po64_service *,const struct ac132_identity *,const uint8_t[32],
 enum nac133_area,const uint8_t *,size_t,struct po64_row *);
enum po64_status nac133_data_read(struct po64_service *,const struct ac132_identity *,const uint8_t[32],
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint8_t *,size_t,struct nac133_data_version *);
enum po64_status nac133_data_write(struct po64_service *,const struct ac132_identity *,const uint8_t[32],
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,const uint8_t *,size_t);
#endif
