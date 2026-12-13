/* Authenticated native execution core, no test workload dependency unless
 * the explicitly selected CI observer flag is present. */
#include "native_executor_865.h"
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#include "physical_pool_132.h"
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/native_cpu_entry_132.h>
#include <styleos/native_ap_132.h>
#include <styleos/user_copy_772.h>
#include <styleos/native_threads_132.h>
#endif
#endif
#if defined(STYLEOS_OWNED_SHELL_865) && !defined(STYLEOS_NATIVE_PINNED_CATALOG)
bool s865_sample_wait_allowed(uint32_t,uint64_t,uint64_t);
#endif
#include <styleos/fx_guest_849.h>
#include <styleos/arch.h>
#ifdef STYLEOS_OWNED_SHELL_865
#include "native_deep_drop.h"
#include <styleos/acpi_madt_806.h>
#include <styleos/user_preempt_848.h>
#include <styleos/user_session_runtime.h>
#include <styleos/native_window_channel.h>
#include <styleos/native_runtime_865.h>
#include <styleos/native_file_abi.h>
/* Safe-root, interrupts-off serialized syscall staging. */
static uint8_t native_text_stage124[NWC_TEXT_WIRE_MAX];
#ifdef STYLEOS_LIVE_VOLUME_39
bool s131_explorer_poll_input(uint32_t,uint64_t,uint64_t);
#ifdef STYLEOS_CLEAN_INSTALLED_130
bool s133_space_poll_input(uint32_t,uint64_t,uint64_t);
#endif
#endif
#endif
#define V 0x50u
#define BIT 0x10000u
#define COUNT 5000000u
_Alignas(16) struct gate848 idt848[256];
struct dpr_service *runtime860;
struct rt862_bank bank862;
struct s847_raw pending860;
uint64_t cr2862,frame860,lapic848;
bool receipt860,active848,armed848;
/* One image-resident receipt for the active CPU, not one for every process.
 * Only this bounded bridge crosses CR3; authoritative tables stay supervisor-only.
 * The executor is single CPU, serialized with IF=0 at each safe-root boundary. */
static struct rt862_selection trap_ticket;
static struct s846_extent trap_extent;
static uint16_t trap_cs,trap_ss;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
extern volatile uint64_t s849_live;
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* BSP uses the same CPU-local entry record that future APs will own.
 * The remaining supervisor path is still deliberately single-CPU. */
static struct s132_cpu_entry bsp_entry132;
/* Only one slice is outstanding in this transitional dispatcher. The BSP
 * owns all brokers and registry changes; a delegated AP owns hardware trap
 * capture until the release/acquire completion. */
static size_t trap_lane132;
extern void s132_ap_install_gdt(const struct desc848 *,uint64_t,uint64_t,uint64_t);
extern struct s849_image s849_user_capture,s849_user_restore;
#endif
static struct rt858_live live848(void){return rt864_arch_capture();}
static uint64_t root848(void){uint64_t v;__asm__ volatile("mov %%cr3,%0":"=r"(v));return v;}
static uint64_t flags848(void){uint64_t v;__asm__ volatile("pushfq;popq %0":"=r"(v));return v;}
static uint32_t rd848(unsigned off){return *(volatile uint32_t *)(uintptr_t)(lapic848+off);}
static uint32_t pending848(unsigned base){uint32_t v=0;for(unsigned i=0;i<8;i++)v|=rd848(base+16*i);return v;}
static void wr848(unsigned off,uint32_t n){*(volatile uint32_t *)(uintptr_t)(lapic848+off)=n;}
static void fld848(const char *k,uint64_t v){arch_putc(' ');arch_puts(k);arch_putc('=');arch_puts("0x");for(int i=60;i>=0;i-=4)arch_putc("0123456789abcdef"[(v>>(unsigned)i)&15]);}
static _Noreturn void fail848(const char *s){__asm__ volatile("cli");arch_puts("STYLEOS S848 FAIL ");arch_puts(s);arch_putc('\n');
#if !defined(STYLEOS_DESKTOP_OWNED_ROOT_PREVIEW) && !defined(STYLEOS_PROVISIONED_STORAGE_864)
 __asm__ volatile("outl %0,%1"::"a"(0x27u),"Nd"((uint16_t)0xf4));
#endif
 arch_halt();}
static void gate848(unsigned i,void(*p)(void),uint16_t cs,uint8_t ist,uint8_t type){uint64_t v=(uintptr_t)p;idt848[i]=(struct gate848){(uint16_t)v,cs,ist,type,(uint16_t)(v>>16),(uint32_t)(v>>32),0};}

extern void s865_drain_wait(void),s865_drain_entry(void),s865_drain_cli(void);
volatile uint64_t s865_drain_root,s865_drain_lapic,s865_drain_seen;
static bool timer_only865(unsigned base){
 for(unsigned i=0;i<8;i++)if(rd848(base+16*i)&~(i==2?BIT:0u))return false;
 return true;
}
/* A real pending timer IRQ must be delivered and acknowledged, never
 * discarded via a synthetic EOI. Only the owned safe root can drain it. */
static bool drain865(uint64_t safe,uint16_t cs,unsigned id){
 if(root848()!=safe||(flags848()&0x200)||armed848||!receipt860||
    rd848(0x320)!=(BIT|V)||rd848(0x390)||rd848(0x380)||
    pending848(0x100)||!timer_only865(0x200)||rd848(0x80)||
    s865_drain_root||s865_drain_lapic||s865_drain_seen)return false;
 if(!rd848(0x220))return true;
 struct gate848 saved=idt848[V];
 s865_drain_root=safe;s865_drain_lapic=lapic848;
 gate848(V,s865_drain_entry,cs,0,0x8e);
 __asm__ volatile("":::"memory");
 for(unsigned attempt=0;attempt<256&&!s865_drain_seen;attempt++)s865_drain_wait();
 __asm__ volatile("":::"memory");
 idt848[V]=saved;
 bool ok=s865_drain_seen==1&&root848()==safe&&!(flags848()&0x200)&&
    !pending848(0x100)&&!pending848(0x200)&&!rd848(0x390)&&!rd848(0x380)&&rd848(0x320)==(BIT|V);
 s865_drain_root=0;s865_drain_lapic=0;s865_drain_seen=0;
 if(ok){arch_puts("STYLEOS S865 TIMER-DRAIN");fld848("id",id);fld848("safe",safe);fld848("pc",(uintptr_t)s865_drain_cli);fld848("vector",V);arch_putc('\n');}
 return ok;
}

