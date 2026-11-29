#ifndef STYLEOS_INSTALLED_GENERATION_H
#define STYLEOS_INSTALLED_GENERATION_H
#include <styleos/installed_update.h>
#include <styleos/installed_manifest.h>

/* Private trusted supervisor only. The caller authenticates the actual
 * device, owns exclusive access for each operation and provides stable,
 * disjoint mapped buffers. No application access to this workspace/grants.
 * Zero-initialize once; keep for the lifetime of the supervisor. */
enum { IG_OBJECTS=256, IG_RUNS=256 };
struct ig_slice { struct iu_io io; uint64_t first,sectors; };
struct ig_workspace {
    struct bs_service block;
    struct pv64_volume volume;
    struct pp64_stream_workspace work;
    struct dc64_node nodes[IG_OBJECTS];
    struct sfs64_run runs[IG_RUNS],previous[IG_RUNS];
    struct ig_slice slice;
    bool poisoned;
};
enum ig_which { IG_ACTIVE, IG_PENDING, IG_PREVIOUS };
/* Seed A only on an explicitly fresh installation with a blank control
 * journal. Does not provision, format or replace an existing generation. */
bool ig_seed(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
             const uint8_t *,size_t,const uint8_t key[32]);
/* Verify source, reserve inactive generation, write real StyleFS file, close
 * and reopen RO, authenticate exact durable bytes, publish journal last.
 * Failed preparation is left for explicit recovery, never automatic retry. */
bool ig_stage(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
              const uint8_t *,size_t,const uint8_t key[32]);
/* Retrieve and verify one journal-authorized generation. Output bytes are
 * provisional until true; manifest and length remain untouched on failure.
 * Pending/previous require a non-degraded journal. Reading is not authority
 * to execute a trial: boot manager must durably record IU_BEGIN_TRIAL first. */
bool ig_read(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
             enum ig_which,const uint8_t key[32],uint8_t *,size_t,
             size_t *,struct im_manifest *);
/* Metadata size is only a bounded allocation hint; ig_read still verifies
 * complete contents and the journal. No authority is derived from size. */
bool ig_size(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
             enum ig_which,size_t *);
/* Explicit trusted import from one exact file in DATA/Обновления. Never
 * scans or writes the data volume. Name is a validated UTF-8 component.
 * Caller obtains user confirmation and provides a stable disjoint buffer.
 * No staging is attempted until the exact source is read and closed. */
bool ig_import(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
               const struct sd64_key *name,const uint8_t key[32],uint8_t *,size_t);
bool ig_import_checked(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
                       const struct iu_import_request *,const uint8_t key[32],uint8_t *,size_t);
/* Trusted pre-reboot update operations, no app/SDK capabilities.
 * Progress callback is a read-only observer; it must not reenter storage,
 * mutate buffers, or grant authority. Each event denotes a completed step. */
enum ig_progress { IG_VERIFIED=1, IG_RESERVED, IG_WRITTEN, IG_READBACK, IG_PUBLISHED };
typedef void (*ig_observe)(void *,enum ig_progress);
/* Read-only allocation hint for one selected DATA/Обновления file.
 * Caller supplies a finite allocation budget. Success authenticates neither
 * the package nor its build; preview/prepare must still reread and verify.
 * Output remains untouched on refusal. */
bool ig_import_size(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
                    const struct sd64_key *,size_t budget,size_t *);
/* Read-only authentication using sequential StyleFS fragments, without
 * allocating a complete package. Budget bounds admissible source length,
 * not memory consumption. Output unchanged on all failures. */
bool ig_preview_stream(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
                       const struct sd64_key *,const uint8_t key[32],size_t budget,
                       struct iu_import_request *);
bool ig_preview(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
                const struct sd64_key *,const uint8_t key[32],uint8_t *,size_t,
                struct iu_import_request *);
bool ig_import_progress(struct ig_workspace *,const struct iu_io *,uint64_t sectors,
                        const struct iu_import_request *,const uint8_t key[32],uint8_t *,size_t,
                        ig_observe,void *);
/* Private second mount and bounded transfer window. Zero initialize once;
 * both workspaces must be disjoint and exclusively owned throughout the
 * synchronous call. The reader's lifetime never crosses the call boundary.
 * No package-sized allocation; no publication until cold authentication. */
enum { IG_TRANSFER_BYTES=PP96_STEP_SECTORS*512 };
struct ig_transfer {
    struct ig_workspace input;
    struct pp96_reader reader;
    uint8_t window[IG_TRANSFER_BYTES];
    size_t used,taken;
    uint64_t received,consumed;
    bool done;
};
bool ig_stage_stream(struct ig_workspace *,struct ig_transfer *,const struct iu_io *,
                     uint64_t sectors,const struct iu_import_request *,
                     const uint8_t key[32],ig_observe,void *);
#endif
