#ifndef STYLEOS_INSTALLED_DISK_H
#define STYLEOS_INSTALLED_DISK_H

#include <styleos/stylefs_paged_volume64.h>

/* Firmware reads the ESP. Only the data partition is eligible for an
 * application block backend. Control and both generation slots are private. */
enum installed_role { INST_ESP, INST_CONTROL, INST_SYSTEM_A, INST_SYSTEM_B, INST_DATA, INST_ROLES };
struct installed_part { uint64_t first, sectors; uint8_t id[16]; };
struct installed_disk {
    uint8_t id[16];
    struct installed_part part[INST_ROLES];
    bool redundant;
};
typedef bool (*installed_read)(void *,uint64_t,uint8_t [512]);

/* Recognises the installer's partition contract. A single valid replica
 * permits recovery reads. Conflicting valid replicas prohibit admission. */
bool installed_disk_open(installed_read,void *,uint64_t,struct installed_disk *);
/* Geometry is relative to the partition backend, including two redundant
 * geometry sectors before the coordinated receipts. IDs bind to GPT. */
bool installed_volume_open(installed_read,void *,const struct installed_part *,
                           struct pv64_geometry *,bool *redundant);

/* Single-pool candidate layout: no fixed generation slots. Distinct GPT
 * type GUID for POOL prevents old A/B loader from accepting this format.
 * CONTROL reserves protected journal sectors, not image payload space.
 * A degraded replica conveys read-only recovery, never write authority.
 * This parser alone does not provide boot or update authorization. */
enum installed_pool_role { IP130_ESP, IP130_CONTROL, IP130_POOL, IP130_ROLES };
struct installed_pool_disk {
    uint8_t id[16];
    struct installed_part part[IP130_ROLES];
    bool redundant;
};
bool installed_pool_open(installed_read,void *,uint64_t,struct installed_pool_disk *);
/* Explicit shared data-only media (one paged StyleFS partition, no system
 * or CONTROL). Requires two identical valid GPT replicas and the entire
 * usable aligned span. This is format recognition, not user authorization. */
struct installed_shared_disk {
    uint8_t id[16];
    struct installed_part part;
};
bool installed_shared_open(installed_read,void *,uint64_t,struct installed_shared_disk *);
#endif
