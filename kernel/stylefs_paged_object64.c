#include <styleos/stylefs_paged_object64.h>
#include <styleos/sha256.h>
static bool sep(const void *a,size_t n,const void *b,size_t m){
 return a&&b&&n<=UINTPTR_MAX-(uintptr_t)a&&m<=UINTPTR_MAX-(uintptr_t)b&&
 ((uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a);
}
static enum po64_status status(enum pp64_status rc){
 switch(rc){
 case PP64_OK:return PO64_OK;
 case PP64_FULL:return PO64_FULL;
 case PP64_IO:return PO64_IO;
 case PP64_UNCERTAIN:return PO64_UNCERTAIN;
 case PP64_CORRUPT:return PO64_CORRUPT;
 case PP64_CANCELLED:return PO64_CANCELLED;
 default:return PO64_STALE;
 }
}
static struct po64_handle *handles(struct po64_service *s){return kr132_enabled(&s->dynamic_handles)?s->dynamic_handles.data:s->handles;}
bool po64_configure_handles(struct po64_service *s,struct kr132_allocator a){
 if(!s||s->active||s->busy||s->serial)return false;
 for(unsigned i=0;i<PO64_HANDLES;i++)if(s->handles[i].token)return false;
 return kr132_configure(&s->dynamic_handles,a);
}
static void forget(struct po64_service *s){
 for(unsigned i=0;i<po64_handle_capacity(s);i++)kr132_zero(handles(s)+i,sizeof(struct po64_handle));
 kr132_reclaim(&s->dynamic_handles,sizeof(struct po64_handle));
}
static void clear(struct po64_service *s){
 forget(s);s->reader=0;s->writer=0;s->copy=0;s->active=false;s->hold_count=0;s->namespace_root=0;s->namespace_parent=0;s->namespace_account=0;s->namespace_session=0;
 for(unsigned i=0;i<PO130_HOLD_RUNS;i++)s->held[i]=(struct sfs64_run){0};
}
static struct sfs64_inventory hold(const struct po64_service *s){
 return (struct sfs64_inventory){s->held,s->hold_count};
}
static bool mode(struct bs_service *b,const struct pp64_layout *l,bool write){
 const uint64_t tokens[]={l->receipt,l->dir,l->inode,l->data};
 for(unsigned i=0;i<4;i++){
  bool found=false;
  for(unsigned j=0;j<bs_grant_capacity(b);j++){
   const struct bs_grant *g=bs_grant_at(b,j);
   if(g->token==tokens[i]&&g->owner==l->owner&&g->rights==(write?(BS_READ|BS_WRITE):BS_READ)&&g->token){
    found=true;break;
   }
  }
  if(!found)return false;
 }
 return true;
}
static bool span(struct po64_service *s,const void *p,size_t n){
 return sep(p,n,s,sizeof *s)&&po64_handle_separate(s,p,n)&&bs_external(s->block,p,n)&&
 sep(p,n,s->work,sizeof *s->work)&&sep(p,n,s->nodes,s->node_cap*sizeof *s->nodes)&&
 sep(p,n,s->runs,s->run_cap*sizeof *s->runs)&&
 (!s->writable||sep(p,n,s->previous,s->run_cap*sizeof *s->previous));
}
/* Nodes originate only from the completely validated selected hierarchy,
 * sorted by stable ID. A broken or missing parent fails closed. */
static const struct dc64_node *node(const struct dc64_node *a,size_t count,uint64_t id){
 size_t lo=0,hi=count;
 while(lo<hi){size_t m=lo+(hi-lo)/2;if(a[m].id<id)lo=m+1;else hi=m;}
 return lo<count&&a[lo].id==id?&a[lo]:0;
}
static bool scope_root(const struct dc64_node *a,size_t count,uint64_t root,uint64_t parent){
 const struct dc64_node *n=node(a,count,root);
 return n&&n->kind==SD64_DIRECTORY&&n->parent==parent;
}
/* All parent walks are bounded by the actual validated graph population.
 * Return an exact distance only if the requested ancestor is reached. */
static bool ancestor_distance(const struct po64_service *s,uint64_t parent,uint64_t root,size_t *distance){
 const size_t count=(size_t)s->work->pair.dir.count;
 if(count>s->node_cap)return false;
 for(size_t depth=0;depth<=count;depth++){
  if(parent==root){
   const struct dc64_node *n=root==1?0:node(s->nodes,count,root);
   if(root!=1&&(!n||n->kind!=SD64_DIRECTORY))return false;
   if(distance)*distance=depth;
   return true;
  }
  if(parent<=1)return false;
  const struct dc64_node *n=node(s->nodes,count,parent);
  if(!n||n->kind!=SD64_DIRECTORY)return false;
  parent=n->parent;
 }
 return false;
}
static bool scope_parent(const struct po64_service *s,uint64_t parent){
 return !s->namespace_root||ancestor_distance(s,parent,s->namespace_root,0);
}
static enum po64_status mount(struct po64_service *s,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,struct sfs64_run *previous,size_t rcap,bool write,struct sfs64_inventory fence,uint64_t root){
 if(!s)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(s->active||!kr132_shape(&s->dynamic_handles,sizeof(struct po64_handle))||s->dynamic_handles.capacity||!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs)return PO64_INVALID;
 const void *p[]={s,b,l,w,a,runs,previous};size_t n[]={sizeof *s,sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,rcap*sizeof *previous};
 for(unsigned i=0;i<(write?7u:6u);i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PO64_INVALID;
 for(unsigned i=0;i<(write?7u:6u);i++)if(i!=1&&!bs_external(b,p[i],n[i]))return PO64_INVALID;
 if(fence.count>PO130_HOLD_RUNS||(fence.count&&(!write||!fence.runs)))return PO64_INVALID;
 if(fence.count){
  for(unsigned i=0;i<7;i++)if(!sep(p[i],n[i],fence.runs,fence.count*sizeof *fence.runs))return PO64_INVALID;
  uint64_t end=l->data_start;
  for(size_t i=0;i<fence.count;i++){
   struct sfs64_run r=fence.runs[i];
   if(!r.sectors||r.first<end||r.first>=l->data_sectors||r.sectors>l->data_sectors-r.first)return PO64_INVALID;
   end=r.first+r.sectors;
  }
 }
 if(!mode(b,l,write))return PO64_DENIED;
 if(s->serial==UINT64_MAX)return PO64_FULL;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&pair);
 if(rc!=PP64_OK)return status(rc);
 if(root&&(!write||!pair.id_floor||!scope_root(a,(size_t)w->pair.dir.count,root,1)))return PO64_DENIED;
 clear(s);s->namespace_root=root;s->namespace_parent=root?1:0;s->block=b;s->layout=*l;s->pair=pair;s->work=w;s->nodes=a;s->node_cap=cap;s->runs=runs;s->run_cap=rcap;
 s->mount_id=++s->serial;s->writable=write;s->previous=previous;
 s->hold_count=fence.count;for(size_t i=0;i<fence.count;i++)s->held[i]=fence.runs[i];
 s->active=true;return PO64_OK;
}
enum po64_status po64_mount(struct po64_service *s,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap){
 return mount(s,b,l,w,a,cap,runs,0,rcap,false,(struct sfs64_inventory){0},0);
}
enum po64_status po64_mount_rw(struct po64_service *s,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,struct sfs64_run *previous,size_t rcap){
 return mount(s,b,l,w,a,cap,runs,previous,rcap,true,(struct sfs64_inventory){0},0);
}
enum po64_status po130_mount_rw_fenced(struct po64_service *s,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,struct sfs64_run *previous,size_t rcap,
 struct sfs64_inventory fence){
 return mount(s,b,l,w,a,cap,runs,previous,rcap,true,fence,0);
}
enum po64_status po130_mount_subtree(struct po64_service *s,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,struct sfs64_run *previous,size_t rcap,
 struct sfs64_inventory fence,uint64_t root){
 if(root<=1)return PO64_INVALID;
 return mount(s,b,l,w,a,cap,runs,previous,rcap,true,fence,root);
}
enum po64_status po64_unmount(struct po64_service *s){
 if(!s)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 clear(s);return PO64_OK;
}
static enum po64_status live(struct po64_service *s){
 if(!s->active)return PO64_STALE;
 if(!mode(s->block,&s->layout,s->writable)){clear(s);return PO64_STALE;}
 struct pp64_pair p;
 enum pp64_status rc=pp64_mount(s->block,&s->layout,&s->work->pair,s->nodes,s->node_cap,s->runs,s->run_cap,&p);
 if(rc!=PP64_OK){clear(s);return status(rc);}
 if(p.sequence!=s->pair.sequence||p.dir_epoch!=s->pair.dir_epoch||p.inode_epoch!=s->pair.inode_epoch||p.slot!=s->pair.slot||p.id_floor!=s->pair.id_floor||
    (s->namespace_root&&(!p.id_floor||!scope_root(s->nodes,(size_t)s->work->pair.dir.count,s->namespace_root,s->namespace_parent)))){
  clear(s);return PO64_STALE;
 }
 return PO64_OK;
}
enum po64_status po132_restrict_profile(struct po64_service *s,uint64_t root,
 uint64_t parent,uint64_t account,uint32_t session){
 if(!s||root<=1||parent<=1||root==parent||!account||!session)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!s->writable||s->namespace_root||!s->pair.id_floor)return PO64_DENIED;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 if(!scope_root(s->nodes,(size_t)s->work->pair.dir.count,root,parent))return PO64_DENIED;
 if(s->serial==UINT64_MAX)return PO64_FULL;
 forget(s);s->mount_id=++s->serial;
 s->namespace_root=root;s->namespace_parent=parent;
 s->namespace_account=account;s->namespace_session=session;
 return PO64_OK;
}
enum po64_status po64_grant_access(struct po64_service *s,uint64_t principal,const struct sd64_key *key,uint64_t id,uint64_t rev,unsigned rights,uint64_t *token){
 if(!s||!principal||id<=1||!rev||!rights||(rights&~(PO64_READ|PO64_WRITE)))return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if((rights&PO64_WRITE)&&!s->writable)return PO64_DENIED;
 if(!span(s,key,sizeof *key)||!span(s,token,sizeof *token)||!sep(key,sizeof *key,token,sizeof *token)||!sd64_key_valid(key))return PO64_INVALID;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 if(!scope_parent(s,key->parent))return PO64_DENIED;
 struct dc64_state *d=&s->work->pair.dir;uint64_t found=0;uint8_t kind=0;
 enum sd64_status dr=d->count?sd64_lookup(s->block,s->layout.owner,s->layout.dir,&d->root,key,s->work->pair.dw.page,&found,&kind):SD64_MISSING;
 if(dr==SD64_IO){clear(s);return PO64_IO;}
 if(dr==SD64_CORRUPT){clear(s);return PO64_CORRUPT;}
 if(dr!=SD64_OK||found!=id||kind!=SD64_FILE)return PO64_DENIED;
 struct sfs64_file f;
 enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,&s->work->pair.inode.root,id,&s->work->pair.iw,&f);
 if(ir==IP64_IO){clear(s);return PO64_IO;}
 if(ir!=IP64_OK){clear(s);return PO64_CORRUPT;}
 if(f.revision!=rev)return PO64_STALE;
 if(s->serial==UINT64_MAX)return PO64_FULL;
 unsigned i=0;while(i<po64_handle_capacity(s)&&handles(s)[i].token)++i;
 if(i==po64_handle_capacity(s)){
  s->busy=true;bool grew=kr132_grow(&s->dynamic_handles,sizeof(struct po64_handle))!=0;s->busy=false;
  if(!grew)return PO64_FULL;
 }
 uint64_t t=++s->serial;
 handles(s)[i]=(struct po64_handle){t,principal,id,rev,*key,rights};
 *token=t;return PO64_OK;
}
enum po64_status po64_grant(struct po64_service *s,uint64_t principal,const struct sd64_key *key,uint64_t id,uint64_t rev,uint64_t *token){
 return po64_grant_access(s,principal,key,id,rev,PO64_READ,token);
}
static struct po64_handle *find(struct po64_service *s,uint64_t principal,uint64_t token){
 for(unsigned i=0;i<po64_handle_capacity(s);i++)if(handles(s)[i].token==token&&handles(s)[i].principal==principal)return &handles(s)[i];
 return 0;
}
enum po64_status po64_revoke(struct po64_service *s,uint64_t principal,uint64_t token){
 if(!s||!principal||!token)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 struct po64_handle *h=find(s,principal,token);if(!h)return PO64_DENIED;
 kr132_zero(h,sizeof *h);kr132_reclaim(&s->dynamic_handles,sizeof *h);return PO64_OK;
}
enum po64_status po64_revoke_owner(struct po64_service *s,uint64_t principal){
 if(!s||!principal)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 for(unsigned i=0;i<po64_handle_capacity(s);i++)if(handles(s)[i].principal==principal)kr132_zero(handles(s)+i,sizeof(struct po64_handle));
 kr132_reclaim(&s->dynamic_handles,sizeof(struct po64_handle));
 return PO64_OK;
}
enum po64_status po64_read(struct po64_service *s,uint64_t principal,uint64_t token,pp64_sink sink,void *ctx){
 if(!s||!principal||!token||!sink)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 struct po64_handle *h=find(s,principal,token);if(!h||!(h->rights&PO64_READ))return PO64_DENIED;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 /* Key copied to local trusted span; callback reentry cannot revoke or
  * change token. The raw service is never exposed to applications. */
 struct po64_handle copy=*h;
 s->busy=true;
 enum pp64_status pr=pp64_get(s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->run_cap,
  s->pair.sequence,&copy.key,copy.id,copy.revision,sink,ctx);
 s->busy=false;
 rc=status(pr);
 if(rc!=PO64_OK&&rc!=PO64_CANCELLED)clear(s);
 return rc;
}

