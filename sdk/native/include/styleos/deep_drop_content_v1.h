#ifndef STYLEOS_SDK_DEEP_DROP_CONTENT_V1_H
#define STYLEOS_SDK_DEEP_DROP_CONTENT_V1_H
#include <styleos/native_v1.h>
/* Shared receiver for selected text, images and opaque content. A single event
 * loop owns the state and sink. Sink stages privately, validates format and
 * target, then publishes atomically only after broker FINISH. A false commit
 * must leave the visible destination unchanged. Callbacks must not reenter.
 * STAGE BUSY consumes nothing; the same bytes are retried. Legacy text has
 * unknown length at prepare (zero), at most STY_DROP_TEXT_MAX. */
enum sty_dc_status {STY_DC_PENDING,STY_DC_OK,STY_DC_REJECTED,STY_DC_TRANSPORT,STY_DC_CANCELLED};
enum sty_dc_stage {STY_DC_STAGED,STY_DC_RETRY,STY_DC_REFUSE};
struct sty_dc_sink {
 void *context;
 bool (*prepare)(void *,enum sty_drop_type,uint64_t);
 enum sty_dc_stage (*stage)(void *,uint64_t,const uint8_t *,size_t);
 bool (*validate)(void *);
 bool (*commit)(void *);
 void (*abort)(void *);
};
enum sty_dc_phase {STY_DC_IDLE,STY_DC_ACCEPT,STY_DC_READ,STY_DC_STAGE,STY_DC_VALIDATE,STY_DC_FINISH,STY_DC_DONE};
struct sty_drop_content_receiver {
 struct sty_dc_sink sink;
 uint64_t id,total,received;
 enum sty_drop_type type;
 enum sty_dc_status outcome;
 enum sty_dc_phase phase;
 bool legacy,confirm,receipt_sent;
 size_t pending;
 uint32_t scalar,minimum;
 unsigned continuation;
 uint8_t chunk[STY_DROP_TEXT_MAX];
};
static inline void sty_dc_wipe(struct sty_drop_content_receiver *r){
 volatile uint8_t *p=r->chunk;for(size_t i=0;i<sizeof r->chunk;i++)p[i]=0;
 r->pending=0;r->scalar=r->minimum=r->continuation=0;
}
static inline void sty_dc_end(struct sty_drop_content_receiver *r,enum sty_dc_status status){
 if(status!=STY_DC_OK){if(r->id)(void)sty_drop_control(STY_DROP_CANCEL,r->id);r->sink.abort(r->sink.context);}
 sty_dc_wipe(r);r->id=0;r->outcome=status;r->phase=STY_DC_DONE;r->sink=(struct sty_dc_sink){0};
}
/* Caller has accepted the user gesture/drop location. Sink prepare chooses
 * supported types and resource policy. No data-type hint grants authority. */
static inline bool sty_drop_content_receive(struct sty_drop_content_receiver *r,unsigned event,uint64_t id,struct sty_dc_sink sink){
 if(!r||r->phase!=STY_DC_IDLE||!id||(event!=STY_DROP_TEXT_OFFER&&event!=STY_DROP_STREAM_OFFER)||
    !sink.prepare||!sink.stage||!sink.validate||!sink.commit||!sink.abort)return false;
 bool legacy=event==STY_DROP_TEXT_OFFER;uint64_t total=0;enum sty_drop_type type=STY_DROP_UTF8;
 if(!legacy){struct sty_reply t=sty_drop_stream_type(id),q=sty_drop_stream_info(id);
  if(t.status||q.status||t.value>STY_DROP_IMAGE||(!q.value&&t.value!=STY_DROP_FILE)){(void)sty_drop_control(STY_DROP_CANCEL,id);return false;}
  type=(enum sty_drop_type)t.value;total=q.value;
 }
 r->sink=sink;r->id=id;r->total=total;r->type=type;r->legacy=legacy;r->outcome=STY_DC_PENDING;
 if(!sink.prepare(sink.context,type,total)){sty_dc_end(r,STY_DC_REJECTED);return false;}
 r->phase=STY_DC_ACCEPT;return true;
}
/* Opt in after receive succeeds and before stepping. Old senders may ignore
 * the bounded receipt, which expires with the transfer lease. */
