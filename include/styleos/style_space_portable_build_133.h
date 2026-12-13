#ifndef STYLEOS_SPACE_PORTABLE_BUILD_133_H
#define STYLEOS_SPACE_PORTABLE_BUILD_133_H
#include <styleos/style_space_portable_catalog_133.h>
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
 if(m.count>SIZE_MAX/sizeof *b->windows||dep_count>SIZE_MAX-(size_t)m.count||
    (size_t)m.count+dep_count>SIZE_MAX/sizeof *b->packages){rc=PO64_FULL;goto fail;}
 b->window_cap=(size_t)m.count;b->package_cap=b->window_cap+dep_count;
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
#endif
