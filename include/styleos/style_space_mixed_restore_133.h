#ifndef STYLEOS_SPACE_MIXED_RESTORE_133_H
#define STYLEOS_SPACE_MIXED_RESTORE_133_H
#include <styleos/style_space_restore_133.h>
#include <styleos/style_space_package_133.h>
/* All records and local Explorer locators are validated before the package
 * reviews. A review may remount; it must return to the same authenticated
 * profile and sequence, and must never dispatch or admit a process. */
struct sp133_mixed_item {struct sp133_restore_item view;struct sp133_package_id identity;struct nas133_entry package;};
typedef enum po64_status (*sp133_mixed_review)(void *,const struct nas133_entry *);
static inline enum po64_status sp133_mixed_restore_plan(struct po64_service *fs,const struct usr_runtime *u,
 struct sp133_restore_bytes *b,struct sp133_mixed_item *out,size_t cap,size_t *count,sp133_mixed_review review,void *context){
 if(!fs||!u||!b||!b->data||b->received!=b->bytes||!out||!count||!review)return PO64_INVALID;
 struct sp133_catalog_binding actor;enum po64_status rc=sp133_catalog_bind(fs,u,&actor);if(rc!=PO64_OK)return rc;
 struct sp133_manifest m;rc=sp133_verify(sp133_restore_reader,b,b->bytes,&m);if(rc!=PO64_OK)return rc;
 if(!m.count||m.count>cap)return PO64_FULL;
 struct po64_snapshot snapshot;rc=po64_snapshot(fs,&snapshot);if(rc!=PO64_OK)return rc;
 for(size_t i=0;i<m.count;i++){
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,b,b->bytes,i,&w);if(rc!=PO64_OK)return rc;
  if(w.runtime!=SP133_NATIVE||!w.schema||(w.flags&SP133_MAXIMIZED)||w.width>8192||w.height>8192||w.x< -8192||w.x>8192||w.y< -8192||w.y>8192)return PO64_DENIED;
  struct sp133_mixed_item v={.view={.bounds={w.x,w.y,w.width,w.height},.flags=w.flags,.schema=w.schema,.state=b->data+w.state_at,.state_bytes=(size_t)w.state_bytes}};
  const uint8_t *id=b->data+w.id_at;bool explorer=w.id_bytes==20;
  for(size_t j=0;explorer&&j<20;j++)if(id[j]!=(uint8_t)"org.styleos.explorer"[j])explorer=false;
  if(explorer){if(w.schema!=1)return PO64_DENIED;
   rc=sp133_explorer_validate_saved(0,fs,snapshot,v.view.state,v.view.state_bytes);if(rc!=PO64_OK)return rc;
  }else{
   if(!sp133_package_decode(id,(size_t)w.id_bytes,(struct nas133_binding){actor.account,actor.profile,actor.epoch,actor.session},&v.package))return PO64_DENIED;
   if(!sp133_package_encode(&v.package,&v.identity))return PO64_INVALID;
   v.view.provider=1;
  }
  out[i]=v;
 }
 for(size_t i=0;i<m.count;i++)if(out[i].view.provider){
  rc=review(context,&out[i].package);if(rc!=PO64_OK)return rc;
  struct sp133_catalog_binding current;struct po64_snapshot after;
  if(sp133_catalog_bind(fs,u,&current)!=PO64_OK||current.account!=actor.account||current.profile!=actor.profile||current.session!=actor.session||current.epoch!=actor.epoch||po64_snapshot(fs,&after)!=PO64_OK||after.sequence!=snapshot.sequence)return PO64_STALE;
 }
 *count=(size_t)m.count;return PO64_OK;
}
#endif
