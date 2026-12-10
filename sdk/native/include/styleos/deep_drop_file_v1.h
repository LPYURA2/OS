#ifndef STYLEOS_SDK_DEEP_DROP_FILE_V1_H
#define STYLEOS_SDK_DEEP_DROP_FILE_V1_H
#include <styleos/native_v1.h>
/* Caller owns one zero-initialized state in writable private memory, and
 * explicitly approves the offer and a separately broker-authorized WRITE
 * grant. This helper never opens a path or creates a permission. The caller
 * drives step without blocking input, and keeps stepping after cancel until
 * terminal result. One owner thread per state; no concurrent calls. */
enum sty_df_state { STY_DF_IDLE,STY_DF_OPEN,STY_DF_ACCEPT,STY_DF_READ,
 STY_DF_FEED,STY_DF_DROP_FINISH,STY_DF_COMMIT,STY_DF_RESULT,STY_DF_ABORT,STY_DF_DONE };
struct sty_drop_file_receiver {
 enum sty_df_state state;
 uint64_t drop,grant,writer,total,received,fed;
 size_t buffered;
 enum sty_file_status outcome;
 bool committed; /* commit requested, not proof of durable save */
 bool confirm,prepared,receipt_sent;
 uint8_t packet[STY_STREAM_PACKET_MAX],chunk[STY_DROP_TEXT_MAX];
};
static inline void sty_df_wipe(struct sty_drop_file_receiver *r){
 for(size_t i=0;i<sizeof r->packet;i++)r->packet[i]=0;
 for(size_t i=0;i<sizeof r->chunk;i++)r->chunk[i]=0;
 r->buffered=0;
}
static inline void sty_df_done(struct sty_drop_file_receiver *r,enum sty_file_status outcome){
 /* Report only a definite result. On uncertainty the source sees no receipt. */
 if(r->prepared&&r->drop&&outcome!=STY_F_UNCERTAIN)
  r->receipt_sent=sty_drop_report_commit(r->drop,outcome==STY_F_OK).status==STY_DD_OK;
 sty_df_wipe(r);r->outcome=outcome;r->drop=r->grant=r->writer=0;r->state=STY_DF_DONE;
}
static inline void sty_df_abort(struct sty_drop_file_receiver *r,enum sty_file_status why){
 if(r->drop&&!r->prepared){(void)sty_drop_control(STY_DROP_CANCEL,r->drop);r->drop=0;}
 sty_df_wipe(r);r->outcome=why;
 if(r->writer)r->state=STY_DF_ABORT;else sty_df_done(r,why);
}
static inline bool sty_drop_file_receive(struct sty_drop_file_receiver *r,uint64_t offer,uint64_t grant){
 if(!r||r->state!=STY_DF_IDLE||!offer||!grant)return false;
 struct sty_reply t=sty_drop_stream_type(offer),q=sty_drop_stream_info(offer);
 if(t.status||t.value!=STY_DROP_FILE||q.status)return false;
 r->drop=offer;r->grant=grant;r->total=q.value;r->state=q.value?STY_DF_OPEN:STY_DF_ACCEPT;r->outcome=STY_F_BUSY;
 return true;
}
/* Optional authenticated receipt is emitted only after the actual disk result. */
static inline bool sty_drop_file_confirm(struct sty_drop_file_receiver *r){
 if(!r||(r->state!=STY_DF_OPEN&&!(r->state==STY_DF_ACCEPT&&!r->total))||r->writer)return false;
 r->confirm=true;return true;
}
/* Cancellation after commit submission is not guaranteed to roll back. In
 * that case continue observing the real filesystem result instead. */
static inline bool sty_drop_file_cancel(struct sty_drop_file_receiver *r){
 if(!r||r->state==STY_DF_IDLE||r->state==STY_DF_DONE||r->committed)return false;
 if(r->state!=STY_DF_ABORT)sty_df_abort(r,STY_F_CANCELLED);
 return true;
}
static inline enum sty_file_status sty_df_result_status(uint64_t status){
 return status<=STY_F_UNAVAILABLE?(enum sty_file_status)status:STY_F_CORRUPT;
}
/* Each call performs bounded work. Returns true only for a terminal state.
 * STY_F_UNCERTAIN is preserved: it must never be shown as successful save. */
