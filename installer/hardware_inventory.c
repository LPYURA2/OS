#include "hardware_inventory.h"
#include "cpu_inventory_132.h"
#include <styleos/uefi_memory_map.h>

/* Use the same read-only MP Services and memory-map validation contracts
 * as the installed system. Neither is permission to initialize devices. */
typedef EFI_STATUS (EFIAPI *locate_handles)(unsigned, struct efi_guid *, void *,
                                           UINTN *, EFI_HANDLE **);
struct gop_info {
    uint32_t version, horizontal, vertical, pixel_format;
    uint32_t masks[4], stride;
};
struct gop_mode {
    uint32_t max_mode, mode;
    const struct gop_info *info;
    UINTN info_size;
    uint64_t framebuffer_base;
    UINTN framebuffer_size;
};
struct gop {
    void *query, *set, *blt;
    const struct gop_mode *mode;
};
struct pci_io;
typedef EFI_STATUS (EFIAPI *pci_read)(struct pci_io *, unsigned,
                                      uint32_t, UINTN, void *);
struct pci_io {
    void *poll_mem, *poll_io;
    void *mem_read, *mem_write, *io_read, *io_write;
    pci_read read;
    void *write, *copy_mem, *map, *unmap, *allocate_buffer, *free_buffer, *flush;
    EFI_STATUS (EFIAPI *location)(struct pci_io *, UINTN *, UINTN *, UINTN *, UINTN *);
};
_Static_assert(offsetof(struct pci_io, read) == 48, "EFI PCI I/O read ABI");
_Static_assert(offsetof(struct pci_io, location) == 112, "EFI PCI I/O location ABI");
_Static_assert(sizeof(struct gop_info) == 36 && offsetof(struct gop, mode) == 24,
               "EFI GOP ABI");

static void vendor(char out[13])
{
    uint32_t a, b, c, d;
    __asm__ volatile ("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "0"(0), "2"(0));
    (void)a;
    const uint32_t words[] = {b, d, c};
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned j = 0; j < 4; ++j) {
            unsigned ch = (words[i] >> (8 * j)) & 255u;
            out[i * 4 + j] = ch >= 33 && ch <= 126 ? (char)ch : '?';
        }
    out[12] = 0;
}

static bool memory(struct efi_boot_services *bs, uint64_t *out)
{
    if (!bs->get_memory_map || !bs->allocate_pool || !bs->free_pool) return false;
    UINTN size = 0, stride = 0, key = 0;
    uint32_t version = 0;
    EFI_STATUS rc = bs->get_memory_map(&size, 0, &key, &stride, &version);
    if (rc != EFI_BUFFER_TOO_SMALL) return false;

    /* The allocation itself changes the map. Retry only on an explicit
     * BUFFER_TOO_SMALL, with checked headroom; report unknown on failure. */
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        if (stride < 40 || stride > 4096 || size > SIZE_MAX - 8 * stride) return false;
        const UINTN capacity = size + 8 * stride;
        void *buffer = 0;
        if (bs->allocate_pool(EFI_LOADER_DATA, capacity, &buffer) != EFI_SUCCESS || !buffer)
            return false;
        size = capacity;
        rc = bs->get_memory_map(&size, buffer, &key, &stride, &version);
        uint64_t bytes = 0;
        bool ok = rc == EFI_SUCCESS && size <= capacity &&
            bm_efi_validate(buffer, size, stride, version, 0) == BM_OK;
        if (ok) {
            const uint8_t *raw = buffer;
            for (size_t i = 0; i < size; i += stride) {
                /* Conventional memory only; excludes firmware allocations,
                 * reserved areas and MMIO. Not total installed DIMM capacity. */
                if (bm_efi_le(raw + i, 4) != 7) continue;
                const uint64_t pages = bm_efi_le(raw + i + 24, 8);
                if (pages > (UINT64_MAX - bytes) / 4096) { ok = false; break; }
                bytes += pages * 4096;
            }
        }
        if (bs->free_pool(buffer) != EFI_SUCCESS) return false;
        if (ok) { *out = bytes; return true; }
        if (rc != EFI_BUFFER_TOO_SMALL) return false;
    }
    return false;
}