bool s848_active(void){return active848;}
static unsigned capture865(struct s847_raw *f,uint64_t va,uint64_t cr2,uint64_t root,bool safe_bridge){
 unsigned id=trap_ticket.slot;
 if(!active848||!trap_ticket.dispatch||!trap_ticket.pid||!trap_ticket.handle||
    root848()!=(safe_bridge?trap_ticket.safe_root:root)||root!=trap_ticket.child_root||root==trap_ticket.safe_root||
    receipt860||(flags848()&0x200))fail848("862-origin");
 /* Validate actual non-IRQ frame before retiring our timer. The
  * classifier's armed argument describes the post-retirement contract.
  * Never discard a pending or in-service IRQ to manufacture a syscall. */
 enum rt865_frame_kind kind=
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 s132_classify_cpu_frame(f,va,f->vector==14?cr2:0,
    root,trap_ticket.safe_root,trap_cs,trap_ss,f->vector==V&&armed848,trap_extent,trap_lane132);
#else
 s875_classify_native_frame(f,va,f->vector==14?cr2:0,
    root,trap_ticket.safe_root,trap_cs,trap_ss,f->vector==V&&armed848,trap_extent);
#endif
 if(kind==RT865_INVALID)fail848("865-frame-contract");
 if(f->vector!=V){
  if(!armed848||rd848(0x320)!=V||rd848(0x380)!=COUNT||
     pending848(0x100)||!timer_only865(0x200))fail848("865-timer-cancel-origin");
  /* Explicit CI injection: let a real timer expire during the first
   * returning trap. Never needed by the retirement algorithm itself. */
#ifdef STYLEOS_NATIVE_EXECUTOR_OBSERVERS
  if(s865_test_force_timer((unsigned)id,f->vector,f->gpr[0])){
   unsigned spins=0;
   while(!(rd848(0x220)&BIT)&&spins++<10000000u)__asm__ volatile("pause");
   if(!(rd848(0x220)&BIT)||rd848(0x390)||!timer_only865(0x200))fail848("865-race-test-not-observed");
  }
#endif
  uint32_t remaining=rd848(0x390);
  if(remaining>COUNT)fail848("865-timer-cancel-count");
  wr848(0x320,BIT|V);wr848(0x380,0);
  uint32_t after=rd848(0x390),initial=rd848(0x380),lvt=rd848(0x320);
  uint32_t isr=pending848(0x100),irr=pending848(0x200);
  if(after||initial||lvt!=(BIT|V)||isr||!timer_only865(0x200))fail848("865-timer-cancel-pending");
  armed848=false;
  arch_puts("STYLEOS S865 TIMER-CANCEL");fld848("id",(unsigned)id);fld848("root",root);
  fld848("vector",f->vector);fld848("remaining",remaining);fld848("initial",initial);
  fld848("current",after);fld848("lvt",lvt);fld848("isr",isr);fld848("irr",irr);arch_putc('\n');
 }
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 /* Assembly owns the actual FXSAVE/FXRSTOR before calling this handler.
  * The saved per-process context is committed only on safe CR3. */
 if(s849_live!=2)fail848("fx-capture");
#else
 if(!s849_guest_suspend(id,root,kind==RT865_TERMINAL||kind==RT865_USER_FAULT))fail848("fx-suspend");
#endif
 uint32_t isr=0;
 if(f->vector==V){
  isr=rd848(0x120);
  if(!armed848||rd848(0x390)||rd848(0x320)!=V||!(isr&BIT))
    fail848("865-irq-origin");
  /* A completed one-shot has zero current count but retains its initial
   * count register. Retire that configuration before EOI and safe return. */
  wr848(0x320,BIT|V);wr848(0x380,0);wr848(0xb0,0);
  if(rd848(0x380)||rd848(0x390)||pending848(0x100)||pending848(0x200)||rd848(0x320)!=(BIT|V))
    fail848("eoi-mask");
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
  arch_puts("STYLEOS NATIVE IRQ-RETIRE");fld848("slot",(unsigned)id);fld848("root",root);
  fld848("initial",rd848(0x380));fld848("current",rd848(0x390));fld848("lvt",rd848(0x320));
  fld848("isr",pending848(0x100));fld848("irr",pending848(0x200));arch_putc('\n');
#endif
  armed848=false;
 }else if(armed848||rd848(0x390)||rd848(0x320)!=(BIT|V)||
          pending848(0x100)||!timer_only865(0x200))fail848("865-nonirq-timer");
 /* Only authenticated receipt is consumed by the scheduler on safe root.
  * No expected instruction PC, GPR signature or per-task tick budget. */
 pending860=*f;frame860=va;
 cr2862=f->vector==14?cr2:0;receipt860=true;

#ifdef STYLEOS_NATIVE_EXECUTOR_OBSERVERS
 s865_test_observe_trap((unsigned)id,kind,f,root,isr);
#endif
 return 0;
}
unsigned s848_dispatch_raw(struct s847_raw *f,uint64_t cr2,uint64_t root){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* Installed IDT routes every native user trap to the CPU-local bridge. */
 (void)f;(void)cr2;(void)root;fail848("132-legacy-trap");
#else
 return capture865(f,(uintptr_t)f,cr2,root,false);
#endif
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static uint64_t entry_msr132(uint32_t n){uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(n));return ((uint64_t)d<<32)|a;}
static void entry_write_msr132(uint32_t n,uint64_t v){__asm__ volatile("wrmsr"::"c"(n),"a"((uint32_t)v),"d"((uint32_t)(v>>32)):"memory");}
static void cpu_run132(const struct up_context *ctx,uint64_t child,uint64_t safe){
 struct s132_cpu_entry *e=trap_lane132?(void *)(uintptr_t)s132_ap_entry_address(trap_lane132):&bsp_entry132;
 if(!e)fail848("132-cpu-entry-address");
 if(e->self||e->saved_sp||e->receipt||s849_live!=1||root848()!=safe||(flags848()&0x200))fail848("132-cpu-entry-busy");
 *e=(struct s132_cpu_entry){.self=(uintptr_t)e,.safe_root=safe,.child_root=child,
  .ist_base=s132_ist_base(trap_lane132),.context=*ctx,.user_fp=s849_user_restore};
 const uint64_t old_gs=entry_msr132(0xc0000101u),old_kernel_gs=entry_msr132(0xc0000102u);
 entry_write_msr132(0xc0000101u,(uintptr_t)e);entry_write_msr132(0xc0000102u,0);
 s132_cpu_enter(e);
 if(entry_msr132(0xc0000101u)!=(uintptr_t)e||root848()!=safe||(flags848()&0x200)||
    e->self!=(uintptr_t)e||e->safe_root!=safe||e->child_root!=child||e->saved_sp||e->receipt!=1||
    e->observed_root!=child||e->ist_base!=s132_ist_base(trap_lane132))fail848("132-cpu-entry-receipt");
 entry_write_msr132(0xc0000101u,old_gs);entry_write_msr132(0xc0000102u,old_kernel_gs);
 if(entry_msr132(0xc0000101u)!=old_gs||entry_msr132(0xc0000102u)!=old_kernel_gs)fail848("132-cpu-entry-gs-restore");
 s849_user_capture=e->user_fp;s849_live=2;
 if(capture865(&e->frame,e->frame_va,e->cr2,e->observed_root,true))fail848("132-cpu-entry-capture");
 if(trap_ticket.dispatch==1)arch_puts("STYLEOS PM132 CPU-LOCAL ENTRY SAFE RETURN\n");
 volatile uint8_t *wipe=(void *)e;for(size_t i=0;i<sizeof *e;i++)wipe[i]=0;
}
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
struct ap_slice132 {const struct up_context *ctx;const struct desc848 *g,*d;
 uint64_t child,safe,cr0,cr4;uint16_t cs,ss,tr;};
static void put_ap64(uint8_t *p,uint64_t v){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(v>>(8*i));}
static void prepare_ap132(size_t lane,const struct ap_slice132 *s){
 const uint64_t desc=s132_ap_descriptor(lane),ist=s132_ist_base(lane);
 if(!desc||!ist||root848()!=s->safe||(flags848()&0x200)||
    s->g->limit>=4096||!s->tr||(s->tr&7)||s->tr+16u>s->g->limit+1u||
    (s->cr4&UINT64_C(0x30080)))fail848("132-ap-slice-origin");
 uint8_t *gdt=(void *)(uintptr_t)desc,*tss=gdt+4096;uint16_t tr=0;
 __asm__ volatile("str %0":"=rm"(tr));
 struct desc848 gd={s->g->limit,desc};
 if(!tr){
  const uint8_t *source=(void *)(uintptr_t)s->g->base;
  for(unsigned i=0;i<=s->g->limit;i++)gdt[i]=source[i];
  uint64_t t=(uintptr_t)tss;
  put_ap64(gdt+s->tr,103u|((t&0xffffffu)<<16)|(UINT64_C(0x89)<<40)|((t>>24&255u)<<56));
  put_ap64(gdt+s->tr+8,t>>32);
  uint64_t sp;__asm__ volatile("mov %%rsp,%0":"=r"(sp));
  put_ap64(tss+4,sp&~UINT64_C(15));
  for(unsigned i=0;i<3;i++)put_ap64(tss+36+8*i,ist+3*i*4096u+4096u-16u);
  tss[102]=104;tss[103]=0;
  __asm__ volatile("mov %0,%%cr0;mov %1,%%cr4"::"r"(s->cr0),"r"(s->cr4):"memory");
  s132_ap_install_gdt(&gd,s->cs,s->ss,s->tr);
  __asm__ volatile("lidt %0"::"m"(*s->d):"memory");
  wr848(0x320,BIT|V);wr848(0x380,0);wr848(0x3e0,3);
 }
 struct rt858_live live=live848();
 if(live.gdt!=desc||live.gdt_limit!=gd.limit||live.idt!=s->d->base||live.idt_limit!=s->d->limit||
    live.tr!=s->tr||live.cs!=s->cs||live.cr0!=s->cr0||live.cr4!=s->cr4||gdt[s->tr+5]!=0x8b||
    rd848(0x320)!=(BIT|V)||rd848(0x3e0)!=3||rd848(0x380)||rd848(0x390)||pending848(0x100)||pending848(0x200))
  fail848("132-ap-slice-descriptors");
}
static void run_ap_slice132(size_t lane,void *opaque){
 const struct ap_slice132 *s=opaque;if(lane!=trap_lane132)fail848("132-ap-slice-lane");
 prepare_ap132(lane,s);
 armed848=true;wr848(0x320,V);wr848(0x380,COUNT);
 cpu_run132(s->ctx,s->child,s->safe);
 if(armed848||!receipt860||root848()!=s->safe||rd848(0x390)||rd848(0x320)!=(BIT|V)||pending848(0x100)||!timer_only865(0x200))fail848("132-ap-slice-return");
 if(pending860.vector!=V){if(!drain865(s->safe,s->cs,trap_ticket.slot))fail848("132-ap-timer-drain");}
 else if(pending848(0x200))fail848("132-ap-irq-duplicate");
}
#endif
/* Hardware transitions use the admitted dynamic context bank in the
 * installed profile. Historical S844 launch entry points remain bounded. */
