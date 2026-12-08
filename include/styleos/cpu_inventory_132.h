#ifndef STYLEOS_CPU_INVENTORY_BOOT_132_H
#define STYLEOS_CPU_INVENTORY_BOOT_132_H
#include <stdbool.h>
#include <stdint.h>
/* Immutable, image-owned firmware observation. No boot-service pointers,
 * no implied scheduler capacity. Counts are firmware-reported, not CPUs
 * independently brought online by Style Kernel. */
struct cpu132_summary {
    uint64_t present, enabled, healthy_enabled, packages, cores, bsp_id;
};
enum cpu132_match { CPU132_UNKNOWN=0, CPU132_EXACT=1, CPU132_CONFLICT=2 };
struct cpu132_inventory {
    struct cpu132_summary mp;
    uint64_t mp_status;
    uint32_t madt_enabled;
    bool captured, madt_known, hypervisor_bit;
    enum cpu132_match madt_ids, live_bsp;
};
#ifdef STYLEOS_CLEAN_INSTALLED_130
const struct cpu132_inventory *cpu132_boot_inventory(void);
#endif
#endif
