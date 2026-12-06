#include <styleos/pool_generation_130.h>

static bool equal_bytes(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static bool same_manifest(const struct im_manifest *a,const struct im_manifest *b){
    return a->build==b->build&&a->bytes==b->bytes&&equal_bytes(a->digest,b->digest,sizeof a->digest);
}
static bool named_child(struct po64_service *fs,struct po64_snapshot snap,uint64_t parent,
                        const char *name,size_t n,struct po64_row *out){
    for(uint64_t at=0;;at++){
        struct po64_row row;
        if(po64_child_at(fs,snap,parent,at,&row)!=PO64_OK)return false;
        if(row.entry.key.length==n&&equal_bytes((const uint8_t *)row.entry.key.name,
                                                (const uint8_t *)name,n)){
            *out=row;return true;
        }
        if(at==UINT64_MAX)return false;
    }
}
bool pg130_roots(struct po64_service *fs,struct po64_snapshot *out){
    struct po64_snapshot snap;struct po64_row system,data;
    if(!fs||!out||fs->namespace_root||!fs->pair.id_floor||
       po64_snapshot(fs,&snap)!=PO64_OK||
       !named_child(fs,snap,1,"System",6,&system)||
       !named_child(fs,snap,1,"Data",4,&data)||
       system.entry.kind!=SD64_DIRECTORY||system.entry.target!=2||
       data.entry.kind!=SD64_DIRECTORY||data.entry.target!=3)return false;
    *out=snap;return true;
}
struct pool_pump {struct po64_service *fs;uint64_t token;};
static bool pump(void *ctx,im_sink sink,void *arg){
    struct pool_pump *p=ctx;
    return po64_read(p->fs,1,p->token,sink,arg)==PO64_OK;
}
bool pg130_selected(struct po64_service *fs,const uint8_t pub[32],
                    struct po64_row *out,struct im_manifest *manifest,struct po64_snapshot *snapshot){
    struct po64_snapshot snap;struct po64_row row;struct im_manifest m;uint64_t token=0;
    if(!pub||!out||!manifest||!snapshot||!pg130_roots(fs,&snap)||
       !named_child(fs,snap,2,"Generation.supdate",18,&row)||row.entry.kind!=SD64_FILE||
       po64_grant(fs,1,&row.entry.key,row.entry.target,row.revision,&token)!=PO64_OK)return false;
    struct pool_pump p={fs,token};
    bool ok=im_verify_stream(pump,&p,row.bytes,row.bytes,pub,&m)==IM_OK;
    if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    if(!ok)return false;
    *out=row;*manifest=m;*snapshot=snap;return true;
}
/* The block adapter admits only the actual POOL partition. CONTROL
 * continues to use pc130's independent two-sector journal scope. */
static bool pool_rd(void *ctx,uint64_t n,uint8_t *p){
    struct pc130_control *c=ctx;
    const struct installed_part *part=&c->layout.part[IP130_POOL];
    return n<part->sectors&&part->first<=UINT64_MAX-n&&c->disk.read(c->disk.context,part->first+n,p);
}
static bool pool_wr(void *ctx,uint64_t n,const uint8_t *p){
    struct pc130_control *c=ctx;
    const struct installed_part *part=&c->layout.part[IP130_POOL];
    return c->writable&&c->disk.write&&n<part->sectors&&part->first<=UINT64_MAX-n&&
           c->disk.write(c->disk.context,part->first+n,p);
}
static bool pool_fl(void *ctx){
    struct pc130_control *c=ctx;
    return c->writable&&c->disk.flush&&c->disk.flush(c->disk.context);
}
static bool source_equal(void *ctx,uint64_t at,const uint8_t *data,size_t bytes){
    const struct pg130_source *s=ctx;uint8_t buffer[512];
    if(at>s->size||bytes>s->size-at)return false;
    while(bytes){
        size_t n=bytes<sizeof buffer?bytes:sizeof buffer;
        if(!s->read(s->context,at,buffer,n)||!equal_bytes(buffer,data,n))return false;
        data+=n;at+=n;bytes-=n;
    }
    return true;
}
static bool verify_current(struct pg130_workspace *w,struct pc130_control *c,const uint8_t key[32],
                           const struct pg130_source *src,const struct im_manifest *wanted){
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,false,false,pool_rd,0,0};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(v->attached||v->objects.active||v->objects.busy)return false;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,false,&w->work,pg130_nodes(w),pg130_node_cap(w),
                       pg130_runs(w),0,pg130_run_cap(w))==PO64_OK;
    struct po64_row row;struct im_manifest actual;struct po64_snapshot snap;uint64_t token=0;
    if(ok)ok=pg130_selected(&v->objects,key,&row,&actual,&snap)&&row.bytes==src->size&&
             same_manifest(&actual,wanted)&&
             po64_grant(&v->objects,1,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK;
    if(ok){
        ok=po64_read(&v->objects,1,token,source_equal,(void *)src)==PO64_OK;
        if(po64_revoke(&v->objects,1,token)!=PO64_OK)ok=false;
    }
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    return ok&&retired;
}
static bool staged_pump(void *ctx,im_sink sink,void *arg){
    return pp130_read_staged(ctx,sink,arg)==PP64_OK;
}
static void observe(pg130_observer observer,void *context,enum pg130_boundary point,
                    const struct pg130_report *r){
    if(observer)observer(context,point,r);
}
static bool identical_inventories(struct pg130_workspace *,struct pv64_volume *,uint64_t);
bool pg130_replace(struct pg130_workspace *w,struct pc130_control *c,const uint8_t public_key[32],
                   const struct pg130_source *src,struct pg130_report *out,
                   pg130_observer observer,void *context){
    if(!w||!c||!public_key||!src||!src->read||!out||!c->writable||
       !c->hold.writable||c->hold.state.phase!=UR130_FREE)return false;
    struct im_manifest requested;const struct im_manifest *wanted=&requested;
    if(im_verify(src->read,src->context,src->size,src->size,public_key,&requested)!=IM_OK)return false;
    struct pg130_report report={0};
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,true,false,pool_rd,pool_wr,pool_fl};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(v->attached||v->objects.active||v->objects.busy||w->writer.active)return false;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,true,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w))==PO64_OK;
    struct po64_service *fs=&v->objects;
    struct po64_snapshot snap;struct po64_row row;
    struct im_manifest old;
    struct sfs64_space before={0},after={0};
    if(ok)ok=pg130_selected(fs,public_key,&row,&old,&snap);
    if(ok)ok=wanted->build>old.build&&snap.sequence<=UINT64_MAX-2&&
             c->hold.state.transaction!=UINT64_MAX&&po116_space(fs,snap,NULL,&before)==PO64_OK;
    size_t nc=0,np=0;
    if(ok)ok=pp130_inventory(&w->block,&v->layout,&w->work.pair,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w),
                             snap.sequence,&nc,&np)==PP64_OK;
    /* Ordinary COW can retain obsolete user revisions. Measure the
     * selected-only space and complete retained union BEFORE reservation. */
    struct sfs64_space selected_space={0},retained_space={0};
    struct sfs64_inventory current={pg130_runs(w),nc},previous={pg130_previous(w),np};
    if(ok)ok=sfs64_space_query(v->layout.data_sectors,v->layout.data_start,current,
                  (struct sfs64_inventory){0},&selected_space)==SFS64_ALLOC_OK&&
             sfs64_space_query(v->layout.data_sectors,v->layout.data_start,current,
                  previous,&retained_space)==SFS64_ALLOC_OK&&
             retained_space.free_sectors==before.free_sectors&&
             selected_space.free_sectors>=retained_space.free_sectors;
    if(ok)report.retired_previous_only=selected_space.free_sectors-retained_space.free_sectors;
    uint64_t txn=c->hold.state.transaction+1;
    if(ok)ok=ur130_hold(&c->hold,txn,snap.sequence,old.build,wanted->build,
                        (struct sfs64_inventory){pg130_runs(w),nc},(struct sfs64_inventory){pg130_previous(w),np},
                        (struct sfs64_update_budget){.generation_bytes=src->size});
    if(ok){
        report.transaction=txn;report.old_build=old.build;report.new_build=wanted->build;
        report.run_count=c->hold.state.count;report.free_before=before.free_sectors;
        observe(observer,context,PG130_HELD,&report);
    }
    struct pp98_writer *writer=&w->writer;struct pp64_pair committed;
    /* Reuse the deterministic allocator under exclusive ownership. A
     * reserved writer must match EVERY run before the first data write.
     * Ordinary writers are fenced; only this trusted exclusive path
     * may consume the held sectors. No application mount exists here. */
    if(ok)ok=pp98_begin(writer,&w->block,&v->layout,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w),
                         snap.sequence,&row.entry.key,row.entry.target,row.revision,src->size)==PP64_OK&&
             writer->run_count==c->hold.state.count;
    for(size_t i=0;ok&&i<writer->run_count;i++)
        ok=w->work.plan[i].first==c->hold.state.runs[i].first&&w->work.plan[i].sectors==c->hold.state.runs[i].sectors;
    bool done=false;
    while(ok&&!done){
        ok=pp98_step(writer,src->read,src->context,&done)==PP64_OK;
        if(ok)observe(observer,context,PG130_DATA,&report);
    }
    struct im_manifest staged;
    if(ok)ok=im_verify_stream(staged_pump,writer,src->size,src->size,public_key,&staged)==IM_OK&&
             same_manifest(&staged,wanted);
    if(ok)observe(observer,context,PG130_STAGED,&report);
    if(ok)ok=pp98_commit(writer,&committed)==PP64_OK&&committed.sequence==snap.sequence+1;
    if(ok)observe(observer,context,PG130_COMMITTED,&report);
    if(writer->active)(void)pp98_cancel(writer);
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(!verify_current(w,c,public_key,src,wanted))return false;
    if(!ur130_resolve(&c->hold,txn,committed.sequence,wanted->build,true))return false;
    observe(observer,context,PG130_ACCEPTED,&report);
    /* Cold re-admit the committed revision and republish the identical
     * inode maps. The retained inventory now references the new file,
     * not the obsolete one. No payload writes or previous-version API. */
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    ok=pv64_mount(v,&w->block,gen,1,&c->geometry,true,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w))==PO64_OK;
    struct pp64_pair checkpoint;
    if(ok)ok=v->objects.pair.sequence==committed.sequence&&
              pp130_checkpoint_inode(&w->block,&v->layout,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_run_cap(w),
                                      committed.sequence,&checkpoint)==PP64_OK&&
              checkpoint.sequence==committed.sequence+1;
    retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!ok||!retired||!verify_current(w,c,public_key,src,wanted))return false;
    observe(observer,context,PG130_CHECKPOINT,&report);
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    ok=pv64_mount(v,&w->block,gen,1,&c->geometry,true,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w))==PO64_OK&&
       po64_snapshot(&v->objects,&snap)==PO64_OK&&snap.sequence==checkpoint.sequence&&
       po116_space(&v->objects,snap,NULL,&after)==PO64_OK&&identical_inventories(w,v,snap.sequence);
    retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    uint64_t old_sectors=sfs64_sectors(row.bytes),new_sectors=sfs64_sectors(src->size);
    if(!ok||!retired||old_sectors>UINT64_MAX-selected_space.free_sectors||
       new_sectors>selected_space.free_sectors+old_sectors||
       after.free_sectors!=selected_space.free_sectors+old_sectors-new_sectors)return false;
    if(!ur130_release(&c->hold,txn,checkpoint.sequence,wanted->build))return false;
    report.free_after=after.free_sectors;report.retired_sectors=old_sectors;
    report.phase=UR130_FREE;
    observe(observer,context,PG130_RELEASED,&report);
    *out=report;return true;
}
/* The selected canonical file is the only publication authority here.
 * No external package is needed. Refuse ambiguous sequence, build,
 * map or journal; do not infer success from a damaged receipt. */
