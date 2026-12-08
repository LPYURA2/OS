#ifndef STYLEOS_SMP_THREADS_133_H
#define STYLEOS_SMP_THREADS_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
/* CPU-local integer contexts. Interrupt adapter must save the full interrupted
 * register frame and enter/leave dispatch with interrupts disabled. No FP/SIMD,
 * migration, user entry, heap or stack reclamation. Storage lives until join. */
struct st133_context { uint64_t sp,bx,bp,di,si,r12,r13,r14,r15; };
_Static_assert(sizeof(struct st133_context)==72&&offsetof(struct st133_context,r12)==40,"integer context ABI");
struct st133_thread;
struct st133_cpu {
    struct st133_context dispatcher;
    struct st133_thread *threads,*current;
    size_t count,cursor,completed;
    _Atomic bool done;
};
enum st133_state { ST133_EMPTY,ST133_READY,ST133_RUNNING,ST133_DONE };
struct st133_thread {
    struct st133_context ctx;
    struct st133_cpu *owner;
    void (*entry)(struct st133_thread *);
    uintptr_t low,high;
    uint64_t yields,dispatches,result,observed_sp;
    enum st133_state state;
};
void st133_switch(struct st133_context *,const struct st133_context *);
void st133_bootstrap(void);
static inline uintptr_t st133_sp(void){uintptr_t p;__asm__ volatile("mov %%rsp,%0":"=r"(p));return p;}
static inline bool st133_on_stack(const struct st133_thread *t){uintptr_t p=st133_sp();return p>=t->low&&p<t->high;}
static inline bool st133_yield(struct st133_thread *t){
    if(!t||!t->owner||t->owner->current!=t||t->state!=ST133_RUNNING||!st133_on_stack(t)||t->yields==UINT64_MAX)return false;
    t->yields++;t->state=ST133_READY;
    st133_switch(&t->ctx,&t->owner->dispatcher);
    return t->owner->current==t&&t->state==ST133_RUNNING&&st133_on_stack(t);
}
static inline _Noreturn void st133_trap(void){__builtin_trap();}
static inline _Noreturn void st133_entry(struct st133_thread *t){
    if(!t||!t->owner||t->owner->current!=t||t->state!=ST133_RUNNING||!st133_on_stack(t))st133_trap();
    t->observed_sp=st133_sp();t->entry(t);
    if(!st133_on_stack(t)||t->state!=ST133_RUNNING)st133_trap();
    t->state=ST133_DONE;st133_switch(&t->ctx,&t->owner->dispatcher);st133_trap();
}
/* The CPU owner calls this on its dispatcher only, before any dispatch.
 * The array must be zeroed and every stack must be exclusively owned. */
static inline bool st133_init(struct st133_cpu *c,size_t i,uintptr_t low,uintptr_t high,void (*entry)(struct st133_thread *)){
    if(!c||!c->threads||i>=c->count||!entry||c->current||c->completed||atomic_load_explicit(&c->done,memory_order_relaxed)||low>=high||high-low<4096||low%16||high%16)return false;
    struct st133_thread *t=&c->threads[i];if(t->state!=ST133_EMPTY)return false;
    for(size_t j=0;j<c->count;j++)if(c->threads[j].state!=ST133_EMPTY&&low<c->threads[j].high&&c->threads[j].low<high)return false;
    /* ret enters bootstrap with RSP % 16 == 8 on both x64 ABIs. */
    uintptr_t sp=high-48;*(uintptr_t*)sp=(uintptr_t)st133_bootstrap;
    *t=(struct st133_thread){.ctx={.sp=sp,.r12=(uintptr_t)t,.r13=(uintptr_t)st133_entry},.owner=c,.entry=entry,.low=low,.high=high,.state=ST133_READY};return true;
}
/* Round robin, one running context per CPU. Finite dispatch budget is supplied
 * by the caller, not a thread-count limit. Terminal contexts are never resumed. */
/* Hooks run on the dispatcher stack, before/after each switch. For an IRQ
 * adapter, the hooks must not enable interrupts on the dispatcher. */
typedef void (*st133_dispatch_hook)(struct st133_thread *);
static inline bool st133_run_hooked(struct st133_cpu *c,uint64_t budget,st133_dispatch_hook before,st133_dispatch_hook after){
    if(!c||!c->threads||!c->count||c->current||c->cursor>=c->count||c->completed||atomic_load_explicit(&c->done,memory_order_relaxed))return false;
    for(size_t j=0;j<c->count;j++)if(c->threads[j].owner!=c||c->threads[j].state!=ST133_READY)return false;
    while(c->completed<c->count){
        if(!budget--)return false;
        struct st133_thread *t=&c->threads[c->cursor];c->cursor=(c->cursor+1)%c->count;
        if(t->state==ST133_DONE)continue;
        if(t->state!=ST133_READY||t->ctx.sp<t->low||t->ctx.sp>t->high-8||t->dispatches==UINT64_MAX)return false;
        c->current=t;t->state=ST133_RUNNING;t->dispatches++;
        if(before)before(t);
        st133_switch(&c->dispatcher,&t->ctx);
        if(after)after(t);
        c->current=0;
        if(t->state==ST133_DONE)c->completed++;
        else if(t->state!=ST133_READY)return false;
    }
    atomic_store_explicit(&c->done,true,memory_order_release);return true;
}
static inline bool st133_run(struct st133_cpu *c,uint64_t budget){return st133_run_hooked(c,budget,0,0);}
#endif
