#ifndef STYLEOS_INSTALLER_245_H
#define STYLEOS_INSTALLER_245_H

#include <styleos/pool_generation_130.h>

/* Standalone pre-desktop installer only; not a kernel/app capability.
 * The firmware adapter must own one stable, exclusive writable target
 * independently of the read-only installation source. No automatic erase,
 * device discovery, retry, or selection is performed here. */
enum {
    SI245_SECTOR = 512,
    SI245_ESP_START = 2048,
    SI245_ESP_SECTORS = 131072,
    SI245_CONTROL_SECTORS = 2048,
    SI245_WINDOW = 128 * 1024
};

struct si245_ids {
    uint8_t disk[16], part[IP130_ROLES][16];
};

struct si245_target {
    void *context;
    uint64_t sectors;
    bool (*read)(void *, uint64_t first, size_t count, uint8_t *);
    bool (*write)(void *, uint64_t first, size_t count, const uint8_t *);
    bool (*flush)(void *);
};

struct si245_media {
    struct pg130_source generation;
    struct pg130_source esp;
    /* Supplied by trusted installer build, not a file on the medium.
     * Binds the exact installed loader/ESP to the verified release key. */
    uint8_t public_key[32], esp_sha512[64];
};

struct si245_layout {
    struct installed_pool_disk disk;
    struct pv64_geometry geometry;
};

enum si245_status {
    SI245_OK, SI245_CANCELLED, SI245_INVALID, SI245_AUTH,
    SI245_CAPACITY, SI245_NOT_BLANK, SI245_IO, SI245_INCOMPLETE
};

/* Allocate scratch from the actual planned geometry before any write.
 * Caller owns zero-initialized work and exclusively bound scratch.
 * No compiled population quota in the standalone installer build. */
struct si245_workspace {
    struct pg130_workspace pool;
    struct pc130_control control;
    uint8_t window[SI245_WINDOW];
    uint8_t table[32 * SI245_SECTOR];
};

bool si245_plan(uint64_t sectors, const struct si245_ids *,
                struct si245_layout *);

/* Whole-target zero check after consent and media authentication.
 * Before the first write, any refusal leaves the target unchanged.
 * After a write attempt any failure is INCOMPLETE; never retry blindly.
 * Source, target identity, consent and scratch must remain stable.
 * The caller must not boot a failed target or automatically resume. */
enum si245_status si245_install(struct si245_workspace *,
    const struct si245_target *, const struct si245_ids *,
    const struct si245_media *, bool confirmed);

#endif