enum po64_status po96_begin(struct po64_service *s,uint64_t principal,uint64_t token,struct pp96_reader *r){
 if(!s||!principal||!token||!r)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,r,sizeof *r)||r->active||r->busy)return PO64_INVALID;
 struct po64_handle *h=find(s,principal,token);
 if(!h||!(h->rights&PO64_READ))return PO64_DENIED;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct po64_handle copy=*h;
 enum pp64_status pr=pp96_begin(r,s->block,&s->layout,s->work,s->nodes,s->node_cap,
    s->runs,s->run_cap,s->pair.sequence,&copy.key,copy.id,copy.revision);
 rc=status(pr);
 if(rc!=PO64_OK){clear(s);return rc;}
 s->reader=r;s->busy=true;return PO64_OK;
}
enum po64_status po96_step(struct po64_service *s,struct pp96_reader *r,pp64_sink sink,void *ctx,bool *done){
 if(!s||!r||!sink||!done)return PO64_INVALID;
 if(!s->active||!s->busy||s->reader!=r)return PO64_DENIED;
 if(r->busy)return PO64_BUSY;
 if(!span(s,done,sizeof *done)||!sep(done,sizeof *done,r,sizeof *r))return PO64_INVALID;
 enum po64_status rc=status(pp96_step(r,sink,ctx,done));
 if(!r->active){
  s->reader=0;s->busy=false;
  if(rc!=PO64_OK&&rc!=PO64_CANCELLED)clear(s);
 }
 return rc;
}
enum po64_status po96_cancel(struct po64_service *s,struct pp96_reader *r){
 if(!s||!r)return PO64_INVALID;
 if(!s->active||!s->busy||s->reader!=r)return PO64_DENIED;
 if(r->busy)return PO64_BUSY;
 enum po64_status rc=status(pp96_cancel(r));
 if(rc==PO64_CANCELLED){s->reader=0;s->busy=false;}
 return rc;
}

enum po64_status po98_begin(struct po64_service *s,uint64_t principal,uint64_t token,uint64_t bytes,struct pp98_writer *r){
 if(!s||!principal||!token||!r)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,r,sizeof *r)||r->active||r->busy)return PO64_INVALID;
 struct po64_handle *h=find(s,principal,token);
 if(!s->writable||!h||!(h->rights&PO64_WRITE))return PO64_DENIED;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct po64_handle copy=*h;
 rc=status(pp130_begin_fenced(r,s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->previous,
   s->run_cap,s->pair.sequence,hold(s),&copy.key,copy.id,copy.revision,bytes));
 if(rc!=PO64_OK){clear(s);return rc;}
 s->writer=r;s->busy=true;return PO64_OK;
}
static enum po64_status end98(struct po64_service *s,enum po64_status rc){
 s->writer=0;s->busy=false;
 if(rc==PO64_CANCELLED){
  enum po64_status check=live(s);return check==PO64_OK?rc:check;
 }
 if(rc!=PO64_OK)clear(s);
 return rc;
}
enum po64_status po98_step(struct po64_service *s,struct pp98_writer *r,pp64_source source,void *ctx,bool *done){
 if(!s||!r||!done)return PO64_INVALID;
 if(!s->active||!s->busy||s->writer!=r)return PO64_DENIED;
 if(r->busy)return PO64_BUSY;
 if(!span(s,done,sizeof *done)||!sep(done,sizeof *done,r,sizeof *r))return PO64_INVALID;
 enum po64_status rc=status(pp98_step(r,source,ctx,done));
 return r->active?rc:end98(s,rc);
}
enum po64_status po98_commit(struct po64_service *s,struct pp98_writer *r){
 if(!s||!r)return PO64_INVALID;
 if(!s->active||!s->busy||s->writer!=r)return PO64_DENIED;
 if(r->busy)return PO64_BUSY;
 if(r->offset!=r->file.bytes)return PO64_INVALID;
 struct pp64_pair next;
 enum po64_status rc=status(pp98_commit(r,&next));
 if(r->active)return rc;
 if(rc==PO64_OK){s->pair=next;forget(s);}
 return end98(s,rc);
}
enum po64_status po98_cancel(struct po64_service *s,struct pp98_writer *r){
 if(!s||!r)return PO64_INVALID;
 if(!s->active||!s->busy||s->writer!=r)return PO64_DENIED;
 if(r->busy)return PO64_BUSY;
 enum po64_status rc=status(pp98_cancel(r));
 return r->active?rc:end98(s,rc);
}

enum po64_status po64_write(struct po64_service *s,uint64_t principal,uint64_t token,uint64_t bytes,pp64_source source,void *ctx){
 if(!s||!principal||!token||(bytes&&!source))return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 struct po64_handle *h=find(s,principal,token);
 if(!s->writable||!h||!(h->rights&PO64_WRITE))return PO64_DENIED;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct po64_handle copy=*h;struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp130_put_fenced(s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->previous,s->run_cap,
  s->pair.sequence,hold(s),&copy.key,copy.id,copy.revision,bytes,source,ctx,&next);
 s->busy=false;
 if(pr==PP64_OK){
  s->pair=next;forget(s);return PO64_OK;
 }
 if(pr==PP64_CANCELLED){
  rc=live(s);return rc==PO64_OK?PO64_CANCELLED:rc;
 }
 /* Any other failure after staging began must not expose stale handles.
  * In particular an uncertain publication is never silently retried. */
 clear(s);return status(pr);
}

enum po64_status po64_snapshot(struct po64_service *s,struct po64_snapshot *out){
 if(!s)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,out,sizeof *out))return PO64_INVALID;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 *out=(struct po64_snapshot){s->mount_id,s->pair.sequence};
 return PO64_OK;
}
enum po64_status po132_read_record(struct po64_service *s,struct po64_snapshot snap,const struct po64_row *row,pp64_sink sink,void *ctx){
 if(!s||!row||!sink)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(s->namespace_root||s->namespace_account||s->namespace_session)return PO64_DENIED;
 if(!span(s,row,sizeof *row)||row->entry.kind!=SD64_FILE||row->entry.target<=1||!row->revision||!sd64_key_valid(&row->entry.key))return PO64_INVALID;
 if(!po64_snapshot_available(s,snap)||!mode(s->block,&s->layout,s->writable))return PO64_STALE;
 struct po64_row expected=*row;
 s->busy=true;
 enum po64_status rc=status(pp132_get_exact(s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->run_cap,
  &s->pair,&expected.entry.key,expected.entry.target,expected.revision,sink,ctx));
 /* Account material may be present in shared transfer scratch. */
 volatile uint8_t *p=s->work->transfer;for(size_t i=0;i<sizeof s->work->transfer;i++)p[i]=0;
 s->busy=false;
 if(rc!=PO64_OK&&rc!=PO64_CANCELLED)clear(s);
 return rc;
}
static enum po64_status row_read(struct po64_service *s,uint64_t index,struct sd64_record *out){
 enum dc64_status rc=dc64_entry_at(&s->work->pair.dir,index,&s->work->pair.dw,out);
 if(rc==DC64_OK)return PO64_OK;
 clear(s);return rc==DC64_IO?PO64_IO:PO64_CORRUPT;
}
bool po64_snapshot_available(const struct po64_service *s,struct po64_snapshot snap)
{
 if(!s||!s->active||s->mount_id!=snap.mount||s->pair.sequence!=snap.sequence)return false;
 const uint64_t tokens[]={s->layout.receipt,s->layout.dir,s->layout.inode,s->layout.data};
 for(unsigned i=0;i<4;++i){
  bool found=false;
  for(unsigned j=0;j<bs_grant_capacity(s->block);++j){
   const struct bs_grant *g=bs_grant_at(s->block,j);
   if(g->token!=tokens[i]||!g->token||g->owner!=s->layout.owner||!(g->rights&BS_READ)||g->device>=bs_device_capacity(s->block))continue;
   const struct bs_device *d=bs_device_at(s->block,g->device);
   found=d->generation&&g->generation==d->generation&&!d->recovery;
   break;
  }
  if(!found)return false;
 }
 return true;
}

