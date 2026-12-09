/* Actual AP startup in the installed kernel. APs are explicitly parked until
 * the native scheduler, per-CPU TSS/IST, and I/O supervisor are connected.
 * No acceptance workload or separate diagnostic binary. */
#include "efi.h"
#include "cpu_inventory_132.h"
#include "physical_pool_132.h"
#include <styleos/native_ap_132.h>
#include <styleos/process_entry_847.h>
#include <styleos/ap_work_132.h>
#include <styleos/native_cpu_entry_132.h>
#include <styleos/acpi_madt_806.h>
#include <styleos/arch.h>
#include <stdatomic.h>
#define P UINT64_C(4096)
#define STACK_PAGES 8u
#define STRIDE ((STACK_PAGES+7u)*P) /* guard, stack, guard, GDT/TSS, three IST frames */
struct __attribute__((packed)) descriptor {uint16_t limit;uint64_t base;};
struct __attribute__((packed)) mailbox {
 uint32_t root,pm;uint16_t pm_cs,pad0;uint32_t lm;uint16_t lm_cs,pad1;uint32_t pad2;
 struct descriptor gdt;uint8_t pad3[6];struct descriptor idt;uint8_t pad4[6];
 uint64_t stack,entry,slot,safe_root;
};
struct __attribute__((packed)) gate {uint16_t lo,cs;uint8_t ist,type;uint16_t mid;uint32_t hi,zero;};
_Static_assert(offsetof(struct mailbox,gdt)==24&&offsetof(struct mailbox,idt)==40&&offsetof(struct mailbox,stack)==56&&offsetof(struct mailbox,slot)==72&&offsetof(struct mailbox,safe_root)==80,"AP mailbox ABI");
_Static_assert(sizeof(struct gate)==16,"AP IDT ABI");
extern const uint8_t s132_ap_blob[],s132_ap_blob_end[],s132_ap_pm[],s132_ap_lm[],s132_ap_gdt[],s132_ap_gdt_end[];
extern _Noreturn void s132_ap_halt(void);
static struct gate ap_idt[256];
static uint64_t low,stacks,stack_bytes,ticks_per_ms,boot_pat,apic_pa,active_root;
static size_t count,parked;
static bool staged;
static _Atomic uint64_t receipt;
/* The descriptor allocation already owns a page for each CPU's TSS.
 * The remaining supervisor-only bytes store its mailbox and entry record.
 * TSS occupies the first 104 bytes. No new fixed-sized global roster. */
#define AP_WORK_OFFSET 128u
#define AP_ENTRY_OFFSET 256u
_Static_assert(AP_WORK_OFFSET%_Alignof(struct ap132_work)==0&&AP_WORK_OFFSET+sizeof(struct ap132_work)<=AP_ENTRY_OFFSET,"AP mailbox layout");
_Static_assert(AP_ENTRY_OFFSET%_Alignof(struct s132_cpu_entry)==0&&AP_ENTRY_OFFSET+sizeof(struct s132_cpu_entry)<=P,"AP entry layout");
static uint32_t expected_id;
static uint64_t expected_lo,expected_hi;
static volatile uint32_t *lapic;
static uint64_t msr(uint32_t n){uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(n));return ((uint64_t)d<<32)|a;}
static uint32_t live_id(void){uint32_t a,b,c,d;__asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1),"2"(0));return b>>24;}
static uint64_t tsc(void){uint32_t a,d;__asm__ volatile("lfence; rdtsc":"=a"(a),"=d"(d)::"memory");return ((uint64_t)d<<32)|a;}
static uint64_t live_root(void){uint64_t r;__asm__ volatile("mov %%cr3,%0":"=r"(r));return r;}
static bool irq_off(void){uint64_t f;__asm__ volatile("pushfq; pop %0":"=r"(f));return !(f&0x200u);}
static void pause_cpu(void){__asm__ volatile("pause":::"memory");}
static uint64_t stack_lo(size_t lane){return stacks+(lane-1)*STRIDE+P;}
static uint64_t stack_hi(size_t lane){return stack_lo(lane)+STACK_PAGES*P;}
uint64_t s132_ap_descriptor(size_t lane){return lane&&lane<count?stack_hi(lane)+P:0;}
static struct ap132_work *work_for(size_t lane){uint64_t d=s132_ap_descriptor(lane);return d?(void *)(uintptr_t)(d+P+AP_WORK_OFFSET):0;}
uint64_t s132_ap_entry_address(size_t lane){uint64_t d=s132_ap_descriptor(lane);return d?d+P+AP_ENTRY_OFFSET:0;}
static bool work_idle(void){for(size_t i=1;i<count;i++)if(!ap132_idle(work_for(i)))return false;return true;}

