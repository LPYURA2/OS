#ifndef STYLEOS_SPACE_PORTABLE_BUILD_133_H
#define STYLEOS_SPACE_PORTABLE_BUILD_133_H
#include <styleos/style_space_portable_catalog_133.h>
#include <styleos/style_space_portable_provider_133.h>
/* Supervisor-owned composition of a saved Space, not an installer or
 * application callback in an unrestricted mount. Read exact catalog row,
 * build the ordered windows and unique exact package table automatically.
 * Dependencies and selected file/settings inventory remain explicit.
 * Portable conversion outputs borrow immutable supervisor-owned spans;
 * their lifetime must cover review/export. No arbitrary local checkpoint
 * is assumed portable. Caller quiesces/rebinds brokers across the gate. */
typedef enum po64_status (*sp133_pb_convert)(void *,const struct sp133_pm_package *,
 uint64_t,const uint8_t *,size_t,uint64_t *,const uint8_t **,size_t *);
struct sp133_pb {
 struct nas133_job_memory memory;
 struct sp133_catalog_binding actor;uint64_t sequence;
 struct po64_row source;struct sp133_restore_bytes local;
 struct sp133_pm_group group;
 struct sp133_pm_package *packages;size_t package_cap;
 struct sp133_pm_window *windows;size_t window_cap;
 uint8_t *paths;size_t path_bytes;
 bool prepared;
};
static inline void sp133_pb_release(struct nas133_job_memory m,void *p,size_t bytes){
 if(p){sp133_pc_wipe(p,bytes);m.release(m.ctx,p,bytes);}
}
static inline void sp133_pb_cancel(struct sp133_pb *b){
 if(!b)return;
 sp133_pb_release(b->memory,b->local.data,b->local.bytes);
 sp133_pb_release(b->memory,b->packages,b->package_cap*sizeof *b->packages);
 sp133_pb_release(b->memory,b->windows,b->window_cap*sizeof *b->windows);
 sp133_pb_release(b->memory,b->paths,b->path_bytes);
 *b=(struct sp133_pb){0};
}
static inline enum po64_status sp133_pb_read(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,struct po64_snapshot s,void *ctx){
 struct sp133_pb *b=ctx;
 return sp133_catalog_read(fs,u,actor,s,&b->source,sp133_restore_sink,&b->local);
}
/* Insert in digest order. Same digest with different length is invalid.
 * Caller checks allocated upper bound: window count + dependency count. */
