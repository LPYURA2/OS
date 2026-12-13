#ifndef STYLEOS_NATIVE_RUNTIME_865_H
#define STYLEOS_NATIVE_RUNTIME_865_H
#include <styleos/runtime_bank_862.h>
#include <styleos/process_api.h>
#include <styleos/window_service.h>
#include <styleos/native_tea_staging.h>
#include <styleos/start_apps_132.h>
/* Trusted kernel-side application source, not a syscall. Caller must
 * authorize the immutable reader/digest and own request/output storage.
 * No auto-run of arbitrary disk data, no session/window grant.
 * Current native ABI: one code page, one data page, one stack page. */
#ifdef STYLEOS_OWNED_SHELL_865
struct rt865_launch_request;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#define S865_VM_ALLOC 0x170u
#define S865_VM_RELEASE 0x171u
#define S865_VM_PROTECT 0x172u
#define S865_VM_RESERVE 0x173u
#define S865_VM_COMMIT 0x174u
/* Trusted copy/preflight at the quiescent syscall boundary. */
bool s865_native_buffer(unsigned,uint32_t,uint64_t,uint64_t,uint64_t,void *,size_t,bool);
uint64_t s865_vm_resident(unsigned,uint64_t,uint64_t);
unsigned s865_vm_call(const struct rt862_selection *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t *);
#endif
enum ps_status s865_native_launch(const struct rt865_launch_request *,uint32_t *);
/* Trusted immutable, pre-authorized ELF only. No caller from CPL3 or
 * arbitrary file execution. Exact digest originates in supervisor policy.
 * Stages, maps, audits and admits under safe CR3; no window/session grant.
 * Caller keeps source storage stable and outside the native arena/tables.
 * On refusal output unchanged and all newly acquired resources revoked. */
enum ps_status s875_native_launch_image(const uint8_t *,size_t,const uint8_t[32],
 unsigned stack_pages,const char *name,uint32_t *pid);
/* Trusted, serialized windowed launch on the safe root. Source and session
 * must already be authorized by the supervisor. No user dispatch before
 * process, session, window and channel are established. Outputs unchanged
 * on refusal. No package installation or untrusted caller entry point. */
struct s865_window_launch { uint32_t pid,window; };
enum ps_status s865_native_launch_window(const struct rt865_launch_request *,
    uint32_t session,const char *title,struct ws_bounds,struct s865_window_launch *);
/* Launch a pre-authorized canonical .tea, using the existing exact manifest
 * and package/ELF SHA pins. All source bytes and pin metadata are trusted
 * immutable storage for this synchronous call, not user virtual addresses.
 * No package installation, signature verification or filesystem authority.
 * Validate package before acquiring a process lease. Only zero GPR entry. */
enum ps_status s865_native_launch_tea(const uint8_t *,size_t,const struct nts_pin *,
    uint32_t session,const char *title,struct ws_bounds,struct s865_window_launch *);
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
/* Acceptance-only fault injection; requires empty resident registry. */
bool s865_native_probe_window_rollback(const struct rt865_launch_request *,uint32_t);
#endif
/* Trusted provider may admit one isolated shell controller. Exact identity
 * grants only a coalesced redraw request; no framebuffer or kernel pointer.
 * Return 0 from the controller syscall on refusal, nonzero instance epoch
 * on success. Controller exit/fault does not revoke application ownership. */
#define S865_CALL_SHELL_REDRAW 0x104u
#define S865_CALL_SHELL_EVENT 0x105u
#define S865_CALL_SHELL_DECIDE 0x106u
/* Trusted input submits F10 once; controller reads epoch/key and commits
 * an exact epoch-bound decision. Pending input survives uncommitted death. */
bool s865_shell_submit_refresh(void);
/* Only ordinary provisioned controller. Keys: F4/F8; title region
 * 0x101..0x17e (distance from right, saturated at 126); task button
 * 0x200 active, 0x201 inactive; 0x301..0x30c shell menu/shortcut events.
 * No caller-controlled object pointer.
 * Input polling waits for completed command or bounded exhaustion. */