static bool recovery_active(struct pv64_volume *v,const uint8_t pub[32],
                            struct po64_row *row,struct im_manifest *manifest,uint64_t *seq){
    struct po64_snapshot snap;
    if(!pg130_selected(&v->objects,pub,row,manifest,&snap))return false;
    *seq=snap.sequence;return true;
}
static bool held_map(struct pg130_workspace *w,struct pv64_volume *v,const struct po64_row *row,const struct ur130_state *s){
    size_t n=0;struct sfs64_map map;
    if(ip64_export(&w->block,v->layout.owner,v->layout.inode,&w->work.pair.inode.root,
                   row->entry.target,&w->work.source,&n)!=IP64_OK||
       !sfs64_map_decode(w->work.source.map,n,v->layout.data_sectors,v->layout.data_start,&map)||
       map.file.id!=row->entry.target||map.file.revision!=row->revision||
       map.file.bytes!=row->bytes||map.count!=s->count)return false;
    uint64_t at=0;
    for(unsigned i=0;i<s->count;i++){
        struct sfs_extent64 e;uint64_t local;size_t take;
        if(!sfs64_map_chunk(&map,at,1,&e,&local,&take)||local||take!=1||
           e.first!=s->runs[i].first||sfs64_sectors(e.bytes)!=s->runs[i].sectors||
           e.bytes>row->bytes-at)return false;
        at+=e.bytes;
    }
    return at==row->bytes;
}
static bool unused_hold(struct pg130_workspace *w,struct pv64_volume *v,uint64_t seq,const struct ur130_state *s){
    size_t nc=0,np=0;struct sfs64_space a,b;uint64_t total=0;
    if(pp130_inventory(&w->block,&v->layout,&w->work.pair,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w),seq,&nc,&np)!=PP64_OK)return false;
    struct sfs64_inventory x={pg130_runs(w),nc},y={pg130_previous(w),np},h={s->runs,s->count};
    for(unsigned i=0;i<s->count;i++){
        if(s->runs[i].sectors>UINT64_MAX-total)return false;
        total+=s->runs[i].sectors;
    }
    return sfs64_space_query(v->layout.data_sectors,v->layout.data_start,x,y,&a)==SFS64_ALLOC_OK&&
           sfs64_space_fenced(v->layout.data_sectors,v->layout.data_start,x,y,h,&b)==SFS64_ALLOC_OK&&
           a.free_sectors>=b.free_sectors&&a.free_sectors-b.free_sectors==total;
}
static bool identical_inventories(struct pg130_workspace *w,struct pv64_volume *v,uint64_t seq){
    size_t nc=0,np=0;
    if(pp130_inventory(&w->block,&v->layout,&w->work.pair,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w),seq,&nc,&np)!=PP64_OK||nc!=np)return false;
    for(size_t i=0;i<nc;i++)
        if(pg130_runs(w)[i].first!=pg130_previous(w)[i].first||pg130_runs(w)[i].sectors!=pg130_previous(w)[i].sectors)return false;
    return true;
}
bool pg130_recover(struct pg130_workspace *w,struct pc130_control *c,const uint8_t pub[32],
                   struct pg130_report *out){
    if(!w||!c||!pub||!out||!c->writable||!c->hold.writable)return false;
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,true,false,pool_rd,pool_wr,pool_fl};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(v->attached||v->objects.active||v->objects.busy)return false;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,true,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w))==PO64_OK;
    struct po64_row row;struct im_manifest m;uint64_t seq=0;
    if(ok)ok=recovery_active(v,pub,&row,&m,&seq);
    struct ur130_state s=c->hold.state;
    struct pp64_pair pair;
    if(ok&&s.phase==UR130_HELD){
        if(m.build==s.old_root&&seq==s.epoch){
            /* Clear unpublished roots before proving the hold unused.
             * The selected revision and ID watermark remain unchanged. */
            ok=pp64_prepare(&w->block,&v->layout,&w->work.pair,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_run_cap(w),&pair)==PP64_OK&&
               pair.sequence==seq&&unused_hold(w,v,seq,&s)&&
               ur130_resolve(&c->hold,s.transaction,seq,m.build,false);
        }else if(m.build==s.new_root&&s.epoch!=UINT64_MAX&&seq==s.epoch+1){
            ok=held_map(w,v,&row,&s)&&ur130_resolve(&c->hold,s.transaction,seq,m.build,true);
        }else ok=false;
        if(ok)s=c->hold.state;
    }
    if(ok&&s.phase==UR130_ACCEPTED){
        ok=m.build==s.new_root&&s.epoch!=UINT64_MAX&&
           (seq==s.epoch||seq==s.epoch+1)&&held_map(w,v,&row,&s);
        if(ok&&seq==s.epoch){
            ok=pp130_checkpoint_inode(&w->block,&v->layout,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_run_cap(w),seq,&pair)==PP64_OK&&pair.sequence==seq+1;
            if(ok)seq=pair.sequence;
        }
    }else if(ok&&s.phase==UR130_ABORTED){
        ok=m.build==s.old_root&&seq==s.epoch&&unused_hold(w,v,seq,&s);
    }else if(ok&&s.phase!=UR130_FREE)ok=false;
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(s.phase==UR130_FREE){
        *out=(struct pg130_report){.new_build=m.build,.phase=UR130_FREE};
        return true;
    }
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    struct po64_row check;struct im_manifest actual;uint64_t verified=0;
    ok=pv64_mount(v,&w->block,gen,1,&c->geometry,true,&w->work,pg130_nodes(w),pg130_node_cap(w),pg130_runs(w),pg130_previous(w),pg130_run_cap(w))==PO64_OK&&
       recovery_active(v,pub,&check,&actual,&verified)&&verified==seq&&
       check.entry.target==row.entry.target&&check.revision==row.revision&&same_manifest(&m,&actual);
    if(ok)ok=s.phase==UR130_ACCEPTED?held_map(w,v,&check,&s)&&identical_inventories(w,v,seq):
                                    unused_hold(w,v,seq,&s);
    retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!ok||!retired||!ur130_release(&c->hold,s.transaction,seq,m.build))return false;
    *out=(struct pg130_report){.transaction=s.transaction,.old_build=s.old_root,
                               .new_build=m.build,.phase=s.phase};
    return true;
}

