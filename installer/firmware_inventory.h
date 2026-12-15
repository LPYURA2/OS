#ifndef STYLEOS_INSTALLER_FIRMWARE_INVENTORY_H
#define STYLEOS_INSTALLER_FIRMWARE_INVENTORY_H

#include "efi.h"

/* Firmware observation only. Do not equate its reported policy with proof
 * that the installer and installed loader can boot under Secure Boot.
 * UEFI 2.11, sections 3.3, 4.5 and 8.2.1. */
enum firmware_flag {
    FIRMWARE_UNKNOWN = 0,
    FIRMWARE_OFF = 1,
    FIRMWARE_ON = 2,
};

struct installer_firmware {
    uint32_t uefi_revision;
    uint32_t firmware_revision;
    enum firmware_flag secure_boot;
    enum firmware_flag setup_mode;
};

typedef EFI_STATUS (EFIAPI *firmware_get_variable)(
    CHAR16 *, struct efi_guid *, uint32_t *, UINTN *, void *);

struct firmware_runtime_prefix {
    struct efi_table_header hdr;
    void *get_time, *set_time, *get_wakeup_time, *set_wakeup_time;
    void *set_virtual_address_map, *convert_pointer;
    firmware_get_variable get_variable;
};

_Static_assert(offsetof(struct firmware_runtime_prefix, get_variable) == 72,
               "UEFI GetVariable offset");
_Static_assert(sizeof(struct firmware_runtime_prefix) == 80,
               "UEFI runtime read prefix");

static inline enum firmware_flag firmware_read_flag(
    firmware_get_variable read, CHAR16 *name)
{
    struct efi_guid global = {0x8be4df61, 0x93ca, 0x11d2,
                              {0xaa,0x0d,0x00,0xe0,0x98,0x03,0x2b,0x8c}};
    UINTN bytes = 1;
    uint8_t value = 0xff;
    uint32_t attrs = 0;
    if (read(name, &global, &attrs, &bytes, &value) != EFI_SUCCESS ||
        bytes != 1 || value > 1 || (attrs & 6u) != 6u)
        return FIRMWARE_UNKNOWN;
    return value ? FIRMWARE_ON : FIRMWARE_OFF;
}

static inline struct installer_firmware installer_read_firmware(
    const struct efi_system_table *table)
{
    struct installer_firmware result = {0};
    if (!table || table->hdr.signature != EFI_SYSTEM_TABLE_SIGNATURE ||
        table->hdr.header_size < offsetof(struct efi_system_table, boot_services))
        return result;
    result.uefi_revision = table->hdr.revision;
    result.firmware_revision = table->firmware_revision;
    const struct firmware_runtime_prefix *rt = table->runtime_services;
    if (!rt || rt->hdr.signature != UINT64_C(0x56524553544e5552) ||
        rt->hdr.header_size < sizeof *rt || !rt->get_variable)
        return result;

    CHAR16 secure_boot[] = {'S','e','c','u','r','e','B','o','o','t',0};
    CHAR16 setup_mode[] = {'S','e','t','u','p','M','o','d','e',0};
    result.secure_boot = firmware_read_flag(rt->get_variable, secure_boot);
    result.setup_mode = firmware_read_flag(rt->get_variable, setup_mode);
    /* Setup Mode cannot enforce image signatures in the current boot.
     * Contradictory observations are not valid evidence. */
    if (result.secure_boot == FIRMWARE_ON && result.setup_mode == FIRMWARE_ON) {
        result.secure_boot = FIRMWARE_UNKNOWN;
        result.setup_mode = FIRMWARE_UNKNOWN;
    }
    return result;
}

#endif