bool s865_shell_submit_command(unsigned key);
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
bool s865_launch_native_sample(void);
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Returns the exact new or already-open native window, zero on refusal. */
uint32_t s865_launch_system_explorer(void);
uint32_t s865_launch_system_explorer_new(void);
uint32_t s865_launch_system_explorer_restored(struct ws_bounds,struct s865_window_launch *);
bool s865_system_explorer_owner(uint32_t,uint32_t);
bool s865_input_parked(uint32_t,uint64_t,uint64_t);
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
struct po64_row;
#include <styleos/native_tea_registry_104.h>
/* Trusted safe-root approval API, not an installer or user syscall.
 * Caller is responsible for independent review of the immutable pins
 * and manifest, never derives approval from the package itself. */
enum ntr104_status s104_register_native_package(const struct nts_pin *,const char *,bool,unsigned *);
/* Explicit Explorer selection matched by approved content, not filename. */
bool s865_launch_native_file(const struct po64_row *);
#endif
#endif
bool s865_shell_command_waiting(void);
unsigned s865_shell_take_command(void);
uint64_t s865_shell_controller_event(uint32_t,uint64_t,uint64_t);
uint64_t s865_shell_controller_decide(uint32_t,uint64_t,uint64_t,uint64_t,uint64_t);
uint64_t s865_shell_take_refresh(void);
enum ps_status s865_shell_controller_launch(const struct rt865_launch_request *,uint32_t *);
/* Install a copied, trusted immutable source capability before submitting
 * a refresh. Source reader and opaque storage must outlive this registration.
 * Bounded recovery operates in dispatch opportunities, not wall time. */
enum ps_status s865_shell_configure_recovery(const struct rt865_launch_request *);
bool s865_shell_recovery_busy(void);
bool s865_shell_recovery_exhausted(void);
uint64_t s865_shell_controller_request(uint32_t,uint64_t,uint64_t);
uint64_t s865_shell_take_redraw(void);
void s865_native_pump(void);
/* Kernel-owned execution loop, independent of the bounded desktop callback.
 * A returned step must leave the safe root and interrupt contract intact.
 * This is a cooperative boundary, not isolation of privileged shell faults. */
_Noreturn void s865_native_supervise(void (*shell_step)(void *),void *);
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
void s865_native_request_shell_gap(void);
bool s865_native_probe_shell_controller(void);
bool s865_native_shell_probe_available(void);
#endif
/* Trusted trap continuation on safe root, with exact READY caller identity.
 * Copy only from the admitted private data extent, never dereference user VA.
 * On failure leave kernel destination unchanged. Destination is trusted
 * separate kernel scratch, not caller controlled. */
bool s865_native_copy_data(unsigned,uint32_t,uint64_t,uint64_t,uint64_t,void *,size_t);
#ifdef STYLEOS_LIVE_VOLUME_39
#include <styleos/native_file_85.h>
#include <styleos/native_file_abi.h>
/* Supervisor-only bridge on the live mounted volume. No app-facing ABI. */
void s88_native_file_reconcile(void);
void s90_native_file_pump(void);
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include <styleos/native_tea_session_133.h>
#include <styleos/style_capsule_133.h>
#include <styleos/style_capsule_restore_133.h>
/* Copied, bounded UI page of an exact authenticated selected-file import. */
struct s133_import_page {uint64_t token,index,offset,path_bytes,bytes,count,choice_revision,workspace_owner;unsigned kind,flags,copied,workspace_target,workspace_package,workspace_area;enum sc133_state_policy policy;bool signed_package,last,state_only,builtin_explorer,needs_close,explorer_preview,explorer_present,workspace,workspace_window;uint32_t explorer_current,explorer_incoming;uint8_t path[32],sha[32];};
bool s133_capsule_import_page(struct s133_import_page *);
bool s133_tea_state_only(void);
bool s133_tea_workspace(void);
void s133_capsule_import_presented(uint64_t,uint64_t,uint64_t,uint64_t);
void s133_capsule_import_choose(uint64_t,uint64_t,enum sc133_state_policy);
void s133_capsule_import_next(void);
/* Supervisor-only export of an exact immutable selection approved in the
 * local UI. The UI owns all spans and must keep them private and unchanged
 * through the synchronous call; the snapshot is from the displayed review.
 * No syscall, user pointer, external signer or unrestricted mount. The
 * cancellation callback may only inspect private state, never dispatch or
 * enter storage. A failed context rebind is uncertain: do not retry blindly.
 */
