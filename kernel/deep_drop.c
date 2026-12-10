#include <styleos/deep_drop.h>
static void wipe(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
static bool eq(struct dd_endpoint a,struct dd_endpoint b){
 return a.pid==b.pid&&a.window==b.window&&a.generation==b.generation&&a.root==b.root;
}
bool dd_endpoint_valid(struct dd_service *s,struct dd_endpoint e){
 if(!s||!s->channel||!e.window)return false;
 enum nwc_status st=nwc_input_ready(s->channel,e.pid,e.generation,e.root,e.window);
 return st==NWC_OK||st==NWC_EMPTY;
}
/* Strict UTF-8: no NUL, overlong, surrogate, out-of-range, truncated sequence. */
static bool utf8(const uint8_t *p,size_t n){
 for(size_t i=0;i<n;){
  uint32_t v=p[i++],min=0;unsigned k=0;
  if(!v)return false;
  if(v<128)continue;
  if(v>=0xc2&&v<=0xdf){v&=31;k=1;min=128;}
  else if(v>=0xe0&&v<=0xef){v&=15;k=2;min=2048;}
  else if(v>=0xf0&&v<=0xf4){v&=7;k=3;min=65536;}
  else return false;
  if(k>n-i)return false;
  while(k--){uint8_t b=p[i++];if((b&0xc0)!=0x80)return false;v=(v<<6)|(b&63);}
  if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
 }
 return true;
}
enum dd_status dd_init(struct dd_service *s,struct nwc_service *n){
 if(!s||!n||!n->ready)return DD_INVALID;
 if(s->channel||s->last_id||s->active.phase!=DD_IDLE)return DD_BUSY;
 s->channel=n;return DD_OK;
}
bool dd_configure(struct dd_service *s,struct kr132_allocator a){
 return s&&!s->last_id&&s->active.phase==DD_IDLE&&kr132_configure(&s->transfers,a);
}
static unsigned count(const struct dd_service *s){return kr132_enabled(&s->transfers)?s->transfers.capacity:1;}
static struct dd_transfer *records(struct dd_service *s){return kr132_enabled(&s->transfers)?s->transfers.data:&s->active;}
bool dd_pending(const struct dd_service *s){
 if(!s)return false;
 const struct dd_transfer *r=kr132_enabled(&s->transfers)?s->transfers.data:&s->active;
 for(unsigned i=0;i<count(s);i++)if(r[i].phase!=DD_IDLE)return true;
 return false;
}
bool dd_can_offer(const struct dd_service *s){return s&&(kr132_enabled(&s->transfers)||s->active.phase==DD_IDLE);}
struct dd_transfer *dd_lookup(struct dd_service *s,uint64_t id){
 if(!s||!id)return 0;
 struct dd_transfer *r=records(s);
 for(unsigned i=0;i<count(s);i++)if(r[i].phase!=DD_IDLE&&r[i].id==id)return &r[i];
 return 0;
}
static struct dd_transfer *reserve(struct dd_service *s){
 struct dd_transfer *r=records(s);
 for(unsigned i=0;i<count(s);i++)if(r[i].phase==DD_IDLE)return &r[i];
 return kr132_grow(&s->transfers,sizeof(struct dd_transfer));
}
static void retire(struct dd_service *s,struct dd_transfer *t){
 wipe(t,sizeof *t);kr132_reclaim(&s->transfers,sizeof *t);
}
bool dd_reconcile(struct dd_service *s,uint64_t now){
 if(!s||!s->channel)return false;
 bool cleared=false;struct dd_transfer *r=records(s);
 for(unsigned i=0;i<count(s);i++){
  struct dd_transfer *t=&r[i];if(t->phase==DD_IDLE)continue;
  if(t->selection_epoch==s->channel->sessions->selection_epoch&&now<t->deadline&&dd_endpoint_valid(s,t->source)&&dd_endpoint_valid(s,t->target))continue;
  wipe(t,sizeof *t);cleared=true;
 }
 if(cleared)kr132_reclaim(&s->transfers,sizeof(struct dd_transfer));
 return cleared;
}
enum dd_status dd_offer(struct dd_service *s,struct dd_endpoint a,struct dd_endpoint b,
 const uint8_t *p,size_t n,uint64_t now,uint64_t deadline,bool gesture,uint64_t *id){
 if(!s||!s->channel||!p||!id||!n||n>DD_TEXT_MAX||deadline<=now)return DD_INVALID;
 if(!gesture||a.pid==b.pid||!dd_endpoint_valid(s,a)||!dd_endpoint_valid(s,b))return DD_DENIED;
 if(!dd_can_offer(s))return DD_BUSY;
 if(s->last_id==UINT64_MAX)return DD_EXHAUSTED;
 if(!utf8(p,n))return DD_INVALID;
 /* All refusals precede these stores. Publish the slot last on this
  * serialized boundary, without a second 1 KiB payload on the stack. */
 struct dd_transfer *t=reserve(s);if(!t)return DD_CAPACITY;
 t->id=++s->last_id;t->deadline=deadline;t->source=a;t->target=b;t->size=n;
 t->selection_epoch=s->channel->sessions->selection_epoch;
 for(size_t i=0;i<n;++i)t->text[i]=p[i];
 t->phase=DD_OFFERED;*id=t->id;return DD_OK;
}
static enum dd_status target(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,enum dd_phase phase){
 if(!s||!s->channel||!id)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);
 if(!t||t->phase!=phase)return DD_STALE;
 if(!eq(e,t->target)||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(t->selection_epoch!=s->channel->sessions->selection_epoch||now>=t->deadline||!dd_endpoint_valid(s,t->source))return DD_STALE;
 return DD_OK;
}
/* Refresh only on receiver acceptance or successful consumption. Polls,
 * failed calls and source writes cannot keep an abandoned transfer alive. */
static void refresh(struct dd_transfer *t,uint64_t now){
 if(t->streaming&&t->idle_ticks)t->deadline=t->idle_ticks>UINT64_MAX-now?UINT64_MAX:now+t->idle_ticks;
}
enum dd_status dd_accept(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now){
 enum dd_status r=target(s,e,id,now,DD_OFFERED);
 if(r==DD_OK){struct dd_transfer *t=dd_lookup(s,id);t->phase=DD_ACCEPTED;refresh(t,now);}
 return r;
}
enum dd_status dd_deliver(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,
 uint8_t *out,size_t capacity,size_t *written){
 if(!out||!written)return DD_INVALID;
 enum dd_status r=target(s,e,id,now,DD_ACCEPTED);if(r!=DD_OK)return r;
 struct dd_transfer *t=dd_lookup(s,id);
 if(t->streaming)return DD_INVALID;
 if(capacity<t->size)return DD_CAPACITY;
 for(size_t i=0;i<t->size;++i)out[i]=t->text[i];
 *written=t->size;wipe(t->text,sizeof t->text);t->phase=DD_DELIVERED;
 return DD_OK;
}
enum dd_status dd_finish(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now){
 enum dd_status r=target(s,e,id,now,DD_DELIVERED);
 if(r==DD_OK)retire(s,dd_lookup(s,id));
 return r;
}
/* Optional two-step completion. Once authorized to publish, cancellation
 * cannot promise rollback; a lost receipt is unknown, never success. */
enum dd_status dd_commit_prepare(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now){
 enum dd_status r=target(s,e,id,now,DD_DELIVERED);
 if(r==DD_OK){struct dd_transfer *t=dd_lookup(s,id);t->phase=DD_COMMITTING;refresh(t,now);}
 return r;
}
enum dd_status dd_commit_report(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,bool success){
 enum dd_status r=target(s,e,id,now,DD_COMMITTING);
 if(r==DD_OK){struct dd_transfer *t=dd_lookup(s,id);t->phase=success?DD_COMMITTED:DD_REJECTED;refresh(t,now);}
 return r;
}
enum dd_status dd_receipt(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,uint64_t *success){
 if(!s||!s->channel||!success)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t)return DD_STALE;
 if(!eq(e,t->source)||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(t->selection_epoch!=s->channel->sessions->selection_epoch||now>=t->deadline||!dd_endpoint_valid(s,t->target))return DD_STALE;
 if(t->phase!=DD_COMMITTED&&t->phase!=DD_REJECTED)return DD_BUSY;
 if(t->replace_copy&&t->source_seen)return DD_STALE;
 *success=t->phase==DD_COMMITTED;
 if(!t->replace_copy||t->target_seen)retire(s,t);else t->source_seen=true;
 return DD_OK;
}
/* Direct replacement has two independently consumable terminal receipts. */
enum dd_status dd_replace_result(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,uint64_t *success){
 if(!s||!success)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t||t->target_seen||(!t->replace_copy&&!t->create_pending))return DD_STALE;
 enum dd_status r=target(s,e,id,now,t->phase);if(r!=DD_OK)return r;
 /* The picker may still be open. No terminal receipt exists yet. */
 if(t->create_pending&&!t->replace_copy)return DD_BUSY;
 if(t->phase!=DD_COMMITTED&&t->phase!=DD_REJECTED)return DD_BUSY;
 *success=t->phase==DD_COMMITTED;
 if(t->source_seen)retire(s,t);else t->target_seen=true;
 return DD_OK;
}
enum dd_status dd_cancel(struct dd_service *s,struct dd_endpoint e,uint64_t id){
 if(!s||!s->channel||!id)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t)return DD_STALE;
 if((!eq(e,t->source)&&!eq(e,t->target))||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(t->selection_epoch!=s->channel->sessions->selection_epoch)return DD_STALE;
 if(t->phase>=DD_COMMITTING)return DD_BUSY;
 retire(s,t);return DD_OK;
}

