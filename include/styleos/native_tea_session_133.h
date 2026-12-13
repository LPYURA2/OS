#ifndef STYLEOS_NATIVE_TEA_SESSION_133_H
#define STYLEOS_NATIVE_TEA_SESSION_133_H
#include <styleos/native_tea_catalog_133.h>
#include <styleos/user_session_runtime.h>
#include <styleos/start_apps_132.h>
/* Supervisor-only, serialized call with all desktop/IPC/storage consumers
 * quiesced. Never dispatch applications or pump events during the private
 * remount. A successful remount invalidates old snapshots; caller must
 * rebind all UI/file contexts even on ordinary refusal. On recovery failure
 * the mount remains unavailable. All input/output/scratch is trusted,
 * exclusive and disjoint. No generic unrestricted callback or CPL3 API. */
struct nas133_binding {uint64_t account,profile,epoch;uint32_t session;};
struct nas133_ticket {struct nas133_binding actor;struct po64_snapshot snapshot;struct po64_row source;struct nta133_review review;};
struct nas133_entry {struct nas133_binding actor;uint8_t sha[32];uint64_t bytes;};
enum po64_status nas133_review(struct po64_service *,const struct usr_runtime *,const struct po64_row *,uint8_t *,size_t,struct nas133_ticket *);
enum po64_status nas133_install(struct po64_service *,const struct usr_runtime *,const struct nas133_ticket *,bool,bool,uint8_t *,size_t);
enum po64_status nas133_entry_at(struct po64_service *,const struct usr_runtime *,uint64_t,struct nas133_entry *);
enum po64_status nas133_load(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,uint8_t *,size_t,struct nta133_review *,size_t *);
/* One serialized remount per menu page, including its lookahead. Trusted
 * scratch allocator callbacks must not dispatch, reenter storage or expose
 * memory to clients. No retained package or launch authority. On failure
 * count/more and all output slots are cleared. cap==0 probes for more. */
enum po64_status nas133_page(struct po64_service *,const struct usr_runtime *,uint64_t,
 struct start132_app *,size_t,size_t *,bool *,uint8_t *(*)(size_t),void (*)(uint8_t *,size_t));
enum po64_status nas133_remove(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,bool);
/* Private supervisor bridge, using the existing serialized remount. The
 * supplied entry must come from the supervisor's authenticated live process
 * association, not a menu row or any client packet. approved is a separate
 * local authorization for this exact path and operation; package identity
 * alone is NOT permission. Callers must rebind normal file contexts after
 * remount and keep all storage, callbacks and buffers private/disjoint.
 * No runtime syscall/SDK binding is provided by this component. */
enum po64_status nas133_data_read(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint8_t *,size_t,bool,struct nac133_data_version *);
enum po64_status nas133_data_write(struct po64_service *,const struct usr_runtime *,const struct nas133_entry *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,const uint8_t *,size_t,bool);
/* Supervisor-only continuation evidence from an authenticated trap/queue,
 * never from client-provided PID/digest. Epoch is captured with authorization;
 * a lock or switch invalidates it even if the same process resumes. A true
 * approval remains an external exact-path/operation local authorization.
 * These helpers do not schedule IO or expose any user syscall. */
struct nas133_live_call {uint32_t pid;uint64_t handle,root,epoch;};
/* Resolve only an authenticated, verified installed-package owner at the
 * current serialized supervisor boundary. No disk IO or permission grant. */
bool nas133_live_entry(const struct po64_service *,const struct usr_runtime *,const struct nas133_live_call *,struct nas133_entry *);
enum po64_status nas133_live_data_read(struct po64_service *,const struct usr_runtime *,const struct nas133_live_call *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint8_t *,size_t,bool,struct nac133_data_version *);
enum po64_status nas133_live_data_write(struct po64_service *,const struct usr_runtime *,const struct nas133_live_call *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,const uint8_t *,size_t,bool);
/* Deferred private Capsule file requests. The queue belongs to the serialized
 * supervisor file service, not a process or shell. Its allocator supplies
 * independent aligned private allocations sized by actual request data, not
 * a fixed slot or package quota. No client pointers or callbacks may enter.
 * Start once on zeroed storage; do not copy/reset live queues or reuse IDs.
 * All input/output spans are trusted, exclusive and disjoint. The allocator
 * and gate/finish callbacks must not dispatch, reenter, or call user code.
 * Submit/review/decide/cancel/take/reconcile do no disk IO. The safe supervisor
 * pump alone executes one broker operation. Gate must quiesce the normal file
 * service and capture its rebind context, finish must restore normal contexts
 * even on refusal. A successful write is never silently rolled back/retried.
 * This is not a public syscall or a kernel-pool allocator binding. */
enum nas133_job_op { NAS133_JOB_READ=1,NAS133_JOB_WRITE=2 };
struct nas133_job;
struct nas133_job_memory {void *ctx;void *(*allocate)(void *,size_t);void (*release)(void *,void *,size_t);};
struct nas133_jobs {struct po64_service *fs;const struct usr_runtime *users;struct nas133_job_memory memory;
 struct nas133_job *head;uint64_t serial;bool busy;};
struct nas133_job_info {struct nas133_live_call caller;struct nas133_entry app;enum nas133_job_op op;
 enum nac133_area area;const uint8_t *path,*input;size_t length,bytes;uint64_t offset,id,revision;};
enum po64_status nas133_jobs_start(struct nas133_jobs *,struct po64_service *,const struct usr_runtime *,struct nas133_job_memory);
enum po64_status nas133_job_submit(struct nas133_jobs *,const struct nas133_live_call *,enum nas133_job_op,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
/* Supervisor review receives borrowed immutable private spans, valid only
 * until the next queue mutation. Decide only after displaying this exact
 * operation and obtaining local consent, never from a client-supplied bit. */
enum po64_status nas133_job_review(struct nas133_jobs *,uint64_t,struct nas133_job_info *);
/* Oldest pending review, without disk IO. Exact ID is retained by the
 * trusted presentation/decision path, never chosen by the app. */
enum po64_status nas133_job_next_review(struct nas133_jobs *,uint64_t *,struct nas133_job_info *);
enum po64_status nas133_job_decide(struct nas133_jobs *,uint64_t,bool);
enum po64_status nas133_job_cancel(struct nas133_jobs *,const struct nas133_live_call *,uint64_t);
size_t nas133_jobs_reconcile(struct nas133_jobs *);
bool nas133_jobs_pump(struct nas133_jobs *,bool (*)(void *),enum po64_status (*)(void *,enum po64_status),void *);
/* Collection consumes one terminal receipt. Too small output retains it.
 * A read is released only for the same live epoch and storage snapshot;
 * a write retains its actual terminal status even if the mount changes.
 * Epoch change/owner retirement wipes the private job, not durable data. */
enum po64_status nas133_job_take(struct nas133_jobs *,const struct nas133_live_call *,uint64_t,
 uint8_t *,size_t,struct nac133_data_version *,enum po64_status *);
#endif
