#ifndef STYLEOS_CAPSULE_FS_133_H
#define STYLEOS_CAPSULE_FS_133_H
#include <styleos/style_capsule_133.h>
#include <styleos/stylefs_paged_object64.h>
/* Supervisor authorizes the exact destination and owns the independent
 * staging reader for the whole call. No callbacks may reenter the broker.
 * No overwrite; uncertain media results require normal StyleFS recovery.
 * This publishes an archive, not an installed application. */
enum po64_status sc133_publish(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,sc133_read,void *,uint64_t,const uint8_t[32],
 bool (*)(void *),void *,struct po64_row *);
#endif