static bool admitted_slot865(unsigned id){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 return id<rt862_capacity(&bank862);
#else
 return id<S846_ROOT_COUNT;
#endif
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static struct th132_bank threads132;
/* A joined sibling wave commits each broker against its exact context.
 * Rotation/whole-process wait is deferred until the final sibling commits. */
static bool thread_batch132;
static struct th132_owner thread_owner132(const struct rt862_selection *t){return (struct th132_owner){t->pid,t->child_root,t->handle};}
static bool thread_call132(const struct rt862_selection *t){
 const uint64_t op=pending860.gpr[0];
 if(op!=TH132_CREATE&&op!=TH132_CREATE_STACK&&op!=TH132_EXIT&&op!=TH132_JOIN)return false;
 struct rt862_bank_slot *slot=&rt862_records(&bank862)[t->slot];
 S865_PROCESS_READ(p,runtime860->dispatcher.registry,t->pid);
 if(!p||p->state!=PR_READY||p->scheduler_handle!=t->handle||p->page_root!=t->child_root||slot->pid!=t->pid||slot->handle!=t->handle||slot->root!=t->child_root||runtime860->dispatcher.current!=-1||!s132_ap_bsp_exclusive())fail848("132-thread-owner");
 enum th132_status status=TH132_INVALID;uint64_t value=0;
 struct th132_owner o=thread_owner132(t);
 if(op==TH132_CREATE){
  struct th132_request q={0};
  if(!pending860.gpr[1]&&pending860.gpr[3]==sizeof q&&s865_native_copy_data(t->slot,t->pid,t->handle,t->child_root,pending860.gpr[2],&q,sizeof q))
   status=th132_create(&threads132,o,rt862_extent(&bank862,t->slot),&slot->context,&q,s132_fx_wave_mask(),&value);
 }else if(op==TH132_CREATE_STACK){
  struct s846_extent e=rt862_extent(&bank862,t->slot);
  uint64_t bytes=pending860.gpr[3],entry=pending860.gpr[1],base=0;
  if(bytes&&bytes<=(uint64_t)(UINT32_MAX-e.code-e.data)*S846_PAGE&&entry>=s846_code(e)&&entry<s846_code(e)+e.code*S846_PAGE){
   bytes=(bytes+S846_PAGE-1)&~(S846_PAGE-1);
   unsigned rc=s865_vm_call(t,S865_VM_ALLOC,bytes,0,0,&base);
   if(rc==0){
    struct th132_record *main=th132_find(&threads132,o,0);
    struct th132_request q={entry,pending860.gpr[2],base,base+bytes,main?main->low:s846_stack(e)};
    status=th132_create_managed(&threads132,o,e,&slot->context,&q,s132_fx_wave_mask(),&value);
    if(status!=TH132_OK){uint64_t ignored=0;if(s865_vm_call(t,S865_VM_RELEASE,base,0,0,&ignored)!=0)fail848("137-thread-stack-rollback");}
   }else if(rc==2)status=TH132_NO_MEMORY;
  }
 }else if(!pending860.gpr[2]&&!pending860.gpr[3]){
  if(op==TH132_EXIT)status=th132_exit(&threads132,o,pending860.gpr[1]);
  else status=th132_join(&threads132,o,pending860.gpr[1],&value);
 }
 slot->context.gpr[0]=status;slot->context.gpr[3]=value;
 return true;
}
static bool thread_park132(const struct rt862_selection *t,enum rt865_wait_kind kind,uint64_t token){
 struct th132_owner o=thread_owner132(t);
 if(!th132_active(&threads132,o))return false;
 if(!th132_park(&threads132,o,kind,token))fail848("132-thread-park");
 return true;
}
static void thread_apply_extent132(const struct rt862_selection *t){
 struct rt862_bank_slot *s=&rt862_records(&bank862)[t->slot];
 const struct th132_record *r=th132_active(&threads132,thread_owner132(t));
 s->exec_stack_base=0;s->exec_stack_pages=0;
 if(r&&r->managed){
  struct s846_extent e=th132_extent(r,rt862_extent(&bank862,t->slot));
  if(!s846_extent_valid(e)||s->context.sp<=s846_stack(e)||s->context.sp>s846_stack(e)+e.stack*S846_PAGE)fail848("137-thread-stack-context");
  s->exec_stack_base=s846_stack(e);s->exec_stack_pages=e.stack;
 }
}
static void thread_collect132(const struct rt862_selection *t){
 struct th132_owner o=thread_owner132(t);
 for(unsigned i=0;i<threads132.records.capacity;i++){
  struct th132_record *r=&th132_rows(&threads132)[i];
  if(!th132_same(r->owner,o)||!r->managed||r->stack_freed||!r->done||r->active)continue;
  uint64_t ignored=0;if(s865_vm_call(t,S865_VM_RELEASE,r->low,0,0,&ignored)!=0)fail848("137-thread-stack-release");
  r->stack_freed=true;
 }
}
static enum pr_state thread_turn132(const struct rt862_selection *t){
 struct th132_owner o=thread_owner132(t);
 if(!th132_active(&threads132,o))return PR_READY;
 if(!s132_ap_bsp_exclusive()||!s132_fx_thread_rotate(&threads132,o,t->slot,&rt862_records(&bank862)[t->slot].context))fail848("132-thread-rotate");
 const struct th132_record *r=th132_active(&threads132,o);
 if(!r||r->done)fail848("132-thread-carrier");
 thread_apply_extent132(t);thread_collect132(t);
 if(!r->wait.kind)return PR_READY;
 /* No runnable thread remains. The ordinary process wait carries the
  * active context's receipt, while all other receipts remain in the bank. */
 if(th132_ready(&threads132,o)||rt865_bank_wait_event(&bank862,runtime860,t->safe_root,t->slot,t->pid,t->handle,t->child_root,r->wait.kind,r->wait.token,true)!=PS_OK)fail848("132-thread-process-park");
 return PR_WAITING;
}
#endif
static enum pr_state commit_brokers865(const struct rt862_selection *ticket,enum rt865_frame_kind kind,enum pr_state state){
 const unsigned id=ticket->slot;const uint64_t safe=ticket->safe_root;
 (void)id;(void)safe;(void)kind;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(kind==RT865_SYSCALL&&(pending860.gpr[0]==S865_VM_ALLOC||pending860.gpr[0]==S865_VM_RELEASE||pending860.gpr[0]==S865_VM_PROTECT||pending860.gpr[0]==S865_VM_RESERVE||pending860.gpr[0]==S865_VM_COMMIT)){
  uint64_t value=0,op=pending860.gpr[0];
  unsigned status=(op==S865_VM_RELEASE||op==S865_VM_PROTECT||op==S865_VM_COMMIT)&&th132_stack_owned(&threads132,thread_owner132(ticket),pending860.gpr[1])?1:
   s865_vm_call(ticket,op,pending860.gpr[1],pending860.gpr[2],pending860.gpr[3],&value);
  struct up_context *ctx=&rt862_records(&bank862)[id].context;
  ctx->gpr[0]=status;ctx->gpr[3]=value;return thread_batch132?state:thread_turn132(ticket);
 }
 if(kind==RT865_SYSCALL&&thread_call132(ticket))return thread_batch132?state:thread_turn132(ticket);
#endif
#ifdef STYLEOS_OWNED_SHELL_865
 /* Only after actual CPL3 trap, safe-root return, scheduler commit and
  * full mapping audit. Never accept caller-supplied PID/root/generation. */
 if(kind==RT865_SYSCALL && (pending860.gpr[0]==S865_CALL_SHELL_REDRAW||
     pending860.gpr[0]==S865_CALL_SHELL_EVENT||pending860.gpr[0]==S865_CALL_SHELL_DECIDE)){
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||
     caller->page_root!=ticket->child_root||slot->pid!=ticket->pid||
     slot->handle!=ticket->handle||slot->root!=ticket->child_root||
     runtime860->dispatcher.current!=-1||root848()!=safe||(flags848()&0x200))
   fail848("865-shell-controller-owner");
  uint64_t reply=0,op=pending860.gpr[0];
  if(op==S865_CALL_SHELL_DECIDE){
   if(!pending860.gpr[3])reply=s865_shell_controller_decide(ticket->pid,ticket->handle,
    ticket->child_root,pending860.gpr[1],pending860.gpr[2]);
  }else if(!pending860.gpr[1]&&!pending860.gpr[2]&&!pending860.gpr[3]){
   if(op==S865_CALL_SHELL_EVENT)reply=s865_shell_controller_event(ticket->pid,ticket->handle,ticket->child_root);
   else reply=s865_shell_controller_request(ticket->pid,ticket->handle,ticket->child_root);
  }
  slot->context.gpr[0]=reply;
  arch_puts("STYLEOS NATIVE SHELL-CALL");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
  fld848("root",ticket->child_root);fld848("op",op);fld848("reply",reply);arch_putc('\n');
 }
 const uint64_t operation=pending860.gpr[0];
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(kind==RT865_SYSCALL&&operation>=0x176u&&operation<=0x179u){
  extern uint64_t s133_capsule_wire_call(unsigned,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t *);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||caller->page_root!=ticket->child_root||
     slot->pid!=ticket->pid||slot->handle!=ticket->handle||slot->root!=ticket->child_root||
     runtime860->dispatcher.current!=-1||root848()!=safe||(flags848()&0x200))fail848("133-capsule-wire-owner");
  uint64_t value=0,status=s133_capsule_wire_call(id,ticket->pid,ticket->handle,ticket->child_root,operation,
   pending860.gpr[1],pending860.gpr[2],pending860.gpr[3],&value);
  slot->context.gpr[0]=status;slot->context.gpr[3]=value;
 }
 if(kind==RT865_SYSCALL&&operation>=0x17au&&operation<=0x17du){
  extern uint64_t s133_space_wire_call(unsigned,uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t *);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||caller->page_root!=ticket->child_root||
     slot->pid!=ticket->pid||slot->handle!=ticket->handle||slot->root!=ticket->child_root||
     runtime860->dispatcher.current!=-1||root848()!=safe||(flags848()&0x200))fail848("133-space-wire-owner");
  uint64_t value=0,status=s133_space_wire_call(id,ticket->pid,ticket->handle,ticket->child_root,operation,
   pending860.gpr[1],pending860.gpr[2],pending860.gpr[3],&value);
  slot->context.gpr[0]=status;slot->context.gpr[3]=value;
 }
 if(kind==RT865_SYSCALL&&operation==0x175u){
  extern unsigned s133_close_call(uint32_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t *);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||caller->page_root!=ticket->child_root||
     slot->pid!=ticket->pid||slot->handle!=ticket->handle||slot->root!=ticket->child_root||root848()!=safe||(flags848()&0x200))fail848("133-close-owner");
  uint64_t value=0;unsigned status=s133_close_call(ticket->pid,ticket->handle,ticket->child_root,pending860.gpr[1],pending860.gpr[2],pending860.gpr[3],&value);
  slot->context.gpr[0]=status;slot->context.gpr[3]=value;
 }
#endif
 if(kind==RT865_SYSCALL&&operation>=NF91_READ&&operation<=EX153_STATE){
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||
     caller->page_root!=ticket->child_root||slot->pid!=ticket->pid||
     slot->handle!=ticket->handle||slot->root!=ticket->child_root||
     runtime860->dispatcher.current!=-1||root848()!=safe||(flags848()&0x200))
   fail848("865-file-owner");
  uint64_t value=0,status=NF91_UNAVAILABLE;
#ifdef STYLEOS_LIVE_VOLUME_39
  const bool wait=operation==NF95_READ_WAIT||operation==NF95_WRITE_WAIT;
  const uint64_t mapped=operation==NF95_READ_WAIT?NF91_READ:
                        operation==NF95_WRITE_WAIT?NF91_WRITE:operation;
  status=s91_native_file_call(id,ticket->pid,ticket->handle,ticket->child_root,
     mapped,pending860.gpr[1],pending860.gpr[2],pending860.gpr[3],&value);
  if(wait&&status==PO64_OK){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   if(!thread_park132(ticket,RT865_WAIT_FILE,value))
#endif
   {
    if(rt865_bank_wait_event(&bank862,runtime860,safe,id,ticket->pid,ticket->handle,ticket->child_root,RT865_WAIT_FILE,value,true)!=PS_OK)
     fail848("95-file-park");
    state=PR_WAITING;
   }
   arch_puts("STYLEOS FILE95 PARK");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("request",value);arch_putc('\n');
  }
#endif
  slot->context.gpr[0]=status;slot->context.gpr[3]=value;
#if defined(STYLEOS_FILE_PROBE_92) || defined(STYLEOS_EXPLORER_PROBE_121) || defined(STYLEOS_EXPLORER_APP_125)
  if(operation>=EX113_ROW&&operation<=EX153_STATE){
   arch_puts("STYLEOS EXPLORER114 CALL");fld848("pid",ticket->pid);fld848("op",operation);
   fld848("status",status);fld848("value",value);arch_putc('\n');
  }