struct pg130_buffer {uint8_t *p;size_t length,seen;};
static bool buffer_sink(void *ctx,uint64_t at,const uint8_t *data,size_t n){
    struct pg130_buffer *b=ctx;
    if(at!=b->seen||at>b->length||n>b->length-at)return false;
    for(size_t i=0;i<n;i++)b->p[b->seen+i]=data[i];
    b->seen+=n;return true;
}
static bool buffer_read(void *ctx,uint64_t at,uint8_t *data,size_t n){
    const struct pg130_buffer *b=ctx;
    if(at>b->length||n>b->length-at)return false;
    for(size_t i=0;i<n;i++)data[i]=b->p[(size_t)at+i];
    return true;
}
bool pg130_load(struct pg130_workspace *w,struct pc130_control *c,const uint8_t key[32],
                size_t max_bytes,pg130_allocate allocate,pg130_free release,void *context,
                uint8_t **out,size_t *length,struct im_manifest *manifest,struct pg130_selection *selected){
    if(!w||!c||!key||!allocate||!release||!out||!length||!manifest||!selected||
       max_bytes<IM_HEADER||!c->hold.valid||!c->hold.writable||
       c->hold.state.phase!=UR130_FREE)return false;
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,false,false,pool_rd,0,0};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(v->attached||v->objects.active||v->objects.busy)return false;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,false,&w->work,pg130_nodes(w),pg130_node_cap(w),
                       pg130_runs(w),0,pg130_run_cap(w))==PO64_OK;
    struct po64_row row;struct im_manifest expected,actual;struct po64_snapshot snap;
    struct pg130_buffer b={0};uint64_t token=0;
    if(ok)ok=pg130_selected(&v->objects,key,&row,&expected,&snap)&&row.bytes<=max_bytes&&
             row.bytes<=SIZE_MAX&&row.bytes>=IM_HEADER;
    if(ok){
        b.length=(size_t)row.bytes;
        ok=allocate(context,b.length,&b.p)&&b.p;
    }
    if(ok)ok=po64_grant(&v->objects,1,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK;
    if(ok){
        ok=po64_read(&v->objects,1,token,buffer_sink,&b)==PO64_OK&&b.seen==b.length;
        if(po64_revoke(&v->objects,1,token)!=PO64_OK)ok=false;
    }
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(ok&&retired)ok=im_verify(buffer_read,&b,b.length,b.length,key,&actual)==IM_OK&&
                        same_manifest(&actual,&expected);
    else ok=false;
    if(!ok){if(b.p)release(context,b.p);return false;}
    *out=b.p;*length=b.length;*manifest=actual;
    *selected=(struct pg130_selection){snap.sequence,row.entry.target,row.revision};
    return true;
}

