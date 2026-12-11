#ifndef STYLEOS_PHYSICAL_POOL_132_H
#define STYLEOS_PHYSICAL_POOL_132_H
#include "physical_claim_132.h"
#include <styleos/paging.h>
#include <styleos/physical_memory_132.h>
/* Resource-derived largest conventional WB extent, with explicit firmware
 * headroom and the existing password KDF minimum. Final-map and root proof
 * remain mandatory. Additional regions use exact-count boot metadata and supervisor mapping
 * storage; rejected ownership/cache ranges remain inaccessible. */
EFI_STATUS s132_pool_reserve(struct efi_boot_services *);
bool s132_pool_admit(const struct boot_memory_evidence *,const struct boot_info *,struct boot_range *);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
struct cpu132_info;
struct cpu132_summary;
/* Consume a temporary, validated pre-EBS roster without retaining its pointer.
 * The caller remains responsible for freeing the firmware scratch. */
EFI_STATUS s132_pool_reserve_roster(struct efi_boot_services *,const struct cpu132_info *,const struct cpu132_summary *);
/* After reserved-memory proof, retrieve an exact APIC ID by ordinal.
 * Ordinal zero is BSP. Not evidence of an online CPU. */
size_t s132_pool_cpu_count(void);
bool s132_pool_cpu_id(size_t,uint32_t *);
bool s132_pool_admit_more(const struct boot_memory_evidence *,const struct boot_info *,struct pg_experiment *,const struct boot_range **,size_t *);
struct pg_mapping *s132_pool_large_maps(void);
struct pg_mapping *s132_pool_ordinary_maps(size_t);
#ifdef STYLEOS_PM132_NATIVE_ACCEPTANCE
bool s132_pool_accept_regions(void);
#endif
#endif
bool s132_pool_start(const struct pg_plan *,uint64_t expected_root);
/* Short-lived, exclusive KDF scratch; only in the active supervisor root. */
struct ac132_crypto;
bool s132_pool_crypto_begin(struct ac132_crypto *);
bool s132_pool_crypto_end(void);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
void *s132_pool_package_allocate(size_t);
bool s132_pool_package_release(void *,size_t);
#endif
/* Dynamic supervisor-only session backing, independent of KDF and app RAM. */
void *s132_pool_session_allocate(size_t);
bool s132_pool_session_release(void *,size_t);
bool s132_pool_session_resize(void *,size_t,size_t);
bool s132_pool_session_matches(const void *,size_t);
/* Separate clients of the same admitted kernel metadata pool. */
void *s132_pool_table_allocate(unsigned,size_t);
bool s132_pool_table_release(unsigned,void *,size_t);
bool s132_pool_table_resize(unsigned,void *,size_t,size_t);
/* Allocated child page tables share the admitted metadata pool; exact
 * lease set must match the ledger before walking any child tree. */
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
void *s132_pool_close_allocate(size_t);
bool s132_pool_close_release(void *,size_t);
bool s132_pool_root_acquire(unsigned id,uint32_t pages);
bool s132_pool_root_release(unsigned id);
bool s132_pool_roots_match(void);
/* Only after a successful full ledger proof or mutation, safe-root caller. */
struct pm132_lease s132_pool_root_get(unsigned id);
unsigned s132_pool_root_capacity(void);
#else
bool s132_pool_root_acquire(uint32_t pages,struct pm132_lease *);
bool s132_pool_root_release(struct pm132_lease *);
bool s132_pool_roots_match(const struct pm132_lease *,size_t);
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
void *s132_pool_stylefs_allocate(unsigned,size_t);
bool s132_pool_stylefs_matches(unsigned,const void *,size_t);
bool s132_pool_stylefs_release(unsigned,void *,size_t);
struct nr132_bank;
struct nr132_bank *s132_pool_native_open(void);
bool s132_pool_native_matches(const struct nr132_bank *);
bool s132_pool_native_stats(struct pm132_stats *);
void *s132_pool_capsule_allocate(void *,size_t);
void s132_pool_capsule_release(void *,void *,size_t);
struct ex133_context_storage;
struct ex133_context_storage *s132_pool_context_acquire(struct pm132_lease *);
bool s132_pool_context_release(struct pm132_lease *);
bool s132_pool_context_catalog_bind(struct ex133_context_storage *);
/* One pinned, exact-size supervisor-only execution-wave table. */
void *s132_pool_wave_allocate(size_t);
struct kr132_table;
bool s132_pool_thread_bind(struct kr132_table *);
bool s132_pool_thread_empty(void);
#endif
struct dd_service;
bool s132_pool_drop_bind(struct dd_service *);
bool s132_pool_runtime_bind(void);
bool s132_pool_runtime_matches(void);
struct ps_dispatcher;
struct rt862_bank;
bool s132_pool_scheduler_bind(struct ps_dispatcher *,struct rt862_bank *);
struct s849_bank;
bool s132_pool_fx_configure(struct s849_bank *);
bool s132_pool_fx_matches(const struct s849_bank *);
struct kr132_table;
struct kr132_table *s132_pool_park_table(void);
struct kr132_table *s132_pool_explorer_live_table(void);
struct ntr104_registry;
bool s132_pool_approval_bind(struct ntr104_registry *);
struct kr132_table *s132_pool_approval_live_table(void);
#endif