#endif
#if defined(STYLEOS_FILE_PROBE_92) || defined(STYLEOS_FILE_PROBE_94) || defined(STYLEOS_FILE_PROBE_103)
  if(operation<=NF102_WRESULT){
   arch_puts("STYLEOS FILE92 CALL");fld848("pid",ticket->pid);fld848("op",operation);
   fld848("status",status);fld848("value",value);arch_putc('\n');
  }
#endif
 }
 const bool drop=(operation>=DD_CALL_OFFER && operation<=DD_CALL_COMMIT_PREPARE)||(operation>=DD_CALL_COMMIT_OK&&operation<=DD_CALL_CREATE);
 if(kind==RT865_SYSCALL && (drop||pending860.gpr[0]==NWC_CALL_PIXEL||pending860.gpr[0]==NWC_CALL_TILE||pending860.gpr[0]==NWC_CALL_INPUT||pending860.gpr[0]==NWC_CALL_FRAME||operation==NWC_CALL_PATCH||operation==NWC_CALL_FRAME_GEN||operation==NWC_CALL_TEXT||operation==NWC_CALL_INPUT_POLL)){
  S865_PROCESS_READ(caller,runtime860->dispatcher.registry,ticket->pid);
  struct rt862_bank_slot *slot=&rt862_records(&bank862)[id];
  if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=ticket->handle||
     caller->page_root!=ticket->child_root||slot->pid!=ticket->pid||
     slot->handle!=ticket->handle||slot->root!=ticket->child_root||
     runtime860->dispatcher.current!=-1||root848()!=safe||(flags848()&0x200))
   fail848("865-pixel-owner");
  enum nwc_status pixel=NWC_INVALID;
  if(drop){
   uint64_t result=0;
   enum dd_status status=native_drop_call(ticket,(unsigned)operation,pending860.gpr[1],
                                          pending860.gpr[2],pending860.gpr[3],&result);
   slot->context.gpr[0]=status;slot->context.gpr[3]=result;
   arch_puts("STYLEOS DD72 CALL");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("op",operation);fld848("id",pending860.gpr[1]);
   fld848("status",status);fld848("result",result);arch_putc('\n');
  }else if(pending860.gpr[0]==NWC_CALL_PIXEL){
   pixel=nwc_publish_pixel((struct nwc_service *)nwc_global(),
    ticket->pid,ticket->handle,ticket->child_root,pending860.gpr[1],pending860.gpr[2]);
#if defined(STYLEOS_NATIVE_PINNED_CATALOG) || defined(STYLEOS_FILE_PROBE_92) || defined(STYLEOS_FILE_PROBE_94) || defined(STYLEOS_FILE_PROBE_103) || defined(STYLEOS_EXPLORER_PROBE_121)
   arch_puts("STYLEOS NATIVE PIXEL");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("window",pending860.gpr[1]);
   fld848("rgb",pending860.gpr[2]);fld848("status",pixel);arch_putc('\n');
#endif
  }else if(operation==NWC_CALL_TEXT){
   uint64_t generation=0,bytes=pending860.gpr[3];
   uint8_t *wire=native_text_stage124;
   if(bytes>=NWC_TEXT_HEADER&&bytes<=sizeof native_text_stage124&&
      s865_native_copy_data(id,ticket->pid,ticket->handle,ticket->child_root,
                            pending860.gpr[2],wire,(size_t)bytes))
    pixel=nwc_text_wire((struct nwc_service *)nwc_global(),ticket->pid,ticket->handle,
      ticket->child_root,pending860.gpr[1],wire,(size_t)bytes,&generation);
   slot->context.gpr[3]=pixel==NWC_OK?generation:0;
   volatile uint8_t *wipe=wire;
   for(size_t j=0;j<sizeof native_text_stage124;++j)wipe[j]=0;
#if defined(STYLEOS_NATIVE_PINNED_CATALOG) || defined(STYLEOS_EXPLORER_APP_125)
   arch_puts("STYLEOS NATIVE TEXT-CALL");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("window",pending860.gpr[1]);fld848("bytes",bytes);
   fld848("status",pixel);fld848("generation",slot->context.gpr[3]);arch_putc('\n');
#endif
  }else if(operation==NWC_CALL_PATCH||operation==NWC_CALL_FRAME_GEN){
   uint64_t generation=0;
   if(operation==NWC_CALL_FRAME_GEN){
    if(!pending860.gpr[2]&&!pending860.gpr[3])
     pixel=nwc_frame_generation((struct nwc_service *)nwc_global(),
      ticket->pid,ticket->handle,ticket->child_root,pending860.gpr[1],&generation);
   }else{
    uint8_t wire[NWC_PATCH_BYTES]={0};
    if(pending860.gpr[3]==NWC_PATCH_BYTES&&s865_native_copy_data(id,ticket->pid,
       ticket->handle,ticket->child_root,pending860.gpr[2],wire,sizeof wire))
     pixel=nwc_patch_wire((struct nwc_service *)nwc_global(),ticket->pid,ticket->handle,
       ticket->child_root,pending860.gpr[1],wire,sizeof wire,&generation);
    volatile uint8_t *wipe=wire;
    for(size_t j=0;j<sizeof wire;++j)wipe[j]=0;
   }
   slot->context.gpr[3]=pixel==NWC_OK?generation:0;
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
   arch_puts("STYLEOS NATIVE PATCH-CALL");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("op",operation);fld848("window",pending860.gpr[1]);
   fld848("status",pixel);fld848("generation",slot->context.gpr[3]);arch_putc('\n');
#endif
  }else if(pending860.gpr[0]==NWC_CALL_FRAME){
   uint64_t count=pending860.gpr[3];
   struct nwc_rect rect[NWC_FRAME_RECTS]={0};
   if(count&&count<=NWC_FRAME_RECTS&&s865_native_copy_data(id,ticket->pid,ticket->handle,
      ticket->child_root,pending860.gpr[2],rect,(size_t)count*sizeof rect[0]))
    pixel=nwc_publish_frame((struct nwc_service *)nwc_global(),ticket->pid,ticket->handle,
      ticket->child_root,pending860.gpr[1],rect,(unsigned)count);
   arch_puts("STYLEOS NATIVE FRAME");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("window",pending860.gpr[1]);
   fld848("va",pending860.gpr[2]);fld848("count",count);fld848("status",pixel);
   fld848("first",pixel==NWC_OK?rect[0].rgb:0);arch_putc('\n');
   volatile unsigned char *wipe=(void *)rect;
   for(size_t j=0;j<sizeof rect;++j)wipe[j]=0;
  }else if(operation==NWC_CALL_INPUT||operation==NWC_CALL_INPUT_POLL){
   uint8_t wire[NWC_INPUT_BYTES]={0};
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   bool dst=pending860.gpr[3]==NWC_INPUT_BYTES&&s865_native_buffer(id,ticket->pid,ticket->handle,ticket->child_root,pending860.gpr[2],0,NWC_INPUT_BYTES,true);
#else
   volatile uint8_t *dst=0;
   if(pending860.gpr[3]==NWC_INPUT_BYTES)
    dst=s865_native_data_span(id,ticket->pid,ticket->handle,ticket->child_root,
                             pending860.gpr[2],NWC_INPUT_BYTES);
#endif
   /* Preflight destination before dequeuing; no failure point between
    * successful dequeue and bounded write to an audited private alias. */
   if(dst){
    pixel=nwc_receive_wire((struct nwc_service *)nwc_global(),ticket->pid,
                          ticket->handle,ticket->child_root,pending860.gpr[1],wire);
    if(pixel==NWC_OK){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
     if(!s865_native_buffer(id,ticket->pid,ticket->handle,ticket->child_root,pending860.gpr[2],wire,NWC_INPUT_BYTES,true))fail848("137-input-copy");
#else
     for(size_t j=0;j<NWC_INPUT_BYTES;++j)dst[j]=wire[j];
#endif
    }
   }
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
   arch_puts("STYLEOS NATIVE INPUT");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("window",pending860.gpr[1]);
   fld848("va",pending860.gpr[2]);fld848("bytes",pending860.gpr[3]);fld848("status",pixel);
   fld848("seq",pixel==NWC_OK?((uint32_t)wire[4]|((uint32_t)wire[5]<<8)|((uint32_t)wire[6]<<16)|((uint32_t)wire[7]<<24)):0);
   arch_putc('\n');
#endif
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
   /* Counters follow the authenticated process record, not a second slot
    * array. Admission/reaping zero the record including these counters. */
   const bool visibility_wait=dst&&pixel==NWC_DENIED&&
    nwc_wait_condition((struct nwc_service *)nwc_global(),ticket->pid,ticket->handle,
                       ticket->child_root,pending860.gpr[1])==NWC_WAIT_BLOCKED;
   if(pixel==NWC_EMPTY||visibility_wait){
    if(pixel==NWC_EMPTY)++slot->input_empty;else ++slot->input_other;
    /* Preserve the original EMPTY or DENIED result for the approved retry
     * loop clients. Hidden but authentic ports are not revocations.
     * Single CPU + IF=0 serialize receive, park, enqueue and wake scan. */
    /* A directory transfer must observe progress and consume its terminal
     * receipt even without keyboard/mouse events. Preserve the EMPTY return
     * and ordinary yield, but do not park this exact outstanding owner.
     * Hidden/locked ports retain the existing visibility wait policy.
     * An observed paused boundary may park again. */
    bool transfer_poll=false;
#ifdef STYLEOS_LIVE_VOLUME_39
    if(pixel==NWC_EMPTY)transfer_poll=s131_explorer_poll_input(ticket->pid,ticket->handle,ticket->child_root);
#endif
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_CLEAN_INSTALLED_130)
    if(s133_space_poll_input(ticket->pid,ticket->handle,ticket->child_root))transfer_poll=true;
#endif
    if(pixel==NWC_EMPTY&&operation==NWC_CALL_INPUT_POLL)transfer_poll=true;
    if(!transfer_poll&&s865_sample_wait_allowed(ticket->pid,ticket->handle,ticket->child_root)){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
     if(!thread_park132(ticket,RT865_WAIT_INPUT,pending860.gpr[1]))
#endif
     {
      if(rt865_bank_wait_event(&bank862,runtime860,safe,id,ticket->pid,ticket->handle,ticket->child_root,RT865_WAIT_INPUT,pending860.gpr[1],true)!=PS_OK)
       fail848("70-input-park");
      state=PR_WAITING;
     }
     arch_puts("STYLEOS TEA70 PARK");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
     arch_putc('\n');
    }
   }
   else if(pixel==NWC_OK){
    ++slot->input_delivered;
    arch_puts("STYLEOS TEA70 INPUT-COUNTS");fld848("pid",ticket->pid);
    fld848("gen",ticket->handle);fld848("empty",slot->input_empty);
    fld848("delivered",slot->input_delivered);fld848("other",slot->input_other);
    fld848("kind",(uint32_t)wire[12]|((uint32_t)wire[13]<<8)|((uint32_t)wire[14]<<16)|((uint32_t)wire[15]<<24));
    fld848("code",(uint32_t)wire[16]|((uint32_t)wire[17]<<8)|((uint32_t)wire[18]<<16)|((uint32_t)wire[19]<<24));arch_putc('\n');
   }else ++slot->input_other;
