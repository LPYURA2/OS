#ifndef STYLEOS_SPACE_PORTABLE_SOURCE_133_H
#define STYLEOS_SPACE_PORTABLE_SOURCE_133_H
#include <styleos/style_space_portable_manifest_133.h>
#include <styleos/style_space_package_133.h>
/* Bind a proposed portable group to one immutable saved STYSPC01 snapshot
 * already read by the authenticated catalog supervisor. The caller owns
 * the exact row/revision/session binding, all exclusive buffers and the
 * selected data/package inventory. No remount, admission, write or launch.
 * A local checkpoint is NOT automatically a portable provider state. */
typedef enum po64_status (*sp133_ps_convert_review)(void *,const struct sp133_pm_group *,
 const struct sp133_pm_package *,const struct sp133_pm_window *,uint64_t,const uint8_t *,size_t);
static inline enum po64_status sp133_ps_shape_only(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 (void)ctx;(void)g;(void)p;(void)w;return PO64_OK;
}
/* This structural callback is internal only; never use its result as
 * portable provider approval. Every package window must subsequently
 * pass the explicit source conversion review. */
static inline enum po64_status sp133_ps_bind(struct po64_service *fs,struct po64_snapshot s,
 struct sp133_restore_bytes *local,const struct sp133_pm_group *g,
 uint8_t *scratch,size_t cap,sp133_ps_convert_review review,void *ctx,
 struct sp133_manifest *out){
 if(!fs||!local||!local->data||local->received!=local->bytes||!out||(!scratch&&cap))return PO64_INVALID;
 if(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session)return PO64_DENIED;
 if(!po64_snapshot_available(fs,s))return PO64_STALE;
 struct sp133_manifest m;
 enum po64_status rc=sp133_verify(sp133_restore_reader,local,local->bytes,&m);if(rc!=PO64_OK)return rc;
 rc=sp133_pm_review(g,sp133_ps_shape_only,0);if(rc!=PO64_OK)return rc;
 if(m.count!=g->window_count)return PO64_INVALID;
 /* Prove the entire source/portable correspondence before provider calls.
  * The same package may be referenced by multiple ordered source windows. */
 for(size_t i=0;i<g->window_count;i++){
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,local,local->bytes,i,&w);if(rc!=PO64_OK)return rc;
  const struct sp133_pm_window *v=&g->windows[i];
  const uint8_t *id=local->data+w.id_at,*state=local->data+w.state_at;
  if(w.runtime!=SP133_NATIVE||w.flags!=v->flags||w.x!=v->x||w.y!=v->y||
     w.width!=v->width||w.height!=v->height||!w.schema)return PO64_DENIED;
  if(v->kind==SP133_PM_EXPLORER){
   if(w.schema!=1||w.id_bytes!=20||sp133_pm_cmp(id,20,(const uint8_t *)"org.styleos.explorer",20))return PO64_DENIED;
   size_t needed=0;
   rc=sp133_explorer_portable_export(fs,s,state,(size_t)w.state_bytes,0,0,&needed);if(rc!=PO64_OK)return rc;
   if(needed!=v->state_bytes)return PO64_STALE;
   if(needed>cap||(!scratch&&needed))return PO64_FULL;
   if(needed){
    size_t written=0;
    rc=sp133_explorer_portable_export(fs,s,state,(size_t)w.state_bytes,scratch,cap,&written);if(rc!=PO64_OK)return rc;
    if(written!=needed||sp133_pm_cmp(scratch,needed,v->state,v->state_bytes))return PO64_STALE;
   }
  }else{
   struct nas133_entry e;struct nas133_binding actor={0};
   if(!review||!sp133_package_decode(id,(size_t)w.id_bytes,actor,&e))return PO64_DENIED;
   const struct sp133_pm_package *p=&g->packages[v->package-1];
   if(e.bytes!=p->bytes||sp133_pm_cmp(e.sha,32,p->digest,32))return PO64_STALE;
  }
 }
 for(size_t i=0;i<g->window_count;i++){
  const struct sp133_pm_window *v=&g->windows[i];if(v->kind!=SP133_PM_PACKAGE)continue;
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,local,local->bytes,i,&w);if(rc!=PO64_OK)return rc;
  rc=review(ctx,g,&g->packages[v->package-1],v,w.schema,local->data+w.state_at,(size_t)w.state_bytes);
  if(rc!=PO64_OK)return rc;
 }
 if(!po64_snapshot_available(fs,s))return PO64_STALE;
 *out=m;return PO64_OK;
}
#endif
