#ifndef STYLEOS_SPACE_EXCHANGE_133_H
#define STYLEOS_SPACE_EXCHANGE_133_H
#include <styleos/style_space_package_133.h>
/* Serialized supervisor-owned logical state exchange, no application code
 * runs here. All caller identities come from authenticated continuations;
 * all byte spans are private/disjoint supervisor buffers. Begin is trusted,
 * never callable by an application. One request per exact live owner. */
enum sp133_exchange_mode {SP133_CAPTURE=1,SP133_APPLY=2};
enum sp133_exchange_phase {SP133_PENDING,SP133_QUERIED,SP133_COMPLETE,SP133_REFUSED};
struct sp133_exchange {
 struct sp133_exchange *next;struct nas133_live_call owner;struct sp133_package_id package;
 uint64_t id,schema;size_t bytes,copied;uint8_t *data;
 enum sp133_exchange_mode mode;enum sp133_exchange_phase phase;
};
struct sp133_exchanges {struct sp133_exchange *head;uint64_t serial;struct nas133_job_memory memory;};
struct sp133_exchange_info {uint64_t id,schema;size_t bytes;enum sp133_exchange_mode mode;};
static inline bool sp133_exchange_owner(const struct nas133_live_call *a,const struct nas133_live_call *b){
 return a&&b&&a->pid==b->pid&&a->handle==b->handle&&a->root==b->root&&a->epoch==b->epoch;
}
static inline bool sp133_exchange_package(const struct sp133_package_id *a,const struct sp133_package_id *b){
 for(size_t i=0;i<sizeof a->bytes;i++)if(a->bytes[i]!=b->bytes[i])return false;
 return true;
}
static inline bool sp133_exchange_live(const struct po64_service *fs,const struct usr_runtime *u,const struct sp133_exchange *r){
 struct nas133_entry e;struct sp133_package_id p;
 return nas133_live_entry(fs,u,&r->owner,&e)&&sp133_package_encode(&e,&p)&&sp133_exchange_package(&p,&r->package);
}
static inline void sp133_exchange_wipe(struct sp133_exchanges *q,void *ptr,size_t bytes){
 volatile uint8_t *p=ptr;for(size_t i=0;i<bytes;i++)p[i]=0;
 q->memory.release(q->memory.ctx,ptr,bytes);
}
static inline void sp133_exchange_remove(struct sp133_exchanges *q,struct sp133_exchange **link){
 struct sp133_exchange *r=*link;*link=r->next;
 if(r->data)sp133_exchange_wipe(q,r->data,r->bytes);
 sp133_exchange_wipe(q,r,sizeof *r);
}
static inline size_t sp133_exchange_reconcile(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u){
 size_t count=0;if(!q)return 0;
 for(struct sp133_exchange **link=&q->head;*link;){
  if(!sp133_exchange_live(fs,u,*link)){sp133_exchange_remove(q,link);count++;}else link=&(*link)->next;
 }return count;
}
static inline bool sp133_exchange_cancel(struct sp133_exchanges *q,uint64_t id){
 if(!q||!id)return false;
 for(struct sp133_exchange **link=&q->head;*link;link=&(*link)->next)if((*link)->id==id){sp133_exchange_remove(q,link);return true;}
 return false;
}
static inline enum po64_status sp133_exchange_begin(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,enum sp133_exchange_mode mode,const struct sp133_package_id *expected,
 uint64_t schema,const uint8_t *data,size_t bytes,uint64_t *id){
 if(!q||!id||!q->memory.allocate||!q->memory.release||q->serial==UINT64_MAX)return PO64_INVALID;
 if(mode==SP133_CAPTURE){if(expected||schema||data||bytes)return PO64_INVALID;}
 else if(mode!=SP133_APPLY||!expected||!schema||(bytes&&!data))return PO64_INVALID;
 struct nas133_entry e;struct sp133_package_id p;
 if(!nas133_live_entry(fs,u,owner,&e)||!sp133_package_encode(&e,&p)||(expected&&!sp133_exchange_package(&p,expected)))return PO64_DENIED;
 for(struct sp133_exchange *r=q->head;r;r=r->next)if(sp133_exchange_owner(owner,&r->owner))return PO64_BUSY;
 struct sp133_exchange *r=q->memory.allocate(q->memory.ctx,sizeof *r);if(!r)return PO64_FULL;
 *r=(struct sp133_exchange){.owner=*owner,.package=p,.mode=mode,.schema=schema,.bytes=bytes};
 if(bytes){r->data=q->memory.allocate(q->memory.ctx,bytes);if(!r->data){sp133_exchange_wipe(q,r,sizeof *r);return PO64_FULL;}
  for(size_t i=0;i<bytes;i++)r->data[i]=data[i];}
 r->id=++q->serial;r->next=q->head;q->head=r;*id=r->id;return PO64_OK;
}
static inline struct sp133_exchange *sp133_exchange_find(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,uint64_t id){
 if(!q||!owner)return 0;
 for(struct sp133_exchange *r=q->head;r;r=r->next)if((!id||id==r->id)&&sp133_exchange_owner(owner,&r->owner)&&sp133_exchange_live(fs,u,r))return r;
 return 0;
}
static inline enum po64_status sp133_exchange_query(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,struct sp133_exchange_info *out){
 if(!out)return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,0);if(!r||r->phase>=SP133_COMPLETE)return PO64_STALE;
 r->phase=SP133_QUERIED;*out=(struct sp133_exchange_info){r->id,r->schema,r->bytes,r->mode};return PO64_OK;
}
static inline enum po64_status sp133_exchange_submit(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,uint64_t id,uint64_t schema,const uint8_t *data,size_t bytes){
 if(!id||!schema||(bytes&&!data))return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,id);if(!r||r->mode!=SP133_CAPTURE||r->phase!=SP133_QUERIED)return PO64_STALE;
 uint8_t *copy=bytes?q->memory.allocate(q->memory.ctx,bytes):0;if(bytes&&!copy)return PO64_FULL;
 for(size_t i=0;i<bytes;i++)copy[i]=data[i];
 r->data=copy;r->schema=schema;r->bytes=bytes;r->phase=SP133_COMPLETE;return PO64_OK;
}
/* Apply only to the freshly admitted exact owner. The trusted continuation
 * validates the destination before calling and copies it out before return.
 * Sequential reads avoid acknowledgement of a partially received payload. */