bool dd_cancel_latest(struct dd_service *s,struct dd_endpoint e){
 if(!dd_endpoint_valid(s,e))return false;
 struct dd_transfer *r=records(s);uint64_t id=0;
 for(unsigned i=0;i<count(s);i++)if(r[i].phase!=DD_IDLE&&r[i].id>id&&(eq(e,r[i].source)||eq(e,r[i].target)))id=r[i].id;
 if(!id)return false;
 struct dd_transfer *t=dd_lookup(s,id);uint32_t a=t->source.window,b=t->target.window;
 if(dd_cancel(s,e,id)!=DD_OK)return false;
 /* Advisory UI events, not the authority to commit. Even if a queue is
  * full, cancellation is already effective and workers must reconcile. */
 (void)nwc_send_drop(s->channel,a,DD_CANCEL_NOTICE,id);
 (void)nwc_send_drop(s->channel,b,DD_CANCEL_NOTICE,id);
 return true;
}
/* Opaque byte stream. The receiver must stage its result until FINISH succeeds.
 * A single bounded chunk provides backpressure. No filesystem authority is
 * conferred by content; both endpoints remain tied to the trusted gesture. */
enum dd_status dd_stream_begin(struct dd_service *s,struct dd_endpoint a,struct dd_endpoint b,
 uint64_t total,unsigned content_type,uint64_t now,uint64_t deadline,bool gesture,uint64_t *id){
 if(!s||!s->channel||!id||content_type>DD_TYPE_IMAGE||(!total&&content_type!=DD_TYPE_FILE)||deadline<=now)return DD_INVALID;
 if(!gesture||a.pid==b.pid||!dd_endpoint_valid(s,a)||!dd_endpoint_valid(s,b))return DD_DENIED;
 if(!dd_can_offer(s))return DD_BUSY;
 if(s->last_id==UINT64_MAX)return DD_EXHAUSTED;
 struct dd_transfer *t=reserve(s);if(!t)return DD_CAPACITY;
 t->id=++s->last_id;t->deadline=deadline;t->source=a;t->target=b;
 t->selection_epoch=s->channel->sessions->selection_epoch;
 t->streaming=true;t->total=total;t->content_type=content_type;t->phase=DD_OFFERED;*id=t->id;
 return DD_OK;
}
enum dd_status dd_stream_info(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,uint64_t *total){
 if(!s||!total)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t||!t->streaming)return DD_STALE;
 enum dd_status r=target(s,e,id,now,t->phase);
 if(r==DD_OK)*total=t->total;
 return r;
}
enum dd_status dd_stream_metadata(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,bool progress,uint64_t *value){
 if(!s||!s->channel||!id||!value)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);
 if(!t||!t->streaming||t->phase==DD_IDLE||t->id!=id)return DD_STALE;
 if((!eq(e,t->target)&&(!progress||!eq(e,t->source)))||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(t->selection_epoch!=s->channel->sessions->selection_epoch||now>=t->deadline||!dd_endpoint_valid(s,t->source)||!dd_endpoint_valid(s,t->target))return DD_STALE;
 *value=progress?t->consumed:t->content_type;return DD_OK;
}
enum dd_status dd_stream_write(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,const uint8_t *p,size_t n){
 if(!s||!p||!n||n>DD_TEXT_MAX||!id)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);
 if(!t||!t->streaming||t->id!=id||t->phase==DD_IDLE||t->phase>=DD_DELIVERED)return DD_STALE;
 if(!eq(e,t->source)||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(!s->channel||t->selection_epoch!=s->channel->sessions->selection_epoch||now>=t->deadline||!dd_endpoint_valid(s,t->target))return DD_STALE;
 if(t->phase!=DD_ACCEPTED||t->size)return DD_BUSY;
 if(n>t->total-t->consumed)return DD_INVALID;
 for(size_t i=0;i<n;++i)t->text[i]=p[i];
 t->size=n;return DD_OK;
}
enum dd_status dd_stream_seal_empty(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now){
 if(!s||!s->channel||!id)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t)return DD_STALE;
 if(!eq(e,t->source)||!dd_endpoint_valid(s,e))return DD_DENIED;
 if(t->selection_epoch!=s->channel->sessions->selection_epoch||now>=t->deadline||!dd_endpoint_valid(s,t->target))return DD_STALE;
 if(!t->streaming||t->content_type!=DD_TYPE_FILE||t->total||t->empty_ready)return DD_INVALID;
 if(t->phase!=DD_ACCEPTED)return t->phase==DD_OFFERED?DD_BUSY:DD_STALE;
 t->empty_ready=true;return DD_OK;
}
enum dd_status dd_file_name(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,uint8_t *out,size_t cap,size_t *written){
 if(!s||!out||!cap||cap>DD_FILE_NAME_LIMIT||!written)return DD_INVALID;
 struct dd_transfer *t=dd_lookup(s,id);if(!t)return DD_STALE;
 enum dd_status r=target(s,e,id,now,t->phase);if(r!=DD_OK)return r;
 if(!t->streaming||t->content_type!=DD_TYPE_FILE||t->name_length>DD_FILE_NAME_LIMIT)return DD_INVALID;
 if(cap<t->name_length)return DD_CAPACITY;
 for(size_t i=0;i<t->name_length;i++)out[i]=t->name[i];
 *written=t->name_length;return DD_OK;
}
enum dd_status dd_stream_chunk(struct dd_service *s,struct dd_endpoint e,uint64_t id,uint64_t now,uint8_t *out,size_t cap,size_t *written){
 if(!s||!out||!cap||cap>DD_TEXT_MAX||!written)return DD_INVALID;
 enum dd_status r=target(s,e,id,now,DD_ACCEPTED);if(r!=DD_OK)return r;
 struct dd_transfer *t=dd_lookup(s,id);
 if(!t||!t->streaming)return DD_INVALID;
 if(!t->size){
  if(t->total||!t->empty_ready)return DD_BUSY;
  *written=0;t->phase=DD_DELIVERED;refresh(t,now);return DD_OK;
 }
 if(cap<t->size)return DD_CAPACITY;
 for(size_t i=0;i<t->size;++i)out[i]=t->text[i];
 *written=t->size;t->consumed+=t->size;t->size=0;wipe(t->text,sizeof t->text);
 refresh(t,now);
 if(t->consumed==t->total)t->phase=DD_DELIVERED;
 return DD_OK;
}