static inline enum po64_status sp133_pb_add(struct sp133_pb *b,const struct sp133_pm_package *p){
 if(!styleos_package_size_valid(p->bytes))return PO64_INVALID;
 size_t n=b->group.package_count,at=0;
 while(at<n&&sp133_pm_cmp(b->packages[at].digest,32,p->digest,32)<0)at++;
 if(at<n&&!sp133_pm_cmp(b->packages[at].digest,32,p->digest,32))
  return b->packages[at].bytes==p->bytes?PO64_OK:PO64_INVALID;
 if(n==b->package_cap)return PO64_FULL;
 for(size_t j=n;j>at;j--)b->packages[j]=b->packages[j-1];
 b->packages[at]=*p;b->group.package_count=n+1;return PO64_OK;
}
static inline enum po64_status sp133_pb_measure_dependency(void *ctx,const struct sp133_pm_package *p){
 (void)p;size_t *n=ctx;if(*n==SIZE_MAX)return PO64_FULL;(*n)++;return PO64_OK;
}
static inline enum po64_status sp133_pb_insert_dependency(void *ctx,const struct sp133_pm_package *p){
 return sp133_pb_add(ctx,p);
}
static inline enum po64_status sp133_pb_declared_dependencies(const struct sp133_restore_bytes *local,
 const struct sp133_window *w,sp133_pp_dep_visit visit,void *ctx){
 if((w->schema&(STY_SPACE_PORTABLE_FLAG|STY_SPACE_REFS_FLAG))!=(STY_SPACE_PORTABLE_FLAG|STY_SPACE_REFS_FLAG))return PO64_OK;
 return sp133_pp_dependencies(w->schema,local->data+w->state_at,(size_t)w->state_bytes,visit,ctx);
}
static inline bool sp133_pb_explorer(const struct sp133_restore_bytes *local,const struct sp133_window *w){
 return w->id_bytes==20&&!sp133_pm_cmp(local->data+w->id_at,20,(const uint8_t *)"org.styleos.explorer",20);
}
static inline bool sp133_pb_package(const struct sp133_restore_bytes *local,const struct sp133_window *w,
 struct sp133_pm_package *p){
 struct nas133_entry e;
 if(!sp133_package_decode(local->data+w->id_at,(size_t)w->id_bytes,(struct nas133_binding){0},&e))return false;
 p->bytes=e.bytes;for(unsigned i=0;i<32;i++)p->digest[i]=e.sha[i];return true;
}
static inline bool sp133_pb_live(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_pb *b){
 struct sp133_catalog_binding now;struct po64_snapshot s;
 return b&&b->prepared&&sp133_catalog_bind(fs,u,&now)==PO64_OK&&
  now.account==b->actor.account&&now.profile==b->actor.profile&&now.epoch==b->actor.epoch&&now.session==b->actor.session&&
  po64_snapshot(fs,&s)==PO64_OK&&s.sequence==b->sequence;
}
static inline enum po64_status sp133_pb_prepare(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,uint64_t sequence,const struct po64_row *source,
 const struct sp133_pm_package *deps,size_t dep_count,struct nas133_job_memory memory,
 sp133_pb_convert convert,void *ctx,bool (*cancel)(void *),void *authority,struct sp133_pb *b){
 if(!fs||!u||!actor||!sequence||!source||!b||!memory.allocate||!memory.release||
    (!deps&&dep_count)||source->bytes<SP133_HEADER||source->bytes>SIZE_MAX)return PO64_INVALID;
 if(b->memory.allocate||b->prepared)return PO64_BUSY;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 b->memory=memory;b->actor=*actor;b->sequence=sequence;b->source=*source;
 b->local.bytes=(size_t)source->bytes;
 enum po64_status rc=PO64_FULL;
 b->local.data=memory.allocate(memory.ctx,b->local.bytes);if(!b->local.data)goto fail;
 rc=sp133_catalog_scoped_query(fs,u,actor,sequence,sp133_pb_read,b);if(rc!=PO64_OK)goto fail;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)goto fail;
 if(s.sequence!=sequence){rc=PO64_STALE;goto fail;}
 struct sp133_manifest m;
 rc=sp133_verify(sp133_restore_reader,&b->local,b->local.bytes,&m);if(rc!=PO64_OK)goto fail;
 if(!m.count){rc=PO64_DENIED;goto fail;}
 if(m.count>SIZE_MAX/sizeof *b->windows){rc=PO64_FULL;goto fail;}
 size_t total_deps=dep_count;
 for(size_t i=0;i<(size_t)m.count;i++){
  if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,&b->local,b->local.bytes,i,&w);if(rc!=PO64_OK)goto fail;
  if(sp133_pb_explorer(&b->local,&w))continue;
  rc=sp133_pb_declared_dependencies(&b->local,&w,sp133_pb_measure_dependency,&total_deps);
  if(rc!=PO64_OK)goto fail;
 }
 if(total_deps>SIZE_MAX-(size_t)m.count||
    (size_t)m.count+total_deps>SIZE_MAX/sizeof *b->packages){rc=PO64_FULL;goto fail;}
 b->window_cap=(size_t)m.count;b->package_cap=b->window_cap+total_deps;
 rc=PO64_FULL;
 b->windows=memory.allocate(memory.ctx,b->window_cap*sizeof *b->windows);if(!b->windows)goto fail;
 b->packages=memory.allocate(memory.ctx,b->package_cap*sizeof *b->packages);if(!b->packages)goto fail;
 b->group=(struct sp133_pm_group){.version=SP133_PM_VERSION_SCOPED,.packages=b->packages,.windows=b->windows,.window_count=b->window_cap};
 for(size_t i=0;i<dep_count;i++){rc=sp133_pb_add(b,&deps[i]);if(rc!=PO64_OK)goto fail;}
 /* All source identities and local Explorer paths checked before conversion. */
 for(size_t i=0;i<b->window_cap;i++){
  if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,&b->local,b->local.bytes,i,&w);if(rc!=PO64_OK)goto fail;
  if(w.runtime!=SP133_NATIVE||!w.schema){rc=PO64_DENIED;goto fail;}
  if(sp133_pb_explorer(&b->local,&w)){
   size_t n=0;if(w.schema!=1){rc=PO64_DENIED;goto fail;}
   rc=sp133_explorer_portable_export(fs,s,b->local.data+w.state_at,(size_t)w.state_bytes,0,0,&n);if(rc!=PO64_OK)goto fail;
   if(n>SIZE_MAX-b->path_bytes){rc=PO64_FULL;goto fail;}b->path_bytes+=n;
  }else{
   struct sp133_pm_package p;
   if(!convert||!sp133_pb_package(&b->local,&w,&p)){rc=PO64_DENIED;goto fail;}
   rc=sp133_pb_add(b,&p);if(rc!=PO64_OK)goto fail;
   rc=sp133_pb_declared_dependencies(&b->local,&w,sp133_pb_insert_dependency,b);
   if(rc!=PO64_OK)goto fail;
  }
 }
 if(b->path_bytes){b->paths=memory.allocate(memory.ctx,b->path_bytes);if(!b->paths){rc=PO64_FULL;goto fail;}}
 size_t at=0;
 for(size_t i=0;i<b->window_cap;i++){
  if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,&b->local,b->local.bytes,i,&w);if(rc!=PO64_OK)goto fail;
  struct sp133_pm_window v={.flags=w.flags,.x=w.x,.y=w.y,.width=w.width,.height=w.height};
  if(sp133_pb_explorer(&b->local,&w)){
   size_t n=0;
   rc=sp133_explorer_portable_export(fs,s,b->local.data+w.state_at,(size_t)w.state_bytes,b->paths?b->paths+at:0,b->path_bytes-at,&n);
   if(rc!=PO64_OK)goto fail;
   if(n>b->path_bytes-at){rc=PO64_STALE;goto fail;}
   v.kind=SP133_PM_EXPLORER;v.schema=1;v.state=n?b->paths+at:0;v.state_bytes=n;at+=n;
  }else{
   struct sp133_pm_package p;if(!sp133_pb_package(&b->local,&w,&p)){rc=PO64_DENIED;goto fail;}
   size_t lo=0,hi=b->group.package_count;
   while(lo<hi){size_t mid=lo+(hi-lo)/2;if(sp133_pm_cmp(b->packages[mid].digest,32,p.digest,32)<0)lo=mid+1;else hi=mid;}
   if(lo==b->group.package_count||sp133_pm_cmp(b->packages[lo].digest,32,p.digest,32)||b->packages[lo].bytes!=p.bytes){rc=PO64_STALE;goto fail;}
   v.kind=SP133_PM_PACKAGE;v.package=lo+1;
   rc=convert(ctx,&b->packages[lo],w.schema,b->local.data+w.state_at,(size_t)w.state_bytes,&v.schema,&v.state,&v.state_bytes);
   if(rc!=PO64_OK)goto fail;
   if(!v.schema||(v.state_bytes&&!v.state)){rc=PO64_INVALID;goto fail;}
  }
  b->windows[i]=v;
 }
 if(at!=b->path_bytes){rc=PO64_STALE;goto fail;}
 b->prepared=true;
 if(!sp133_pb_live(fs,u,b)){rc=PO64_STALE;goto fail;}
 return PO64_OK;
