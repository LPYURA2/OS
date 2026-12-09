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
static _Atomic bool fail_alloc;
static void *allocate(void *ctx,size_t n){(void)ctx;return atomic_load(&fail_alloc)?0:malloc(n);}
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
#define LIVE_BATCH 33u
static _Atomic unsigned retired;
static void *online_worker(void *opaque){
    unsigned lane=*(unsigned*)opaque;uint32_t cpu=lanes[lane].cpu_id;
    struct ps_ticket base={0},t={0};
    assert(ps_smp_next(&dispatcher,cpu,&base)==PS_OK);
    struct ps_admitted old={base.slot,base.pid},a={.slot=999,.pid=999};
    assert(ps_smp_reap(&dispatcher,old,base.handle)==PS_STATE);
    sync_workers(); /* all N original contexts are live across table growth */
    if(!lane){
        atomic_store(&fail_alloc,true);
        assert(ps_smp_register(&dispatcher,1999,0xc00000,0,"oom",&a)==PS_FULL);
        assert(a.slot==999&&a.pid==999);
        atomic_store(&fail_alloc,false);
        assert(ps_smp_register(&dispatcher,1999,0xc00000,UINT32_MAX,"bad-parent",&a)==PS_REGISTRY_ERROR);
        assert(a.slot==999&&a.pid==999);
        assert(pr_snapshot(&registry,0,0,true)==N);
    }
    sync_workers();
    for(unsigned j=0;j<LIVE_BATCH;j++){
        uint64_t h=2000+lane*LIVE_BATCH+j;
        assert(ps_smp_register(&dispatcher,h,0x100000+h*4096,base.pid,"online",&a)==PS_OK);
        assert(a.pid&&a.slot>=N);
        assert(ps_smp_reap(&dispatcher,a,h)==PS_EVIDENCE);
        struct ps_admitted refused={999,999};
        assert(ps_smp_register(&dispatcher,h,0x100000+h*4096,0,"duplicate",&refused)==PS_EVIDENCE);
        assert(refused.slot==999&&refused.pid==999);
    }
    sync_workers();
    struct pr_entry *records=malloc((N+N*LIVE_BATCH)*sizeof *records);assert(records);
    size_t n=pr_snapshot(&registry,records,N+N*LIVE_BATCH,true);assert(n==N+N*LIVE_BATCH);
    unsigned active=0;for(size_t i=0;i<n;i++)active+=records[i].state==PR_RUNNING;
    assert(active==N);free(records);
    sync_workers();
    /* Keep lane zero active while every other CPU retires its original
     * context and dispatches/reaps the entire dynamically admitted batch. */
    if(lane){
        assert(ps_smp_accept(&dispatcher,cpu,base,base.user_root,0x1000,PS_EXIT)==PS_OK);
        assert(ps_smp_reap(&dispatcher,old,base.handle)==PS_OK);
        for(;;){
            enum ps_status rc=ps_smp_next(&dispatcher,cpu,&t);
            if(rc==PS_EMPTY)break;
            assert(rc==PS_OK&&t.handle>=2000);
            struct ps_admitted live={t.slot,t.pid};
            assert(ps_smp_reap(&dispatcher,live,t.handle)==PS_STATE);
            assert(ps_smp_accept(&dispatcher,cpu,t,t.user_root,0x1000,PS_EXIT)==PS_OK);
            assert(ps_smp_reap(&dispatcher,live,t.handle)==PS_OK);
            assert(ps_smp_reap(&dispatcher,live,t.handle)==PS_EVIDENCE);
            atomic_fetch_add(&retired,1);
        }
    }
    sync_workers();
    if(!lane){
        assert(atomic_load(&retired)==N*LIVE_BATCH);
        assert(pr_snapshot(&registry,0,0,true)==1);
        struct pr_entry copy;assert(pr_copy(&registry,base.pid,&copy)&&copy.state==PR_RUNNING);
        assert(ps_smp_accept(&dispatcher,cpu,base,base.user_root,0x1000,PS_EXIT)==PS_OK);
        assert(ps_smp_reap(&dispatcher,old,base.handle)==PS_OK);
        /* Same handle/root and index, different PID: a stale reap cannot
         * remove a new process even after all dynamic storage is freed. */
        assert(ps_smp_register(&dispatcher,base.handle,base.user_root,0,"reuse",&a)==PS_OK);
        assert(ps_smp_next(&dispatcher,cpu,&t)==PS_OK&&t.pid==a.pid&&t.pid!=old.pid);
        assert(ps_smp_accept(&dispatcher,cpu,t,t.user_root,0x1000,PS_EXIT)==PS_OK);
        assert(ps_smp_reap(&dispatcher,old,base.handle)==PS_EVIDENCE);
        assert(ps_smp_reap_root(&dispatcher,a,base.handle,base.user_root+4096)==PS_EVIDENCE);
        assert(ps_smp_reap_root(&dispatcher,a,base.handle,base.user_root)==PS_OK);
    }
    sync_workers();return 0;
}
static void online_test(void){
    for(unsigned i=0;i<N;i++)assert(ps_register(&dispatcher,i,1500+i,0xa00000+i*4096,0,"anchor",pids+i)==PS_OK);
    assert(ps_smp_bind(&dispatcher,lanes,N)==PS_OK);
    assert(ps_smp_register(&dispatcher,1800,0xb00000,0,"alias",(struct ps_admitted*)&lanes[0].active)==PS_ARGUMENT);
    pthread_t workers[N];unsigned ids[N];assert(!pthread_barrier_init(&barrier,0,N));
    for(unsigned i=0;i<N;i++){ids[i]=i;assert(!pthread_create(&workers[i],0,online_worker,ids+i));}
    for(unsigned i=0;i<N;i++)assert(!pthread_join(workers[i],0));
    assert(!pthread_barrier_destroy(&barrier));
    assert(ps_smp_unbind(&dispatcher)==PS_OK);
    assert(!dispatcher.dynamic_slots.capacity&&!registry.dynamic_processes.capacity);
    printf("PS133 online lifecycle: %u CPUs, %u admissions across live tickets, %u terminal reaps without global drain, stale/alias refusal PASS\n",N,N*LIVE_BATCH,atomic_load(&retired));
}
/* Real concurrent callers: park all processes, then wake on a different
 * CPU. No parked process may be selected before the exact receipt completes. */
