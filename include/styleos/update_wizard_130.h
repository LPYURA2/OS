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
};
void uw_reset(struct uw_state *);
bool uw_verify(struct uw_state *,struct ig_workspace *,const struct iu_io *,uint64_t,
               const struct sd64_key *,const uint8_t[32],uint8_t *,size_t);
bool uw_next(struct uw_state *);
bool uw_back(struct uw_state *);
bool uw_prepare(struct uw_state *,struct ig_workspace *,const struct iu_io *,uint64_t,
                const uint8_t[32],uint8_t *,size_t,ig_observe,void *);
/* Kernel-only bridge. Called under shell root with interrupts disabled,
 * stable private workspace/scratch, no outstanding FS mutation. This is
 * synchronous; the future worker must schedule without blocking the UI. */
/* Read-only size hint within caller budget; not a verification result. */
bool s130_wizard_size(struct ig_workspace *,const struct sd64_key *,size_t,size_t *);
bool s130_wizard_verify(struct uw_state *,struct ig_workspace *,
                         const struct sd64_key *,uint8_t *,size_t);
bool s130_wizard_prepare(struct uw_state *,struct ig_workspace *,
                          uint8_t *,size_t,ig_observe,void *);
#endif
