#ifndef STYLEOS_SPACE_PORTABLE_EXPORT_133_H
#define STYLEOS_SPACE_PORTABLE_EXPORT_133_H
#include <styleos/style_space_portable_wire_133.h>
/* Frozen supervisor-owned group and exact payload readers. All source
 * metadata/state, manifest staging, readback buffers and output are disjoint.
 * No acquisition of privileges or traversal of live application pointers.
 * The caller resolves actual package identities, portable provider state,
 * selected data and snapshot before entering this codec. */
struct sp133_px_sizes {size_t manifest;uint64_t body;};
typedef bool (*sp133_px_read)(void *,size_t,uint64_t,uint8_t *,size_t);
struct sp133_px_ops {
 void *source,*stage,*authority;
 sp133_px_read package,file;
 bool (*write)(void *,uint64_t,const uint8_t *,size_t);
 sc133_read readback;
 bool (*sign)(void *,const uint8_t[SC133_SIGNED],uint8_t[64]);
 bool (*cancelled)(void *);
};
static inline bool sp133_px_add(uint64_t *a,uint64_t b){
 if(b>UINT64_MAX-*a)return false;
 *a+=b;return true;
}
static inline void sp133_px_put(uint8_t *p,uint64_t v,unsigned n){
 for(unsigned i=0;i<n;i++){p[i]=(uint8_t)v;v>>=8;}
}
static inline void sp133_px_copy(uint8_t *p,const uint8_t *q,size_t n){
 for(size_t i=0;i<n;i++)p[i]=q[i];
}
/* Size only from a structurally and provider-reviewed group; independent
 * payload readers are still unverified until the signed-stage readback. */
static inline enum po64_status sp133_px_measure(const struct sp133_pm_group *g,const struct sd64_key *name,
 sp133_pm_provider provider,void *ctx,struct sp133_px_sizes *out){
 if(!name||!out||!sp133_portable_component(name))return PO64_INVALID;
 enum po64_status rc=sp133_pm_review(g,provider,ctx);if(rc!=PO64_OK)return rc;
 uint64_t m=SP133_PW_HEADER+name->length,body=0;
 for(size_t i=0;i<g->package_count;i++){
  if(!sp133_px_add(&m,SP133_PW_PACKAGE)||!sp133_px_add(&body,g->packages[i].bytes))return PO64_FULL;
 }
 for(size_t i=0;i<g->data_count;i++){
  if(!sp133_px_add(&m,(g->version==SP133_PM_VERSION?SP133_PW_DATA:SP133_PW_DATA_SCOPED)+g->data[i].name_bytes)||!sp133_px_add(&body,g->data[i].bytes))return PO64_FULL;
 }
 for(size_t i=0;i<g->window_count;i++){
  if(!sp133_px_add(&m,SP133_PW_WINDOW)||!sp133_px_add(&m,g->windows[i].state_bytes))return PO64_FULL;
 }
 if(m>SIZE_MAX||!sp133_px_add(&body,m)||body>UINT64_MAX-SC133_HEADER-SC133_PUBLIC_KEY)return PO64_FULL;
 *out=(struct sp133_px_sizes){(size_t)m,body};return PO64_OK;
}
/* Canonical serialization of the metadata only; payload bytes stay on
 * their original immutable sources. Never encode a local profile ID. */
static inline enum po64_status sp133_px_encode(const struct sp133_pm_group *g,const struct sd64_key *name,
 sp133_pm_provider provider,void *ctx,uint8_t *m,size_t bytes,struct sp133_px_sizes *out){
 if(!m||!out)return PO64_INVALID;
 struct sp133_px_sizes size;enum po64_status rc=sp133_px_measure(g,name,provider,ctx,&size);if(rc!=PO64_OK)return rc;
 if(bytes!=size.manifest)return PO64_FULL;
 sp133_px_copy(m,(const uint8_t *)(g->version==SP133_PM_VERSION?"STYPGM01":"STYPGM02"),8);
 sp133_px_put(m+8,name->length,8);sp133_px_put(m+16,g->package_count,8);
 sp133_px_put(m+24,g->data_count,8);sp133_px_put(m+32,g->window_count,8);
 size_t at=SP133_PW_HEADER;sp133_px_copy(m+at,name->name,name->length);at+=name->length;
 for(size_t i=0;i<g->package_count;i++){
  const struct sp133_pm_package *p=&g->packages[i];
  sp133_px_copy(m+at,p->digest,32);sp133_px_put(m+at+32,p->bytes,8);at+=SP133_PW_PACKAGE;
 }
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];uint8_t *p=m+at;
  sp133_px_put(p,d->parent,8);sp133_px_put(p+8,d->kind,4);sp133_px_put(p+12,d->name_bytes,4);
  sp133_px_put(p+16,d->bytes,8);sp133_px_copy(p+24,d->digest,64);
  size_t record=g->version==SP133_PM_VERSION?SP133_PW_DATA:SP133_PW_DATA_SCOPED;
  if(g->version==SP133_PM_VERSION_SCOPED){sp133_px_put(p+88,d->owner,8);sp133_px_put(p+96,d->area,4);}
  sp133_px_copy(p+record,d->name,d->name_bytes);at+=record+d->name_bytes;
 }
 for(size_t i=0;i<g->window_count;i++){
  const struct sp133_pm_window *w=&g->windows[i];uint8_t *p=m+at;
  sp133_px_put(p,w->kind,4);sp133_px_put(p+4,w->flags,4);
  sp133_px_put(p+8,(uint32_t)w->x,4);sp133_px_put(p+12,(uint32_t)w->y,4);
  sp133_px_put(p+16,(uint32_t)w->width,4);sp133_px_put(p+20,(uint32_t)w->height,4);
  sp133_px_put(p+24,w->package,8);sp133_px_put(p+32,w->schema,8);sp133_px_put(p+40,w->state_bytes,8);
  sp133_px_copy(p+SP133_PW_WINDOW,w->state,w->state_bytes);at+=SP133_PW_WINDOW+w->state_bytes;
 }
 if(at!=bytes)return PO64_CORRUPT;
 *out=size;return PO64_OK;
}
/* One-pass cursor over manifest, packages, files, crossing record
 * boundaries inside a bounded chunk. Empty files and directories need
 * no data read. Source callbacks may not retain buffers or mutate group. */