static bool stage_prefix(const struct sd64_key *key){
 static const uint8_t prefix[]=".style-copy-";
 if(!key||key->length<12)return false;
 for(unsigned i=0;i<12;++i)if(key->name[i]!=prefix[i])return false;
 return true;
}
static bool stage_id(const struct sd64_key *key,uint64_t *id){
 if(!stage_prefix(key)||key->length!=28)return false;
 uint64_t n=0;
 for(unsigned i=12;i<28;++i){
  uint8_t c=key->name[i];
  unsigned d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:16;
  if(d>=16)return false;
  n=(n<<4)|d;
 }
 *id=n;return true;
}
bool po134_stage_name(const struct sd64_key *key){uint64_t id;return stage_id(key,&id);}
static bool stage_record(const struct sd64_record *e){
 uint64_t id=0;return e->kind==SD64_DIRECTORY&&stage_id(&e->key,&id)&&id>1&&id==e->target;
}
static enum po64_status children(struct po64_service *s,struct po64_snapshot snap,
 uint64_t parent,uint64_t first,struct po64_row *rows,size_t capacity,size_t *returned,bool visible,bool validated)
{
 if(!s||!parent||!snap.mount||!snap.sequence||!capacity||capacity>PO64_PAGE_MAX)return PO64_INVALID;
 if(s->busy!=validated)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 size_t bytes=capacity*sizeof *rows;
 if(!span(s,rows,bytes)||!span(s,returned,sizeof *returned)||!sep(rows,bytes,returned,sizeof *returned))return PO64_INVALID;
 if(snap.mount!=s->mount_id||snap.sequence!=s->pair.sequence)return PO64_STALE;
 enum po64_status rc=validated?PO64_OK:live(s);if(rc!=PO64_OK)return rc;
 if(!scope_parent(s,parent))return PO64_DENIED;
 uint64_t count=s->work->pair.dir.count;
 /* Mount verified sorted unique object inventory and every parent edge. */
 if(parent!=1){
  size_t lo=0,hi=(size_t)count;
  while(lo<hi){size_t m=lo+(hi-lo)/2;if(s->nodes[m].id<parent)lo=m+1;else hi=m;}
  if(lo==(size_t)count||s->nodes[lo].id!=parent||s->nodes[lo].kind!=SD64_DIRECTORY)return PO64_DENIED;
 }
 /* Directory keys sorted by parent then name: find the first child,
  * without scanning all earlier directories or narrowing 64-bit IDs. */
 uint64_t lo=0,hi=count;struct sd64_record e;
 while(lo<hi){
  uint64_t m=lo+(hi-lo)/2;
  rc=row_read(s,m,&e);if(rc!=PO64_OK)return rc;
  if(e.key.parent<parent)lo=m+1;else hi=m;
 }
 size_t n=0;
 if(first<count-lo){
  uint64_t index=lo+first;
  /* Only names in the contiguous reserved-prefix range can shift
   * ordinals. Binary search that range, then compensate exact hidden
   * rows before the requested offset. No scan of every skipped file. */
  if(visible&&first){
   struct sd64_key prefix={.parent=parent,.length=12,.name=".style-copy-"};
   uint64_t left=lo,right=index;
   while(left<right){
    uint64_t m=left+(right-left)/2;
    rc=row_read(s,m,&e);if(rc!=PO64_OK)return rc;
    if(sd64_compare(&e.key,&prefix)<0)left=m+1;else right=m;
   }
   for(uint64_t j=left;j<index;++j){
    rc=row_read(s,j,&e);if(rc!=PO64_OK)return rc;
    if(e.key.parent!=parent||!stage_prefix(&e.key))break;
    if(stage_record(&e)&&index<count)++index;
   }
  }
  while(n<capacity&&index<count){
   rc=row_read(s,index++,&e);if(rc!=PO64_OK)return rc;
   if(e.key.parent!=parent)break;
   if(visible&&stage_record(&e))continue;
   struct po64_row row={.entry=e};
   if(e.kind==SD64_FILE){
    struct sfs64_file f;
    enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,&s->work->pair.inode.root,e.target,&s->work->pair.iw,&f);
    if(ir!=IP64_OK){clear(s);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
    row.bytes=f.bytes;row.revision=f.revision;
   }
   rows[n++]=row;
  }
 }
 *returned=n;
 return PO64_OK;
}

enum po64_status po64_children(struct po64_service *s,struct po64_snapshot snap,
 uint64_t parent,uint64_t first,struct po64_row *rows,size_t capacity,size_t *returned){
 return children(s,snap,parent,first,rows,capacity,returned,false,false);
}
enum po64_status po134_visible_children(struct po64_service *s,struct po64_snapshot snap,
 uint64_t parent,uint64_t first,struct po64_row *rows,size_t capacity,size_t *returned){
 return children(s,snap,parent,first,rows,capacity,returned,true,false);
}
enum po64_status po134_visible_child(struct po64_service *s,struct po64_snapshot snap,uint64_t parent,uint64_t ordinal,struct po64_row *out){
 size_t count=0;enum po64_status rc=po134_visible_children(s,snap,parent,ordinal,out,1,&count);
 return rc==PO64_OK&&!count?PO64_END:rc;
}
enum po64_status po64_child_at(struct po64_service *s,struct po64_snapshot snap,uint64_t parent,uint64_t ordinal,struct po64_row *out){
 size_t count=0;
 enum po64_status rc=po64_children(s,snap,parent,ordinal,out,1,&count);
 return rc==PO64_OK&&!count?PO64_END:rc;
}

/* Follow only validated directory edges; a scoped root cannot be escaped. */
enum po64_status po132_directory_parent(struct po64_service *s,struct po64_snapshot snap,uint64_t id,uint64_t *out){
 if(!s||!out||!id||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active||!po64_snapshot_available(s,snap))return PO64_STALE;
 if(!span(s,out,sizeof *out))return PO64_INVALID;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 if(!scope_parent(s,id))return PO64_DENIED;
 if(id==1||id==s->namespace_root)return PO64_END;
 const struct dc64_node *n=node(s->nodes,(size_t)s->work->pair.dir.count,id);
 if(!n||n->kind!=SD64_DIRECTORY)return PO64_INVALID;
 if(!scope_parent(s,n->parent))return PO64_DENIED;
 *out=n->parent;return PO64_OK;
}

/* The ID graph is already validated and sorted by the selected pair. A
 * staged tree is deliberately invisible, including through an ID locator.
 * Check its exact reserved key before admitting each non-root edge. */
enum po64_status po132_directory_route(struct po64_service *s,struct po64_snapshot snap,uint64_t root,uint64_t current,uint64_t steps_up,struct po132_route *out){
 if(!s||!out||!root||!current||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active||!po64_snapshot_available(s,snap))return PO64_STALE;
 if(!span(s,out,sizeof *out))return PO64_INVALID;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 if(!scope_parent(s,root)||!scope_parent(s,current))return PO64_DENIED;
 const size_t count=(size_t)s->work->pair.dir.count;
 if(count>s->node_cap)return PO64_CORRUPT;
 struct po132_route result={0};uint64_t id=current,child=0;
 for(size_t depth=0;depth<=count;++depth){
  const struct dc64_node *n=id==1?0:node(s->nodes,count,id);
  if(id!=1&&(!n||n->kind!=SD64_DIRECTORY))return PO64_STALE;
  if(depth==steps_up){result.ancestor=id;result.child=child;}
  /* Leaf-to-root, fixed width encoding, including the root. */
  uint8_t chain[40];for(unsigned j=0;j<32;j++)chain[j]=result.proof[j];
  for(unsigned j=0;j<8;j++)chain[32+j]=(uint8_t)(id>>(8*j));
  styleos_sha256(chain,sizeof chain,result.proof);
  if(id==root){
   if(!result.ancestor)return PO64_INVALID;
   result.depth=(uint64_t)depth+1;*out=result;return PO64_OK;
  }
  if(!n||!n->parent)return PO64_DENIED;
  struct sd64_key staged={.parent=n->parent,.length=28,.name=".style-copy-"};
  static const char hex[]="0123456789abcdef";
  for(unsigned j=0;j<16;j++)staged.name[12+j]=(uint8_t)hex[(id>>(60-4*j))&15];
  struct dc64_state *d=&s->work->pair.dir;uint64_t target=0;uint8_t kind=0;
  enum sd64_status dr=sd64_lookup(s->block,s->layout.owner,s->layout.dir,&d->root,&staged,s->work->pair.dw.page,&target,&kind);
  if(dr==SD64_OK){if(target==id&&kind==SD64_DIRECTORY)return PO64_DENIED;}
  else if(dr!=SD64_MISSING){clear(s);return dr==SD64_IO?PO64_IO:PO64_CORRUPT;}
  child=id;id=n->parent;
 }
 return PO64_CORRUPT;
}

/* Exact key lookup for trusted callers, using the existing on-disk B-tree.
 * Do not weaken the full mounted-snapshot validation or permit access
 * outside a scoped Data subtree. Do not fetch unrelated file inodes. */
