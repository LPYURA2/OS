#ifndef STYLEOS_SPACE_RESTORE_133_H
#define STYLEOS_SPACE_RESTORE_133_H
#include <styleos/style_space_explorer_133.h>
/* Exact, immutable bytes owned by the supervisor. No dispatch from parser. */
struct sp133_restore_bytes {uint8_t *data;size_t bytes,received;};
static inline bool sp133_restore_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct sp133_restore_bytes *b=ctx;
 if(!b||at!=b->received||at>b->bytes||n>b->bytes-at)return false;
 for(size_t i=0;i<n;i++)b->data[at+i]=p[i];
 b->received+=n;return true;
}
static inline bool sp133_restore_reader(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct sp133_restore_bytes *b=ctx;
 if(!b||at>b->received||n>b->received-at)return false;
 for(size_t i=0;i<n;i++)p[i]=b->data[at+i];
 return true;
}
/* A trusted provider is selected by exact runtime, identity and schema, never
 * by an executable path or an address read from a snapshot. Validation is
 * read-only; it must not admit tasks or mint rights. A plan borrows state
 * bytes from the immutable envelope, which must outlive the whole restore. */
typedef enum po64_status (*sp133_state_validate)(void *,struct po64_service *,struct po64_snapshot,const uint8_t *,size_t);
struct sp133_restore_provider {
 uint32_t runtime;const uint8_t *identity;size_t identity_bytes;uint64_t schema;
 sp133_state_validate validate;void *context;
};
struct sp133_restore_item {
 struct ws_bounds bounds;uint32_t flags;size_t provider;uint64_t schema;
 const uint8_t *state;size_t state_bytes;
};
static inline enum po64_status sp133_restore_plan_registered(struct po64_service *fs,struct sp133_restore_bytes *b,
 const struct sp133_restore_provider *providers,size_t provider_count,struct sp133_restore_item *out,size_t cap,size_t *count){
 if(!fs||!b||!b->data||!out||!count||!providers||!provider_count||b->received!=b->bytes||!fs->namespace_root||!fs->namespace_account)return PO64_INVALID;
 for(size_t j=0;j<provider_count;j++)if(!providers[j].identity||!providers[j].identity_bytes||!providers[j].validate)return PO64_INVALID;
 struct sp133_manifest m;enum po64_status rc=sp133_verify(sp133_restore_reader,b,b->bytes,&m);if(rc!=PO64_OK)return rc;
 if(!m.count||m.count>cap)return PO64_FULL;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 /* No launch from provisional output. First resolve every record, then
  * validate provider bytes. An unsupported later record cannot admit an
  * earlier one. Caller publishes/dispatches only after the whole plan OK. */
 for(size_t i=0;i<m.count;i++){
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,b,b->bytes,i,&w);if(rc!=PO64_OK)return rc;
  if(w.flags&SP133_MAXIMIZED||w.width>8192||w.height>8192||w.x< -8192||w.x>8192||w.y< -8192||w.y>8192)return PO64_DENIED;
  size_t match=provider_count;
  for(size_t j=0;j<provider_count;j++){
   const struct sp133_restore_provider *p=&providers[j];
   if(p->runtime!=w.runtime||p->schema!=w.schema||p->identity_bytes!=w.id_bytes)continue;
   size_t k=0;while(k<p->identity_bytes&&p->identity[k]==b->data[w.id_at+k])++k;
   if(k!=p->identity_bytes)continue;
   if(match!=provider_count)return PO64_INVALID;
   match=j;
  }
  if(match==provider_count)return PO64_DENIED;
  out[i]=(struct sp133_restore_item){.bounds={w.x,w.y,w.width,w.height},.flags=w.flags,
   .provider=match,.schema=w.schema,.state=b->data+w.state_at,.state_bytes=(size_t)w.state_bytes};
 }
 for(size_t i=0;i<m.count;i++){
  const struct sp133_restore_provider *p=&providers[out[i].provider];
  rc=p->validate(p->context,fs,s,out[i].state,out[i].state_bytes);if(rc!=PO64_OK)return rc;
 }
 *count=(size_t)m.count;return PO64_OK;
}
static inline enum po64_status sp133_explorer_validate_saved(void *ctx,struct po64_service *fs,struct po64_snapshot s,const uint8_t *p,size_t bytes){
 (void)ctx;if(bytes!=SP133_EXPLORER_BYTES)return PO64_DENIED;
 for(unsigned j=0;j<8;j++)if(p[j]!=(uint8_t)"STYEXSP1"[j])return PO64_INVALID;
 if(sp133_explorer_get(p+8)!=fs->namespace_account||sp133_explorer_get(p+16)!=fs->namespace_root||sp133_explorer_get(p+24)!=fs->namespace_root)return PO64_DENIED;
 struct po132_route route;enum po64_status rc=po132_directory_route(fs,s,fs->namespace_root,sp133_explorer_get(p+32),0,&route);if(rc!=PO64_OK)return rc;
 if(route.depth!=sp133_explorer_get(p+40))return PO64_STALE;
 for(unsigned j=0;j<32;j++)if(route.proof[j]!=p[48+j])return PO64_STALE;
 return PO64_OK;
}
/* Production currently admits only the existing Explorer provider. Adding
 * another entry requires a real admission/apply adapter, not just a schema. */
static inline enum po64_status sp133_restore_plan(struct po64_service *fs,struct sp133_restore_bytes *b,struct sp133_restore_item *out,size_t cap,size_t *count){
 const struct sp133_restore_provider provider={.runtime=SP133_NATIVE,.identity=(const uint8_t *)"org.styleos.explorer",.identity_bytes=20,.schema=1,.validate=sp133_explorer_validate_saved};
 return sp133_restore_plan_registered(fs,b,&provider,1,out,cap,count);
}
#endif
