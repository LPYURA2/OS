#ifndef STYLEOS_NATIVE_FILE_85_H
#define STYLEOS_NATIVE_FILE_85_H
#include <styleos/stylefs_paged_object64.h>
#include <styleos/user_session_runtime.h>
/* Trusted serialized adapter, not a syscall. Supervisor authorizes exact
 * file revision before grant; never grants arbitrary paths from apps.
 * Dedicated principal namespace high-bit | PID is reserved for this broker
 * in the mounted object service. One broker per service/registry lifetime.
 * All pointer arguments are trusted, disjoint kernel spans, not user VAs.
 * No concurrent call, registry reset or mutable callback into this adapter. */
enum { NF85_HANDLES=8,NF85_READ_MAX=4096 };
struct nf85_owner { uint32_t pid,session;uint64_t handle,root; };
struct nf85_grant { struct nf85_owner owner;uint64_t token,mount;unsigned rights;bool pending_delivery; };
struct nf85_service {
 struct po64_service *fs;
 const struct usr_runtime *sessions;
 struct nf85_grant grants[NF85_HANDLES]; /* historical unconfigured profile */
 struct kr132_table dynamic_grants;
 uint8_t scratch[NF85_READ_MAX];
 bool ready,busy;
};
/* Configure the trusted allocator immediately after start, before grants. */
bool nf85_configure_grants(struct nf85_service *,struct kr132_allocator);
static inline unsigned nf85_grant_capacity(const struct nf85_service *s){return kr132_enabled(&s->dynamic_grants)?s->dynamic_grants.capacity:NF85_HANDLES;}
static inline const struct nf85_grant *nf85_grant_at(const struct nf85_service *s,unsigned i){
 return i<nf85_grant_capacity(s)?(kr132_enabled(&s->dynamic_grants)?(const struct nf85_grant *)s->dynamic_grants.data:s->grants)+i:0;
}
enum po64_status nf85_start(struct nf85_service *,struct po64_service *,const struct usr_runtime *);
enum po64_status nf85_grant_read(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 const struct sd64_key *,uint64_t id,uint64_t revision,uint64_t *token);
/* Supervisor authorizes READ and/or WRITE on one existing revision.
 * No directory mutation, implicit path grants or automatic reauthorization. */
enum po64_status nf85_grant_access(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 const struct sd64_key *,uint64_t id,uint64_t revision,unsigned rights,uint64_t *token);
/* Stage 93: trusted explicit approval, then one-shot receipt by the exact
 * live selected owner. At most one undelivered grant per owner.
 * No path or requested rights are accepted from the untrusted receiver.
 * Offer may perform metadata I/O; receive never performs disk I/O. */
enum po64_status nf93_offer(struct nf85_service *,uint32_t,uint64_t,uint64_t,
 const struct sd64_key *,uint64_t,uint64_t,unsigned);
enum po64_status nf93_receive(struct nf85_service *,uint32_t,uint64_t,uint64_t,uint64_t *);
 /* Whole-file bounded read, never truncate; output/count unchanged on failure.
 * No byte is released before complete underlying checksum verification.
 * PO64_FULL means insufficient bounded capacity; later streaming API is separate. */
enum po64_status nf85_read(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t token,uint8_t *out,size_t capacity,size_t *bytes);
/* Bounded whole-file replacement, including empty files. Source is copied
 * to private scratch before durable transaction. On success all old object
 * grants expire; supervisor must explicitly authorize the new revision.
 * On uncertain publication fail closed, never retry automatically. */
enum po64_status nf85_write(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t token,const uint8_t *data,size_t bytes);
/* Trusted synchronous streaming bridge, NOT an app callback or syscall.
 * Chunk length <= NF85_READ_MAX, 64-bit offsets, callback cannot retain
 * scratch pointer, modify broker/registry/storage, or call user code.
 * Read bytes are provisional until return PO64_OK (checksum verified).
 * Receiver must discard staged output on any failure/cancel. Write uses
 * existing transactional staging, with no publication on cancellation.
 * This contract does NOT bound duration of the full operation; future
 * scheduler-safe asynchronous service must not run it in a trap handler. */
enum po64_status nf85_stream_read(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t token,pp64_sink,void *context,uint64_t *completed);
enum po64_status nf85_stream_write(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t token,uint64_t bytes,pp64_source,void *context);
enum po64_status nf85_close(struct nf85_service *,uint32_t pid,uint64_t handle,uint64_t root,uint64_t token);
/* Trusted lease retirement: only the exact existing READ grant and mount.
 * Does not require the old owner to be the selected session. No syscall. */