fail:
 sp133_pb_cancel(b);return rc;
}
/* Data selection uses the now-known canonical package ordinals. The
 * provider must verify references and dependencies; subsequent catalog
 * review must still authenticate the actual payloads. Output borrows
 * builder storage and the selected immutable inventory. */
static inline enum po64_status sp133_pb_group(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_pb *b,const struct sp133_pm_data *data,size_t count,
 sp133_pm_provider provider,void *ctx,struct sp133_pm_group *out){
 if(!out)return PO64_INVALID;
 if(!sp133_pb_live(fs,u,b))return PO64_STALE;
 struct sp133_pm_group g=b->group;g.data=data;g.data_count=count;
 enum po64_status rc=sp133_pm_review(&g,provider,ctx);if(rc!=PO64_OK)return rc;
 *out=g;return PO64_OK;
}

/* Canonical inventory of explicitly selected rows plus directories needed by
 * Explorer locators. A viewed directory does not imply consent to copy its
 * contents. Keep selection metadata only; actual source rows are verified by
 * sp133_pc_review before export. The inventory owns its allocation; the
 * builder and the inventory must both remain live through export. */
struct sp133_pb_inventory {
 struct nas133_job_memory memory;
 struct sp133_pm_data *rows;
 size_t count,capacity;
};
static inline void sp133_pb_inventory_cancel(struct sp133_pb_inventory *v){
 if(!v)return;
 sp133_pb_release(v->memory,v->rows,v->capacity*sizeof *v->rows);
 *v=(struct sp133_pb_inventory){0};
}
/* Merge a single validated path component. Insert in canonical order and
 * rebase all existing parent ordinals, including package-owned rows. */
