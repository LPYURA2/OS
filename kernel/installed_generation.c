#include <styleos/installed_generation.h>

struct bytes { const uint8_t *data;size_t size; };
struct destination { uint8_t *data;size_t size; };
static bool separate(const void *a,size_t n,const void *b,size_t m){
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return a&&b&&n&&m&&n<=UINTPTR_MAX-x&&m<=UINTPTR_MAX-y&&(x+n<=y||y+m<=x);
}
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static bool blank(const uint8_t *a,size_t n){
    for(size_t i=0;i<n;i++)if(a[i])return false;
    return true;
}
static bool source(void *ctx,uint64_t at,uint8_t *out,size_t n){
    const struct bytes *b=ctx;if(at>b->size||n>b->size-at)return false;
    for(size_t i=0;i<n;i++)out[i]=b->data[(size_t)at+i];
    return true;
}
static bool compare(void *ctx,uint64_t at,const uint8_t *in,size_t n){
    const struct bytes *b=ctx;
    return at<=b->size&&n<=b->size-at&&same(in,b->data+(size_t)at,n);
}
static bool collect(void *ctx,uint64_t at,const uint8_t *in,size_t n){
    struct destination *b=ctx;if(at>b->size||n>b->size-at)return false;
    for(size_t i=0;i<n;i++)b->data[(size_t)at+i]=in[i];
    return true;
}
static bool read_slice(void *ctx,uint64_t at,uint8_t out[512]){
    struct ig_slice *s=ctx;
    return at<s->sectors&&s->io.read(s->io.context,s->first+at,out);
}
static bool write_slice(void *ctx,uint64_t at,const uint8_t in[512]){
    struct ig_slice *s=ctx;
    return at>=2&&at<s->sectors&&s->io.write(s->io.context,s->first+at,in);
}
static bool flush_slice(void *ctx){
    struct ig_slice *s=ctx;return s->io.flush(s->io.context);
}
static bool unmount(struct ig_workspace *w){
    uint64_t g=w->volume.generation;
    if(pv64_close(&w->volume)!=PO64_OK||bs_detach(&w->block,g)!=BS_OK){
        w->poisoned=true;return false;
    }
    return true;
}
static bool mount(struct ig_workspace *w,const struct iu_io *io,
                  const struct installed_disk *d,unsigned slot,bool write){
    if(w->poisoned||w->volume.attached||slot>2||(slot==2&&write))return false;
    const struct installed_part *p=&d->part[slot==2?INST_DATA:INST_SYSTEM_A+slot];
    struct pv64_geometry geo;bool redundant=false;
    if(!installed_volume_open(io->read,io->context,p,&geo,&redundant)||
       (write&&(!d->redundant||!redundant||!io->write||!io->flush)))return false;
    w->slice=(struct ig_slice){*io,p->first,p->sectors};
    /* Private partition-relative backend. Never register on the SDK/data
     * block broker. Geometry sectors are not writable even here. */
    struct bs_backend b={&w->slice,slot+1,p->sectors,write,!write,read_slice,
                         write?write_slice:0,write?flush_slice:0};
    uint64_t g=0;
    if(bs_attach(&w->block,&b,&g)!=BS_OK)return false;
    enum po64_status r=pv64_mount(&w->volume,&w->block,g,1,&geo,write,&w->work,w->nodes,
        IG_OBJECTS,w->runs,write?w->previous:0,IG_RUNS);
    if(r!=PO64_OK){
        if(w->volume.attached&&pv64_close(&w->volume)!=PO64_OK){w->poisoned=true;return false;}
        if(bs_detach(&w->block,g)!=BS_OK)w->poisoned=true;
        return false;
    }
    if(!w->volume.objects.pair.id_floor){(void)unmount(w);return false;}
    return true;
}
static struct sd64_key key(uint64_t parent,const char *name){
    struct sd64_key k={.parent=parent};
    while(name[k.length]&&k.length<SD64_NAME){k.name[k.length]=(uint8_t)name[k.length];k.length++;}
    return k;
}
static enum po64_status find(struct po64_service *s,struct po64_snapshot snap,
                             const struct sd64_key *wanted,struct po64_row *out){
    for(uint64_t off=0;;){
        struct po64_row rows[PO64_PAGE_MAX];size_t n=0;
        enum po64_status r=po64_children(s,snap,wanted->parent,off,rows,PO64_PAGE_MAX,&n);
        if(r!=PO64_OK)return r;
        for(size_t i=0;i<n;i++){
            const struct sd64_key *k=&rows[i].entry.key;
            if(k->length==wanted->length&&same(k->name,wanted->name,k->length)){
                *out=rows[i];return PO64_OK;
            }
        }
        if(n<PO64_PAGE_MAX)return PO64_END;
        if(off>UINT64_MAX-n)return PO64_CORRUPT;
        off+=n;
    }
}
static bool folder(struct po64_service *s,bool create,uint64_t *id){
    struct po64_snapshot snap;struct po64_row row;
    struct sd64_key k=key(1,"System");
    if(po64_snapshot(s,&snap)!=PO64_OK)return false;
    enum po64_status r=find(s,snap,&k,&row);
    if(r==PO64_END&&create){
        if(po64_mkdir(s,snap,&k,0)!=PO64_OK||po64_snapshot(s,&snap)!=PO64_OK)return false;
        r=find(s,snap,&k,&row);
    }
    if(r!=PO64_OK||row.entry.kind!=SD64_DIRECTORY)return false;
    *id=row.entry.target;return true;
}
static bool lookup(struct po64_service *s,struct po64_row *row){
    uint64_t id;struct po64_snapshot snap;
    if(!folder(s,false,&id)||po64_snapshot(s,&snap)!=PO64_OK)return false;
    struct sd64_key k=key(id,"Generation.supdate");
    return find(s,snap,&k,row)==PO64_OK&&row->entry.kind==SD64_FILE;
}
static bool room(struct po64_service *s,size_t bytes){
    struct po64_snapshot snap;struct sfs64_space sp;
    return po64_snapshot(s,&snap)==PO64_OK&&po116_space(s,snap,0,&sp)==PO64_OK&&
           (uint64_t)(bytes/512)+(bytes%512!=0)<=sp.free_sectors;
}
static bool store_source(struct po64_service *s,size_t bytes,pp64_source supply,void *ctx,bool replace){
    uint64_t id;struct po64_snapshot snap;struct po64_row row;
    if(!folder(s,true,&id)||po64_snapshot(s,&snap)!=PO64_OK)return false;
    struct sd64_key k=key(id,"Generation.supdate");
    enum po64_status r=find(s,snap,&k,&row);
    if(r==PO64_END)return po64_create_file(s,snap,&k,bytes,supply,ctx,&row)==PO64_OK;
    if(!replace||r!=PO64_OK||row.entry.kind!=SD64_FILE)return false;
    uint64_t token=0;
    if(po64_grant_access(s,1,&row.entry.key,row.entry.target,row.revision,PO64_WRITE,&token)!=PO64_OK)return false;
    r=po64_write(s,1,token,bytes,supply,ctx);
    if(r!=PO64_OK&&s->active)(void)po64_revoke(s,1,token);
    return r==PO64_OK;
}
static bool store(struct po64_service *s,struct bytes *b,bool replace){
    return store_source(s,b->size,source,b,replace);
}
static bool read_file(struct po64_service *s,const struct po64_row *row,pp64_sink sink,void *ctx){
    uint64_t token=0;
    if(po64_grant(s,1,&row->entry.key,row->entry.target,row->revision,&token)!=PO64_OK)return false;
    enum po64_status r=po64_read(s,1,token,sink,ctx);
    bool retired=s->active&&po64_revoke(s,1,token)==PO64_OK;
    return r==PO64_OK&&retired;
}
static bool verify_source(struct bytes *b,const uint8_t public_key[32],const struct installed_part *p,
                          struct im_manifest *m){
    if(p->sectors>UINT64_MAX/512||b->size>p->sectors*512)return false;
    return im_verify(source,b,b->size,p->sectors*512,public_key,m)==IM_OK;
}
static bool verify_disk(struct ig_workspace *w,const struct iu_io *io,const struct installed_disk *d,
                        unsigned slot,struct bytes *b){
    if(!mount(w,io,d,slot,false))return false;
    struct po64_row row;
    bool ok=lookup(&w->volume.objects,&row)&&row.bytes==b->size&&
            read_file(&w->volume.objects,&row,compare,b);
    return unmount(w)&&ok;
}
static bool inputs(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                   const void *buf,size_t n,const uint8_t public_key[32],struct installed_disk *d){
    return w&&!w->poisoned&&io&&io->read&&separate(w,sizeof *w,buf,n)&&
           separate(w,sizeof *w,public_key,32)&&separate(buf,n,public_key,32)&&
           installed_disk_open(io->read,io->context,sectors,d);
}
bool ig_seed(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
             const uint8_t *package,size_t n,const uint8_t public_key[32]){
    struct installed_disk d;struct im_manifest m;struct bytes b={package,n};
    if(!inputs(w,io,sectors,package,n,public_key,&d)||!d.redundant||!io->write||!io->flush||
       !verify_source(&b,public_key,&d.part[INST_SYSTEM_A],&m))return false;
    uint8_t p[512];
    for(unsigned i=0;i<2;i++)
        if(!io->read(io->context,d.part[INST_CONTROL].first+i,p)||!blank(p,sizeof p))return false;
    if(!mount(w,io,&d,0,true))return false;
    bool ok=room(&w->volume.objects,n)&&store(&w->volume.objects,&b,false);
    if(!unmount(w)||!ok||!verify_disk(w,io,&d,0,&b))return false;
    struct iu_journal j;
    return iu_initialize(&j,&d,io,m.build);
}
static bool stage(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
              const uint8_t *package,size_t n,const uint8_t public_key[32],
              ig_observe observe,void *context){
    struct installed_disk d;struct iu_journal j;struct im_manifest m;struct bytes b={package,n};
    if(!inputs(w,io,sectors,package,n,public_key,&d)||!iu_open(&j,&d,io)||
       !j.writable||j.state.phase!=IU_IDLE||j.state.sequence>UINT64_MAX-4)return false;
    unsigned slot=j.state.active^1;
    if(!verify_source(&b,public_key,&d.part[INST_SYSTEM_A+slot],&m)||m.build<=j.state.high_build||
       !mount(w,io,&d,slot,true))return false;
    if(observe)observe(context,IG_VERIFIED);
    bool ok=room(&w->volume.objects,n)&&iu_change(&j,IU_PREPARE,m.build);
    if(ok){
        if(observe)observe(context,IG_RESERVED);
        ok=store(&w->volume.objects,&b,true);
    }
    if(!unmount(w)||!ok)return false;
    if(observe)observe(context,IG_WRITTEN);
    if(!verify_disk(w,io,&d,slot,&b))return false;
    if(observe)observe(context,IG_READBACK);
    /* The exact authenticated source was compared byte-for-byte against the
     * cold RO file read. No staged authority before durable verification. */
    if(!iu_change(&j,IU_PUBLISH,0))return false;
    if(observe)observe(context,IG_PUBLISHED);
    return true;
}
bool ig_stage(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
              const uint8_t *package,size_t n,const uint8_t public_key[32]){
    return stage(w,io,sectors,package,n,public_key,0,0);
}
static bool select_slot(const struct iu_journal *j,enum ig_which which,
                        unsigned *slot,uint64_t *build){
    *slot=j->state.active;*build=j->state.active_build;
    if(which==IG_ACTIVE)return true;
    if(!j->writable)return false;
    *slot^=1;
    if(which==IG_PENDING&&(j->state.phase==IU_STAGED||j->state.phase==IU_TRIAL))*build=j->state.candidate_build;
    else if(which==IG_PREVIOUS&&j->state.phase==IU_IDLE&&j->state.previous_build)*build=j->state.previous_build;
    else return false;
    return true;
}
bool ig_size(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
             enum ig_which which,size_t *out){
    struct installed_disk d;struct iu_journal j;unsigned slot;uint64_t build;
    if(!w||w->poisoned||!io||!io->read||!separate(w,sizeof *w,out,sizeof *out)||
       !installed_disk_open(io->read,io->context,sectors,&d)||!iu_open(&j,&d,io)||
       !select_slot(&j,which,&slot,&build)||!mount(w,io,&d,slot,false))return false;
    struct po64_row row;
    uint64_t cap=d.part[INST_SYSTEM_A+slot].sectors;
    bool ok=lookup(&w->volume.objects,&row)&&row.bytes>=IM_HEADER+128&&
            row.bytes<=SIZE_MAX&&cap<=UINT64_MAX/512&&row.bytes<=cap*512;
    if(!unmount(w)||!ok)return false;
    *out=(size_t)row.bytes;return true;
}
bool ig_read(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
             enum ig_which which,const uint8_t public_key[32],uint8_t *out,size_t capacity,
             size_t *length,struct im_manifest *manifest){
    struct installed_disk d;struct iu_journal j;
    if(!inputs(w,io,sectors,out,capacity,public_key,&d)||
       !separate(w,sizeof *w,length,sizeof *length)||!separate(w,sizeof *w,manifest,sizeof *manifest)||
       !separate(out,capacity,length,sizeof *length)||!separate(out,capacity,manifest,sizeof *manifest)||
       !separate(length,sizeof *length,manifest,sizeof *manifest)||
       !separate(public_key,32,length,sizeof *length)||!separate(public_key,32,manifest,sizeof *manifest)||
       !iu_open(&j,&d,io))return false;
    unsigned slot;uint64_t build;
    if(!select_slot(&j,which,&slot,&build))return false;
    if(!mount(w,io,&d,slot,false))return false;
    struct po64_row row;struct destination dst={out,capacity};
    bool ok=lookup(&w->volume.objects,&row)&&row.bytes<=capacity&&
            read_file(&w->volume.objects,&row,collect,&dst);
    if(!unmount(w)||!ok)return false;
    struct bytes b={out,(size_t)row.bytes};struct im_manifest m;
    if(!verify_source(&b,public_key,&d.part[INST_SYSTEM_A+slot],&m)||m.build!=build)return false;
    *length=b.size;*manifest=m;return true;
}

