#ifndef STYLEOS_POOL_GENERATION_130_H
#define STYLEOS_POOL_GENERATION_130_H
#include <styleos/pool_control_130.h>
#include <styleos/installed_manifest.h>
#include <styleos/pool_boot_context_130.h>

/* Trusted exclusive single-pool supervisor, independent of host files,
 * firmware and UI. The caller owns a zero-initialized workspace and a
 * pc130_control opened against this exact device for the entire call.
 * No concurrent mounts, callbacks into the supervisor, or application
 * block grants. Source and key remain stable. An uncertain failure
 * requires cold recovery, never a blind retry. No boot authority here. */
/* Installed profile: shared boot/update/desktop/host admission budget.
 * A 20 GiB default pool has fewer than 656 directory pages per bank;
 * each holds at most 14 objects, so the node budget exceeds that bank's
 * theoretical namespace limit. Keep extent budget independent.
 * Bounded scratch, not a change to the disk format or unlimited capacity. */
enum { PG130_NODES=16384, PG130_RUNS=32768 };
/* The scratch bound comes from the two on-disk metadata banks, not a
 * compiled population quota. Each run occupies >=16 bytes of inode page
 * payload and >=1 data sector. A directory leaf holds at most 14 entries;
 * allow one extra entry while validating creation. No disk format change. */
struct pg130_scratch {
    struct pv64_geometry geometry;
    struct dc64_node *nodes;
    struct sfs64_run *runs,*previous;
    size_t node_cap,run_cap,bytes;
};
static inline bool pg130_scratch_size(const struct pv64_geometry *g,size_t *nodes,size_t *runs,size_t *bytes){
    if(!g||!nodes||!runs||!bytes||g->start>UINT64_MAX-g->sectors||g->sectors<2||
       g->dir_sectors<18||(g->dir_sectors-2)%16||g->inode_sectors<18||(g->inode_sectors-2)%16||
       g->dir_sectors>g->sectors-2||g->inode_sectors>g->sectors-2-g->dir_sectors)return false;
    uint64_t data=g->sectors-2-g->dir_sectors-g->inode_sectors;
    if(!g->data_start||g->data_start>=data)return false;
    uint64_t dp=(g->dir_sectors-2)/16,ip=(g->inode_sectors-2)/16;
    const uint64_t per=(IP64_PAGE-IP64_HEADER)/SFS64_MAP_RECORD;
    if(dp>(SIZE_MAX/sizeof(struct dc64_node)-1)/SD64_FANOUT||ip>UINT64_MAX/per)return false;
    size_t n=(size_t)(dp*SD64_FANOUT+1);
    uint64_t count=ip*per;if(count>data-g->data_start)count=data-g->data_start;
    if(!count||count>(SIZE_MAX-n*sizeof(struct dc64_node))/(2*sizeof(struct sfs64_run)))return false;
    *nodes=n;*runs=(size_t)count;*bytes=n*sizeof(struct dc64_node)+(size_t)count*2*sizeof(struct sfs64_run);return true;
}
/* Three exclusive backing extents, possibly in different RAM regions. */
static inline bool pg130_scratch_span(const void *p,size_t n,size_t align){
    uintptr_t a=(uintptr_t)p;return a&&n&&!(a%align)&&n<=UINTPTR_MAX-a;
}
static inline bool pg130_scratch_disjoint(const void *p,size_t n,const void *q,size_t m){
    return pg130_scratch_span(p,n,1)&&pg130_scratch_span(q,m,1)&&
        ((uintptr_t)p+n<=(uintptr_t)q||(uintptr_t)q+m<=(uintptr_t)p);
}
static inline bool pg130_scratch_bind_split(struct pg130_scratch *s,const struct pv64_geometry *g,
    void *nodes,size_t nb,void *runs,size_t rb,void *previous,size_t pb){
    size_t n=0,r=0,b=0;
    if(!s||!pg130_scratch_size(g,&n,&r,&b)||nb!=n*sizeof(struct dc64_node)||
       rb!=r*sizeof(struct sfs64_run)||pb!=rb||
       !pg130_scratch_span(nodes,nb,_Alignof(struct dc64_node))||
       !pg130_scratch_span(runs,rb,_Alignof(struct sfs64_run))||
       !pg130_scratch_span(previous,pb,_Alignof(struct sfs64_run))||
       !pg130_scratch_disjoint(nodes,nb,runs,rb)||!pg130_scratch_disjoint(nodes,nb,previous,pb)||
       !pg130_scratch_disjoint(runs,rb,previous,pb)||
       !pg130_scratch_disjoint(nodes,nb,s,sizeof *s)||!pg130_scratch_disjoint(runs,rb,s,sizeof *s)||
       !pg130_scratch_disjoint(previous,pb,s,sizeof *s)||
       !pg130_scratch_disjoint(nodes,nb,g,sizeof *g)||!pg130_scratch_disjoint(runs,rb,g,sizeof *g)||
       !pg130_scratch_disjoint(previous,pb,g,sizeof *g))return false;
    *s=(struct pg130_scratch){*g,nodes,runs,previous,n,r,b};return true;
}
/* Compatibility for historical callers with contiguous storage. */
static inline bool pg130_scratch_bind(struct pg130_scratch *s,const struct pv64_geometry *g,void *memory,size_t bytes){
    size_t n=0,r=0,b=0;
    if(!pg130_scratch_size(g,&n,&r,&b)||bytes!=b||!pg130_scratch_span(memory,b,_Alignof(struct dc64_node)))return false;
    size_t nb=n*sizeof(struct dc64_node),rb=r*sizeof(struct sfs64_run);
    uintptr_t p=(uintptr_t)memory;
    return pg130_scratch_bind_split(s,g,memory,nb,(void *)(p+nb),rb,(void *)(p+nb+rb),rb);
}
static inline bool pg130_scratch_matches(const struct pg130_scratch *s,const struct pv64_geometry *g){
    struct pg130_scratch q;size_t n=0,r=0,b=0;
    return s&&pg130_scratch_size(g,&n,&r,&b)&&s->node_cap==n&&s->run_cap==r&&s->bytes==b&&
       s->geometry.start==g->start&&s->geometry.sectors==g->sectors&&
       s->geometry.dir_sectors==g->dir_sectors&&s->geometry.inode_sectors==g->inode_sectors&&s->geometry.data_start==g->data_start&&
       pg130_scratch_bind_split(&q,g,s->nodes,n*sizeof(struct dc64_node),s->runs,r*sizeof(struct sfs64_run),s->previous,r*sizeof(struct sfs64_run))&&
       pg130_scratch_disjoint(s->nodes,n*sizeof(struct dc64_node),s,sizeof *s)&&
       pg130_scratch_disjoint(s->runs,r*sizeof(struct sfs64_run),s,sizeof *s)&&
       pg130_scratch_disjoint(s->previous,r*sizeof(struct sfs64_run),s,sizeof *s);
}
struct pg130_workspace {
    struct pg130_scratch scratch; /* installed callers bind before admission */
    struct pp64_stream_workspace work;
#if !defined(STYLEOS_PM132_NATIVE_EXECUTOR) && !defined(STYLEOS_SINGLE_POOL_BOOT_130)
    struct dc64_node nodes[PG130_NODES];
    struct sfs64_run runs[PG130_RUNS],previous[PG130_RUNS];
#endif
    struct bs_service block;
    /* Persistent, caller-owned mounts and writer: not on the kernel stack.
     * Retain the broker's monotonic serial across every close/reopen. */
    struct pv64_volume volume;
    struct pp98_writer writer;
    /* Private immutable import map, separate from writer scratch. */
    uint8_t import_map[IP64_MAP_MAX];
};
/* Historical callers without a bound scratch retain their old fixture
 * arrays; production signed boot, live mounts and offline tools bind one. */
