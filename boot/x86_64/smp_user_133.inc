/* Included in the isolated SMP image after the owned-root helpers. The actual
 * production registry/dispatcher and PM132 table stores are linked unchanged.
 * No claim of installed SMP: desktop syscall/IST handling is not wired. */
#include <styleos/process_scheduler.h>
#include <styleos/fx_context_849.h>
#define SU_VA UINT64_C(0x200000000000)
#define SU_NX (UINT64_C(1)<<63)
#define SU_PAGES 6u /* child PML4, PDPT, PD, PT, code, stack */
struct su_bridge {
    uint64_t saved,safe,child,cr0,cookie,forbidden;
    uint64_t result,seen_root,cr2,frame,vector,error,rip,cs,flags,rsp,ss;
    uint64_t gpr[15],resume,kernel_fx,user_fx;
};
_Static_assert(sizeof(struct su_bridge)==280&&offsetof(struct su_bridge,kernel_fx)==264&&offsetof(struct su_bridge,user_fx)==272&&offsetof(struct su_bridge,gpr)==136&&offsetof(struct su_bridge,resume)==256&&offsetof(struct su_bridge,result)==48&&offsetof(struct su_bridge,ss)==128,"CPL3 bridge ABI");
struct __attribute__((packed)) su_tss {uint32_t reserved;uint64_t rsp[3],zero,ist[7],zero2;uint16_t zero3,iomap;};
_Static_assert(sizeof(struct su_tss)==104&&offsetof(struct su_tss,rsp)==4&&offsetof(struct su_tss,iomap)==102,"TSS ABI");
struct su_cpu {struct su_bridge bridge;uint64_t gdt[8];struct su_tss tss;_Atomic bool done;struct s849_image kernel_fx,check_fx;uint32_t mask,switches;};
struct su_job {struct ps_admitted admission;uint64_t root,stack,cookie,forbidden,cpu,serial,vector,error,rip,frame,cr2,cs,ss,flags;struct su_bridge interrupted;uint64_t pre_serial,pre_cpu,ready_rip,ready_frame,ready_flags,ready_vector;struct s849_image fx,pre_fx,ready_fx;struct pm132_lease leases[2];uint64_t observed_cookie;bool fresh;};
static struct su_cpu *su_cpus;
static struct su_job *su_jobs,*su_reused;
static struct pm132 su_root_pool;
static struct pm132_region *su_root_regions;
static uint64_t *su_template;
static struct ps_lane *su_lanes;
static uint64_t su_base,su_bytes,su_pool_base,su_pool_bytes;
static struct pm132 su_pool;
static struct pm132_region su_region;
static struct pm132_table_store su_registry_store,su_slot_store;
static struct pr_table su_registry;
static struct ps_dispatcher su_dispatcher;
static _Atomic uint64_t su_arrivals,su_claims;
extern void su133_enter(struct su_bridge *),su133_call(void),su133_pf(void),su133_ready(void);
extern const uint8_t su133_code[],su133_exit_pc[],su133_fault_pc[],su133_code_end[],su133_spin_begin[],su133_spin_end[],su133_ready_pc[];
static uint64_t su_stack(size_t i){return stacks+(work.count+thread_count+i)*STRIDE+P;}
static void *su_allocate(void *p,size_t n){return pm132_table_allocate(p,n);}
static void su_release(void *p,void *v,size_t n){if(!pm132_table_release(p,v,n))st133_trap();}
static bool su_resize(void *p,void *v,size_t a,size_t b){return pm132_table_resize(p,v,a,b);}
static void su_gate(unsigned i,void (*entry)(void),uint8_t type){uint64_t p=(uintptr_t)entry;idt[i]=(struct gate){(uint16_t)p,24,0,type,(uint16_t)(p>>16),(uint32_t)(p>>32),0};}
static void su_prepare(struct efi_boot_services *bs){
    size_t n=work.count*2;
    uint64_t descriptors=(work.count*sizeof *su_cpus+(n+work.count)*sizeof *su_jobs+work.count*sizeof *su_lanes+
        2*work.count*sizeof *su_root_regions+5*work.count*sizeof(struct pm132_page)+P+P-1)&~(P-1);
    /* Enough for power-of-two growth of both actual tables plus relocation.
     * Size derives from the admitted workload, not a process-count ceiling. */
    size_t pool_pages=8+8*((n*(sizeof(struct pr_entry)+sizeof(struct ps_slot))+P-1)/P);
    uint64_t ledger=(pool_pages*sizeof(struct pm132_page)+P-1)&~(P-1);
    su_pool_bytes=pool_pages*P;su_bytes=descriptors+n*SU_PAGES*P+ledger+su_pool_bytes;
    su_base=alloc(bs,UINT32_MAX,su_bytes/P);memset((void *)(uintptr_t)su_base,0,su_bytes);
    su_cpus=(void *)(uintptr_t)su_base;su_jobs=(void *)(su_cpus+work.count);su_reused=su_jobs+n;su_lanes=(void *)(su_reused+work.count);
    su_root_regions=(void *)(su_lanes+work.count);
    struct pm132_page *ledger_records=(void *)(su_root_regions+2*work.count);
    su_template=(void *)(ledger_records+5*work.count);
    uint64_t data=su_base+descriptors;
    su_pool_base=data+n*SU_PAGES*P+ledger;
    su_region=(struct pm132_region){su_pool_base,pool_pages,(void *)(uintptr_t)su_pool_base,(void *)(uintptr_t)(su_pool_base-ledger),ledger};
    size_t code=(uintptr_t)su133_code_end-(uintptr_t)su133_code;
    if(!code||code>P)fail("user-code-size");
    for(size_t i=0;i<n;i++){
        uint64_t pa=data+i*SU_PAGES*P;
        su_jobs[i].root=pa;su_jobs[i].stack=pa+5*P;su_jobs[i].cookie=UINT64_C(0x13310800)+i;
        if(i>=work.count)su_jobs[i].forbidden=data+(i-work.count)*SU_PAGES*P+5*P;
        memcpy((void *)(uintptr_t)(pa+4*P),su133_code,code);
        if(i<work.count){
            su_root_regions[2*i]=(struct pm132_region){pa,4,(void *)(uintptr_t)pa,ledger_records+5*i,4*sizeof *ledger_records};
            su_root_regions[2*i+1]=(struct pm132_region){pa+5*P,1,(void *)(uintptr_t)(pa+5*P),ledger_records+5*i+4,sizeof *ledger_records};
        }
    }
    /* These exact regions are already held by AllocatePages. Their final
     * WB identity/ownership is checked again by the post-EBS boot route. */
    if(!pm132_init(&su_root_pool,su_root_regions,2*work.count))fail("user-root-pool");
    for(size_t i=0;i<work.count;i++){
        uint32_t owner=0x1400u+(uint32_t)i;
        if(!pm132_acquire_region(&su_root_pool,2*i,owner,4,su_jobs[i].leases)||
           !pm132_acquire_region(&su_root_pool,2*i+1,owner,1,su_jobs[i].leases+1)||
           su_jobs[i].leases[0].pa!=su_jobs[i].root||su_jobs[i].leases[1].pa!=su_jobs[i].stack)fail("user-root-lease");
    }
    su_gate(128,su133_call,0xee);su_gate(129,su133_ready,0xee);su_gate(14,su133_pf,0x8e);
}
/* Keep the supervisor physical alias of each user code page RO/NX.
 * This prevents a writable alias of executable user code after EBS. The
 * rest of the private region remains supervisor RW/NX. */
