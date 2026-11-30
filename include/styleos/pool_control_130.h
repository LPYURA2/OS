#ifndef STYLEOS_POOL_CONTROL_130_H
#define STYLEOS_POOL_CONTROL_130_H
#include <styleos/installed_update.h>
#include <styleos/update_reserve_130.h>
/* Private disk supervisor. Exclusive device ownership throughout lifetime.
 * Never copy live state. The hold journal is bound to the exact pool GUID
 * and data-relative extent geometry. Only CONTROL sectors 0 and 1 writable.
 * No raw application grants. No boot selector or signature authority. */
struct pc130_control {
    struct iu_io disk;
    struct installed_pool_disk layout;
    struct pv64_geometry geometry;
    struct ur130_journal hold;
    bool writable;
};
bool pc130_open(struct pc130_control *,const struct iu_io *,uint64_t sectors,bool initialize);
#endif
