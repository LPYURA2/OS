#include "efi.h"
#include <styleos/arch.h>
#include <styleos/installer_245.h>
#include "hardware_inventory.h"
#include "firmware_inventory.h"

/* Independent firmware application, before ExitBootServices. No format
 * entry is linked into the ordinary desktop or the installed loader. */
struct media {
    uint32_t id;
    uint8_t removable, present, partition, readonly, caching;
    uint32_t block_size, align;
    uint64_t last;
};
struct blockio {
    uint64_t revision;
    struct media *media;
    void *reset;
    EFI_STATUS (EFIAPI *read)(struct blockio *, uint32_t, uint64_t, UINTN, void *);
    EFI_STATUS (EFIAPI *write)(struct blockio *, uint32_t, uint64_t, UINTN, void *);
    EFI_STATUS (EFIAPI *flush)(struct blockio *);
};
_Static_assert(offsetof(struct media, last) == 24, "EFI media ABI");
_Static_assert(offsetof(struct blockio, read) == 24, "EFI BlockIO ABI");

struct input_key { uint16_t scan, unicode; };
struct console_input {
    void *reset;
    EFI_STATUS (EFIAPI *read)(struct console_input *, struct input_key *);
    void *wait_key;
};
typedef EFI_STATUS (EFIAPI *locate_fn)(unsigned, struct efi_guid *, void *,
                                      UINTN *, EFI_HANDLE **);
typedef EFI_STATUS (EFIAPI *wait_fn)(UINTN, void **, UINTN *);
typedef void (EFIAPI *reset_fn)(unsigned, EFI_STATUS, UINTN, void *);

static struct efi_guid loaded_guid = {0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct efi_guid path_guid = {0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct efi_guid block_guid = {0x964e5b21,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};

struct installer_extent { uint64_t first, bytes, offset; };
#include "installer_payload.h"

static struct si245_workspace work;
static _Alignas(4096) uint8_t transfer[SI245_WINDOW];
enum { PATH_LIMIT = 4096 };
struct target {
    struct efi_boot_services *bs;
    EFI_HANDLE handle;
    struct blockio *bio;
    uint32_t media_id;
    uint64_t sectors;
    size_t path_bytes;
    uint8_t path[PATH_LIMIT];
    bool confirmed;
};

static bool equal(const uint8_t *a, const uint8_t *b, size_t count)
{
    for (size_t i = 0; i < count; ++i) if (a[i] != b[i]) return false;
    return true;
}
static void copy(uint8_t *out, const uint8_t *in, size_t count)
{
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
}

/* Firmware device path, not a string or a pointer-derived identity.
 * Refuse malformed and multi-instance paths; no truncation. */
static bool device_path(struct efi_boot_services *bs, EFI_HANDLE handle,
                        const uint8_t **out, size_t *bytes)
{
    void *p = 0;
    if (bs->handle_protocol(handle, &path_guid, &p) != EFI_SUCCESS || !p)
        return false;
    const uint8_t *path = p;
    for (size_t at = 0; at <= PATH_LIMIT - 4;) {
        const uint8_t *node = path + at;
        const size_t n = node[2] | ((size_t)node[3] << 8);
        if (n < 4 || n > PATH_LIMIT - at) return false;
        if (node[0] == 0x7f) {
            if (node[1] != 0xff || n != 4 || !at) return false;
            *out = path;
            *bytes = at;
            return true;
        }
        at += n;
    }
    return false;
}

static bool source_overlap(const uint8_t *a, size_t an,
                           const uint8_t *b, size_t bn)
{
    const size_t n = an < bn ? an : bn;
    return equal(a, b, n);
}

static bool target_find(struct efi_boot_services *bs, EFI_HANDLE image,
                        struct target *out)
{
    void *p = 0;
    if (bs->handle_protocol(image, &loaded_guid, &p) != EFI_SUCCESS || !p)
        return false;
    const EFI_HANDLE source = ((struct efi_loaded_image *)p)->device_handle;
    const uint8_t *source_path;
    size_t source_bytes;
    p = 0;
    if (!source || !device_path(bs, source, &source_path, &source_bytes) ||
        bs->handle_protocol(source, &block_guid, &p) != EFI_SUCCESS || !p)
        return false;
    const struct blockio *source_io = p;
    if (!source_io->media || !source_io->media->present || !source_io->media->readonly)
        return false;

