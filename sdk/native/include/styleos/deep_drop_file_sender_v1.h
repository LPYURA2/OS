#ifndef STYLEOS_SDK_DEEP_DROP_FILE_SENDER_V1_H
#define STYLEOS_SDK_DEEP_DROP_FILE_SENDER_V1_H
#include <styleos/deep_drop_memory_v1.h>
/* Existing READ grant and exact length from the selected file. One event-loop
 * owner. File to an application sink (not a simultaneous disk writer).
 * Last block is withheld until the native reader reports verified completion.
 * No destination authority is granted. Keep stepping after cancellation. */
enum sty_dfs_phase {STY_DFS_IDLE,STY_DFS_OPEN,STY_DFS_READ,STY_DFS_VERIFY,STY_DFS_SEND,STY_DFS_EMPTY_SEAL,STY_DFS_MANAGED,STY_DFS_RECEIPT,STY_DFS_ABORT,STY_DFS_DONE};
struct sty_drop_file_sender {
 enum sty_dfs_phase phase;
 uint64_t drop,grant,reader,total,queued,drop_status,file_status;
 size_t buffered,sent;
 uint8_t packet[STY_STREAM_PACKET_MAX];
};
static inline void sty_dfs_wipe(struct sty_drop_file_sender *s){
 volatile uint8_t *p=s->packet;for(size_t i=0;i<sizeof s->packet;i++)p[i]=0;s->buffered=s->sent=0;
}
static inline void sty_dfs_done(struct sty_drop_file_sender *s){
 sty_dfs_wipe(s);s->reader=s->grant=s->drop=0;s->phase=STY_DFS_DONE;
}
static inline void sty_dfs_abort(struct sty_drop_file_sender *s,uint64_t file,uint64_t drop){
 s->file_status=file;s->drop_status=drop;
 if(s->drop){(void)sty_drop_control(STY_DROP_CANCEL,s->drop);s->drop=0;}
 sty_dfs_wipe(s);if(s->reader)s->phase=STY_DFS_ABORT;else sty_dfs_done(s);
}
/* Adopt the exact offer returned by the trusted scoped worker. A zero grant
 * denotes a supervisor-streamed secondary source; no native READ call. */
