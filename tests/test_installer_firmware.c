#include "firmware_inventory.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct answer {
    EFI_STATUS status;
    UINTN bytes;
    uint32_t attrs;
    uint8_t value;
} secure, setup;
static unsigned calls;

static EFI_STATUS EFIAPI mock_read(CHAR16 *name, struct efi_guid *guid,
                                     uint32_t *attrs, UINTN *bytes, void *data)
{
    static const CHAR16 secure_name[] = {'S','e','c','u','r','e','B','o','o','t',0};
    static const CHAR16 setup_name[] = {'S','e','t','u','p','M','o','d','e',0};
    const struct efi_guid expected = {0x8be4df61,0x93ca,0x11d2,
                                     {0xaa,0x0d,0,0xe0,0x98,3,0x2b,0x8c}};
    assert(!memcmp(guid, &expected, sizeof expected));
    assert(*bytes == 1 && data && attrs);
    struct answer a;
    if (name[1] == 'e') {
        if (name[2] == 'c') {
            assert(!memcmp(name, secure_name, sizeof secure_name));
            a = secure;
        } else {
            assert(!memcmp(name, setup_name, sizeof setup_name));
            a = setup;
        }
    } else {
        assert(0);
        return EFI_INVALID_PARAMETER;
    }
    ++calls;
    *bytes = a.bytes;
    *attrs = a.attrs;
    if (a.status == EFI_SUCCESS && a.bytes == 1) *(uint8_t *)data = a.value;
    return a.status;
}

static void expect(const struct efi_system_table *table,
                   enum firmware_flag sb, enum firmware_flag sm)
{
    struct installer_firmware result = installer_read_firmware(table);
    assert(result.secure_boot == sb && result.setup_mode == sm);
    if (table && table->hdr.signature == EFI_SYSTEM_TABLE_SIGNATURE &&
        table->hdr.header_size >= offsetof(struct efi_system_table, boot_services)) {
        assert(result.uefi_revision == table->hdr.revision);
        assert(result.firmware_revision == table->firmware_revision);
    }
}

int main(void)
{
    struct firmware_runtime_prefix rt = {
        .hdr = { .signature = UINT64_C(0x56524553544e5552), .header_size = sizeof rt },
        .get_variable = mock_read,
    };
    struct efi_system_table table = {
        .hdr = { .signature = EFI_SYSTEM_TABLE_SIGNATURE, .revision = 0x00020064,
                 .header_size = sizeof table },
        .firmware_revision = 0x1234,
        .runtime_services = &rt,
    };
    secure = (struct answer){EFI_SUCCESS,1,6,0};
    setup = (struct answer){EFI_SUCCESS,1,6,1};
    expect(&table, FIRMWARE_OFF, FIRMWARE_ON);
    secure.value = 1; setup.value = 0;
    expect(&table, FIRMWARE_ON, FIRMWARE_OFF);
    setup.value = 1;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    setup.value = 0;
    secure.status = EFI_UNSUPPORTED;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_OFF);
    secure.status = EFI_BUFFER_TOO_SMALL; secure.bytes = 2;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_OFF);
    secure.status = EFI_SUCCESS;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_OFF);
    secure.bytes = 1; secure.value = 2;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_OFF);
    secure.value = 0; secure.attrs = 2;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_OFF);
    assert(calls == 16);
    rt.hdr.header_size = 72;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    rt.hdr.header_size = sizeof rt;
    rt.hdr.signature = 0;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    rt.hdr.signature = UINT64_C(0x56524553544e5552);
    rt.get_variable = 0;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    table.runtime_services = 0;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    table.hdr.header_size = 24;
    expect(&table, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    expect(0, FIRMWARE_UNKNOWN, FIRMWARE_UNKNOWN);
    assert(calls == 16);
    puts("Installer firmware read-only policy: PASS");
    return 0;
}
