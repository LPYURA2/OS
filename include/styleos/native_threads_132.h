#ifndef STYLEOS_NATIVE_THREADS_132_H
#define STYLEOS_NATIVE_THREADS_132_H
#include <styleos/fx_context_849.h>
#include <styleos/user_root_846.h>
#include <styleos/user_processes.h>
#include <styleos/runtime_bank_862.h>
/* Process-local preemptible contexts. The existing scheduler still owns one
 * dispatch ticket per address space; a wave can additionally borrow distinct
 * ready sibling contexts under that same pinned owner. All mutations run on the quiescent
 * supervisor, after FP and integer return; no user pointer is retained.
 * Stack ranges are agreed within one trust domain, not memory isolation
 * between threads. The caller supplies committed stack space from its ELF. */
#define TH132_CREATE UINT64_C(0x160)
#define TH132_EXIT UINT64_C(0x161)
#define TH132_JOIN UINT64_C(0x162)
#define TH132_CREATE_STACK UINT64_C(0x163)
enum th132_status {TH132_OK,TH132_INVALID,TH132_NO_MEMORY,TH132_BUSY,TH132_MISSING};
struct th132_request {uint64_t entry,arg,low,high,main_low;};
_Static_assert(sizeof(struct th132_request)==40,"thread request ABI");
struct th132_owner {uint32_t pid;uint64_t root,generation;};
struct th132_record {
 struct th132_owner owner;
 uint64_t id,low,high,result;
 bool active,done,managed,stack_freed;
 struct rt865_wait wait; /* Exact broker receipt; no borrowed user pointer. */
 struct up_context ctx;
 struct s849_image fp;
};
struct th132_bank {struct kr132_table records;uint64_t serial;};
static inline bool th132_same(struct th132_owner a,struct th132_owner b){return a.pid&&a.pid==b.pid&&a.root==b.root&&a.generation==b.generation;}
static inline struct th132_record *th132_rows(struct th132_bank *b){return b->records.data;}
static inline bool th132_shape(const struct th132_bank *b){return b&&kr132_enabled(&b->records)&&kr132_shape(&b->records,sizeof(struct th132_record));}
static inline struct th132_record *th132_active(struct th132_bank *b,struct th132_owner o){
 if(!th132_shape(b))return 0;
 for(unsigned i=0;i<b->records.capacity;i++)if(th132_same(th132_rows(b)[i].owner,o)&&th132_rows(b)[i].active)return &th132_rows(b)[i];
 return 0;
}
static inline enum th132_status th132_create_inner(struct th132_bank *b,struct th132_owner o,struct s846_extent e,
 const struct up_context *current,const struct th132_request *q,uint32_t mask,uint64_t *id,bool managed){
 if(!th132_shape(b)||!o.pid||!o.root||(o.root&4095)||!o.generation||!current||!q||!id||
    !kr132_separate(&b->records,sizeof(struct th132_record),q,sizeof *q)||
    !kr132_separate(&b->records,sizeof(struct th132_record),id,sizeof *id)||
    !kr132_separate(&b->records,sizeof(struct th132_record),current,sizeof *current)||
    !s846_extent_valid(e))return TH132_INVALID;
 const uint64_t end=s846_stack(e)+(uint64_t)e.stack*4096;
 if(q->entry<s846_code(e)||q->entry>=s846_code(e)+(uint64_t)e.code*4096||q->low>=q->high||
    (q->low&4095)||(q->high&4095)||(q->main_low&4095)||q->main_low<s846_stack(e)||q->main_low>=end||b->serial==UINT64_MAX)return TH132_INVALID;
 if(managed){
  uint64_t pages=(q->high-q->low)/S846_PAGE;
  if(pages>UINT32_MAX||!s846_extent_valid(s846_thread_extent(e,q->low,(unsigned)pages))||
     (q->low<end&&s846_stack(e)<q->high))return TH132_INVALID;
 }else if(q->low<s846_stack(e)||q->high>q->main_low)return TH132_INVALID;
 struct th132_record *active=th132_active(b,o);bool first=!active;
 if(first&&(current->sp<=q->main_low||current->sp>end))return TH132_INVALID;
 for(unsigned i=0;i<b->records.capacity;i++){
  const struct th132_record *r=&th132_rows(b)[i];if(!th132_same(r->owner,o))continue;
  if(first||(!r->id&&r->low!=q->main_low)||(!r->stack_freed&&q->low<r->high&&r->low<q->high))return TH132_INVALID;
 }
 struct s849_image clean;if(!s849_image_reset(&clean,mask))return TH132_INVALID;
 unsigned empty[2],n=0,need=first?2:1;
 while(n<need){
  n=0;for(unsigned i=0;i<b->records.capacity&&n<need;i++)if(!th132_rows(b)[i].owner.pid)empty[n++]=i;
  if(n==need)break;
  if(!kr132_grow(&b->records,sizeof(struct th132_record))){kr132_reclaim(&b->records,sizeof(struct th132_record));return TH132_NO_MEMORY;}
 }
 if(first)th132_rows(b)[empty[0]]=(struct th132_record){.owner=o,.low=q->main_low,.high=end,.active=true};
 struct th132_record *r=&th132_rows(b)[empty[need-1]];
 *r=(struct th132_record){.owner=o,.id=++b->serial,.low=q->low,.high=q->high,.managed=managed,.ctx={.pc=q->entry,.sp=q->high-8,.status=2,.cs=current->cs,.ss=current->ss},.fp=clean};
 r->ctx.gpr[5]=q->arg; /* SysV x86-64 first argument; entry MUST call thread_exit. */
 *id=r->id;return TH132_OK;
}
static inline enum th132_status th132_create(struct th132_bank *b,struct th132_owner o,struct s846_extent e,
 const struct up_context *current,const struct th132_request *q,uint32_t mask,uint64_t *id){return th132_create_inner(b,o,e,current,q,mask,id,false);}