static inline bool sty_drop_content_confirm(struct sty_drop_content_receiver *r){
 if(!r||r->phase!=STY_DC_ACCEPT)return false;
 r->confirm=true;return true;
}
static inline bool sty_drop_content_cancel(struct sty_drop_content_receiver *r){
 if(!r||r->phase==STY_DC_IDLE||r->phase==STY_DC_DONE)return false;
 sty_dc_end(r,STY_DC_CANCELLED);return true;
}
/* Validate UTF-8 across transport boundaries, including split codepoints.
 * Match legacy policy: reject NUL, overlong, surrogate, truncated sequences. */
static inline bool sty_dc_utf8(struct sty_drop_content_receiver *r,size_t n){
 for(size_t i=0;i<n;i++){
  uint8_t b=r->chunk[i];
  if(r->continuation){if((b&0xc0)!=0x80)return false;r->scalar=(r->scalar<<6)|(b&63);
   if(!--r->continuation&&(r->scalar<r->minimum||r->scalar>0x10ffff||(r->scalar>=0xd800&&r->scalar<=0xdfff)))return false;
  }else if(!b)return false;
  else if(b<128)continue;
  else if(b>=0xc2&&b<=0xdf){r->scalar=b&31;r->minimum=128;r->continuation=1;}
  else if(b>=0xe0&&b<=0xef){r->scalar=b&15;r->minimum=2048;r->continuation=2;}
  else if(b>=0xf0&&b<=0xf4){r->scalar=b&7;r->minimum=65536;r->continuation=3;}
  else return false;
 }
 return true;
}
/* Bounded step; true only when terminal. A successful result means the
 * local sink committed, not a durable disk receipt to the sending process. */
static inline bool sty_drop_content_step(struct sty_drop_content_receiver *r){
 if(!r||r->phase==STY_DC_IDLE)return false;
 if(r->phase==STY_DC_DONE)return true;
 struct sty_reply q;
 switch(r->phase){
 case STY_DC_ACCEPT:
  q=sty_drop_control(STY_DROP_ACCEPT,r->id);if(q.status==STY_DD_BUSY)break;
  if(q.status)sty_dc_end(r,STY_DC_TRANSPORT);else r->phase=STY_DC_READ;break;
 case STY_DC_READ:
  q=r->legacy?sty_drop_read(r->id,r->chunk,sizeof r->chunk):sty_drop_stream_chunk(r->id,r->chunk,sizeof r->chunk);
  if(q.status==STY_DD_BUSY)break;
  if(!q.status&&!q.value&&!r->legacy&&r->type==STY_DROP_FILE&&!r->total){r->phase=STY_DC_VALIDATE;break;}
  if(q.status||!q.value||q.value>sizeof r->chunk||(!r->legacy&&q.value>r->total-r->received)){sty_dc_end(r,STY_DC_TRANSPORT);break;}
  if(r->legacy)r->total=q.value;
  r->pending=(size_t)q.value;
  if(r->type==STY_DROP_UTF8&&!sty_dc_utf8(r,r->pending)){sty_dc_end(r,STY_DC_REJECTED);break;}
  r->phase=STY_DC_STAGE;break;
 case STY_DC_STAGE:{
  enum sty_dc_stage s=r->sink.stage(r->sink.context,r->received,r->chunk,r->pending);
  if(s==STY_DC_RETRY)break;
  if(s!=STY_DC_STAGED){sty_dc_end(r,STY_DC_REJECTED);break;}
  r->received+=r->pending;
  /* Do not wipe incremental UTF-8 state until terminal. */
  volatile uint8_t *p=r->chunk;for(size_t i=0;i<sizeof r->chunk;i++)p[i]=0;r->pending=0;
  r->phase=r->received==r->total?STY_DC_VALIDATE:STY_DC_READ;break;}
 case STY_DC_VALIDATE:
  if(r->continuation||!r->sink.validate(r->sink.context))sty_dc_end(r,STY_DC_REJECTED);else r->phase=STY_DC_FINISH;break;
 case STY_DC_FINISH:
  q=r->confirm?sty_drop_prepare_commit(r->id):sty_drop_control(STY_DROP_FINISH,r->id);if(q.status==STY_DD_BUSY)break;
  if(q.status){sty_dc_end(r,STY_DC_TRANSPORT);break;}
  {
   bool ok=r->sink.commit(r->sink.context);
   if(r->confirm)r->receipt_sent=sty_drop_report_commit(r->id,ok).status==STY_DD_OK;
   r->id=0;sty_dc_end(r,ok?STY_DC_OK:STY_DC_REJECTED);
  }break;
 default:break;
 }
 return r->phase==STY_DC_DONE;
}
#endif