#if defined(STYLEOS_PM132_NATIVE_EXECUTOR) || defined(STYLEOS_SINGLE_POOL_BOOT_130)
static inline struct dc64_node *pg130_nodes(struct pg130_workspace *w){return w->scratch.nodes;}
static inline struct sfs64_run *pg130_runs(struct pg130_workspace *w){return w->scratch.runs;}
static inline struct sfs64_run *pg130_previous(struct pg130_workspace *w){return w->scratch.previous;}
static inline size_t pg130_node_cap(const struct pg130_workspace *w){return w->scratch.node_cap;}
static inline size_t pg130_run_cap(const struct pg130_workspace *w){return w->scratch.run_cap;}
#else
static inline struct dc64_node *pg130_nodes(struct pg130_workspace *w){return w->scratch.bytes?w->scratch.nodes:w->nodes;}
static inline struct sfs64_run *pg130_runs(struct pg130_workspace *w){return w->scratch.bytes?w->scratch.runs:w->runs;}
static inline struct sfs64_run *pg130_previous(struct pg130_workspace *w){return w->scratch.bytes?w->scratch.previous:w->previous;}
static inline size_t pg130_node_cap(const struct pg130_workspace *w){return w->scratch.bytes?w->scratch.node_cap:PG130_NODES;}
static inline size_t pg130_run_cap(const struct pg130_workspace *w){return w->scratch.bytes?w->scratch.run_cap:PG130_RUNS;}
#endif
static inline bool pg130_workspace_matches(const struct pg130_workspace *w,const struct pv64_geometry *g){
    if(!w)return false;
#if !defined(STYLEOS_PM132_NATIVE_EXECUTOR) && !defined(STYLEOS_SINGLE_POOL_BOOT_130)
    if(!w->scratch.bytes)return true;
#endif
    return pg130_scratch_matches(&w->scratch,g)&&
        pg130_scratch_disjoint(w->scratch.nodes,w->scratch.node_cap*sizeof(struct dc64_node),w,sizeof *w)&&
        pg130_scratch_disjoint(w->scratch.runs,w->scratch.run_cap*sizeof(struct sfs64_run),w,sizeof *w)&&
        pg130_scratch_disjoint(w->scratch.previous,w->scratch.run_cap*sizeof(struct sfs64_run),w,sizeof *w);
}
struct pg130_source { im_read read; void *context; uint64_t size; };
enum pg130_boundary { PG130_HELD, PG130_DATA, PG130_STAGED,
    PG130_COMMITTED, PG130_ACCEPTED, PG130_CHECKPOINT, PG130_RELEASED };