static enum po64_status lookup_validated(struct po64_service *s,const struct sd64_key *key,struct po64_row *out){
 if(!scope_parent(s,key->parent))return PO64_DENIED;
 uint64_t count=s->work->pair.dir.count;
 if(key->parent!=1){
  const struct dc64_node *n=node(s->nodes,(size_t)count,key->parent);
  if(!n||n->kind!=SD64_DIRECTORY)return PO64_DENIED;
 }
 if(!count)return PO64_END;
 struct dc64_state *d=&s->work->pair.dir;uint64_t id=0;uint8_t kind=0;
 enum sd64_status dr=sd64_lookup(s->block,s->layout.owner,s->layout.dir,&d->root,key,s->work->pair.dw.page,&id,&kind);
 if(dr==SD64_MISSING)return PO64_END;
 if(dr!=SD64_OK){clear(s);return dr==SD64_IO?PO64_IO:PO64_CORRUPT;}
 struct po64_row row={.entry={*key,id,kind}};
 if(stage_record(&row.entry))return PO64_END;
 if(kind==SD64_FILE){
  struct sfs64_file file;
  enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,&s->work->pair.inode.root,id,&s->work->pair.iw,&file);
  if(ir!=IP64_OK){clear(s);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
  row.bytes=file.bytes;row.revision=file.revision;
 }
 *out=row;return PO64_OK;
}
enum po64_status po159_lookup(struct po64_service *s,struct po64_snapshot snap,const struct sd64_key *key,struct po64_row *out){
 if(!s||!key||!out||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,key,sizeof *key)||!span(s,out,sizeof *out)||!sep(key,sizeof *key,out,sizeof *out)||!sd64_key_valid(key))return PO64_INVALID;
 if(snap.mount!=s->mount_id||snap.sequence!=s->pair.sequence)return PO64_STALE;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 return lookup_validated(s,key,out);
}
enum po64_status po132_lookup_path(struct po64_service *s,struct po64_snapshot snap,const struct sd64_key *parts,size_t count,struct po64_row *out){
 if(!s||!parts||!out||!count||count>SIZE_MAX/sizeof *parts||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(s->namespace_root||s->namespace_account||s->namespace_session)return PO64_DENIED;
 if(count>s->node_cap)return PO64_INVALID;
 if(!span(s,parts,count*sizeof *parts)||!span(s,out,sizeof *out)||!sep(parts,count*sizeof *parts,out,sizeof *out))return PO64_INVALID;
 for(size_t i=0;i<count;i++){
  struct sd64_key k=parts[i];if(i){if(k.parent)return PO64_INVALID;k.parent=1;}
  if(!sd64_key_valid(&k))return PO64_INVALID;
 }
 if(!po64_snapshot_available(s,snap))return PO64_STALE;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct po64_row row={0};
 for(size_t i=0;i<count;i++){
  struct sd64_key k=parts[i];if(i)k.parent=row.entry.target;
  rc=lookup_validated(s,&k,&row);
  if(rc!=PO64_OK)return rc==PO64_END&&i+1<count?PO64_CORRUPT:rc;
  if(i+1<count&&row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 }
 *out=row;return PO64_OK;
}
struct po132_view {struct po64_service *fs;struct po64_snapshot snap;enum po64_status fault;};
static enum po64_status view_check(struct po132_view *v){
 if(!v||!v->fs)return PO64_INVALID;
 if(v->fault!=PO64_OK)return v->fault;
 struct po64_service *s=v->fs;
 if(!s->busy||s->namespace_root||s->namespace_account||s->namespace_session||
    !po64_snapshot_available(s,v->snap)||!mode(s->block,&s->layout,s->writable))return PO64_STALE;
 return PO64_OK;
}
static enum po64_status view_result(struct po132_view *v,enum po64_status rc){
 if(rc!=PO64_OK&&rc!=PO64_END&&rc!=PO64_CANCELLED)v->fault=rc;
 return rc;
}
enum po64_status po132_read_view(struct po64_service *s,struct po64_snapshot snap,po132_visit visit,void *ctx){
 if(!s||!visit)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(s->namespace_root||s->namespace_account||s->namespace_session)return PO64_DENIED;
 if(s->reader||s->writer||s->copy)return PO64_BUSY;
 if(!po64_snapshot_available(s,snap))return PO64_STALE;
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct po132_view v={s,snap,PO64_OK};s->busy=true;
 rc=visit(&v,ctx);
 enum po64_status checked=view_check(&v);v.fs=0;s->busy=false;
 if(checked!=PO64_OK){clear(s);return checked;}
 /* Even on early cancellation, validate the original committed pair. */
 checked=live(s);return checked==PO64_OK?rc:checked;
}
enum po64_status po132_view_lookup(struct po132_view *v,const struct sd64_key *key,struct po64_row *out){
 enum po64_status rc=view_check(v);if(rc!=PO64_OK)return rc;
 struct po64_service *s=v->fs;
 if(!span(s,key,sizeof *key)||!span(s,out,sizeof *out)||!sep(key,sizeof *key,out,sizeof *out)||!sd64_key_valid(key))return view_result(v,PO64_INVALID);
 return view_result(v,lookup_validated(s,key,out));
}
enum po64_status po132_view_children(struct po132_view *v,uint64_t parent,uint64_t first,struct po64_row *rows,size_t cap,size_t *n){
 enum po64_status rc=view_check(v);if(rc!=PO64_OK)return rc;
 return view_result(v,children(v->fs,v->snap,parent,first,rows,cap,n,false,true));
}
enum po64_status po132_view_record(struct po132_view *v,const struct po64_row *row,pp64_sink sink,void *ctx){
 enum po64_status rc=view_check(v);if(rc!=PO64_OK)return rc;
 struct po64_service *s=v->fs;
 if(!sink||!span(s,row,sizeof *row)||row->entry.kind!=SD64_FILE||row->entry.target<=1||!row->revision||!sd64_key_valid(&row->entry.key))return view_result(v,PO64_INVALID);
 struct po64_row expected=*row;
 rc=status(pp132_read_mounted(s->block,&s->layout,s->work,&s->pair,&expected.entry.key,expected.entry.target,expected.revision,sink,ctx));
 volatile uint8_t *p=s->work->transfer;for(size_t i=0;i<sizeof s->work->transfer;i++)p[i]=0;
 return view_result(v,rc);
}
/* Namespace calls are trusted supervisor requests, never token operations. */
static enum po64_status edit_ready(struct po64_service *s,struct po64_snapshot snap){
 if(!s||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!s->writable)return PO64_DENIED;
 if(snap.mount!=s->mount_id||snap.sequence!=s->pair.sequence)return PO64_STALE;
 return live(s);
}
/* ID zero requests automatic allocation only on explicitly formatted
 * ID-managed volumes. Legacy callers retain the old explicit contract. */
static enum po64_status edit_id(struct po64_service *s,uint64_t *id){
 if(s->pair.id_floor){
  if(s->pair.id_floor==UINT64_MAX)return PO64_FULL;
  uint64_t next=s->pair.id_floor+1;
  if(*id&&*id!=next)return PO64_DENIED;
  *id=next;
 }
 return *id>1?PO64_OK:PO64_INVALID;
}
static bool edit_parent(struct po64_service *s,uint64_t parent){
 if(!scope_parent(s,parent))return false;
 if(parent==1)return true;
 for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)
  if(s->nodes[i].id==parent)return s->nodes[i].kind==SD64_DIRECTORY;
 return false;
}
static enum po64_status edit_lookup(struct po64_service *s,const struct sd64_key *key,
 uint64_t *id,uint8_t *kind){
 struct dc64_state *d=&s->work->pair.dir;
 if(!d->count)return PO64_END;
 enum sd64_status r=sd64_lookup(s->block,s->layout.owner,s->layout.dir,&d->root,key,
  s->work->pair.dw.page,id,kind);
 if(r==SD64_OK)return PO64_OK;
 if(r==SD64_MISSING)return PO64_END;
 clear(s);return r==SD64_IO?PO64_IO:PO64_CORRUPT;
}
static enum po64_status edit_finish(struct po64_service *s,enum pp64_status pr,
 const struct pp64_pair *next){
 s->busy=false;
 if(pr==PP64_OK){s->pair=*next;forget(s);return PO64_OK;}
 /* Staging may have changed an unpublished root. Fail closed, requiring
  * supervisor recovery rather than retaining tokens or silently retrying. */
 clear(s);return status(pr);
}
enum po64_status po64_create_empty(struct po64_service *s,struct po64_snapshot snap,
 const struct sd64_key *key,uint64_t id){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,key,sizeof *key)||!sd64_key_valid(key))return PO64_INVALID;
 rc=edit_id(s,&id);if(rc!=PO64_OK)return rc;
 if(!edit_parent(s,key->parent))return PO64_DENIED;
 for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)
  if(s->nodes[i].id==id)return PO64_DENIED;
 uint64_t found=0;uint8_t kind=0;
 rc=edit_lookup(s,key,&found,&kind);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct sd64_key copy=*key;struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp130_put_fenced(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->previous,s->run_cap,snap.sequence,hold(s),&copy,id,0,0,0,0,&next);
 return edit_finish(s,pr,&next);
}
static enum po64_status create_file(struct po64_service *s,struct po64_snapshot snap,
 const struct sd64_key *key,uint64_t bytes,pp64_source source,void *ctx,struct po64_row *out,struct sfs64_inventory fence){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,key,sizeof *key)||!span(s,out,sizeof *out)||!sd64_key_valid(key)||
    (bytes&&!source)||(!bytes&&source)||!s->pair.id_floor)return PO64_INVALID;
 uint64_t id=0;
 rc=edit_id(s,&id);if(rc!=PO64_OK)return rc;
 if(!edit_parent(s,key->parent))return PO64_DENIED;
 if(s->work->pair.dir.count>=s->node_cap)return PO64_FULL;
 for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)
  if(s->nodes[i].id==id)return PO64_DENIED;
 uint64_t found=0;uint8_t kind=0;
 rc=edit_lookup(s,key,&found,&kind);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct sd64_key copy=*key;struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp130_put_fenced(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->previous,s->run_cap,snap.sequence,fence,&copy,id,0,bytes,source,ctx,&next);
 rc=edit_finish(s,pr,&next);
 if(rc==PO64_OK)*out=(struct po64_row){.entry={copy,id,SD64_FILE},.bytes=bytes,.revision=1};
 return rc;
}
enum po64_status po64_create_file(struct po64_service *s,struct po64_snapshot snap,
 const struct sd64_key *key,uint64_t bytes,pp64_source source,void *ctx,struct po64_row *out){
 return create_file(s,snap,key,bytes,source,ctx,out,s?hold(s):(struct sfs64_inventory){0});
}
static bool transient_layout(const struct pp64_layout *a,const struct pp64_layout *b){
 return a->owner==b->owner&&a->receipt==b->receipt&&a->dir==b->dir&&a->inode==b->inode&&a->data==b->data&&
  a->dir_sectors==b->dir_sectors&&a->inode_sectors==b->inode_sectors&&a->data_sectors==b->data_sectors&&a->data_start==b->data_start;
}
static enum po64_status transient_plan(struct po64_service *s,struct po64_snapshot snap,uint64_t bytes,size_t *count){
 if(!bytes)return PO64_INVALID;
 if(s->hold_count||s->reader||s->writer||s->copy||s->block->busy)return PO64_BUSY;
 for(unsigned i=0;i<po64_handle_capacity(s);i++)if(po64_handle_at(s,i)->token)return PO64_BUSY;
 struct sfs64_space space;
 enum po64_status rc=po116_space(s,snap,0,&space);if(rc!=PO64_OK)return rc;
 /* Both the temporary stream and final file must fit without overlapping. */
 if(sfs64_sectors(bytes)>space.free_sectors/2)return PO64_FULL;
 enum pp64_status pr=pp64_plan(s->block,&s->layout,&s->work->pair,s->nodes,s->node_cap,s->runs,s->previous,s->run_cap,
  snap.sequence,bytes,s->work->plan,PP64_FILE_RUNS,count);
 if(pr!=PP64_OK){if(pr==PP64_IO||pr==PP64_CORRUPT||pr==PP64_UNCERTAIN)clear(s);return status(pr);}
 return *count?PO64_OK:PO64_CORRUPT;
}
enum po64_status po133_plan_transient(struct po64_service *s,struct po64_snapshot snap,
 uint64_t bytes,struct po133_transient_stage *out){
 enum po64_status rc=edit_ready(s,snap);if(rc!=PO64_OK)return rc;
 if(!span(s,out,sizeof *out))return PO64_INVALID;
 size_t count=0;rc=transient_plan(s,snap,bytes,&count);if(rc!=PO64_OK)return rc;
 out->block=s->block;out->layout=s->layout;out->sequence=snap.sequence;out->bytes=bytes;out->count=count;
 for(size_t i=0;i<PP64_FILE_RUNS;i++)out->runs[i]=i<count?s->work->plan[i]:(struct sfs64_run){0};
 return PO64_OK;
}
enum po64_status po133_create_file_staged(struct po64_service *s,struct po64_snapshot snap,
 const struct sd64_key *key,const struct po133_transient_stage *stage,pp64_source source,void *ctx,struct po64_row *out){
 enum po64_status rc=edit_ready(s,snap);if(rc!=PO64_OK)return rc;
 if(!span(s,stage,sizeof *stage)||!stage->count||stage->count>PP64_FILE_RUNS||!stage->bytes||!source)return PO64_INVALID;
 if(stage->block!=s->block||stage->sequence!=snap.sequence||!transient_layout(&stage->layout,&s->layout))return PO64_STALE;
 size_t count=0;rc=transient_plan(s,snap,stage->bytes,&count);if(rc!=PO64_OK)return rc;
 if(count!=stage->count)return PO64_STALE;
 for(size_t i=0;i<count;i++)if(s->work->plan[i].first!=stage->runs[i].first||s->work->plan[i].sectors!=stage->runs[i].sectors)return PO64_STALE;
 return create_file(s,snap,key,stage->bytes,source,ctx,out,(struct sfs64_inventory){stage->runs,stage->count});
}
enum po64_status po64_change_file(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,old,sizeof *old)||old->entry.kind!=SD64_FILE||old->entry.target<=1||
    !old->revision||!sd64_key_valid(&old->entry.key)||
    (dest&&(!span(s,dest,sizeof *dest)||!sd64_key_valid(dest))))return PO64_INVALID;
 if(!scope_parent(s,old->entry.key.parent))return PO64_DENIED;
 uint64_t id=0;uint8_t kind=0;
 rc=edit_lookup(s,&old->entry.key,&id,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(id!=old->entry.target||kind!=SD64_FILE)return PO64_STALE;
 struct sfs64_file file;
 enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,
  &s->work->pair.inode.root,id,&s->work->pair.iw,&file);
 if(ir!=IP64_OK){clear(s);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
 if(file.revision!=old->revision||file.bytes!=old->bytes)return PO64_STALE;
 struct dc64_edit e={.op=dest?DC64_RENAME:DC64_REMOVE,.entry=old->entry};
 if(dest){
  if(!edit_parent(s,dest->parent))return PO64_DENIED;
  rc=edit_lookup(s,dest,&id,&kind);
  if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
  e.destination=*dest;
 }
 struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp64_edit(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->run_cap,snap.sequence,&e,old->revision,&next);
 return edit_finish(s,pr,&next);
}

