#ifndef STYLEOS_SDK_DEEP_DROP_MEMORY_V1_H
#define STYLEOS_SDK_DEEP_DROP_MEMORY_V1_H
#include <styleos/native_v1.h>
/* Caller owns an immutable, private snapshot until terminal status. One
 * event-loop owner, no blocking. Success means all bytes were queued in the
 * broker, NOT that the recipient imported them or saved a document. */
enum { STY_DD_RECEIVER_REJECTED=7, STY_DD_UNCONFIRMED=8 };
struct sty_drop_memory_sender {uint64_t id;size_t total,queued;uint64_t outcome;bool confirm;};
static inline bool sty_drop_memory_begin(struct sty_drop_memory_sender *s,uint64_t gesture,size_t size,enum sty_drop_type type){
 if(!s||s->id||!size)return false;
 struct sty_reply q=sty_drop_stream_begin_typed(gesture,size,type);
 s->outcome=q.status?q.status:(!q.value?STY_DD_INVALID:STY_DD_BUSY);
 if(q.status||!q.value)return false;
 s->id=q.value;s->total=size;s->queued=0;s->confirm=false;return true;
}
static inline bool sty_drop_memory_confirm(struct sty_drop_memory_sender *s){
 if(!s||!s->id||s->queued)return false;
 s->confirm=true;return true;
}
static inline bool sty_drop_memory_cancel(struct sty_drop_memory_sender *s){
 if(!s||!s->id)return false;
 struct sty_reply q=sty_drop_control(STY_DROP_CANCEL,s->id);
 if(q.status==STY_DD_BUSY)return false;
 s->id=0;s->outcome=q.status?q.status:STY_DD_STALE;return true;
}
/* Caller must pass the same snapshot with at least total bytes each time. */
static inline bool sty_drop_memory_step(struct sty_drop_memory_sender *s,const uint8_t *snapshot,size_t size){
 if(!s||!s->id)return true;
 if(s->confirm&&s->queued==s->total){
  struct sty_reply q=sty_drop_receipt(s->id);
  if(q.status==STY_DD_BUSY)return false;
  s->id=0;s->outcome=q.status||q.value>1?STY_DD_UNCONFIRMED:q.value?STY_DD_OK:STY_DD_RECEIVER_REJECTED;
  return true;
 }
 if(!snapshot||size<s->total||s->queued>=s->total){(void)sty_drop_memory_cancel(s);s->outcome=STY_DD_INVALID;return true;}
 size_t n=s->total-s->queued;if(n>STY_DROP_TEXT_MAX)n=STY_DROP_TEXT_MAX;
 struct sty_reply q=sty_drop_stream_write(s->id,snapshot+s->queued,n);
 if(q.status==STY_DD_BUSY)return false;
 if(q.status){(void)sty_drop_memory_cancel(s);s->outcome=q.status;return true;}
 s->queued+=n;
 if(s->queued!=s->total||s->confirm)return false;
 s->id=0;s->outcome=STY_DD_OK;return true;
}
#endif
