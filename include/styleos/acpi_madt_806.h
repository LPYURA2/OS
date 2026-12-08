#ifndef STYLEOS_ACPI_MADT_806_H
#define STYLEOS_ACPI_MADT_806_H
#include <stdint.h>
#include <stddef.h>
/* Terminal diagnostic only. No firmware pointers are carried across EBS. */
#define ACPI806_MAX_ROOT 128u
#define ACPI806_MAX_IOAPIC 8u
#define ACPI806_MAX_ISO 16u
struct acpi806_ioapic {uint32_t id,physical,gsi_base;};
struct acpi806_override {uint32_t bus,source,gsi,flags;};
struct acpi806_topology {
 uint32_t revision,root_entries,madt_length,lapic_physical,madt_flags;
 uint32_t enabled_lapics,ioapic_count,iso_count;
 struct acpi806_ioapic ioapic[ACPI806_MAX_IOAPIC];
 struct acpi806_override iso[ACPI806_MAX_ISO];
};
/* Pure length-checked readers; caller must supply a readable buffer of the
   passed length. Direct firmware pointers require a trusted OVMF environment. */
int acpi806_copy_capture(struct acpi806_topology *out); /* isolated UEFI diagnostics only */
int acpi806_rsdp(const uint8_t *rsdp,size_t supplied,uint64_t *xsdt);
int acpi806_xsdt(const uint8_t *root,size_t supplied,uint64_t *entries,size_t *count);
/* Full XSDT, caller-proved extent and writable nonaliasing scratch vector.
 * Output addresses sorted; count unchanged on refusal, scratch may change. */
int acpi806_xsdt_full(const uint8_t *,size_t,uint64_t *,size_t,size_t *);
int acpi806_madt(const uint8_t *madt,size_t supplied,struct acpi806_topology *out);
/* Full caller-validated MADT extent, without the legacy byte/CPU quota.
 * Device routing limits are unchanged; no firmware memory is granted. */
int acpi806_madt_full(const uint8_t *,size_t,struct acpi806_topology *);
/* Visit enabled Local APIC and x2APIC identities, not ordinal CPU numbers.
 * Failure, including a rejected visitor, never constitutes a matching proof. */
int acpi806_madt_cpu_ids(const uint8_t *,size_t,int (*visit)(void *,uint32_t),void *);
/* Read-only FADT receipt for the explicitly admitted Q35 TCG board. */
int acpi806_fadt_pm1(const uint8_t *,size_t,uint16_t *);
uint16_t acpi806_pm1_capture(void);
/* Match PCI decode to the firmware receipt; no PCI writes are allowed. */
int acpi806_q35_power_plan(uint16_t,uint32_t,uint32_t,uint16_t *);
#endif
