#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <styleos/installer_245.h>
#include "monocypher-ed25519.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Host-only test adapter: accepts regular files only, no raw devices.
 * Test mode changes the simulated consent/media or injects a write failure. */
struct file { int fd; uint64_t size; struct stat st; };
struct target { struct file file; uint64_t writes, fail_at; };
static struct si245_workspace work;

static bool opened(struct file *f, const char *path, bool writable)
{
    f->fd = open(path, (writable ? O_RDWR : O_RDONLY) | O_NOFOLLOW);
    if (f->fd < 0 || fstat(f->fd, &f->st) || !S_ISREG(f->st.st_mode) ||
        f->st.st_size <= 0) return false;
    f->size = (uint64_t)f->st.st_size;
    return true;
}

static bool same_file(const struct file *a, const struct file *b)
{
    return a->st.st_dev == b->st.st_dev && a->st.st_ino == b->st.st_ino;
}

static bool source_read(void *ctx, uint64_t at, uint8_t *p, size_t count)
{
    const struct file *f = ctx;
    return at <= f->size && count <= f->size - at &&
        pread(f->fd, p, count, (off_t)at) == (ssize_t)count;
}

static bool disk_read(void *ctx, uint64_t first, size_t count, uint8_t *p)
{
    struct target *t = ctx;
    return first < t->file.size / 512 && count <= t->file.size / 512 - first &&
        source_read(&t->file, first * 512, p, count * 512);
}

static bool disk_write(void *ctx, uint64_t first, size_t count, const uint8_t *p)
{
    struct target *t = ctx;
    ++t->writes;
    if (t->fail_at && t->writes >= t->fail_at) return false;
    return first < t->file.size / 512 && count <= t->file.size / 512 - first &&
        pwrite(t->file.fd, p, count * 512, (off_t)(first * 512)) == (ssize_t)(count * 512);
}

static bool disk_flush(void *ctx)
{
    return fdatasync(((struct target *)ctx)->file.fd) == 0;
}

static bool hash_file(struct file *f, uint8_t hash[64])
{
    crypto_sha512_ctx sha;
    crypto_sha512_init(&sha);
    uint8_t chunk[4096];
    for (uint64_t at = 0; at < f->size;) {
        const size_t n = f->size - at < sizeof chunk ? (size_t)(f->size - at) : sizeof chunk;
        if (!source_read(f, at, chunk, n)) return false;
        crypto_sha512_update(&sha, chunk, n);
        at += n;
    }
    crypto_sha512_final(&sha, hash);
    return true;
}

int main(int argc, char **argv)
{
    if (argc != 6) return 2;
    const char *mode = argv[1];
    struct target t = {0};
    struct file package, esp, public;
    if (!opened(&t.file, argv[2], true) || !opened(&package, argv[3], false) ||
        !opened(&esp, argv[4], false) || !opened(&public, argv[5], false) ||
        t.file.size % 512 || public.size != 32 ||
        same_file(&t.file, &package) || same_file(&t.file, &esp) ||
        same_file(&t.file, &public)) return 2;
    struct si245_media media = {
        .generation = {source_read, &package, package.size},
        .esp = {source_read, &esp, esp.size},
    };
    if (!source_read(&public, 0, media.public_key, 32) ||
        !hash_file(&esp, media.esp_sha512)) return 2;
    /* Test-only trusted media hash is derived before corrupting the
     * expected value. Real installer embeds it at media build time. */
    if (!strcmp(mode, "bad-key")) media.public_key[0] ^= 1;
    else if (!strcmp(mode, "bad-esp")) media.esp_sha512[0] ^= 1;
    else if (!strcmp(mode, "interrupted")) t.fail_at = 3;
    else if (strcmp(mode, "install") && strcmp(mode, "cancel") &&
             strcmp(mode, "nonblank") && strcmp(mode, "small")) return 2;
    struct si245_ids ids = {
        .disk = {1, 2, 3, 4, 5, 6, 0x47, 8, 0x89, 10, 11, 12, 13, 14, 15, 16},
        .part = {{2, 2, 3, 4, 5, 6, 0x47, 8, 0x89, 10, 11, 12, 13, 14, 15, 16},
                 {3, 2, 3, 4, 5, 6, 0x47, 8, 0x89, 10, 11, 12, 13, 14, 15, 16},
                 {4, 2, 3, 4, 5, 6, 0x47, 8, 0x89, 10, 11, 12, 13, 14, 15, 16}},
    };
    const struct si245_target target = {&t, t.file.size / 512, disk_read, disk_write, disk_flush};
    struct si245_layout layout;
    void *memory = NULL;
    if (si245_plan(target.sectors, &ids, &layout)) {
        size_t nodes, runs, bytes;
        if (!pg130_scratch_size(&layout.geometry, &nodes, &runs, &bytes) ||
            !(memory = malloc(bytes)) ||
            !pg130_scratch_bind(&work.pool.scratch, &layout.geometry, memory, bytes))
            return 2;
    }
    enum si245_status status = si245_install(&work, &target, &ids, &media,
                                           strcmp(mode, "cancel") != 0);
    printf("INSTALL245 mode=%s status=%u writes=%llu\n", mode,
           (unsigned)status, (unsigned long long)t.writes);
    free(memory);
    close(public.fd);
    close(esp.fd);
    close(package.fd);
    close(t.file.fd);
    return (int)status;
}
