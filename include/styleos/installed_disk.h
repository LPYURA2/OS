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

#endif
