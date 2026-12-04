#ifndef STYLEOS_NATIVE_ROOT_132_H
#define STYLEOS_NATIVE_ROOT_132_H
#include <styleos/native_backing_132.h>
#include <styleos/user_root_846.h>
/* Candidate detached root: exact PM132 image/table receipts, no S844 slot
 * count. Caller owns the safe root, bank, and external supervisor record;
 * neither function activates CR3 or retires a live root. */
struct nr132_root {
 struct s846_root root;
 struct nb132_pair backing;
 struct s846_extent extent;
};
bool nr132_build(const struct s842_root *,const struct s842_cache *,const struct nb132_bank *,size_t slot,struct s846_extent,const struct s846_guard *,struct nr132_root *);
bool nr132_audit(const struct s842_root *,const struct s842_cache *,const struct nb132_bank *,size_t slot,const struct s846_guard *,const struct nr132_root *);
/* Root records live in a separate, exact owner store of the existing
 * supervisor metadata pool. Public operations take/return external copies,
 * never borrowed record pointers. Owns the backing bank's complete slot
 * lifecycle; no independent reserve/retire while attached. Serialized safe
 * root caller proves mappings, authorization and quiescence. */
struct nr132_bank {
 struct nb132_bank *backing;
 struct pm132_table_store store;
 struct nr132_root *records;
 size_t capacity;
};
bool nr132_bank_open(struct nr132_bank *,struct nb132_bank *,uint32_t owner);
bool nr132_bank_create(struct nr132_bank *,const struct s842_root *,const struct s842_cache *,size_t slot,struct s846_extent,const struct s846_guard *);
bool nr132_bank_read(const struct nr132_bank *,const struct s842_root *,const struct s842_cache *,size_t slot,const struct s846_guard *,struct nr132_root *);
/* Copy an occupied record after the caller has just audited the complete
 * bank. No mutation may intervene. Output must be outside the pools. */
bool nr132_bank_copy_audited(const struct nr132_bank *,size_t,struct nr132_root *);
bool nr132_bank_audit(const struct nr132_bank *,const struct s842_root *,const struct s842_cache *,const struct s846_guard *);
/* Caller MUST first stop execution, revoke consumers and switch to safe CR3.
 * Exact pair and root PA reject a stale retirement. Failure is fail-stop if
 * allocator integrity was lost; never resume a partially retired root. */
bool nr132_bank_retire(struct nr132_bank *,const struct s842_root *,const struct s842_cache *,size_t slot,const struct s846_guard *,struct nb132_pair,uint64_t root);
#endif
