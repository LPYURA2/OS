#ifndef STYLEOS_NATIVE_WINDOW_CHANNEL_H
#define STYLEOS_NATIVE_WINDOW_CHANNEL_H

#include <styleos/deep_drop_abi.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <styleos/user_session_runtime.h>

/* Kernel-owned staging for future bounded window syscalls/IPC. There is NO
 * user-pointer copying, trap entry, actual pixel compositor or user process
 * in the ordinary desktop profile yet. A trusted arch broker must first copy
 * untrusted bytes into kernel-owned memory and authenticate the CPU context. */
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* No independent eight-app limit in the installed one-window launcher. */
enum { NWC_PORTS = PR_MAX_PROCESSES };
#else
enum { NWC_PORTS = 8 };
#endif
enum { NWC_EVENTS = 4, NWC_TEXT_BYTES = 32,
       NWC_TILE_WIDTH = 16, NWC_TILE_HEIGHT = 16,
       NWC_TILE_PIXELS = NWC_TILE_WIDTH * NWC_TILE_HEIGHT };

enum nwc_status { NWC_OK = 0, NWC_INVALID, NWC_NOT_READY,
                  NWC_DENIED, NWC_MISSING, NWC_FULL, NWC_EMPTY,
                  NWC_STALE, NWC_OVERFLOW };
enum nwc_event_kind { NWC_KEY = 1, NWC_TEXT = 2, NWC_POINTER = 3, NWC_DEEP_DROP = DD_EVENT_KIND };
/* Low three bits retain mouse buttons; explicit primary transition flags. */
enum { NWC_POINTER_PRESS=8u, NWC_POINTER_RELEASE=16u };
struct nwc_event {
    uint32_t sequence, window_id;
    enum nwc_event_kind kind;
    uint32_t code, modifiers;
    bool down;
    uint8_t size, bytes[NWC_TEXT_BYTES];
};
/* Spill records are kernel-only; stable 1-based indices survive table growth. */
struct nwc_pending {struct nwc_event event;unsigned next;};
/* Exactly one small XRGB8888 tile per independently owned window. This is a
 * proof-of-ownership buffer, not yet a graphical window or a framebuffer. */
struct nwc_tile {
    uint32_t window_id, generation;
    uint16_t width, height;
    uint32_t pixel[NWC_TILE_PIXELS];
};
/* Bounded retained opaque frame. First rectangle covers the entire
 * window, subsequent rectangles overlay it. No app-controlled pointers. */
enum { NWC_FRAME_RECTS=32 };
struct nwc_rect { uint32_t x,y,w,h,rgb; };
_Static_assert(sizeof(struct nwc_rect)==20,"rectangle wire extent");
struct nwc_frame {
    uint32_t window_id,generation,count;
    struct nwc_rect rect[NWC_FRAME_RECTS];
};
/* Initial sparse raster cache over an opaque retained frame. Each cell
 * is a complete aligned 16x16 block (smaller only at the window edge).
 * Explicit capacity refusal; never evict or silently lose visible pixels. */
enum { NWC_PATCH_SLOTS=16 };
struct nwc_patch {
    uint32_t x,y,w,h;
    uint32_t generation;
    uint32_t pixel[NWC_TILE_PIXELS];
};
/* Compact retained text over the rectangle frame, below raster patches.
 * Each opaque line clips glyphs to its own width and fixed 20px height.
 * Initial trusted service contract, not a public wire or arbitrary font. */