bool pg130_context_make(const struct pc130_control *c,uint64_t sectors,uint64_t parent,
                        const uint8_t key[32],const struct im_manifest *m,const struct pg130_selection *s,
                        struct pg130_boot_context *out){
    if(!c||!key||!m||!s||!out||!c->layout.redundant||!c->hold.valid||
       !c->hold.writable||c->hold.state.phase!=UR130_FREE)return false;
    const struct installed_part *p=&c->layout.part[IP130_POOL];
    struct pg130_boot_context ctx={.magic=PG130_BOOT_MAGIC,.version=PG130_BOOT_VERSION,
        .size=sizeof ctx,.parent=parent,.journal_sequence=c->hold.state.sequence,
        .transaction=c->hold.state.transaction,.fs_sequence=s->sequence,.object=s->object,
        .revision=s->revision,.build=m->build,.bytes=m->bytes,.disk_sectors=sectors,
        .pool_first=p->first,.pool_sectors=p->sectors};
    for(size_t i=0;i<16;i++){
        ctx.disk_id[i]=c->layout.id[i];
        ctx.control_id[i]=c->layout.part[IP130_CONTROL].id[i];ctx.pool_id[i]=p->id[i];
    }
    for(size_t i=0;i<32;i++)ctx.public_key[i]=key[i];
    for(size_t i=0;i<64;i++)ctx.digest[i]=m->digest[i];
    if(!pg130_context_shape(&ctx))return false;
    *out=ctx;return true;
}
enum pg130_match_result pg130_running_match_detail(struct pg130_workspace *w,struct pc130_control *c,uint64_t sectors,
                         const struct pg130_boot_context *ctx,uint64_t sequence){
    if(!w||!c||!pg130_context_shape(ctx)||sequence<ctx->fs_sequence||!c->layout.redundant||
       !c->hold.valid||!c->hold.writable||
       c->hold.state.phase!=UR130_FREE||ctx->disk_sectors!=sectors||
       ctx->journal_sequence!=c->hold.state.sequence||ctx->transaction!=c->hold.state.transaction||
       ctx->pool_first!=c->layout.part[IP130_POOL].first||
       ctx->pool_sectors!=c->layout.part[IP130_POOL].sectors||
       !equal_bytes(ctx->disk_id,c->layout.id,16)||
       !equal_bytes(ctx->control_id,c->layout.part[IP130_CONTROL].id,16)||
       !equal_bytes(ctx->pool_id,c->layout.part[IP130_POOL].id,16))return PG130_MATCH_CONTEXT;
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,false,false,pool_rd,0,0};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(v->attached||v->objects.active||v->objects.busy)return PG130_MATCH_BUSY;
    if(!pg130_workspace_matches(w,&c->geometry))return PG130_MATCH_WORKSPACE;
    if(bs_attach(&w->block,&be,&gen)!=BS_OK)return PG130_MATCH_ATTACH;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,false,&w->work,pg130_nodes(w),pg130_node_cap(w),
                      pg130_runs(w),0,pg130_run_cap(w))==PO64_OK;
    bool mounted=ok;
    struct po64_row row;struct im_manifest m;struct po64_snapshot snap;
    if(ok)ok=pg130_selected(&v->objects,ctx->public_key,&row,&m,&snap)&&
             snap.sequence==sequence&&row.entry.target==ctx->object&&
             row.revision==ctx->revision&&m.build==ctx->build&&m.bytes==ctx->bytes&&
             equal_bytes(m.digest,ctx->digest,64);
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!retired)return PG130_MATCH_RETIRE;
    if(!mounted)return PG130_MATCH_MOUNT;
    return ok?PG130_MATCH_OK:PG130_MATCH_RECEIPT;
}