static inline bool sty_drop_file_send_adopt(struct sty_drop_file_sender *s,uint64_t transfer,uint64_t grant,uint64_t total){
 if(!s||s->phase!=STY_DFS_IDLE||!transfer)return false;
 s->drop=transfer;s->grant=grant;s->total=total;s->drop_status=STY_DD_BUSY;s->file_status=STY_F_BUSY;s->phase=grant?STY_DFS_OPEN:STY_DFS_MANAGED;return true;
}
static inline bool sty_drop_file_send(struct sty_drop_file_sender *s,uint64_t gesture,uint64_t grant,uint64_t total){
 if(!s||s->phase!=STY_DFS_IDLE||!gesture||!grant)return false;
 struct sty_reply q=sty_drop_stream_begin_typed(gesture,total,STY_DROP_FILE);
 if(q.status||!q.value)return false;
 return sty_drop_file_send_adopt(s,q.value,grant,total);
}
static inline bool sty_drop_file_send_cancel(struct sty_drop_file_sender *s){
 if(!s||s->phase==STY_DFS_IDLE||s->phase>=STY_DFS_RECEIPT)return false;
 if(s->phase==STY_DFS_MANAGED){struct sty_reply q=sty_drop_control(STY_DROP_CANCEL,s->drop);if(q.status!=STY_DD_OK)return false;s->drop=0;}
 sty_dfs_abort(s,STY_F_CANCELLED,STY_DD_STALE);return true;
}
static inline bool sty_drop_file_send_step(struct sty_drop_file_sender *s){
 if(!s||s->phase==STY_DFS_IDLE)return false;
 if(s->phase==STY_DFS_DONE)return true;
 struct sty_reply q;
 /* Stop reading if the receiving endpoint disappeared or rejected the offer. */
 if(s->phase>=STY_DFS_OPEN&&s->phase<=STY_DFS_EMPTY_SEAL){
  q=sty_drop_stream_progress(s->drop);
  if(q.status){sty_dfs_abort(s,STY_F_CANCELLED,q.status);return s->phase==STY_DFS_DONE;}
 }
 switch(s->phase){
 case STY_DFS_OPEN:
  q=sty_stream_read_open(s->grant);if(q.status==STY_F_BUSY)break;
  if(q.status||!q.value){sty_dfs_abort(s,q.status?q.status:STY_F_CORRUPT,STY_DD_STALE);break;}
  s->reader=q.value;s->phase=STY_DFS_READ;break;
 case STY_DFS_READ:
  q=sty_stream_result(s->reader,false);
  if(q.status==STY_F_OK){s->reader=0;
   if(!q.value&&!s->total){s->file_status=STY_F_OK;s->phase=STY_DFS_EMPTY_SEAL;break;}
   sty_dfs_abort(s,q.value?q.value:STY_F_CORRUPT,STY_DD_STALE);break;}
  if(q.status!=STY_F_BUSY){sty_dfs_abort(s,q.status,STY_DD_STALE);break;}
  if(!sty_stream_offset(s->packet,sizeof s->packet,s->queued)){sty_dfs_abort(s,STY_F_CORRUPT,STY_DD_STALE);break;}
  q=sty_stream_read_take(s->reader,s->packet,sizeof s->packet);if(q.status==STY_F_BUSY)break;
  if(q.status||!q.value||q.value>STY_FILE_MAX||q.value>s->total-s->queued){sty_dfs_abort(s,q.status?q.status:STY_F_CORRUPT,STY_DD_STALE);break;}
  s->buffered=(size_t)q.value;s->sent=0;
  s->phase=q.value==s->total-s->queued?STY_DFS_VERIFY:STY_DFS_SEND;break;
 case STY_DFS_VERIFY:
  /* Native RTAKE puts the reader in DONE synchronously for its final block.
   * BUSY here means the declared size ended before the actual file did. */
  q=sty_stream_result(s->reader,false);
  if(q.status==STY_F_OK)s->reader=0;
  if(q.status||q.value){sty_dfs_abort(s,q.status==STY_F_BUSY?STY_F_CORRUPT:q.status?q.status:q.value,STY_DD_STALE);break;}
  s->file_status=STY_F_OK;s->phase=STY_DFS_SEND;break;
 case STY_DFS_SEND:{
  size_t n=s->buffered-s->sent;if(n>STY_DROP_TEXT_MAX)n=STY_DROP_TEXT_MAX;
  q=sty_drop_stream_write(s->drop,s->packet+STY_STREAM_HEADER+s->sent,n);
  if(q.status==STY_DD_BUSY)break;
  if(q.status){sty_dfs_abort(s,STY_F_CANCELLED,q.status);break;}
  s->sent+=n;s->queued+=n;
  if(s->sent==s->buffered){sty_dfs_wipe(s);s->phase=s->queued==s->total?STY_DFS_RECEIPT:STY_DFS_READ;}break;}
 case STY_DFS_EMPTY_SEAL:
  q=sty_drop_seal_empty(s->drop);if(q.status==STY_DD_BUSY)break;
  if(q.status){sty_dfs_abort(s,STY_F_CANCELLED,q.status);break;}
  s->phase=STY_DFS_RECEIPT;break;
 case STY_DFS_MANAGED:
  q=sty_drop_stream_progress(s->drop);if(!q.status)s->queued=q.value;
  q=sty_drop_receipt(s->drop);if(q.status==STY_DD_BUSY)break;
  s->drop_status=q.status||q.value>1?STY_DD_UNCONFIRMED:q.value?STY_DD_OK:STY_DD_RECEIVER_REJECTED;
  s->file_status=s->drop_status==STY_DD_OK?STY_F_OK:STY_F_UNCERTAIN;sty_dfs_done(s);break;
 case STY_DFS_RECEIPT:
  q=sty_drop_receipt(s->drop);if(q.status==STY_DD_BUSY)break;
  s->drop_status=q.status||q.value>1?STY_DD_UNCONFIRMED:q.value?STY_DD_OK:STY_DD_RECEIVER_REJECTED;sty_dfs_done(s);break;
 case STY_DFS_ABORT:
  q=sty_stream_result(s->reader,false);
  if(q.status==STY_F_OK){sty_dfs_done(s);break;}
  if(q.status!=STY_F_BUSY){s->file_status=STY_F_UNCERTAIN;sty_dfs_done(s);break;}
  q=sty_stream_cancel(s->reader,false);
  if(q.status!=STY_F_OK&&q.status!=STY_F_BUSY){s->file_status=STY_F_UNCERTAIN;sty_dfs_done(s);}break;
 default:break;
 }
 return s->phase==STY_DFS_DONE;
}
#endif
