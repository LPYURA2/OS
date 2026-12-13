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
/* Bind publication to the authenticated manifest returned by export/review;
 * even a different validly signed capsule must not replace the exact output. */
enum po64_status sc133_publish_exact(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,sc133_read,void *,uint64_t,const uint8_t[32],const struct sc133_manifest *,
 bool (*)(void *),void *,struct po64_row *);
/* Same-volume publication from an exclusive, unreferenced transient stage. */
enum po64_status sc133_publish_staged_exact(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,const struct po133_transient_stage *,sc133_read,void *,const uint8_t[32],
 const struct sc133_manifest *,bool (*)(void *),void *,struct po64_row *);
/* State-only archive publication, separate from ordinary package export. */
enum po64_status sc133_publish_state_staged_exact(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,const struct po133_transient_stage *,sc133_read,void *,const uint8_t[32],
 const struct sc133_state_manifest *,bool (*)(void *),void *,struct po64_row *);
/* Publish only the exact workspace envelope previously fully reviewed by
 * the workspace exporter. The transient stage stays exclusively owned
 * until publication; the ordinary app installer never accepts this format. */
enum po64_status sc133_publish_workspace_staged_exact(struct po64_service *,struct po64_snapshot,
 const struct sd64_key *,const struct po133_transient_stage *,sc133_read,void *,const uint8_t[32],
 const struct sc133_workspace_manifest *,bool (*)(void *),void *,struct po64_row *);
#endif