/* Shared lookup for sizing and the authenticated import. DATA is mounted
 * read-only, and name.parent is the canonical external selector, not a grant. */
static bool import_row(struct po64_service *s,const struct sd64_key *name,
                       const struct installed_part *slot,size_t budget,struct po64_row *row){
    struct po64_snapshot snap;struct po64_row folder_row;
    struct sd64_key dir=key(1,"Обновления"),file=*name;
    if(po64_snapshot(s,&snap)!=PO64_OK||find(s,snap,&dir,&folder_row)!=PO64_OK||
       folder_row.entry.kind!=SD64_DIRECTORY)return false;
    file.parent=folder_row.entry.target;
    return find(s,snap,&file,row)==PO64_OK&&row->entry.kind==SD64_FILE&&
           row->bytes>=IM_HEADER+128&&row->bytes<=budget&&
           slot->sectors<=UINT64_MAX/512&&row->bytes<=slot->sectors*512;
}
bool ig_import_size(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                    const struct sd64_key *name,size_t budget,size_t *out){
    struct installed_disk d;struct iu_journal j;struct iu_import_request pending;
    if(!w||w->poisoned||!io||!io->read||!budget||
       !separate(w,sizeof *w,name,sizeof *name)||!separate(w,sizeof *w,out,sizeof *out)||
       !separate(name,sizeof *name,out,sizeof *out)||!sd64_key_valid(name)||name->parent!=1||
       !installed_disk_open(io->read,io->context,sectors,&d)||!iu_open(&j,&d,io)||
       !j.writable||j.state.phase!=IU_IDLE||iu_request_peek(&j,&pending)!=IU_REQ_NONE||
       !mount(w,io,&d,2,false))return false;
    struct po64_row row;
    bool ok=import_row(&w->volume.objects,name,&d.part[INST_SYSTEM_A+(j.state.active^1)],budget,&row);
    if(!unmount(w)||!ok)return false;
    *out=(size_t)row.bytes;return true;
}
struct import_stream {struct po64_service *fs;const struct po64_row *row;};
static bool import_pump(void *ctx,im_sink sink,void *target){
    struct import_stream *p=ctx;
    return read_file(p->fs,p->row,sink,target);
}
bool ig_preview_stream(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                       const struct sd64_key *name,const uint8_t public_key[32],size_t budget,
                       struct iu_import_request *out){
    struct installed_disk d;struct iu_journal j;struct iu_import_request pending;
    if(!w||w->poisoned||!io||!io->read||!budget||
       !separate(w,sizeof *w,name,sizeof *name)||!separate(w,sizeof *w,public_key,32)||
       !separate(w,sizeof *w,out,sizeof *out)||!separate(name,sizeof *name,out,sizeof *out)||
       !separate(public_key,32,out,sizeof *out)||!separate(public_key,32,name,sizeof *name)||
       !sd64_key_valid(name)||name->parent!=1||
       !installed_disk_open(io->read,io->context,sectors,&d)||!iu_open(&j,&d,io)||
       !j.writable||j.state.phase!=IU_IDLE||iu_request_peek(&j,&pending)!=IU_REQ_NONE||
       !mount(w,io,&d,2,false))return false;
    struct po64_row row;struct im_manifest m;
    const struct installed_part *slot=&d.part[INST_SYSTEM_A+(j.state.active^1)];
    struct import_stream stream={&w->volume.objects,&row};
    bool ok=import_row(stream.fs,name,slot,budget,&row)&&
        im_verify_stream(import_pump,&stream,row.bytes,slot->sectors*512,public_key,&m)==IM_OK&&
        m.build>j.state.high_build;
    if(!unmount(w)||!ok)return false;
    struct iu_import_request r={.name=*name,.build=m.build,.bytes=row.bytes};
    for(unsigned i=0;i<64;i++)r.digest[i]=m.digest[i];
    *out=r;return true;
}
static bool read_import(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
               const struct sd64_key *name,const uint8_t public_key[32],
               uint8_t *buffer,size_t capacity,struct iu_import_request *out){
    struct installed_disk d;struct iu_journal j;
    if(!inputs(w,io,sectors,buffer,capacity,public_key,&d)||
       !separate(w,sizeof *w,name,sizeof *name)||!separate(buffer,capacity,name,sizeof *name)||
       !separate(public_key,32,name,sizeof *name)||!sd64_key_valid(name)||name->parent!=1||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE||
       !mount(w,io,&d,2,false))return false;
    struct po64_service *s=&w->volume.objects;
    struct po64_row row;
    struct destination dst={buffer,capacity};
    bool ok=import_row(s,name,&d.part[INST_SYSTEM_A+(j.state.active^1)],capacity,&row)&&
            read_file(s,&row,collect,&dst);
    if(!unmount(w)||!ok)return false;
    /* Source bytes are immutable in trusted scratch. No data volume grants
     * survive into the write path. The read-only preview does not publish. */
    struct bytes b={buffer,(size_t)row.bytes};struct im_manifest m;
    if(!verify_source(&b,public_key,&d.part[INST_SYSTEM_A+(j.state.active^1)],&m)||
       m.build<=j.state.high_build)return false;
    struct iu_import_request r={.name=*name,.build=m.build,.bytes=row.bytes};
    for(unsigned i=0;i<64;i++)r.digest[i]=m.digest[i];
    *out=r;return true;
}
bool ig_preview(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                const struct sd64_key *name,const uint8_t public_key[32],
                uint8_t *buffer,size_t capacity,struct iu_import_request *out){
    if(!separate(w,sizeof *w,out,sizeof *out)||!separate(buffer,capacity,out,sizeof *out)||
       !separate(public_key,32,out,sizeof *out)||!separate(name,sizeof *name,out,sizeof *out))return false;
    return read_import(w,io,sectors,name,public_key,buffer,capacity,out);
}
bool ig_import(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
               const struct sd64_key *name,const uint8_t public_key[32],uint8_t *buffer,size_t capacity){
    struct iu_import_request r;
    return ig_preview(w,io,sectors,name,public_key,buffer,capacity,&r)&&
           stage(w,io,sectors,buffer,(size_t)r.bytes,public_key,0,0);
}
bool ig_import_progress(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                        const struct iu_import_request *r,const uint8_t public_key[32],uint8_t *buffer,size_t capacity,
                        ig_observe observe,void *context){
    if(!r||!separate(w,sizeof *w,r,sizeof *r)||!separate(buffer,capacity,r,sizeof *r)||
       !separate(public_key,32,r,sizeof *r)||r->bytes>capacity)return false;
    struct iu_import_request exact;
    if(!ig_preview(w,io,sectors,&r->name,public_key,buffer,capacity,&exact)||
       exact.bytes!=r->bytes||exact.build!=r->build||!same(exact.digest,r->digest,64))return false;
    return stage(w,io,sectors,buffer,(size_t)exact.bytes,public_key,observe,context);
}
bool ig_import_checked(struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                       const struct iu_import_request *r,const uint8_t public_key[32],uint8_t *buffer,size_t capacity){
    if(!r||r->bytes!=capacity)return false;
    return ig_import_progress(w,io,sectors,r,public_key,buffer,capacity,0,0);
}