enum po64_status po64_mkdir(struct po64_service *s,struct po64_snapshot snap,
 const struct sd64_key *key,uint64_t id){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,key,sizeof *key)||!sd64_key_valid(key))return PO64_INVALID;
 rc=edit_id(s,&id);if(rc!=PO64_OK)return rc;
 if(!edit_parent(s,key->parent))return PO64_DENIED;
 for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)
  if(s->nodes[i].id==id)return PO64_DENIED;
 if(s->work->pair.dir.count>=s->node_cap)return PO64_FULL;
 uint64_t found=0;uint8_t kind=0;
 rc=edit_lookup(s,key,&found,&kind);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct dc64_edit e={.op=DC64_CREATE,.entry={*key,id,SD64_DIRECTORY}};
 struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp64_edit(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->run_cap,snap.sequence,&e,0,&next);
 return edit_finish(s,pr,&next);
}
/* The selected graph is already validated and sorted. Check ancestry
 * before staging, including empty-directory removal. Lower layers repeat
 * full graph validation including the depth of all moved descendants. */
static bool directory_cycle(struct po64_service *s,uint64_t parent,uint64_t id){
 const size_t count=(size_t)s->work->pair.dir.count;
 if(count>s->node_cap)return true;
 for(size_t depth=0;depth<=count;depth++){
  if(parent==id)return true;
  if(parent==1)return false;
  const struct dc64_node *n=node(s->nodes,count,parent);
  if(!n||n->kind!=SD64_DIRECTORY)return true;
  parent=n->parent;
 }
 return true;
}
enum po64_status po64_change_directory(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,old,sizeof *old)||old->entry.kind!=SD64_DIRECTORY||
    old->entry.target<=1||old->revision||old->bytes||!sd64_key_valid(&old->entry.key)||
    (dest&&(!span(s,dest,sizeof *dest)||!sd64_key_valid(dest))))return PO64_INVALID;
 if(!scope_parent(s,old->entry.key.parent))return PO64_DENIED;
 uint64_t id=0;uint8_t kind=0;
 rc=edit_lookup(s,&old->entry.key,&id,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(id!=old->entry.target||kind!=SD64_DIRECTORY)return PO64_STALE;
 struct dc64_edit e={.op=dest?DC64_RENAME:DC64_REMOVE,.entry=old->entry};
 if(dest){
  if(!edit_parent(s,dest->parent)||directory_cycle(s,dest->parent,id))return PO64_DENIED;
  rc=edit_lookup(s,dest,&id,&kind);
  if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
  e.destination=*dest;
 }else{
  for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)
   if(s->nodes[i].parent==id)return PO64_DENIED;
 }
 struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp64_edit(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->run_cap,snap.sequence,&e,0,&next);
 return edit_finish(s,pr,&next);
}

enum po64_status po133_swap_state(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *live_row,const struct po64_row *stage_row){
 enum po64_status rc=edit_ready(s,snap);if(rc!=PO64_OK)return rc;
 if(s->namespace_root)return PO64_DENIED;
 if(!span(s,live_row,sizeof *live_row)||!span(s,stage_row,sizeof *stage_row)||
    !sep(live_row,sizeof *live_row,stage_row,sizeof *stage_row))return PO64_INVALID;
 if(live_row->entry.kind!=SD64_DIRECTORY||stage_row->entry.kind!=SD64_DIRECTORY||
    live_row->bytes||live_row->revision||stage_row->bytes||stage_row->revision||
    live_row->entry.target<=1||stage_row->entry.target<=1||
    !sd64_key_valid(&live_row->entry.key)||!sd64_key_valid(&stage_row->entry.key)||
    stage_prefix(&live_row->entry.key)||!stage_record(&stage_row->entry)||
    stage_row->entry.key.parent!=live_row->entry.target)return PO64_INVALID;
 const struct po64_row *roots[]={live_row,stage_row};struct sd64_record rows[4];
 for(unsigned i=0;i<2;i++){
  uint64_t id=0;uint8_t kind=0;rc=edit_lookup(s,&roots[i]->entry.key,&id,&kind);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(id!=roots[i]->entry.target||kind!=SD64_DIRECTORY)return PO64_STALE;
  for(unsigned j=0;j<2;j++){
   struct sd64_key k={.parent=id};const char *name=j?"data":"settings";
   while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];k.length++;}
   uint64_t child=0;uint8_t type=0;rc=edit_lookup(s,&k,&child,&type);
   if(rc!=PO64_OK)return rc==PO64_END?PO64_DENIED:rc;
   if(type!=SD64_DIRECTORY)return PO64_DENIED;
   rows[i*2+j]=(struct sd64_record){k,child,type};
  }
 }
 struct pp64_pair next;s->busy=true;
 enum pp64_status pr=pp133_swap_state(s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->run_cap,snap.sequence,rows,&next);
 return edit_finish(s,pr,&next);
}

enum po64_status po162_remove_tree(struct po64_service *s,struct po64_snapshot snap,const struct po64_row *old){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,old,sizeof *old)||old->entry.kind!=SD64_DIRECTORY||old->entry.target<=1||
    old->revision||old->bytes||!sd64_key_valid(&old->entry.key))return PO64_INVALID;
 if(!scope_parent(s,old->entry.key.parent))return PO64_DENIED;
 uint64_t id=0;uint8_t kind=0;
 rc=edit_lookup(s,&old->entry.key,&id,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(id!=old->entry.target||kind!=SD64_DIRECTORY)return PO64_STALE;
 struct sd64_record entry=old->entry;struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp162_remove_tree(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->run_cap,snap.sequence,&entry,&next);
 return edit_finish(s,pr,&next);
}

/* A confirmed replacement may only target an existing regular file in
 * the exact selected snapshot. Never unlink first or replace a directory. */