#endif
   volatile uint8_t *wipe_wire=wire;
   for(size_t j=0;j<NWC_INPUT_BYTES;++j)wipe_wire[j]=0;
  }else{
   uint64_t shape=pending860.gpr[3];
   unsigned w=(unsigned)(shape&65535u),h=(unsigned)((shape>>16)&65535u);
   uint32_t pixels[NWC_TILE_PIXELS]={0};
   if(!(shape>>32)&&w&&h&&w<=NWC_TILE_WIDTH&&h<=NWC_TILE_HEIGHT&&
      s865_native_copy_data(id,ticket->pid,ticket->handle,ticket->child_root,
                           pending860.gpr[2],pixels,(size_t)w*h*sizeof pixels[0]))
    pixel=nwc_publish_block((struct nwc_service *)nwc_global(),ticket->pid,
       ticket->handle,ticket->child_root,pending860.gpr[1],pixels,w,h);
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
   arch_puts("STYLEOS NATIVE TILE");fld848("pid",ticket->pid);fld848("gen",ticket->handle);
   fld848("root",ticket->child_root);fld848("window",pending860.gpr[1]);
   fld848("va",pending860.gpr[2]);fld848("shape",shape);fld848("status",pixel);
   fld848("first",pixel==NWC_OK?pixels[0]:0);arch_putc('\n');
#endif
   volatile uint32_t *wipe_pixels=pixels;
   for(size_t j=0;j<NWC_TILE_PIXELS;++j)wipe_pixels[j]=0;
  }
  if(!drop)slot->context.gpr[0]=(uint64_t)pixel;
 }
#endif
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 arch_puts("STYLEOS NATIVE EVENT");fld848("slot",id);fld848("pid",ticket->pid);fld848("root",ticket->child_root);
 fld848("vector",pending860.vector);fld848("error",pending860.error);fld848("rip",pending860.rip);
 fld848("sp",pending860.rsp);fld848("flags",pending860.rflags);fld848("rax",pending860.gpr[0]);fld848("state",state);arch_putc('\n');
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(state==PR_READY&&!thread_batch132)state=thread_turn132(ticket);
#endif
 return state;
}
struct rt865_slice run865(const struct rt862_selection *ticket,
 const struct up_context *ctx,const struct desc848 *g0,const struct desc848 *i0,
 const struct desc848 *g,const struct desc848 *d,
 const struct rt858_live *original,bool (*audit)(void *),void *opaque){
 if(!ticket||!ctx||!g0||!i0||!g||!d||!original||!audit)fail848("865-dispatch-argument");
 const uint64_t safe=ticket->safe_root;
 const unsigned id=ticket->slot;
 if(!active848||!runtime860||!admitted_slot865(id)||root848()!=safe||
    flags848()&0x200||receipt860||frame860||cr2862||armed848||trap_ticket.dispatch||
    rd848(0x320)!=(BIT|V)||rd848(0x390)||pending848(0x100)||pending848(0x200))
  fail848("865-dispatch-boundary");
 /* Re-derive the context from the authenticated bank, never trust a
  * caller-provided replacement PC/register file. */
 struct up_context expected={0};
 if(!rt862_bank_enter(&bank862,runtime860,ticket,safe,&expected)||
    ctx->pc!=expected.pc||ctx->sp!=expected.sp||ctx->status!=expected.status||
    ctx->cs!=expected.cs||ctx->ss!=expected.ss)fail848("865-dispatch-ticket");
 for(unsigned i=0;i<15;i++)if(ctx->gpr[i]!=expected.gpr[i])fail848("865-dispatch-register");
 S865_PROCESS_READ(running,runtime860->dispatcher.registry,ticket->pid);
 if(!running||running->state!=PR_RUNNING||running->scheduler_handle!=ticket->handle||
    running->page_root!=ticket->child_root)fail848("865-dispatch-owner");
 struct rt858_live boundary=live848();
 if(boundary.root!=safe||boundary.gdt!=original->gdt||boundary.idt!=original->idt||
    boundary.gdt_limit!=original->gdt_limit||boundary.idt_limit!=original->idt_limit||
    boundary.tr!=original->tr||boundary.cs!=original->cs||!audit(opaque)||
    g->base!=g0->base||g->limit!=g0->limit+16u||
    d->base!=(uintptr_t)idt848||d->limit!=sizeof idt848-1)fail848("865-dispatch-descriptors");
 const uint64_t before=running->cpu_ticks;
 const uint64_t resident=running->resident_bytes;
 trap_ticket=*ticket;trap_extent=rt862_exec_extent(&bank862,id);trap_cs=bank862.cs;trap_ss=bank862.ss;
 __asm__ volatile("lgdt %0;lidt %1"::"m"(*g),"m"(*d):"memory");
 if(!s849_guest_dispatch(id,ticket->child_root))fail848("fx-dispatch");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 size_t cpus=s132_pool_cpu_count();if(!cpus)fail848("132-roster-missing");
 trap_lane132=(ticket->dispatch-1u)%cpus;
 if(!trap_lane132){armed848=true;wr848(0x320,V);wr848(0x380,COUNT);}
#else
 armed848=true;wr848(0x320,V);wr848(0x380,COUNT);
#endif
 uint64_t sp0,sp1;
 __asm__ volatile("mov %%rsp,%0":"=r"(sp0));
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(trap_lane132){
  uint16_t ss;__asm__ volatile("mov %%ss,%0":"=r"(ss));
  struct ap_slice132 ap={&expected,g,d,ticket->child_root,safe,boundary.cr0,boundary.cr4,original->cs,ss,original->tr};
  if(!s132_ap_run(trap_lane132,run_ap_slice132,&ap))fail848("132-ap-delegate");
  arch_puts("STYLEOS PM132 AP NATIVE RETURN");fld848("lane",trap_lane132);fld848("pid",ticket->pid);
  fld848("dispatch",ticket->dispatch);fld848("vector",pending860.vector);fld848("frame",frame860);arch_putc('\n');
 }else cpu_run132(&expected,ticket->child_root,safe);
#else
 s847_enter(&expected,ticket->child_root,safe);
#endif
 __asm__ volatile("mov %%rsp,%0":"=r"(sp1));
 if(root848()!=safe||(flags848()&0x200)||sp0!=sp1||armed848||!receipt860||
    rd848(0x390)||rd848(0x320)!=(BIT|V)||pending848(0x100)||!timer_only865(0x200))
  fail848("865-safe-return");
 /* No registry access on child CR3. Re-read the authoritative record
  * while serialized on safe CR3, before draining/committing the event. */
 const struct ps_slot *returned_owner=ps_slot_const(&runtime860->dispatcher,id);
 const struct rt862_bank_slot *returned_context=rt862_slot_const(&bank862,id);
 S865_PROCESS_READ(returned_process,runtime860->dispatcher.registry,ticket->pid);
 if(trap_ticket.slot!=id||trap_ticket.dispatch!=ticket->dispatch||trap_ticket.pid!=ticket->pid||
    trap_ticket.handle!=ticket->handle||trap_ticket.child_root!=ticket->child_root||trap_ticket.safe_root!=safe||
    runtime860->dispatcher.current!=(int)id||
    runtime860->dispatcher.safe_root!=safe||bank862.safe!=safe||
    returned_owner->pid!=ticket->pid||returned_owner->handle!=ticket->handle||
    returned_owner->user_root!=ticket->child_root||
    returned_context->pid!=ticket->pid||returned_context->handle!=ticket->handle||
    returned_context->root!=ticket->child_root||!returned_process||
    returned_process->state!=PR_RUNNING||returned_process->type!=PR_NATIVE_USER||
    returned_process->scheduler_handle!=ticket->handle||returned_process->page_root!=ticket->child_root||
    returned_process->cpu_ticks!=before||returned_process->resident_bytes!=resident)
  fail848("865-safe-return-owner");
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(ticket->dispatch==1){arch_puts("STYLEOS PM132 SAFE RETURN OWNER VERIFIED\n");}
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!trap_lane132){
#endif
 if(pending860.vector!=V){if(!drain865(safe,original->cs,id))fail848("865-timer-drain");}
 else if(pending848(0x200))fail848("865-irq-duplicate");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 }
 enum rt865_frame_kind kind=s132_classify_cpu_frame(&pending860,frame860,cr2862,
     ticket->child_root,safe,bank862.cs,bank862.ss,pending860.vector==V,rt862_exec_extent(&bank862,id),trap_lane132);
 /* The legacy serialized bank still addresses the logical BSP trap slot.
  * Authenticate the actual AP frame above, then translate only its IST
  * offset for the old single-ticket bank. Raw GPR/CR2/vector are unchanged. */
 uint64_t legacy_frame=frame860-(s132_ist_base(trap_lane132)-S846_IST);
#else
 enum rt865_frame_kind kind=s875_classify_native_frame(&pending860,frame860,cr2862,
     ticket->child_root,safe,bank862.cs,bank862.ss,pending860.vector==V,rt862_exec_extent(&bank862,id));
 uint64_t legacy_frame=frame860;