static uint64_t ist_pa(size_t lane,unsigned i){return s132_ap_descriptor(lane)+(2u+i)*P;}
static bool delay(uint64_t us){if(!ticks_per_ms||us>UINT64_MAX/ticks_per_ms)return false;uint64_t start=tsc(),ticks=ticks_per_ms*us/1000;while(tsc()-start<ticks)pause_cpu();return true;}
static bool icr_ready(void){uint64_t start=tsc();while(lapic[0x300/4]&(1u<<12)){if(tsc()-start>=ticks_per_ms*1000)return false;pause_cpu();}return true;}
static bool ipi(uint32_t id,uint32_t cmd){if(id>=255||!icr_ready())return false;lapic[0x310/4]=id<<24;lapic[0x300/4]=cmd;return icr_ready();}
static void hex(uint64_t v){arch_puts("0x");for(int i=60;i>=0;i-=4)arch_putc("0123456789abcdef"[(v>>(unsigned)i)&15u]);}
static void field(const char *s,uint64_t v){arch_putc(' ');arch_puts(s);arch_putc('=');hex(v);}
uint64_t s132_ap_reserve(struct efi_boot_services *bs,const struct cpu132_info *v,const struct cpu132_summary *s){
 if(!bs||!bs->allocate_pages||!v||!s||count||s->enabled<2||s->enabled>s->present||s->enabled>SIZE_MAX/STRIDE||s->present>SIZE_MAX/sizeof *v||s->bsp_id!=live_id())return EFI_INVALID_PARAMETER;
 /* xAPIC hardware reserves destination 0xff for broadcast. Refuse rather
  * than silently dropping a processor; x2APIC is not yet a supported mode. */
 for(size_t i=0;i<s->present;i++)if((v[i].flags&2u)&&v[i].id>=255)return EFI_UNSUPPORTED;
 uint64_t apic=msr(0x1b);apic_pa=apic&UINT64_C(0x000ffffffffff000);boot_pat=msr(0x277);
 if((apic&0xd00)!=0x900||!apic_pa||(boot_pat&255u)!=6)return EFI_UNSUPPORTED;
 typedef EFI_STATUS (EFIAPI *alloc_fn)(uint32_t,uint32_t,UINTN,uint64_t *);
 typedef EFI_STATUS (EFIAPI *free_fn)(uint64_t,UINTN);
 typedef EFI_STATUS (EFIAPI *stall_fn)(UINTN);
 uint64_t lo=0x9ffff,sp=(UINT64_C(1)<<47)-1,bytes=(s->enabled-1)*STRIDE+P;
 EFI_STATUS rc=((alloc_fn)bs->allocate_pages)(1,EFI_LOADER_DATA,3,&lo);
 if(rc!=EFI_SUCCESS)return rc;
 if(!lo||lo%P||lo>0xa0000-3*P)return EFI_ABORTED;
 rc=((alloc_fn)bs->allocate_pages)(1,EFI_LOADER_DATA,bytes/P,&sp);
 if(rc!=EFI_SUCCESS){if(!bs->free_pages||((free_fn)bs->free_pages)(lo,3)!=EFI_SUCCESS)return EFI_ABORTED;return rc;}
 if(sp<0x100000||sp%P||bytes>(UINT64_C(1)<<47)-sp)return EFI_ABORTED;
 stall_fn stall=*(stall_fn *)((uint8_t *)bs+248);if(!stall)return EFI_UNSUPPORTED;
 uint64_t before=tsc();if(stall(10000)!=EFI_SUCCESS)return EFI_DEVICE_ERROR;
 uint64_t rate=(tsc()-before)/10;if(rate<1000||rate>UINT64_C(1000000000))return EFI_UNSUPPORTED;
 low=lo;stacks=sp;stack_bytes=bytes;ticks_per_ms=rate;count=s->enabled;return EFI_SUCCESS;
}
bool s132_ap_reserved(size_t n){return n>1&&n==count&&low&&stacks;}
size_t s132_ap_mapping_count(void){return count?2+5*(count-1):0;}
bool s132_ap_stage(struct pg_experiment *x,struct pg_mapping *out,size_t n){
 if(!count)return n==0;
 if(staged||!x||!out||n!=s132_ap_mapping_count()||s132_pool_cpu_count()!=count||
    arch_paging_attest_sipi_writable(x,(struct boot_range){low,low+3*P})!=PG_OK||
    arch_paging_attest_reserved_writable(x,(struct boot_range){stacks,stacks+stack_bytes})!=PG_OK)return false;
 uintptr_t a=(uintptr_t)s132_ap_blob,b=(uintptr_t)s132_ap_blob_end,pm=(uintptr_t)s132_ap_pm,lm=(uintptr_t)s132_ap_lm,g=(uintptr_t)s132_ap_gdt,ge=(uintptr_t)s132_ap_gdt_end;
 if(b<=a||b-a>P||pm<a||pm>=b||lm<a||lm>=b||g<a||ge<=g||ge>b)return false;
 volatile uint8_t *dst=(void *)(uintptr_t)low;for(size_t i=0;i<3*P;i++)dst[i]=0;for(size_t i=0;i<b-a;i++)dst[i]=s132_ap_blob[i];
 volatile uint8_t *stack=(void *)(uintptr_t)stacks;for(uint64_t i=0;i<stack_bytes;i++)stack[i]=0;
 struct mailbox *m=(void *)(uintptr_t)(low+P);
 m->root=(uint32_t)(low+2*P);m->pm=(uint32_t)(low+pm-a);m->pm_cs=8;m->lm=(uint32_t)(low+lm-a);m->lm_cs=24;
 m->gdt=(struct descriptor){(uint16_t)(ge-g-1),low+g-a};m->idt=(struct descriptor){sizeof ap_idt-1,(uintptr_t)ap_idt};
 uint64_t handler=(uintptr_t)s132_ap_halt;for(size_t i=0;i<256;i++)ap_idt[i]=(struct gate){(uint16_t)handler,24,0,0x8e,(uint16_t)(handler>>16),(uint32_t)(handler>>32),0};
 out[0]=(struct pg_mapping){low,low,P,PG_EXEC};out[1]=(struct pg_mapping){low+P,low+P,2*P,PG_WRITE};
 for(size_t i=1;i<count;i++){
  const size_t j=2+5*(i-1);uint64_t base=s132_ist_base(i),desc=s132_ap_descriptor(i);
  if(!base||!desc)return false;
  atomic_init(&work_for(i)->state,AP132_IDLE);
  out[j]=(struct pg_mapping){stack_lo(i),stack_lo(i),STACK_PAGES*P,PG_WRITE};
  out[j+1]=(struct pg_mapping){desc,desc,2*P,PG_WRITE};
  for(unsigned k=0;k<3;k++)out[j+2+k]=(struct pg_mapping){base+3*k*P,ist_pa(i,k),P,PG_WRITE};
 }
 staged=true;return true;
}
static _Noreturn void ap_entry(uint64_t lane){
 uint64_t rsp;uint16_t cs;__asm__ volatile("mov %%rsp,%0;mov %%cs,%1":"=r"(rsp),"=r"(cs));
 if(atomic_load_explicit(&receipt,memory_order_acquire)||!lane||lane>=count||live_id()!=expected_id||rsp<expected_lo||rsp>=expected_hi||live_root()!=active_root||!irq_off()||cs!=24||msr(0x277)!=boot_pat||(msr(0x1b)&UINT64_C(0x000ffffffffffc00))!=(apic_pa|0x800u))s132_ap_halt();
 /* No AP interrupts, device I/O, scheduler or syscall service until the
  * per-CPU interrupt path is connected. Mask the complete local LVT bank. */
 volatile uint32_t *local=(void *)(uintptr_t)apic_pa;
 unsigned max=(local[0x30/4]>>16)&255u;if(max<5||max>6||local[0x20/4]>>24!=expected_id)s132_ap_halt();
 local[0x320/4]|=1u<<16;local[0x380/4]=0;
 for(unsigned reg=0x330;reg<=0x370;reg+=16)local[reg/4]|=1u<<16;
 if(max>=6)local[0x2f0/4]|=1u<<16;
 local[0x80/4]=0;local[0xf0/4]=(local[0xf0/4]&~255u)|0x1ffu;
 for(unsigned reg=0x320;reg<=0x370;reg+=16)if(!(local[reg/4]&(1u<<16)))s132_ap_halt();
 if(max>=6&&!(local[0x2f0/4]&(1u<<16)))s132_ap_halt();
 atomic_store_explicit(&receipt,lane,memory_order_release);
 struct ap132_work *m=work_for(lane);
 if(!m)s132_ap_halt();
 for(;;){
  while(atomic_load_explicit(&m->state,memory_order_acquire)!=AP132_READY)pause_cpu();
  uint32_t cpu;struct ap132_work_ticket t={0};
  if(!s132_pool_cpu_id(lane,&cpu)||cpu!=live_id()||live_root()!=active_root||!irq_off()||
     !ap132_claim(m,lane,active_root,&t))s132_ap_halt();
  m->work(lane,m->arg);
  if(live_root()!=active_root||!irq_off()||!ap132_complete(m,t))s132_ap_halt();
 }


}
static bool mapped(const struct pg_plan *p,uint64_t a,unsigned flags){struct pg_lookup v;return pg_lookup_sized(p,a,&v)==PG_OK&&v.pa==a&&v.flags==flags;}
bool s132_ap_start(const struct pg_plan *p,uint64_t root){
 if(!p||root!=p->tables_pa||live_root()!=root||!irq_off()||parked)return false;
 if(!count){
  uint32_t id;
  if(s132_pool_cpu_count()!=1||!s132_pool_cpu_id(0,&id)||id!=live_id())return false;
  active_root=root;parked=1;return true;
 }
 struct acpi806_topology t={0};uint32_t id;
 if(!staged||!acpi806_copy_capture(&t)||t.enabled_lapics!=count||t.lapic_physical!=apic_pa||s132_pool_cpu_count()!=count||
    !s132_pool_cpu_id(0,&id)||id!=live_id()||msr(0x277)!=boot_pat||!mapped(p,low,PG_EXEC)||!mapped(p,low+P,PG_WRITE)||!mapped(p,low+2*P,PG_WRITE))return false;
 for(size_t i=1;i<count;i++){
  struct pg_lookup hole;if(pg_lookup_sized(p,stack_lo(i)-P,&hole)==PG_OK||pg_lookup_sized(p,stack_hi(i),&hole)==PG_OK)return false;
  for(uint64_t a=stack_lo(i);a<stack_hi(i);a+=P)if(!mapped(p,a,PG_WRITE))return false;
  uint64_t desc=s132_ap_descriptor(i),base=s132_ist_base(i);
  if(!base||!mapped(p,desc,PG_WRITE)||!mapped(p,desc+P,PG_WRITE)||!ap132_idle(work_for(i)))return false;
  for(unsigned k=0;k<3;k++){
   uint64_t va=base+3*k*P;struct pg_lookup v;
   if(pg_lookup_sized(p,va,&v)!=PG_OK||v.pa!=ist_pa(i,k)||v.flags!=PG_WRITE||
      pg_lookup_sized(p,va-P,&hole)==PG_OK||pg_lookup_sized(p,va+P,&hole)==PG_OK||
      pg_lookup_sized(p,ist_pa(i,k),&hole)==PG_OK)return false;
  }
 }
 /* Only the top-level page must be below 4 GiB during protected-mode
  * startup. Copy the already audited PML4, then enter the full real CR3. */
 uint64_t *clone=(void *)(uintptr_t)(low+2*P);for(size_t i=0;i<512;i++)clone[i]=p->tables[0][i];
 struct mailbox *m=(void *)(uintptr_t)(low+P);m->entry=(uintptr_t)ap_entry;m->safe_root=root;
 active_root=root;lapic=(void *)(uintptr_t)apic_pa;parked=1;
 for(size_t i=1;i<count;i++){
  if(!s132_pool_cpu_id(i,&id)||id>=255)return false;
  expected_id=id;expected_lo=stack_lo(i);expected_hi=stack_hi(i);m->stack=expected_hi;m->slot=i;
  atomic_store_explicit(&receipt,0,memory_order_release);__asm__ volatile("mfence":::"memory");
  if(!ipi(id,0xc500)||!delay(10000)||!ipi(id,0x8500)||!delay(200)||!ipi(id,0x600|(uint32_t)(low/P))||!delay(200))return false;
  if(!atomic_load_explicit(&receipt,memory_order_acquire)&&!ipi(id,0x600|(uint32_t)(low/P)))return false;
  uint64_t start=tsc();while(atomic_load_explicit(&receipt,memory_order_acquire)!=i){if(tsc()-start>=ticks_per_ms*5000)return false;pause_cpu();}
  ++parked;arch_puts("STYLEOS PM132 AP PARKED");field("lane",i);field("id",id);field("root",root);arch_putc('\n');
 }
 arch_puts("STYLEOS PM132 AP STARTED");field("count",parked);arch_puts(" dispatch=disabled\n");return true;
}
bool s132_ap_parked(size_t n){return n>0&&parked==n&&(!count?n==1:count==n&&staged);}
static bool bsp_owner(void){
 size_t n=s132_pool_cpu_count();uint32_t bsp;
 return s132_ap_parked(n)&&s132_pool_cpu_id(0,&bsp)&&
  s132_ap_exclusive_evidence(n,parked,bsp,live_id(),live_root(),active_root,irq_off());
}
bool s132_ap_wave_idle(void){return bsp_owner()&&work_idle();}
bool s132_ap_bsp_exclusive(void){return s132_ap_wave_idle();}
bool s132_ap_submit(size_t lane,void (*work)(size_t,void *),void *arg,struct ap132_work_ticket *t){
 return bsp_owner()&&lane&&lane<count&&ap132_publish(work_for(lane),lane,active_root,work,arg,t);
}
bool s132_ap_join(struct ap132_work_ticket t){
 if(!bsp_owner()||!t.lane||t.lane>=count||t.root!=active_root||!t.serial)return false;
 struct ap132_work *m=work_for(t.lane);
 if(m->serial!=t.serial||m->lane!=t.lane||ap132_idle(m))return false;
 uint64_t start=tsc();while(!ap132_collect(m,t)){
  if(tsc()-start>=ticks_per_ms*10000){arch_puts("STYLEOS PM132 AP FAIL slice-timeout\n");arch_halt();}
  pause_cpu();
 }
 return true;
}
bool s132_ap_wait_ready(const _Atomic unsigned *ready,unsigned n){
 if(!bsp_owner()||!ready||n>=count)return false;
 uint64_t start=tsc();
 while(atomic_load_explicit(ready,memory_order_acquire)!=n){
  if(tsc()-start>=ticks_per_ms*10000)return false;
  pause_cpu();
 }
 return true;
}
bool s132_ap_run(size_t lane,void (*work)(size_t,void *),void *arg){
 struct ap132_work_ticket t={0};
 return s132_ap_bsp_exclusive()&&s132_ap_submit(lane,work,arg,&t)&&s132_ap_join(t)&&s132_ap_bsp_exclusive();
}