static enum po64_status copy_destination(struct po64_service *s,const struct sd64_key *dest,
 uint64_t source_id,uint64_t *id,uint64_t *revision,bool replace){
 if(!edit_parent(s,dest->parent))return PO64_DENIED;
 uint64_t found=0;uint8_t kind=0;
 enum po64_status rc=edit_lookup(s,dest,&found,&kind);
 if(!replace){
  if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
  rc=edit_id(s,id);if(rc!=PO64_OK)return rc;
  if(s->work->pair.dir.count>=s->node_cap)return PO64_FULL;
  for(size_t i=0;i<(size_t)s->work->pair.dir.count;i++)if(s->nodes[i].id==*id)return PO64_DENIED;
  *revision=0;return PO64_OK;
 }
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(kind!=SD64_FILE||found==source_id)return PO64_DENIED;
 struct sfs64_file target;
 enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,
  &s->work->pair.inode.root,found,&s->work->pair.iw,&target);
 if(ir!=IP64_OK){clear(s);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
 if(!target.revision||target.revision==UINT64_MAX)return PO64_FULL;
 *id=found;*revision=target.revision;return PO64_OK;
}
static enum po64_status copy_admit(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,uint64_t *new_id,uint64_t *target_rev,bool replace){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,old,sizeof *old)||!span(s,dest,sizeof *dest)||
    old->entry.kind!=SD64_FILE||old->entry.target<=1||!old->revision||
    !sd64_key_valid(&old->entry.key)||!sd64_key_valid(dest))return PO64_INVALID;
 if(!edit_parent(s,dest->parent))return PO64_DENIED;
 if(!scope_parent(s,old->entry.key.parent))return PO64_DENIED;
 uint64_t id=0;uint8_t kind=0;
 rc=edit_lookup(s,&old->entry.key,&id,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(id!=old->entry.target||kind!=SD64_FILE)return PO64_STALE;
 struct sfs64_file file;
 enum ip64_status ir=ip64_stat(s->block,s->layout.owner,s->layout.inode,
  &s->work->pair.inode.root,id,&s->work->pair.iw,&file);
 if(ir!=IP64_OK){clear(s);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
 if(file.revision!=old->revision||file.bytes!=old->bytes)return PO64_STALE;
 return copy_destination(s,dest,old->entry.target,new_id,target_rev,replace);
}
enum po64_status po64_copy_file(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,uint64_t new_id){
 uint64_t target_rev=0;
 enum po64_status rc=copy_admit(s,snap,old,dest,&new_id,&target_rev,false);if(rc!=PO64_OK)return rc;
 struct sd64_key src=old->entry.key,dst=*dest;struct pp64_pair next;
 s->busy=true;
 enum pp64_status pr=pp130_copy_fenced(s->block,&s->layout,s->work,s->nodes,s->node_cap,
  s->runs,s->previous,s->run_cap,snap.sequence,hold(s),&src,old->entry.target,old->revision,old->bytes,&dst,new_id,&next);
 return edit_finish(s,pr,&next);
}

static enum po64_status file_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct pp131_copy *c,bool replace){
 if(!s||!c)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,c,sizeof *c)||!sep(c,sizeof *c,old,sizeof *old)||!sep(c,sizeof *c,dest,sizeof *dest)||
    c->writer.active||c->writer.busy)return PO64_INVALID;
 if(!s->pair.id_floor)return PO64_DENIED;
 uint64_t id=0,target_rev=0;
 enum po64_status rc=copy_admit(s,snap,old,dest,&id,&target_rev,replace);
 if(rc!=PO64_OK)return rc;
 struct sd64_key src=old->entry.key,dst=*dest;
 s->busy=true;
 rc=status(replace?pp131_replace_begin_fenced(c,s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->previous,
    s->run_cap,snap.sequence,hold(s),&src,old->entry.target,old->revision,old->bytes,&dst,id,target_rev):
    pp131_copy_begin_fenced(c,s->block,&s->layout,s->work,s->nodes,s->node_cap,s->runs,s->previous,
    s->run_cap,snap.sequence,hold(s),&src,old->entry.target,old->revision,old->bytes,&dst,id));
 if(rc!=PO64_OK){s->busy=false;clear(s);return rc;}
 s->copy=c;return PO64_OK;
}
enum po64_status po131_file_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct pp131_copy *c){
 return file_begin(s,snap,old,dest,c,false);
}
enum po64_status po131_file_replace_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct pp131_copy *c){
 return file_begin(s,snap,old,dest,c,true);
}
static enum po64_status copy_end(struct po64_service *s,enum po64_status rc){
 s->copy=0;s->busy=false;
 if(rc==PO64_CANCELLED){
  enum po64_status check=live(s);return check==PO64_OK?rc:check;
 }
 if(rc!=PO64_OK)clear(s);
 return rc;
}
static bool copy_owned(const struct po64_service *s,const struct pp131_copy *c){
 return s&&c&&s->active&&s->busy&&s->copy==c&&c->writer.active&&!c->cross;
}
enum po64_status po131_file_step(struct po64_service *s,struct pp131_copy *c,bool *done){
 if(!s||!c||!done)return PO64_INVALID;
 if(!copy_owned(s,c))return PO64_DENIED;
 if(c->writer.busy)return PO64_BUSY;
 if(!span(s,done,sizeof *done)||!sep(c,sizeof *c,done,sizeof *done))return PO64_INVALID;
 if(!po64_snapshot_available(s,(struct po64_snapshot){s->mount_id,s->pair.sequence})){
  (void)pp131_copy_cancel(c);return copy_end(s,PO64_STALE);
 }
 enum po64_status rc=status(pp131_copy_step(c,done));
 return c->writer.active?rc:copy_end(s,rc);
}
enum po64_status po131_file_commit(struct po64_service *s,struct pp131_copy *c){
 if(!s||!c)return PO64_INVALID;
 if(!copy_owned(s,c))return PO64_DENIED;
 if(c->writer.busy)return PO64_BUSY;
 if(c->writer.offset!=c->writer.file.bytes)return PO64_INVALID;
 if(!po64_snapshot_available(s,(struct po64_snapshot){s->mount_id,s->pair.sequence})){
  (void)pp131_copy_cancel(c);return copy_end(s,PO64_STALE);
 }
 struct pp64_pair next;
 enum po64_status rc=status(pp131_copy_commit(c,&next));
 if(c->writer.active)return rc;
 if(rc==PO64_OK){s->pair=next;forget(s);}
 return copy_end(s,rc);
}
enum po64_status po131_file_cancel(struct po64_service *s,struct pp131_copy *c){
 if(!s||!c)return PO64_INVALID;
 if(!copy_owned(s,c))return PO64_DENIED;
 if(c->writer.busy)return PO64_BUSY;
 enum po64_status rc=status(pp131_copy_cancel(c));
 return c->writer.active?rc:copy_end(s,rc);
}

