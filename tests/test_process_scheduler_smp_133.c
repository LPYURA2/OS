#define _GNU_SOURCE
#include <styleos/process_scheduler.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#define N 8u
#define JOBS 128u
#define ROUNDS 64u
static struct pr_table registry;
static struct ps_dispatcher dispatcher;
static struct ps_lane lanes[N];
static pthread_barrier_t barrier;
static _Atomic unsigned owned[JOBS],runs[JOBS];
static uint32_t pids[JOBS];
static void sync_workers(void){int e=pthread_barrier_wait(&barrier);assert(!e||e==PTHREAD_BARRIER_SERIAL_THREAD);}
static void *allocate(void *ctx,size_t n){(void)ctx;return malloc(n);}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
static void *worker(void *opaque){
    unsigned lane=*(unsigned*)opaque;uint32_t cpu=lanes[lane].cpu_id;
    struct ps_ticket previous={0};
    for(unsigned k=0;k<ROUNDS;k++){
        struct ps_ticket t={0};
        assert(ps_smp_next(&dispatcher,cpu,&t)==PS_OK);
        assert(t.cpu_id==cpu&&t.slot<JOBS&&pids[t.slot]==t.pid&&t.serial>previous.serial);
        assert(!atomic_exchange(&owned[t.slot],lane+1));
        assert(ps_smp_next(&dispatcher,cpu,&previous)==PS_STATE);
        assert(ps_smp_accept(&dispatcher,lanes[(lane+1)%N].cpu_id,t,t.user_root,0x1000,PS_YIELD)==PS_EVIDENCE);
        assert(ps_smp_accept(&dispatcher,cpu,t,t.user_root+4096,0x1000,PS_YIELD)==PS_EVIDENCE);
        if(previous.serial)assert(ps_smp_accept(&dispatcher,cpu,previous,previous.user_root,0x1000,PS_YIELD)==PS_EVIDENCE);
        sync_workers(); /* N contexts simultaneously RUNNING. */
        struct pr_entry records[JOBS];size_t n=pr_snapshot(&registry,records,JOBS,true);assert(n==JOBS);
        unsigned active=0;for(size_t i=0;i<n;i++)active+=records[i].state==PR_RUNNING;
        assert(active==N);assert(ps_smp_unbind(&dispatcher)==PS_STATE);
        sync_workers();
        assert(atomic_exchange(&owned[t.slot],0)==lane+1);atomic_fetch_add(&runs[t.slot],1);
        assert(ps_smp_accept(&dispatcher,cpu,t,t.user_root,0x1000,PS_YIELD)==PS_OK);
        previous=t;sync_workers();
    }
    return 0;
}
int main(void){
    pr_init(&registry);assert(ps_init(&dispatcher,&registry,0x1000)==PS_OK);
    struct kr132_allocator a={0,allocate,release,0};
    assert(kr132_configure(&registry.dynamic_processes,a));assert(ps_configure(&dispatcher,a));
    for(unsigned i=0;i<JOBS;i++)assert(ps_register(&dispatcher,i,i+1,0x2000+(uint64_t)i*4096,0,"native",pids+i)==PS_OK);
    for(unsigned i=0;i<N;i++)lanes[i].cpu_id=i*257+7;
    struct ps_lane bad[2]={{.cpu_id=9},{.cpu_id=9}};
    assert(ps_smp_bind(&dispatcher,bad,2)==PS_EVIDENCE);
    assert(ps_smp_bind(&dispatcher,(void*)&dispatcher,1)==PS_ARGUMENT);
    assert(ps_smp_bind(&dispatcher,lanes,N)==PS_OK);
    unsigned slot=0;uint32_t pid=0;struct ps_ticket t={.serial=99};
    assert(ps_next(&dispatcher,&slot,&pid)==PS_STATE);
    assert(ps_register(&dispatcher,0,1000,0x900000,0,"refused",&pid)==PS_STATE);
    assert(ps_reap(&dispatcher,0,1)==PS_STATE);
    assert(ps_smp_next(&dispatcher,0,&t)==PS_EVIDENCE&&t.serial==99);
    assert(ps_smp_next(&dispatcher,lanes[0].cpu_id,&lanes[1].active)==PS_ARGUMENT);
    assert(!pthread_barrier_init(&barrier,0,N));pthread_t workers[N];unsigned ids[N];
    for(unsigned i=0;i<N;i++){ids[i]=i;assert(!pthread_create(&workers[i],0,worker,ids+i));}
    for(unsigned i=0;i<N;i++)assert(!pthread_join(workers[i],0));
    assert(!pthread_barrier_destroy(&barrier));
    for(unsigned i=0;i<JOBS;i++)assert(!atomic_load(&owned[i])&&atomic_load(&runs[i])==N*ROUNDS/JOBS);
    assert(dispatcher.ticket_serial==N*ROUNDS);
    /* Drain using fresh tickets, exit and fault, and retire only while idle. */
    struct ps_ticket stale={0};
    for(unsigned i=0;i<JOBS;i++){
        uint32_t cpu=lanes[i%N].cpu_id;assert(ps_smp_next(&dispatcher,cpu,&t)==PS_OK);
        if(i==0)stale=t;
        assert(ps_smp_accept(&dispatcher,cpu,t,t.user_root,0x1000,(i%2)?PS_EXIT:PS_FAULT)==PS_OK);
    }
    assert(ps_smp_next(&dispatcher,lanes[0].cpu_id,&t)==PS_EMPTY);
    assert(ps_smp_unbind(&dispatcher)==PS_OK);
    for(unsigned i=0;i<JOBS;i++)assert(ps_reap(&dispatcher,i,i+1)==PS_OK);
    assert(!dispatcher.dynamic_slots.capacity&&!registry.dynamic_processes.capacity);
    assert(ps_register(&dispatcher,0,1000,0x900000,0,"new",&pid)==PS_OK);
    assert(ps_smp_bind(&dispatcher,lanes,N)==PS_OK);
    assert(ps_smp_next(&dispatcher,lanes[0].cpu_id,&t)==PS_OK&&t.serial>stale.serial);
    assert(ps_smp_accept(&dispatcher,lanes[0].cpu_id,stale,stale.user_root,0x1000,PS_EXIT)==PS_EVIDENCE);
    assert(ps_smp_accept(&dispatcher,lanes[0].cpu_id,t,t.user_root,0x1000,PS_EXIT)==PS_OK);
    assert(ps_smp_unbind(&dispatcher)==PS_OK);assert(ps_reap(&dispatcher,0,1000)==PS_OK);
    printf("PS133 shared dispatch: %u workers, %u ready contexts, %u concurrent dispatch/return cycles, stale/foreign/alias refusal, drain/reap PASS\n",N,JOBS,N*ROUNDS);
}