/* Only a supervisor with a committed, independently guarded VM allocation
 * may invoke this entry. An application cannot nominate arbitrary memory. */
static inline enum th132_status th132_create_managed(struct th132_bank *b,struct th132_owner o,struct s846_extent e,
 const struct up_context *current,const struct th132_request *q,uint32_t mask,uint64_t *id){return th132_create_inner(b,o,e,current,q,mask,id,true);}
static inline struct s846_extent th132_extent(const struct th132_record *r,struct s846_extent e){
 if(!r||!r->managed)return e;
 if(r->stack_freed||r->high<=r->low||(r->high-r->low)/S846_PAGE>UINT32_MAX)return (struct s846_extent){0};
 return s846_thread_extent(e,r->low,(unsigned)((r->high-r->low)/S846_PAGE));
}
static inline bool th132_stack_owned(struct th132_bank *b,struct th132_owner o,uint64_t base){
 if(!th132_shape(b))return false;
 for(unsigned i=0;i<b->records.capacity;i++){
  const struct th132_record *r=&th132_rows(b)[i];if(th132_same(r->owner,o)&&r->managed&&!r->stack_freed&&r->low==base)return true;
 }
 return false;
}
static inline enum th132_status th132_exit(struct th132_bank *b,struct th132_owner o,uint64_t result){
 struct th132_record *r=th132_active(b,o);if(!r||!r->id||r->done||r->wait.kind)return TH132_INVALID;
 r->done=true;r->result=result;return TH132_OK;
}
static inline enum th132_status th132_join(struct th132_bank *b,struct th132_owner o,uint64_t id,uint64_t *out){
 if(!th132_shape(b)||!id||!out||!kr132_separate(&b->records,sizeof(struct th132_record),out,sizeof *out))return TH132_INVALID;
 for(unsigned i=0;i<b->records.capacity;i++){
  struct th132_record *r=&th132_rows(b)[i];if(!th132_same(r->owner,o)||r->id!=id)continue;
  if(!r->done||r->active||(r->managed&&!r->stack_freed))return TH132_BUSY;
  *out=r->result;kr132_zero(r,sizeof *r);kr132_reclaim(&b->records,sizeof *r);return TH132_OK;
 }
 return TH132_MISSING;
}
/* Only the supervisor can park a thread after committing its actual broker
 * return. A token of zero is a valid implicit input port, never a file ID. */
static inline bool th132_wait_valid(enum rt865_wait_kind kind,uint64_t token){
 return (kind==RT865_WAIT_INPUT&&token<=UINT32_MAX)||(kind==RT865_WAIT_FILE&&token);
}
static inline bool th132_park(struct th132_bank *b,struct th132_owner o,enum rt865_wait_kind kind,uint64_t token){
 struct th132_record *r=th132_active(b,o);
 if(!r||r->done||r->wait.kind||!th132_wait_valid(kind,token))return false;
 r->wait=(struct rt865_wait){kind,token};return true;
}
static inline bool th132_wake(struct th132_bank *b,struct th132_owner o,uint64_t id,enum rt865_wait_kind kind,uint64_t token){
 if(!th132_shape(b)||!th132_wait_valid(kind,token))return false;
 for(unsigned i=0;i<b->records.capacity;i++){
  struct th132_record *r=&th132_rows(b)[i];
  if(th132_same(r->owner,o)&&r->id==id&&!r->done&&r->wait.kind==(uint64_t)kind&&r->wait.token==token){r->wait=(struct rt865_wait){0};return true;}
 }
 return false;
}
static inline bool th132_ready(struct th132_bank *b,struct th132_owner o){
 if(!th132_shape(b))return false;
 for(unsigned i=0;i<b->records.capacity;i++){
  const struct th132_record *r=&th132_rows(b)[i];
  if(th132_same(r->owner,o)&&!r->done&&!r->wait.kind)return true;
 }
 return false;
}
/* The BSP selects an exact detached ready sibling after all wave CPUs join.
 * Selection swaps its saved context with the carrier; even a blocked or done
 * carrier may be replaced. No table pointer may survive a broker call. */