    if (bs->hdr.header_size < 320) return false;
    locate_fn locate = *(locate_fn *)((uint8_t *)bs + 312);
    UINTN count = 0;
    EFI_HANDLE *handles = 0;
    if (!locate || locate(2, &block_guid, 0, &count, &handles) != EFI_SUCCESS || !handles)
        return false;
    bool ok = true;
    unsigned found = 0;
    for (UINTN i = 0; i < count; ++i) {
        p = 0;
        if (bs->handle_protocol(handles[i], &block_guid, &p) != EFI_SUCCESS || !p) {
            ok = false;
            break;
        }
        struct blockio *bio = p;
        const struct media *m = bio->media;
        if (!m) { ok = false; break; }
        if (!m->present || m->partition || m->readonly) continue;

        const uint8_t *path;
        size_t bytes;
        /* Never choose one writable target while another is present,
         * even if that other disk uses an unsupported sector size. */
        if (++found != 1 || handles[i] == source || bio == source_io ||
            m->removable || m->block_size != 512 || m->last == UINT64_MAX ||
            m->align > 4096 || (m->align && (m->align & (m->align - 1))) ||
            !bio->read || !bio->write || !bio->flush ||
            !device_path(bs, handles[i], &path, &bytes) ||
            source_overlap(path, bytes, source_path, source_bytes)) {
            ok = false;
            break;
        }
        out->bs = bs;
        out->handle = handles[i];
        out->bio = bio;
        out->media_id = m->id;
        out->sectors = m->last + 1;
        out->path_bytes = bytes;
        copy(out->path, path, bytes);
    }
    return bs->free_pool(handles) == EFI_SUCCESS && ok && found == 1;
}

static bool current(const struct target *t)
{
    void *p = 0;
    const uint8_t *path;
    size_t bytes;
    if (t->bs->handle_protocol(t->handle, &block_guid, &p) != EFI_SUCCESS ||
        p != t->bio || !device_path(t->bs, t->handle, &path, &bytes) ||
        bytes != t->path_bytes || !equal(path, t->path, bytes)) return false;
    const struct media *m = t->bio->media;
    return m && m->present && !m->partition && !m->removable && !m->readonly &&
        m->id == t->media_id && m->block_size == 512 && m->last != UINT64_MAX &&
        m->last + 1 == t->sectors && m->align <= 4096 &&
        (!m->align || !(m->align & (m->align - 1)));
}

static bool range(const struct target *t, uint64_t first, size_t count)
{
    return count && count <= sizeof transfer / 512 &&
        first < t->sectors && count <= t->sectors - first && current(t);
}

static bool read_target(void *ctx, uint64_t first, size_t count, uint8_t *out)
{
    struct target *t = ctx;
    if (!range(t, first, count) ||
        t->bio->read(t->bio, t->media_id, first, count * 512, transfer) != EFI_SUCCESS ||
        !current(t)) return false;
    copy(out, transfer, count * 512);
    return true;
}

static bool write_target(void *ctx, uint64_t first, size_t count, const uint8_t *in)
{
    struct target *t = ctx;
    if (!t->confirmed || !range(t, first, count)) return false;
    copy(transfer, in, count * 512);
    return t->bio->write(t->bio, t->media_id, first, count * 512, transfer) == EFI_SUCCESS &&
        current(t);
}

static bool flush_target(void *ctx)
{
    struct target *t = ctx;
    return t->confirmed && current(t) && t->bio->flush(t->bio) == EFI_SUCCESS && current(t);
}

static bool read_generation(void *ctx, uint64_t at, uint8_t *out, size_t count)
{
    (void)ctx;
    if (at > sizeof installer_generation || count > sizeof installer_generation - at)
        return false;
    copy(out, installer_generation + (size_t)at, count);
    return true;
}

/* Reconstruct only the installed loader's ESP, not a target disk image.
 * All zero ranges are explicit in the logical 64 MiB image. The core
 * hashes the entire reconstructed image against the embedded digest. */
static bool read_esp(void *ctx, uint64_t at, uint8_t *out, size_t count)
{
    (void)ctx;
    const uint64_t total = (uint64_t)SI245_ESP_SECTORS * 512;
    if (at > total || count > total - at) return false;
    for (size_t i = 0; i < count; ++i) out[i] = 0;
    for (size_t i = 0; i < sizeof installer_extents / sizeof installer_extents[0]; ++i) {
        const struct installer_extent *e = &installer_extents[i];
        if (e->first > total || e->bytes > total - e->first ||
            e->offset > sizeof installer_esp_bytes ||
            e->bytes > sizeof installer_esp_bytes - e->offset) return false;
        const uint64_t first = at > e->first ? at : e->first;
        const uint64_t end = at + count < e->first + e->bytes ? at + count : e->first + e->bytes;
        if (end > first)
            copy(out + (size_t)(first - at),
                 installer_esp_bytes + (size_t)(e->offset + first - e->first),
                 (size_t)(end - first));
    }
    return true;
}

/* Fresh independent UUIDs per install, never cloned from the ISO.
 * This initial x64 firmware path requires a genuine RDRAND provider. */
static bool random_ids(struct si245_ids *ids)
{
    uint32_t a = 1, b, c = 0, d;
    __asm__ volatile ("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    (void)b; (void)d;
    if (!(c & (UINT32_C(1) << 30))) return false;
    uint8_t *parts[] = {ids->disk, ids->part[0], ids->part[1], ids->part[2]};
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; ++i) {
        for (unsigned j = 0; j < 2; ++j) {
            uint64_t word = 0;
            uint8_t ok = 0;
            for (unsigned retry = 0; retry < 32 && !ok; ++retry)
                __asm__ volatile ("rdrand %0; setc %1" : "=r"(word), "=qm"(ok) :: "cc");
            if (!ok) return false;
            for (unsigned k = 0; k < 8; ++k)
                parts[i][8 * j + k] = (uint8_t)(word >> (8 * k));
        }
        parts[i][7] = (parts[i][7] & 15u) | 0x40u;
        parts[i][8] = (parts[i][8] & 63u) | 0x80u;
    }
    return true;
}

static void say(struct efi_system_table *table, const char *text)
{
    arch_puts(text);
    if (!table->con_out || !table->con_out->output_string) return;
    CHAR16 line[128];
    size_t n = 0;
    while (*text) {
        if (*text == '\n') line[n++] = '\r';
        line[n++] = (uint8_t)*text++;
        if (n >= sizeof line / sizeof line[0] - 2 || !*text) {
            line[n] = 0;
            (void)table->con_out->output_string(table->con_out, line);
            n = 0;
        }
    }
}

static void number(struct efi_system_table *table, uint64_t value)
{
    char reverse[20], text[21];
    unsigned n = 0;
    do { reverse[n++] = (char)('0' + value % 10); value /= 10; } while (value);
    for (unsigned i = 0; i < n; ++i) text[i] = reverse[n - 1 - i];
    text[n] = 0;
    say(table, text);
}

static void serial_number(uint64_t value)
{
    char reverse[20];
    unsigned n = 0;
    do { reverse[n++] = (char)('0' + value % 10); value /= 10; } while (value);
    while (n) arch_putc(reverse[--n]);
}

static void field247(const char *key, uint64_t value)
{
    arch_puts(key);
    serial_number(value);
}

static void pci_observed(void *ctx, unsigned segment, unsigned bus,
    unsigned device, unsigned function, uint16_t vendor, uint16_t product,
    uint8_t base, uint8_t sub, uint8_t interface)
{
    (void)ctx;
    arch_puts("STYLEOS INSTALL247 PCI");
    field247(" segment=", segment); field247(" bus=", bus);
    field247(" device=", device); field247(" function=", function);
    field247(" vendor=", vendor); field247(" product=", product);
    field247(" class=", base); field247(" subclass=", sub);
    field247(" interface=", interface);
    arch_putc('\n');
}

static const char *firmware_flag_name(enum firmware_flag flag)
{
    if (flag == FIRMWARE_ON) return "on";
    if (flag == FIRMWARE_OFF) return "off";
    return "unknown";
}

static void firmware_review(struct efi_system_table *table)
{
    const struct installer_firmware r = installer_read_firmware(table);
    arch_puts("STYLEOS INSTALL249 FIRMWARE");
    field247(" uefi=", r.uefi_revision);
    field247(" revision=", r.firmware_revision);
    field247(" secure_boot=", r.secure_boot);
    field247(" setup_mode=", r.setup_mode);
    arch_putc('\n');

    say(table, "Firmware: UEFI x64 ");
    number(table, r.uefi_revision >> 16);
    say(table, ".");
    number(table, r.uefi_revision & 65535u);
    say(table, "\nSecure Boot reported: ");
    say(table, firmware_flag_name(r.secure_boot));
    say(table, "; Setup Mode: ");
    say(table, firmware_flag_name(r.setup_mode));
    say(table, "\nSecure Boot compatibility not verified.\n");
}

static void hardware_review(struct efi_system_table *table)
{
    struct si247_hardware r;
    si247_collect(table->boot_services, &r, pci_observed, 0);
    arch_puts("STYLEOS INSTALL247 CPU vendor=");
    arch_puts(r.vendor);
    field247(" known=", r.cpu_known);
    field247(" present=", r.cpu.present);
    field247(" enabled=", r.cpu.enabled);
    field247(" cores=", r.cpu.cores);
    arch_putc('\n');
    arch_puts("STYLEOS INSTALL247 MEMORY");
    field247(" known=", r.memory_known);
    field247(" conventional=", r.conventional_bytes);
    arch_putc('\n');
    arch_puts("STYLEOS INSTALL247 DISPLAY");
    field247(" known=", r.display_known);
    field247(" width=", r.width);
    field247(" height=", r.height);
    arch_putc('\n');
    arch_puts("STYLEOS INSTALL247 PCI SUMMARY");
    field247(" complete=", r.pci_complete);
    field247(" total=", r.pci_count);
    field247(" storage=", r.storage_count);
    field247(" display=", r.display_count);
    field247(" network=", r.network_count);
    field247(" audio=", r.audio_count);
    field247(" usb=", r.usb_count);
    arch_putc('\n');

    say(table, "Hardware detected by firmware (driver support not verified):\n");
    say(table, "CPU: "); say(table, r.vendor);
    if (r.cpu_known) {
        say(table, ", enabled logical CPUs: "); number(table, r.cpu.enabled);
    } else say(table, ", topology unknown");
    say(table, "\nAvailable conventional memory: ");
    if (r.memory_known) { number(table, r.conventional_bytes / 1048576); say(table, " MiB"); }
    else say(table, "unknown");
    say(table, "\nFirmware display: ");
    if (r.display_known) {
        number(table, r.width); say(table, " x "); number(table, r.height);
    } else say(table, "unknown");
    say(table, "\nPCI devices observed: "); number(table, r.pci_count);
    say(table, r.pci_complete ? " (firmware census)\n" : " (partial/unknown)\n");
    say(table, "Storage: "); number(table, r.storage_count);
    say(table, "  Display: "); number(table, r.display_count);
    say(table, "  Network: "); number(table, r.network_count);
    say(table, "  Audio: "); number(table, r.audio_count);
    say(table, "  USB: "); number(table, r.usb_count);
    say(table, "\n");
}

static bool confirm(struct efi_system_table *table)
{
    struct console_input *in = table->con_in;
    wait_fn wait = (wait_fn)table->boot_services->wait_for_event;
    if (!in || !in->read || !in->wait_key || !wait) return false;
    for (;;) {
        struct input_key key;
        UINTN index = 0;
        if (wait(1, &in->wait_key, &index) != EFI_SUCCESS) return false;
        if (in->read(in, &key) != EFI_SUCCESS) continue;
        if (key.unicode == 13 && !key.scan) return true;
        if (key.unicode == 27 || key.scan == 0x17) return false;
    }
}

static _Noreturn void poweroff(struct efi_system_table *table)
{
    struct efi_table_header *rt = table->runtime_services;
    if (rt && rt->signature == UINT64_C(0x56524553544e5552) && rt->header_size >= 112) {
        reset_fn reset = *(reset_fn *)((uint8_t *)rt + 104);
        if (reset) {
            arch_puts("STYLEOS INSTALL246 POWER OFF\n");
            reset(2, EFI_SUCCESS, 0, 0);
        }
    }
    arch_puts("STYLEOS INSTALL246 POWER OFF FAILED\n");
    arch_halt();
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, struct efi_system_table *table)
{
    arch_console_init();
    arch_puts("STYLEOS INSTALL246 START\n");
    if (!table || table->hdr.signature != EFI_SYSTEM_TABLE_SIGNATURE ||
        !table->boot_services || !table->con_out || !table->con_out->output_string)
        return EFI_INVALID_PARAMETER;
    struct efi_boot_services *bs = table->boot_services;
    if (bs->hdr.signature != EFI_BOOT_SERVICES_SIGNATURE || !bs->handle_protocol ||
        !bs->allocate_pool || !bs->free_pool || bs->hdr.header_size < EFI_WATCHDOG_END)
        return EFI_INVALID_PARAMETER;
    efi_watchdog_fn watchdog = *(efi_watchdog_fn *)((uint8_t *)bs + EFI_WATCHDOG_OFFSET);
    if (!watchdog || watchdog(0, 0, 0, 0) != EFI_SUCCESS) return EFI_DEVICE_ERROR;

    say(table, "\nStyleOS installation\n");
    firmware_review(table);
    hardware_review(table);

    static struct target target;
    struct si245_ids ids;
    struct si245_layout layout;
    if (!target_find(bs, image, &target) || !random_ids(&ids) ||
        !si245_plan(target.sectors, &ids, &layout)) {
        say(table, "No unique supported target or fresh disk identity. Nothing written.\n");
        arch_puts("STYLEOS INSTALL246 REFUSED\n");
        poweroff(table);
    }

    say(table, "One writable fixed disk. Capacity: ");
    number(table, target.sectors / 2048);
    say(table, " MiB. Source media is read-only.\n");
    say(table, "Only a completely blank disk is supported.\n");
    say(table, "Enter: confirm installation to this disk. Esc: cancel.\n");
    arch_puts("STYLEOS INSTALL246 CONFIRM READY\n");
    if (!confirm(table)) {
        say(table, "Cancelled. Nothing written.\n");
        arch_puts("STYLEOS INSTALL246 CANCELLED\n");
        poweroff(table);
    }

    struct si245_media media = {
        .generation = {read_generation, 0, sizeof installer_generation},
        .esp = {read_esp, 0, (uint64_t)SI245_ESP_SECTORS * 512},
    };
    copy(media.public_key, installer_public, 32);
    copy(media.esp_sha512, installer_esp_hash, 64);
    size_t nodes, runs, bytes;
    void *memory = 0;
    if (!current(&target) ||
        !pg130_scratch_size(&layout.geometry, &nodes, &runs, &bytes) ||
        bs->allocate_pool(EFI_LOADER_DATA, bytes, &memory) != EFI_SUCCESS || !memory ||
        !pg130_scratch_bind(&work.pool.scratch, &layout.geometry, memory, bytes)) {
        say(table, "Target changed or memory unavailable. Nothing written.\n");
        arch_puts("STYLEOS INSTALL246 REFUSED\n");
        poweroff(table);
    }
    const struct si245_target io = {
        &target, target.sectors, read_target, write_target, flush_target,
    };
    target.confirmed = true;
    say(table, "Checking target, signature and installing. Do not remove media or power off.\n");
    const enum si245_status result = si245_install(&work, &io, &ids, &media, true);
    target.confirmed = false;
    /* Keep machine-readable receipts off UEFI ConOut, which may mirror serial. */
    arch_puts("STYLEOS INSTALL246 RESULT status=");
    serial_number(result);
    arch_putc('\n');
    if (result != SI245_OK) {
        say(table, "\nInstallation refused or incomplete. Do not boot this target.\n");
        poweroff(table);
    }
    if (bs->free_pool(memory) != EFI_SUCCESS) {
        say(table, "\nInstallation verified; firmware memory release failed. Powering off.\n");
        poweroff(table);
    }
    say(table, "\nInstallation verified. Press Enter to power off. Remove ISO before boot.\n");
    arch_puts("STYLEOS INSTALL246 COMPLETE\n");
    (void)confirm(table);
    poweroff(table);
}