static inline enum po64_status sp133_pb_inventory_dir_scoped(struct sp133_pb_inventory *v,uint64_t owner,unsigned area,uint64_t parent,
 const uint8_t *name,size_t n,uint64_t *ordinal){
 struct sp133_pm_data d={.parent=parent,.kind=SD64_DIRECTORY,.name_bytes=(uint16_t)n,.owner=owner,.area=area};
 for(size_t j=0;j<n;j++)d.name[j]=name[j];
 size_t at=0;
 while(at<v->count&&sp133_pm_scoped_cmp(&v->rows[at],&d)<0)at++;
 if(at<v->count&&!sp133_pm_scoped_cmp(&v->rows[at],&d)){
  if(v->rows[at].kind!=SD64_DIRECTORY)return PO64_DENIED;
  *ordinal=(uint64_t)at+1;return PO64_OK;
 }
 if(v->count==v->capacity)return PO64_FULL;
 if(parent>at)return PO64_INVALID;
 for(size_t j=v->count;j>at;j--)v->rows[j]=v->rows[j-1];
 v->rows[at]=d;v->count++;
 for(size_t j=0;j<v->count;j++)
  if(j!=at&&v->rows[j].parent>(uint64_t)at)v->rows[j].parent++;
 *ordinal=(uint64_t)at+1;return PO64_OK;
}
static inline enum po64_status sp133_pb_inventory_dir(struct sp133_pb_inventory *v,uint64_t parent,
 const uint8_t *name,size_t n,uint64_t *ordinal){
 return sp133_pb_inventory_dir_scoped(v,0,0,parent,name,n,ordinal);
}
static inline enum po64_status sp133_pb_inventory_build_extra(const struct sp133_pm_group *source,
 const struct sp133_pm_data *selected,size_t count,size_t extra,struct nas133_job_memory memory,
 bool (*cancel)(void *),void *authority,struct sp133_pb_inventory *v){
 if(!source||!v||!memory.allocate||!memory.release||(!selected&&count)||
    !source->windows||!source->window_count||source->window_count>SIZE_MAX/sizeof *source->windows)
  return PO64_INVALID;
 if(v->memory.allocate||v->rows)return PO64_BUSY;
 /* Validate the selected tree before adding required directories; Explorer
  * paths may be intentionally absent from that initial selection. */
 struct sp133_pm_window root={.kind=SP133_PM_EXPLORER,.schema=1,.width=1,.height=1};
 struct sp133_pm_group shape=*source;
 shape.data=selected;shape.data_count=count;shape.windows=&root;shape.window_count=1;
 enum po64_status rc=sp133_pm_review(&shape,0,0);if(rc!=PO64_OK)return rc;
 if(extra>SIZE_MAX-count)return PO64_FULL;
 size_t capacity=count+extra;
 for(size_t i=0;i<source->window_count;i++){
  if(cancel&&cancel(authority))return PO64_CANCELLED;
  const struct sp133_pm_window *w=&source->windows[i];
  if(w->kind!=SP133_PM_EXPLORER)continue;
  rc=sp133_portable_path_check(w->state,w->state_bytes);if(rc!=PO64_OK)return rc;
  for(size_t at=0;at<w->state_bytes;){
   size_t n=(size_t)w->state[at]|((size_t)w->state[at+1]<<8);at+=2+n;
   if(capacity==SIZE_MAX)return PO64_FULL;
   capacity++;
  }
 }
 if(capacity>SIZE_MAX/sizeof *v->rows)return PO64_FULL;
 v->memory=memory;v->capacity=capacity;
 if(capacity){
  v->rows=memory.allocate(memory.ctx,capacity*sizeof *v->rows);
  if(!v->rows){rc=PO64_FULL;goto fail;}
 }
 for(size_t i=0;i<count;i++)v->rows[i]=selected[i];
 v->count=count;
 for(size_t i=0;i<source->window_count;i++){
  const struct sp133_pm_window *w=&source->windows[i];
  if(w->kind!=SP133_PM_EXPLORER)continue;
  uint64_t parent=0;
  for(size_t at=0;at<w->state_bytes;){
   if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
   size_t n=(size_t)w->state[at]|((size_t)w->state[at+1]<<8);at+=2;
   rc=sp133_pb_inventory_dir(v,parent,w->state+at,n,&parent);
   if(rc!=PO64_OK)goto fail;
   at+=n;
  }
 }
 return PO64_OK;
fail:
 sp133_pb_inventory_cancel(v);return rc;
}
static inline enum po64_status sp133_pb_inventory_build(const struct sp133_pm_group *source,
 const struct sp133_pm_data *selected,size_t count,struct nas133_job_memory memory,
 bool (*cancel)(void *),void *authority,struct sp133_pb_inventory *v){
 return sp133_pb_inventory_build_extra(source,selected,count,0,memory,cancel,authority,v);
}
static inline enum po64_status sp133_pb_group_auto(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_pb *b,const struct sp133_pm_data *selected,size_t count,
 sp133_pm_provider provider,void *ctx,bool (*cancel)(void *),void *authority,
 struct sp133_pb_inventory *v,struct sp133_pm_group *out){
 if(!v||!out)return PO64_INVALID;
 if(!sp133_pb_live(fs,u,b))return PO64_STALE;
 enum po64_status rc=sp133_pb_inventory_build(&b->group,selected,count,b->memory,cancel,authority,v);
 if(rc!=PO64_OK)return rc;
 struct sp133_pm_group g;
 rc=sp133_pb_group(fs,u,b,v->rows,v->count,provider,ctx,&g);
 if(rc==PO64_OK&&!sp133_pb_live(fs,u,b))rc=PO64_STALE;
 if(rc==PO64_OK&&cancel&&cancel(authority))rc=PO64_CANCELLED;
 if(rc!=PO64_OK){sp133_pb_inventory_cancel(v);return rc;}
 *out=g;return PO64_OK;
}