enum po64_status nf133_retire_read(struct nf85_service *,struct nf85_owner,uint64_t mount,uint64_t token);
/* Trusted periodic/termination reconciliation; dead or rebound owners,
 * revoked object grants and remounts are removed. Lock/switch only hides
 * live grants; it does not destroy them. */
size_t nf85_reconcile(struct nf85_service *);
/* Stage 89: trusted deferred bounded requests, serialized supervisor only.
 * Zero-init once, never reset/reuse serial. No disk work at submission or
 * completion collection. One outstanding operation per exact owner.
 * Pump performs at most one synchronous transaction; NOT a latency bound
 * or preemptible disk worker. No user pointers, no user callbacks.
 * All caller spans must be trusted, disjoint from borrowed storage. */
enum { NF89_SLOTS=2 };
enum nf89_op { NF89_READ=1,NF89_WRITE=2 };
enum nf89_state { NF89_FREE,NF89_PENDING,NF89_DONE };
struct nf89_request {
 struct nf85_owner owner;
 uint64_t id,token,mount;
 enum nf89_op op;
 enum nf89_state state;
 enum po64_status status;
 size_t bytes;
 uint8_t data[NF85_READ_MAX];
};
struct nf89_queue {
 struct nf85_service *files;
 uint64_t serial;
 bool busy;
 struct nf89_request slots[NF89_SLOTS]; /* historical unconfigured profile */
 struct kr132_table dynamic_requests;
 /* Exclusive resumable read, at most one active per queue. */
 struct pp96_reader read97;
 uint64_t read97_id;
 size_t read97_seen;
 struct pp98_writer write99;
 uint64_t write99_id;
 bool write99_staged,write99_cancel;
};
bool nf89_configure_requests(struct nf89_queue *,struct kr132_allocator);
static inline unsigned nf89_capacity(const struct nf89_queue *q){return kr132_enabled(&q->dynamic_requests)?q->dynamic_requests.capacity:NF89_SLOTS;}
static inline const struct nf89_request *nf89_at(const struct nf89_queue *q,unsigned i){
 return i<nf89_capacity(q)?(kr132_enabled(&q->dynamic_requests)?(const struct nf89_request *)q->dynamic_requests.data:q->slots)+i:0;
}
enum po64_status nf89_start(struct nf89_queue *,struct nf85_service *);
enum po64_status nf89_submit(struct nf89_queue *,uint32_t,uint64_t,uint64_t,
 uint64_t token,enum nf89_op,const uint8_t *data,size_t bytes,uint64_t *request);
size_t nf89_reconcile(struct nf89_queue *);
bool nf89_pump(struct nf89_queue *);
/* Live supervisor: one metadata begin OR one bounded data step OR
 * one existing synchronous write. Read completion stays private until
 * CRC success. Locked owner drops cursor and retries after unlock.
 * Reconcile on process/session change before other volume callers. */
bool nf97_pump(struct nf89_queue *);
size_t nf97_reconcile(struct nf89_queue *);
/* Live pump stages one data window or one metadata phase per iteration.
 * Cancellation request is memory-only; supervisor performs recovery
 * validation outside the syscall. Lock cancels pre-publication writes. */
bool nf99_pump(struct nf89_queue *);
size_t nf99_reconcile(struct nf89_queue *);
/* Scheduler query only, no I/O and no result consumption. BUSY means
 * keep the exact owner parked (pending or locked session). OK means
 * completion can be collected; other status permits wake to observe refusal. */
