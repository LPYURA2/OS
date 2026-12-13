#ifndef STYLEOS_SPACE_WIRE_133_H
#define STYLEOS_SPACE_WIRE_133_H
#include <styleos/style_space_exchange_133.h>
#include "../../sdk/native/include/styleos/space_wire_v1.h"
_Static_assert((int)STY_SPACE_OK==(int)PO64_OK&&(int)STY_SPACE_END==(int)PO64_END,"Space status ABI");
/* Serialized trusted transport. The callback validates a private span if
 * buffer is NULL, otherwise copies exactly that span. It cannot dispatch,
 * mutate the exchange, or retain buffer pointers. No storage IO here. */
struct sp133_wire_memory {void *ctx;bool (*access)(void *,uint64_t,void *,size_t,bool);};
static inline enum po64_status sp133_wire_call(struct sp133_exchanges *q,const struct po64_service *fs,
 const struct usr_runtime *u,const struct nas133_live_call *owner,struct sp133_wire_memory m,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value){
 if(!value)return PO64_INVALID;
 *value=0;
 if(!q||!fs||!u||!owner||!m.access||!q->memory.allocate||!q->memory.release)return PO64_INVALID;
 if(op==STY_SPACE_QUERY){
  if(token||size!=sizeof(struct sty_space_info)||!sty_space_span(address,size))return PO64_INVALID;
  struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,0);
  if(!r||r->phase>=SP133_COMPLETE)return PO64_STALE;
  struct sty_space_info info={STY_SPACE_VERSION,r->id,r->mode,r->schema,r->bytes};
  if(!sty_space_info_valid(&info)||!m.access(m.ctx,address,0,sizeof info,true)||!m.access(m.ctx,address,&info,sizeof info,true))return PO64_INVALID;
  r->phase=SP133_QUERIED;*value=r->id;return PO64_OK;
 }
 if(op==STY_SPACE_REPLY)return token&&address<=1&&!size?sp133_exchange_reply(q,fs,u,owner,token,address==1):PO64_INVALID;
 if(op!=STY_SPACE_SUBMIT&&op!=STY_SPACE_READ)return PO64_INVALID;
 if(!token||size!=sizeof(struct sty_space_transfer)||!sty_space_span(address,size))return PO64_INVALID;
 struct sp133_exchange *r=sp133_exchange_find(q,fs,u,owner,token);
 bool read=op==STY_SPACE_READ;
 if(!r||r->phase!=SP133_QUERIED||r->mode!=(read?SP133_APPLY:SP133_CAPTURE))return PO64_STALE;
 struct sty_space_transfer t;
 if(!m.access(m.ctx,address,&t,sizeof t,false)||!sty_space_transfer_valid(op,&t))return PO64_INVALID;
 size_t n=(size_t)t.bytes;
 if(read&&(t.position!=r->copied||t.position>r->bytes||n>r->bytes-t.position))return PO64_INVALID;
 if(n&&!m.access(m.ctx,t.address,0,n,read))return PO64_INVALID;
 uint8_t *scratch=n?q->memory.allocate(q->memory.ctx,n):0;
 if(n&&!scratch)return PO64_FULL;
 enum po64_status rc=PO64_INVALID;
 if(read){
  rc=sp133_exchange_read(q,fs,u,owner,token,(size_t)t.position,scratch,n);
  if(rc==PO64_OK&&!m.access(m.ctx,t.address,scratch,n,true)){r->copied=(size_t)t.position;rc=PO64_INVALID;}
 }else if(!n||m.access(m.ctx,t.address,scratch,n,false))rc=sp133_exchange_submit(q,fs,u,owner,token,t.position,scratch,n);
 if(scratch)sp133_exchange_wipe(q,scratch,n);
 if(rc==PO64_OK)*value=n;
 return rc;
}
#endif