/* Copy from a separately mounted exact source revision. The input reader
 * and output file transaction have distinct broker/workspace state.
 * The small window is refilled only when fully drained. */
static bool transfer_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
    struct ig_transfer *t=ctx;
    if(!p||!n||at!=t->received||n>sizeof t->window-t->used||
       n>UINT64_MAX-t->received)return false;
    for(size_t i=0;i<n;i++)t->window[t->used+i]=p[i];
    t->used+=n;t->received+=n;return true;
}
static bool transfer_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
    struct ig_transfer *t=ctx;
    if(!p||!n||at!=t->consumed||n>UINT64_MAX-t->consumed)return false;
    while(n){
        if(t->taken==t->used){
            if(t->done)return false;
            t->taken=t->used=0;
            if(po96_step(&t->input.volume.objects,&t->reader,transfer_sink,t,&t->done)!=PO64_OK||
               !t->used)return false;
        }
        size_t take=t->used-t->taken;if(take>n)take=n;
        for(size_t i=0;i<take;i++)p[i]=t->window[t->taken+i];
        t->taken+=take;t->consumed+=take;p+=take;n-=take;
    }
    return true;
}
static bool transfer_retire(struct ig_transfer *t,uint64_t token){
    struct po64_service *s=&t->input.volume.objects;
    bool ok=true;
    if(t->reader.active&&po96_cancel(s,&t->reader)!=PO64_CANCELLED)ok=false;
    if(token&&s->active&&po64_revoke(s,1,token)!=PO64_OK)ok=false;
    if(!unmount(&t->input))ok=false;
    if(!ok)t->input.poisoned=true;
    volatile uint8_t *p=t->window;
    for(size_t i=0;i<sizeof t->window;i++)p[i]=0;
    t->used=t->taken=0;t->received=t->consumed=0;t->done=false;
    return ok;
}
static bool request_matches(const struct iu_import_request *r,const struct im_manifest *m){
    return r->bytes>=IM_HEADER&&m->bytes==r->bytes-IM_HEADER&&m->build==r->build&&
           same(m->digest,r->digest,64);
}
bool ig_stage_stream(struct ig_workspace *w,struct ig_transfer *t,const struct iu_io *io,
                     uint64_t sectors,const struct iu_import_request *r,
                     const uint8_t public_key[32],ig_observe observe,void *context){
    struct installed_disk d;struct iu_journal j;struct iu_import_request exact,pending;
    if(!w||!t||w->poisoned||t->input.poisoned||w->volume.attached||
       t->input.volume.attached||t->reader.active||t->reader.busy||
       t->used||t->taken||t->received||t->consumed||t->done||
       !io||!io->read||!io->write||!io->flush||
       !separate(w,sizeof *w,t,sizeof *t)||!separate(w,sizeof *w,r,sizeof *r)||
       !separate(t,sizeof *t,r,sizeof *r)||!separate(w,sizeof *w,public_key,32)||
       !separate(t,sizeof *t,public_key,32)||!separate(r,sizeof *r,public_key,32)||
       r->bytes>SIZE_MAX||!r->bytes||
       !ig_preview_stream(w,io,sectors,&r->name,public_key,(size_t)r->bytes,&exact)||
       exact.bytes!=r->bytes||exact.build!=r->build||!same(exact.digest,r->digest,64)||
       !installed_disk_open(io->read,io->context,sectors,&d)||!iu_open(&j,&d,io)||
       !j.writable||j.state.phase!=IU_IDLE||j.state.sequence>UINT64_MAX-4||
       r->build<=j.state.high_build||iu_request_peek(&j,&pending)!=IU_REQ_NONE)return false;
    unsigned slot=j.state.active^1;
    const struct installed_part *part=&d.part[INST_SYSTEM_A+slot];
    if(!mount(&t->input,io,&d,2,false))return false;
    struct po64_service *s=&t->input.volume.objects;
    struct po64_row row;
    uint64_t token=0;
    bool ok=import_row(s,&r->name,part,(size_t)r->bytes,&row)&&row.bytes==r->bytes&&
       po64_grant(s,1,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK&&
       po96_begin(s,1,token,&t->reader)==PO64_OK;
    if(!ok||!mount(w,io,&d,slot,true)){
        (void)transfer_retire(t,token);return false;
    }
    if(observe)observe(context,IG_VERIFIED);
    ok=room(&w->volume.objects,(size_t)r->bytes)&&iu_change(&j,IU_PREPARE,r->build);
    if(ok){
        if(observe)observe(context,IG_RESERVED);
        ok=store_source(&w->volume.objects,(size_t)r->bytes,transfer_source,t,true)&&
            t->done&&t->received==r->bytes&&t->consumed==r->bytes&&t->taken==t->used;
    }
    bool input_closed=transfer_retire(t,token);
    bool output_closed=unmount(w);
    if(!ok||!input_closed||!output_closed)return false;
    if(observe)observe(context,IG_WRITTEN);
    if(!mount(w,io,&d,slot,false))return false;
    struct im_manifest durable;
    struct import_stream stream={&w->volume.objects,&row};
    ok=lookup(stream.fs,&row)&&row.bytes==r->bytes&&
       im_verify_stream(import_pump,&stream,row.bytes,part->sectors*512,public_key,&durable)==IM_OK&&
       request_matches(r,&durable);
    if(!unmount(w)||!ok)return false;
    if(observe)observe(context,IG_READBACK);
    /* A fresh signed payload digest, exact build and envelope length must
     * match the approved request after cold readback. Unlike buffered stage,
     * this compares authenticated identity, not literal signature bytes.
     * No source or destination handle remains at journal publication. */
    if(!iu_change(&j,IU_PUBLISH,0))return false;
    if(observe)observe(context,IG_PUBLISHED);
    return true;
}