static inline bool sty_drop_file_step(struct sty_drop_file_receiver *r){
 if(!r||r->state==STY_DF_IDLE)return false;
 if(r->state==STY_DF_DONE)return true;
 struct sty_reply q;
 /* Observe early failures even if FEED/FINISH would only report BUSY. */
 if(r->writer){
  q=sty_stream_result(r->writer,true);
  if(q.status==STY_F_OK){
   r->writer=0;
   enum sty_file_status result=sty_df_result_status(q.value);
   if(r->state==STY_DF_RESULT)sty_df_done(r,result);
   else if(result==STY_F_OK)sty_df_abort(r,STY_F_UNCERTAIN);
   else if(r->state==STY_DF_ABORT&&result==STY_F_CANCELLED)sty_df_done(r,r->outcome);
   else sty_df_abort(r,result);
   return r->state==STY_DF_DONE;
  }
  if(q.status!=STY_F_BUSY){
   /* Lost authority or unreadable completion: do not claim rollback. */
   if(r->drop&&!r->prepared)(void)sty_drop_control(STY_DROP_CANCEL,r->drop);
   sty_df_done(r,STY_F_UNCERTAIN);return true;
  }
 }
 switch(r->state){
 case STY_DF_OPEN:
  q=sty_stream_write_open(r->grant,r->total);
  if(q.status==STY_F_BUSY)break;
  if(q.status||!q.value){sty_df_abort(r,q.status?sty_df_result_status(q.status):STY_F_CORRUPT);break;}
  r->writer=q.value;r->state=r->total?STY_DF_ACCEPT:STY_DF_DROP_FINISH;break;
 case STY_DF_ACCEPT:
  q=sty_drop_control(STY_DROP_ACCEPT,r->drop);
  if(q.status==STY_DD_BUSY)break;
  if(q.status){sty_df_abort(r,STY_F_CANCELLED);break;}
  r->state=STY_DF_READ;break;
 case STY_DF_READ:
  /* Read into separate staging so arbitrary sender chunk boundaries can
   * cross a filesystem page. Feed only exact 4096-byte or final chunks. */
  q=sty_drop_stream_chunk(r->drop,r->chunk,sizeof r->chunk);
  if(q.status==STY_DD_BUSY)break;
  /* Empty file: wait for verified seal before acquiring the exclusive writer. */
  if(!q.status&&!q.value&&!r->total){r->state=STY_DF_OPEN;break;}
  if(q.status||!q.value||q.value>sizeof r->chunk||q.value>r->total-r->received){sty_df_abort(r,q.status?STY_F_CANCELLED:STY_F_CORRUPT);break;}
  /* If a sender chunk crosses the current page, keep its tail in chunk.
   * STY_DF_FEED drains it before the next read. */
  {
   size_t space=STY_FILE_MAX-r->buffered,n=q.value<space?(size_t)q.value:space;
   for(size_t i=0;i<n;i++)r->packet[STY_STREAM_HEADER+r->buffered+i]=r->chunk[i];
   r->buffered+=n;r->received+=q.value;
   /* tail length is derivable from received - fed - buffered */
   size_t tail=(size_t)q.value-n;
   for(size_t i=0;i<tail;i++)r->chunk[i]=r->chunk[n+i];
   for(size_t i=tail;i<sizeof r->chunk;i++)r->chunk[i]=0;
   if(r->buffered==STY_FILE_MAX||r->received==r->total)r->state=STY_DF_FEED;
  }
  break;
 case STY_DF_FEED:
  if(!sty_stream_offset(r->packet,STY_STREAM_HEADER+r->buffered,r->fed)){sty_df_abort(r,STY_F_CORRUPT);break;}
  q=sty_stream_write_feed(r->writer,r->packet,STY_STREAM_HEADER+r->buffered);
  if(q.status==STY_F_BUSY)break;
  if(q.status){sty_df_abort(r,sty_df_result_status(q.status));break;}
  r->fed+=r->buffered;r->buffered=(size_t)(r->received-r->fed);
  for(size_t i=0;i<sizeof r->packet;i++)r->packet[i]=0;
  for(size_t i=0;i<r->buffered;i++)r->packet[STY_STREAM_HEADER+i]=r->chunk[i];
  for(size_t i=0;i<sizeof r->chunk;i++)r->chunk[i]=0;
  r->state=r->fed==r->total?STY_DF_DROP_FINISH:r->received==r->total?STY_DF_FEED:STY_DF_READ;
  break;
 case STY_DF_DROP_FINISH:
  q=r->confirm?sty_drop_prepare_commit(r->drop):sty_drop_control(STY_DROP_FINISH,r->drop);
  if(q.status==STY_DD_BUSY)break;
  if(q.status){sty_df_abort(r,STY_F_CANCELLED);break;}
  if(r->confirm)r->prepared=true;else r->drop=0;
  r->state=STY_DF_COMMIT;break;
 case STY_DF_COMMIT:
  q=sty_stream_finish(r->writer);
  if(q.status==STY_F_BUSY)break;
  if(q.status){sty_df_abort(r,sty_df_result_status(q.status));break;}
  r->committed=true;r->state=STY_DF_RESULT;break;
 case STY_DF_ABORT:
  /* Result is polled above; BUSY here may mean cancel already pending. */
  q=sty_stream_cancel(r->writer,true);
  if(q.status!=STY_F_OK&&q.status!=STY_F_BUSY)sty_df_done(r,STY_F_UNCERTAIN);
  break;
 default:break;
 }
 return r->state==STY_DF_DONE;
}
#endif
