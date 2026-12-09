#ifndef STYLEOS_NATIVE_AP_132_H
#define STYLEOS_NATIVE_AP_132_H
#include <styleos/paging.h>
#include <styleos/cpu_inventory_132.h>
/* Hardware startup only: APs run under the installed root, then park.
 * Do not interpret a parked processor as an online user scheduler lane. */
struct efi_boot_services;
struct cpu132_info;
uint64_t s132_ap_reserve(struct efi_boot_services *,const struct cpu132_info *,const struct cpu132_summary *);
bool s132_ap_reserved(size_t);
size_t s132_ap_mapping_count(void);
bool s132_ap_stage(struct pg_experiment *,struct pg_mapping *,size_t);
bool s132_ap_start(const struct pg_plan *,uint64_t);
bool s132_ap_parked(size_t);
/* Transitional exclusive-supervisor mode. A fully parked AP roster permits
 * BSP device service; a wrong CPU, incomplete roster or wrong root does not.
 * This is NOT a substitute for an SMP supervisor lock once APs dispatch. */
static inline bool s132_ap_exclusive_evidence(size_t enabled,size_t parked_count,
 uint32_t bsp,uint32_t current,uint64_t root,uint64_t active,bool if_clear){
 return enabled&&enabled==parked_count&&bsp==current&&root&&root==active&&if_clear;
}
bool s132_ap_bsp_exclusive(void);
/* BSP delegates one bounded hardware slice, waits for safe return before
 * touching broker state. Not parallel dispatch. No user-supplied callback. */
uint64_t s132_ap_descriptor(size_t lane);
uint64_t s132_ap_entry_address(size_t lane);
bool s132_ap_run(size_t lane,void (*work)(size_t,void *),void *arg);
/* Only the BSP wave owner may publish independent hardware jobs. No device
 * services, logging, allocator or registry mutation while APs execute. */
#include <styleos/ap_work_132.h>
bool s132_ap_submit(size_t,void (*)(size_t,void *),void *,struct ap132_work_ticket *);
bool s132_ap_join(struct ap132_work_ticket);
bool s132_ap_wave_idle(void);
bool s132_ap_wait_ready(const _Atomic unsigned *,unsigned);
#endif
