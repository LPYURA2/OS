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
#endif
