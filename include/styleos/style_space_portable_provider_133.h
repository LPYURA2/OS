#ifndef STYLEOS_SPACE_PORTABLE_PROVIDER_133_H
#define STYLEOS_SPACE_PORTABLE_PROVIDER_133_H
#include <styleos/style_space_portable_manifest_133.h>
#include "../../sdk/native/include/styleos/space_portable_v1.h"
/* Shared provider for declared self-contained logical state. Independent of
 * title, signer, installer source and package digest. Exact package bytes
 * and immutable saved row are separately checked by the catalog bridge.
 * State is untrusted input to the receiving app; never interpret it as an
 * address, permission, dependency, or instruction to the supervisor. */
typedef enum po64_status (*sp133_pp_ref_visit)(void *,unsigned,const uint8_t *,size_t);
/* Walk only the explicitly declared envelope, never an opaque app payload. */
static inline enum po64_status sp133_pp_refs(uint64_t schema,const uint8_t *state,size_t bytes,
 sp133_pp_ref_visit visit,void *ctx){
 if(!sty_space_portable_schema_valid(schema))return PO64_DENIED;
 if(bytes&&!state)return PO64_INVALID;
 if(!(schema&STY_SPACE_REFS_FLAG))return PO64_OK;
 struct sty_space_refs r;
 if(!sty_space_refs_begin(state,bytes,&r))return PO64_INVALID;
 while(r.remaining){
  const uint8_t *path;size_t n;unsigned area;
  if(!sty_space_refs_next_scoped(&r,&area,&path,&n))return PO64_INVALID;
  enum po64_status rc=sp133_portable_path_check(path,n);if(rc!=PO64_OK)return rc;
  if(visit){rc=visit(ctx,area,path,n);if(rc!=PO64_OK)return rc;}
 }
 return PO64_OK;
}
/* Only the explicit STYREF03 section can request additional packages. */
typedef enum po64_status (*sp133_pp_dep_visit)(void *,const struct sp133_pm_package *);
static inline enum po64_status sp133_pp_dependencies(uint64_t schema,const uint8_t *state,size_t bytes,
 sp133_pp_dep_visit visit,void *ctx){
 if(!sty_space_portable_schema_valid(schema))return PO64_DENIED;
 if(bytes&&!state)return PO64_INVALID;
 if(!(schema&STY_SPACE_REFS_FLAG))return PO64_OK;
 struct sty_space_refs r;
 if(!sty_space_refs_begin(state,bytes,&r))return PO64_INVALID;
 for(uint32_t i=0;i<r.dependency_count;i++){
  const uint8_t *digest;struct sp133_pm_package p;
  if(!sty_space_refs_dep_at(&r,i,&digest,&p.bytes)||!styleos_package_size_valid(p.bytes)||
     sp133_pm_zero(digest,32))return PO64_INVALID;
  for(unsigned j=0;j<32;j++)p.digest[j]=digest[j];
  if(visit){enum po64_status rc=visit(ctx,&p);if(rc!=PO64_OK)return rc;}
 }
 return PO64_OK;
}
static inline enum po64_status sp133_pp_require_dependency(void *ctx,const struct sp133_pm_package *p){
 const struct sp133_pm_group *g=ctx;
 size_t lo=0,hi=g->package_count;
 while(lo<hi){size_t mid=lo+(hi-lo)/2;if(sp133_pm_cmp(g->packages[mid].digest,32,p->digest,32)<0)lo=mid+1;else hi=mid;}
 if(lo==g->package_count||sp133_pm_cmp(g->packages[lo].digest,32,p->digest,32)||
    g->packages[lo].bytes!=p->bytes)return PO64_DENIED;
 return PO64_OK;
}
/* Resolve only canonical inventory rows in the declared owner/area. */
struct sp133_pp_scope {const struct sp133_pm_group *group;uint64_t owner;};
static inline enum po64_status sp133_pp_require(void *ctx,unsigned area,const uint8_t *path,size_t bytes){
 const struct sp133_pp_scope *scope=ctx;const struct sp133_pm_group *g=scope->group;
 uint64_t owner=area?scope->owner:0,parent=0;
 if(area&&!owner)return PO64_DENIED;
 for(size_t at=0;at<bytes;){
  size_t n=(size_t)path[at]|((size_t)path[at+1]<<8);at+=2;
  size_t i=0;
  for(;i<g->data_count;i++){
   const struct sp133_pm_data *d=&g->data[i];
   if(d->owner==owner&&d->area==area&&!sp133_pm_data_cmp(d,parent,path+at,n))break;
  }
  if(i==g->data_count)return PO64_DENIED;
  at+=n;
  if(g->data[i].kind!=(at==bytes?SD64_FILE:SD64_DIRECTORY))return PO64_DENIED;
  parent=i+1;
 }
 return PO64_OK;
}
static inline enum po64_status sp133_pp_convert(void *ctx,const struct sp133_pm_package *p,
 uint64_t schema,const uint8_t *state,size_t bytes,uint64_t *out_schema,const uint8_t **out,size_t *n){
 (void)ctx;
 if(!p||!styleos_package_size_valid(p->bytes)||!out_schema||!out||!n||(bytes&&!state))return PO64_INVALID;
 enum po64_status rc=sp133_pp_refs(schema,state,bytes,0,0);if(rc!=PO64_OK)return rc;
 rc=sp133_pp_dependencies(schema,state,bytes,0,0);if(rc!=PO64_OK)return rc;
 *out_schema=schema;*out=state;*n=bytes;return PO64_OK;
}
static inline enum po64_status sp133_pp_provider(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 (void)ctx;
 if(!g||!p||!w||!g->packages||w->kind!=SP133_PM_PACKAGE||!w->package||w->package>g->package_count||
    p!=&g->packages[w->package-1]||!styleos_package_size_valid(p->bytes)||(w->state_bytes&&!w->state))return PO64_INVALID;
 struct sp133_pp_scope scope={g,w->package};
 enum po64_status rc=sp133_pp_dependencies(w->schema,w->state,w->state_bytes,sp133_pp_require_dependency,(void *)g);
 if(rc!=PO64_OK)return rc;
 return sp133_pp_refs(w->schema,w->state,w->state_bytes,sp133_pp_require,&scope);
}
/* Extra packages require an explicit dependency declaration. */
struct sp133_pp_dep_match {const struct sp133_pm_package *p;bool found;};
static inline enum po64_status sp133_pp_match_dependency(void *ctx,const struct sp133_pm_package *p){
 struct sp133_pp_dep_match *m=ctx;
 if(m->p->bytes==p->bytes&&!sp133_pm_cmp(m->p->digest,32,p->digest,32))m->found=true;
 return PO64_OK;
}
static inline enum po64_status sp133_pp_closure(const struct sp133_pm_group *g){
 enum po64_status rc=sp133_pm_review(g,sp133_pp_provider,0);if(rc!=PO64_OK)return rc;
 for(size_t i=0;i<g->package_count;i++){
  struct sp133_pp_dep_match m={.p=&g->packages[i]};
  for(size_t j=0;j<g->window_count&&!m.found;j++){
   const struct sp133_pm_window *w=&g->windows[j];if(w->kind!=SP133_PM_PACKAGE)continue;
   if(w->package==i+1){m.found=true;break;}
   rc=sp133_pp_dependencies(w->schema,w->state,w->state_bytes,sp133_pp_match_dependency,&m);
   if(rc!=PO64_OK)return rc;
  }
  if(!m.found)return PO64_DENIED;
 }
 return PO64_OK;
}
static inline enum po64_status sp133_pp_review(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w,uint64_t schema,const uint8_t *state,size_t bytes){
 enum po64_status rc=sp133_pp_provider(ctx,g,p,w);if(rc!=PO64_OK)return rc;
 if((bytes&&!state)||schema!=w->schema||bytes!=w->state_bytes||sp133_pm_cmp(state,bytes,w->state,w->state_bytes))return PO64_STALE;
 return PO64_OK;
}
static inline enum po64_status sp133_pp_localize(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w,uint64_t *schema,const uint8_t **state,size_t *bytes){
 if(!schema||!state||!bytes)return PO64_INVALID;
 enum po64_status rc=sp133_pp_provider(ctx,g,p,w);if(rc!=PO64_OK)return rc;
 *schema=w->schema;*state=w->state;*bytes=w->state_bytes;return PO64_OK;
}
#endif
