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
/* Load and revalidate the exact installed bytes into trusted scratch;
 * success is NOT permission to run as a different account. On failure wipe
 * scratch, leave review unchanged. No global registry mutation. */
enum po64_status nac133_load(struct po64_service *,const struct ac132_identity *,
 const uint8_t[32],uint8_t *,size_t,struct nta133_review *,size_t *);
enum po64_status nac133_remove(struct po64_service *,const struct ac132_identity *,const uint8_t[32],bool);
/* Protected catalog ordinal, never an authorization to launch. */
enum po64_status nac133_entry_at(struct po64_service *,const struct ac132_identity *,uint64_t,uint8_t[32],uint64_t *);
#endif
