#include <styleos/installer_245.h>
#include <styleos/crc32.h>
#include "monocypher-ed25519.h"

/* Standalone format unit: link only into an installer or host fixture.
 * Reuse the canonical paged format routines, not a second disk format. */
#ifndef STYLEFS_HOST_FORMAT
#error "installer requires explicitly enabled fresh-volume format support"
#endif

static bool equal(const uint8_t *a, const uint8_t *b, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

static bool zero(const uint8_t *p, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (p[i]) return false;
    return true;
}

static void copy(uint8_t *out, const uint8_t *in, size_t count)
{
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
}

static void put(uint8_t *p, uint64_t value, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static uint32_t checksum(const uint8_t *p, size_t count)
{
    return ~style_crc32_update(UINT32_MAX, p, count);
}

bool si245_plan(uint64_t sectors, const struct si245_ids *ids,
                struct si245_layout *out)
{
    if (!ids || !out || sectors > INT64_MAX / SI245_SECTOR) return false;
    const uint64_t start = SI245_ESP_START + SI245_ESP_SECTORS + SI245_CONTROL_SECTORS;
    if (sectors < start + 33 + 2048) return false;
    if (zero(ids->disk, 16)) return false;
    for (unsigned i = 0; i < IP130_ROLES; ++i) {
        if (zero(ids->part[i], 16) || equal(ids->part[i], ids->disk, 16)) return false;
        for (unsigned j = 0; j < i; ++j)
            if (equal(ids->part[i], ids->part[j], 16)) return false;
    }

    struct si245_layout result = {0};
    copy(result.disk.id, ids->disk, 16);
    result.disk.part[IP130_ESP] = (struct installed_part){
        .first = SI245_ESP_START, .sectors = SI245_ESP_SECTORS,
    };
    result.disk.part[IP130_CONTROL] = (struct installed_part){
        .first = SI245_ESP_START + SI245_ESP_SECTORS, .sectors = SI245_CONTROL_SECTORS,
    };
    result.disk.part[IP130_POOL] = (struct installed_part){
        .first = start, .sectors = sectors - 33 - start,
    };
    for (unsigned i = 0; i < IP130_ROLES; ++i)
        copy(result.disk.part[i].id, ids->part[i], 16);

    /* Same geometry as install_stylefs.py: two equal metadata regions,
     * each with two page banks. No fixed-size system generation slot. */
    const uint64_t pool = result.disk.part[IP130_POOL].sectors;
    uint64_t pages = pool / 65536 + (pool % 65536 != 0);
    if (pages < 8) pages = 8;
    const uint64_t region = 2 + 16 * pages;
    if (pool <= 5 + 2 * region) return false;
    result.geometry = (struct pv64_geometry){
        .start = 2, .sectors = pool - 2, .dir_sectors = region,
        .inode_sectors = region, .data_start = 1,
    };
    size_t nodes, runs, bytes;
    if (!pg130_scratch_size(&result.geometry, &nodes, &runs, &bytes)) return false;
    *out = result;
    return true;
}

static bool target_read(void *ctx, uint64_t at, uint8_t *p)
{
    const struct si245_target *t = ctx;
    return at < t->sectors && t->read(t->context, at, 1, p);
}

static bool target_write(void *ctx, uint64_t at, const uint8_t *p)
{
    const struct si245_target *t = ctx;
    return at < t->sectors && t->write(t->context, at, 1, p);
}

static bool target_flush(void *ctx)
{
    const struct si245_target *t = ctx;
    return t->flush(t->context);
}

struct pool_slice {
    const struct si245_target *target;
    struct installed_part part;
};

static bool pool_read(void *ctx, uint64_t at, uint8_t *p)
{
    const struct pool_slice *s = ctx;
    return at < s->part.sectors &&
        target_read((void *)s->target, s->part.first + at, p);
}

static bool pool_write(void *ctx, uint64_t at, const uint8_t *p)
{
    const struct pool_slice *s = ctx;
    return at < s->part.sectors &&
        target_write((void *)s->target, s->part.first + at, p);
}

static bool pool_flush(void *ctx)
{
    const struct pool_slice *s = ctx;
    return target_flush((void *)s->target);
}

static enum si245_status blank_target(struct si245_workspace *w,
                                     const struct si245_target *target)
{
    const size_t window = sizeof w->window / SI245_SECTOR;
    for (uint64_t at = 0; at < target->sectors;) {
        const uint64_t left = target->sectors - at;
        const size_t count = left < window ? (size_t)left : window;
        if (!target->read(target->context, at, count, w->window)) return SI245_IO;
        if (!zero(w->window, count * SI245_SECTOR)) return SI245_NOT_BLANK;
        at += count;
    }
    return SI245_OK;
}

static bool esp_authenticated(struct si245_workspace *w, const struct si245_media *media)
{
    crypto_sha512_ctx sha;
    crypto_sha512_init(&sha);
    for (uint64_t at = 0; at < media->esp.size;) {
        const uint64_t left = media->esp.size - at;
        const size_t count = left < sizeof w->window ? (size_t)left : sizeof w->window;
        if (!media->esp.read(media->esp.context, at, w->window, count)) return false;
        crypto_sha512_update(&sha, w->window, count);
        at += count;
    }
    uint8_t hash[64];
    crypto_sha512_final(&sha, hash);
    return equal(hash, media->esp_sha512, sizeof hash);
}

static bool install_esp(struct si245_workspace *w, const struct si245_target *target,
                        const struct si245_media *media)
{
    const size_t window = sizeof w->window / SI245_SECTOR;
    for (uint64_t at = 0; at < SI245_ESP_SECTORS;) {
        const uint64_t left = SI245_ESP_SECTORS - at;
        const size_t count = left < window ? (size_t)left : window;
        if (!media->esp.read(media->esp.context, at * SI245_SECTOR,
                             w->window, count * SI245_SECTOR)) return false;
        /* Entire target was proven zero. Avoid needless zero writes. */
        if (!zero(w->window, count * SI245_SECTOR) &&
            !target->write(target->context, SI245_ESP_START + at, count, w->window))
            return false;
        at += count;
    }
    if (!target->flush(target->context)) return false;

    crypto_sha512_ctx sha;
    crypto_sha512_init(&sha);
    for (uint64_t at = 0; at < SI245_ESP_SECTORS;) {
        const uint64_t left = SI245_ESP_SECTORS - at;
        const size_t count = left < window ? (size_t)left : window;
        if (!target->read(target->context, SI245_ESP_START + at, count, w->window))
            return false;
        crypto_sha512_update(&sha, w->window, count * SI245_SECTOR);
        at += count;
    }
    uint8_t hash[64];
    crypto_sha512_final(&sha, hash);
    return equal(hash, media->esp_sha512, sizeof hash);
}

static bool write_geometry(const struct si245_target *target, const struct si245_layout *layout)
{
    const struct installed_part *part = &layout->disk.part[IP130_POOL];
    const struct pv64_geometry *g = &layout->geometry;
    uint8_t sector[512] = {0};
    copy(sector, (const uint8_t *)"STYPGV01", 8);
    put(sector + 8, 1, 4);
    put(sector + 12, 512, 4);
    put(sector + 16, part->sectors, 8);
    put(sector + 24, g->dir_sectors, 8);
    put(sector + 32, g->inode_sectors, 8);
    put(sector + 40, g->data_start, 8);
    copy(sector + 48, part->id, 16);
    put(sector + 64, checksum(sector, sizeof sector), 4);
    if (!target_write((void *)target, part->first, sector) ||
        !target_write((void *)target, part->first + 1, sector) ||
        !target_flush((void *)target)) return false;
    struct pv64_geometry reopened;
    bool redundant = false;
    return installed_volume_open(target_read, (void *)target, part, &reopened, &redundant) &&
        redundant && reopened.start == g->start && reopened.sectors == g->sectors &&
        reopened.dir_sectors == g->dir_sectors && reopened.inode_sectors == g->inode_sectors &&
        reopened.data_start == g->data_start;
}

static bool format_pool(struct pg130_workspace *w, struct pool_slice *slice,
                        const struct pv64_geometry *g)
{
    const struct bs_backend backend = {
        slice, 1, slice->part.sectors, true, false, pool_read, pool_write, pool_flush,
    };
    const uint64_t data = g->sectors - 2 - g->dir_sectors - g->inode_sectors;
    struct pp64_layout layout = {
        .owner = 1, .dir_sectors = g->dir_sectors, .inode_sectors = g->inode_sectors,
        .data_sectors = data, .data_start = g->data_start,
    };
    uint64_t generation;
    if (bs_attach(&w->block, &backend, &generation) != BS_OK) return false;
    const unsigned rw = BS_READ | BS_WRITE;
    bool ok =
        bs_grant_range(&w->block, generation, 1, g->start, 2, rw, &layout.receipt) == BS_OK &&
        bs_grant_range(&w->block, generation, 1, g->start + 2,
                       g->dir_sectors, rw, &layout.dir) == BS_OK &&
        bs_grant_range(&w->block, generation, 1, g->start + 2 + g->dir_sectors,
                       g->inode_sectors, rw, &layout.inode) == BS_OK &&
        bs_grant_range(&w->block, generation, 1, g->start + 2 + g->dir_sectors + g->inode_sectors,
                       data, rw, &layout.data) == BS_OK;
    struct pp64_pair pair;
    if (ok) ok =
        dc64_provision(&w->block, 1, layout.dir, g->dir_sectors) == DC64_OK &&
        ir64_provision(&w->block, 1, layout.inode, g->inode_sectors,
                       data, g->data_start) == IP64_OK &&
        pp64_provision_ids(&w->block, &layout, &w->work.pair, pg130_nodes(w),
                          pg130_node_cap(w), pg130_runs(w), pg130_run_cap(w), &pair) == PP64_OK;
    const bool revoked = bs_revoke_owner(&w->block, 1) == BS_OK;
    const bool detached = bs_detach(&w->block, generation) == BS_OK;
    return ok && revoked && detached;
}

static struct sd64_key key(uint64_t parent, const char *name)
{
    struct sd64_key k = {.parent = parent};
    while (*name && k.length < SD64_NAME) k.name[k.length++] = (uint8_t)*name++;
    if (*name) k.length = 0;
    return k;
}

static bool folder(struct po64_service *fs, uint64_t parent, const char *name, uint64_t *id)
{
    struct sd64_key k = key(parent, name);
    struct po64_snapshot snapshot;
    if (!k.length || po64_snapshot(fs, &snapshot) != PO64_OK ||
        po64_mkdir(fs, snapshot, &k, 0) != PO64_OK) return false;
    *id = fs->pair.id_floor;
    return true;
}

static bool seed_tree(struct po64_service *fs, const struct pg130_source *source)
{
    uint64_t system, data, users, profile, ignored;
    const char *const folders[] = {
        "Загрузки", "Документы", "Проекты", "Музыка", "Изображения", "Видео",
    };
    if (!folder(fs, 1, "System", &system) || system != 2 ||
        !folder(fs, 1, "Data", &data) || data != 3 ||
        !folder(fs, data, "Apps", &ignored) ||
        !folder(fs, data, "Users", &users) ||
        !folder(fs, users, "1", &profile) ||
        !folder(fs, data, "Обновления", &ignored)) return false;
    for (size_t i = 0; i < sizeof folders / sizeof folders[0]; ++i)
        if (!folder(fs, profile, folders[i], &ignored)) return false;

    struct sd64_key k = key(system, "Generation.supdate");
    struct po64_snapshot snapshot;
    struct po64_row row;
    return po64_snapshot(fs, &snapshot) == PO64_OK &&
        po64_create_file(fs, snapshot, &k, source->size,
                        source->read, source->context, &row) == PO64_OK;
}

static bool source_equal(void *ctx, uint64_t at, const uint8_t *data, size_t count)
{
    const struct pg130_source *source = ctx;
    uint8_t buffer[512];
    if (at > source->size || count > source->size - at) return false;
    while (count) {
        const size_t n = count < sizeof buffer ? count : sizeof buffer;
        if (!source->read(source->context, at, buffer, n) || !equal(data, buffer, n))
            return false;
        at += n;
        data += n;
        count -= n;
    }
    return true;
}

static bool pool_visit(struct pg130_workspace *w, struct pool_slice *slice,
                       const struct pv64_geometry *g, const struct si245_media *media,
                       const struct im_manifest *expected, bool seed)
{
    const struct bs_backend backend = {
        slice, 1, slice->part.sectors, seed, false, pool_read,
        seed ? pool_write : 0, seed ? pool_flush : 0,
    };
    uint64_t generation;
    if (bs_attach(&w->block, &backend, &generation) != BS_OK) return false;
    struct pv64_volume *v = &w->volume;
    bool ok = pv64_mount(v, &w->block, generation, 1, g, seed, &w->work,
        pg130_nodes(w), pg130_node_cap(w), pg130_runs(w),
        seed ? pg130_previous(w) : 0, pg130_run_cap(w)) == PO64_OK;
    if (ok && seed) ok = seed_tree(&v->objects, &media->generation);
    if (ok) {
        struct po64_row row;
        struct im_manifest actual;
        struct po64_snapshot snapshot;
        uint64_t token = 0;
        ok = pg130_selected(&v->objects, media->public_key, &row, &actual, &snapshot) &&
            row.bytes == media->generation.size && actual.build == expected->build &&
            actual.bytes == expected->bytes && equal(actual.digest, expected->digest, 64) &&
            po64_grant(&v->objects, 1, &row.entry.key, row.entry.target, row.revision, &token) == PO64_OK;
        if (ok) {
            ok = po64_read(&v->objects, 1, token, source_equal,
                           (void *)&media->generation) == PO64_OK;
            if (po64_revoke(&v->objects, 1, token) != PO64_OK) ok = false;
        }
    }
    const bool closed = pv64_close(v) == PO64_OK;
    const bool detached = bs_detach(&w->block, generation) == BS_OK;
    return ok && closed && detached;
}

static void partition_table(struct si245_workspace *w, const struct si245_layout *layout)
{
    const uint8_t types[3][16] = {
        {0x28,0x73,0x2a,0xc1,0x1f,0xf8,0xd2,0x11,0xba,0x4b,0,0xa0,0xc9,0x3e,0xc9,0x3b},
        {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,1,0x34,0x69,0x10,0x8d,0x71,1},
        {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,1,0x34,0x69,0x10,0x8d,0x71,5},
    };
    const char *labels[] = {"StyleOS ESP", "StyleOS Boot State", "StyleOS Pool"};
    for (size_t i = 0; i < sizeof w->table; ++i) w->table[i] = 0;
    for (unsigned i = 0; i < IP130_ROLES; ++i) {
        const struct installed_part *part = &layout->disk.part[i];
        uint8_t *entry = w->table + 128 * i;
        copy(entry, types[i], 16);
        copy(entry + 16, part->id, 16);
        put(entry + 32, part->first, 8);
        put(entry + 40, part->first + part->sectors - 1, 8);
        for (unsigned j = 0; labels[i][j]; ++j) entry[56 + 2 * j] = (uint8_t)labels[i][j];
    }
}

static bool gpt_copy(struct si245_workspace *w, const struct si245_target *target,
                     const struct si245_layout *layout, bool backup)
{
    const uint64_t last = target->sectors - 1;
    const uint64_t here = backup ? last : 1;
    const uint64_t array = backup ? last - 32 : 2;
    uint8_t sector[512] = {0};
    copy(sector, (const uint8_t *)"EFI PART", 8);
    put(sector + 8, 0x10000, 4);
    put(sector + 12, 92, 4);
    put(sector + 24, here, 8);
    put(sector + 32, backup ? 1 : last, 8);
    put(sector + 40, 34, 8);
    put(sector + 48, last - 33, 8);
    copy(sector + 56, layout->disk.id, 16);
    put(sector + 72, array, 8);
    put(sector + 80, 128, 4);
    put(sector + 84, 128, 4);
    put(sector + 88, checksum(w->table, sizeof w->table), 4);
    put(sector + 16, checksum(sector, 92), 4);
    return target->write(target->context, array, 32, w->table) &&
        target_write((void *)target, here, sector) && target_flush((void *)target);
}

static bool publish_layout(struct si245_workspace *w, const struct si245_target *target,
                           const struct si245_layout *layout)
{
    partition_table(w, layout);
    if (!gpt_copy(w, target, layout, true) || !gpt_copy(w, target, layout, false)) return false;
    uint8_t mbr[512] = {0};
    put(mbr + 440, 0x5354594c, 4);
    mbr[448] = 2;
    mbr[450] = 0xee;
    mbr[451] = 0xff;
    mbr[452] = 0xff;
    mbr[453] = 0xff;
    put(mbr + 454, 1, 4);
    const uint64_t covered = target->sectors - 1;
    put(mbr + 458, covered > UINT32_MAX ? UINT32_MAX : covered, 4);
    mbr[510] = 0x55;
    mbr[511] = 0xaa;
    if (!target_write((void *)target, 0, mbr) || !target_flush((void *)target)) return false;
    struct installed_pool_disk actual;
    if (!installed_pool_open(target_read, (void *)target, target->sectors, &actual) ||
        !actual.redundant || !equal(actual.id, layout->disk.id, 16)) return false;
    for (unsigned i = 0; i < IP130_ROLES; ++i) {
        const struct installed_part *a = &actual.part[i], *b = &layout->disk.part[i];
        if (a->first != b->first || a->sectors != b->sectors || !equal(a->id, b->id, 16))
            return false;
    }
    return true;
}

enum si245_status si245_install(struct si245_workspace *w,
    const struct si245_target *target, const struct si245_ids *ids,
    const struct si245_media *media, bool confirmed)
{
    if (!confirmed) return SI245_CANCELLED;
    if (!w || !target || !target->read || !target->write || !target->flush ||
        !media || !media->generation.read || !media->esp.read ||
        media->esp.size != (uint64_t)SI245_ESP_SECTORS * SI245_SECTOR ||
        media->generation.size < IM_HEADER || zero(media->esp_sha512, 64))
        return SI245_INVALID;
    struct si245_layout layout;
    if (!si245_plan(target->sectors, ids, &layout)) return SI245_CAPACITY;
    const struct pv64_geometry *g = &layout.geometry;
    const uint64_t free = g->sectors - 2 - g->dir_sectors - g->inode_sectors - g->data_start;
    /* Same ordinary object creation admission, including coexistence budget. */
    if (sfs64_sectors(media->generation.size) > free / 2) return SI245_CAPACITY;
    if (!pg130_workspace_matches(&w->pool, g) || w->pool.volume.attached ||
        w->pool.volume.objects.active || w->pool.block.busy || w->pool.writer.active)
        return SI245_INVALID;
    struct im_manifest expected;
    if (im_verify(media->generation.read, media->generation.context,
                  media->generation.size, media->generation.size,
                  media->public_key, &expected) != IM_OK ||
        !esp_authenticated(w, media)) return SI245_AUTH;
    enum si245_status blank = blank_target(w, target);
    if (blank != SI245_OK) return blank;

    /* Data and exact signed generation precede GPT publication. The existing
     * loader will not admit a target lacking its verified CONTROL journal. */
    struct pool_slice slice = {target, layout.disk.part[IP130_POOL]};
    if (!write_geometry(target, &layout) || !format_pool(&w->pool, &slice, g) ||
        !pool_visit(&w->pool, &slice, g, media, &expected, true) ||
        !pool_visit(&w->pool, &slice, g, media, &expected, false) ||
        !install_esp(w, target, media) || !publish_layout(w, target, &layout))
        return SI245_INCOMPLETE;

    const struct iu_io io = {(void *)target, target_read, target_write, target_flush};
    if (!pc130_open(&w->control, &io, target->sectors, true) ||
        !target_flush((void *)target) ||
        !pc130_open(&w->control, &io, target->sectors, false) ||
        !w->control.writable || w->control.hold.state.phase != UR130_FREE)
        return SI245_INCOMPLETE;
    return SI245_OK;
}
