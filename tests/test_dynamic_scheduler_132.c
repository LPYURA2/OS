#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <styleos/process_scheduler.h>
#include <styleos/runtime_tick_860.h>
#include <styleos/physical_memory_132.h>
#define N 65u
#define P 4096u
#define SAFE UINT64_C(0x1000)
struct alloc_ctx {struct pm132_table_store store;bool deny;};
static void *alloc(void *v,size_t n){struct alloc_ctx *c=v;return c->deny?0:pm132_table_allocate(&c->store,n);}
static void release(void *v,void *p,size_t n){struct alloc_ctx *c=v;assert(pm132_table_release(&c->store,p,n));}
static bool resize(void *v,void *p,size_t a,size_t b){struct alloc_ctx *c=v;return (!c->deny||b<=a)&&pm132_table_resize(&c->store,p,a,b);}
static struct kr132_allocator allocator(struct alloc_ctx *c){return (struct kr132_allocator){c,alloc,release,resize};}
static void audit(struct pm132 *pool,const struct alloc_ctx *a,const struct alloc_ctx *b,const struct pr_table *p,const struct ps_dispatcher *d){
 struct pm132_table_binding bindings[]={
 {&a->store,p->dynamic_processes.data,(size_t)pr_capacity(p)*sizeof(struct pr_entry)},
 {&b->store,d->dynamic_slots.data,(size_t)ps_capacity(d)*sizeof(struct ps_slot)}};
 assert(pm132_tables_match(pool,bindings,2));
 unsigned count=0;
 for(unsigned i=0;i<ps_capacity(d);i++){
  const struct ps_slot *s=&ps_records_const(d)[i];
  if(!s->pid){assert(!s->handle&&!s->user_root);continue;}
  const struct pr_entry *r=pr_find(p,s->pid);
  assert(r&&r->scheduler_handle==s->handle&&r->page_root==s->user_root);
  ++count;
 }
 assert(count==pr_snapshot(p,0,0,true));
}
int main(void){
 enum { PAGES=64 };
 unsigned char *mem=aligned_alloc(P,PAGES*P);struct pm132_page *ledger=calloc(PAGES,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={UINT64_C(0x100000000),PAGES,mem,ledger,PAGES*sizeof *ledger};
 struct pm132 pool={0};struct alloc_ctx a={0},b={0};struct pr_table p;struct ps_dispatcher d;
 assert(pm132_init(&pool,&region,1)&&pm132_table_start_shared(&a.store,&pool,0x500)&&pm132_table_start_shared(&b.store,&pool,0x501));
 pr_init(&p);assert(ps_init(&d,&p,SAFE)==PS_OK);
 assert(kr132_configure(&p.dynamic_processes,allocator(&a))&&ps_configure(&d,allocator(&b)));
 audit(&pool,&a,&b,&p,&d);
 unsigned slot=99;uint32_t pid=99;
 assert(ps_next(&d,&slot,&pid)==PS_EMPTY&&slot==99&&pid==99);
 assert(ps_register(&d,1,1,2*P,0,"sparse",&pid)==PS_ARGUMENT&&pid==99);
 /* Independent allocation failures must publish neither PID nor context. */
 b.deny=true;assert(ps_register(&d,0,1,2*P,0,"OOM",&pid)==PS_FULL&&pid==99&&!ps_capacity(&d)&&p.next_pid==1);
 b.deny=false;a.deny=true;assert(ps_register(&d,0,1,2*P,0,"OOM",&pid)==PS_REGISTRY_ERROR&&pid==99&&!ps_capacity(&d)&&p.next_pid==1);
 a.deny=false;audit(&pool,&a,&b,&p,&d);
 uint32_t ids[N];
 for(unsigned i=0;i<N;i++){
  assert(ps_register(&d,i,i+1,(i+2)*P,0,"App",&ids[i])==PS_OK&&ids[i]==i+1);
  audit(&pool,&a,&b,&p,&d);
 }
 assert(ps_capacity(&d)>=N&&pr_capacity(&p)>=N);
 assert(ps_register(&d,N,1,(N+2)*P,0,"duplicate",&pid)==PS_EVIDENCE);
 assert(ps_register(&d,N,N+1,2*P,0,"duplicate root",&pid)==PS_EVIDENCE);
 assert(ps_next(&d,&slot,&ps_records(&d)[0].pid)==PS_ARGUMENT);
 assert(ps_register(&d,N,N+1,(N+2)*P,0,"alias",&pr_records(&p)[0].pid)==PS_ARGUMENT);
 /* Walk all 65 records in deterministic order twice; second round uses
  * the timer-receipt path. Host model only: no CPU frame or CPL3 execution. */
 for(unsigned round=0;round<2;round++)for(unsigned i=0;i<N;i++){
  assert(ps_next(&d,&slot,&pid)==PS_OK&&slot==i&&pid==ids[i]);
  assert(ps_register(&d,N,N+1,(N+2)*P,0,"active",&pid)==PS_STATE);
  assert(ps_accept(&d,i,i+2,(i+2)*P,SAFE,PS_YIELD)==PS_EVIDENCE);
  if(!round){assert(ps_accept(&d,i,i+1,(i+2)*P,SAFE,PS_YIELD)==PS_OK);}
  else{
   struct rt860_tick t={.slot=i,.dispatch=d.dispatches,.pid=ids[i],.handle=i+1,.child_root=(i+2)*P,.safe_root=SAFE,.vector=0x50,.isr=1,.eoi=1,.safe_flags=2};
   --t.dispatch;assert(ps_tick_860(&d,&t)==PS_EVIDENCE);++t.dispatch;
   assert(ps_tick_860(&d,&t)==PS_OK&&pr_find(&p,ids[i])->cpu_ticks==1);
  }
 }
 /* A waiting process is skipped; it remains in the exact ownership audit. */
 assert(pr_transition(&p,ids[0],1,PR_WAITING)==PR_OK);
 assert(ps_next(&d,&slot,&pid)==PS_OK&&slot==1);
 assert(ps_accept(&d,1,2,3*P,SAFE,PS_YIELD)==PS_OK);
 assert(pr_transition(&p,ids[0],1,PR_READY)==PR_OK);
 /* Terminal events, out-of-order reaping, stable indices and reuse. */
 for(unsigned i=0;i<N;i++){
  assert(ps_next(&d,&slot,&pid)==PS_OK);
  assert(ps_accept(&d,slot,(uint64_t)slot+1,(slot+2)*P,SAFE,i&1?PS_EXIT:PS_FAULT)==PS_OK);
 }
 assert(ps_next(&d,&slot,&pid)==PS_EMPTY);
 assert(ps_reap(&d,32,1)==PS_EVIDENCE&&ps_reap(&d,32,33)==PS_OK);
 assert(ps_register(&d,32,N+1,35*P,0,"root occupied",&pid)==PS_EVIDENCE);
 assert(ps_register(&d,32,N+1,(32+2)*P,0,"reuse",&pid)==PS_OK&&pid>N);
 assert(ps_next(&d,&slot,&pid)==PS_OK&&slot==32);
 assert(ps_accept(&d,32,33,34*P,SAFE,PS_EXIT)==PS_EVIDENCE);
 assert(ps_accept(&d,32,N+1,34*P,SAFE,PS_EXIT)==PS_OK);
 assert(ps_reap(&d,32,N+1)==PS_OK);
 for(unsigned i=N;i>0;i--)if(i!=33)assert(ps_reap(&d,i-1,i)==PS_OK);
 audit(&pool,&a,&b,&p,&d);
 assert(!ps_capacity(&d)&&!pr_capacity(&p)&&!d.next&&d.current==-1);
 struct pm132_stats st;assert(pm132_stats(&pool,&st)&&!st.used);
 for(size_t i=0;i<PAGES*P;i++)assert(!mem[i]);
 free(mem);free(ledger);
 puts("PM132 dynamic scheduler: 65 registered contexts, round-robin/tick receipts, wait/exit/fault, OOM, stale handle and full reclaim PASS (host model)");return 0;
}