bool pg130_running_match(struct pg130_workspace *w,struct pc130_control *c,uint64_t sectors,
                         const struct pg130_boot_context *ctx,uint64_t sequence){
    return pg130_running_match_detail(w,c,sectors,ctx,sequence)==PG130_MATCH_OK;
}

bool pg130_context_match(struct pg130_workspace *w,struct pc130_control *c,uint64_t sectors,
                         const struct pg130_boot_context *ctx){
    return ctx&&pg130_running_match(w,c,sectors,ctx,ctx->fs_sequence);
}
bool pg130_mount_data(struct pg130_workspace *w,struct pc130_control *c,uint64_t sectors,
                      const struct pg130_boot_context *ctx,uint64_t owner,struct pv64_volume *v){
    if(!w||!c||!v||!owner||v->attached||v->objects.active||v->objects.busy||
       !pg130_context_match(w,c,sectors,ctx))return false;
    /* Authenticated FREE is the only permitted empty-fence state.
     * Exclusive supervisor ownership spans both the admission and mount. */
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,true,false,pool_rd,pool_wr,pool_fl};
    uint64_t gen=0;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    if(pv130_mount_subtree(v,&w->block,gen,owner,&c->geometry,&w->work,pg130_nodes(w),pg130_node_cap(w),
                           pg130_runs(w),pg130_previous(w),pg130_run_cap(w),(struct sfs64_inventory){0},3)==PO64_OK&&
       v->objects.pair.sequence==ctx->fs_sequence)return true;
    if(pv64_close(v)==PO64_OK)(void)bs_detach(&w->block,gen);
    return false;
}

