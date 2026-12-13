#ifndef STYLEOS_SPACE_RESTORE_133_H
#define STYLEOS_SPACE_RESTORE_133_H
#include <styleos/style_space_explorer_133.h>
/* Exact, immutable bytes owned by the supervisor. No dispatch from parser.
 * Only the admitted personal Explorer provider is supported at present. */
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
struct sp133_restore_item {struct ws_bounds bounds;uint32_t flags;struct sp133_explorer_state state;};
/* Preflight the entire immutable envelope and every provider locator on the
 * newly restricted mount before admitting any process. */
static inline enum po64_status sp133_restore_plan(struct po64_service *fs,struct sp133_restore_bytes *b,struct sp133_restore_item *out,size_t cap,size_t *count){
 if(!fs||!b||!out||!count||b->received!=b->bytes||!fs->namespace_root||!fs->namespace_account)return PO64_INVALID;
 struct sp133_manifest m;enum po64_status rc=sp133_verify(sp133_restore_reader,b,b->bytes,&m);if(rc!=PO64_OK)return rc;
 if(!m.count||m.count>cap)return PO64_FULL;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 for(size_t i=0;i<m.count;i++){
  struct sp133_window w;rc=sp133_window_at(sp133_restore_reader,b,b->bytes,i,&w);if(rc!=PO64_OK)return rc;
  if(w.runtime!=SP133_NATIVE||w.schema!=1||w.id_bytes!=20||w.state_bytes!=SP133_EXPLORER_BYTES||w.flags&SP133_MAXIMIZED||
     w.width>8192||w.height>8192||w.x< -8192||w.x>8192||w.y< -8192||w.y>8192)return PO64_DENIED;
  const uint8_t *id=b->data+w.id_at,*p=b->data+w.state_at;
  for(unsigned j=0;j<20;j++)if(id[j]!=(uint8_t)"org.styleos.explorer"[j])return PO64_DENIED;
  for(unsigned j=0;j<8;j++)if(p[j]!=(uint8_t)"STYEXSP1"[j])return PO64_INVALID;
  if(sp133_explorer_get(p+8)!=fs->namespace_account||sp133_explorer_get(p+16)!=fs->namespace_root||sp133_explorer_get(p+24)!=fs->namespace_root)return PO64_DENIED;
  struct po132_route route;rc=po132_directory_route(fs,s,fs->namespace_root,sp133_explorer_get(p+32),0,&route);if(rc!=PO64_OK)return rc;
  if(route.depth!=sp133_explorer_get(p+40))return PO64_STALE;
  for(unsigned j=0;j<32;j++)if(route.proof[j]!=p[48+j])return PO64_STALE;
  out[i]=(struct sp133_restore_item){.bounds={w.x,w.y,w.width,w.height},.flags=w.flags};
  for(unsigned j=0;j<SP133_EXPLORER_BYTES;j++)out[i].state.bytes[j]=p[j];
 }
 *count=(size_t)m.count;return PO64_OK;
}
#endif
