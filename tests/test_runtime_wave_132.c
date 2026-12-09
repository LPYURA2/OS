#include <styleos/runtime_bank_862.h>
#include <styleos/fx_context_849.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define N 8u
#define ROUNDS 64u
static struct rt862_bank bank;
static struct dpr_service d;
static struct pr_table registry;
static struct ws_service windows;
static struct s849_bank fp;
static struct ps_lane lanes[N];
static void *allocate(void *ctx,size_t n){(void)ctx;return malloc(n);}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
int main(void){
 struct kr132_allocator a={0,allocate,release,0};
 struct s849_caps caps={.leaf1_edx=(1u<<0)|(1u<<24)|(1u<<25)|(1u<<26),.cr0=(1u<<1)|(1u<<5),.cr4=(1u<<9)|(1u<<10),.mxcsr_mask=0xffbf};
 uint32_t pids[N+1]={0};
 pr_init(&registry);ws_init(&windows);assert(dpr_start(&d,&registry,&windows,0x1000)==DPR_OK);
 assert(rt862_bank_open(&bank,&d,0x1000,0x5b,0x63)&&s865_fx_open(&fp,&caps));
 assert(kr132_configure(&registry.dynamic_processes,a)&&ps_configure(&d.dispatcher,a)&&rt862_bank_configure(&bank,&d,a)&&s849_configure(&fp,a));
 for(unsigned i=0;i<=N;i++){
  assert(rt862_bank_admit(&bank,&d,0x1000,i,i+1,0x2000+4096*i,"Native",&pids[i])==PS_OK);
  assert(s865_fx_bind(&fp,i,0x2000+4096*i,i+1));
  if(i<N)lanes[i].cpu_id=2*i+1;
 }
 assert(rt865_bank_wait_event(&bank,&d,0x1000,0,pids[0],1,0x2000,RT865_WAIT_INPUT,0,true)==PS_OK);
 for(unsigned k=0;k<ROUNDS;k++){
  assert(rt132_smp_wave_bind(&bank,&d,lanes,N)==PS_OK&&s849_smp_bind(&fp,&d.dispatcher));
  struct ps_ticket t[N];struct up_context ctx[N];struct s849_image images[N];
  for(unsigned i=0;i<N;i++){
   assert(rt132_smp_next(&bank,&d,lanes[i].cpu_id,&t[i],&ctx[i])==PS_OK&&t[i].slot!=0);
   assert(s849_smp_dispatch(&fp,t[i],&images[i]));
   assert(images[i].bytes[160]==k);
   images[i].bytes[160]=(uint8_t)(k+1);
  }
  assert(!s849_smp_wave_unbind(&fp)&&ps_smp_unbind(&d.dispatcher)==PS_STATE);
  struct pr_entry p;assert(pr_copy(&registry,pids[0],&p)&&p.state==PR_WAITING);
  for(unsigned i=0;i<N;i++)assert(pr_copy(&registry,t[i].pid,&p)&&p.state==PR_RUNNING);
  for(unsigned i=0;i<N;i++){
   uint64_t va=s132_ist_base(i)+4096-16-sizeof(struct s847_raw);
   struct s847_raw f={.rip=ctx[i].pc,.rsp=ctx[i].sp,.cs=ctx[i].cs,.ss=ctx[i].ss,.rflags=ctx[i].status,.vector=0x50};
   assert(!s849_smp_suspend(&fp,t[(i+1)%N],0));
   assert(s849_smp_suspend(&fp,t[i],&images[i]));
   assert(rt132_smp_return(&bank,&d,lanes[i].cpu_id,t[i],0x1000,2,&f,va,0,true,RT865_WAIT_NONE,0,0,0)==PS_OK);
  }
  assert(s849_smp_wave_unbind(&fp)&&ps_smp_unbind(&d.dispatcher)==PS_OK);
  assert(d.dispatcher.dispatches==(k+1)*N&&pr_copy(&registry,pids[0],&p)&&p.state==PR_WAITING);
 }
 assert(rt865_bank_wait_event(&bank,&d,0x1000,0,pids[0],1,0x2000,RT865_WAIT_INPUT,0,false)==PS_OK);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const struct up_context *cx=&rt862_slot_const(&bank,0)->context;
 struct s847_raw fatal={.rip=cx->pc,.rsp=cx->sp,.cs=cx->cs,.ss=cx->ss,.rflags=cx->status|0x200,.vector=6};
 uint64_t va=s132_ist_base(3)+4*4096-16-sizeof fatal;
 assert(rt132_bank_thread_terminal(&bank,&d,0x1000,0,pids[0],1,0x2000,&fatal,va,0,2)==PS_EVIDENCE);
 assert(rt132_bank_thread_terminal(&bank,&d,0x1000,0,pids[0],2,0x2000,&fatal,va,0,3)==PS_EVIDENCE);
 assert(rt132_bank_thread_terminal(&bank,&d,0x1000,0,pids[0],1,0x2000,&fatal,va,0,3)==PS_OK);
 struct pr_entry dead;assert(pr_copy(&registry,pids[0],&dead)&&dead.state==PR_FAULTED);
 assert(rt132_bank_thread_terminal(&bank,&d,0x1000,0,pids[0],1,0x2000,&fatal,va,0,3)==PS_EVIDENCE);
 assert(s849_retire(&fp,0,0x2000,1)&&rt862_bank_release(&bank,&d,0x1000,0,pids[0],1,0x2000)==PS_OK);
 puts("Detached sibling fatal return: CPU/frame/owner refusal, faulted process and full retire PASS (host model)");
#endif
 for(unsigned i=0;i<=N;i++){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(!i)continue;
#endif
  assert(rt865_bank_stop_ready(&bank,&d,0x1000,i,pids[i],i+1,0x2000+4096*i,true)==PS_OK);
  assert(s849_retire(&fp,i,0x2000+4096*i,i+1));
  assert(rt862_bank_release(&bank,&d,0x1000,i,pids[i],i+1,0x2000+4096*i)==PS_OK);
 }
 assert(!rt862_capacity(&bank)&&!ps_capacity(&d.dispatcher)&&!pr_capacity(&registry)&&!s849_capacity(&fp));
 printf("Installed wave model: %u waves, %u simultaneous tickets per wave, FP persistence, legacy waiter preserved, complete reclaim PASS\n",ROUNDS,N);
}