#endif
 if(kind==RT865_INVALID)fail848("865-receipt-kind");
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s849_guest_suspend(id,ticket->child_root,kind==RT865_TERMINAL||kind==RT865_USER_FAULT))fail848("fx-safe-suspend");
 if(ticket->dispatch==1)arch_puts("STYLEOS PM132 FX SAFE COMMIT VERIFIED\n");
#endif
 trap_ticket=(struct rt862_selection){0};trap_extent=(struct s846_extent){0};trap_cs=trap_ss=0;
 enum pr_state state=kind==RT865_USER_FAULT?PR_FAULTED:kind==RT865_TERMINAL?(pending860.vector==128?PR_EXITED:PR_FAULTED):PR_READY;
 __asm__ volatile("lidt %0;lgdt %1"::"m"(*i0),"m"(*g0):"memory");
 struct rt858_live returned=live848();
 if(returned.root!=safe||returned.gdt!=original->gdt||returned.idt!=original->idt||
    returned.gdt_limit!=original->gdt_limit||returned.idt_limit!=original->idt_limit||
    returned.tr!=original->tr||returned.cs!=original->cs||(returned.rflags&0x200)||
    !audit||!audit(opaque))fail848("861-timer-restore");
 struct rt860_tick t={.slot=id,.dispatch=ticket->dispatch,.pid=ticket->pid,
  .handle=ticket->handle,.child_root=ticket->child_root,.safe_root=root848(),
  .frame_va=legacy_frame,.vector=pending860.vector,.isr=pending860.vector==V,
  .eoi=pending860.vector==V,.safe_flags=flags848(),.frame=pending860};
 if(rt863_bank_event(&bank862,runtime860,ticket,safe,&t,cr2862)!=PS_OK)fail848("863-event-commit");
 state=commit_brokers865(ticket,kind,state);
 receipt860=false;frame860=0;cr2862=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 trap_lane132=0;
#endif
 volatile unsigned char *wipe=(void *)&pending860;
 for(size_t j=0;j<sizeof pending860;j++)wipe[j]=0;
 S865_PROCESS_READ(after,runtime860->dispatcher.registry,ticket->pid);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const uint64_t expected_resident=s865_vm_resident(id,ticket->child_root,ticket->handle);
#else
 const uint64_t expected_resident=resident;
#endif
 if(!after||after->state!=state||after->resident_bytes!=expected_resident||
    after->cpu_ticks!=before+(kind==RT865_TICK)||runtime860->dispatcher.current!=-1)
  fail848("865-committed-state");
 return (struct rt865_slice){kind==RT865_USER_FAULT?RT865_TERMINAL:kind,state,before};
}

static bool child_writable(const struct s846_root *r,uint64_t x,uint64_t n){
 return r&&r->ready&&pg_plan_writable_identity(&r->plan,x,n);
}
enum ps_status s865_executor_launch(unsigned id,const struct s846_root *child,
 const struct s844_arena *arena,const struct s844_lease *lease,const struct rt865_launch_request *request,
 uint8_t *scratch,size_t capacity,bool (*audit)(void *),void *opaque,struct nte_loaded *image,uint32_t *pid){
 if(!runtime860||!bank862.safe||root848()!=bank862.safe||(flags848()&0x200)||
    armed848||receipt860||frame860||cr2862||runtime860->dispatcher.current!=-1||
    id>=S846_ROOT_COUNT||id>=PS_MAX_SLOTS||rt862_slot_const(&bank862,id)->pid||
    !child||!arena||!lease||!audit||!s844_lease_live(arena,*lease)||!audit(opaque))return PS_EVIDENCE;
 struct rt858_live live=live848();
 if(rt861_dispatcher(&live)!=runtime860||
    !child_writable(child,lapic848,4096)||
    !child_writable(child,live.gdt,4096)||
    !child_writable(child,(uintptr_t)idt848,sizeof idt848)||
    !s865_fx_guest_bind(id,child,lease,bank862.safe))return PS_EVIDENCE;
 enum ps_status result=rt865_launch_prepared(&bank862,runtime860,bank862.safe,id,child,arena,lease,request,
     scratch,capacity,audit,opaque,image,pid);
 if(result!=PS_OK&&!s865_fx_retire(id,child->built.root,lease->generation,bank862.safe))
  fail848("865-launch-fp-rollback");
 return result;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* The root and image came from the exact PM132 bank. The S844-shaped
 * identity is only an immutable FP token, not an arena allocation. */
static bool pm132_executor_bind(unsigned id,const struct nr132_root *child,bool (*audit)(void *),void *opaque){
 if(!s865_executor_idle()||runtime860->dispatcher.current!=-1||rt862_slot_const(&bank862,id)->pid||
    !child||!audit||!audit(opaque))return false;
 struct rt858_live live=live848();
 if(rt861_dispatcher(&live)!=runtime860||!child_writable(&child->root,lapic848,4096)||
    !child_writable(&child->root,live.gdt,4096)||!child_writable(&child->root,(uintptr_t)idt848,sizeof idt848)||
    !child_writable(&child->root,(uintptr_t)&bsp_entry132,sizeof bsp_entry132))return false;
 for(size_t lane=1;lane<s132_pool_cpu_count();lane++){
  uint64_t address=s132_ap_entry_address(lane);
  if(!address||!child_writable(&child->root,address,sizeof(struct s132_cpu_entry)))return false;
 }
 return s865_fx_guest_bind(id,&child->root,&child->root.lease,bank862.safe);
}
enum ps_status s132_executor_admit(unsigned id,const struct s842_root *base,const struct s842_cache *cache,
 const struct nb132_bank *backing,const struct s846_guard *guard,const struct nr132_root *child,
 const uint8_t *elf,size_t bytes,const uint8_t hash[32],const struct nai75_layout *image,
 const char *name,bool (*audit)(void *),void *opaque,uint32_t *pid){
 if(!image||!pid||!nr132_audit(base,cache,backing,id,guard,child)||!pm132_executor_bind(id,child,audit,opaque))return PS_EVIDENCE;
 const struct up_context initial={.pc=image->entry,.sp=s846_stack(child->extent)+(uint64_t)image->stack_pages*4096u,.status=2,.cs=bank862.cs,.ss=bank862.ss};
 enum ps_status status=rt132_bank_admit_image(&bank862,runtime860,bank862.safe,id,base,cache,backing,guard,child,elf,bytes,hash,name,&initial,pid);
 if(status!=PS_OK&&!s865_fx_retire(id,child->root.built.root,child->backing.image.generation,bank862.safe))fail848("132-pm-launch-fp-rollback");
 return status;
}
enum ps_status s132_executor_admit_legacy(unsigned id,const struct s842_root *base,const struct s842_cache *cache,
 const struct nb132_bank *backing,const struct s846_guard *guard,const struct nr132_root *child,
 const struct nte_loaded *image,const struct rt865_launch_request *request,bool (*audit)(void *),void *opaque,uint32_t *pid){
 if(!image||!request||!pid||!child||child->extent.code!=1||child->extent.data!=1||child->extent.stack!=1||
    !image->code_bytes||image->code_bytes>image->memory_bytes||image->memory_bytes>4096||
    image->entry<S846_CODE||image->entry-S846_CODE>=image->code_bytes||
    !nr132_audit(base,cache,backing,id,guard,child))return PS_EVIDENCE;
 const uint8_t *staged=nb132_image_alias(backing,id,child->backing);
 if(!staged)return PS_EVIDENCE;
 for(size_t i=image->code_bytes;i<3u*4096u;i++)if(staged[i])return PS_EVIDENCE;
 if(!pm132_executor_bind(id,child,audit,opaque))return PS_EVIDENCE;
 struct up_context initial={.pc=image->entry,.sp=S846_STACK+4096,.status=2,.cs=bank862.cs,.ss=bank862.ss};
 for(unsigned i=0;i<15;i++)initial.gpr[i]=request->gpr[i];
 enum ps_status status=rt863_bank_admit_initial(&bank862,runtime860,bank862.safe,id,child->backing.image.generation,child->root.built.root,request->name,&initial,pid);
 if(status!=PS_OK&&!s865_fx_retire(id,child->root.built.root,child->backing.image.generation,bank862.safe))fail848("132-pm-legacy-fp-rollback");
 return status;
}
#endif
#ifdef STYLEOS_OWNED_SHELL_865
enum ps_status s875_executor_admit(unsigned id,const struct s846_root *child,
 const struct s844_arena *arena,const struct s844_lease *lease,const struct nai75_layout *image,
 const char *name,bool (*audit)(void *),void *opaque,uint32_t *pid){
 if(!s865_executor_idle()||runtime860->dispatcher.current!=-1||
    id>=S846_ROOT_COUNT||id>=PS_MAX_SLOTS||rt862_slot_const(&bank862,id)->pid||
    !child||!arena||!lease||!image||!name||!pid||!audit||
    !s844_lease_live(arena,*lease)||!audit(opaque))return PS_EVIDENCE;
 if(!image->stack_pages||image->stack_pages>NAI75_STACK_PAGES)return PS_EVIDENCE;
 struct rt858_live live=live848();
 if(rt861_dispatcher(&live)!=runtime860||
    !child_writable(child,lapic848,4096)||
    !child_writable(child,live.gdt,4096)||
    !child_writable(child,(uintptr_t)idt848,sizeof idt848)||
    !s865_fx_guest_bind(id,child,lease,bank862.safe))return PS_EVIDENCE;
 const struct up_context initial={.pc=image->entry,
    .sp=S846_STACK+(uint64_t)image->stack_pages*4096u,
    .status=2,.cs=bank862.cs,.ss=bank862.ss};
 enum ps_status status=rt875_bank_admit_image(&bank862,runtime860,bank862.safe,id,
     child,lease,image,name,&initial,pid);
 if(status!=PS_OK&&!s865_fx_retire(id,child->built.root,lease->generation,bank862.safe))
    fail848("875-launch-fp-rollback");
 return status;
}
#endif
static void retire865_identity(const struct rt862_selection *t,bool (*audit)(void *),
 bool (*retire)(void *,unsigned,uint64_t,uint64_t),void *opaque){
 if(!t||!audit||!retire||!runtime860||!active848||armed848||receipt860||
    frame860||cr2862||root848()!=t->safe_root||(flags848()&0x200)||
    runtime860->dispatcher.current!=-1||t->safe_root!=bank862.safe||
    !admitted_slot865(t->slot))
  fail848("865-terminal-boundary");
 const unsigned id=t->slot;
 const struct ps_slot *s=ps_slot_const(&runtime860->dispatcher,id);
 S865_PROCESS_READ(p,runtime860->dispatcher.registry,t->pid);
 if(!p||(p->state!=PR_EXITED&&p->state!=PR_FAULTED)||
    s->pid!=t->pid||s->handle!=t->handle||s->user_root!=t->child_root||
    rt862_slot_const(&bank862,id)->pid!=t->pid||rt862_slot_const(&bank862,id)->handle!=t->handle||
    rt862_slot_const(&bank862,id)->root!=t->child_root||!audit(opaque))
  fail848("865-terminal-owner");
#ifdef STYLEOS_CLEAN_INSTALLED_130
 const enum pr_state final_state=p->state;
#endif
 for(unsigned i=0;i<ws_capacity(runtime860->windows);i++)if(ws_records_const(runtime860->windows)[i].id&&
    ws_records_const(runtime860->windows)[i].owner_pid==t->pid)fail848("865-terminal-window");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 th132_reap(&threads132,thread_owner132(t));
 rt862_records(&bank862)[id].exec_stack_base=0;rt862_records(&bank862)[id].exec_stack_pages=0;
#endif
 if(!s865_fx_retire(id,t->child_root,t->handle,t->safe_root)||
    !retire(opaque,id,t->child_root,t->handle)||
    rt862_bank_release(&bank862,runtime860,t->safe_root,id,t->pid,t->handle,t->child_root)!=PS_OK||
    s865_process_exists(runtime860->dispatcher.registry,t->pid)||rt862_slot_const(&bank862,id)->pid||
    ps_slot_const(&runtime860->dispatcher,id)->pid||!audit(opaque))fail848("865-terminal-release");
#ifdef STYLEOS_CLEAN_INSTALLED_130
 arch_puts("STYLEOS NATIVE TERMINAL");fld848("pid",t->pid);fld848("gen",t->handle);
 fld848("root",t->child_root);fld848("state",final_state);arch_putc('\n');
 extern void s133_close_retired(uint32_t,uint64_t,uint64_t,bool);
 s133_close_retired(t->pid,t->handle,t->child_root,t->dispatch!=0&&final_state==PR_EXITED);
#endif
}

void s865_retire_terminal(const struct rt862_selection *t,bool (*audit)(void *),
 bool (*retire)(void *,unsigned,uint64_t,uint64_t),void *opaque){
 if(!t||!runtime860||t->dispatch!=runtime860->dispatcher.dispatches)
  fail848("865-terminal-ticket");
 retire865_identity(t,audit,retire,opaque);
}

#ifdef STYLEOS_OWNED_SHELL_865
/* Persistent descriptor/APIC ownership under the already admitted safe
 * root. Never arm the timer or enable IF while executing the shell. */
static struct desc848 native_g0,native_i0,native_g,native_d;
static struct rt858_live native_original;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include "native_wave_132.inc"
#endif
extern void s847_bad_entry(void),s848_irq_entry(void),s864_ud_entry(void),s864_gp_entry(void);
extern void s865_de_entry(void),s865_db_entry(void);
static uint8_t native_in(uint16_t p){uint8_t x;__asm__ volatile("inb %1,%0":"=a"(x):"Nd"(p));return x;}
static uint64_t native_apic(void){uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0x1b));return ((uint64_t)d<<32)|a;}
bool s865_executor_boot(uint64_t safe,uint64_t lapic,bool (*audit)(void *),void *opaque){
 struct acpi806_topology topo={0};
 if(!safe||!lapic||active848||runtime860||root848()!=safe||(flags848()&0x200)||
    !audit||!audit(opaque)||!acpi806_copy_capture(&topo)||
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    !s132_ap_parked(topo.enabled_lapics)||!s132_ap_bsp_exclusive()||
#else
    topo.enabled_lapics!=1||
#endif
    topo.lapic_physical!=lapic||native_in(0x21)!=0xff||native_in(0xa1)!=0xff)return false;
 const uint64_t apic=native_apic();
 if(!(apic&0x800)||(apic&0x400)||(apic&UINT64_C(0xfffff000))!=lapic)return false;
 native_original=live848();runtime860=rt861_dispatcher(&native_original);
 if(!runtime860||pr_snapshot(runtime860->dispatcher.registry,0,0,true))return false;
 lapic848=lapic;
 uint32_t lvt=rd848(0x320),initial=rd848(0x380),current=rd848(0x390),div=rd848(0x3e0),svr=rd848(0xf0);
 if(!s848_timer_admit(lvt,initial,current,div,pending848(0x100),pending848(0x200))||rd848(0x320)!=lvt)return false;
 wr848(0x380,0);
 if(rd848(0x380)||rd848(0x390)||pending848(0x100)||pending848(0x200))return false;
 native_g0=(struct desc848){native_original.gdt_limit,native_original.gdt};
 native_i0=(struct desc848){native_original.idt_limit,native_original.idt};
 struct s847_selectors sel={0};
 if(!s847_gdt_append((void *)(uintptr_t)native_g0.base,4096,native_g0.limit,native_original.tr,native_original.cs,&sel))return false;
 for(unsigned j=0;j<256;j++)gate848(j,s847_bad_entry,native_original.cs,3,0x8e);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 gate848(V,s132_cpu_timer,native_original.cs,1,0x8e);
 gate848(128,s132_cpu_call,native_original.cs,1,0xee);
 gate848(14,s132_cpu_pf,native_original.cs,2,0x8e);
 gate848(0,s132_cpu_de,native_original.cs,2,0x8e);
 gate848(1,s132_cpu_db,native_original.cs,2,0x8e);
 gate848(6,s132_cpu_ud,native_original.cs,2,0x8e);
 gate848(13,s132_cpu_gp,native_original.cs,2,0x8e);
#else
 gate848(V,s848_irq_entry,native_original.cs,1,0x8e);
 gate848(128,s847_call_entry,native_original.cs,1,0xee);
 gate848(14,s847_pf_entry,native_original.cs,2,0x8e);
 gate848(0,s865_de_entry,native_original.cs,2,0x8e);
 gate848(1,s865_db_entry,native_original.cs,2,0x8e);
 gate848(6,s864_ud_entry,native_original.cs,2,0x8e);
 gate848(13,s864_gp_entry,native_original.cs,2,0x8e);
#endif
 native_g=(struct desc848){sel.limit,native_g0.base};
 native_d=(struct desc848){sizeof idt848-1,(uintptr_t)idt848};
 wr848(0x80,0);wr848(0xf0,(svr&~255u)|0x1ffu);wr848(0x320,BIT|V);wr848(0x3e0,3);
 if(rd848(0x320)!=(BIT|V)||rd848(0x3e0)!=3||rd848(0x80)||rd848(0xf0)!=((svr&~255u)|0x1ffu)||
    !s865_fx_guest_open(safe)||!rt862_bank_open(&bank862,runtime860,safe,sel.cs,sel.ss))return false;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s132_pool_scheduler_bind(&runtime860->dispatcher,&bank862))return false;
 arch_puts("STYLEOS PM132 SCHEDULER BOUND\n");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!s132_pool_thread_bind(&threads132.records)||!wave_open132())return false;
