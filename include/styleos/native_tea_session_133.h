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
enum po64_status nas133_live_data_read(struct po64_service *,const struct usr_runtime *,const struct nas133_live_call *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint8_t *,size_t,bool,struct nac133_data_version *);
enum po64_status nas133_live_data_write(struct po64_service *,const struct usr_runtime *,const struct nas133_live_call *,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,const uint8_t *,size_t,bool);
#endif
