#ifndef STYLEOS_STYLE_SPACE_133_H
#define STYLEOS_STYLE_SPACE_133_H
#include <styleos/stylefs_paged_object64.h>
/* Versioned, persistent workspace description, not a process memory dump.
 * All callbacks/buffers belong to the serialized supervisor. Readers must
 * name an immutable snapshot, never reenter StyleFS, and grant no authority. */
enum { SP133_HEADER=88, SP133_RECORD=48, SP133_NATIVE=1, SP133_WINSTYLE=2,
       SP133_MINIMIZED=1, SP133_MAXIMIZED=2, SP133_FOCUSED=4 };
typedef bool (*sp133_read)(void *,uint64_t,uint8_t *,size_t);
struct sp133_manifest { uint64_t count,payload_bytes; uint8_t digest[64]; };
struct sp133_window { uint32_t runtime,flags; int32_t x,y,width,height;
 uint64_t id_at,id_bytes,schema,state_at,state_bytes; };
/* Inspection validates the complete envelope before exposing metadata.
 * Window order is back-to-front; repeated app IDs describe distinct windows.
 * No PID, address, access token or executable authority is serialized. */
enum po64_status sp133_verify(sp133_read,void *,uint64_t,struct sp133_manifest *);
enum po64_status sp133_window_at(sp133_read,void *,uint64_t,uint64_t,struct sp133_window *);
/* Save into an already admitted profile directory. old==NULL creates;
 * otherwise old must be the exact destination row explicitly being replaced.
 * Recheck the staged stream during the existing atomic StyleFS transaction.
 * No restore or application dispatch; callers handle uncertain media results. */
enum po64_status sp133_save(struct po64_service *,struct po64_snapshot,const struct sd64_key *,
 const struct po64_row *,sp133_read,void *,uint64_t,bool (*)(void *),void *);
/* Supervisor-owned immutable capture records, in back-to-front order.
 * Identity and state are borrowed for the whole synchronous operation.
 * State is a provider-defined byte stream, not a process pointer or grant.
 * No count quota and no second full-sized allocation for serialization.
 * The existing scoped/atomic save path remains the only publication path. */
struct sp133_capture_window {
 uint32_t runtime,flags; int32_t x,y,width,height;
 const uint8_t *identity; size_t identity_bytes;
 uint64_t schema; const uint8_t *state; size_t state_bytes;
};
enum po64_status sp133_capture_save(struct po64_service *,struct po64_snapshot,const struct sd64_key *,
 const struct po64_row *,const struct sp133_capture_window *,size_t,bool (*)(void *),void *);
#endif
