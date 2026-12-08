/* Separate x86-64 post-EBS SMP bring-up acceptance image. Never linked into
 * the installed desktop. Only firmware-allocated pages, owned PE mappings,
 * and the ACPI/MSR-confirmed xAPIC aperture are used. No disk or user I/O. */
#include "efi.h"
#include "exit_boot.h"
#include "cpu_inventory_132.h"
#include <styleos/arch.h>
#include <styleos/owned_low_790.h>
#include <styleos/smp_work_133.h>
#include <styleos/smp_threads_133.h>
#include <styleos/physical_memory_132.h>

#define P UINT64_C(4096)
#define STACK_PAGES 8u
#define STRIDE ((STACK_PAGES+1u)*P)
#define ITERATIONS UINT64_C(4096)
#define COOP_PER_CPU 3u /* acceptance workload, not scheduler capacity */
#define IRQ_PER_CPU 3u
#define THREADS_PER_CPU (COOP_PER_CPU+IRQ_PER_CPU)
#define TIMER_VECTOR 0xe0u
#define TIMER_MASK (1u<<16)
#define TIMER_COUNT 100000u
#define THREAD_ROUNDS 16u
#define PM_ROUNDS 32u /* bounded acceptance workload, not allocator limit */
struct __attribute__((packed)) descriptor {uint16_t limit;uint64_t base;};
struct __attribute__((packed)) mailbox {
    uint32_t root,pm;uint16_t pm_cs,pad0;uint32_t lm;uint16_t lm_cs,pad1;uint32_t pad2;
    struct descriptor gdt;uint8_t pad3[6];struct descriptor idt;uint8_t pad4[6];
    uint64_t stack,entry,slot;
};
_Static_assert(offsetof(struct mailbox,gdt)==24&&offsetof(struct mailbox,idt)==40&&offsetof(struct mailbox,stack)==56&&offsetof(struct mailbox,slot)==72,"SIPI mailbox ABI");
struct __attribute__((packed)) gate {uint16_t lo,cs;uint8_t ist,type;uint16_t mid;uint32_t hi,zero;};
_Static_assert(sizeof(struct gate)==16,"IDT gate");
struct observed {uint64_t rsp,root,pm_rounds;};
struct irq_observed {_Atomic uint64_t ticks;uint64_t rip,rsp;};
struct irq_frame {uint64_t gpr[15],rip,cs,flags,rsp,ss;};
_Static_assert(offsetof(struct irq_frame,rip)==120&&sizeof(struct irq_frame)==160,"timer frame ABI");
extern const uint8_t smp133_trampoline[],smp133_trampoline_end[],smp133_pm[],smp133_lm[],smp133_gdt[],smp133_gdt_end[];
extern _Noreturn void smp133_enter(uint64_t,uint64_t,struct mailbox *,void (*)(void));
extern void smp133_trap(void);
extern void smp133_timer_irq(void),smp133_spurious_irq(void);
extern const uint8_t smp133_spin_begin[],smp133_spin_end[];
extern uint64_t smp133_irq_spin(_Atomic uint64_t *,uint64_t,uint64_t,uint64_t);
extern void acpi806_capture_source(const struct efi_system_table *,const uint8_t **,size_t *);
static struct gate idt[256];
static struct smp133_work work;
static struct observed *observed;
static struct mailbox *mail;
static uint64_t low,stacks,stack_bytes,meta,meta_bytes,root,lapic_pa,ticks_per_ms,boot_pat;
static uint64_t image_base,image_bytes;
static size_t bsp,thread_count;
static struct st133_cpu *dispatchers;
static struct st133_thread *threads;
static struct irq_observed *irq_evidence;
static _Atomic uint64_t thread_total,irq_total;
static struct boot_info handoff;
static struct styleos_map_scratch scratch;
static volatile uint32_t *lapic;
static struct pm132 shared_pool;
static struct pm132_region shared_region;
static _Atomic uint64_t pm_arrivals;