struct pg130_report {
    uint64_t transaction,old_build,new_build,free_before,free_after,retired_sectors;
    uint64_t retired_previous_only; /* obsolete extents already outside selected root */
    unsigned run_count,phase;
};
/* Optional synchronous observation of already-completed durable
 * boundaries. Report is provisional until the call succeeds; no I/O
 * or state mutation from observer. Host crash fixture may exit here. */
typedef void (*pg130_observer)(void *,enum pg130_boundary,const struct pg130_report *);
/* Authenticate the fixed root IDs and exact canonical signed file using
 * one snapshot on a trusted unrestricted mount. User file content or
 * presence is not an update admission requirement. Outputs only on success. */
bool pg130_roots(struct po64_service *,struct po64_snapshot *);
bool pg130_selected(struct po64_service *,const uint8_t [32],
                    struct po64_row *,struct im_manifest *,struct po64_snapshot *);
bool pg130_replace(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                   const struct pg130_source *,struct pg130_report *,pg130_observer,void *);
bool pg130_recover(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                   struct pg130_report *);
/* Boot-only, read-only after recovery. Caller supplies an allocator and
 * matching release; allocation remains private until the exact copied
 * envelope is authenticated. max_bytes bounds the full envelope, not FS.
 * On failure outputs are unchanged and any provisional buffer is released. */
typedef bool (*pg130_allocate)(void *,size_t,uint8_t **);
typedef void (*pg130_free)(void *,uint8_t *);
struct pg130_selection {uint64_t sequence,object,revision;};
bool pg130_load(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                size_t max_bytes,pg130_allocate,pg130_free,void *,
                uint8_t **,size_t *,struct im_manifest *,struct pg130_selection *);
bool pg130_context_make(const struct pc130_control *,uint64_t disk_sectors,uint64_t parent,
                        const uint8_t [32],const struct im_manifest *,const struct pg130_selection *,
                        struct pg130_boot_context *);
/* Cold, read-only re-admission against a freshly opened, exclusive
 * device. The public key is trusted only if obtained from the copied
 * loader context, not from disk or an application. No mount escapes. */
bool pg130_context_match(struct pg130_workspace *,struct pc130_control *,uint64_t disk_sectors,
                         const struct pg130_boot_context *);
/* Live supervisor re-admission: exact sequence from the retired trusted
 * Data mount, with the original authenticated system receipt and unchanged
 * FREE journal. Does not fabricate or modify the boot receipt. */
enum pg130_match_result {PG130_MATCH_OK,PG130_MATCH_CONTEXT,PG130_MATCH_BUSY,PG130_MATCH_WORKSPACE,
 PG130_MATCH_ATTACH,PG130_MATCH_MOUNT,PG130_MATCH_RECEIPT,PG130_MATCH_RETIRE};
enum pg130_match_result pg130_running_match_detail(struct pg130_workspace *,struct pc130_control *,uint64_t,
                         const struct pg130_boot_context *,uint64_t sequence);
bool pg130_running_match(struct pg130_workspace *,struct pc130_control *,uint64_t,
                         const struct pg130_boot_context *,uint64_t sequence);
/* Startup admission only: freshly opened control, copied trusted context,
 * exclusive device, zero-initialized caller-owned volume. No simultaneous
 * unrestricted mount. The control and workspace remain live and immutable
 * for the mount lifetime. Caller retires with pv64_close + bs_detach using
 * the saved attachment generation. After any uncertain failure cold recovery
 * is mandatory. Do not reuse the boot receipt after filesystem mutation. */
bool pg130_mount_data(struct pg130_workspace *,struct pc130_control *,uint64_t disk_sectors,
                      const struct pg130_boot_context *,uint64_t owner,struct pv64_volume *);
/* Exact user-selected source in Data/Обновления. The approval is a
 * value receipt, not a capability; revalidate on explicit install.
 * A changed source, selected generation, volume or sequence is stale.
 * No source deletion and no concurrent mounts. No RAM-sized file buffer. */
struct pg130_approval {
    struct po64_row source;
    struct im_manifest active,candidate;
    uint64_t sequence,journal_sequence,transaction,profile;
    uint8_t disk_id[16],pool_id[16];
};
bool pg130_preview_data(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                         const struct sd64_key *,struct pg130_approval *);
/* Trusted supervisor only: source is the exact Downloads child of an
 * authenticated profile directly under Data/Users. The caller authorizes the
 * account and session; this receipt independently checks source ancestry. */
bool pg132_preview_profile(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                           uint64_t profile,const struct sd64_key *,struct pg130_approval *);
bool pg130_install_data(struct pg130_workspace *,struct pc130_control *,const uint8_t [32],
                         const struct pg130_approval *,struct pg130_report *,pg130_observer,void *);
#endif