#endif
#endif
 active848=true;
 return s865_executor_idle()&&audit(opaque);
}
bool s865_executor_idle(void){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(thread_batch132||(runtime860&&runtime860->dispatcher.lanes))return false;
#endif
 if(!active848||!runtime860||root848()!=bank862.safe||(flags848()&0x200)||
    receipt860||frame860||cr2862||armed848||trap_ticket.dispatch||rd848(0x320)!=(BIT|V)||
    rd848(0x380)||rd848(0x390)||pending848(0x100)||pending848(0x200))return false;
 struct rt858_live live=live848();
 return rt861_dispatcher(&live)==runtime860;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Only a genuine, exact input waiter may be left behind when switching. */
bool s865_input_parked(uint32_t pid,uint64_t handle,uint64_t root){
 if(!s865_executor_idle()||!pid||!handle||!root)return false;
 S865_PROCESS_READ(p,pr_global(),pid);
 if(!p||p->state!=PR_WAITING||p->scheduler_handle!=handle||p->page_root!=root)return false;
 for(unsigned i=0;i<rt862_capacity(&bank862);i++){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,i);
  if(s->pid!=pid||s->handle!=handle||s->root!=root||s->wait.kind!=RT865_WAIT_INPUT)continue;
  enum nwc_wait_condition c=nwc_wait_condition((struct nwc_service *)nwc_global(),pid,handle,root,s->wait.token);
  return c==NWC_WAIT_EMPTY||c==NWC_WAIT_BLOCKED;
 }
 return false;
}
#endif
enum ps_status s865_executor_stop(unsigned id,uint32_t pid,uint64_t generation,
 uint64_t child,bool authorized,bool (*audit)(void *),
 bool (*retire)(void *,unsigned,uint64_t,uint64_t),void *opaque){
 if(!authorized||!pid||!generation||!admitted_slot865(id)||!audit||!retire)
  return PS_EVIDENCE;
 if(!s865_executor_idle()||runtime860->dispatcher.current!=-1)return PS_STATE;
 if(!audit(opaque))return PS_EVIDENCE;
 const uint64_t safe=root848();
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
 S865_PROCESS_READ(target,runtime860->dispatcher.registry,pid);
 const bool parked=target&&target->state==PR_WAITING;
 const struct rt862_bank_slot *saved=rt862_slot_const(&bank862,id);
 bool input_parked=saved->handle==generation&&saved->wait.kind==RT865_WAIT_INPUT;
#ifdef STYLEOS_LIVE_VOLUME_39
 const bool file_parked=saved->handle==generation&&saved->wait.kind==RT865_WAIT_FILE&&saved->wait.token;
 if(parked&&input_parked==file_parked)return PS_EVIDENCE;
#else
 if(parked&&!input_parked)return PS_EVIDENCE;
#endif
 if(parked&&(target->scheduler_handle!=generation||target->page_root!=child))
  return PS_EVIDENCE;
#endif
 enum ps_status status=rt865_bank_stop_ready(&bank862,runtime860,safe,id,pid,
                                             generation,child,authorized);
 if(status!=PS_OK)return status;
 (void)usr_reconcile((struct usr_runtime *)usr_global());
 (void)nwc_reconcile((struct nwc_service *)nwc_global());
 native_drop_reconcile();
#ifdef STYLEOS_LIVE_VOLUME_39
  s88_native_file_reconcile();
#endif
 /* Cleanup identity only; dispatch zero is not a trap or dispatch ticket. */
 const struct rt862_selection identity={id,0,pid,generation,child,safe};
 retire865_identity(&identity,audit,retire,opaque);
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
 /* The bank retired the wait receipt before reaping; never retain a
  * pointer into a context table that may have just been reclaimed. */
#ifdef STYLEOS_LIVE_VOLUME_39
 if(file_parked){
  arch_puts("STYLEOS FILE95 WAIT-RETIRED");fld848("pid",pid);
  fld848("gen",generation);fld848("request",0);arch_putc('\n');
 }
#endif
 if(parked&&input_parked){
  arch_puts("STYLEOS TEA70 WAIT-RETIRED");fld848("pid",pid);
  fld848("gen",generation);fld848("wait-gen",0);
  fld848("wait-window",0);arch_putc('\n');
 }
#endif
 if(!s865_executor_idle())fail848("865-stop-return");
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 arch_puts("STYLEOS NATIVE FORCED-STOP");fld848("slot",id);fld848("pid",pid);
 fld848("gen",generation);fld848("root",child);arch_putc('\n');
#endif
 return PS_OK;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Poll detached thread receipts only at the quiescent supervisor boundary.
 * Do not consume a file result or input event: the awakened client retries
 * the original broker protocol. No user pointer or mutable table borrow
 * survives an allocation or context switch. */
static bool thread_event132(struct th132_owner o,struct rt865_wait w){
#ifdef STYLEOS_LIVE_VOLUME_39
 if(w.kind==RT865_WAIT_FILE)return s95_native_file_wait(o.pid,o.generation,o.root,w.token)!=PO64_BUSY;
#endif
 if(w.kind==RT865_WAIT_INPUT){
  enum nwc_wait_condition c=nwc_wait_condition((struct nwc_service *)nwc_global(),o.pid,o.generation,o.root,w.token);
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_CLEAN_INSTALLED_130)
  if(s133_space_poll_input(o.pid,o.generation,o.root))return true;
#endif
  if(c==NWC_WAIT_BLOCKED)return false;
  if(c!=NWC_WAIT_EMPTY)return true;
#ifdef STYLEOS_LIVE_VOLUME_39
  return s131_explorer_poll_input(o.pid,o.generation,o.root);
#else
  return false;
#endif
 }
 return false;
}
static void thread_poll_wait132(void){
 if(!th132_shape(&threads132)||!s132_ap_bsp_exclusive())fail848("132-thread-wait-boundary");
 for(unsigned j=0;j<rt862_capacity(&bank862);j++){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,j);
  struct th132_owner o={s->pid,s->root,s->handle};
  struct th132_record *active=th132_active(&threads132,o);if(!active)continue;
  S865_PROCESS_READ(p,runtime860->dispatcher.registry,o.pid);
  if(!p||p->scheduler_handle!=o.generation||p->page_root!=o.root||active->done||
     (p->state!=PR_READY&&p->state!=PR_WAITING))fail848("132-thread-wait-owner");
  const bool parked=p->state==PR_WAITING;
  const struct rt865_wait carrier=s->wait;
  if(parked?(!active->wait.kind||active->wait.kind!=carrier.kind||active->wait.token!=carrier.token):(active->wait.kind||carrier.kind||carrier.token))fail848("132-thread-wait-carrier");
  for(unsigned i=0;i<threads132.records.capacity;i++){
   const struct th132_record *r=&th132_rows(&threads132)[i];
   if(!th132_same(r->owner,o)||!r->wait.kind)continue;
   const struct rt865_wait w=r->wait;const uint64_t tid=r->id;
   if(!th132_wait_valid(w.kind,w.token)||r->done)fail848("132-thread-wait-receipt");
   if(thread_event132(o,w)&&!th132_wake(&threads132,o,tid,w.kind,w.token))fail848("132-thread-wake");
  }
  if(parked&&th132_ready(&threads132,o)){
   if(rt865_bank_wait_event(&bank862,runtime860,bank862.safe,j,o.pid,o.generation,o.root,carrier.kind,carrier.token,false)!=PS_OK)fail848("132-thread-process-wake");
   /* The event may belong to a detached sibling rather than the carrier.
    * Keep the carrier's original blocked receipt and select a ready one. */
   if(active->wait.kind){
    struct rt862_selection t={j,0,o.pid,o.generation,o.root,bank862.safe};
    if(thread_turn132(&t)!=PR_READY)fail848("132-thread-wake-select");
   }
  }
 }
}
#endif
void s865_executor_poll(bool (*audit)(void *),bool (*retire)(void *,unsigned,uint64_t,uint64_t),void *opaque){
 if(!s865_executor_idle()||!audit||!retire)fail848("native-poll-boundary");
 native_drop_reconcile();
 /* Live-volume reconciliation already occurs before the empty fast path
  * in s865_native_pump; terminal cleanup remains synchronous below. */
 if(!pr_snapshot(runtime860->dispatcher.registry,0,0,true))return;
 if(!audit(opaque))fail848("native-poll-audit");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 thread_poll_wait132();
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
 /* The volume pump ran at the safe supervisor boundary before this scan.
  * Waiters never retain user addresses or execute while parked. */
 for(unsigned j=0;j<rt862_capacity(&bank862);++j){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,j);
  if(s->wait.kind!=RT865_WAIT_FILE)continue;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(th132_active(&threads132,(struct th132_owner){s->pid,s->root,s->handle}))continue;
#endif
  S865_PROCESS_READ(p,runtime860->dispatcher.registry,s->pid);
  if(!p||p->state!=PR_WAITING||p->scheduler_handle!=s->handle||p->page_root!=s->root)fail848("95-wait-identity");
  const uint64_t request=s->wait.token;
  if(s95_native_file_wait(s->pid,s->handle,s->root,request)==PO64_BUSY)continue;
  if(rt865_bank_wait_event(&bank862,runtime860,bank862.safe,j,s->pid,s->handle,s->root,RT865_WAIT_FILE,request,false)!=PS_OK)
   fail848("95-file-wake");
  arch_puts("STYLEOS FILE95 WAKE");fld848("pid",s->pid);fld848("gen",s->handle);
  fld848("request",request);arch_putc('\n');
 }