static inline struct th132_record *th132_find(struct th132_bank *b,struct th132_owner o,uint64_t id){
 if(!th132_shape(b))return 0;
 for(unsigned i=0;i<b->records.capacity;i++){
  struct th132_record *r=&th132_rows(b)[i];
  if(th132_same(r->owner,o)&&r->id==id)return r;
 }
 return 0;
}
static inline bool th132_select(struct th132_bank *b,struct th132_owner o,uint64_t id,struct up_context *ctx,struct s849_image *fp,uint32_t mask){
 if(!th132_shape(b)||!ctx||!fp||!s849_image_valid(fp,mask)||
    !kr132_separate(&b->records,sizeof(struct th132_record),ctx,sizeof *ctx)||
    !kr132_separate(&b->records,sizeof(struct th132_record),fp,sizeof *fp))return false;
 struct th132_record *active=th132_active(b,o),*next=th132_find(b,o,id);
 if(!active||!next||next->done||next->wait.kind||!s849_image_valid(&next->fp,mask))return false;
 if(next==active)return false;
 if(active->done){kr132_zero(&active->ctx,sizeof active->ctx);kr132_zero(&active->fp,sizeof active->fp);}
 else{active->ctx=*ctx;active->fp=*fp;}
 active->active=false;*ctx=next->ctx;*fp=next->fp;next->active=true;
 kr132_zero(&next->ctx,sizeof next->ctx);kr132_zero(&next->fp,sizeof next->fp);return true;
}
/* One exact saved context and FP image are in the process bank. Switch to
 * the next ready sibling; terminated siblings retain only their join result.
 * All hardware jobs must have joined before rotating the carrier. */
static inline bool th132_rotate(struct th132_bank *b,struct th132_owner o,struct up_context *ctx,struct s849_image *fp,uint32_t mask){
 if(!th132_shape(b)||!ctx||!fp||!s849_image_valid(fp,mask)||
    !kr132_separate(&b->records,sizeof(struct th132_record),ctx,sizeof *ctx)||
    !kr132_separate(&b->records,sizeof(struct th132_record),fp,sizeof *fp))return false;
 struct th132_record *active=th132_active(b,o),*next=0,*first=0,*blocked=0;
 if(!active)return true;
 for(unsigned i=0;i<b->records.capacity;i++){
  struct th132_record *r=&th132_rows(b)[i];if(!th132_same(r->owner,o)||r->done||r->active)continue;
  if(r->wait.kind){if(!blocked||r->id<blocked->id)blocked=r;continue;}
  if(!first||r->id<first->id)first=r;
  if(r->id>active->id&&(!next||r->id<next->id))next=r;
 }
 if(!next)next=first;
 /* When the last runnable worker exits, promote a blocked sibling as
  * the process-bank carrier. The caller must park the process before any
  * dispatch. If the current carrier is merely blocked, leave it in place. */
 if(!next&&active->done)next=blocked;
 if(!next)return !active->done;
 if(!s849_image_valid(&next->fp,mask))return false;
 if(active->done){kr132_zero(&active->ctx,sizeof active->ctx);kr132_zero(&active->fp,sizeof active->fp);}
 else{active->ctx=*ctx;active->fp=*fp;}
 active->active=false;*ctx=next->ctx;*fp=next->fp;next->active=true;
 kr132_zero(&next->ctx,sizeof next->ctx);kr132_zero(&next->fp,sizeof next->fp);return true;
}
static inline void th132_reap(struct th132_bank *b,struct th132_owner o){
 if(!th132_shape(b))return;
 for(unsigned i=0;i<b->records.capacity;i++)if(th132_same(th132_rows(b)[i].owner,o))kr132_zero(&th132_rows(b)[i],sizeof(struct th132_record));
 kr132_reclaim(&b->records,sizeof(struct th132_record));
}
#endif
