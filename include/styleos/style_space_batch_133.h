#ifndef STYLEOS_SPACE_BATCH_133_H
#define STYLEOS_SPACE_BATCH_133_H
#include <styleos/style_space_exchange_133.h>
#include <styleos/style_space_create_133.h>
/* One supervisor-owned operation over a complete group of installed clients.
 * Callers supply a monotonic clock and serialize poll/prepare/commit. A
 * timeout or refusal cancels only requests acquired by this operation. */
struct sp133_batch_spec {
 struct nas133_live_call owner;
 const struct sp133_package_id *package;
 uint64_t schema;
 const uint8_t *state;size_t bytes;
};
struct sp133_batch_member {struct nas133_live_call owner;uint64_t request;};
struct sp133_batch {
 struct sp133_exchanges *queue;
 struct sp133_batch_member *members;
 size_t count,capacity;
 uint64_t deadline,last;
 enum sp133_exchange_mode mode;
 bool ready;
};
static inline void sp133_batch_cancel(struct sp133_batch *b){
 if(!b||!b->members)return;
 for(size_t i=0;i<b->count;i++)(void)sp133_exchange_cancel(b->queue,b->members[i].request);
 sp133_exchange_wipe(b->queue,b->members,b->capacity*sizeof *b->members);
 *b=(struct sp133_batch){0};
}
static inline enum po64_status sp133_batch_begin(struct sp133_batch *b,struct sp133_exchanges *q,
 const struct po64_service *fs,const struct usr_runtime *u,enum sp133_exchange_mode mode,
 const struct sp133_batch_spec *spec,size_t count,uint64_t now,uint64_t timeout){
 if(!b||!q||!q->memory.allocate||!q->memory.release||!fs||!u||!spec||!count||
    count>SIZE_MAX/sizeof(struct sp133_batch_member)||!timeout||timeout>UINT64_MAX-now)return PO64_INVALID;
 if(b->members)return PO64_BUSY;
 if(mode!=SP133_CAPTURE&&mode!=SP133_APPLY)return PO64_INVALID;
 /* Preflight every exact package owner and reject duplicate processes. */
 for(size_t i=0;i<count;i++){
  const struct sp133_batch_spec *s=&spec[i];struct nas133_entry e;struct sp133_package_id p;
  if(mode==SP133_CAPTURE?(s->package||s->schema||s->state||s->bytes):(!s->package||!s->schema||(s->bytes&&!s->state)))return PO64_INVALID;
  if(!nas133_live_entry(fs,u,&s->owner,&e)||!sp133_package_encode(&e,&p)||
     (s->package&&!sp133_exchange_package(&p,s->package)))return PO64_DENIED;
  for(size_t j=0;j<i;j++)if(spec[j].owner.pid==s->owner.pid)return PO64_INVALID;
 }
 struct sp133_batch_member *m=q->memory.allocate(q->memory.ctx,count*sizeof *m);if(!m)return PO64_FULL;
 *b=(struct sp133_batch){.queue=q,.members=m,.capacity=count,.deadline=now+timeout,.last=now,.mode=mode};
 for(size_t i=0;i<count;i++){
  uint64_t id=0;const struct sp133_batch_spec *s=&spec[i];
  enum po64_status rc=sp133_exchange_begin(q,fs,u,&s->owner,mode,s->package,s->schema,s->state,s->bytes,&id);
  if(rc!=PO64_OK){sp133_batch_cancel(b);return rc;}
  m[b->count++]=(struct sp133_batch_member){s->owner,id};
 }
 return PO64_OK;
}
static inline enum po64_status sp133_batch_poll(struct sp133_batch *b,const struct po64_service *fs,const struct usr_runtime *u,uint64_t now){
 if(!b||!b->members||!b->count)return PO64_STALE;
 if(now<b->last||now>=b->deadline){sp133_batch_cancel(b);return PO64_CANCELLED;}
 b->last=now;b->ready=false;bool pending=false;
 for(size_t i=0;i<b->count;i++){
  const struct sp133_batch_member *m=&b->members[i];struct sp133_live_state state;
  enum po64_status rc=sp133_exchange_result(b->queue,fs,u,&m->owner,m->request,&state);
  if(rc==PO64_BUSY)pending=true;
  else if(rc!=PO64_OK){sp133_batch_cancel(b);return rc;}
 }
 if(pending)return PO64_BUSY;
 b->ready=true;return PO64_OK;
}
/* Results are borrowed until cancellation. Recheck ALL members before
 * exposing any single response, including after a previously successful poll. */
