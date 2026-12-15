#ifndef STYLEOS_INSTALLER_HARDWARE_247_H
#define STYLEOS_INSTALLER_HARDWARE_247_H

#include "efi.h"
#include <styleos/cpu_inventory_132.h>

/* Read-only firmware observations, not a driver admission receipt.
 * Unknown/partial observations must never be shown as supported. */
struct si247_hardware {
    char vendor[13];
    struct cpu132_summary cpu;
    uint64_t conventional_bytes;
    uint64_t pci_count, storage_count, display_count, network_count, audio_count, usb_count;
    uint32_t width, height;
    bool cpu_known, memory_known, display_known, pci_complete;
};

typedef void (*si247_pci_observer)(void *, unsigned segment, unsigned bus,
    unsigned device, unsigned function, uint16_t vendor, uint16_t product,
    uint8_t base_class, uint8_t subclass, uint8_t interface);

/* No PCI writes, controller reset, BAR sizing, DMA or AP startup.
 * Reports the firmware-visible PCI census; not all physical devices.
 * Callback is synchronous and observational; no reentrancy. */
void si247_collect(struct efi_boot_services *, struct si247_hardware *,
                  si247_pci_observer, void *);

#endif