enum { NWC_TEXT_RUNS=32,NWC_TEXT_GLYPHS=64,NWC_TEXT_HEIGHT=20 };
struct nwc_text_run {
    uint32_t x,y,width,foreground,background,count;
    uint32_t cp[NWC_TEXT_GLYPHS];
};
struct nwc_port {
    uint32_t window_id, owner_pid, session_id;
    uint64_t scheduler_handle, user_root;
    uint32_t next_sequence;
    uint64_t input_epoch; /* events belong to one selection interval */
    struct nwc_event events[NWC_EVENTS];
    unsigned head, length, spill_head, spill_tail;
    struct nwc_tile tile;
    bool has_tile, keyboard_text;
    struct nwc_frame frame;
    struct nwc_patch patches[NWC_PATCH_SLOTS];
    unsigned patch_latest; /* 1-based last changed cell; 0 after full frame */
    uint32_t patch_base; /* generation of full frame preceding these patches */
    unsigned text_count;
    struct nwc_text_run text[NWC_TEXT_RUNS];
};
struct nwc_service {
    const struct pr_table *registry;
    const struct usr_runtime *sessions;
    const struct ws_service *windows;
    struct kr132_table dynamic_ports, dynamic_input;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
    struct nwc_port ports[1];
#else
    struct nwc_port ports[NWC_PORTS];
#endif
    bool ready;
};
static inline unsigned nwc_capacity(const struct nwc_service *s){return kr132_enabled(&s->dynamic_ports)?s->dynamic_ports.capacity:(unsigned)(sizeof s->ports/sizeof s->ports[0]);}
static inline struct nwc_port *nwc_records(struct nwc_service *s){return kr132_enabled(&s->dynamic_ports)?s->dynamic_ports.data:s->ports;}
static inline const struct nwc_port *nwc_records_const(const struct nwc_service *s){return kr132_enabled(&s->dynamic_ports)?s->dynamic_ports.data:s->ports;}


enum nwc_status nwc_start(struct nwc_service *,const struct pr_table *,
                          const struct usr_runtime *,const struct ws_service *);
/* Only the trusted launch broker may claim a port after the PID, page root,
 * authenticated session and WS window have already been established. */
enum nwc_status nwc_claim(struct nwc_service *,uint32_t pid,uint64_t handle,
                          uint64_t observed_user_root,uint32_t window_id);
/* Trusted launch policy: opt in to one layout-aware text event per printable key.
 * Physical code remains attached to the text event; never duplicate input. */
enum nwc_status nwc_enable_keyboard_text(struct nwc_service *,uint32_t,uint64_t,uint64_t,uint32_t);
bool nwc_keyboard_text(const struct nwc_service *,uint32_t);
enum nwc_status nwc_post_keyboard(struct nwc_service *,uint32_t,uint32_t,uint32_t,uint32_t);
/* Trusted window manager posts to the ACTIVE session only. Never callable
 * directly from user programs. An event is copied into a bounded queue. */
enum nwc_status nwc_send_key(struct nwc_service *,uint32_t window_id,
                             uint32_t keycode,uint32_t modifiers,bool pressed);
enum nwc_status nwc_send_text(struct nwc_service *,uint32_t window_id,
                              const uint8_t *kernel_copy,size_t size);
/* Queue only the capability id. The runtime audits the complete record. */
enum nwc_status nwc_send_drop(struct nwc_service *,uint32_t window,uint32_t code,uint64_t id);
bool nwc_drop_event_valid(const struct nwc_event *);
/* Trusted pointer producer: code = button mask, down = primary button,
 * size = 8, payload = two little-endian signed 32-bit window-relative
 * coordinates (may be outside the window during capture). */
enum nwc_status nwc_send_pointer(struct nwc_service *,uint32_t,int32_t,int32_t,
                                 uint32_t buttons,uint32_t modifiers);
/* Trusted CPL3 trap layer must authenticate all PID/handle/root parameters
 * against the actual CPU context; this API does NOT establish trap identity. */
enum nwc_status nwc_receive(struct nwc_service *,uint32_t pid,uint64_t handle,
                            uint64_t observed_user_root,uint32_t window_id,
                            struct nwc_event *kernel_output);
enum nwc_status nwc_publish_tile(struct nwc_service *,uint32_t pid,uint64_t handle,
                                 uint64_t observed_user_root,uint32_t window_id,
                                 const uint32_t *kernel_pixels,
                                 unsigned width,unsigned height);