/* Freestanding MS x64 compiler helpers, used only by this isolated binary. */
void *memset(void *p,int c,size_t n){volatile uint8_t *d=p;for(size_t i=0;i<n;i++)d[i]=(uint8_t)c;return p;}
void *memcpy(void *p,const void *q,size_t n){volatile uint8_t *d=p;const volatile uint8_t *s=q;for(size_t i=0;i<n;i++)d[i]=s[i];return p;}
static void field(const char *s,uint64_t v){arch_putc(' ');arch_puts(s);arch_puts("=0x");for(int k=60;k>=0;k-=4)arch_putc("0123456789abcdef"[(v>>(unsigned)k)&15u]);}
static _Noreturn void fail(const char *s){arch_puts("STYLEOS SMP133 FAIL ");arch_puts(s);arch_putc('\n');arch_halt();}
static uint64_t msr(uint32_t n){uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(n));return ((uint64_t)d<<32)|a;}
static void wrmsr(uint32_t n,uint64_t v){__asm__ volatile("wrmsr"::"c"(n),"a"((uint32_t)v),"d"((uint32_t)(v>>32)):"memory");}
static void cpuid(uint32_t leaf,uint32_t sub,uint32_t *a,uint32_t *b,uint32_t *c,uint32_t *d){__asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"0"(leaf),"2"(sub));}
static uint32_t live_id(void){uint32_t a,b,c,d;cpuid(1,0,&a,&b,&c,&d);return b>>24;}
static uint64_t tsc(void){uint32_t a,d;__asm__ volatile("lfence; rdtsc":"=a"(a),"=d"(d)::"memory");return ((uint64_t)d<<32)|a;}
static void pause_cpu(void){__asm__ volatile("pause":::"memory");}
static bool expired(uint64_t start,uint64_t ticks){return tsc()-start>=ticks;}
static void delay_us(uint64_t us){uint64_t start=tsc(),ticks=ticks_per_ms*us/1000;while(!expired(start,ticks))pause_cpu();}
static uint64_t stack_start(size_t i){return stacks+(uint64_t)i*STRIDE+P;}
static uint64_t stack_top(size_t i){return stack_start(i)+STACK_PAGES*P;}
static uint64_t thread_stack(size_t i){return stacks+(work.count+i)*STRIDE+P;}
static void thread_job(struct st133_thread *t){
    volatile uint64_t local=UINT64_C(0x13300000)+(size_t)(t-threads);
    for(uint64_t j=0;j<THREAD_ROUNDS;j++){
        if(live_id()!=work.workers[t->owner-dispatchers].apic_id||local!=UINT64_C(0x13300000)+(size_t)(t-threads)+j)st133_trap();
        atomic_fetch_add_explicit(&thread_total,1,memory_order_relaxed);local++;
        if(!st133_yield(t))st133_trap();
    }
    t->result=local;
}
static bool irq_thread(size_t i){return i%THREADS_PER_CPU>=COOP_PER_CPU;}
static bool interrupts_off(void){uint64_t f;__asm__ volatile("pushfq; pop %0":"=r"(f));return !(f&0x200u);}
/* Execute the same PM132 transactions linked into the installed kernel.
 * All CPU workers hold their allocations together before reading or releasing
 * them, using a separate bounded rendezvous outside the allocator gate. */
static bool pm_barrier(uint64_t step){
    const uint64_t target=step*work.count,start=tsc();
    atomic_fetch_add_explicit(&pm_arrivals,1,memory_order_acq_rel);
    while(atomic_load_explicit(&pm_arrivals,memory_order_acquire)<target){
        if(expired(start,ticks_per_ms*10000))return false;
        pause_cpu();
    }
    return true;
}
static bool pm_work(size_t i){
    uint32_t owner=(uint32_t)(i+1);uint8_t cookie=(uint8_t)owner;
    if(!interrupts_off())return false;
    for(uint64_t k=0;k<PM_ROUNDS;k++){
        struct pm132_lease l={0};struct pm132_stats st;
        if(!pm132_acquire(&shared_pool,owner,3,&l)||l.pa<shared_region.pa||
           l.pa-shared_region.pa>(shared_region.pages-3)*P)return false;
        volatile uint8_t *v=(void *)(uintptr_t)l.pa;
        for(size_t j=0;j<3*P;j++){if(v[j])return false;v[j]=cookie;}
        if(!pm_barrier(k*4+1)||!pm132_stats(&shared_pool,&st)||st.used!=shared_region.pages||
           !pm132_owner_matches(&shared_pool,owner,&l,1))return false;
        for(size_t j=0;j<3*P;j++)if(v[j]!=cookie)return false;
        if(!pm_barrier(k*4+2))return false;
        struct pm132_lease old=l;
        if(!pm132_resize(&shared_pool,owner,&l,1)||pm132_live(&shared_pool,old)||
           !pm132_live(&shared_pool,l)||!pm132_release(&shared_pool,owner,l)||
           pm132_release(&shared_pool,owner,l)||!pm_barrier(k*4+3))return false;
        if(!pm132_stats(&shared_pool,&st)||st.used||st.free!=shared_region.pages||
           !pm_barrier(k*4+4))return false;
        observed[i].pm_rounds=k+1;
    }
    return interrupts_off();
}
static bool timer_pending(void){return ((lapic[0x170/4]|lapic[0x270/4])&1u)!=0;}
static void timer_init(void){
    if(!interrupts_off()||(msr(0x1b)&0xc00)!=0x800||((lapic[0x30/4]>>16)&255u)<5)st133_trap();
    lapic[0x320/4]=TIMER_MASK|TIMER_VECTOR;lapic[0x380/4]=0;
    for(unsigned reg=0x330;reg<=0x370;reg+=16)lapic[reg/4]|=TIMER_MASK;
    if(((lapic[0x30/4]>>16)&255u)>=6)lapic[0x2f0/4]|=TIMER_MASK;
    lapic[0x80/4]=0;lapic[0xf0/4]=(lapic[0xf0/4]&~255u)|0x1ffu;
    lapic[0x3e0/4]=3; /* divide by 16, one-shot */
    if(timer_pending()||(lapic[0x3e0/4]&11u)!=3)st133_trap();
}
static void arm_thread(struct st133_thread *t){
    size_t i=(size_t)(t-threads);
    if(!interrupts_off()||timer_pending()||!(lapic[0x320/4]&TIMER_MASK)||lapic[0x390/4])st133_trap();
    if(irq_thread(i)&&atomic_load_explicit(&irq_evidence[i].ticks,memory_order_relaxed)<THREAD_ROUNDS){
        lapic[0x320/4]=TIMER_VECTOR;lapic[0x380/4]=TIMER_COUNT;
    }
}
static void finish_dispatch(struct st133_thread *t){
    (void)t;
    if(!interrupts_off()||timer_pending()||!(lapic[0x320/4]&TIMER_MASK)||lapic[0x390/4])st133_trap();
}
/* Interrupt gate already cleared IF. EOI before switching; the complete
 * hardware + integer frame lives on this thread's owned stack until resumed. */
