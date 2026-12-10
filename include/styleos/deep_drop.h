#ifndef STYLEOS_DEEP_DROP_H
#define STYLEOS_DEEP_DROP_H
#include <styleos/native_window_channel.h>
#include <styleos/deep_drop_abi.h>
#include <styleos/runtime_table_132.h>
/* Trusted, serialized kernel API behind the CPL3 boundary. */
enum { DD_TEXT_MAX=DD_TEXT_LIMIT };
enum dd_status { DD_OK, DD_INVALID, DD_DENIED, DD_BUSY, DD_STALE, DD_CAPACITY, DD_EXHAUSTED };
enum dd_phase { DD_IDLE, DD_OFFERED, DD_ACCEPTED, DD_DELIVERED, DD_COMMITTING, DD_COMMITTED, DD_REJECTED };
struct dd_endpoint { uint32_t pid,window; uint64_t generation,root; };
struct dd_transfer {
 enum dd_phase phase;
 uint64_t id,deadline,selection_epoch;
 struct dd_endpoint source,target;
 size_t size;
 /* Stream uses the same bounded staging buffer, not a whole-object allocation. */
 uint64_t total,consumed,idle_ticks;
 unsigned content_type;
 bool streaming,empty_ready,direct_copy,supervisor_source,replace_copy,source_seen,target_seen,create_pending;
 uint16_t name_length;
 uint8_t name[DD_FILE_NAME_LIMIT];
 uint8_t text[DD_TEXT_MAX];
};
struct dd_service { struct nwc_service *channel; uint64_t last_id; struct dd_transfer active; struct kr132_table transfers; };
/* Legacy callers may use the inline slot; installed runtime binds a dynamically
 * allocated supervisor table. No source pointer retained.
 * now/deadline use a trusted monotonic clock, not caller-provided time.
 * All buffers must be distinct trusted kernel spans. */
bool dd_configure(struct dd_service *,struct kr132_allocator);
bool dd_pending(const struct dd_service *);
bool dd_can_offer(const struct dd_service *);
/* Trusted ephemeral record; never retain across growth or release. */
struct dd_transfer *dd_lookup(struct dd_service *,uint64_t id);
bool dd_endpoint_valid(struct dd_service *,struct dd_endpoint);
enum dd_status dd_init(struct dd_service *,struct nwc_service *);
enum dd_status dd_offer(struct dd_service *,struct dd_endpoint,struct dd_endpoint,
 const uint8_t *,size_t,uint64_t now,uint64_t deadline,bool gesture,uint64_t *id);
enum dd_status dd_accept(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now);
enum dd_status dd_deliver(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,
 uint8_t *out,size_t capacity,size_t *written);
enum dd_status dd_finish(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now);
enum dd_status dd_commit_prepare(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now);
enum dd_status dd_commit_report(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,bool success);
enum dd_status dd_receipt(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,uint64_t *success);
enum dd_status dd_replace_result(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,uint64_t *success);
enum dd_status dd_cancel(struct dd_service *,struct dd_endpoint,uint64_t id);
/* Trusted compositor: latest incomplete transfer involving this exact endpoint. */
bool dd_cancel_latest(struct dd_service *,struct dd_endpoint);
enum dd_status dd_stream_begin(struct dd_service *,struct dd_endpoint,struct dd_endpoint,
 uint64_t total,unsigned content_type,uint64_t now,uint64_t deadline,bool gesture,uint64_t *id);
/* Empty file source explicitly seals only after verifying the file. */
enum dd_status dd_stream_seal_empty(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now);
enum dd_status dd_file_name(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,uint8_t *,size_t,size_t *);
enum dd_status dd_stream_metadata(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,bool progress,uint64_t *value);
enum dd_status dd_stream_info(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,uint64_t *total);
enum dd_status dd_stream_write(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,const uint8_t *,size_t);
enum dd_status dd_stream_chunk(struct dd_service *,struct dd_endpoint,uint64_t id,uint64_t now,uint8_t *,size_t,size_t *written);
/* Scrub on expiry or lost endpoint authority; true iff a transfer was aborted. */
bool dd_reconcile(struct dd_service *,uint64_t now);
#endif
