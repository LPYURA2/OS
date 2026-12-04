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
#endif