void smp133_timer_dispatch(const struct irq_frame *f){
    uint32_t id=live_id();size_t cpu=0;
    while(cpu<work.count&&work.workers[cpu].apic_id!=id)++cpu;
    if(cpu==work.count||!interrupts_off()||!(lapic[0x170/4]&1u)||lapic[0x390/4]||
       (lapic[0x320/4]&(TIMER_MASK|0x600ffu))!=TIMER_VECTOR)st133_trap();
    struct st133_thread *t=dispatchers[cpu].current;
    if(!t||t->owner!=&dispatchers[cpu]||t->state!=ST133_RUNNING||!st133_on_stack(t))st133_trap();
    size_t i=(size_t)(t-threads);uintptr_t frame=(uintptr_t)f;
    if(i>=thread_count||!irq_thread(i)||frame<t->low||frame>t->high-sizeof *f||
       f->rip<(uintptr_t)smp133_spin_begin||f->rip>=(uintptr_t)smp133_spin_end||
       f->cs!=24||f->ss!=16||!(f->flags&0x200)||f->rsp<t->low||f->rsp>=t->high)st133_trap();
    uint64_t prior=atomic_load_explicit(&irq_evidence[i].ticks,memory_order_relaxed);
    if(prior>=THREAD_ROUNDS||t->yields!=prior||t->dispatches!=prior+1)st133_trap();
    lapic[0x320/4]=TIMER_MASK|TIMER_VECTOR;lapic[0xb0/4]=0;
    if(timer_pending())st133_trap();
    irq_evidence[i].rip=f->rip;irq_evidence[i].rsp=f->rsp;
    atomic_store_explicit(&irq_evidence[i].ticks,prior+1,memory_order_relaxed);
    atomic_fetch_add_explicit(&irq_total,1,memory_order_relaxed);
    atomic_fetch_add_explicit(&thread_total,1,memory_order_relaxed);
    if(!st133_yield(t)||!interrupts_off())st133_trap();
}
static void timer_job(struct st133_thread *t){
    size_t i=(size_t)(t-threads);uint64_t cookie=UINT64_C(0x13300000)+i;
    if(!irq_thread(i)||!interrupts_off()||smp133_irq_spin(&irq_evidence[i].ticks,THREAD_ROUNDS,tsc()+ticks_per_ms*10000,cookie)!=cookie||
       !interrupts_off()||atomic_load_explicit(&irq_evidence[i].ticks,memory_order_relaxed)!=THREAD_ROUNDS||t->yields!=THREAD_ROUNDS)st133_trap();
    t->result=cookie+THREAD_ROUNDS;
}
static bool run_threads(size_t i){timer_init();return st133_run_hooked(&dispatchers[i],THREADS_PER_CPU*(THREAD_ROUNDS+1u),arm_thread,finish_dispatch);}
static bool threads_done(void){
    for(size_t i=0;i<work.count;i++)if(!atomic_load_explicit(&dispatchers[i].done,memory_order_acquire))return false;
    return true;
}
static uint64_t alloc(struct efi_boot_services *bs,uint64_t max,uint64_t pages){
    typedef EFI_STATUS (EFIAPI *fn)(uint32_t,uint32_t,UINTN,uint64_t *);
    uint64_t at=max;
    if(!pages||pages>UINT64_MAX/P||!bs->allocate_pages||((fn)bs->allocate_pages)(1,EFI_LOADER_DATA,pages,&at)!=EFI_SUCCESS||!at||at%P||at>max||pages*P-1>max-at)fail("allocate-pages");
    return at;
}
struct roster {size_t n;};
static int add_id(void *opaque,uint32_t id){
    struct roster *r=opaque;if(id>=255||r->n>=work.count)return 0; /* xAPIC 0xff is broadcast, not a CPU destination. */
    for(size_t i=0;i<r->n;i++)if(work.workers[i].apic_id==id)return 0;
    work.workers[r->n++].apic_id=id;return 1;
}
static bool covers(uint64_t start,uint64_t bytes,bool image){
    if(!bytes||bytes>UINT64_MAX-start)return false;
    uint64_t end=start+bytes,at=start;const uint8_t *raw=(const void *)(uintptr_t)handoff.memory_map;
    size_t n=handoff.memory_map_size/handoff.descriptor_size;
    for(size_t i=0;i<n&&at<end;i++){
        struct bm_efi_index_entry *e=&scratch.index[i];if(e->range.end<=at)continue;
        if(e->range.start>at)return false;
        uint64_t type=bm_efi_le(raw+e->offset,4),attr=bm_efi_le(raw+e->offset+32,8);
        if((type!=EFI_LOADER_DATA&&(!image||type!=1))||!(attr&8u)||(attr>>63))return false;
        at=e->range.end<end?e->range.end:end;
    }return at==end;
}
static bool lapic_not_ram(void){
    const uint8_t *raw=(const void *)(uintptr_t)handoff.memory_map;size_t n=handoff.memory_map_size/handoff.descriptor_size;
    for(size_t i=0;i<n;i++)if(scratch.index[i].range.start<lapic_pa+P&&lapic_pa<scratch.index[i].range.end){
        uint64_t t=bm_efi_le(raw+scratch.index[i].offset,4);if(t!=0&&t!=11)return false;
    }
    return true;
}
static void mark_lapic_uc(struct pg_plan *p){
    uint64_t *tab=p->tables[0];
    for(unsigned shift=39;shift>=21;shift-=9){
        uint64_t e=tab[(lapic_pa>>shift)&511u],pa=e&UINT64_C(0x000ffffffffff000);
        if(!(e&1)||(e&128)||pa<p->tables_pa||pa-p->tables_pa>=p->capacity*P)fail("lapic-table");
        tab=(uint64_t *)(uintptr_t)pa;
    }
    uint64_t *leaf=&tab[(lapic_pa>>12)&511u];
    if(*leaf!=(lapic_pa|UINT64_C(0x8000000000000003)))fail("lapic-leaf");
    /* PAT entry 3 verified UC; select PCD/PWT, no broad MMIO identity map. */
    *leaf|=24;
}
#include "smp_user_133.inc"
static bool observe(size_t i){
    uint64_t sp,cr3,cr0,cr4,flags;uint16_t cs;struct descriptor gd,id;
    __asm__ volatile("mov %%rsp,%0; mov %%cr3,%1; mov %%cr0,%2; mov %%cr4,%3; pushfq; pop %4; mov %%cs,%5":"=r"(sp),"=r"(cr3),"=r"(cr0),"=r"(cr4),"=r"(flags),"=r"(cs));
    __asm__ volatile("sgdt %0; sidt %1":"=m"(gd),"=m"(id));
    if(i>=work.count||sp<stack_start(i)||sp>=stack_top(i)||cr3!=root||work.workers[i].apic_id!=live_id()||
       (flags&0x200)||cs!=24||(cr0&UINT64_C(0x80010001))!=UINT64_C(0x80010001)||!(cr4&32)||
       (msr(0xc0000080)&0xd00)!=0xd00||gd.limit!=mail->gdt.limit||gd.base!=mail->gdt.base||
       id.limit!=mail->idt.limit||id.base!=mail->idt.base)return false;
    observed[i]=(struct observed){.rsp=sp,.root=cr3};return smp133_join(&work,i,live_id());
}
static _Noreturn void ap_entry(uint64_t i){
    if(msr(0x277)!=boot_pat||!observe((size_t)i))arch_halt();
    while(!atomic_load_explicit(&work.go,memory_order_acquire))pause_cpu();
    if(!smp133_execute(&work,(size_t)i,ITERATIONS)||!pm_work((size_t)i)||!run_threads((size_t)i)||!su_work((size_t)i))arch_halt();
    arch_halt();
}
static bool icr_ready(void){uint64_t start=tsc();while(lapic[0x300/4]&(1u<<12)){if(expired(start,ticks_per_ms*1000))return false;pause_cpu();}return true;}
static void ipi(uint32_t id,uint32_t cmd){
    if(!icr_ready())fail("icr-busy");lapic[0x310/4]=id<<24;lapic[0x300/4]=cmd;if(!icr_ready())fail("icr-delivery");
}
static void start_ap(size_t i){
    mail->stack=stack_top(i);mail->slot=i;__asm__ volatile("mfence":::"memory");
    uint32_t id=work.workers[i].apic_id;
    ipi(id,0xc500);delay_us(10000);ipi(id,0x8500);delay_us(200);
    ipi(id,0x600|(uint32_t)(low/P));delay_us(200);
    if(!atomic_load_explicit(&work.workers[i].state,memory_order_acquire))ipi(id,0x600|(uint32_t)(low/P));
    uint64_t start=tsc();while(!atomic_load_explicit(&work.workers[i].state,memory_order_acquire)){
        if(expired(start,ticks_per_ms*5000))fail("ap-start-timeout");pause_cpu();
    }
}
static _Noreturn void bsp_entry(void){
    if(!observe(bsp))fail("bsp-context");
    arch_puts("STYLEOS SMP133 OWNED-ROOT");field("cr3",root);field("cpus",work.count);field("image-base",image_base);field("image-size",image_bytes);arch_putc('\n');
    /* No inherited external PIC interrupt may enter the isolated timer gate. */
    __asm__ volatile("outb %0,%1"::"a"((uint8_t)255),"Nd"((uint16_t)0x21));
    __asm__ volatile("outb %0,%1"::"a"((uint8_t)255),"Nd"((uint16_t)0xa1));
    lapic[0xf0/4]=(lapic[0xf0/4]&~255u)|0x1ffu;
    if(!su_init()||!pm132_init(&shared_pool,&shared_region,1))fail("shared-pm-admission");
    for(size_t i=0;i<work.count;i++)if(i!=bsp)start_ap(i);
    uint64_t rendezvous=tsc();
    while(atomic_load_explicit(&work.arrived,memory_order_acquire)!=work.count){
        if(expired(rendezvous,ticks_per_ms*5000))fail("rendezvous-timeout");
        pause_cpu();
    }
    if(!smp133_release(&work))fail("work-release");
    if(!smp133_execute(&work,bsp,ITERATIONS))fail("bsp-atomic-work");
    if(!pm_work(bsp))fail("bsp-allocator-work");
    if(!run_threads(bsp))fail("bsp-thread-work");
    if(!su_work(bsp))fail("bsp-user-work");
    uint64_t start=tsc();while(!smp133_done(&work,ITERATIONS)||!threads_done()||!su_done()){if(expired(start,ticks_per_ms*10000))fail("work-timeout");pause_cpu();}
    struct pm132_stats pm_stats;
    if(!pm132_stats(&shared_pool,&pm_stats)||pm_stats.used||pm_stats.free!=shared_region.pages||
       atomic_load(&pm_arrivals)!=4*PM_ROUNDS*work.count)fail("shared-pm-inventory");
    const volatile uint8_t *data=shared_region.mapping;
    for(size_t j=0;j<shared_region.pages*P;j++)if(data[j])fail("shared-pm-scrub");
    for(size_t i=0;i<work.count;i++){
        if(observed[i].pm_rounds!=PM_ROUNDS)fail("shared-pm-rounds");
        arch_puts("STYLEOS SMP133 CPU");field("id",work.workers[i].apic_id);field("bsp",i==bsp);field("rsp",observed[i].rsp);field("stack-start",stack_start(i));field("stack-end",stack_top(i));field("cr3",observed[i].root);field("work",work.workers[i].result);field("pm-rounds",observed[i].pm_rounds);arch_putc('\n');
    }
    for(size_t i=0;i<thread_count;i++){
        const struct st133_thread *t=&threads[i];
        if(t->state!=ST133_DONE||t->owner!=&dispatchers[i/THREADS_PER_CPU]||t->yields!=THREAD_ROUNDS||t->dispatches!=THREAD_ROUNDS+1||t->result!=UINT64_C(0x13300000)+i+THREAD_ROUNDS||t->observed_sp<t->low||t->observed_sp>=t->high)fail("thread-result");
        arch_puts("STYLEOS SMP133 THREAD");field("id",i);field("cpu",work.workers[i/THREADS_PER_CPU].apic_id);field("rsp",t->observed_sp);field("stack-start",t->low);field("stack-end",t->high);field("yields",t->yields);field("dispatches",t->dispatches);field("result",t->result);field("mode",irq_thread(i));field("irq",atomic_load(&irq_evidence[i].ticks));field("irq-rip",irq_evidence[i].rip);field("irq-rsp",irq_evidence[i].rsp);arch_putc('\n');
    }
    if(atomic_load(&thread_total)!=thread_count*THREAD_ROUNDS||atomic_load(&irq_total)!=work.count*IRQ_PER_CPU*THREAD_ROUNDS)fail("thread-total");
    arch_puts("STYLEOS SMP133 THREADS");field("count",thread_count);field("total",atomic_load(&thread_total));field("irq-total",atomic_load(&irq_total));field("spin-start",(uintptr_t)smp133_spin_begin);field("spin-end",(uintptr_t)smp133_spin_end);arch_putc('\n');
    arch_puts("STYLEOS SMP133 MEMORY");field("rounds",PM_ROUNDS*work.count);field("pages",pm_stats.total);field("free",pm_stats.free);field("arrivals",atomic_load(&pm_arrivals));arch_putc('\n');
    su_report();
    arch_puts("STYLEOS SMP133 PASS");field("cpus",work.count);field("total",atomic_load(&work.total));arch_putc('\n');
    arch_halt();
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *st){
    arch_console_init();arch_puts("STYLEOS SMP133 isolated post-EBS bring-up\n");
    if(!st||!st->boot_services||!image)fail("system-table");struct efi_boot_services *bs=st->boot_services;
    if(bs->hdr.header_size<264||!bs->handle_protocol||!bs->allocate_pool)fail("services");
    uint32_t a,b,c,d;cpuid(1,0,&a,&b,&c,&d);if((d&((1u<<9)|(1u<<4)|(1u<<5)|(1u<<16)))!=((1u<<9)|(1u<<4)|(1u<<5)|(1u<<16)))fail("cpu-features");
    cpuid(0x80000000,0,&a,&b,&c,&d);if(a<0x80000008)fail("extended-cpuid");
    cpuid(0x80000001,0,&a,&b,&c,&d);if(!(d&(1u<<20))||!(d&(1u<<29)))fail("nx-long-mode");
    cpuid(0x80000008,0,&a,&b,&c,&d);unsigned bits=a&255u;if(bits<36||bits>52)fail("physical-width");
    uint64_t cr4;__asm__ volatile("mov %%cr4,%0":"=r"(cr4));if(cr4&((1u<<12)|(1u<<17)|(1u<<23)))fail("unsupported-cr4");
    uint64_t apic=msr(0x1b);lapic_pa=apic&UINT64_C(0x000ffffffffff000);boot_pat=msr(0x277);
    if((apic&0xd00)!=0x900||!lapic_pa||(boot_pat&255u)!=6||((boot_pat>>24)&255u)!=0)fail("xapic-pat-mode");
    lapic=(void *)(uintptr_t)lapic_pa;
    const uint8_t *madt=0;size_t madt_bytes=0;struct acpi806_topology topo={0};
    acpi806_capture_source(st,&madt,&madt_bytes);
    struct cpu132_summary cpu={0};enum cpu132_match match=CPU132_UNKNOWN;
    if(!acpi806_copy_capture(&topo)||topo.lapic_physical!=lapic_pa||cpu132_read_checked(bs,&cpu,madt,madt_bytes,&match)!=EFI_SUCCESS||match!=CPU132_EXACT||cpu.enabled!=topo.enabled_lapics||cpu.enabled!=cpu.healthy_enabled||cpu.bsp_id!=live_id()||!cpu.enabled||cpu.enabled>255)fail("cpu-topology");
    work.count=(size_t)cpu.enabled;
    size_t obs_off=work.count*sizeof(struct smp133_worker);obs_off=(obs_off+7)&~(size_t)7;
    thread_count=work.count*THREADS_PER_CPU;
    size_t cpu_off=(obs_off+work.count*sizeof(struct observed)+7)&~(size_t)7;
    size_t thread_off=(cpu_off+work.count*sizeof(struct st133_cpu)+7)&~(size_t)7;
    size_t irq_off=(thread_off+thread_count*sizeof(struct st133_thread)+7)&~(size_t)7;
    size_t ledger_off=(irq_off+thread_count*sizeof(struct irq_observed)+P-1)&~(P-1);
    size_t pages=work.count*3,ledger_bytes=pages*sizeof(struct pm132_page);
    size_t data_off=(ledger_off+ledger_bytes+P-1)&~(P-1);
    meta_bytes=data_off+pages*P;
    meta=alloc(bs,UINT32_MAX,meta_bytes/P);memset((void *)(uintptr_t)meta,0,meta_bytes);
    shared_region=(struct pm132_region){.pa=meta+data_off,.pages=pages,.mapping=(void *)(uintptr_t)(meta+data_off),
        .ledger=(void *)(uintptr_t)(meta+ledger_off),.ledger_bytes=ledger_bytes};
    work.workers=(void *)(uintptr_t)meta;observed=(void *)(uintptr_t)(meta+obs_off);
    dispatchers=(void *)(uintptr_t)(meta+cpu_off);threads=(void *)(uintptr_t)(meta+thread_off);irq_evidence=(void *)(uintptr_t)(meta+irq_off);
    struct roster r={0};if(!acpi806_madt_cpu_ids(madt,madt_bytes,add_id,&r)||r.n!=work.count)fail("roster");
    bsp=work.count;for(size_t i=0;i<work.count;i++){atomic_init(&work.workers[i].state,0);if(work.workers[i].apic_id==cpu.bsp_id)bsp=i;}if(bsp==work.count)fail("bsp-roster");
    stack_bytes=(2*work.count+thread_count)*STRIDE;stacks=alloc(bs,UINT32_MAX,stack_bytes/P);low=alloc(bs,0x9ffff,2);
    for(size_t i=0;i<work.count;i++){
        dispatchers[i].threads=threads+i*THREADS_PER_CPU;dispatchers[i].count=THREADS_PER_CPU;atomic_init(&dispatchers[i].done,false);
        for(size_t j=0;j<THREADS_PER_CPU;j++){
            uint64_t at=thread_stack(i*THREADS_PER_CPU+j);
            atomic_init(&irq_evidence[i*THREADS_PER_CPU+j].ticks,0);
            if(!st133_init(&dispatchers[i],j,at,at+STACK_PAGES*P,j<COOP_PER_CPU?thread_job:timer_job))fail("thread-init");
        }
    }
    uintptr_t blob_start=(uintptr_t)smp133_trampoline,blob_end=(uintptr_t)smp133_trampoline_end;
    if(blob_end<=blob_start||blob_end-blob_start>P||(uintptr_t)smp133_pm<blob_start||(uintptr_t)smp133_pm>=blob_end||
       (uintptr_t)smp133_lm<blob_start||(uintptr_t)smp133_lm>=blob_end||(uintptr_t)smp133_gdt<blob_start||
       (uintptr_t)smp133_gdt_end<= (uintptr_t)smp133_gdt||(uintptr_t)smp133_gdt_end>blob_end)fail("trampoline-size");
    size_t blob=blob_end-blob_start;
    memset((void *)(uintptr_t)low,0,2*P);memcpy((void *)(uintptr_t)low,smp133_trampoline,blob);mail=(void *)(uintptr_t)(low+P);
    mail->pm=(uint32_t)(low+((uintptr_t)smp133_pm-blob_start));mail->pm_cs=8;
    mail->lm=(uint32_t)(low+((uintptr_t)smp133_lm-blob_start));mail->lm_cs=24;
    mail->gdt=(struct descriptor){(uint16_t)((uintptr_t)smp133_gdt_end-(uintptr_t)smp133_gdt-1),low+((uintptr_t)smp133_gdt-blob_start)};
    uint64_t trap=(uintptr_t)smp133_trap;for(size_t i=0;i<256;i++)idt[i]=(struct gate){(uint16_t)trap,24,0,0x8e,(uint16_t)(trap>>16),(uint32_t)(trap>>32),0};
    uint64_t irq=(uintptr_t)smp133_timer_irq,spurious=(uintptr_t)smp133_spurious_irq;
    idt[TIMER_VECTOR]=(struct gate){(uint16_t)irq,24,0,0x8e,(uint16_t)(irq>>16),(uint32_t)(irq>>32),0};
    idt[255]=(struct gate){(uint16_t)spurious,24,0,0x8e,(uint16_t)(spurious>>16),(uint32_t)(spurious>>32),0};
    mail->idt=(struct descriptor){sizeof idt-1,(uintptr_t)idt};mail->entry=(uintptr_t)ap_entry;
    struct efi_guid loaded_guid={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
    void *iface=0;if(bs->handle_protocol(image,&loaded_guid,&iface)!=EFI_SUCCESS||!iface)fail("loaded-image");struct efi_loaded_image *li=iface;
    uint64_t base=(uintptr_t)li->image_base,bytes=li->image_size;if(!bytes||bytes>UINT64_MAX-base)fail("image-extent");image_base=base;image_bytes=bytes;
    struct s790_low_request req={.image={base,base+bytes},.boot_stack={stack_start(bsp),stack_top(bsp)},.loaded_image=li->image_base,.required_exec=(uintptr_t)bsp_entry,.required_write=(uintptr_t)&work,.required_rsp=stack_top(bsp)-8};
    struct pg_plan plan;if(!s790_plan_owned_low(&req,&plan))fail("pe-rights");
    su_prepare(bs);
    size_t count=plan.count+2*work.count-1+4+thread_count+su_map_count();struct pg_mapping *maps=0;
    if(bs->allocate_pool(EFI_LOADER_DATA,count*sizeof *maps,(void **)&maps)!=EFI_SUCCESS||!maps)fail("map-vector");
    size_t n=0;for(size_t i=0;i<plan.count;i++)maps[n++]=plan.maps[i];
    for(size_t i=0;i<work.count;i++)if(i!=bsp)maps[n++]=(struct pg_mapping){stack_start(i),stack_start(i),STACK_PAGES*P,PG_WRITE};
    for(size_t i=0;i<thread_count;i++)maps[n++]=(struct pg_mapping){thread_stack(i),thread_stack(i),STACK_PAGES*P,PG_WRITE};
    for(size_t i=0;i<work.count;i++)maps[n++]=(struct pg_mapping){su_stack(i),su_stack(i),STACK_PAGES*P,PG_WRITE};
    n=su_maps(maps,n);
    maps[n++]=(struct pg_mapping){meta,meta,meta_bytes,PG_WRITE};maps[n++]=(struct pg_mapping){low,low,P,PG_EXEC};maps[n++]=(struct pg_mapping){low+P,low+P,P,PG_WRITE};maps[n++]=(struct pg_mapping){lapic_pa,lapic_pa,P,PG_WRITE};
    if(n!=count)fail("map-count");plan.count=0;plan.pa_bits=bits;
    plan.capacity=pg_x64_table_demand_vector(maps,n);if(!plan.capacity)fail("table-demand");root=alloc(bs,UINT32_MAX,plan.capacity);plan.tables=(void *)(uintptr_t)root;plan.tables_pa=root;mail->root=(uint32_t)root;
    const struct boot_range allocations[]={{base,base+bytes},{stacks,stacks+stack_bytes},{meta,meta+meta_bytes},{low,low+2*P},{root,root+plan.capacity*P},{lapic_pa,lapic_pa+P},{su_base,su_base+su_bytes}};
    for(size_t i=0;i<sizeof allocations/sizeof *allocations;i++)for(size_t j=0;j<i;j++)
        if(allocations[i].start<allocations[j].end&&allocations[j].start<allocations[i].end)fail("allocation-overlap");
    struct pg_result built=pg_build_sized_vector(&plan,maps,n);if(built.error!=PG_OK||built.root!=root||built.used!=plan.capacity||!pg_x64_table_order_vector(&plan,maps,n,built.used))fail("table-build");
    for(size_t i=0;i<n;i++)for(uint64_t j=0;j<maps[i].bytes;j+=P){struct pg_lookup q;if(pg_lookup_sized_vector(&plan,maps,n,maps[i].va+j,&q)!=PG_OK||q.pa!=maps[i].pa+j||q.flags!=maps[i].flags)fail("table-audit");}
    for(size_t i=0;i<work.count;i++){struct pg_lookup q;if(pg_lookup_sized_vector(&plan,maps,n,stack_start(i)-P,&q)==PG_OK)fail("stack-guard");}
    for(size_t i=0;i<thread_count;i++){struct pg_lookup q;if(pg_lookup_sized_vector(&plan,maps,n,thread_stack(i)-P,&q)==PG_OK)fail("thread-guard");}
    for(size_t i=0;i<work.count;i++){struct pg_lookup q;if(pg_lookup_sized_vector(&plan,maps,n,su_stack(i)-P,&q)==PG_OK)fail("user-rsp0-guard");}
    mark_lapic_uc(&plan);su_roots(&plan);
    typedef EFI_STATUS (EFIAPI *stall_fn)(UINTN);stall_fn stall=*(stall_fn *)((uint8_t *)bs+248);if(!stall)fail("stall-service");uint64_t before=tsc();if(stall(10000)!=EFI_SUCCESS)fail("stall");ticks_per_ms=(tsc()-before)/10;if(ticks_per_ms<1000||ticks_per_ms>UINT64_C(1000000000))fail("tsc-calibration");
    if(styleos_exit_boot_services_indexed(bs,image,&handoff,&scratch)!=EFI_SUCCESS)fail("exit-boot-services");
    __asm__ volatile("cli":::"memory");
    if(bm_efi_index_build((void *)(uintptr_t)handoff.memory_map,handoff.memory_map_size,handoff.descriptor_size,handoff.descriptor_version,scratch.index,scratch.capacity)!=BM_OK||!covers(base,bytes,true)||!covers(meta,meta_bytes,false)||!covers(stacks,stack_bytes,false)||!covers(low,2*P,false)||!covers(root,plan.capacity*P,false)||!covers(su_base,su_bytes,false)||!lapic_not_ram())fail("final-ownership");
    arch_puts("STYLEOS SMP133 EBS PASS\n");wrmsr(0xc0000080,msr(0xc0000080)|UINT64_C(0x800));
    smp133_enter(root,stack_top(bsp),mail,bsp_entry);
}
