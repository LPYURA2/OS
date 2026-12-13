#ifndef STYLEOS_SPACE_INTERNAL_133_H
#define STYLEOS_SPACE_INTERNAL_133_H
#include <styleos/style_space_133.h>
/* Internal to Space. Only the authenticated protected catalog may use this
 * unrestricted-mount publication path, after resolving its own destination.
 * Never expose to application IPC or the ordinary profile file broker. */
enum po64_status sp133_capture_save_trusted(struct po64_service *,struct po64_snapshot,const struct sd64_key *,
 const struct po64_row *,const struct sp133_capture_window *,size_t,bool (*)(void *),void *);
#endif