#endif
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
 /* Queue readiness is checked after the trusted producer. An exact live
  * port with a hidden window/locked session stays parked; restore plus
  * deliverable input wakes it. Revocation still wakes to observe refusal. */
 for(unsigned j=0;j<rt862_capacity(&bank862);++j){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,j);
  if(s->wait.kind!=RT865_WAIT_INPUT)continue;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(th132_active(&threads132,(struct th132_owner){s->pid,s->root,s->handle}))continue;
#endif
  S865_PROCESS_READ(p,runtime860->dispatcher.registry,s->pid);
  if(!p||p->state!=PR_WAITING||p->scheduler_handle!=s->handle||p->page_root!=s->root)fail848("70-wait-identity");
  const uint64_t window=s->wait.token;
  const enum nwc_wait_condition condition=nwc_wait_condition((struct nwc_service *)nwc_global(),
                                         s->pid,s->handle,s->root,window);
  bool space_request=false;
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_CLEAN_INSTALLED_130)
  space_request=s133_space_poll_input(s->pid,s->handle,s->root);
#endif
  if(condition==NWC_WAIT_BLOCKED&&!space_request)continue;
  if(condition==NWC_WAIT_EMPTY&&!space_request){
#ifdef STYLEOS_LIVE_VOLUME_39
   /* A paused Explorer may park after observing the boundary. Wake it if
    * its exact outstanding receipt becomes terminal without new input. */
   if(!s131_explorer_poll_input(s->pid,s->handle,s->root))continue;
#else
   continue;
#endif
  }
  if(rt865_bank_wait_event(&bank862,runtime860,bank862.safe,j,s->pid,s->handle,s->root,RT865_WAIT_INPUT,window,false)!=PS_OK)
   fail848("70-input-wake");
  arch_puts("STYLEOS TEA70 WAKE");fld848("pid",s->pid);fld848("gen",s->handle);arch_putc('\n');
 }
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(wave_poll132(audit,retire,opaque))return;
#endif
 unsigned id;uint32_t pid;
 enum ps_status status=dpr_dispatch(runtime860,&id,&pid);
 if(status==PS_EMPTY)return;
 if(status!=PS_OK||!admitted_slot865(id))fail848("native-poll-select");
 const struct ps_slot *owner=ps_slot_const(&runtime860->dispatcher,id);
 const struct rt862_selection ticket={id,runtime860->dispatcher.dispatches,pid,owner->handle,owner->user_root,bank862.safe};
 struct up_context ctx={0};
 if(!rt862_bank_enter(&bank862,runtime860,&ticket,bank862.safe,&ctx))fail848("native-poll-context");
 struct rt865_slice result=run865(&ticket,&ctx,&native_g0,&native_i0,&native_g,&native_d,&native_original,audit,opaque);
 if(result.kind==RT865_TERMINAL){
  (void)usr_reconcile((struct usr_runtime *)usr_global());
  (void)nwc_reconcile((struct nwc_service *)nwc_global());
  native_drop_reconcile();
#ifdef STYLEOS_LIVE_VOLUME_39
  s88_native_file_reconcile();
#endif
  s865_retire_terminal(&ticket,audit,retire,opaque);
 }
 if(!s865_executor_idle())fail848("native-poll-return");
}
#endif

/* Native trap entry, no historical cooperative fallback. */
bool s848_active(void);
unsigned s848_dispatch_raw(struct s847_raw *,uint64_t,uint64_t);
unsigned s847_dispatch_raw(struct s847_raw *f,uint64_t cr2,uint64_t root)
{
 if(s848_active())return s848_dispatch_raw(f,cr2,root);
 __asm__ volatile("cli":::"memory");
 arch_puts("STYLEOS RUNTIME FAIL unexpected inactive trap\n");
 arch_halt();
}