/* Compositor-only snapshot. Hidden, locked and foreign windows are denied. */
/* x86 register-only probe ABI: RAX=operation, RBX=window (0 selects
 * the caller's unique valid port), RCX=24-bit RGB; RAX returns nwc_status.
 * Only the architecture's authenticated trap dispatcher supplies identity.
 * No raw pointers, no implicit window creation, no cross-owner authority. */
#define NWC_CALL_PIXEL UINT64_C(0x100)
/* RAX=0x101, RBX=window, RCX=user data VA, RDX=height<<16|width.
 * 1..16 pixels per dimension, row-major little-endian RGB24 in u32.
 * The architecture copies the complete bounded buffer before calling. */
#define NWC_CALL_TILE UINT64_C(0x101)
/* RAX=0x102, RBX=window (0 unique port), RCX=private writable data VA,
 * RDX=64. RAX returns nwc_status. Fixed little-endian wire, no C padding
 * or kernel pointers: version, sequence, window, kind, code, modifiers,
 * down, size (8 u32), then 32 bytes. Failed calls do not consume input. */
#define NWC_CALL_INPUT UINT64_C(0x102)
/* Same input authority and wire, but do not park on an empty visible port. */
#define NWC_CALL_INPUT_POLL UINT64_C(0x123)
/* RAX=0x103, RBX=window (0 unique), RCX=private data VA,
 * RDX=count 1..32; five little-endian u32 per rectangle. Atomic replacement. */
#define NWC_CALL_FRAME UINT64_C(0x103)
enum nwc_status nwc_publish_frame(struct nwc_service *,uint32_t,uint64_t,uint64_t,
                                  uint64_t,const struct nwc_rect *,unsigned);
/* Serialized trusted compositor only, alias invalid after mutation. */
const struct nwc_frame *nwc_visible_frame(const struct nwc_service *,uint32_t);
bool nwc_frame_valid(const struct nwc_port *,const struct ws_window *);
/* Trusted staged kernel copy, same authority as frame publication.
 * Expected generation prevents delayed updates to a replaced frame.
 * Input must not alias service storage. No user syscall exposure yet. */
enum nwc_status nwc_publish_patch(struct nwc_service *,uint32_t,uint64_t,uint64_t,
    uint64_t window,uint32_t expected,uint32_t x,uint32_t y,
    const uint32_t *,unsigned w,unsigned h);
/* Fixed LE wire: version, expected frame generation, x, y, w, h,
 * then 256 RGB24 u32 pixels (unused tail must be zero). Authenticated
 * safe-root broker copies entire 1048 bytes before calling. */
#define NWC_CALL_PATCH UINT64_C(0x120)
#define NWC_CALL_FRAME_GEN UINT64_C(0x121)
#define NWC_PATCH_BYTES 1048u
enum nwc_status nwc_frame_generation(struct nwc_service *,uint32_t,uint64_t,uint64_t,
    uint64_t window,uint64_t *generation);
enum nwc_status nwc_patch_wire(struct nwc_service *,uint32_t,uint64_t,uint64_t,
    uint64_t window,const uint8_t *,size_t,uint64_t *generation);
const struct nwc_patch *nwc_visible_patches(const struct nwc_service *,uint32_t window,
    unsigned *latest);
/* Trusted compositor reads base generation only for visible valid frames. */
uint32_t nwc_visible_patch_base(const struct nwc_service *,uint32_t window);
/* Trusted complete text layer replacement. Refuses while raster patches
 * exist; caller may explicitly publish a new frame first. Count 0 clears.
 * Staged copies only; exact owner, generation and geometry are required. */
enum nwc_status nwc_publish_text(struct nwc_service *,uint32_t,uint64_t,uint64_t,
    uint64_t window,uint32_t expected,const struct nwc_text_run *,unsigned count);
/* LE v1: version, expected generation, count; each run is 70 u32:
 * x,y,width,foreground,background,count and 64 Unicode scalars.
 * Exact packet length, unused scalars zero; count 0 clears the layer. */