/* Provider-declared required profile files. Paths are root-relative canonical
 * components, never machine-local object IDs. Supervisor must authorize
 * each reference for export before calling; a provider declaration alone
 * is not a permission or user consent. No recursive directory collection.
 * The current scoped snapshot supplies actual size and digest. */
struct sp133_pb_file_ref {const uint8_t *path;size_t bytes;};
static inline enum po64_status sp133_pb_inventory_file(struct sp133_pb_inventory *v,
 const struct sp133_pm_data *d){
 size_t at=0;
 while(at<v->count&&sp133_pm_scoped_cmp(&v->rows[at],d)<0)at++;
 if(at<v->count&&!sp133_pm_scoped_cmp(&v->rows[at],d)){
  const struct sp133_pm_data *old=&v->rows[at];
  if(old->kind!=SD64_FILE)return PO64_DENIED;
  return old->bytes==d->bytes&&!sp133_pm_cmp(old->digest,64,d->digest,64)?PO64_OK:PO64_STALE;
 }
 if(v->count==v->capacity)return PO64_FULL;
 if(d->parent>at)return PO64_INVALID;
 for(size_t j=v->count;j>at;j--)v->rows[j]=v->rows[j-1];
 v->rows[at]=*d;v->count++;
 for(size_t j=0;j<v->count;j++)
  if(j!=at&&v->rows[j].parent>(uint64_t)at)v->rows[j].parent++;
 return PO64_OK;
}
static inline enum po64_status sp133_pb_profile_ref(struct po64_service *fs,struct po64_snapshot s,
 const struct sp133_pb_file_ref *ref,struct sp133_pb_inventory *v,
 bool (*cancel)(void *),void *authority){
 if(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session||!ref->bytes)return PO64_DENIED;
 enum po64_status rc=sp133_portable_path_check(ref->path,ref->bytes);if(rc!=PO64_OK)return rc;
 uint64_t parent=0,local=fs->namespace_root;
 for(size_t at=0;at<ref->bytes;){
  if(cancel&&cancel(authority))return PO64_CANCELLED;
  size_t n=(size_t)ref->path[at]|((size_t)ref->path[at+1]<<8);at+=2;
  const uint8_t *name=ref->path+at;at+=n;
  struct sd64_key key={.parent=local,.length=(uint16_t)n};
  for(size_t j=0;j<n;j++)key.name[j]=name[j];
  struct po64_row row;
  rc=po159_lookup(fs,s,&key,&row);if(rc!=PO64_OK)return rc;
  if(at<ref->bytes){
   if(row.entry.kind!=SD64_DIRECTORY||!row.entry.target)return PO64_DENIED;
   rc=sp133_pb_inventory_dir(v,parent,name,n,&parent);if(rc!=PO64_OK)return rc;
   local=row.entry.target;continue;
  }
  if(row.entry.kind!=SD64_FILE)return PO64_DENIED;
  struct sp133_pm_data d={.parent=parent,.kind=SD64_FILE,.name_bytes=(uint16_t)n,.bytes=row.bytes};
  for(size_t j=0;j<n;j++)d.name[j]=name[j];
  struct sp133_pc_hash hash={.total=row.bytes};crypto_sha512_init(&hash.sha);
  /* This is an ordinary profile mount. The protected raw-record reader
   * intentionally refuses here. Reuse Capsule's private supervisor read
   * principal and exact scoped grant; release the token before returning. */
  uint64_t token=0;
  rc=po64_grant(fs,406,&row.entry.key,row.entry.target,row.revision,&token);
  if(rc!=PO64_OK)return rc;
  rc=po64_read(fs,406,token,sp133_pc_sink,&hash);
  if(fs->active){
   enum po64_status revoked=po64_revoke(fs,406,token);
   if(revoked!=PO64_OK)rc=revoked;
  }
  if(rc!=PO64_OK)return rc;
  if(hash.seen!=row.bytes||!po64_snapshot_available(fs,s))return PO64_STALE;
  crypto_sha512_final(&hash.sha,d.digest);
  if(cancel&&cancel(authority))return PO64_CANCELLED;
  return sp133_pb_inventory_file(v,&d);
 }
 return PO64_INVALID;
}
static inline enum po64_status sp133_pb_group_refs(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_pb *b,const struct sp133_pm_data *selected,size_t count,
 const struct sp133_pb_file_ref *refs,size_t ref_count,sp133_pm_provider provider,void *ctx,
 bool (*cancel)(void *),void *authority,struct sp133_pb_inventory *v,struct sp133_pm_group *out){
 if(!v||!out||(!refs&&ref_count)||ref_count>SIZE_MAX/sizeof *refs)return PO64_INVALID;
 if(!sp133_pb_live(fs,u,b))return PO64_STALE;
 size_t extra=0;
 for(size_t i=0;i<ref_count;i++){
  if(cancel&&cancel(authority))return PO64_CANCELLED;
  if(!refs[i].bytes)return PO64_INVALID;
  enum po64_status rc=sp133_portable_path_check(refs[i].path,refs[i].bytes);if(rc!=PO64_OK)return rc;
  for(size_t at=0;at<refs[i].bytes;){
   size_t n=(size_t)refs[i].path[at]|((size_t)refs[i].path[at+1]<<8);at+=2+n;
   if(extra==SIZE_MAX)return PO64_FULL;
   extra++;
  }
 }
 enum po64_status rc=sp133_pb_inventory_build_extra(&b->group,selected,count,extra,b->memory,cancel,authority,v);
 if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;
 rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)goto fail;
 if(s.sequence!=b->sequence||fs->namespace_root!=b->actor.profile){rc=PO64_STALE;goto fail;}
 for(size_t i=0;i<ref_count;i++){
  rc=sp133_pb_profile_ref(fs,s,&refs[i],v,cancel,authority);if(rc!=PO64_OK)goto fail;
 }
 if(!sp133_pb_live(fs,u,b)){rc=PO64_STALE;goto fail;}
 struct sp133_pm_group g;
 rc=sp133_pb_group(fs,u,b,v->rows,v->count,provider,ctx,&g);if(rc!=PO64_OK)goto fail;
 if(!sp133_pb_live(fs,u,b)){rc=PO64_STALE;goto fail;}
 if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
 *out=g;return PO64_OK;