static inline enum po64_status sp133_batch_state(const struct sp133_batch *b,const struct po64_service *fs,
 const struct usr_runtime *u,size_t index,struct sp133_live_state *out){
 if(!b||!b->members||!out||index>=b->count)return PO64_INVALID;
 if(!b->ready)return PO64_BUSY;
 for(size_t i=0;i<b->count;i++){
  const struct sp133_batch_member *m=&b->members[i];struct sp133_live_state v;
  enum po64_status rc=sp133_exchange_result(b->queue,fs,u,&m->owner,m->request,&v);if(rc!=PO64_OK)return rc;
 }
 const struct sp133_batch_member *m=&b->members[index];
 return sp133_exchange_result(b->queue,fs,u,&m->owner,m->request,out);
}
/* Mixed-window provider. Existing trusted built-ins remain independent;
 * installed clients must have a completed response in this very batch. */
struct sp133_batch_provider {
 const struct sp133_batch *batch;const struct po64_service *fs;const struct usr_runtime *users;
 sp133_live_provider builtin;void *context;
};
static inline enum po64_status sp133_batch_capture_provider(void *ctx,const struct nwc_task *t,struct sp133_live_state *out){
 const struct sp133_batch_provider *p=ctx;
 if(!p||!t||!p->batch||!p->users||!p->fs||p->batch->mode!=SP133_CAPTURE)return PO64_INVALID;
 struct nas133_live_call call={t->pid,t->generation,t->root,p->users->selection_epoch};
 for(size_t i=0;i<p->batch->count;i++)if(sp133_exchange_owner(&call,&p->batch->members[i].owner))
  return sp133_batch_state(p->batch,p->fs,p->users,i,out);
 struct nas133_entry ignored;
 if(nas133_live_entry(p->fs,p->users,&call,&ignored))return PO64_DENIED;
 return p->builtin?p->builtin(p->context,t,out):PO64_DENIED;
}
/* Every request must correspond to exactly one selected live window. The
 * original collector rechecks lifetimes, geometry and focus before commit. */
static inline enum po64_status sp133_batch_prepare_create(struct sp133_batch_provider *p,struct po64_service *fs,
 const struct nwc_service *n,const struct sp133_selection *s,const uint32_t *order,size_t count,uint32_t focus,
 struct sp133_capture_window *windows,size_t cap,const uint8_t *name,size_t length,struct sp133_create_request *out){
 if(!p||!p->batch||!p->batch->members||p->fs!=fs||!n||p->users!=n->sessions||!s||!sp133_selection_current(n,s))return PO64_STALE;
 if(!p->batch->ready)return PO64_BUSY;
 for(size_t i=0;i<p->batch->count;i++){
  size_t found=0;const struct nas133_live_call *o=&p->batch->members[i].owner;
  for(size_t j=0;j<s->count;j++){
   const struct nwc_task *t=&s->items[j];struct nas133_live_call c={t->pid,t->generation,t->root,s->epoch};
   if(sp133_exchange_owner(o,&c))found++;
  }
  if(found!=1)return PO64_STALE;
 }
 return sp133_create_prepare(fs,n,s,order,count,focus,sp133_batch_capture_provider,p,windows,cap,name,length,out);
}
#endif