static bool cross_independent(struct po64_service *a,struct po64_service *b){
 const void *x[]={a,a->work,a->nodes,a->runs,a->previous};
 const void *y[]={b,b->work,b->nodes,b->runs,b->previous};
 size_t nx[]={sizeof *a,sizeof *a->work,a->node_cap*sizeof *a->nodes,a->run_cap*sizeof *a->runs,a->run_cap*sizeof *a->previous};
 size_t ny[]={sizeof *b,sizeof *b->work,b->node_cap*sizeof *b->nodes,b->run_cap*sizeof *b->runs,b->run_cap*sizeof *b->previous};
 for(unsigned i=0;i<(a->writable?5u:4u);++i)
  for(unsigned j=0;j<(b->writable?5u:4u);++j)if(!sep(x[i],nx[i],y[j],ny[j]))return false;
 return true;
}
static enum po64_status cross_begin(struct po131_cross *j,struct po64_service *a,struct po64_snapshot from,
 const struct po64_row *row,struct po64_service *b,struct po64_snapshot to,const struct sd64_key *dest,bool replace){
 if(!j||!a||!b||a==b||j->active||j->file.writer.active)return PO64_INVALID;
 if(a->busy||b->busy)return PO64_BUSY;
 if(!a->active||!b->active)return PO64_STALE;
 if(!span(a,j,sizeof *j)||!span(b,j,sizeof *j)||!span(a,row,sizeof *row)||!span(b,row,sizeof *row)||
    !span(a,dest,sizeof *dest)||!span(b,dest,sizeof *dest)||!sep(j,sizeof *j,row,sizeof *row)||
    !sep(j,sizeof *j,dest,sizeof *dest)||!cross_independent(a,b)||
    row->entry.kind!=SD64_FILE||row->entry.target<=1||!row->revision||
    !sd64_key_valid(&row->entry.key)||!sd64_key_valid(dest))return PO64_INVALID;
 if(!b->writable||!b->pair.id_floor)return PO64_DENIED;
 if(!po64_snapshot_available(a,from)||!po64_snapshot_available(b,to))return PO64_STALE;
 enum po64_status rc=live(a);if(rc!=PO64_OK)return rc;
 if(!scope_parent(a,row->entry.key.parent))return PO64_DENIED;
 uint64_t found=0;uint8_t kind=0;
 rc=edit_lookup(a,&row->entry.key,&found,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(found!=row->entry.target||kind!=SD64_FILE)return PO64_STALE;
 struct sfs64_file f;
 enum ip64_status ir=ip64_stat(a->block,a->layout.owner,a->layout.inode,
  &a->work->pair.inode.root,found,&a->work->pair.iw,&f);
 if(ir!=IP64_OK){clear(a);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
 if(f.revision!=row->revision||f.bytes!=row->bytes)return PO64_STALE;
 rc=edit_ready(b,to);if(rc!=PO64_OK)return rc;
 uint64_t id=0,target_rev=0;
 rc=copy_destination(b,dest,0,&id,&target_rev,replace);if(rc!=PO64_OK)return rc;
 /* Source metadata was authenticated by live(a), and the independent
  * workspace remains untouched while destination admission runs. Avoid
  * a page-sized reader on the bounded freestanding supervisor stack. */
 size_t map_bytes=0;
 ir=ip64_export(a->block,a->layout.owner,a->layout.inode,&a->work->pair.inode.root,
  row->entry.target,&a->work->source,&map_bytes);
 if(ir!=IP64_OK){clear(a);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
 a->busy=b->busy=true;
 enum pp64_status pr=replace?pp131_cross_replace_begin_fenced(&j->file,a->block,&a->layout,a->work->source.map,map_bytes,
  row->entry.target,row->revision,b->block,&b->layout,b->work,b->nodes,b->node_cap,
  b->runs,b->previous,b->run_cap,to.sequence,hold(b),dest,id,row->bytes,target_rev):
  pp131_cross_begin_fenced(&j->file,a->block,&a->layout,a->work->source.map,map_bytes,
  row->entry.target,row->revision,b->block,&b->layout,b->work,b->nodes,b->node_cap,
  b->runs,b->previous,b->run_cap,to.sequence,hold(b),dest,id,row->bytes);
 if(pr!=PP64_OK){a->busy=b->busy=false;clear(b);return status(pr);}
 j->source=a;j->destination=b;j->from=from;j->to=to;j->active=true;
 a->copy=b->copy=&j->file;return PO64_OK;
}
enum po64_status po131_cross_begin(struct po131_cross *j,struct po64_service *a,struct po64_snapshot from,
 const struct po64_row *row,struct po64_service *b,struct po64_snapshot to,const struct sd64_key *dest){
 return cross_begin(j,a,from,row,b,to,dest,false);
}
enum po64_status po131_cross_replace_begin(struct po131_cross *j,struct po64_service *a,struct po64_snapshot from,
 const struct po64_row *row,struct po64_service *b,struct po64_snapshot to,const struct sd64_key *dest){
 return cross_begin(j,a,from,row,b,to,dest,true);
}
static bool cross_owned(const struct po131_cross *j){
 if(!j||!j->active||!j->source||!j->destination)return false;
 const struct po64_service *a=j->source,*b=j->destination;
 return a!=b&&a->active&&b->active&&a->busy&&b->busy&&
  a->copy==&j->file&&b->copy==&j->file&&j->file.writer.active&&j->file.cross;
}
static bool cross_present(const struct po131_cross *j){
 return po64_snapshot_available(j->source,j->from)&&po64_snapshot_available(j->destination,j->to);
}
static enum po64_status cross_end(struct po131_cross *j,enum po64_status rc){
 struct po64_service *a=j->source,*b=j->destination;
 if(j->file.writer.active){(void)pp131_copy_cancel(&j->file);if(j->file.writer.active)return PO64_BUSY;}
 a->busy=b->busy=false;a->copy=b->copy=0;
 /* On cancellation/media loss keep the surviving independent volume.
  * Never touch the disconnected backend; uncertain writes require reopen. */
 if(!po64_snapshot_available(a,j->from)||rc==PO64_CORRUPT||rc==PO64_IO)clear(a);
 if(rc!=PO64_OK){
  if(!po64_snapshot_available(b,j->to)||rc==PO64_UNCERTAIN)clear(b);
  else{
   enum po64_status check=live(b);
   if(check!=PO64_OK&&rc==PO64_CANCELLED)rc=check;
  }
 }
 j->active=false;j->source=j->destination=0;
 return rc;
}
enum po64_status po131_cross_step(struct po131_cross *j,bool *done){
 if(!j||!done)return PO64_INVALID;
 if(!cross_owned(j))return PO64_DENIED;
 if(j->file.writer.busy)return PO64_BUSY;
 if(!span(j->source,done,sizeof *done)||!span(j->destination,done,sizeof *done)||
    !sep(j,sizeof *j,done,sizeof *done))return PO64_INVALID;
 if(!cross_present(j))return cross_end(j,PO64_STALE);
 enum po64_status rc=status(pp131_copy_step(&j->file,done));
 return rc==PO64_OK?rc:cross_end(j,rc);
}
enum po64_status po131_cross_commit(struct po131_cross *j){
 if(!cross_owned(j))return PO64_DENIED;
 if(j->file.writer.busy)return PO64_BUSY;
 if(j->file.writer.offset!=j->file.writer.file.bytes)return PO64_INVALID;
 if(!cross_present(j))return cross_end(j,PO64_STALE);
 struct pp64_pair next;
 enum po64_status rc=status(pp131_copy_commit(&j->file,&next));
 if(rc==PO64_OK){j->destination->pair=next;forget(j->destination);}
 return cross_end(j,rc);
}
enum po64_status po131_cross_cancel(struct po131_cross *j){
 if(!cross_owned(j))return PO64_DENIED;
 if(j->file.writer.busy)return PO64_BUSY;
 return cross_end(j,cross_present(j)?PO64_CANCELLED:PO64_STALE);
}

/* One bounded serialized operation. Preflight the validated graph before
 * any write; source and destination trees must be disjoint. A staging name
 * is deliberately visible as incomplete, never disguised as the final name. */
static enum po64_status tree_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct po131_tree *job,bool streamed,
 struct po64_service *a,struct po64_snapshot from){
 enum po64_status rc=edit_ready(s,snap);
 if(rc!=PO64_OK)return rc;
 if(!span(s,job,sizeof *job)||job->active||!sep(job,sizeof *job,old,sizeof *old)||
    !sep(job,sizeof *job,dest,sizeof *dest)||!span(s,old,sizeof *old)||!span(s,dest,sizeof *dest)||!s->pair.id_floor||
    old->entry.kind!=SD64_DIRECTORY||old->entry.target<=1||old->revision||old->bytes||
    !sd64_key_valid(&old->entry.key)||!sd64_key_valid(dest))return PO64_INVALID;
 if(!a)return PO64_INVALID;
 if(a!=s){
  if(a->busy)return PO64_BUSY;
  if(!a->active||!po64_snapshot_available(a,from))return PO64_STALE;
  if(!streamed||!cross_independent(a,s)||!span(a,job,sizeof *job)||
     !span(a,old,sizeof *old)||!span(a,dest,sizeof *dest))return PO64_INVALID;
  rc=live(a);if(rc!=PO64_OK)return rc;
 }
 if(!scope_parent(a,old->entry.key.parent)||!edit_parent(s,dest->parent)||
    (a==s&&directory_cycle(s,dest->parent,old->entry.target)))return PO64_DENIED;
 uint64_t id=0;uint8_t kind=0;
 rc=edit_lookup(a,&old->entry.key,&id,&kind);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(id!=old->entry.target||kind!=SD64_DIRECTORY)return PO64_STALE;
 rc=edit_lookup(s,dest,&id,&kind);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 const size_t count=(size_t)a->work->pair.dir.count,dest_count=(size_t)s->work->pair.dir.count;
 /* Do not clone a diagnostic staging subtree as ordinary content.
  * Refuse before any destination write if a source contains one.
  * The supervisor can inspect raw rows and recover it independently. */
 if(po134_stage_name(dest)||po134_stage_name(&old->entry.key))return PO64_DENIED;
 for(uint64_t i=0;i<count;++i){
  struct sd64_record e;
  rc=row_read(a,i,&e);if(rc!=PO64_OK)return rc;
  if(!stage_record(&e))continue;
  if(ancestor_distance(a,e.key.parent,old->entry.target,0))return PO64_DENIED;
 }
 unsigned total=1;uint64_t bytes=0,needed_sectors=0;
 if(!ancestor_distance(s,dest->parent,1,0))return PO64_CORRUPT;
 for(size_t i=0;i<count;++i){
  const struct dc64_node item=a->nodes[i];
  if(item.id==old->entry.target)continue;
  if(!ancestor_distance(a,item.parent,old->entry.target,0))continue;
  if(total==UINT32_MAX)return PO64_FULL;
  ++total;
  if(!streamed&&total>PO131_TREE_MAX)return PO64_FULL;
  if(item.kind==SD64_FILE){
   struct sfs64_file file;
   enum ip64_status ir=ip64_stat(a->block,a->layout.owner,a->layout.inode,
     &a->work->pair.inode.root,item.id,&a->work->pair.iw,&file);
   if(ir!=IP64_OK){clear(a);return ir==IP64_IO?PO64_IO:PO64_CORRUPT;}
   if(file.bytes>UINT64_MAX-bytes||(!streamed&&file.bytes>PO131_TREE_BYTES-bytes))return PO64_FULL;
   const uint64_t sectors=sfs64_sectors(file.bytes);
   if(sectors>UINT64_MAX-needed_sectors)return PO64_FULL;
   needed_sectors+=sectors;bytes+=file.bytes;
  }
 }
 if(dest_count>s->node_cap||total>s->node_cap-dest_count||total>UINT64_MAX-s->pair.id_floor||
    (uint64_t)total+1>UINT64_MAX-snap.sequence)return PO64_FULL;
 /* An exact current+retained+held inventory is a conservative lower
  * bound on available data sectors. Reject an obviously impossible tree
  * before creating a staging name. This is not a reservation or a proof
  * that all later per-file extent/metadata allocations will fit. */
 if(streamed&&needed_sectors){
  struct sfs64_space space;
  rc=po116_space(s,snap,0,&space);
  if(rc!=PO64_OK)return rc;
  if(needed_sectors>space.free_sectors)return PO64_FULL;
 }
 const uint64_t first=s->pair.id_floor+1;
 struct sd64_key stage={.parent=dest->parent,.length=30,.name=".style-copy-"};
 static const uint8_t hex[]="0123456789abcdef";
 /* 12 ASCII prefix + 16 hex digits = 28; no NUL inside the key. */
 stage.length=28;
 for(unsigned i=0;i<16;++i)stage.name[12+i]=hex[(first>>(60-4*i))&15u];
 /* If user explicitly asks for this very name, do not expose incomplete
  * output at requested destination. */
 if(stage.length==dest->length){
  unsigned i=0;while(i<stage.length&&stage.name[i]==dest->name[i])++i;
  if(i==stage.length)return PO64_DENIED;
 }
 rc=edit_lookup(s,&stage,&id,&kind);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 rc=po64_mkdir(s,snap,&stage,0);
 if(rc!=PO64_OK)return rc;
 snap.sequence=s->pair.sequence;
 *job=(struct po131_tree){.service=s,.source=a,.at=snap,.from=from,.stage=stage,.destination=*dest,
  .cursor={old->entry.target,first,0},.source_root=old->entry.target,
  .first=first,.bytes_total=bytes,.depth=1,.total=total,.done=1,.active=true,.streamed=streamed};
 return PO64_OK;
}
enum po64_status po131_tree_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct po131_tree *job){
 return tree_begin(s,snap,old,dest,job,false,s,snap);
}
enum po64_status po131_tree_stream_begin(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest,struct po131_tree *job){
 return tree_begin(s,snap,old,dest,job,true,s,snap);
}
void po131_tree_abandon(struct po131_tree *job){
 if(job)*job=(struct po131_tree){0};
}
static enum po64_status tree_failed(struct po131_tree *job){
 job->active=false;return PO64_UNCERTAIN;
}
/* A trusted cursor must remain inside both original/staging subtrees at
 * the exact same depth. Checked against the live graph before each step. */
static bool tree_cursor_valid(const struct po131_tree *job,const struct po64_service *a,const struct po64_service *b){
 if(!job->depth)return !job->cursor.source&&!job->cursor.target&&!job->cursor.ordinal;
 size_t from=0,to=0;
 return job->source_root>1&&job->first>1&&scope_parent(a,job->cursor.source)&&scope_parent(b,job->cursor.target)&&
  ancestor_distance(a,job->cursor.source,job->source_root,&from)&&
  ancestor_distance(b,job->cursor.target,job->first,&to)&&from==to&&from==job->depth-1;
}
/* Resume at the sibling after the exhausted directory. Both parent edges
 * and the copied name are recovered from the current authenticated graphs;
 * no depth-sized stack or application-supplied path. */
static bool tree_up(struct po131_tree *job,struct po64_service *a,struct po64_service *b){
 if(!job->depth)return false;
 if(job->depth==1){job->depth=0;job->cursor=(struct po131_walk){0};return true;}
 size_t ac=(size_t)a->work->pair.dir.count,bc=(size_t)b->work->pair.dir.count;
 const struct dc64_node *src=node(a->nodes,ac,job->cursor.source),*dst=node(b->nodes,bc,job->cursor.target);
 if(!src||!dst||src->kind!=SD64_DIRECTORY||dst->kind!=SD64_DIRECTORY)return false;
 uint64_t sp=src->parent,tp=dst->parent;
 uint64_t lo=0,hi=ac;struct sd64_record entry;
 while(lo<hi){uint64_t mid=lo+(hi-lo)/2;
  if(row_read(a,mid,&entry)!=PO64_OK)return false;
  if(entry.key.parent<sp)lo=mid+1;else hi=mid;
 }
 for(uint64_t i=lo;i<ac;i++){
  if(row_read(a,i,&entry)!=PO64_OK||entry.key.parent!=sp)return false;
  if(entry.target!=job->cursor.source)continue;
  if(entry.kind!=SD64_DIRECTORY||i-lo==UINT64_MAX)return false;
  struct sd64_key key=entry.key;key.parent=tp;struct po64_row found;
  if(lookup_validated(b,&key,&found)!=PO64_OK||found.entry.kind!=SD64_DIRECTORY||found.entry.target!=job->cursor.target)return false;
  job->cursor=(struct po131_walk){sp,tp,i-lo+1};--job->depth;
  return tree_cursor_valid(job,a,b);
 }
 return false;
}
static enum po64_status tree_step(struct po64_service *s,struct po131_tree *job,struct pp131_copy *file,bool *staged){
 if(!s||!span(s,job,sizeof *job)||!job->active||job->service!=s)return PO64_INVALID;
 if(job->source!=s||job->streamed!=(file!=0))return PO64_INVALID;
 if(!job->total||job->done>job->total||job->depth>job->done||
    job->bytes_done>job->bytes_total)return tree_failed(job);
 if(file){
  if(!span(s,file,sizeof *file)||!span(s,staged,sizeof *staged)||
     !sep(job,sizeof *job,file,sizeof *file)||!sep(job,sizeof *job,staged,sizeof *staged)||
     !sep(file,sizeof *file,staged,sizeof *staged))return PO64_INVALID;
  if(file->writer.active){
   if(s->copy!=file||!job->depth||job->done>=job->total||
      job->at.mount!=s->mount_id||job->at.sequence!=s->pair.sequence||
      file->writer.file.bytes>job->bytes_total-job->bytes_done||
      job->cursor.ordinal==UINT64_MAX)return PO64_INVALID;
   const uint64_t bytes=file->writer.file.bytes;
   enum po64_status pr=*staged?po131_file_commit(s,file):po131_file_step(s,file,staged);
   if(pr==PO64_BUSY)return pr;
   if(pr!=PO64_OK){
    if(file->writer.active)(void)po131_file_cancel(s,file);
    *staged=false;return tree_failed(job);
   }
   if(file->writer.active)return PO64_OK;
   *staged=false;
   ++job->cursor.ordinal;
   job->bytes_done+=bytes;++job->done;job->at.sequence=s->pair.sequence;
   return PO64_OK;
  }
  if(*staged)return PO64_INVALID;
 }
 enum po64_status rc=edit_ready(s,job->at);
 if(rc==PO64_BUSY)return rc;
 if(rc!=PO64_OK||!tree_cursor_valid(job,s,s))return tree_failed(job);
 if(job->depth){
  struct po131_walk *p=&job->cursor;
  struct po64_row row;
  rc=po64_child_at(s,job->at,p->source,p->ordinal,&row);
  if(rc==PO64_END)return tree_up(job,s,s)?PO64_OK:tree_failed(job);
  if(rc!=PO64_OK||job->done>=job->total||p->ordinal==UINT64_MAX)return tree_failed(job);
  struct sd64_key next=row.entry.key;next.parent=p->target;
  const uint64_t new_id=s->pair.id_floor+1;
  if(row.entry.kind==SD64_DIRECTORY){
   if(job->depth>=job->total)return tree_failed(job);
   rc=po64_mkdir(s,job->at,&next,0);
   if(rc==PO64_OK){job->cursor=(struct po131_walk){row.entry.target,new_id,0};++job->depth;}
  }else if(row.entry.kind==SD64_FILE){
   if(row.bytes>job->bytes_total-job->bytes_done)return tree_failed(job);
   if(file){
    rc=po131_file_begin(s,job->at,&row,&next,file);
    if(rc==PO64_OK)return PO64_OK;
   }else{
    rc=po64_copy_file(s,job->at,&row,&next,0);
    if(rc==PO64_OK)job->bytes_done+=row.bytes;
   }
  }else return tree_failed(job);
  if(rc!=PO64_OK)return tree_failed(job);
  if(row.entry.kind==SD64_FILE)++p->ordinal;
  job->at.sequence=s->pair.sequence;++job->done;
  return PO64_OK;
 }
 if(job->done!=job->total||job->bytes_done!=job->bytes_total)return tree_failed(job);
 struct po64_row staged_dir={.entry={job->stage,job->first,SD64_DIRECTORY}};
 rc=po64_change_directory(s,job->at,&staged_dir,&job->destination);
 if(rc!=PO64_OK)return tree_failed(job);
 job->at.sequence=s->pair.sequence;job->active=false;
 return PO64_OK;
}
enum po64_status po131_tree_step(struct po64_service *s,struct po131_tree *job){
 return tree_step(s,job,0,0);
}
enum po64_status po131_tree_stream_step(struct po64_service *s,struct po131_tree *job,struct pp131_copy *file,bool *staged){
 if(!file||!staged)return PO64_INVALID;
 return tree_step(s,job,file,staged);
}
enum po64_status po131_cross_tree_begin(struct po64_service *a,struct po64_snapshot from,
 const struct po64_row *old,struct po64_service *b,struct po64_snapshot to,
 const struct sd64_key *dest,struct po131_tree *job){
 if(!a||!b||a==b)return PO64_INVALID;
 return tree_begin(b,to,old,dest,job,true,a,from);
}
enum po64_status po131_cross_tree_step(struct po131_tree *job,struct po131_cross *child,bool *staged){
 if(!job||!child||!staged||!job->active||!job->streamed||!job->source||!job->service||
    job->source==job->service)return PO64_INVALID;
 struct po64_service *a=job->source,*b=job->service;
 if(!span(a,job,sizeof *job)||!span(b,job,sizeof *job)||
    !span(a,child,sizeof *child)||!span(b,child,sizeof *child)||
    !span(a,staged,sizeof *staged)||!span(b,staged,sizeof *staged)||
    !sep(job,sizeof *job,child,sizeof *child)||!sep(job,sizeof *job,staged,sizeof *staged)||
    !sep(child,sizeof *child,staged,sizeof *staged))return PO64_INVALID;
 if(!job->total||job->done>job->total||job->depth>job->done||
    job->bytes_done>job->bytes_total)return PO64_INVALID;
 if(child->active){
  if(child->source!=a||child->destination!=b||!job->depth||job->done>=job->total||
     child->from.mount!=job->from.mount||child->from.sequence!=job->from.sequence||
     child->to.mount!=job->at.mount||child->to.sequence!=job->at.sequence||
     child->file.writer.file.bytes>job->bytes_total-job->bytes_done||
     job->cursor.ordinal==UINT64_MAX)return PO64_INVALID;
  const uint64_t bytes=child->file.writer.file.bytes;
  enum po64_status rc=*staged?po131_cross_commit(child):po131_cross_step(child,staged);
  if(rc==PO64_BUSY)return rc;
  if(rc!=PO64_OK){if(child->active)(void)po131_cross_cancel(child);*staged=false;return tree_failed(job);}
  if(child->active)return PO64_OK;
  *staged=false;++job->cursor.ordinal;
  ++job->done;job->bytes_done+=bytes;job->at.sequence=b->pair.sequence;return PO64_OK;
 }
 if(*staged)return PO64_INVALID;
 if(!po64_snapshot_available(a,job->from)||!po64_snapshot_available(b,job->at))return tree_failed(job);
 if(a->busy||b->busy)return PO64_BUSY;
 enum po64_status rc=live(a);if(rc!=PO64_OK)return tree_failed(job);
 rc=edit_ready(b,job->at);if(rc!=PO64_OK||!tree_cursor_valid(job,a,b))return tree_failed(job);
 if(job->depth){
  struct po131_walk *p=&job->cursor;
  struct po64_row row;
  rc=po64_child_at(a,job->from,p->source,p->ordinal,&row);
  if(rc==PO64_END)return tree_up(job,a,b)?PO64_OK:tree_failed(job);
  if(rc!=PO64_OK||job->done>=job->total||p->ordinal==UINT64_MAX)return tree_failed(job);
  struct sd64_key next=row.entry.key;next.parent=p->target;
  if(row.entry.kind==SD64_DIRECTORY){
   if(job->depth>=job->total)return tree_failed(job);
   uint64_t id=b->pair.id_floor+1;
   rc=po64_mkdir(b,job->at,&next,0);if(rc!=PO64_OK)return tree_failed(job);
   job->cursor=(struct po131_walk){row.entry.target,id,0};++job->depth;
   ++job->done;job->at.sequence=b->pair.sequence;return PO64_OK;
  }
  if(row.entry.kind!=SD64_FILE||row.bytes>job->bytes_total-job->bytes_done)return tree_failed(job);
  rc=po131_cross_begin(child,a,job->from,&row,b,job->at,&next);
  return rc==PO64_OK||rc==PO64_BUSY?rc:tree_failed(job);
 }
 if(job->done!=job->total||job->bytes_done!=job->bytes_total)return tree_failed(job);
 struct po64_row staged_dir={.entry={job->stage,job->first,SD64_DIRECTORY}};
 rc=po64_change_directory(b,job->at,&staged_dir,&job->destination);
 if(rc!=PO64_OK)return tree_failed(job);
 job->at.sequence=b->pair.sequence;job->active=false;return PO64_OK;
}
/* Retain the trusted synchronous API for existing host clients. */
enum po64_status po131_copy_tree(struct po64_service *s,struct po64_snapshot snap,
 const struct po64_row *old,const struct sd64_key *dest){
 struct po131_tree job={0};
 enum po64_status rc=po131_tree_begin(s,snap,old,dest,&job);
 while(rc==PO64_OK&&job.active)rc=po131_tree_step(s,&job);
 return rc;
}

enum po64_status po116_space(struct po64_service *s,struct po64_snapshot snap,
 struct sfs64_run *readonly_scratch,struct sfs64_space *out){
 if(!s||!snap.mount||!snap.sequence)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 if(!s->active)return PO64_STALE;
 if(!span(s,out,sizeof *out))return PO64_INVALID;
 if(snap.mount!=s->mount_id||snap.sequence!=s->pair.sequence)return PO64_STALE;
 struct sfs64_run *prior=s->previous;
 if(s->writable){if(readonly_scratch)return PO64_INVALID;}
 else{
  size_t n=s->run_cap*sizeof *readonly_scratch;
  if(!span(s,readonly_scratch,n)||!sep(out,sizeof *out,readonly_scratch,n))return PO64_INVALID;
  prior=readonly_scratch;
 }
 enum po64_status rc=live(s);if(rc!=PO64_OK)return rc;
 struct sfs64_space value;
 enum pp64_status p=pp130_space_fenced(s->block,&s->layout,&s->work->pair,s->nodes,s->node_cap,
  s->runs,prior,s->run_cap,snap.sequence,hold(s),&value);
 if(p!=PP64_OK){
  /* Do not hide a transport/corruption failure or continue on a failed mount. */
  if(p==PP64_IO||p==PP64_CORRUPT||p==PP64_UNCERTAIN)clear(s);
  return status(p);
 }
 *out=value;return PO64_OK;
}
