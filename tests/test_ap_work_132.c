#define _GNU_SOURCE
#include <styleos/ap_work_132.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sched.h>
#define N 8u
#define ROUNDS 128u
static struct ap132_work boxes[N];
static struct ap132_work_ticket tickets[N];
static struct payload {size_t lane; unsigned round,result;} inputs[N];
static pthread_barrier_t overlap;
static void sync_all(void){int e=pthread_barrier_wait(&overlap);assert(!e||e==PTHREAD_BARRIER_SERIAL_THREAD);}
static void execute(size_t lane,void *opaque){
 struct payload *p=opaque;assert(lane==p->lane);
 /* This barrier cannot be passed by sequential execution. All eight
  * mailboxes must have independently claimed their commands. */
 sync_all();
 p->result=p->round*100u+(unsigned)lane;
 sync_all();
}
static void *worker(void *opaque){
 const size_t i=*(size_t *)opaque; struct ap132_work *m=&boxes[i];
 struct ap132_work_ticket old={0};
 for(unsigned k=1;k<=ROUNDS;k++){
  while(atomic_load_explicit(&m->state,memory_order_acquire)!=AP132_READY)sched_yield();
  struct ap132_work_ticket t={0};
  assert(!ap132_claim(m,i+2,0x1000,&t));assert(!ap132_claim(m,i+1,0x2000,&t));
  assert(ap132_claim(m,i+1,0x1000,&t));assert(t.serial==k);
  assert(!ap132_claim(m,i+1,0x1000,&t));assert(!ap132_complete(m,old));
  struct ap132_work_ticket bad=t;bad.root+=4096;assert(!ap132_complete(m,bad));
  m->work(t.lane,m->arg);
  assert(ap132_complete(m,t));old=t;
 }
 return 0;
}
int main(void){
 pthread_t workers[N];size_t ids[N];
 assert(!pthread_barrier_init(&overlap,0,N));
 for(size_t i=0;i<N;i++){atomic_init(&boxes[i].state,AP132_IDLE);ids[i]=i;assert(!pthread_create(&workers[i],0,worker,&ids[i]));}
 for(unsigned k=1;k<=ROUNDS;k++){
  for(size_t i=0;i<N;i++){
   assert(ap132_idle(&boxes[i]));inputs[i]=(struct payload){i+1,k,0};
   struct ap132_work_ticket rejected={0};
   assert(!ap132_publish(&boxes[i],i+1,0x1001,execute,&inputs[i],&rejected));
   assert(ap132_publish(&boxes[i],i+1,0x1000,execute,&inputs[i],&tickets[i]));
   assert(!ap132_publish(&boxes[i],i+1,0x1000,execute,&inputs[i],&rejected));
  }
  /* Collect in reverse order, with foreign/stale serial refusal. */
  for(size_t j=N;j>0;j--){size_t i=j-1;struct ap132_work_ticket t=tickets[i];
   struct ap132_work_ticket bad=t;bad.lane=i+2;
   assert(!ap132_collect(&boxes[i],bad));
   bad=t;bad.serial--;assert(!ap132_collect(&boxes[i],bad));
   while(!ap132_collect(&boxes[i],t))sched_yield();
   assert(inputs[i].result==k*100+i+1&&ap132_idle(&boxes[i]));
   assert(!ap132_collect(&boxes[i],t)&&!boxes[i].arg&&!boxes[i].work&&!boxes[i].root);
  }
 }
 for(size_t i=0;i<N;i++)assert(!pthread_join(workers[i],0));
 assert(!pthread_barrier_destroy(&overlap));
 boxes[0].serial=UINT64_MAX;assert(!ap132_publish(&boxes[0],1,0x1000,execute,&inputs[0],&tickets[0]));
 printf("AP132: %u simultaneous mailbox workers, %u actual overlapping commands; wrong lane/root, stale receipt, duplicate and wrap refusal PASS\n",N,N*ROUNDS);
 return 0;
}