static size_t su_map_count(void){return 4*work.count+1;}
static size_t su_maps(struct pg_mapping *maps,size_t n){
    uint64_t cursor=su_base;
    for(size_t i=0;i<work.count*2;i++){
        uint64_t code=su_jobs[i].root+4*P;
        if(code<=cursor||code+P>=su_base+su_bytes)fail("user-code-alias-range");
        maps[n++]=(struct pg_mapping){cursor,cursor,code-cursor,PG_WRITE};
        maps[n++]=(struct pg_mapping){code,code,P,0};
        cursor=code+P;
    }
    maps[n++]=(struct pg_mapping){cursor,cursor,su_base+su_bytes-cursor,PG_WRITE};
    return n;
}
static void su_make_root(struct su_job *j){
    uint64_t pa=j->root;uint64_t *p=(void *)(uintptr_t)pa;
    memcpy(p,su_template,P);p[64]=(pa+P)|7;p[512]=(pa+2*P)|7;p[1024]=(pa+3*P)|7;
    p[1536]=(pa+4*P)|5;p[1538]=(pa+5*P)|7|SU_NX;
    if(p[1537]||p[1536]&2||!(p[1538]&SU_NX))fail("user-leaf-rights");
}
static void su_roots(const struct pg_plan *plan){
    const uint64_t *safe=plan->tables[0];
    /* The read-only-in-use template is retained in owned supervisor metadata;
     * the live safe page table itself need not have an identity alias. */
    if(safe[64])fail("user-va-conflict");
    for(size_t j=0;j<512;j++)if(safe[j]&4)fail("user-safe-permission");
    memcpy(su_template,safe,P);
    for(size_t i=0;i<work.count*2;i++)su_make_root(&su_jobs[i]);
}
static bool su_init(void){
    pr_init(&su_registry);
    if(ps_init(&su_dispatcher,&su_registry,root)!=PS_OK||!pm132_init(&su_pool,&su_region,1)||
       !pm132_table_start_shared(&su_registry_store,&su_pool,0x1331)||!pm132_table_start_shared(&su_slot_store,&su_pool,0x1332))return false;
    struct kr132_allocator a={&su_registry_store,su_allocate,su_release,su_resize},b={&su_slot_store,su_allocate,su_release,su_resize};
    if(!kr132_configure(&su_registry.dynamic_processes,a)||!ps_configure(&su_dispatcher,b))return false;
    for(size_t i=0;i<work.count;i++){su_lanes[i].cpu_id=work.workers[i].apic_id;atomic_init(&su_cpus[i].done,false);}
    if(ps_smp_bind(&su_dispatcher,su_lanes,work.count)!=PS_OK)return false;
    for(size_t i=0;i<work.count*2;i++)if(ps_smp_register(&su_dispatcher,i+1,su_jobs[i].root,0,"smp-cpl3",&su_jobs[i].admission)!=PS_OK)return false;
    return true;
}
static bool su_barrier(uint64_t step){
    uint64_t at=tsc();atomic_fetch_add_explicit(&su_arrivals,1,memory_order_acq_rel);
    while(atomic_load_explicit(&su_arrivals,memory_order_acquire)<step*work.count){if(expired(at,ticks_per_ms*10000))return false;pause_cpu();}return true;
}
static uint64_t su_read(const uint8_t *b,unsigned n){uint64_t x=0;for(unsigned i=0;i<n;i++)x|=(uint64_t)b[i]<<(8*i);return x;}
static bool su_fx_cpu(struct su_cpu *c){
    struct s849_caps cap={0};uint32_t a,b;cpuid(1,0,&a,&b,&cap.leaf1_ecx,&cap.leaf1_edx);
    const uint32_t need=1u|(1u<<24)|(1u<<25)|(1u<<26);
    if((cap.leaf1_edx&need)!=need)return false;
    __asm__ volatile("mov %%cr0,%0;mov %%cr4,%1":"=r"(cap.cr0),"=r"(cap.cr4));
    cap.cr0=(cap.cr0|0x22u)&~UINT64_C(0xc);cap.cr4=(cap.cr4|0x600u)&~UINT64_C(0x40000);
    __asm__ volatile("mov %0,%%cr0;mov %1,%%cr4"::"r"(cap.cr0),"r"(cap.cr4):"memory");
    cpuid(1,0,&a,&b,&cap.leaf1_ecx,&cap.leaf1_edx);
    __asm__ volatile("fxsave64 %0":"=m"(c->check_fx)::"memory");
    cap.mxcsr_mask=(uint32_t)su_read(c->check_fx.bytes+28,4);
    if(!s849_admit(&cap,&c->mask)||!s849_image_reset(&c->kernel_fx,c->mask))return false;
    /* Distinct known supervisor signature; never exposed to user state. */
    uint64_t sig=UINT64_C(0x133f0000)+live_id();
    for(unsigned j=0;j<8;j++)c->kernel_fx.bytes[160+j]=(uint8_t)(sig>>(8*j));
    __asm__ volatile("fxrstor64 %0"::"m"(c->kernel_fx):"memory");return true;
}
static bool su_enter_fx(struct su_cpu *c,struct su_job *j){
    if(!s849_image_valid(&j->fx,c->mask))return false;
    c->bridge.kernel_fx=(uintptr_t)&c->kernel_fx;c->bridge.user_fx=(uintptr_t)&j->fx;
    su133_enter(&c->bridge);
    __asm__ volatile("fxsave64 %0":"=m"(c->check_fx)::"memory");
    if(!s849_arch_equal(&c->kernel_fx,&c->check_fx,c->mask)||
       su_read(c->check_fx.bytes+160,8)!=UINT64_C(0x133f0000)+live_id()||!s849_image_valid(&j->fx,c->mask))return false;
    ++c->switches;return true;
}
static bool su_fx_payload(struct su_job *j){
    const uint8_t *f=j->fx.bytes,*top=(const uint8_t *)(uintptr_t)(j->stack+P);
    if(su_read(f,2)!=0x37f||su_read(f+2,2)!=0x3800||f[4]!=0x80||su_read(f+24,4)!=0x3f80||
       su_read(f+32,8)!=UINT64_C(0x8000000000000000)||su_read(f+40,2)!=0x3fff||
       su_read(f+160,8)!=j->cookie||su_read(f+168,8)||su_read(f+400,8)!=~j->cookie||su_read(f+408,8))return false;
    for(unsigned k=176;k<400;k++)if(f[k])return false;
    if(su_read(top-66,2)!=0x37f||su_read(top-72,4)!=0x1f80||su_read(top-74,2))return false;
    for(unsigned k=32;k<64;k++)if(top[-(int)k-1])return false;
    j->fresh=true;return true;
}
static bool su_load_cpu(size_t i){
    uint64_t cr4;__asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    if(!interrupts_off()||(cr4&((1u<<7)|(1u<<16)|(1u<<17))))return false;
    struct su_cpu *c=&su_cpus[i];c->tss.rsp[0]=su_stack(i)+STACK_PAGES*P;c->tss.iomap=sizeof c->tss;
    c->gdt[1]=UINT64_C(0x00cf9b000000ffff);c->gdt[2]=UINT64_C(0x00cf93000000ffff);c->gdt[3]=UINT64_C(0x00af9b000000ffff);
    c->gdt[4]=UINT64_C(0x00affb000000ffff);c->gdt[5]=UINT64_C(0x00cff3000000ffff);
    uint64_t at=(uintptr_t)&c->tss;
    c->gdt[6]=(sizeof c->tss-1)|((at&0xffffff)<<16)|UINT64_C(0x890000000000)|((at&UINT64_C(0xff000000))<<32);c->gdt[7]=at>>32;
    struct descriptor gd={sizeof c->gdt-1,(uintptr_t)c->gdt};uint16_t tr=48,actual;
    __asm__ volatile("lgdt %1; ltr %2; str %0":"=r"(actual):"m"(gd),"r"(tr):"memory");
    uint16_t null_selector=0;__asm__ volatile("mov %0,%%gs"::"r"(null_selector):"memory");
    wrmsr(0xc0000101,(uintptr_t)&c->bridge);wrmsr(0xc0000102,0);
    struct descriptor live;__asm__ volatile("sgdt %0":"=m"(live));
    return su_fx_cpu(c)&&actual==48&&live.base==gd.base&&live.limit==gd.limit&&((c->gdt[6]>>40)&15)==11&&msr(0xc0000101)==(uintptr_t)&c->bridge;
}
/* First failure is terminal and independently attributable to the CPU and
 * phase; no concurrent UART writes or optimistic completion. */
