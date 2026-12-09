#define _GNU_SOURCE
#include <styleos/runtime_bank_862.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#define N 8u
#define ROUNDS 64u
static struct rt862_bank bank;
static struct dpr_service d;
static struct pr_table registry;
static struct ws_service windows;
static struct ps_lane lanes[N];
static struct ps_ticket parked[N];
static pthread_mutex_t supervisor=PTHREAD_MUTEX_INITIALIZER;
static pthread_barrier_t barrier;
static void sync_workers(void){int e=pthread_barrier_wait(&barrier);assert(!e||e==PTHREAD_BARRIER_SERIAL_THREAD);}
static void *allocate(void *ctx,size_t n){(void)ctx;return malloc(n);}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
static void lock(void){assert(!pthread_mutex_lock(&supervisor));}
static void unlock(void){assert(!pthread_mutex_unlock(&supervisor));}
static void *worker(void *opaque){
 unsigned i=*(unsigned*)opaque;uint32_t cpu=lanes[i].cpu_id;
 const uint64_t va=s132_ist_base(i)+4096-16-sizeof(struct s847_raw);
 const uint64_t peer=s132_ist_base((i+1)%N)+4096-16-sizeof(struct s847_raw);
 struct ps_ticket previous={0};
 for(unsigned k=0;k<ROUNDS;k++){
  struct ps_ticket t={0};struct up_context ctx={0};
  lock();assert(rt132_smp_next(&bank,&d,cpu,&t,&ctx)==PS_OK);unlock();
  sync_workers(); /* all eight contexts simultaneously RUNNING */
  struct pr_entry entries[N];assert(pr_snapshot(&registry,entries,N,true)==N);
  for(unsigned j=0;j<N;j++)assert(entries[j].state==PR_RUNNING);
  sync_workers();
  struct s847_raw f={.rip=ctx.pc,.rsp=ctx.sp,.cs=ctx.cs,.ss=ctx.ss,.rflags=ctx.status,.vector=0x50};
  f.gpr[14]=t.pid;
  lock();
  assert(rt132_smp_return(&bank,&d,cpu,t,0x1000,2,&f,peer,0,true,RT865_WAIT_NONE,0,0,0)==PS_EVIDENCE);
  assert(rt132_smp_return(&bank,&d,cpu,t,0x1000,2,&f,va-8,0,true,RT865_WAIT_NONE,0,0,0)==PS_EVIDENCE);
  assert(rt132_smp_return(&bank,&d,lanes[(i+1)%N].cpu_id,t,0x1000,2,&f,va,0,true,RT865_WAIT_NONE,0,0,0)==PS_EVIDENCE);
  assert(rt132_smp_return(&bank,&d,cpu,t,0x1000,2,&f,va,0,true,RT865_WAIT_NONE,0,0,0)==PS_OK);
  struct pr_entry counted;assert(pr_copy(&registry,t.pid,&counted)&&counted.cpu_ticks==k+1);
  assert(rt132_smp_return(&bank,&d,cpu,t,0x1000,2,&f,va,0,true,RT865_WAIT_NONE,0,0,0)==PS_EVIDENCE);
  unlock();sync_workers();
  lock();assert(rt132_smp_next(&bank,&d,cpu,&t,&ctx)==PS_OK&&ctx.gpr[14]==t.pid);
  f=(struct s847_raw){.rip=ctx.pc,.rsp=ctx.sp,.cs=ctx.cs,.ss=ctx.ss,.rflags=ctx.status,.vector=128};
  f.gpr[0]=100;f.gpr[14]=t.pid;
  enum rt865_wait_kind kind=t.pid&1?RT865_WAIT_FILE:RT865_WAIT_INPUT;
  uint64_t token=kind==RT865_WAIT_FILE?t.pid:0;
  assert(rt132_smp_return(&bank,&d,cpu,t,0x1000,2,&f,va,0,false,kind,token,1,2)==PS_OK);
  parked[i]=t;unlock();sync_workers();
  lock();assert(rt132_smp_next(&bank,&d,cpu,&t,&ctx)==PS_EMPTY);
  struct ps_ticket other=parked[(i+1)%N];
  kind=other.pid&1?RT865_WAIT_FILE:RT865_WAIT_INPUT;token=kind==RT865_WAIT_FILE?other.pid:0;
  assert(rt132_smp_wake(&bank,&d,other,kind,token+1,0,0,false)==PS_EVIDENCE);
  if(previous.serial)assert(rt132_smp_wake(&bank,&d,previous,kind,token,0,0,false)==PS_EVIDENCE);
  unlock();sync_workers();
  lock();bool stop=k+1==ROUNDS;
  assert(rt132_smp_wake(&bank,&d,other,kind,token,other.pid+100,other.pid+200,stop)==PS_OK);
  assert(rt132_smp_wake(&bank,&d,other,kind,token,0,0,false)==PS_EVIDENCE);
  if(stop)assert(rt132_smp_release(&bank,&d,other)==PS_OK);
  else{const struct rt862_bank_slot *c=rt862_slot_const(&bank,other.slot);assert(c->context.gpr[0]==other.pid+100&&c->context.gpr[3]==other.pid+200);}
  previous=other;unlock();sync_workers();
 }
 return 0;
}
int main(void){
 struct kr132_allocator a={0,allocate,release,0};
 pr_init(&registry);ws_init(&windows);assert(dpr_start(&d,&registry,&windows,0x1000)==DPR_OK);
 assert(rt862_bank_open(&bank,&d,0x1000,0x5b,0x63));
 assert(kr132_configure(&registry.dynamic_processes,a)&&ps_configure(&d.dispatcher,a)&&rt862_bank_configure(&bank,&d,a));
 for(unsigned i=0;i<N;i++){uint32_t pid=0;assert(rt862_bank_admit(&bank,&d,0x1000,i,i+1,0x2000+4096*i,"Native",&pid)==PS_OK);lanes[i].cpu_id=2*i+1;}
 assert(rt132_smp_bind(&bank,&d,lanes,N)==PS_OK);
 assert(rt865_bank_wait_event(&bank,&d,0x1000,0,1,1,0x2000,RT865_WAIT_INPUT,0,true)==PS_EVIDENCE);
 pthread_t workers[N];unsigned ids[N];assert(!pthread_barrier_init(&barrier,0,N));
 for(unsigned i=0;i<N;i++){ids[i]=i;assert(!pthread_create(&workers[i],0,worker,ids+i));}
 for(unsigned i=0;i<N;i++)assert(!pthread_join(workers[i],0));
 assert(!pthread_barrier_destroy(&barrier));
 assert(ps_smp_unbind(&d.dispatcher)==PS_OK);
 assert(!rt862_capacity(&bank)&&!ps_capacity(&d.dispatcher)&&!pr_capacity(&registry));
 printf("Installed context bank SMP model: %u concurrent callers, %u ticks, %u waits, cross-CPU wake/stop and complete reclaim PASS\n",N,N*ROUNDS,N*ROUNDS);
 return 0;
}