static inline enum po64_status sp133_exchange_read(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,uint64_t id,size_t offset,uint8_t *out,size_t bytes){
 if(!id||!out||!bytes)return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,id);
 if(!r||r->mode!=SP133_APPLY||r->phase!=SP133_QUERIED)return PO64_STALE;
 if(offset!=r->copied||offset>r->bytes||bytes>r->bytes-offset)return PO64_INVALID;
 for(size_t i=0;i<bytes;i++)out[i]=r->data[offset+i];
 r->copied+=bytes;return PO64_OK;
}
static inline enum po64_status sp133_exchange_reply(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,uint64_t id,bool applied){
 if(!id)return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,id);if(!r||r->phase!=SP133_QUERIED)return PO64_STALE;
 if(applied&&(r->mode!=SP133_APPLY||r->copied!=r->bytes))return PO64_INVALID;
 r->phase=applied?SP133_COMPLETE:SP133_REFUSED;return PO64_OK;
}
/* Trusted supervisor borrows immutable bytes until cancellation/reconcile.
 * Completed requests are not durable commits; all owners and geometry must
 * still be checked in the workspace transaction. Apply OK is app consent,
 * not a proof of arbitrary app semantics. */
static inline enum po64_status sp133_exchange_result(struct sp133_exchanges *q,const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *owner,uint64_t id,struct sp133_live_state *out){
 if(!id||!out)return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,id);if(!r)return PO64_STALE;
 if(r->phase==SP133_REFUSED)return PO64_CANCELLED;
 if(r->phase!=SP133_COMPLETE)return PO64_BUSY;
 *out=(struct sp133_live_state){.identity=r->package.bytes,.identity_bytes=sizeof r->package.bytes,.schema=r->schema,.state=r->data,.state_bytes=r->bytes};return PO64_OK;
}
#endif