struct sc133_export_file;
enum po64_status s133_capsule_export_selected(struct po64_snapshot,const struct sd64_key *,
 const struct nas133_entry *,size_t,const struct sc133_export_file *,size_t,
 bool,bool (*)(void *),void *,struct po64_row *);
/* Native, supervisor-owned Capsule selection wizard. Rows are a viewport,
 * never a selection quota; commands bind the token and current revision. */
enum s133_export_screen {CE133_SUMMARY=1,CE133_SETTINGS,CE133_DATA,CE133_DEPS,CE133_DEST,CE133_REVIEW,CE133_RESULT,CE133_NAME};
enum s133_export_action {CE133_CANCEL=1,CE133_OPEN,CE133_BACK,CE133_TOGGLE,CE133_UP,CE133_PREVIOUS,CE133_NEXT,CE133_ADVANCE,CE133_NAME_INPUT,CE133_NAME_CLEAR,CE133_NAME_ERASE};
struct s133_export_choice {char name[256];uint64_t bytes;bool folder,selected,primary;};
struct s133_export_view {uint64_t token,revision,apps,settings,data,workspace_packages,review_index,review_count,offset,path_bytes,bytes;
 unsigned screen,count,kind,copied;enum po64_status status;bool up,previous,more,last,directory,state_only,builtin_explorer,workspace;
 char title[64],record_title[64],filename[SD64_NAME+1],name_edit[SD64_NAME+1],location[256],destination[256];uint8_t path[32];struct s133_export_choice rows[5];};
bool s133_export_ui_begin(const struct start132_app *);
enum po64_status s133_export_ui_begin_space(size_t);
enum s133_capsule_begin_result s133_export_ui_begin_target(const struct s133_capsule_target *);
bool s133_export_ui_view(struct s133_export_view *);
void s133_export_ui_cancel(void);
void s133_export_ui_presented(uint64_t,uint64_t);
/* Cancel callback is supervisor-only, synchronous, must not reenter runtime/storage. */
void s133_export_ui_action(uint64_t,uint64_t,unsigned,unsigned,bool (*cancel)(void *),void *authority);
/* Supervisor-only Style Space create wizard. Viewports are not selection quotas. */
struct s133_space_row {char title[WS_TITLE_BYTES];uint32_t window;bool selected,supported,minimized,cooperative;};
bool s133_space_begin(void);
void s133_space_cancel(void);
bool s133_space_page(size_t,struct s133_space_row *,size_t,size_t *,size_t *);
enum po64_status s133_space_toggle(size_t);
/* Supervisor taskbar bridge: only an exact displayed lifetime is eligible. */
struct nwc_task;
enum po64_status s133_space_task_toggle(const struct nwc_task *);
bool s133_space_task_selected(const struct nwc_task *);
bool s133_space_quick_live(void);
void s133_space_members_tick(void);
enum po64_status s133_space_save(const uint8_t *,size_t,uint32_t raised,uint32_t focus);
struct s133_space_saved {char name[SD64_NAME+1];bool active,closing,background;};
/* Page and confirmation refer to the exact same catalog rows and epoch. */
enum po64_status s133_space_saved_page(size_t,struct s133_space_saved *,size_t,size_t *,bool *);
enum po64_status s133_space_restore(size_t,uint32_t *focus);
bool s133_space_capture_pending(void);
enum po64_status s133_space_capture_poll(void);
bool s133_space_restore_pending(void);
enum po64_status s133_space_restore_poll(uint32_t *focus);
enum po64_status s133_space_background(size_t,uint32_t *focus,uint32_t *raised);
enum po64_status s133_space_save_current(size_t,uint32_t raised,uint32_t focus);
enum po64_status s133_space_save_close(size_t,uint32_t raised,uint32_t focus);
/* Internal safe-root bridge, not an app-facing API. Review returns borrowed
 * supervisor spans; a presentation must bind approval to the exact ID.
 * Do not pass client pointers, approval flags or client-supplied identity. */
enum po64_status s133_capsule_submit(const struct nas133_live_call *,enum nas133_job_op,
 enum nac133_area,const uint8_t *,size_t,uint64_t,uint64_t,uint64_t,const uint8_t *,size_t,uint64_t *);