enum po64_status nf95_wait(struct nf89_queue *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status nf89_cancel(struct nf89_queue *,uint32_t,uint64_t,uint64_t,uint64_t request);
/* PO64_OK means a completion was consumed; result is actual I/O status.
 * Pending => BUSY; too small output => FULL and retains completion.
 * Write completion never copies data. Cancel never rolls back a commit. */
enum po64_status nf89_take(struct nf89_queue *,uint32_t,uint64_t,uint64_t,uint64_t request,
 uint8_t *out,size_t capacity,size_t *bytes,enum po64_status *result);
/* Stage 100: trusted incremental write transport. One stream per service
 * under exclusive supervisor arbitration; not yet a user syscall.
 * Zero-initialize once. No retained client pointers. All feed calls copy
 * exact sequential 4KiB chunks (short final chunk allowed). Begin/feed/
 * finish/cancel/result do not issue I/O; only pump may do so.
 * A stalled client gets 64 supervisor pump opportunities before cancel,
 * NOT a wall-clock timeout. Commit is explicitly requested after staging.
 * All borrowed filesystem storage and caller spans remain disjoint. */
enum { NF100_IDLE_LIMIT=64 };
enum nf100_state { NF100_IDLE,NF100_BEGIN,NF100_NEED,NF100_DATA,NF100_STAGED,NF100_COMMIT,NF100_DONE };
struct nf100_stream {
 struct nf85_service *files;
 struct nf85_owner owner;
 uint64_t serial,id,token,mount,total,offset;
 size_t buffered;
 unsigned idle;
 enum nf100_state state;
 enum po64_status status;
 bool busy,cancel;
 struct pp98_writer writer;
 uint8_t data[NF85_READ_MAX];
};
enum po64_status nf100_start(struct nf100_stream *,struct nf85_service *);
enum po64_status nf100_open(struct nf100_stream *,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t *);
enum po64_status nf100_feed(struct nf100_stream *,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,const uint8_t *,size_t);
enum po64_status nf100_finish(struct nf100_stream *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status nf100_cancel(struct nf100_stream *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status nf100_result(struct nf100_stream *,uint32_t,uint64_t,uint64_t,uint64_t,enum po64_status *);
bool nf100_pump(struct nf100_stream *);
/* Stage 101: trusted incremental read transport, one exclusive cursor.
 * Each delivered chunk is PROVISIONAL until final result PO64_OK.
 * Receiver must discard all staged output on any other result. CRC is
 * whole-file integrity, not authentication or per-chunk validation.
 * No retained pointers; open/take/cancel/result perform no disk I/O.
 * Only pump reads disk. Same 64-opportunity idle policy as stage 100.
 * Supervisor must arbitrate against all other volume cursors. */
enum nf101_state { NF101_IDLE,NF101_BEGIN,NF101_PULL,NF101_READY,NF101_DONE };
struct nf101_stream {
 struct nf85_service *files;
 struct nf85_owner owner;
 uint64_t serial,id,token,mount,total,offset;
 size_t buffered;
 unsigned idle;
 enum nf101_state state;
 enum po64_status status;
 bool busy,cancel,verified;
 struct pp96_reader reader;
 uint8_t data[NF85_READ_MAX];
};
enum po64_status nf101_start(struct nf101_stream *,struct nf85_service *);
enum po64_status nf101_open(struct nf101_stream *,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t *);
enum po64_status nf101_take(struct nf101_stream *,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,
 uint8_t *,size_t,size_t *);
enum po64_status nf101_cancel(struct nf101_stream *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status nf101_result(struct nf101_stream *,uint32_t,uint64_t,uint64_t,uint64_t,enum po64_status *);
bool nf101_pump(struct nf101_stream *);
/* Stage 102: one active stream across both directions; existing queued
 * operations have priority at admission. Completed receipts do not own
 * the disk. Each direction retains its terminal receipt until collected
 * or owner dies. Exclusive cursor and bounded buffers, not a per-client
 * fairness or wall-clock guarantee. No I/O from stream_call/submit.
 * Trusted supervisor supplies all validated private aliases. */
struct nf102_service {
 struct nf89_queue *queue;
 struct nf100_stream write;
 struct nf101_stream read;
};
enum po64_status nf102_start(struct nf102_service *,struct nf89_queue *);
bool nf102_pump(struct nf102_service *);
size_t nf102_reconcile(struct nf102_service *);
enum po64_status nf102_submit(struct nf102_service *,uint32_t,uint64_t,uint64_t,uint64_t,
 enum nf89_op,const uint8_t *,size_t,uint64_t *);
enum po64_status nf102_call(struct nf102_service *,uint32_t,uint64_t,uint64_t,
 uint64_t op,uint64_t token,uint8_t *packet,uint64_t size,uint64_t *value);
/* Trusted same-volume transfer for two independently approved file grants.
 * No syscall: only a supervisor that has authenticated the user gesture
 * may start it. One exclusive disk transaction; no concurrent cursors,
 * no full-file buffer. Revalidate both endpoints and selection epoch before
 * each step and commit. Caller retains job storage until terminal status. */
struct nf133_copy {
 struct nf85_service *files;
 struct nf85_owner source,destination;
 uint64_t read_token,write_token,epoch;
 bool staged;
 struct pp131_copy cursor;
};
enum po64_status nf133_copy_begin(struct nf133_copy *,struct nf85_service *,
 struct nf85_owner,uint64_t,struct nf85_owner,uint64_t);
enum po64_status nf133_copy_step(struct nf133_copy *,bool *);
enum po64_status nf133_copy_commit(struct nf133_copy *);
enum po64_status nf133_copy_cancel(struct nf133_copy *);
#endif
