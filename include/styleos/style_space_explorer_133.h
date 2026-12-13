#ifndef STYLEOS_STYLE_SPACE_EXPLORER_133_H
#define STYLEOS_STYLE_SPACE_EXPLORER_133_H
#include <styleos/style_space_live_133.h>
#include <styleos/explorer_contexts_133.h>
/* Local workspace schema 1. Canonical little-endian personal directory
 * locator, not a parked process, mount, grant or preference-write receipt.
 * Shared/removable media need a durable volume identity before cold restore;
 * fail closed for now. Caller supplies one separate buffer per chosen window. */
enum { SP133_EXPLORER_BYTES=80 };
struct sp133_explorer_state { uint8_t bytes[SP133_EXPLORER_BYTES]; };
static inline void sp133_explorer_put(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(8*i));}
static inline uint64_t sp133_explorer_get(const uint8_t *p){uint64_t n=0;for(unsigned i=0;i<8;i++)n|=(uint64_t)p[i]<<(8*i);return n;}
static inline enum po64_status sp133_explorer_capture(struct ex112_queue *q,const struct nwc_task *t,
 struct sp133_explorer_state *buffer,struct sp133_live_state *out){
 if(!q||!t||!buffer||!out)return PO64_INVALID;
 const struct nf85_owner o=q->scope.owner;
 if(t->pid!=o.pid||t->generation!=o.handle||t->root!=o.root||t->session_id!=o.session)return PO64_DENIED;
 struct ex132_park p={0};enum po64_status rc=ex133_context_capture(q,&p);if(rc!=PO64_OK)return rc;
 if(p.volume_slot||p.volume_identity||p.path.root!=p.profile)return PO64_DENIED;
 struct sp133_explorer_state v={0};
 const uint8_t *magic=(const uint8_t *)"STYEXSP1";
 for(unsigned i=0;i<8;i++)v.bytes[i]=magic[i];
 sp133_explorer_put(v.bytes+8,p.account);sp133_explorer_put(v.bytes+16,p.profile);
 sp133_explorer_put(v.bytes+24,p.path.root);sp133_explorer_put(v.bytes+32,p.path.current);sp133_explorer_put(v.bytes+40,p.path.depth);
 for(unsigned i=0;i<32;i++)v.bytes[48+i]=p.path.proof[i];
 *buffer=v;
 *out=(struct sp133_live_state){.identity=(const uint8_t *)"org.styleos.explorer",.identity_bytes=20,.schema=1,.state=buffer->bytes,.state_bytes=sizeof buffer->bytes};
 return PO64_OK;
}
/* One admitted Explorer window and caller-owned state storage. The general
 * workspace collector can route each window to its own provider instance. */
struct sp133_explorer_provider_context {struct ex112_queue *queue;struct sp133_explorer_state *buffer;};
static inline enum po64_status sp133_explorer_provider(void *ctx,const struct nwc_task *t,struct sp133_live_state *out){
 struct sp133_explorer_provider_context *p=ctx;
 return p?sp133_explorer_capture(p->queue,t,p->buffer,out):PO64_INVALID;
}
/* Only after fresh normal Explorer admission. Never obtain access from
 * the locator: reconstruct transient fields solely from the new queue. */
static inline enum po64_status sp133_explorer_restore(struct ex112_queue *q,uint64_t schema,const uint8_t *bytes,size_t n){
 if(!q||!bytes||schema!=1||n!=SP133_EXPLORER_BYTES)return PO64_INVALID;
 const uint8_t *magic=(const uint8_t *)"STYEXSP1";
 for(unsigned i=0;i<8;i++)if(bytes[i]!=magic[i])return PO64_INVALID;
 if(!q->scope.active||!q->scope.fs)return PO64_DENIED;
 uint64_t account=sp133_explorer_get(bytes+8),profile=sp133_explorer_get(bytes+16);
 struct ex132_park p={.owner=q->scope.owner,.account=account,.profile=profile,
  .path={.root=sp133_explorer_get(bytes+24),.current=sp133_explorer_get(bytes+32),.depth=sp133_explorer_get(bytes+40)},
  .edit_allowed=q->scope.edit_allowed,.selected_edit=q->scope.edit_allowed};
 if(!account||!profile||p.path.root!=profile)return PO64_INVALID;
 if(q->scope.fs->namespace_account!=account||q->scope.fs->namespace_root!=profile)return PO64_DENIED;
 for(unsigned i=0;i<32;i++)p.path.proof[i]=bytes[48+i];
 return ex132_restore(q,&p);
}
#endif