static atomic_flag su_failed=ATOMIC_FLAG_INIT;
static _Noreturn void su_reject(size_t i,size_t phase,const char *reason){
    if(!atomic_flag_test_and_set_explicit(&su_failed,memory_order_acq_rel)){
        struct su_bridge *b=&su_cpus[i].bridge;
        arch_puts("STYLEOS SMP133 FAIL user-");arch_puts(reason);
        field("cpu",work.workers[i].apic_id);field("phase",phase);field("vector",b->vector);field("rip",b->rip);field("flags",b->flags);field("frame",b->frame);field("error",b->error);field("timer",lapic[0x390/4]);field("lvt",lapic[0x320/4]);arch_putc('\n');
    }
    arch_halt();
}
static bool su_frame(const struct su_bridge *b,const struct su_job *job,size_t i){
    uint64_t safe;__asm__ volatile("mov %%cr3,%0":"=r"(safe));
    return !b->saved&&safe==root&&interrupts_off()&&b->seen_root==job->root&&b->result==job->cookie&&b->cs==35&&b->ss==43&&(b->flags&2)&&!(b->flags&~UINT64_C(0x10ad7))&&b->rsp==SU_VA+3*P&&
        b->frame==su_stack(i)+STACK_PAGES*P-56&&*(uint64_t *)(uintptr_t)(job->stack+P-8)==job->cookie;
}
/* Terminal exact ticket has been accepted on the restored safe CR3. PCID
 * and PGE are disabled on every lane, and every prior exclusive child
 * entry returned through a CR3 write. No other child shares these mutable
 * page-table or stack pages. Code aliases are immutable and stay reserved. */