#define NWC_CALL_TEXT UINT64_C(0x122)
#define NWC_TEXT_HEADER 12u
#define NWC_TEXT_RUN_BYTES 280u
#define NWC_TEXT_WIRE_MAX (NWC_TEXT_HEADER+NWC_TEXT_RUNS*NWC_TEXT_RUN_BYTES)
/* Serialized single-CPU safe-root broker only; immutable staged wire.
 * Bounded scratch is not on the supervisor stack. */
enum nwc_status nwc_text_wire(struct nwc_service *,uint32_t,uint64_t,uint64_t,
    uint64_t window,const uint8_t *,size_t,uint64_t *generation);
const struct nwc_text_run *nwc_visible_text(const struct nwc_service *,uint32_t,unsigned *count);
/* Read-only condition for a trusted serialized wait broker. Same authority
 * checks as receive; no event consumption or output pointer. */
enum nwc_status nwc_input_ready(struct nwc_service *,uint32_t,uint64_t,uint64_t,uint64_t);
/* Scheduler-only classification; never authorizes input or discloses a
 * hidden session to user mode. A live exact waiter may stay parked across
 * minimization/lock/session switch; actual input permission is unchanged. */
enum nwc_wait_condition { NWC_WAIT_REVOKED=0, NWC_WAIT_EMPTY, NWC_WAIT_BLOCKED, NWC_WAIT_EVENT };
enum nwc_wait_condition nwc_wait_condition(struct nwc_service *,uint32_t,uint64_t,uint64_t,uint64_t);
#define NWC_INPUT_BYTES 64u
enum nwc_status nwc_receive_wire(struct nwc_service *,uint32_t,uint64_t,uint64_t,
                                  uint64_t window,uint8_t out[NWC_INPUT_BYTES]);
enum nwc_status nwc_publish_block(struct nwc_service *,uint32_t,uint64_t,uint64_t,
                                  uint64_t window,const uint32_t *,unsigned,unsigned);
enum nwc_status nwc_publish_pixel(struct nwc_service *,uint32_t,uint64_t,uint64_t,
                                  uint64_t window,uint64_t rgb);
enum nwc_status nwc_visible_tile(const struct nwc_service *,uint32_t window_id,
                                 struct nwc_tile *kernel_output);
/* Trusted panel only. Snapshot includes minimized windows, never foreign,
 * locked, hidden or dead owners. Identity is internal (never user ABI).
 * Slots may move after close; use the entire observed token, not an index. */
struct nwc_task {
    uint32_t window_id,pid,session_id;
    uint64_t generation,root;
    bool minimized;
};
size_t nwc_task_snapshot(const struct nwc_service *,struct nwc_task *,size_t capacity);
/* Current-session-only direct lookup; output unchanged on refusal. Page
 * returns total eligible tasks; first is an ordinal, not an identity. */
bool nwc_task_lookup(const struct nwc_service *,uint32_t window,struct nwc_task *);
size_t nwc_task_page(const struct nwc_service *,size_t first,struct nwc_task *,size_t capacity);
/* Serialized safe-root compositor action; exact snapshot and current session
 * required, including the old minimized bit. No focus or event mutation. */
enum nwc_status nwc_task_set_minimized(struct nwc_service *,const struct nwc_task *,bool);
/* Supervisor-only cooperative close of an exact active owner. Restore a
 * minimized window so the application can show its save dialog. This only
 * posts the existing Alt+F4 close convention, never terminates the process. */
enum nwc_status nwc_request_close_owner(struct nwc_service *,uint32_t,uint32_t,uint64_t,uint64_t);
/* Discard stale ports after the process/window service reconciles exit/fault;
 * do not kill a process, delete a window or free physical RAM here. */
/* Exact FIFO ownership/sequence audit, including all spill records. */
bool nwc_input_audit(const struct nwc_service *);
size_t nwc_reconcile(struct nwc_service *);
size_t nwc_port_count(const struct nwc_service *);
/* Empty singleton bootstrapped by ordinary x86 desktop. */
enum nwc_status nwc_global_start(void);
const struct nwc_service *nwc_global(void);
#endif
