#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/runtime_bank_862.h>
#include <styleos/physical_memory_132.h>
#define N 65u
#define P 4096u
#define SAFE UINT64_C(0x1000)
struct alloc_ctx {struct pm132_table_store store;bool deny;};
static void *alloc(void *v,size_t n){struct alloc_ctx *c=v;return c->deny?0:pm132_table_allocate(&c->store,n);}
static void release(void *v,void *p,size_t n){struct alloc_ctx *c=v;assert(pm132_table_release(&c->store,p,n));}
static bool resize(void *v,void *p,size_t a,size_t b){struct alloc_ctx *c=v;return (!c->deny||b<=a)&&pm132_table_resize(&c->store,p,a,b);}
static struct kr132_allocator allocator(struct alloc_ctx *c){return (struct kr132_allocator){c,alloc,release,resize};}
static struct pr_table p;
static struct ws_service w;
static struct dpr_service d;
static struct rt862_bank bank;
static void audit(struct pm132 *pool,struct alloc_ctx a[3]){
 struct pm132_table_binding bindings[]={
 {&a[0].store,p.dynamic_processes.data,(size_t)pr_capacity(&p)*sizeof(struct pr_entry)},
 {&a[1].store,d.dispatcher.dynamic_slots.data,(size_t)ps_capacity(&d.dispatcher)*sizeof(struct ps_slot)},
 {&a[2].store,bank.dynamic_slots.data,(size_t)rt862_capacity(&bank)*sizeof(struct rt862_bank_slot)}};
 assert(pm132_tables_match(pool,bindings,3));
}
static struct rt862_selection select_slot(unsigned i){
 unsigned slot;uint32_t pid;assert(dpr_dispatch(&d,&slot,&pid)==PS_OK&&slot==i);
 const struct ps_slot *s=&ps_records_const(&d.dispatcher)[slot];
 return (struct rt862_selection){slot,d.dispatcher.dispatches,pid,s->handle,s->user_root,SAFE};
}
static struct rt860_tick receipt(struct rt862_selection t,struct up_context c){
 struct rt860_tick r={.slot=t.slot,.dispatch=t.dispatch,.pid=t.pid,.handle=t.handle,.child_root=t.child_root,.safe_root=SAFE,
 .frame_va=S846_IST+P-16-sizeof(struct s847_raw),.vector=0x50,.isr=1,.eoi=1,.safe_flags=2,
 .frame={.rip=c.pc,.rsp=c.sp,.cs=c.cs,.ss=c.ss,.rflags=c.status,.vector=0x50}};
 for(unsigned j=0;j<15;j++)r.frame.gpr[j]=c.gpr[j];
 return r;
}
int main(void){
 enum { PAGES=128 };
 unsigned char *mem=aligned_alloc(P,PAGES*P);struct pm132_page *ledger=calloc(PAGES,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={UINT64_C(0x100000000),PAGES,mem,ledger,PAGES*sizeof *ledger};
 struct pm132 pool={0};struct alloc_ctx a[3]={0};
 assert(pm132_init(&pool,&region,1));
 for(unsigned i=0;i<3;i++)assert(pm132_table_start_shared(&a[i].store,&pool,0x500+i));
 pr_init(&p);ws_init(&w);assert(dpr_start(&d,&p,&w,SAFE)==DPR_OK);
 assert(rt862_bank_open(&bank,&d,SAFE,0x5b,0x63));
 assert(!rt862_bank_configure(&bank,&d,allocator(&a[2])));
 assert(kr132_configure(&p.dynamic_processes,allocator(&a[0]))&&ps_configure(&d.dispatcher,allocator(&a[1])));
 assert(rt862_bank_configure(&bank,&d,allocator(&a[2])));audit(&pool,a);
 uint32_t untouched=99;assert(rt862_bank_admit(&bank,&d,SAFE,1,1,2*P,"gap",&untouched)==PS_EVIDENCE);
 for(unsigned i=0;i<3;i++){
  a[i].deny=true;assert(rt862_bank_admit(&bank,&d,SAFE,0,1,2*P,"OOM",&untouched)!=PS_OK);
  assert(untouched==99&&p.next_pid==1&&!rt862_capacity(&bank)&&!ps_capacity(&d.dispatcher)&&!pr_capacity(&p));
  a[i].deny=false;audit(&pool,a);
 }
 uint32_t pid[N];
 for(unsigned i=0;i<N;i++){
  struct up_context initial={.pc=S846_CODE,.sp=S846_STACK+P,.status=2,.cs=0x5b,.ss=0x63};initial.gpr[0]=100+i;
  assert(rt863_bank_admit_initial(&bank,&d,SAFE,i,i+1,(i+2)*P,"App",&initial,&pid[i])==PS_OK&&pid[i]==i+1);
  audit(&pool,a);
 }
 assert(rt862_capacity(&bank)>=N&&ps_capacity(&d.dispatcher)>=N);
 for(unsigned round=0;round<2;round++)for(unsigned i=0;i<N;i++){
  struct rt862_selection t=select_slot(i);struct up_context out={0};
  assert(!rt862_bank_enter(&bank,&d,&t,SAFE,&rt862_records(&bank)[i].context));
  assert(rt862_bank_enter(&bank,&d,&t,SAFE,&out)&&out.gpr[0]==100+i+round);
  struct rt860_tick r=receipt(t,out);r.frame.gpr[0]++;
  --r.dispatch;assert(rt862_bank_tick(&bank,&d,&t,SAFE,&r)==PS_EVIDENCE);++r.dispatch;
  assert(rt862_bank_tick(&bank,&d,&t,SAFE,&r)==PS_OK);
  assert(!rt862_bank_enter(&bank,&d,&t,SAFE,&out)&&pr_find(&p,pid[i])->cpu_ticks==round+1);
 }
 /* Real installed Explorer uses INPUT window 0 (unique own port).
  * Test both explicit and implicit windows, including slot 64 retirement. */
 assert(rt865_bank_wait_event(&bank,&d,SAFE,0,pid[0],1,2*P,RT865_WAIT_FILE,0,true)==PS_EVIDENCE);
 assert(rt865_bank_wait_event(&bank,&d,SAFE,0,pid[0],1,2*P,RT865_WAIT_INPUT,UINT64_C(0x100000000),true)==PS_EVIDENCE);
 assert(rt865_bank_wait_event(&bank,&d,SAFE,0,pid[0],1,2*P,RT865_WAIT_NONE,0,true)==PS_EVIDENCE);
 for(unsigned i=0;i<N;i++){
  enum rt865_wait_kind kind=i&1?RT865_WAIT_FILE:RT865_WAIT_INPUT;
  uint64_t token=i%4==0?0:i+100;
  assert(rt865_bank_wait_event(&bank,&d,SAFE,i,pid[i],i+1,(i+2)*P,kind,token,true)==PS_OK);
  assert(rt862_slot_const(&bank,i)->wait.kind==kind&&rt862_slot_const(&bank,i)->wait.token==token);
 }
 unsigned none=999;uint32_t no_pid=999;assert(dpr_dispatch(&d,&none,&no_pid)==PS_EMPTY);
 for(unsigned i=0;i<N-1;i++){
  enum rt865_wait_kind kind=i&1?RT865_WAIT_FILE:RT865_WAIT_INPUT;
  uint64_t token=i%4==0?0:i+100;
  assert(rt865_bank_wait_state(&bank,&d,SAFE,i,pid[i],i+1,(i+2)*P,false)==PS_EVIDENCE);
  assert(rt865_bank_wait_event(&bank,&d,SAFE,i,pid[i],i+2,(i+2)*P,kind,token,false)==PS_EVIDENCE);
  assert(rt865_bank_wait_event(&bank,&d,SAFE,i,pid[i],i+1,(i+2)*P,kind,token+1,false)==PS_EVIDENCE);
  assert(rt865_bank_wait_event(&bank,&d,SAFE,i,pid[i],i+1,(i+2)*P,kind==RT865_WAIT_FILE?RT865_WAIT_INPUT:RT865_WAIT_FILE,token,false)==PS_EVIDENCE);
  assert(rt865_bank_wait_event(&bank,&d,SAFE,i,pid[i],i+1,(i+2)*P,kind,token,false)==PS_OK);
  assert(!rt862_slot_const(&bank,i)->wait.kind&&!rt862_slot_const(&bank,i)->wait.token);
 }
 puts("PM132 typed wait receipts: 65 parked (17 implicit windows), 64 exact wakes, stale/wrong token and type denied; last implicit waiter retired PASS (host model)");
 for(unsigned i=N;i>0;i--){unsigned j=i-1;
  assert(rt865_bank_stop_ready(&bank,&d,SAFE,j,pid[j],j+1,(j+2)*P,true)==PS_OK);
  assert(!rt862_slot_const(&bank,j)->wait.kind&&!rt862_slot_const(&bank,j)->wait.token);
  assert(rt862_bank_release(&bank,&d,SAFE,j,pid[j],j+2,(j+2)*P)==PS_EVIDENCE);
  assert(rt862_bank_release(&bank,&d,SAFE,j,pid[j],j+1,(j+2)*P)==PS_OK);audit(&pool,a);
 }
 assert(!rt862_capacity(&bank)&&!ps_capacity(&d.dispatcher)&&!pr_capacity(&p));
 struct pm132_stats st;assert(pm132_stats(&pool,&st)&&!st.used);for(size_t i=0;i<PAGES*P;i++)assert(!mem[i]);
 free(mem);free(ledger);puts("PM132 dynamic integer bank: 65 contexts, 130 modeled ticks, OOM, stale/alias refusal, wait/wake and full reclaim PASS (host model)");return 0;
}