static bool su_recycle(size_t j){
    struct su_job *old=&su_jobs[j],*fresh=&su_reused[j];
    const uint32_t owner=0x1400u+(uint32_t)j,new_owner=0x1500u+(uint32_t)j;
    if(!pm132_owner_matches(&su_root_pool,owner,old->leases,2)||
       !pm132_release_many(&su_root_pool,owner,old->leases,2)||
       pm132_live(&su_root_pool,old->leases[0])||pm132_live(&su_root_pool,old->leases[1]))return false;
    /* Fixture partitions physical regions per root; no other worker can
     * acquire these regions between release, zero check and reacquisition. */
    for(size_t i=0;i<2;i++){
        const volatile uint8_t *v=(void *)(uintptr_t)old->leases[i].pa;
        for(size_t k=0;k<old->leases[i].pages*P;k++)if(v[k])return false;
    }
    fresh->root=old->root;fresh->stack=old->stack;fresh->cookie=UINT64_C(0x13310900)+j;
    fresh->forbidden=su_jobs[work.count+j].stack;
    if(!pm132_acquire_region(&su_root_pool,2*j,new_owner,4,fresh->leases)||
       !pm132_acquire_region(&su_root_pool,2*j+1,new_owner,1,fresh->leases+1)||
       fresh->leases[0].pa!=old->root||fresh->leases[1].pa!=old->stack||
       fresh->leases[0].generation<=old->leases[0].generation||fresh->leases[1].generation<=old->leases[1].generation||
       pm132_release_many(&su_root_pool,owner,old->leases,2)||
       !pm132_owner_matches(&su_root_pool,new_owner,fresh->leases,2))return false;
    su_make_root(fresh);
    return ps_smp_register(&su_dispatcher,2*work.count+j+1,fresh->root,0,"smp-reused",&fresh->admission)==PS_OK&&fresh->admission.pid!=old->admission.pid;
}
static bool su_work(size_t i){
    if(!su_load_cpu(i))su_reject(i,0,"cpu-load");
    struct su_bridge *b=&su_cpus[i].bridge;uint32_t cpu=live_id();
    /* Round-robin phases: initial normal slices yield, fault jobs retire,
     * then the original slices resume (possibly on a different CPU). */
    for(size_t phase=0;phase<4;phase++){
        /* Deterministic claim order for this fixture only: the final round
         * rotates CPUs so every resumed context migrates when count > 1. */
        size_t ordinal=phase==2?(i+work.count-1)%work.count:i;
        uint64_t turn=phase*work.count+ordinal,at=tsc();
        while(atomic_load_explicit(&su_claims,memory_order_acquire)!=turn){if(expired(at,ticks_per_ms*10000))su_reject(i,phase,"claim-turn");pause_cpu();}
        struct ps_ticket t={0};if(ps_smp_next(&su_dispatcher,cpu,&t)!=PS_OK||!t.handle||t.handle>work.count*3)su_reject(i,phase,"claim");
        atomic_fetch_add_explicit(&su_claims,1,memory_order_release);
        size_t j=(size_t)t.handle-1;bool reused=phase==3,fault=phase==1||reused,preempt=phase==0;
        if((reused&&j<2*work.count)||(!reused&&j!=ordinal+(fault?work.count:0)))su_reject(i,phase,"claim-index");
        struct su_job *job=reused?&su_reused[j-2*work.count]:&su_jobs[j];
        if(t.pid!=job->admission.pid||t.user_root!=job->root||!su_barrier(phase*2+1))su_reject(i,phase,"claim-order");
        if(phase==2){if(!job->pre_serial||job->interrupted.vector!=TIMER_VECTOR||(work.count>1&&job->pre_cpu==cpu))su_reject(i,phase,"migration");*b=job->interrupted;b->resume=1;}
        else { *b=(struct su_bridge){.safe=root,.child=job->root,.cookie=job->cookie,.forbidden=job->forbidden};
            if(!s849_image_reset(&job->fx,su_cpus[i].mask))su_reject(i,phase,"fx-reset");
        }
        if(!interrupts_off()||timer_pending()||!(lapic[0x320/4]&TIMER_MASK)||lapic[0x390/4])su_reject(i,phase,"timer-idle");
        if(preempt){
            /* Enter at CPL3 with IF clear and timer masked. The user payload
             * must initialize its registers and stack before its ready trap.
             * No assumption about guest scheduling latency before IRETQ. */
            if(!su_enter_fx(&su_cpus[i],job)||!su_fx_payload(job))su_reject(i,phase,"fx-ready");
            job->ready_fx=job->fx;
            uint64_t ready=SU_VA+(uintptr_t)su133_ready_pc-(uintptr_t)su133_code;
            if(!su_frame(b,job,i)||b->vector!=129||b->error||b->rip!=ready||(b->flags&0x200)||
               b->gpr[8]!=job->cookie||b->gpr[9]!=~job->cookie||timer_pending()||lapic[0x390/4])su_reject(i,phase,"ready-frame");
            job->ready_rip=b->rip;job->ready_frame=b->frame;job->ready_flags=b->flags;job->ready_vector=b->vector;
            b->resume=1;b->flags|=0x200;
            lapic[0x320/4]=TIMER_VECTOR;lapic[0x380/4]=TIMER_COUNT;
        }
        if(!su_enter_fx(&su_cpus[i],job)||!su_fx_payload(job))su_reject(i,phase,"fx-return");
        uint64_t safe;__asm__ volatile("mov %%cr3,%0":"=r"(safe));
        if(!su_frame(b,job,i))su_reject(i,phase,"return-frame");
        if(preempt){
            uint64_t lo=SU_VA+(uintptr_t)su133_spin_begin-(uintptr_t)su133_code,hi=SU_VA+(uintptr_t)su133_spin_end-(uintptr_t)su133_code;
            if(b->vector!=TIMER_VECTOR||b->error||b->rip<lo||b->rip>=hi||!(b->flags&0x200)||!(lapic[0x170/4]&1u)||lapic[0x390/4]||
               (lapic[0x320/4]&(TIMER_MASK|0x600ffu))!=TIMER_VECTOR||b->gpr[8]!=job->cookie||b->gpr[9]!=~job->cookie)su_reject(i,phase,"timer-frame");
            lapic[0x320/4]=TIMER_MASK|TIMER_VECTOR;lapic[0xb0/4]=0;if(timer_pending())su_reject(i,phase,"timer-eoi");
            if(!s849_arch_equal(&job->ready_fx,&job->fx,su_cpus[i].mask))su_reject(i,phase,"fx-preempt");
            job->pre_fx=job->fx;
            job->interrupted=*b;job->pre_serial=t.serial;job->pre_cpu=cpu;
            *(volatile uint64_t *)(uintptr_t)(job->stack+P-16)=1;
            if(ps_smp_accept(&su_dispatcher,cpu,t,b->seen_root,safe,PS_YIELD)!=PS_OK)su_reject(i,phase,"yield-ticket");
        }else{
            uint64_t pc=SU_VA+(uintptr_t)(fault?su133_fault_pc:su133_exit_pc)-(uintptr_t)su133_code;
            if(timer_pending()||b->rip!=pc||b->vector!=(fault?14:128)||b->error!=(fault?5:0)||(fault&&b->cr2!=job->forbidden)||
               !!(b->flags&0x200)==fault||(!fault&&(b->gpr[8]!=job->cookie||b->gpr[9]!=~job->cookie)))su_reject(i,phase,"terminal-frame");
            if(!fault&&!s849_arch_equal(&job->pre_fx,&job->fx,su_cpus[i].mask))su_reject(i,phase,"fx-migration");
            if(ps_smp_accept(&su_dispatcher,cpu,t,b->seen_root,safe,fault?PS_FAULT:PS_EXIT)!=PS_OK||ps_smp_reap_root(&su_dispatcher,job->admission,t.handle,t.user_root)!=PS_OK)su_reject(i,phase,"terminal-ticket");
            job->cpu=cpu;job->serial=t.serial;job->vector=b->vector;job->error=b->error;job->rip=b->rip;job->frame=b->frame;job->cr2=fault?b->cr2:0;job->cs=b->cs;job->ss=b->ss;job->flags=b->flags;
            job->observed_cookie=*(uint64_t *)(uintptr_t)(job->stack+P-8);
            if(phase==2&&!su_recycle(j))su_reject(i,phase,"root-recycle");
        }
        if(!su_barrier(phase*2+2))su_reject(i,phase,"finish-barrier");
    }
    atomic_store_explicit(&su_cpus[i].done,true,memory_order_release);return true;
}
static bool su_done(void){for(size_t i=0;i<work.count;i++)if(!atomic_load_explicit(&su_cpus[i].done,memory_order_acquire))return false;return true;}
static void su_report(void){
    struct pm132_stats st,roots;
    if(!su_done()||ps_smp_unbind(&su_dispatcher)!=PS_OK||pr_snapshot(&su_registry,0,0,true)||su_registry.dynamic_processes.capacity||su_dispatcher.dynamic_slots.capacity||!pm132_stats(&su_pool,&st)||st.used||su_dispatcher.ticket_serial!=work.count*4||atomic_load(&su_arrivals)!=work.count*8||atomic_load(&su_claims)!=work.count*4||!pm132_stats(&su_root_pool,&roots)||roots.used!=5*work.count||roots.total!=roots.used)fail("user-reclaim");
    for(size_t i=0;i<work.count;i++){
        if(su_cpus[i].switches!=5)fail("fx-switches");
        arch_puts("STYLEOS SMP133 UCPU");field("id",work.workers[i].apic_id);field("gdt",(uintptr_t)su_cpus[i].gdt);field("tss",(uintptr_t)&su_cpus[i].tss);field("rsp0",su_cpus[i].tss.rsp[0]);field("fx-mask",su_cpus[i].mask);field("fx-switches",su_cpus[i].switches);arch_putc('\n');
    }
    for(size_t i=0;i<work.count*2;i++){
        const struct su_job *j=&su_jobs[i];arch_puts("STYLEOS SMP133 USER");field("id",i);field("cpu",j->cpu);field("pid",j->admission.pid);field("serial",j->serial);field("root",j->root);field("vector",j->vector);field("error",j->error);field("rip",j->rip);field("frame",j->frame);field("forbidden",j->forbidden);field("stack",j->stack);field("cookie",j->observed_cookie);field("cr2",j->cr2);field("cs",j->cs);field("ss",j->ss);field("flags",j->flags);field("pre-serial",j->pre_serial);field("pre-cpu",j->pre_cpu);field("pre-rip",j->interrupted.rip);field("pre-frame",j->interrupted.frame);field("pre-flags",j->interrupted.flags);field("pre-vector",j->interrupted.vector);field("ready-rip",j->ready_rip);field("ready-frame",j->ready_frame);field("ready-flags",j->ready_flags);field("ready-vector",j->ready_vector);field("fx-clean",j->fresh);field("fx-xmm0",su_read(j->fx.bytes+160,8));field("fx-xmm15",su_read(j->fx.bytes+400,8));field("fx-x87",su_read(j->fx.bytes+32,8));field("fx-mxcsr",su_read(j->fx.bytes+24,4));field("fx-pre",su_read(j->pre_fx.bytes+160,8));arch_putc('\n');
    }
    for(size_t i=0;i<work.count;i++){
        const struct su_job *old=&su_jobs[i],*j=&su_reused[i];
        if(!pm132_owner_matches(&su_root_pool,0x1500u+(uint32_t)i,j->leases,2)||j->vector!=14||j->observed_cookie!=j->cookie)fail("reused-root-result");
        arch_puts("STYLEOS SMP133 REUSE");field("id",i);field("old-pid",old->admission.pid);field("pid",j->admission.pid);field("cpu",j->cpu);field("serial",j->serial);field("root",j->root);field("stack",j->stack);field("old-root-gen",old->leases[0].generation);field("root-gen",j->leases[0].generation);field("old-stack-gen",old->leases[1].generation);field("stack-gen",j->leases[1].generation);field("cookie",j->observed_cookie);field("vector",j->vector);field("error",j->error);field("cr2",j->cr2);field("rip",j->rip);field("frame",j->frame);field("fx-clean",j->fresh);arch_putc('\n');
    }
    arch_puts("STYLEOS SMP133 USERS");field("count",work.count*2);field("free",st.free);field("pages",st.total);field("arrivals",atomic_load(&su_arrivals));field("preemptions",work.count);field("migrations",work.count>1?work.count:0);field("reused",work.count);field("audit-pages",roots.used);arch_putc('\n');
}