struct sp133_px_cursor {
 const struct sp133_pm_group *group;const struct sp133_px_ops *ops;
 const uint8_t *manifest;struct sp133_px_sizes sizes;
 uint64_t at,offset;size_t index;unsigned phase;
};
static inline bool sp133_px_body(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct sp133_px_cursor *s=ctx;
 if(!p||at!=s->at||at>s->sizes.body||n>s->sizes.body-at)return false;
 while(n){
  uint64_t bytes;
  if(s->phase==0)bytes=s->sizes.manifest;
  else if(s->phase==1){
   if(s->index==s->group->package_count){s->phase=2;s->index=0;s->offset=0;continue;}
   bytes=s->group->packages[s->index].bytes;
  }else if(s->phase==2){
   if(s->index==s->group->data_count)return false;
   bytes=s->group->data[s->index].bytes;
  }else return false;
  if(s->offset==bytes){
   if(!s->phase){s->phase=1;s->index=0;}else s->index++;
   s->offset=0;continue;
  }
  if(s->offset>bytes)return false;
  size_t k=bytes-s->offset>n?n:(size_t)(bytes-s->offset);
  if(!s->phase)sp133_px_copy(p,s->manifest+(size_t)s->offset,k);
  else{
   sp133_px_read read=s->phase==1?s->ops->package:s->ops->file;
   if(!read||!read(s->ops->source,s->index,s->offset,p,k))return false;
  }
  s->offset+=k;s->at+=k;p+=k;n-=k;
 }
 return true;
}
/* Stage is never published here. The exact canonical manifest and every
 * payload digest are checked against the signed stage by the real decoder.
 * Caller discards stage and all provisional review buffers on refusal.
 * A valid signature alone cannot make mismatched source bytes exportable. */
static inline enum po64_status sp133_px_export(const struct sp133_pm_group *g,const struct sd64_key *name,
 sp133_pm_provider provider,void *provider_ctx,const struct sp133_px_ops *o,const uint8_t key[32],
 uint8_t *manifest,size_t manifest_bytes,const struct sp133_pw_buffers *review,struct sc133_workspace_manifest *out){
 if(!o||!o->write||!o->readback||!o->sign||!key||!review||!out)return PO64_INVALID;
 if(o->cancelled&&o->cancelled(o->authority))return PO64_CANCELLED;
 struct sp133_px_sizes sizes;enum po64_status rc=sp133_px_encode(g,name,provider,provider_ctx,manifest,manifest_bytes,&sizes);
 if(rc!=PO64_OK)return rc;
 if((g->package_count&&!o->package)||review->manifest==manifest||
    review->manifest_bytes!=sizes.manifest||review->package_count!=g->package_count||
    review->data_count!=g->data_count||review->window_count!=g->window_count)return PO64_INVALID;
 for(size_t i=0;i<g->data_count;i++)if(g->data[i].bytes&&!o->file)return PO64_INVALID;
 struct sp133_px_cursor cursor={.group=g,.ops=o,.manifest=manifest,.sizes=sizes};
 struct sc133_workspace_ops wire={.source=&cursor,.stage=o->stage,.authority=o->authority,
  .body=sp133_px_body,.write=o->write,.readback=o->readback,.sign=o->sign,.cancelled=o->cancelled};
 struct sc133_workspace_manifest m;
 rc=sp133_pw_status(sc133_workspace_export(&wire,sizes.manifest,sizes.body,key,&m));if(rc!=PO64_OK)return rc;
 if(cursor.at!=sizes.body)return PO64_CORRUPT;
 struct sp133_pw_shape expected={.envelope=m,.packages=g->package_count,.data=g->data_count,
  .windows=g->window_count,.name_bytes=name->length,.version=g->version};
 struct sp133_pw_reviewed checked;
 rc=sp133_pw_review(o->readback,o->stage,SC133_HEADER+sizes.body+SC133_PUBLIC_KEY,key,
    &expected,review,provider,provider_ctx,&checked);
 if(rc!=PO64_OK)return rc;
 if(sp133_pm_cmp(manifest,manifest_bytes,review->manifest,review->manifest_bytes))return PO64_CORRUPT;
 if(o->cancelled&&o->cancelled(o->authority))return PO64_CANCELLED;
 *out=m;return PO64_OK;
}
#endif