fail:
 sp133_pb_inventory_cancel(v);return rc;
}
/* Exact protected references belong only to the package whose state
 * declared them. Resolve under the existing serialized catalog gate. */
struct sp133_pb_scoped_ref {uint64_t owner;unsigned area;const uint8_t *path;size_t bytes;};
struct sp133_pb_protected_request {
 const struct sp133_pb *builder;const struct sp133_pb_scoped_ref *refs;size_t count;
 struct sp133_pb_inventory *inventory;uint8_t *path;size_t cap;
};
static inline enum po64_status sp133_pb_protected_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,struct po64_snapshot s,void *ctx){
 (void)u;struct sp133_pb_protected_request *q=ctx;
 struct sp133_pc_actor a={.binding=actor};
 enum po64_status rc=ac132_scan(fs,s,sp133_pc_visit,&a);if(rc!=PO64_OK)return rc;
 if(!a.found)return PO64_DENIED;
 for(size_t i=0;i<q->count;i++){
  const struct sp133_pb_scoped_ref *r=&q->refs[i];
  const uint8_t *sha=q->builder->group.packages[r->owner-1].digest;
  size_t used=0;uint64_t parent=0;
  for(size_t at=0;at<r->bytes;){
   size_t n=(size_t)r->path[at]|((size_t)r->path[at+1]<<8);at+=2;
   const uint8_t *name=r->path+at;at+=n;
   if(used)q->path[used++]='/';
   for(size_t k=0;k<n;k++)q->path[used++]=name[k];
   struct po64_row row;
   rc=nac133_state_export_row(fs,&a.identity,sha,(enum nac133_area)r->area,q->path,used,&row);
   if(rc!=PO64_OK)return rc;
   if(at<r->bytes){
    if(row.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
    rc=sp133_pb_inventory_dir_scoped(q->inventory,r->owner,r->area,parent,name,n,&parent);
   }else{
    if(row.entry.kind!=SD64_FILE)return PO64_DENIED;
    struct sp133_pm_data d={.parent=parent,.kind=SD64_FILE,.name_bytes=(uint16_t)n,.bytes=row.bytes,.owner=r->owner,.area=r->area};
    for(size_t k=0;k<n;k++)d.name[k]=name[k];
    struct sp133_pc_hash hash={.total=row.bytes};crypto_sha512_init(&hash.sha);
    rc=po132_read_record(fs,s,&row,sp133_pc_sink,&hash);if(rc!=PO64_OK)return rc;
    if(hash.seen!=row.bytes)return PO64_STALE;
    crypto_sha512_final(&hash.sha,d.digest);
    rc=sp133_pb_inventory_file(q->inventory,&d);
   }
   if(rc!=PO64_OK)return rc;
  }
 }
 return po64_snapshot_available(fs,s)?PO64_OK:PO64_STALE;
}
static inline enum po64_status sp133_pb_protected_refs(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_pb *b,const struct sp133_pb_scoped_ref *refs,size_t count,struct sp133_pb_inventory *v){
 if(!v||(!refs&&count))return PO64_INVALID;
 if(!sp133_pb_live(fs,u,b))return PO64_STALE;
 size_t capacity=0,cap=0;
 for(size_t i=0;i<count;i++){
  const struct sp133_pb_scoped_ref *r=&refs[i];
  if(!r->owner||r->owner>b->group.package_count||r->area<1||r->area>2||!r->bytes)return PO64_INVALID;
  enum po64_status rc=sp133_portable_path_check(r->path,r->bytes);if(rc!=PO64_OK)return rc;
  if(r->bytes>cap)cap=r->bytes;
  for(size_t at=0;at<r->bytes;){
   size_t n=(size_t)r->path[at]|((size_t)r->path[at+1]<<8);at+=2+n;
   if(capacity==SIZE_MAX)return PO64_FULL;
   capacity++;
  }
 }
 if(v->memory.allocate||v->rows)return PO64_BUSY;
 if(capacity>SIZE_MAX/sizeof *v->rows)return PO64_FULL;
 v->memory=b->memory;v->capacity=capacity;
 if(!count)return PO64_OK;
 v->rows=b->memory.allocate(b->memory.ctx,capacity*sizeof *v->rows);
 uint8_t *path=b->memory.allocate(b->memory.ctx,cap);
 enum po64_status rc=PO64_FULL;
 if(v->rows&&path){
  struct sp133_pb_protected_request q={b,refs,count,v,path,cap};
  rc=sp133_catalog_scoped_query(fs,u,&b->actor,b->sequence,sp133_pb_protected_query,&q);
 }
 sp133_pb_release(b->memory,path,cap);
 if(rc!=PO64_OK)sp133_pb_inventory_cancel(v);
 return rc;
}
#endif
