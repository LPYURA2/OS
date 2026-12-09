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
#endif
