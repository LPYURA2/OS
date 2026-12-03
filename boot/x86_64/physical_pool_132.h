#ifndef STYLEOS_PHYSICAL_POOL_132_H
#define STYLEOS_PHYSICAL_POOL_132_H
#include "physical_claim_132.h"
#include <styleos/paging.h>
/* Bootstrap pool sized for the existing password KDF plus ledger, rounded
 * to 2 MiB. This is not a limit on user/process count or a general RAM grant. */
EFI_STATUS s132_pool_reserve(struct efi_boot_services *);
bool s132_pool_admit(const struct boot_memory_evidence *,const struct boot_info *,struct boot_range *);
bool s132_pool_start(const struct pg_plan *,uint64_t expected_root);
/* Short-lived, exclusive KDF scratch; only in the active supervisor root. */
struct ac132_crypto;
bool s132_pool_crypto_begin(struct ac132_crypto *);
bool s132_pool_crypto_end(void);
/* Dynamic supervisor-only session backing, independent of KDF and app RAM. */
void *s132_pool_session_allocate(size_t);
bool s132_pool_session_release(void *,size_t);
bool s132_pool_session_resize(void *,size_t,size_t);
bool s132_pool_session_matches(const void *,size_t);
/* Separate clients of the same admitted kernel metadata pool. */
void *s132_pool_table_allocate(unsigned,size_t);
bool s132_pool_table_release(unsigned,void *,size_t);
bool s132_pool_table_resize(unsigned,void *,size_t,size_t);
#endif