static struct ps_ticket parked[N];
static void *waiting_worker(void *opaque){
    unsigned lane=*(unsigned*)opaque;uint32_t cpu=lanes[lane].cpu_id;
    struct ps_ticket previous={0};
    for(unsigned k=0;k<ROUNDS;k++){
        struct ps_ticket t={0};
        assert(ps_smp_next(&dispatcher,cpu,&t)==PS_OK);
        assert(ps_smp_park(&dispatcher,cpu,t,t.user_root+4096,0x1000)==PS_EVIDENCE);
        assert(ps_smp_park(&dispatcher,lanes[(lane+1)%N].cpu_id,t,t.user_root,0x1000)==PS_EVIDENCE);
        assert(ps_smp_wake(&dispatcher,t)==PS_EVIDENCE);
        assert(ps_smp_park(&dispatcher,cpu,t,t.user_root,0x1000)==PS_OK);
        assert(ps_smp_park(&dispatcher,cpu,t,t.user_root,0x1000)==PS_EVIDENCE);
        parked[lane]=t;
        sync_workers();
        struct pr_entry records[N];assert(pr_snapshot(&registry,records,N,true)==N);
        for(unsigned j=0;j<N;j++)assert(records[j].state==PR_WAITING);
        struct ps_ticket unchanged={.serial=99};
        assert(ps_smp_next(&dispatcher,cpu,&unchanged)==PS_EMPTY&&unchanged.serial==99);
        assert(ps_smp_unbind(&dispatcher)==PS_STATE);
        assert(ps_smp_reap_root(&dispatcher,(struct ps_admitted){t.slot,t.pid},t.handle,t.user_root)==PS_EVIDENCE);
        if(previous.serial)assert(ps_smp_wake(&dispatcher,previous)==PS_EVIDENCE);
        struct ps_ticket bad=t;bad.cpu_id=lanes[(lane+1)%N].cpu_id;
        assert(ps_smp_wake(&dispatcher,bad)==PS_EVIDENCE);
        bad=t;bad.user_root+=4096;assert(ps_smp_stop_waiting(&dispatcher,bad)==PS_EVIDENCE);
        sync_workers();
        struct ps_ticket other=parked[(lane+1)%N];
        assert((k+1==ROUNDS?ps_smp_stop_waiting(&dispatcher,other):ps_smp_wake(&dispatcher,other))==PS_OK);
        assert(ps_smp_wake(&dispatcher,other)==PS_EVIDENCE);
        assert(ps_smp_stop_waiting(&dispatcher,other)==PS_EVIDENCE);
        previous=t;sync_workers();
    }
    return 0;
}
static void waiting_test(void){
    for(unsigned i=0;i<N;i++)assert(ps_register(&dispatcher,i,4000+i,0xe00000+i*4096,0,"waiting",pids+i)==PS_OK);
    /* Do not silently import an old serialized wait without a receipt. */
    assert(pr_transition_from(&registry,pids[0],4000,PR_READY,PR_WAITING)==PR_OK);
    assert(ps_smp_bind(&dispatcher,lanes,N)==PS_EVIDENCE);
    assert(pr_transition_from(&registry,pids[0],4000,PR_WAITING,PR_READY)==PR_OK);
    lanes[0].cpu_id=0; /* APIC ID zero is valid, not a missing identity. */
    assert(ps_smp_bind(&dispatcher,lanes,N)==PS_OK);
    pthread_t workers[N];unsigned ids[N];assert(!pthread_barrier_init(&barrier,0,N));
    for(unsigned i=0;i<N;i++){ids[i]=i;assert(!pthread_create(&workers[i],0,waiting_worker,ids+i));}
    for(unsigned i=0;i<N;i++)assert(!pthread_join(workers[i],0));
    assert(!pthread_barrier_destroy(&barrier));
    for(unsigned i=0;i<N;i++)assert(ps_smp_reap_root(&dispatcher,(struct ps_admitted){parked[i].slot,parked[i].pid},parked[i].handle,parked[i].user_root)==PS_OK);
    assert(ps_smp_unbind(&dispatcher)==PS_OK);
    assert(!dispatcher.dynamic_slots.capacity&&!registry.dynamic_processes.capacity);
    printf("PS133 waits: %u concurrent callers, %u park/complete cycles, cross-CPU wake/stop, stale/foreign receipt refusal PASS\n",N,N*ROUNDS);
}
int main(void){
    assert(ps_smp_root_state_ok(0x1000,0x1000,0));
    assert(!ps_smp_root_state_ok(0x1000,0x2000,0)&&!ps_smp_root_state_ok(0x1000,0x1000,1u<<7)&&!ps_smp_root_state_ok(0x1000,0x1000,1u<<17));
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
    online_test();
    waiting_test();
    printf("PS133 shared dispatch: %u workers, %u ready contexts, %u concurrent dispatch/return cycles, stale/foreign/alias refusal, drain/reap PASS\n",N,JOBS,N*ROUNDS);
}
