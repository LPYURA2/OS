#include <styleos/smp_threads_133.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#define STACK 32768u
#define ROUNDS 32u
static _Atomic uint64_t total;
static void job(struct st133_thread *t){
    size_t i=(size_t)(t-t->owner->threads);
    volatile uint64_t cookie=0x13300000u+i;
    for(size_t j=0;j<ROUNDS;j++){
        assert(st133_on_stack(t)&&cookie==0x13300000u+i+j);
        assert(t->owner->cursor==(i+1)%t->owner->count);
        atomic_fetch_add_explicit(&total,1,memory_order_relaxed);
        cookie++;
        assert(st133_yield(t));
    }
    t->result=cookie;
}
static void before(struct st133_thread *t){
    assert(t->owner->current==t&&t->state==ST133_RUNNING&&!st133_on_stack(t));
    assert(t->dispatches==t->yields+1);
}
static void after(struct st133_thread *t){
    assert(t->owner->current==t&&!st133_on_stack(t));
    assert((t->state==ST133_READY&&t->dispatches==t->yields)||
           (t->state==ST133_DONE&&t->dispatches==t->yields+1));
}
static void *worker(void *opaque){
    struct st133_cpu *c=opaque;
    assert(st133_run_hooked(c,c->count*(ROUNDS+1),before,after));
    assert(!st133_run(c,1));return 0;
}
int main(void){
    const size_t cases[][2]={{1,1},{2,17},{8,129}};
    for(size_t k=0;k<sizeof cases/sizeof *cases;k++){
        size_t cpus=cases[k][0],n=cases[k][1];
        struct st133_cpu *c=calloc(cpus,sizeof *c);assert(c);
        struct st133_thread *t=calloc(cpus*n,sizeof *t);assert(t);
        void *mem=aligned_alloc(4096,cpus*n*STACK);assert(mem);
        pthread_t *ids=calloc(cpus,sizeof *ids);assert(ids);
        atomic_store(&total,0);
        for(size_t i=0;i<cpus;i++){
            c[i].threads=t+i*n;c[i].count=n;atomic_init(&c[i].done,false);
            for(size_t j=0;j<n;j++){
                uintptr_t lo=(uintptr_t)mem+(i*n+j)*STACK;
                assert(st133_init(c+i,j,lo,lo+STACK,job));
                assert(!st133_init(c+i,j,lo,lo+STACK,job));
                assert(!st133_yield(c[i].threads+j));
                if(j+1<n)assert(!st133_init(c+i,j+1,lo,lo+STACK,job));
            }
            assert(!st133_init(c+i,n,(uintptr_t)mem,(uintptr_t)mem+STACK,job));
            assert(!pthread_create(ids+i,0,worker,c+i));
        }
        for(size_t i=0;i<cpus;i++){
            assert(!pthread_join(ids[i],0));assert(atomic_load_explicit(&c[i].done,memory_order_acquire)&&c[i].completed==n&&!c[i].current);
            for(size_t j=0;j<n;j++){
                struct st133_thread *x=c[i].threads+j;
                assert(x->state==ST133_DONE&&x->yields==ROUNDS&&x->dispatches==ROUNDS+1&&x->result==0x13300000u+j+ROUNDS);
                assert(x->observed_sp>=x->low&&x->observed_sp<x->high);
            }
        }
        assert(atomic_load(&total)==cpus*n*ROUNDS);
        printf("SMP133 threads %zu CPU workers, %zu independent stacks, %zu yields: PASS\n",cpus,cpus*n,cpus*n*ROUNDS);
        free(ids);free(mem);free(t);free(c);
    }
}
