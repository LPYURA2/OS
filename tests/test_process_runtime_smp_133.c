#define _GNU_SOURCE
#include <styleos/process_runtime.h>
#include "../boot/x86_64/native_process_read_132.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N 8u
#define BATCH 64u
#define ROUNDS 4u
static struct pr_table registry;
static pthread_barrier_t barrier;
static _Atomic unsigned claims,allocations,releases;
static uint32_t shared;
static void sync_workers(void){int e=pthread_barrier_wait(&barrier);assert(!e||e==PTHREAD_BARRIER_SERIAL_THREAD);}
static void *allocate(void *ctx,size_t n){(void)ctx;void *p=malloc(n);if(p)atomic_fetch_add(&allocations,1);return p;}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;atomic_fetch_add(&releases,1);free(p);}
static void *worker(void *opaque){
    unsigned id=*(unsigned*)opaque;
    enum pr_status rc=pr_transition_from(&registry,shared,1,PR_READY,PR_RUNNING);
    assert(rc==PR_OK||rc==PR_INVALID_STATE);
    if(rc==PR_OK)atomic_fetch_add(&claims,1);
    sync_workers();assert(atomic_load(&claims)==1);
    for(unsigned round=0;round<ROUNDS;round++){
        uint32_t pid[BATCH];
        for(unsigned j=0;j<BATCH;j++){
            uint64_t handle=2+(round*N+id)*BATCH+j;
            struct pr_admission a={PR_NATIVE_USER,shared,handle,handle*4096,4096,"worker"};
            assert(pr_admit(&registry,&a,&pid[j])==PR_OK);
            assert(pr_transition_from(&registry,pid[j],handle,PR_READY,PR_RUNNING)==PR_OK);
            assert(pr_transition_from(&registry,pid[j],handle,PR_READY,PR_WAITING)==PR_INVALID_STATE);
            assert(pr_account(&registry,pid[j],handle,7,8192)==PR_OK);
            struct pr_entry copy;
            assert(pr_copy(&registry,pid[j],&copy)&&copy.scheduler_handle==handle&&copy.cpu_ticks==7&&copy.resident_bytes==8192);
            S865_PROCESS_READ(observed,&registry,pid[j]);
            assert(observed&&observed->scheduler_handle==handle&&observed->cpu_ticks==7&&observed->resident_bytes==8192);
        }
        sync_workers();
        struct pr_entry *snapshot=malloc((N*BATCH+1)*sizeof *snapshot);assert(snapshot);
        size_t count=pr_snapshot(&registry,snapshot,N*BATCH+1,true);assert(count==N*BATCH+1);
        for(size_t j=0;j<count;j++){
            assert(snapshot[j].state==PR_RUNNING);
            for(size_t k=0;k<j;k++)assert(snapshot[j].pid!=snapshot[k].pid&&snapshot[j].scheduler_handle!=snapshot[k].scheduler_handle);
        }
        free(snapshot);sync_workers();
        for(unsigned j=0;j<BATCH;j++){
            uint64_t handle=2+(round*N+id)*BATCH+j;
            assert(pr_transition_from(&registry,pid[j],handle,PR_RUNNING,PR_EXITED)==PR_OK);
            S865_PROCESS_READ(retired,&registry,pid[j]);
            assert(retired&&retired->state==PR_EXITED&&retired->scheduler_handle==handle);
            assert(pr_reap(&registry,pid[j],handle)==PR_OK);
            assert(!s865_process_exists(&registry,pid[j])&&retired->pid==pid[j]&&retired->scheduler_handle==handle&&retired->state==PR_EXITED);
            struct pr_entry copy={.pid=123};assert(!pr_copy(&registry,pid[j],&copy)&&copy.pid==123);
        }
        sync_workers();assert(pr_snapshot(&registry,0,0,true)==1);sync_workers();
    }
    return 0;
}
int main(void){
    pr_init(&registry);
    assert(kr132_configure(&registry.dynamic_processes,(struct kr132_allocator){0,allocate,release,0}));
    struct pr_admission a={PR_KERNEL_TASK,0,1,0,0,"root"};
    assert(pr_admit(&registry,&a,&shared)==PR_OK);
    struct pr_entry *borrow=pr_records(&registry);
    assert(!pr_copy(&registry,shared,borrow));
    assert(!pr_copy(&registry,shared,(struct pr_entry*)&registry));
    assert(!pr_snapshot(&registry,borrow,1,true));
    assert(pr_admit(&registry,&a,&registry.next_pid)==PR_BAD_ARGUMENT);
    pthread_t workers[N];unsigned ids[N];assert(!pthread_barrier_init(&barrier,0,N));
    for(unsigned i=0;i<N;i++){ids[i]=i;assert(!pthread_create(&workers[i],0,worker,ids+i));}
    for(unsigned i=0;i<N;i++)assert(!pthread_join(workers[i],0));
    assert(!pthread_barrier_destroy(&barrier));
    assert(pr_transition_from(&registry,shared,1,PR_RUNNING,PR_EXITED)==PR_OK);
    assert(pr_reap(&registry,shared,1)==PR_OK);
    assert(!registry.dynamic_processes.data&&!registry.dynamic_processes.capacity);
    assert(atomic_load(&allocations)==atomic_load(&releases));
    assert(registry.next_pid==2+N*BATCH*ROUNDS);
    assert(registry.change_serial==4+5*N*BATCH*ROUNDS);
    printf("PR133 shared registry: %u workers, %u simultaneous native records, %u lifecycles, exclusive claim, coherent snapshots, relocation/reclaim PASS\n",N,N*BATCH,N*BATCH*ROUNDS);
}
