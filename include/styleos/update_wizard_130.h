#ifndef STYLEOS_UPDATE_WIZARD_130_H
#define STYLEOS_UPDATE_WIZARD_130_H
#include <styleos/installed_generation.h>

/* The six owner-provided screens, independent of renderer. All disk calls
 * must execute on a trusted worker with exclusive storage access; the UI
 * only receives copied view data. No key or scratch exposed to .tea. */
enum uw_screen { UW_SOURCE, UW_VERIFY, UW_CHANGES, UW_PROGRESS, UW_READY, UW_FAILED };
enum uw_failure { UW_NO_FAILURE, UW_VERIFY_FAILED, UW_PREPARE_FAILED };
struct uw_state {
    enum uw_screen screen;
    enum uw_failure failure;
    enum ig_progress completed;
    uint64_t active_build;
    struct iu_import_request selected;
    bool single_pool; /* trusted shell selects policy, not source */
    bool recovery_required; /* uncertain update, not a clean package refusal */
};
/* Bounded private scratch lease, serialized trusted caller only. The
 * backing must already be mapped, disjoint from metadata and exclusively
 * owned. Not a general allocator; no raw pointers are exported to apps.
 * Acquire and release wipe all leased bytes. A stale serial cannot release
 * a newer operation. A retained raw pointer is not revocable by this API. */
enum { UW_SCRATCH_LIMIT=2*1024*1024 };
struct uw_scratch {
    uint8_t *base;
    size_t capacity,used;
    uint64_t serial;
};
bool uw_scratch_init(struct uw_scratch *,uint8_t *,size_t);
bool uw_scratch_take(struct uw_scratch *,size_t,uint64_t *);
bool uw_scratch_drop(struct uw_scratch *,uint64_t);
void uw_reset(struct uw_state *);
bool uw_verify(struct uw_state *,struct ig_workspace *,const struct iu_io *,uint64_t,
               const struct sd64_key *,const uint8_t[32],uint8_t *,size_t);
bool uw_verify_stream(struct uw_state *,struct ig_workspace *,const struct iu_io *,uint64_t,
                      const struct sd64_key *,const uint8_t[32],size_t budget);
bool uw_next(struct uw_state *);
bool uw_back(struct uw_state *);
bool uw_prepare(struct uw_state *,struct ig_workspace *,const struct iu_io *,uint64_t,
                const uint8_t[32],uint8_t *,size_t,ig_observe,void *);
/* Streaming preparation, same explicit approval and durable READY gate.
 * Exclusive trusted caller, synchronous. No full-envelope scratch. */
bool uw_prepare_stream(struct uw_state *,struct ig_workspace *,struct ig_transfer *,
                       const struct iu_io *,uint64_t,const uint8_t[32],ig_observe,void *);
/* Kernel-only bridge. Called under shell root with interrupts disabled,
 * stable private workspace/scratch, no outstanding FS mutation. This is
 * synchronous; the future worker must schedule without blocking the UI. */
/* Read-only size hint within caller budget; not a verification result. */
bool s130_wizard_size(struct ig_workspace *,const struct sd64_key *,size_t,size_t *);
bool s130_wizard_verify(struct uw_state *,struct ig_workspace *,
                         const struct sd64_key *,uint8_t *,size_t);
bool s130_wizard_prepare(struct uw_state *,struct ig_workspace *,
                          uint8_t *,size_t,ig_observe,void *);
/* Installed kernel private reserve: synchronous, no raw scratch argument.
 * Explicit user intent and scheduler integration belong to the caller. */
bool s130_private_verify(struct uw_state *,const struct sd64_key *);
bool s130_private_prepare(struct uw_state *,ig_observe,void *);
/* Trusted shell entry; a selected source is a name, not a disk capability. */
bool desk_update_open(const struct sd64_key *,uint64_t current_build);
bool s130_wizard_pool_mode(void);
bool s130_wizard_pool_ready(uint64_t build);
bool s130_wizard_pool_recovery(void);
/* Pure window renderer and button hit-testing in the owner's 872x510
 * reference window (not the whole desktop). The compositor owns scaling,
 * clipping, typography and copied, serialized state. No disk calls here.
 * Actions are intents only: the trusted controller must revalidate them. */
enum { UW_WIDTH=872, UW_HEIGHT=510 };
enum uw_action { UW_ACT_NONE, UW_ACT_CANCEL, UW_ACT_CHECK, UW_ACT_BACK,
    UW_ACT_NEXT, UW_ACT_PREPARE, UW_ACT_LATER, UW_ACT_REBOOT,
    UW_ACT_CLOSE, UW_ACT_OTHER };
struct uw_painter {
    void *context;
    void (*fill)(void *,int x,int y,int w,int h,uint32_t rgb);
    void (*text)(void *,int x,int y,int width,const char *,uint32_t rgb,
                 unsigned pixels,bool bold,bool right);
};
bool uw_paint(const struct uw_state *,uint64_t current_build,
              const struct sd64_key *source,const struct uw_painter *);
enum uw_action uw_hit(const struct uw_state *,const struct sd64_key *source,int x,int y);
#endif