enum po64_status s133_capsule_review(uint64_t *,struct nas133_job_info *);
enum po64_status s133_capsule_decide(uint64_t,bool);
enum po64_status s133_capsule_take(const struct nas133_live_call *,uint64_t,uint8_t *,size_t,struct nac133_data_version *,enum po64_status *);
enum po64_status s133_capsule_cancel(const struct nas133_live_call *,uint64_t);
#endif
/* Trusted supervisor only: authorize one directory for exact live owner.
 * No implicit grant from application identity or supplied filename. */
enum po64_status s113_explorer_offer(uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status s120_explorer_allow_edit(uint32_t,uint64_t,uint64_t);
enum po64_status s95_native_file_wait(uint32_t,uint64_t,uint64_t,uint64_t);
/* Explicit trusted installer action, with separately authorized/provisioned
 * Apps directory ID on v2 ID-managed volume. Not exposed to CPL3. */
enum po64_status s106_install_approved(const struct po64_row *,uint64_t,unsigned *);
bool s106_launch_installed(unsigned,uint64_t);
enum po64_status s93_native_file_offer(uint32_t,uint64_t,uint64_t,const struct po64_row *,unsigned);
#ifdef STYLEOS_FILE_PROBE_103
enum po64_status s103_file_probe_offer(uint32_t,uint64_t,uint64_t);
#endif
#ifdef STYLEOS_FILE_PROBE_94
enum po64_status s94_file_probe_offer(uint32_t,uint64_t,uint64_t);
#endif
#ifdef STYLEOS_FILE_PROBE_92
enum po64_status s92_file_probe_grant(uint32_t,uint64_t,uint64_t,uint64_t *);
#endif
/* Only authenticated executor continuation, safe CR3 with pending receipt.
 * Caller identity comes from scheduler ticket; audited DATA alias acquired
 * before any request mutation. Never calls the disk pump. */
uint64_t s91_native_file_call(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value);
enum po64_status s90_native_file_submit(uint32_t,uint64_t,uint64_t,uint64_t,
 enum nf89_op,const uint8_t *,size_t,uint64_t *);
enum po64_status s90_native_file_take(uint32_t,uint64_t,uint64_t,uint64_t,
 uint8_t *,size_t,size_t *,enum po64_status *);
enum po64_status s90_native_file_cancel(uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status s88_native_file_grant(uint32_t,uint64_t,uint64_t,
 const struct po64_row *,unsigned,uint64_t *);
#endif
/* Trusted compositor release between two visible native windows. */
void native_drop_gesture(uint32_t source_window,uint32_t target_window);
bool native_drop_escape(uint32_t focused_window);
#ifdef STYLEOS_CLEAN_INSTALLED_130
uint64_t native_drop_picker_view(char *,size_t);
#include <styleos/deep_drop_picker_view.h>
bool native_drop_picker_browse(uint64_t,unsigned,struct dd133_picker_page *);
bool native_drop_picker_move(uint64_t,unsigned,struct dd133_picker_page *);
bool native_drop_picker_choose(uint64_t);
void native_drop_picker_cancel(uint64_t);
#endif
/* Trusted panel release: exact observed task token, rollback on refusal.
 * The caller must supply a real capture/gesture, never a user pointer. */
struct nwc_task;
bool native_drop_task_gesture(uint32_t source_window,const struct nwc_task *target);
/* Trusted, serialized safe-root continuation only. Result is a kernel-only
 * alias of the exact admitted private data span; never return to CPL3.
 * Valid until the next scheduling/admission/release boundary. */
volatile uint8_t *s865_native_data_span(unsigned,uint32_t,uint64_t,uint64_t,uint64_t,size_t);
/* Read-only snapshot for a trusted supervisor on the owned root, IF=0.
 * No CPL3 entry. CPU ticks are accepted LAPIC preemptions, not elapsed time;
 * resident_bytes counts exact leased user pages, not total system memory. */
enum pa_status s865_native_snapshot(const struct pa_request *,struct pa_row *,size_t,
                                   struct pa_reply *);
enum pa_status s865_native_snapshot_page(const struct pa_request *,size_t,struct pa_row *,size_t,struct pa_reply *,uint64_t *);
/* Trusted supervisor authenticates request, not a user syscall. */
enum ps_status s865_native_stop(uint32_t pid,uint64_t generation,bool authorized);
/* Trusted local supervisor only; resolve the never-reused PID to current
 * generation after validating idle/root and target policy. No user syscall. */
enum ps_status s865_native_stop_selected(uint32_t pid);
#endif
#endif