/* Exclusive supervisor only: this reader does not enter a filesystem
 * service from inside the writer or retain any grant. The validated source
 * file remains allocated in every retained inventory for the entire call.
 * The only mutation is to the distinct canonical System file. */
struct pg130_import_reader {
    struct pc130_control *control;
    struct sfs64_map map;
    uint64_t base;
};
static bool import_read(void *opaque,uint64_t at,uint8_t *out,size_t bytes){
    const struct pg130_import_reader *r=opaque;
    if(!r||!out||at>r->map.file.bytes||bytes>r->map.file.bytes-at)return false;
    while(bytes){
        struct sfs_extent64 extent;uint64_t local;size_t take;
        struct sfs_window64 window;
        if(!sfs64_map_chunk(&r->map,at,bytes,&extent,&local,&take)||
           !sfs64_window(extent,r->map.capacity,local,take,&window)||
           !window.bytes||window.bytes>take||window.offset>=512||
           window.bytes>512-window.offset||window.sector>UINT64_MAX-r->base)return false;
        uint8_t sector[512];
        if(!pool_rd(r->control,r->base+window.sector,sector))return false;
        for(unsigned i=0;i<window.bytes;i++)out[i]=sector[window.offset+i];
        at+=window.bytes;out+=window.bytes;bytes-=window.bytes;
    }
    return true;
}
static bool approval_same(const struct pg130_approval *a,const struct pg130_approval *b){
    return a->profile==b->profile&&a->sequence==b->sequence&&a->journal_sequence==b->journal_sequence&&
        a->transaction==b->transaction&&equal_bytes(a->disk_id,b->disk_id,16)&&
        equal_bytes(a->pool_id,b->pool_id,16)&&
        a->source.entry.kind==SD64_FILE&&b->source.entry.kind==SD64_FILE&&
        sd64_compare(&a->source.entry.key,&b->source.entry.key)==0&&
        a->source.entry.target==b->source.entry.target&&a->source.revision==b->source.revision&&
        a->source.bytes==b->source.bytes&&same_manifest(&a->active,&b->active)&&
        same_manifest(&a->candidate,&b->candidate);
}
static bool import_prepare(struct pg130_workspace *w,struct pc130_control *c,const uint8_t pub[32],
                           uint64_t profile,const struct sd64_key *name,struct pg130_approval *out,
                           struct pg130_import_reader *reader){
    if(!w||!c||!pub||!name||!out||!reader||!sd64_key_valid(name)||
       !c->writable||!c->hold.writable||c->hold.state.phase!=UR130_FREE||
       w->volume.attached||w->volume.objects.active||w->volume.objects.busy||w->writer.active)
        return false;
    static const char folder_name[]="Обновления",downloads[]="Загрузки";
    static const char suffix[]=".supdate";
    if(name->length<=sizeof suffix-1||
       !equal_bytes(name->name+name->length-(sizeof suffix-1),(const uint8_t *)suffix,sizeof suffix-1))
        return false;
    const struct bs_backend be={c,1,c->layout.part[IP130_POOL].sectors,false,false,pool_rd,0,0};
    uint64_t gen=0;struct pv64_volume *v=&w->volume;
    if(!pg130_workspace_matches(w,&c->geometry)||bs_attach(&w->block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(v,&w->block,gen,1,&c->geometry,false,&w->work,pg130_nodes(w),pg130_node_cap(w),
                       pg130_runs(w),0,pg130_run_cap(w))==PO64_OK;
    struct pg130_approval receipt={0};struct po64_snapshot snap;
    struct po64_row canonical,folder;uint64_t token=0;
    struct po64_service *fs=&v->objects;
    if(ok)ok=pg130_selected(fs,pub,&canonical,&receipt.active,&snap);
    if(ok&&profile){
        struct po64_row users;uint64_t parent=0;
        ok=profile>3&&named_child(fs,snap,3,"Users",5,&users)&&users.entry.kind==SD64_DIRECTORY&&
           po132_directory_parent(fs,snap,profile,&parent)==PO64_OK&&parent==users.entry.target;
    }
    if(ok)ok=named_child(fs,snap,profile?profile:3,profile?downloads:folder_name,
                         profile?sizeof downloads-1:sizeof folder_name-1,&folder)&&
             folder.entry.kind==SD64_DIRECTORY&&folder.entry.target==name->parent&&
             named_child(fs,snap,name->parent,(const char *)name->name,name->length,&receipt.source)&&
             receipt.source.entry.kind==SD64_FILE&&receipt.source.entry.target!=canonical.entry.target&&
             po64_grant(fs,1,&receipt.source.entry.key,receipt.source.entry.target,receipt.source.revision,&token)==PO64_OK;
    if(ok){
        struct pool_pump p={fs,token};
        ok=im_verify_stream(pump,&p,receipt.source.bytes,receipt.source.bytes,pub,&receipt.candidate)==IM_OK&&
           receipt.candidate.build>receipt.active.build;
        if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    }
    size_t map_bytes=0;
    struct pg130_import_reader r={.control=c};
    if(ok)ok=ip64_export(&w->block,v->layout.owner,v->layout.inode,&w->work.pair.inode.root,
                          receipt.source.entry.target,&w->work.source,&map_bytes)==IP64_OK&&
              map_bytes<=sizeof w->import_map;
    if(ok){
        for(size_t i=0;i<map_bytes;i++)w->import_map[i]=w->work.source.map[i];
        ok=sfs64_map_decode(w->import_map,map_bytes,v->layout.data_sectors,v->layout.data_start,&r.map)&&
            r.map.file.id==receipt.source.entry.target&&r.map.file.revision==receipt.source.revision&&
            r.map.file.bytes==receipt.source.bytes;
        r.base=c->geometry.start+2+c->geometry.dir_sectors+c->geometry.inode_sectors;
    }
    bool retired=pv64_close(v)==PO64_OK&&bs_detach(&w->block,gen)==BS_OK;
    if(!ok||!retired)return false;
    receipt.profile=profile;receipt.sequence=snap.sequence;receipt.journal_sequence=c->hold.state.sequence;
    receipt.transaction=c->hold.state.transaction;
    for(unsigned i=0;i<16;i++){
        receipt.disk_id[i]=c->layout.id[i];receipt.pool_id[i]=c->layout.part[IP130_POOL].id[i];
    }
    *out=receipt;*reader=r;return true;
}
bool pg130_preview_data(struct pg130_workspace *w,struct pc130_control *c,const uint8_t pub[32],
                         const struct sd64_key *name,struct pg130_approval *out){
    struct pg130_import_reader r;
    return import_prepare(w,c,pub,0,name,out,&r);
}
bool pg132_preview_profile(struct pg130_workspace *w,struct pc130_control *c,const uint8_t pub[32],
                           uint64_t profile,const struct sd64_key *name,struct pg130_approval *out){
    struct pg130_import_reader r;
    return profile&&import_prepare(w,c,pub,profile,name,out,&r);
}
bool pg130_install_data(struct pg130_workspace *w,struct pc130_control *c,const uint8_t pub[32],
                         const struct pg130_approval *approved,struct pg130_report *report,
                         pg130_observer observer,void *context){
    if(!approved||!report||!sd64_key_valid(&approved->source.entry.key))return false;
    struct pg130_approval now;struct pg130_import_reader r;
    if(!import_prepare(w,c,pub,approved->profile,&approved->source.entry.key,&now,&r)||!approval_same(approved,&now))return false;
    /* Verify the private map's exact bytes before any reservation. The
     * lower controller independently verifies source, staged and published
     * bytes. A signed but different candidate cannot borrow approval. */
    struct im_manifest exact;
    if(im_verify(import_read,&r,now.source.bytes,now.source.bytes,pub,&exact)!=IM_OK||
       !same_manifest(&exact,&now.candidate))return false;
    struct pg130_source input={import_read,&r,now.source.bytes};
    return pg130_replace(w,c,pub,&input,report,observer,context);
}
