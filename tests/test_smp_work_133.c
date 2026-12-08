#include <styleos/smp_work_133.h>
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
struct arg {struct smp133_work *w;size_t i;};
static void *worker(void *opaque){
    struct arg *a=opaque;size_t i=a->i;struct smp133_work *w=a->w;
    assert(!smp133_join(w,i,w->workers[i].apic_id+1));
    assert(smp133_join(w,i,w->workers[i].apic_id));
    assert(!smp133_join(w,i,w->workers[i].apic_id));
    while(!atomic_load_explicit(&w->go,memory_order_acquire))sched_yield();
    assert(smp133_execute(w,i,4096));assert(!smp133_execute(w,i,4096));return 0;
}
int main(void){
    const size_t counts[]={1,2,8,64,129};
    for(size_t c=0;c<sizeof counts/sizeof *counts;c++){
        size_t n=counts[c];struct smp133_work w={.count=n,.workers=calloc(n,sizeof *w.workers)};
        pthread_t *t=calloc(n,sizeof *t);struct arg *a=calloc(n,sizeof *a);assert(t&&a&&w.workers);
        assert(!smp133_release(&w)&&!smp133_done(&w,4096));
        for(size_t i=0;i<n;i++){w.workers[i].apic_id=(uint32_t)(i*17+1);atomic_init(&w.workers[i].state,0);a[i]=(struct arg){&w,i};assert(!pthread_create(&t[i],0,worker,&a[i]));}
        while(atomic_load_explicit(&w.arrived,memory_order_acquire)!=n)sched_yield();
        assert(!smp133_execute(&w,0,4096));assert(smp133_release(&w));assert(!smp133_release(&w));
        for(size_t i=0;i<n;i++)assert(!pthread_join(t[i],0));
        assert(smp133_done(&w,4096)&&!smp133_done(&w,4095));
        free(w.workers);free(t);free(a);printf("SMP133 work %zu host threads: PASS\n",n);
    }
}
