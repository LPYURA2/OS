#ifndef STYLEOS_SMP_WORK_133_H
#define STYLEOS_SMP_WORK_133_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
/* Shared kernel work epoch. Caller owns the immutable roster and its lifetime.
 * No allocator, firmware, lock-held callback or global current-thread pointer.
 * One participant per CPU; a duplicate admission has no effect. Completion
 * release publishes its result; the observer must acquire before reading it. */
struct smp133_worker {
    uint32_t apic_id;
    _Atomic unsigned state;
    uint64_t result;
};
struct smp133_work {
    struct smp133_worker *workers;
    size_t count;
    _Atomic size_t arrived;
    _Atomic uint64_t total;
    _Atomic bool go;
};
static inline bool smp133_join(struct smp133_work *w,size_t i,uint32_t id){
    if(!w||!w->workers||i>=w->count||w->workers[i].apic_id!=id)return false;
    unsigned expected=0;
    if(!atomic_compare_exchange_strong_explicit(&w->workers[i].state,&expected,1,memory_order_acq_rel,memory_order_relaxed))return false;
    atomic_fetch_add_explicit(&w->arrived,1,memory_order_acq_rel);
    return true;
}
static inline bool smp133_release(struct smp133_work *w){
    if(!w||!w->count||atomic_load_explicit(&w->arrived,memory_order_acquire)!=w->count)return false;
    bool expected=false;
    return atomic_compare_exchange_strong_explicit(&w->go,&expected,true,memory_order_release,memory_order_relaxed);
}
static inline bool smp133_execute(struct smp133_work *w,size_t i,uint64_t iterations){
    if(!w||i>=w->count||!iterations||iterations>UINT64_MAX/w->count||!atomic_load_explicit(&w->go,memory_order_acquire))return false;
    unsigned expected=1;
    if(!atomic_compare_exchange_strong_explicit(&w->workers[i].state,&expected,2,memory_order_acq_rel,memory_order_relaxed))return false;
    for(uint64_t j=0;j<iterations;++j)atomic_fetch_add_explicit(&w->total,1,memory_order_relaxed);
    w->workers[i].result=iterations;
    atomic_store_explicit(&w->workers[i].state,3,memory_order_release);
    return true;
}
static inline bool smp133_done(const struct smp133_work *w,uint64_t iterations){
    if(!w||!w->count||!iterations||iterations>UINT64_MAX/w->count)return false;
    for(size_t i=0;i<w->count;++i)if(atomic_load_explicit(&w->workers[i].state,memory_order_acquire)!=3||w->workers[i].result!=iterations)return false;
    return atomic_load_explicit(&w->total,memory_order_relaxed)==iterations*w->count;
}
#endif