static bool display(struct efi_boot_services *bs, uint32_t *width, uint32_t *height)
{
    const struct cpu132_services *ext = (const void *)bs;
    struct efi_guid guid = {0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
    void *p = 0;
    if (bs->hdr.header_size < sizeof *ext || !ext->locate ||
        ext->locate(&guid, 0, &p) != EFI_SUCCESS || !p) return false;
    const struct gop_mode *m = ((const struct gop *)p)->mode;
    if (!m || m->mode >= m->max_mode || !m->info ||
        m->info_size < sizeof *m->info || m->info->version ||
        !m->info->horizontal || !m->info->vertical || m->info->pixel_format > 3)
        return false;
    *width = m->info->horizontal;
    *height = m->info->vertical;
    return true;
}

static void pci(struct efi_boot_services *bs, struct si247_hardware *r,
                si247_pci_observer observe, void *ctx)
{
    struct efi_guid guid = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}};
    if (bs->hdr.header_size < 320 || !bs->handle_protocol || !bs->free_pool) return;
    locate_handles locate = *(locate_handles *)((uint8_t *)bs + 312);
    UINTN count = 0;
    EFI_HANDLE *handles = 0;
    if (!locate || locate(2, &guid, 0, &count, &handles) != EFI_SUCCESS || !handles)
        return;

    bool complete = true;
    for (UINTN i = 0; i < count; ++i) {
        void *p = 0;
        if (bs->handle_protocol(handles[i], &guid, &p) != EFI_SUCCESS || !p) {
            complete = false;
            continue;
        }
        struct pci_io *io = p;
        UINTN seg, bus, dev, fun;
        uint32_t id, classes;
        /* EfiPciIoWidthUint32 = 2. Read only the identity and class
         * registers; no access to resource registers or device memory. */
        if (!io->read || !io->location ||
            io->location(io, &seg, &bus, &dev, &fun) != EFI_SUCCESS ||
            seg > 65535 || bus > 255 || dev > 31 || fun > 7 ||
            io->read(io, 2, 0, 1, &id) != EFI_SUCCESS ||
            io->read(io, 2, 8, 1, &classes) != EFI_SUCCESS ||
            !(id & 65535u) || (id & 65535u) == 65535u) {
            complete = false;
            continue;
        }
        const uint8_t base = (uint8_t)(classes >> 24);
        const uint8_t sub = (uint8_t)(classes >> 16);
        ++r->pci_count;
        if (base == 1) ++r->storage_count;
        if (base == 2) ++r->network_count;
        if (base == 3) ++r->display_count;
        if (base == 4 && (sub == 1 || sub == 3)) ++r->audio_count;
        if (base == 12 && sub == 3) ++r->usb_count;
        if (observe)
            observe(ctx, (unsigned)seg, (unsigned)bus, (unsigned)dev, (unsigned)fun,
                    (uint16_t)id, (uint16_t)(id >> 16), base, sub,
                    (uint8_t)(classes >> 8));
    }
    r->pci_complete = bs->free_pool(handles) == EFI_SUCCESS && complete;
}

void si247_collect(struct efi_boot_services *bs, struct si247_hardware *out,
                  si247_pci_observer observe, void *ctx)
{
    if (!out) return;
    struct si247_hardware result = {0};
    vendor(result.vendor);
    if (bs && bs->hdr.signature == EFI_BOOT_SERVICES_SIGNATURE) {
        result.cpu_known = cpu132_read(bs, &result.cpu) == EFI_SUCCESS;
        result.memory_known = memory(bs, &result.conventional_bytes);
        result.display_known = display(bs, &result.width, &result.height);
        pci(bs, &result, observe, ctx);
    }
    *out = result;
}
