/* Ordinary native runtime: reuse the same audited detached-root and
 * hardware execution path without the historical batch driver. Included
 * only by the owned-root architecture after all root helpers are defined. */
#include "native_executor_865.h"
#include <styleos/native_runtime_865.h>
#ifndef STYLEOS_PM132_NATIVE_EXECUTOR
static struct s846_root native_roots[S846_ROOT_COUNT];
static struct s844_lease native_leases[S846_ROOT_COUNT];
static struct s846_extent native_extents[S846_ROOT_COUNT];
static struct s844_arena *native_arena;
#endif
static const struct boot_memory_evidence *native_evidence;
static struct s846_guard native_guard;
static struct s842_cache native_cache;
static void native_wipe(void *p,size_t n){volatile unsigned char *b=p;while(n--)*b++=0;}
static bool native_ready;
#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_LIVE_VOLUME_39)
static struct ntr104_registry approved104;
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include "native_runtime_pm132.inc"
#else
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* A receipt follows each root lifetime, not a permanently assigned range. */
#ifndef STYLEOS_DYNAMIC_RUNTIME_132
static struct pm132_lease native_table_leases[S846_ROOT_COUNT];
static struct pm132_lease native_table_lease(unsigned id){return native_table_leases[id];}
#else
static struct pm132_lease native_table_lease(unsigned id){return s132_pool_root_get(id);}
#endif
static void native_tables_receipt(const char *event,unsigned id,struct pm132_lease l){
 arch_puts("STYLEOS PM132 ROOT ");arch_puts(event);field("slot",id);field("root",l.pa);
 field("gen",l.generation);field("pages",l.pages);arch_putc('\n');
}
static bool native_tables_acquire(unsigned id){
 size_t pages=s875_root_table_pages(base861,&native_cache,native_arena,native_leases,native_extents,id,&native_guard);
 if(!pages)return false;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s132_pool_root_acquire(id,(uint32_t)pages))return false;
#else
 if(!s132_pool_root_acquire((uint32_t)pages,&native_table_leases[id]))return false;
#endif
 native_tables_receipt("ACQUIRE",id,native_table_lease(id));
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 arch_puts("STYLEOS PM132 ROOT-RECEIPTS");field("capacity",s132_pool_root_capacity());arch_putc('\n');
#endif
 return true;
}
static uint64_t (*native_tables(unsigned id))[512]{return (void*)(uintptr_t)native_table_lease(id).pa;}
static void native_tables_release(unsigned id){
 struct pm132_lease l=native_table_lease(id);
 if(!l.generation)return;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s132_pool_root_release(id))fail("132-root-tables-release");
#else
 if(!s132_pool_root_release(&native_table_leases[id]))fail("132-root-tables-release");
#endif
 native_tables_receipt("RELEASE",id,l);
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 arch_puts("STYLEOS PM132 ROOT-RECEIPTS");field("capacity",s132_pool_root_capacity());arch_putc('\n');
#endif
}
static bool native_table_binding(void){
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s132_pool_roots_match())return false;
 /* The current S844 executor cannot own a slot outside its legacy range.
  * The receipt allocator itself has no such process-count ceiling. */
 for(unsigned i=S846_ROOT_COUNT;i<s132_pool_root_capacity();i++)if(native_table_lease(i).generation)return false;
#else
 if(!s132_pool_roots_match(native_table_leases,S846_ROOT_COUNT))return false;
#endif
 for(unsigned i=0;i<S846_ROOT_COUNT;i++){
  const struct pm132_lease l=native_table_lease(i);
  const struct s846_root *r=&native_roots[i];
  if(!native_leases[i].generation){if(l.generation||r->ready)return false;continue;}
  if(!l.generation||!r->ready||r->plan.tables_pa!=l.pa||r->built.root!=l.pa||
     r->plan.tables!=native_tables(i)||r->plan.capacity!=l.pages||r->built.used!=l.pages)return false;
 }
 return true;
}
#else
static bool native_tables_acquire(unsigned id){(void)id;return true;}
static uint64_t (*native_tables(unsigned id))[512]{return child_tables861[id];}
static void native_tables_release(unsigned id){native_wipe(child_tables861[id],sizeof child_tables861[id]);}
static bool native_table_binding(void){return true;}
#endif
static bool native_build_root(unsigned id){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 return s875_root_build_sized(base861,&native_cache,native_arena,native_leases,native_extents,id,&native_guard,
  native_tables(id),(uintptr_t)native_tables(id),native_table_lease(id).pages,&native_roots[id]);
#else
 return s875_root_build(base861,&native_cache,native_arena,native_leases,native_extents,id,&native_guard,
  native_tables(id),(uintptr_t)native_tables(id),&native_roots[id]);
#endif
}
static uint8_t native_scratch[8192];

static bool native_extent_binding(void){
 /* A detached lease may precede admission, and an already terminal
  * bank slot may outlive its wiped root until synchronous bank release.
  * Every coexisting bank/lease identity must agree, not just page count. */
 for(unsigned i=0;i<S846_ROOT_COUNT;++i){
  const struct rt862_bank_slot *slot=rt862_slot_const(&bank862,i);
  if(!slot->pid)continue;
  if(!native_leases[i].generation){
   const struct pr_entry *p=pr_find(pr_global(),slot->pid);
   if(!p||(p->state!=PR_EXITED&&p->state!=PR_FAULTED))return false;
   continue;
  }
  struct s846_extent e=rt862_extent(&bank862,i),n=native_extents[i];
  if(slot->handle!=native_leases[i].generation||slot->root!=native_roots[i].built.root||
     e.code!=n.code||e.data!=n.data||e.stack!=n.stack)return false;
 }
 return true;
}
static bool native_session_storage(void){
 const struct usr_runtime *u=usr_global();
 if(!u||!u->sessions||u->session_capacity>SIZE_MAX/sizeof(*u->sessions))return false;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(!s844_session_matches(native_arena,0,0))return false;
 return u->sessions==u->inline_sessions?s132_pool_session_matches(0,0):
  s132_pool_session_matches(u->sessions,u->session_capacity*sizeof(*u->sessions));
#else
 return u->sessions==u->inline_sessions?
  s844_session_matches(native_arena,0,0):
  s844_session_matches(native_arena,u->sessions,u->session_capacity*sizeof(*u->sessions));
#endif
}
static bool native_audit(void *unused){
 (void)unused;
 return
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
  s132_pool_runtime_matches()&&
#endif
  native_extent_binding()&&native_arena&&native_evidence&&read_cr3()==composed.built.root&&!(flags()&0x200)&&same_cache(&native_cache)&&
  native_session_storage()&&native_table_binding()&&rt875_roots_audit_sparse_frozen(base861,&native_cache,&frozen861,native_evidence,native_arena,native_leases,native_extents,&native_guard,&composed,native_roots);
}
/* Quiescent published-process accounting, distinct from the transitional
 * detached-root audit. No partial admission or terminal lease retirement
 * can cross the shell boundary. Validate the arena once, then compare
 * exact descriptors in its validated slots rather than re-scanning it
 * once per process. This is a metadata check, not a PTE audit substitute. */
static bool native_accounting(void){
 if(!native_ready||!s865_executor_idle()||!native_arena||
    !runtime860||runtime860->dispatcher.registry!=pr_global()||
    runtime860->dispatcher.current!=-1)return false;
 unsigned used=0,total=0,count=0;
 if(!s844_native_count(native_arena,&used)||!native_session_storage()||!native_extent_binding()||!native_table_binding())return false;
 for(unsigned i=0;i<S846_ROOT_COUNT;++i){
  const struct rt862_bank_slot *slot=rt862_slot_const(&bank862,i);
  const struct s844_lease l=native_leases[i];
  const struct s846_extent e=native_extents[i];
  if(!slot->pid){
   if(l.pa||l.owner||l.generation||l.pages||e.code||e.data||e.stack||
      native_roots[i].ready)return false;
   continue;
  }
  const struct pr_entry *p=pr_find(pr_global(),slot->pid);
  if(!p||p->type!=PR_NATIVE_USER||
     (p->state!=PR_READY&&p->state!=PR_WAITING)||
     p->scheduler_handle!=slot->handle||p->page_root!=slot->root||
     !e.code||e.code>NAI75_CODE_PAGES||!e.data||e.data>NAI75_DATA_PAGES||
     !e.stack||e.stack>NAI75_STACK_PAGES||l.pages!=e.code+e.data+e.stack||
     !l.generation||l.owner!=S846_OWNER_A+i||
     l.pa<native_arena->base||l.pa-native_arena->base>=S844_BYTES||
     (l.pa&4095u)||p->resident_bytes!=(uint64_t)l.pages*4096u||
     !native_roots[i].ready)return false;
  const struct s844_lease live=native_arena->slots[(l.pa-native_arena->base)/4096u];
  if(live.pa!=l.pa||live.pages!=l.pages||live.owner!=l.owner||
     live.generation!=l.generation)return false;
  for(unsigned j=0;j<i;++j)if(rt862_slot_const(&bank862,j)->pid==slot->pid||
     (native_leases[j].generation&&native_leases[j].generation==l.generation))return false;
  total+=l.pages;++count;
 }
 return total==used&&count==pr_snapshot(pr_global(),0,0,true);
}
volatile uint8_t *s865_native_data_span(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,
                                        uint64_t va,size_t bytes){
 if(!native_ready||!bytes||va<S846_DATA||id>=S846_ROOT_COUNT||!runtime860||
    runtime860->dispatcher.current!=-1)return 0;
 /* Reject malformed spans before the costly tree audit. No authority is
  * inferred from this address calculation. */
 const struct s846_extent extent=native_extents[id];
 if(!extent.data||extent.data>STYLEOS_NATIVE_DATA_PAGES||bytes>(size_t)extent.data*4096u||
    va-S846_DATA>(size_t)extent.data*4096u-bytes)return 0;
 const struct pr_entry *caller=pr_find(pr_global(),pid);
 const struct s844_lease lease=native_leases[id];
 if(!caller||caller->state!=PR_READY||caller->scheduler_handle!=gen||caller->page_root!=root||
    rt862_slot_const(&bank862,id)->pid!=pid||rt862_slot_const(&bank862,id)->handle!=gen||rt862_slot_const(&bank862,id)->root!=root||
    !native_roots[id].ready||native_roots[id].built.root!=root||
    lease.generation!=gen||lease.owner!=S846_OWNER_A+id||!native_audit(0))return 0;
 /* The audit verifies every PTE and all live leases; never dereference
  * the user VA. Only the caller's private RW/NX span may be aliased. */
 return (volatile uint8_t *)(uintptr_t)s875_data_pa(native_arena,lease,extent,va,bytes);
}
bool s865_native_copy_data(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,
                           uint64_t va,void *out,size_t bytes){
 if(!out)return false;
 const volatile uint8_t *src=s865_native_data_span(id,pid,gen,root,va,bytes);
 if(!src)return false;
 uint8_t *dst=out;
 for(size_t i=0;i<bytes;++i)dst[i]=src[i];
 return true;
}
static bool native_release(void *unused,unsigned id,uint64_t root,uint64_t generation){
 (void)unused;
 if(id>=S846_ROOT_COUNT||!native_audit(0)||native_roots[id].built.root!=root||
    native_leases[id].generation!=generation||!s844_lease_live(native_arena,native_leases[id]))return false;
 struct s844_lease lease=native_leases[id];
 native_wipe(&native_roots[id],sizeof native_roots[id]);
 native_tables_release(id);
 if(!s844_release(native_arena,lease.owner,lease))return false;
 native_wipe(&native_leases[id],sizeof native_leases[id]);
 native_wipe(&native_extents[id],sizeof native_extents[id]);
 return native_audit(0);
}
/* No session backing is accessed by a child root. Only the safe-root
 * supervisor allocates/retires it, never a syscall-selected address. */
static bool session_alloc_context(void *ctx){
 return ctx==native_arena&&native_ready&&runtime860&&runtime860->dispatcher.current==-1&&
        read_cr3()==composed.built.root&&!(flags()&0x200);
}
static void *session_allocate(void *ctx,size_t n){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 return session_alloc_context(ctx)?s132_pool_session_allocate(n):0;
#else
 return session_alloc_context(ctx)?s844_session_allocate(ctx,n):0;
#endif
}
static bool session_resize(void *ctx,void *p,size_t old,size_t n){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 return session_alloc_context(ctx)&&s132_pool_session_resize(p,old,n);
#else
 return session_alloc_context(ctx)&&s844_session_resize(ctx,p,old,n);
#endif
}
static void session_release(void *ctx,void *p,size_t n){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(!session_alloc_context(ctx)||!s132_pool_session_release(p,n))fail("session-storage-release");
#else
 if(!session_alloc_context(ctx)||!s844_session_release(ctx,p,n))fail("session-storage-release");
#endif
}
static bool native_boot(struct pg_experiment *p,const struct s842_cache *cache,const struct s846_guard *guard,struct s844_arena *arena){
 if(native_ready||!p||!p->evidence||!cache||!guard||!arena||!base861)return false;
 native_arena=arena;native_evidence=p->evidence;native_guard=*guard;native_cache=*cache;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!s132_pool_runtime_bind())return false;
#ifdef STYLEOS_LIVE_VOLUME_39
 if(!s132_pool_approval_bind(&approved104))return false;
#endif
 arch_puts("STYLEOS PM132 DYNAMIC SERVICES BOUND\n");
#endif
 if(!native_audit(0)||!s865_executor_boot(composed.built.root,base861->lapic,native_audit,0))return false;
 native_ready=true;
 if(usr_set_allocator((struct usr_runtime *)usr_global(),(struct usr_allocator){arena,session_allocate,session_release,session_resize})!=USR_OK||!native_audit(0))return false;
 arch_puts("STYLEOS NATIVE RUNTIME READY");field("slots",S846_ROOT_COUNT);field("pages",S844_PAGES);field("root",read_cr3());arch_putc('\n');
 return true;
}
enum ps_status s865_native_launch(const struct rt865_launch_request *request,uint32_t *pid){
 if(!request||!pid)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 if(pr_global()->change_serial>UINT64_MAX-128u)return PS_EXHAUSTED;
 unsigned id=0;
 while(id<S846_ROOT_COUNT&&native_leases[id].generation)++id;
 if(id==S846_ROOT_COUNT)return PS_FULL;
 if(!s844_acquire(native_arena,S846_OWNER_A+id,3,&native_leases[id]))return PS_FULL;
 native_extents[id]=(struct s846_extent){.code=1,.data=1,.stack=1};
 if(!native_tables_acquire(id)){
  if(!s844_release(native_arena,native_leases[id].owner,native_leases[id]))fail("132-root-memory-rollback");
  native_wipe(&native_leases[id],sizeof native_leases[id]);
  native_wipe(&native_extents[id],sizeof native_extents[id]);
  if(!native_audit(0))fail("132-root-memory-audit");
  return PS_FULL;
 }
 if(!native_build_root(id)){
  native_wipe(&native_roots[id],sizeof native_roots[id]);
  native_tables_release(id);
  if(!s844_release(native_arena,native_leases[id].owner,native_leases[id]))fail("native-build-rollback");
  native_wipe(&native_leases[id],sizeof native_leases[id]);
  native_wipe(&native_extents[id],sizeof native_extents[id]);
  if(!native_audit(0))fail("native-build-audit");
  return PS_EVIDENCE;
 }
 struct nte_loaded image={0};uint32_t assigned=0;
 enum ps_status result=s865_executor_launch(id,&native_roots[id],native_arena,&native_leases[id],request,
    native_scratch,sizeof native_scratch,native_audit,0,&image,&assigned);
 if(result!=PS_OK){
  if(!native_release(0,id,native_roots[id].built.root,native_leases[id].generation))fail("native-launch-rollback");
  return result;
 }
 if(pr_account(pr_global(),assigned,native_leases[id].generation,0,3*4096)!=PR_OK||
    !s865_executor_idle()||!native_audit(0))fail("native-launch-publish");
 *pid=assigned;
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 arch_puts("STYLEOS NATIVE ADMIT");field("slot",id);field("pid",assigned);field("gen",native_leases[id].generation);field("root",native_roots[id].built.root);field("entry",image.entry);arch_putc('\n');
 arch_puts("STYLEOS NATIVE LEASE");field("pid",assigned);field("gen",native_leases[id].generation);field("pa",native_leases[id].pa);field("pages",native_leases[id].pages);arch_putc('\n');
#endif
 return PS_OK;
}
/* Common detached allocation rollback. No process has been published and
 * no FP binding remains. The arena release scrubs every acquired page. */
static void native_discard_image(unsigned id){
 native_wipe(&native_roots[id],sizeof native_roots[id]);
 native_tables_release(id);
 if(!s844_release(native_arena,native_leases[id].owner,native_leases[id]))
    fail("875-image-discard");
 native_wipe(&native_leases[id],sizeof native_leases[id]);
 native_wipe(&native_extents[id],sizeof native_extents[id]);
 if(!native_audit(0))fail("875-image-discard-audit");
}
enum ps_status s875_native_launch_image(const uint8_t *elf,size_t bytes,const uint8_t hash[32],
 unsigned stack,const char *name,uint32_t *pid){
 if(!elf||!hash||!name||!pid||(uintptr_t)pid%_Alignof(uint32_t))return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 if(pr_global()->change_serial>UINT64_MAX-128u)return PS_EXHAUSTED;
 /* Copy the bounded name before any allocation. Source and output are
  * trusted supervisor objects, not user pointers. Reject arena aliasing
  * before zero-on-acquire can change even a vacant source span. */
 char label[PR_LABEL_BYTES]={0};
 unsigned n=0;for(;n<sizeof label&&name[n];++n)label[n]=name[n];
 if(!n||n==sizeof label)return PS_ARGUMENT;
 const uintptr_t start=(uintptr_t)elf,hp=(uintptr_t)hash,op=(uintptr_t)pid;
 const uint64_t lo=native_arena->base,hi=lo+S844_BYTES;
 if(!bytes||bytes>NAI75_MAX_ELF||bytes>UINTPTR_MAX-start||32u>UINTPTR_MAX-hp||
    sizeof *pid>UINTPTR_MAX-op||
    (start<hi&&lo<start+bytes)||(hp<hi&&lo<hp+32u)||(op<hi&&lo<op+sizeof *pid)||
    (op<start+bytes&&start<op+sizeof *pid)||(op<hp+32u&&hp<op+sizeof *pid))
    return PS_ARGUMENT;
 struct nai75_layout plan={0},staged={0};
 if(nai75_inspect(elf,bytes,hash,stack,&plan)!=NTE_OK)return PS_EVIDENCE;
 unsigned id=0;while(id<S846_ROOT_COUNT&&native_leases[id].generation)++id;
 if(id==S846_ROOT_COUNT)return PS_FULL;
 if(!s844_acquire(native_arena,S846_OWNER_A+id,plan.total_pages,&native_leases[id]))
    return PS_FULL;
 native_extents[id]=(struct s846_extent){.code=plan.code_pages,.data=plan.data_pages,.stack=plan.stack_pages};
 if(!native_tables_acquire(id)){native_discard_image(id);return PS_FULL;}
 if(nai75_stage(native_arena,native_leases[id],elf,bytes,hash,stack,&staged)!=NTE_OK||
    staged.entry!=plan.entry||staged.code_pages!=plan.code_pages||
    staged.data_pages!=plan.data_pages||staged.stack_pages!=plan.stack_pages||
    staged.total_pages!=plan.total_pages||
    !native_build_root(id)||
    !native_audit(0)){
    native_discard_image(id);return PS_EVIDENCE;
 }
 uint32_t assigned=0;
 enum ps_status status=s875_executor_admit(id,&native_roots[id],native_arena,
    &native_leases[id],&staged,label,native_audit,0,&assigned);
 if(status!=PS_OK){native_discard_image(id);return status;}
 if(pr_account(pr_global(),assigned,native_leases[id].generation,0,
               (uint64_t)native_leases[id].pages*4096u)!=PR_OK||
    !s865_executor_idle()||!native_audit(0))fail("875-image-publish");
 *pid=assigned;
 return PS_OK;
}
enum ps_status s865_native_stop(uint32_t pid,uint64_t generation,bool authorized){
 if(!authorized||!pid||!generation)return PS_EVIDENCE;
 if(!native_ready||!s865_executor_idle()||runtime860->dispatcher.current!=-1)
  return PS_STATE;
 if(!native_audit(0))return PS_EVIDENCE;
 unsigned id=0;
 while(id<S846_ROOT_COUNT&&rt862_slot_const(&bank862,id)->pid!=pid)++id;
 if(id==S846_ROOT_COUNT||rt862_slot_const(&bank862,id)->handle!=generation||
    native_leases[id].generation!=generation||
    !s844_lease_live(native_arena,native_leases[id])||
    rt862_slot_const(&bank862,id)->root!=native_roots[id].built.root)return PS_EVIDENCE;
 return s865_executor_stop(id,pid,generation,native_roots[id].built.root,
                           authorized,native_audit,native_release,0);
}
#endif /* legacy native execution */
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
static unsigned window_launch_fault;
#define WINDOW_LAUNCH_FAULT(step) (window_launch_fault==(step))
#else
#define WINDOW_LAUNCH_FAULT(step) false
#endif
static enum ps_status launch_window_image103(const struct rt865_launch_request *request,
 const uint8_t *elf,size_t bytes,const uint8_t *hash,
 uint32_t session,const char *title,struct ws_bounds bounds,struct s865_window_launch *out){
 if((!request&&!elf)||(request&&elf)||!out||!title||!session)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 struct usr_runtime *u=(struct usr_runtime *)usr_global();
 struct nwc_service *n=(struct nwc_service *)nwc_global();
 struct ws_service *w=ws_global();
 struct pr_table *registry=pr_global();
 if(!u||!n||!u->ready||!n->ready||u->processes!=registry||u->windows!=w||
    n->registry!=registry||n->windows!=w||n->sessions!=u)return PS_STATE;
 const struct usr_session *s=usr_find(u,session);
 if(!s||s->state!=USR_ACTIVE||u->selected_session!=session)return PS_EVIDENCE;
 if(bounds.width<=0||bounds.height<=0||bounds.width>8192||bounds.height>8192||
    bounds.x < -8192||bounds.x>8192||bounds.y < -8192||bounds.y>8192)return PS_ARGUMENT;
 unsigned len=0;
 while(len<WS_TITLE_BYTES&&title[len]){
  unsigned char c=(unsigned char)title[len++];
  if(c<0x20||c==0x7f)return PS_ARGUMENT;
 }
 if(!len||len==WS_TITLE_BYTES)return PS_ARGUMENT;
 if(!w->next_id||w->next_id==UINT32_MAX)return PS_EXHAUSTED;
 if((!kr132_enabled(&n->dynamic_ports)&&nwc_port_count(n)>=nwc_capacity(n))||
    (!kr132_enabled(&w->dynamic_windows)&&ws_snapshot(w,0,0)>=ws_capacity(w)))return PS_FULL;
 uint32_t pid=0,win=0;
 enum ps_status status=elf?s875_native_launch_image(elf,bytes,hash,
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  0,
#else
  1,
#endif
  title,&pid):s865_native_launch(request,&pid);
 if(status!=PS_OK)return status;
 const struct pr_entry *entry=pr_find(registry,pid);
 if(!entry||entry->state!=PR_READY||!entry->scheduler_handle)fail("native-window-launch-owner");
 const uint64_t gen=entry->scheduler_handle,root=entry->page_root;
 if(WINDOW_LAUNCH_FAULT(1)||usr_bind(u,session,pid,gen)!=USR_OK||
    WINDOW_LAUNCH_FAULT(2)||ws_open_app(w,registry,pid,title,bounds,&win)!=WS_OK||
    WINDOW_LAUNCH_FAULT(3)||nwc_claim(n,pid,gen,root,win)!=NWC_OK||
    WINDOW_LAUNCH_FAULT(4)){
  if(s865_native_stop(pid,gen,true)!=PS_OK||pr_find(registry,pid)||
     (win&&ws_find(w,win))||!native_audit(0))fail("native-window-launch-rollback");
  return PS_EVIDENCE;
 }
 if(!s865_executor_idle()||!native_audit(0))fail("native-window-launch-publish");
 *out=(struct s865_window_launch){pid,win};
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 arch_puts("STYLEOS NATIVE WINDOW-LAUNCH");field("pid",pid);field("gen",gen);
 field("root",root);field("session",session);field("window",win);arch_putc('\n');
#endif
 return PS_OK;
}
enum ps_status s865_native_launch_window(const struct rt865_launch_request *request,
 uint32_t session,const char *title,struct ws_bounds bounds,struct s865_window_launch *out){
 return launch_window_image103(request,0,0,0,session,title,bounds,out);
}
enum ps_status s865_native_launch_tea(const uint8_t *package,size_t bytes,
 const struct nts_pin *pin,uint32_t session,const char *title,
 struct ws_bounds bounds,struct s865_window_launch *out)
{
 if(!package||!pin||!out||!title||!session||bytes!=pin->package_bytes||
    !styleos_package_size_valid(bytes)||!pin->package_sha||!pin->elf_sha||
    !pin->manifest||!pin->manifest_bytes||pin->manifest_bytes>4096u)
  return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 struct ntp_payload view={0};
 if(ntp105_open(package,bytes,pin->package_sha,pin->elf_sha,pin->manifest,
             pin->manifest_bytes,&view)!=NTP_OK)return PS_EVIDENCE;
 if(view.elf_bytes<120u||!styleos_elf_size_valid(view.elf_bytes))return PS_EVIDENCE;
 /* The audited expanded image path validates the exact two PT_LOAD
  * layout and all page limits, without the legacy sector scratch cap. */
 if((view.elf[56]==2
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
     ||view.elf[56]==3
#endif
    )&&view.elf[57]==0)
  return launch_window_image103(0,view.elf,view.elf_bytes,pin->elf_sha,session,title,bounds,out);
 if(view.elf_bytes>8192u)return PS_EVIDENCE;
 struct rt865_launch_request request={0};
 unsigned i=0;
 for(;i<sizeof request.name&&title[i];++i){
  unsigned char c=(unsigned char)title[i];
  if(c<0x20||c==0x7f)return PS_ARGUMENT;
  request.name[i]=title[i];
 }
 if(!i||i==sizeof request.name)return PS_ARGUMENT;
 request.source=(struct s865_image_source){.read=ntp_elf_sector,.opaque=&view,
  .lba=0,.sectors=(uint32_t)((view.elf_bytes+511u)/512u),.bytes=(uint32_t)view.elf_bytes};
 for(i=0;i<32;++i)request.source.sha256[i]=pin->elf_sha[i];
 /* Existing audited launch rechecks ELF rights and digest, then binds
  * session, window and port before any dispatch. The stack view is never
  * retained by the scheduler or published into user memory. */
 return s865_native_launch_window(&request,session,title,bounds,out);
}
#undef WINDOW_LAUNCH_FAULT
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
bool s865_native_probe_window_rollback(const struct rt865_launch_request *request,uint32_t session){
 unsigned used=0;
 const struct usr_runtime *u=usr_global();
 const struct nwc_service *n=nwc_global();
 struct ws_service *w=ws_global();
 if(!request||!u||!n||!native_audit(0)||!s865_executor_idle()||window_launch_fault||
    pr_snapshot(pr_global(),0,0,true)||ws_snapshot(w,0,0)||nwc_port_count(n)||
    !s844_count(native_arena,&used)||used)return false;
 uint64_t dispatches=runtime860->dispatcher.dispatches;
 arch_puts("STYLEOS NATIVE ROLLBACK-BEGIN");field("dispatches",dispatches);arch_putc('\n');
 for(unsigned phase=1;phase<=4;++phase){
  struct s865_window_launch out={0xabcdef,0x123456};
  uint64_t next=native_arena->next;
  uint32_t next_win=w->next_id;
  window_launch_fault=phase;
  enum ps_status status=s865_native_launch_window(request,session,"Rollback probe",(struct ws_bounds){0,0,160,120},&out);
  window_launch_fault=0;
  if(status!=PS_EVIDENCE||out.pid!=0xabcdef||out.window!=0x123456||
     !s865_executor_idle()||!native_audit(0)||!s844_count(native_arena,&used)||used||
     native_arena->next!=next+1||w->next_id!=next_win+(phase>=3?1u:0u)||
     runtime860->dispatcher.dispatches!=dispatches||pr_snapshot(pr_global(),0,0,true)||
     ws_snapshot(w,0,0)||nwc_port_count(n))return false;
  for(unsigned i=0;i<usr_owner_capacity(u);++i)
   if(usr_owner_records_const(u)[i].pid||usr_owner_records_const(u)[i].session_id||usr_owner_records_const(u)[i].scheduler_handle)return false;
  const volatile uint8_t *pages=(const volatile uint8_t *)(uintptr_t)native_arena->base;
  for(size_t i=0;i<3u*4096u;++i)if(pages[i])return false;
  arch_puts("STYLEOS NATIVE ROLLBACK-PHASE");field("phase",phase);
  field("used",used);field("resident",pr_snapshot(pr_global(),0,0,true));
  field("windows",ws_snapshot(w,0,0));field("ports",nwc_port_count(n));
  field("dispatches",dispatches);arch_putc('\n');
 }
 arch_puts("STYLEOS NATIVE ROLLBACK-END");field("dispatches",dispatches);arch_putc('\n');
 return true;
}
#endif
enum ps_status s865_native_stop_selected(uint32_t pid){
 if(!native_ready||!s865_executor_idle()||runtime860->dispatcher.current!=-1)return PS_STATE;
 if(!native_audit(0))return PS_EVIDENCE;
 const struct pr_table *p=runtime860->dispatcher.registry;
 if(p!=pr_global()||pi_can_request_end(p,pid)!=PI_TARGET_ELIGIBLE)return PS_EVIDENCE;
 const struct pr_entry *e=pr_find(p,pid);
 if(!e||(e->state!=PR_READY&&e->state!=PR_WAITING))return PS_STATE;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 struct usr_principal principal;
 if(usr_resolve_principal(usr_global(),pid,e->scheduler_handle,true,&principal)!=USR_OK)return PS_EVIDENCE;
#endif
 return s865_native_stop(pid,e->scheduler_handle,true);
}
enum pa_status s865_native_snapshot(const struct pa_request *q,struct pa_row *rows,
                                    size_t capacity,struct pa_reply *reply){
 /* Exact live per-process page accounting and full actual PTE audit
  * before publishing measurements. Never fabricate CPU percentages. */
 if(!native_accounting()||!native_audit(0))return PA_DENIED;
 enum pa_status r=dpr_supervisor_snapshot(runtime860,q,rows,capacity,reply);
 if(r==PA_OK||r==PA_TRUNCATED)reply->measurement_flags=PA_MEASURE_CPU_TICKS|PA_MEASURE_MEMORY_BYTES;
 return r;
}
enum pa_status s865_native_snapshot_page(const struct pa_request *q,size_t offset,struct pa_row *rows,
 size_t capacity,struct pa_reply *reply,uint64_t *bytes){
 if(!native_accounting()||!native_audit(0))return PA_DENIED;
 enum pa_status r=pa_read_supervisor_page(runtime860->dispatcher.registry,runtime860->windows,q,offset,rows,capacity,reply,bytes);
 if(r==PA_OK||r==PA_TRUNCATED)reply->measurement_flags=PA_MEASURE_CPU_TICKS|PA_MEASURE_MEMORY_BYTES;
 return r;
}
static struct { uint32_t pid;uint64_t gen,root,epoch; } shell_controller;
static uint64_t shell_epoch,shell_redraw,shell_refresh_commit;
static bool shell_refresh_pending;
static unsigned shell_pending_key,shell_commit_action;
enum { SHELL_ATTEMPTS=3, SHELL_SLICE_LIMIT=32 };
static struct {
 struct rt865_launch_request request;
 bool configured,exhausted;
 unsigned attempts,delay,slices;
 uint32_t pid;
 uint64_t gen;
} shell_recovery;
static void shell_controller_reconcile(void){
 if(shell_controller.pid){
  const struct pr_entry *e=pr_find(pr_global(),shell_controller.pid);
  if(!e||e->scheduler_handle!=shell_controller.gen||e->page_root!=shell_controller.root||
     !pr_is_live(pr_global(),shell_controller.pid))
   native_wipe(&shell_controller,sizeof shell_controller);
 }
}
enum ps_status s865_shell_controller_launch(const struct rt865_launch_request *request,uint32_t *out){
 if(!request||!out)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 shell_controller_reconcile();
 if(shell_controller.pid)return PS_STATE;
 if(shell_epoch==UINT32_MAX)return PS_EXHAUSTED;
 uint32_t pid=0;
 enum ps_status status=s865_native_launch(request,&pid);
 if(status!=PS_OK)return status;
 const struct pr_entry *e=pr_find(pr_global(),pid);
 if(!e||e->state!=PR_READY||!e->scheduler_handle||!e->page_root)fail("shell-controller-admit");
 shell_controller.pid=pid;shell_controller.gen=e->scheduler_handle;
 shell_controller.root=e->page_root;shell_controller.epoch=++shell_epoch;
 *out=pid;
 arch_puts("STYLEOS NATIVE SHELL-CONTROLLER");field("pid",pid);field("gen",e->scheduler_handle);
 field("root",e->page_root);field("epoch",shell_epoch);arch_putc('\n');
 return PS_OK;
}
static bool shell_controller_auth(uint32_t pid,uint64_t gen,uint64_t root){
 if(!pid||!gen||!root||pid!=shell_controller.pid||gen!=shell_controller.gen||
    root!=shell_controller.root||!shell_controller.epoch||!native_audit(0))return false;
 const struct pr_entry *e=pr_find(pr_global(),pid);
 return e&&e->state==PR_READY&&e->scheduler_handle==gen&&e->page_root==root;
}
uint64_t s865_shell_controller_request(uint32_t pid,uint64_t gen,uint64_t root){
 if(!shell_controller_auth(pid,gen,root))return 0;
 shell_redraw=shell_controller.epoch;return shell_redraw;
}
enum ps_status s865_shell_configure_recovery(const struct rt865_launch_request *request){
 if(!request||!request->source.read)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 if(shell_recovery.configured||shell_controller.pid||shell_refresh_commit)return PS_STATE;
 shell_recovery.request=*request;shell_recovery.configured=true;
 return PS_OK;
}
bool s865_shell_recovery_busy(void){return shell_recovery.configured&&!shell_recovery.exhausted&&(shell_refresh_pending||shell_recovery.pid);}
bool s865_shell_recovery_exhausted(void){return shell_recovery.exhausted;}
static bool shell_submit_key(unsigned key){
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return false;
 shell_controller_reconcile();
 if(shell_recovery.exhausted)return true;
 if(!shell_controller.pid&&!shell_recovery.configured){
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
  if(!s865_native_shell_probe_available())return false;
#else
  return false;
#endif
 }
 if(!shell_refresh_pending&&!shell_refresh_commit){
  shell_recovery.attempts=0;shell_recovery.delay=0;
  shell_refresh_pending=true;shell_pending_key=key;
  arch_puts("STYLEOS NATIVE SHELL-SUBMIT");field("key",key);arch_putc('\n');
 }
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 if(!shell_controller.pid&&!shell_recovery.configured)s865_native_request_shell_gap();
#endif
 return true;
}
bool s865_shell_submit_refresh(void){return shell_submit_key(0x44);}
bool s865_shell_submit_command(unsigned key){
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 (void)key;return false;
#else
 if(key!=0x3e&&key!=0x42&&!(key>=0x101&&key<=0x17e)&&key!=0x200&&key!=0x201&&!(key>=0x301&&key<=0x30c))return false;
 return shell_submit_key(key);
#endif
}
bool s865_shell_command_waiting(void){
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 return !shell_recovery.exhausted&&((shell_refresh_pending&&shell_pending_key!=0x44)||
   (shell_refresh_commit&&shell_commit_action!=1));
#else
 return !shell_recovery.exhausted&&(shell_refresh_pending||shell_refresh_commit);
#endif
}
uint64_t s865_shell_controller_event(uint32_t pid,uint64_t gen,uint64_t root){
 if(!shell_controller_auth(pid,gen,root)||!shell_refresh_pending)return 0;
 return (shell_controller.epoch<<32)|shell_pending_key;
}
/* Kernel checks the scope of a decision, independently of ELF policy.
 * The target window and pointer coordinates stay in trusted view state. */
static unsigned shell_allowed_action(unsigned key){
 if(key==0x44)return 1;
 if(key==0x3e)return 2;
 if(key==0x42)return 3;
 if(key>=0x101&&key<0x12a)return 4;
 if(key>=0x12a&&key<0x154)return 5;
 if(key>=0x154&&key<0x17e)return 6;
 if(key==0x17e)return 7;
 if(key==0x200)return 6;
 if(key==0x201)return 8;
 if(key>=0x301&&key<=0x30c)return key-0x301+9;
 return 0;
}
uint64_t s865_shell_controller_decide(uint32_t pid,uint64_t gen,uint64_t root,uint64_t epoch,uint64_t action){
 if(!shell_controller_auth(pid,gen,root)||!shell_refresh_pending||shell_refresh_commit||
    epoch!=shell_controller.epoch||!action||action!=shell_allowed_action(shell_pending_key))return 0;
 shell_refresh_commit=epoch;shell_commit_action=(unsigned)action;
 shell_refresh_pending=false;shell_pending_key=0;return epoch;
}
uint64_t s865_shell_take_refresh(void){
 if(shell_commit_action!=1)return 0;
 uint64_t epoch=shell_refresh_commit;shell_refresh_commit=0;shell_commit_action=0;
 if(epoch){arch_puts("STYLEOS NATIVE SHELL-APPLY");field("epoch",epoch);arch_putc('\n');}
 return epoch;
}
unsigned s865_shell_take_command(void){
 if(!shell_refresh_commit||shell_commit_action<2||shell_recovery.pid)return 0;
 unsigned action=shell_commit_action;uint64_t epoch=shell_refresh_commit;
 shell_refresh_commit=0;shell_commit_action=0;
 arch_puts("STYLEOS NATIVE SHELL-ACTION");field("epoch",epoch);field("action",action);arch_putc('\n');
 return action;
}
uint64_t s865_shell_take_redraw(void){
 uint64_t epoch=shell_redraw;shell_redraw=0;
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
 if(epoch){arch_puts("STYLEOS NATIVE SHELL-REDRAW");field("epoch",epoch);arch_putc('\n');}
#endif
 return epoch;
}
/* Recovery policy is trusted and bounded; never re-enter a failed user
 * context. Retire a timed-out exact identity through the normal stop path.
 * A committed request does not need another instance. */
static void shell_recovery_tick(void){
 if(!shell_recovery.configured||shell_recovery.exhausted)return;
 if(shell_recovery.pid){
  if(!pr_find(pr_global(),shell_recovery.pid)){
   arch_puts("STYLEOS NATIVE SHELL-CONTROLLER-RETIRED");field("pid",shell_recovery.pid);
   field("epoch",shell_epoch);field("resident",pr_snapshot(pr_global(),0,0,true));arch_putc('\n');
   shell_recovery.pid=0;shell_recovery.gen=0;shell_recovery.slices=0;
   shell_recovery.delay=2u*shell_recovery.attempts;
  }else if(++shell_recovery.slices>=SHELL_SLICE_LIMIT){
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
   arch_puts("STYLEOS NATIVE SHELL-TIMEOUT");field("pid",shell_recovery.pid);
   field("gen",shell_recovery.gen);field("slices",shell_recovery.slices);
   field("dispatches",runtime860->dispatcher.dispatches);arch_putc('\n');
#endif
   if(s865_native_stop(shell_recovery.pid,shell_recovery.gen,true)!=PS_OK)fail("shell-recovery-timeout");
   shell_controller_reconcile();
   return;
  }else return;
 }
 if(!shell_refresh_pending)return;
 if(shell_recovery.delay){--shell_recovery.delay;return;}
 if(shell_recovery.attempts>=SHELL_ATTEMPTS){
  shell_recovery.exhausted=true;
  arch_puts("STYLEOS SHELL RECOVERY EXHAUSTED\n");return;
 }
 ++shell_recovery.attempts;
 uint32_t pid=0;
 enum ps_status status=s865_shell_controller_launch(&shell_recovery.request,&pid);
 if(status!=PS_OK){shell_recovery.delay=2u*shell_recovery.attempts;return;}
 shell_recovery.pid=pid;shell_recovery.gen=shell_controller.gen;shell_recovery.slices=0;
 arch_puts("STYLEOS NATIVE SHELL-RECOVERY");field("pid",pid);field("attempt",shell_recovery.attempts);
 field("dispatches",runtime860->dispatcher.dispatches);arch_putc('\n');
}
void s865_native_pump(void){
 if(!native_ready)fail("native-runtime-not-ready");
 shell_controller_reconcile();
 shell_recovery_tick();
#ifdef STYLEOS_LIVE_VOLUME_39
 /* Volume capability service has a lifetime independent of resident
  * applications. Reconcile even when there is no runnable process. */
 if(!s865_executor_idle())fail("native-file88-boundary");
 s88_native_file_reconcile();
 s90_native_file_pump();
#endif
 if(!pr_snapshot(pr_global(),0,0,true))return;
 s865_executor_poll(native_audit,native_release,0);
 shell_controller_reconcile();
 if(!pr_snapshot(pr_global(),0,0,true)){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(native_pm_pages()||native_bank132->capacity||!native_accounting())fail("132-native-empty");
#else
  unsigned used;
  if(!s844_count(native_arena,&used)||used||!native_audit(0))fail("native-empty");
#endif
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
  arch_puts("STYLEOS NATIVE EMPTY");field("used",used);field("dispatches",runtime860->dispatcher.dispatches);arch_putc('\n');
#endif
 }
}


#ifdef STYLEOS_NATIVE_PINNED_CATALOG
static bool shell_gap_requested;
void s865_native_request_shell_gap(void){
 if(pr_snapshot(pr_global(),0,0,true)==2)shell_gap_requested=true;
}
#endif
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
#include "shell_controller_66.h"
 #ifdef STYLEOS_CLEAN_INSTALLED_130
#include "system_explorer_131.h"
#else
#include "native_sample_69.h"
/* Immutable, individually approved preinstalled packages. No shared user
 * address spaces, mutable package bytes or retained stack reader state. */
struct sample69_entry {
 const uint8_t *package;
 size_t bytes;
 struct nts_pin pin;
 const char *name;
 struct ws_bounds bounds;
};
#define SAMPLE69(n,source,label,x,y) {source,sample69_##n##_bytes, \
 {sample69_##n##_pkg_hash,sample69_##n##_elf_hash,sample69_##n##_manifest, \
 sizeof sample69_##n##_manifest,sample69_##n##_bytes},label,{x,y,160,120}}
static const struct sample69_entry sample69_catalog[]={
 SAMPLE69(0,sample69_0_package,"Native-sample",80,80),
#ifdef STYLEOS_EXPLORER_APP_125
 SAMPLE69(1,0,"Explorer",80,80)
#else
 SAMPLE69(1,0,"Native-peer",280,80)
#endif
};
#undef SAMPLE69
#define SAMPLE69_COUNT (sizeof sample69_catalog/sizeof sample69_catalog[0])
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
#include <styleos/native_tea_registry_104.h>
#ifndef STYLEOS_DYNAMIC_RUNTIME_132
static struct ntr104_registry approved104;
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Keep the historical fixed external approval catalog separate from the
 * installed system Explorer lifetime records. */
#define SYSTEM_EXPLORER_FIRST (1u+NTR104_SLOTS)
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#define SAMPLE104_LIVE 1u /* legacy sample path is disabled in this profile */
#else
#define SAMPLE104_LIVE (SYSTEM_EXPLORER_FIRST+PR_MAX_PROCESSES)
#endif
#else
#define SAMPLE104_LIVE (1u+NTR104_SLOTS)
#endif
#else
#define SAMPLE104_LIVE SAMPLE69_COUNT
#endif
static struct s865_window_launch sample69_live[SAMPLE104_LIVE];
static uint32_t sample69_session;
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Exact backing is checked before use. Legacy profiles keep their original
 * storage; the installed dynamic profile has no per-session Explorer cap. */
static struct s865_window_launch *system_explorer_records(unsigned *capacity){
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 struct kr132_table *t=s132_pool_explorer_live_table();
 if(!t)fail("132-explorer-live-storage");
 *capacity=t->capacity;return t->data;
#else
 *capacity=SAMPLE104_LIVE-SYSTEM_EXPLORER_FIRST;
 return sample69_live+SYSTEM_EXPLORER_FIRST;
#endif
}
#endif
/* Explicitly opted-in immutable sample registry only. Other native callers
 * retain nonblocking INPUT semantics; no arbitrary binary opt-in by name. */
bool s865_sample_wait_allowed(uint32_t pid,uint64_t gen,uint64_t root){
 const struct pr_entry *e=pr_find(pr_global(),pid);
 if(!e||e->scheduler_handle!=gen||e->page_root!=root)return false;
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_DYNAMIC_RUNTIME_132)
 unsigned capacity=0;const struct s865_window_launch *live=system_explorer_records(&capacity);
 for(unsigned i=0;i<capacity;i++)if(live[i].pid==pid)return true;
 struct kr132_table *a=s132_pool_approval_live_table();
 if(!a)fail("132-approval-live-storage");
 const struct s865_window_launch *apps=a->data;
 for(unsigned i=0;i<a->capacity;i++)if(apps[i].pid==pid){
  const struct ntr104_record *record=ntr104_at(&approved104,i);
  return record&&record->wait_input;
 }
#endif
 for(unsigned i=0;i<SAMPLE104_LIVE;++i)
  if(sample69_live[i].pid==pid){
#ifdef STYLEOS_LIVE_VOLUME_39
#ifdef STYLEOS_CLEAN_INSTALLED_130
   if(i>=SYSTEM_EXPLORER_FIRST)return true;
#endif
   const struct ntr104_record *record=i?ntr104_at(&approved104,i-1):0;
   return i==0||(record&&record->wait_input);
#else
   return true;
#endif
  }
 return false;
}
#ifdef STYLEOS_LIVE_VOLUME_39
#include <styleos/native_tea_stylefs.h>
/* Only the mounted volume owner may resolve the exact file revision. */
bool s104_use_tea_file(const struct po64_row *,const struct ntr104_registry *,nts104_consumer,void *);
enum ntr104_status s104_register_native_package(const struct nts_pin *pin,const char *title,
 bool wait_input,unsigned *slot){
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return NTR104_INVALID;
 return ntr104_register(&approved104,pin,title,wait_input,slot);
}
#endif
/* Narrow legacy provisioned media extent, never a raw probe of StyleFS
 * volumes. The approved digest and exact size reside in the boot image.
 * Temporary package storage is bounded and scrubbed after use. */
#if defined(STYLEOS_PROVISIONED_STORAGE_864) && !defined(STYLEOS_LIVE_VOLUME_39) && !defined(STYLEOS_STYLEFS_MOUNT_RO) && !defined(STYLEOS_STYLEFS_MOUNT_RW) && !defined(STYLEOS_STYLEFS_DESKTOP_SCOPE) && !defined(STYLEOS_LBA48_BLOCK_19) && !defined(STYLEOS_WIDE_GUEST_20) && !defined(STYLEOS_PAGED_GUEST_34)
bool s863_disk_read(uint32_t,uint8_t[512]);
static uint8_t sample69_disk_package[NTP_MAX_PACKAGE];
#include "deep_drop_pins.h"
/* Optional external acceptance media. Both user programs are loaded through
 * the normal pinned package loader. No executable bytes are compiled in. */
#define DROP72_PIN(role) {drop72_##role##_pkg_hash,drop72_##role##_elf_hash, \
 drop72_##role##_manifest,sizeof drop72_##role##_manifest,drop72_##role##_bytes}
static const struct sample69_entry drop72_catalog[]={
 {0,drop72_source_bytes,DROP72_PIN(source),"Drop-source",{80,80,160,120}},
 {0,drop72_target_bytes,DROP72_PIN(target),"Drop-target",{280,80,160,120}}
};
#undef DROP72_PIN
static enum ps_status sample_disk_launch(unsigned index,struct s865_window_launch *out){
 const uint32_t lba=index?3000u:2960u;
 const struct sample69_entry *app=&drop72_catalog[index];
 uint8_t sector[512];uint32_t bytes=0;
 bool header=s863_disk_read(lba,sector);
 if(!header || ntp_disk_header(sector,app->pin.package_sha,&bytes)!=NTP_OK){
  app=&sample69_catalog[index];
  if(app->package)return s865_native_launch_tea(app->package,app->bytes,&app->pin,
      sample69_session,app->name,app->bounds,out);
  if(!header||ntp_disk_header(sector,app->pin.package_sha,&bytes)!=NTP_OK)return PS_EVIDENCE;
 }
 if(bytes!=app->bytes||bytes>NTP_MAX_PACKAGE)return PS_EVIDENCE;
 enum ps_status result=PS_EVIDENCE;
 for(uint32_t offset=0;offset<bytes;offset+=512u){
  if(!s863_disk_read(lba+1u+offset/512u,sector))goto done;
  uint32_t count=bytes-offset<512u?bytes-offset:512u;
  for(uint32_t j=0;j<count;++j)sample69_disk_package[offset+j]=sector[j];
 }
 result=s865_native_launch_tea(sample69_disk_package,bytes,&app->pin,sample69_session,
                               app->name,app->bounds,out);
 if(result==PS_OK){
  arch_puts(app==&drop72_catalog[index]?"STYLEOS DD72 DISK":"STYLEOS TEA69 DISK");
  field("bytes",bytes);field("sectors",1u+(bytes+511u)/512u);arch_putc('\n');
 }
done:
 native_wipe(sample69_disk_package,bytes);
 return result;
}
#endif
static bool sample69_session_ready(void){
 struct usr_runtime *u=(struct usr_runtime *)usr_global();
 if(!u||!u->ready)return false;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 sample69_session=s132_authenticated_session();
 return sample69_session!=0;
#else
 /* No login yet: local transient session, created only once. Never unlock
  * or substitute another user's selected session. */
 if(!u->selected_session){
  if(sample69_session||u->next_session!=1)return false;
  if(usr_create(u,1,&sample69_session)!=USR_OK||
     usr_select(u,sample69_session)!=USR_OK)return false;
 }
 return u->selected_session==sample69_session;
#endif
}
/* Count actual native leases, not VM RAM or estimated process sizes.
 * Kernel image, reserved tables, graphics and caches are outside this metric. */
/* Boot map is diagnostic: conventional candidates have NOT been granted
 * to a general allocator. Protected ranges may include MMIO and firmware.
 * Only report non-overlapping, independently attested image/arena extents. */
#ifndef STYLEOS_PM132_NATIVE_EXECUTOR
static void sample70_memory(unsigned phase,uint32_t pid,unsigned used){
 const struct boot_memory_map *m=native_evidence->map;
 struct boot_range image=native_evidence->live.image;
 const uint64_t mask=BOOT_MEMORY_PAGE-1;
 if(!m||image.end<=image.start||image.end>UINT64_MAX-mask||used>S844_PAGES||
    native_arena->base>UINT64_MAX-S844_BYTES)fail("sample70-memory-map");
 image.start&=~mask;image.end=(image.end+mask)&~mask;
 uint64_t arena_end=native_arena->base+S844_BYTES;
 if(image.start<arena_end&&native_arena->base<image.end)fail("sample70-memory-overlap");
 uint64_t candidates=0;
 if(m->nr_candidates>BOOT_MEMORY_RANGE_MAX)fail("sample70-memory-count");
 for(size_t i=0;i<m->nr_candidates;++i){
  struct boot_range x=m->candidates[i];
  if(x.end<=x.start||(x.start&mask)||(x.end&mask)||
     (i&&x.start<m->candidates[i-1].end)||
     candidates>UINT64_MAX-(x.end-x.start)||
     (x.start<image.end&&image.start<x.end)||
     (x.start<arena_end&&native_arena->base<x.end))fail("sample70-memory-candidates");
  candidates+=x.end-x.start;
 }
 arch_puts("STYLEOS TEA70 MEMORY");field("phase",phase);field("pid",pid);
 field("image",image.end-image.start);field("arena",S844_BYTES);
 field("leased",(uint64_t)used*BOOT_MEMORY_PAGE);
 field("arena-free",(uint64_t)(S844_PAGES-used)*BOOT_MEMORY_PAGE);
 field("ungranted",candidates);arch_putc('\n');
}
#endif
static void sample70_resources(unsigned phase,uint32_t pid){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const struct usr_runtime *u=usr_global();const struct nwc_service *ports=nwc_global();const struct ws_service *windows=ws_global();
 if(!u||!ports||!windows||!native_accounting())fail("132-native-resource-audit");
 unsigned owners=0;for(unsigned i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid)++owners;
 uint64_t pages=native_pm_pages();struct pm132_stats st;if(!s132_pool_native_stats(&st))fail("132-native-stats");
 arch_puts("STYLEOS TEA70 RESOURCES");field("phase",phase);field("pid",pid);field("resident",pr_snapshot(pr_global(),0,0,true));field("pages",pages);field("owners",owners);field("windows",ws_snapshot(windows,0,0));field("ports",nwc_port_count(ports));arch_putc('\n');
 arch_puts("STYLEOS PM132 NATIVE POOL");field("total",st.total);field("used",st.used);field("free",st.free);field("image-pages",pages);arch_putc('\n');
#else
 unsigned used=0,owners=0;
 const struct usr_runtime *u=usr_global();
 const struct nwc_service *ports=nwc_global();
 const struct ws_service *windows=ws_global();
 if(!u||!ports||!windows||!native_audit(0)||!s844_count(native_arena,&used))fail("sample70-resource-audit");
 size_t resident=pr_snapshot(pr_global(),0,0,true);
 for(unsigned i=0;i<usr_owner_capacity(u);++i)if(usr_owner_records_const(u)[i].pid)++owners;
 unsigned actual=0;
 for(unsigned i=0;i<S846_ROOT_COUNT;++i)if(native_leases[i].generation)actual+=native_leases[i].pages;
 unsigned native_used=0;
 if(!s844_native_count(native_arena,&native_used)||native_used!=actual)fail("sample70-page-account");
 arch_puts("STYLEOS TEA70 RESOURCES");field("phase",phase);field("pid",pid);
 field("resident",resident);field("pages",used);field("owners",owners);
 field("windows",ws_snapshot(windows,0,0));field("ports",nwc_port_count(ports));arch_putc('\n');
 sample70_memory(phase,pid,used);
#endif
}
static bool sample69_publish_receipt(struct s865_window_launch out){
 const struct pr_entry *e=pr_find(pr_global(),out.pid);
 if(!e||!e->scheduler_handle||!e->page_root)fail("sample69-owner");
 arch_puts("STYLEOS TEA69 LAUNCHED");field("pid",out.pid);field("gen",e->scheduler_handle);
 field("root",e->page_root);field("window",out.window);arch_putc('\n');
 sample70_resources(1,out.pid);return true;
}
#if !defined(STYLEOS_CLEAN_INSTALLED_130) || !defined(STYLEOS_DYNAMIC_RUNTIME_132)
static bool sample69_publish(unsigned index,struct s865_window_launch out){
 sample69_live[index]=out;return sample69_publish_receipt(out);
}
#endif
 #ifdef STYLEOS_CLEAN_INSTALLED_130
/* Exact system package, signed as part of this installed generation.
 * No filename-based admission or caller-supplied directory. */
static bool s865_system_explorer_owned(uint32_t pid,uint32_t sid,bool active){
 const struct usr_runtime *u=usr_global();const struct pr_entry *p=pr_find(pr_global(),pid);
 struct usr_principal principal;
 if(!u||!p||usr_resolve_principal(u,pid,p->scheduler_handle,active,&principal)!=USR_OK||principal.session_id!=sid)return false;
 unsigned capacity=0;const struct s865_window_launch *live=system_explorer_records(&capacity);
 for(unsigned i=0;i<capacity;i++)if(live[i].pid==pid){
  const struct ws_window *w=ws_find(ws_global(),live[i].window);
  return w&&w->owner_pid==pid;
 }
 return false;
}
bool s865_system_explorer_owner(uint32_t pid,uint32_t sid){return s865_system_explorer_owned(pid,sid,true);}
static uint32_t s865_launch_system_explorer_mode(bool another,const struct ws_bounds *restored,struct s865_window_launch *receipt){
 if(!native_ready||!s865_executor_idle()||!native_audit(0)||!sample69_session_ready())return 0;
 unsigned capacity=0;const struct s865_window_launch *records=system_explorer_records(&capacity);
 unsigned free_slot=capacity;bool existing=false;
 for(unsigned i=0;i<capacity;i++){
  struct s865_window_launch live=records[i];
  if(!live.pid){if(free_slot==capacity)free_slot=i;continue;}
  if(s865_system_explorer_owner(live.pid,sample69_session)){
   if(!another)return live.window;
   existing=true;
  }
 }
 /* Reserve metadata before admitting a process, never after. On OOM no
  * process, window, port or grant has been created. */
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 struct kr132_table *table=s132_pool_explorer_live_table();
 if(!table)fail("132-explorer-live-storage");
 if(free_slot==capacity&&!kr132_grow(table,sizeof(struct s865_window_launch)))return 0;
#else
 if(free_slot==capacity)return 0;
#endif
 const struct nts_pin pin={system_explorer_package_sha,system_explorer_elf_sha,
  system_explorer_manifest,sizeof system_explorer_manifest,sizeof system_explorer_package};
 struct s865_window_launch out={0};
 if(s865_native_launch_tea(system_explorer_package,sizeof system_explorer_package,&pin,sample69_session,
     "Explorer",restored?*restored:existing?(struct ws_bounds){240,160,640,400}:(struct ws_bounds){80,80,640,400},&out)!=PS_OK){
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
  kr132_reclaim(table,sizeof(struct s865_window_launch));
#endif
  return 0;
 }
 const struct pr_entry *p=pr_find(pr_global(),out.pid);
 if(!p)fail("system-explorer-owner");
 if(nwc_enable_keyboard_text((struct nwc_service *)nwc_global(),p->pid,p->scheduler_handle,p->page_root,out.window)!=NWC_OK||
    s113_explorer_offer(p->pid,p->scheduler_handle,p->page_root,1)!=PO64_OK||
    s120_explorer_allow_edit(p->pid,p->scheduler_handle,p->page_root)!=PO64_OK){
  if(s865_native_stop(p->pid,p->scheduler_handle,true)!=PS_OK||!native_audit(0))fail("system-explorer-retire");
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
  kr132_reclaim(table,sizeof(struct s865_window_launch));
#endif
  return 0;
 }
 arch_puts("STYLEOS SYSTEM EXPLORER GRANT");field("pid",p->pid);field("window",out.window);arch_putc('\n');
 /* Re-resolve the exact storage after admission and grant operations. */
 unsigned now=0;struct s865_window_launch *publish=system_explorer_records(&now);
 if(free_slot>=now||publish[free_slot].pid||publish[free_slot].window)fail("132-explorer-live-publish");
 publish[free_slot]=out;
 if(!sample69_publish_receipt(out))return 0;
 if(receipt)*receipt=out;
 return out.window;
}
uint32_t s865_launch_system_explorer(void){return s865_launch_system_explorer_mode(false,0,0);}
uint32_t s865_launch_system_explorer_new(void){return s865_launch_system_explorer_mode(true,0,0);}
uint32_t s865_launch_system_explorer_restored(struct ws_bounds b,struct s865_window_launch *out){return out?s865_launch_system_explorer_mode(true,&b,out):0;}
#endif
bool s865_launch_native_sample(void){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 return false;
#else
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return false;
 unsigned index=0;
 while(index<SAMPLE69_COUNT&&sample69_live[index].pid)++index;
 if(index==SAMPLE69_COUNT||!sample69_session_ready())return false;
 struct s865_window_launch out={0};
 enum ps_status status=PS_EVIDENCE;
#if defined(STYLEOS_PROVISIONED_STORAGE_864) && !defined(STYLEOS_LIVE_VOLUME_39) && !defined(STYLEOS_STYLEFS_MOUNT_RO) && !defined(STYLEOS_STYLEFS_MOUNT_RW) && !defined(STYLEOS_STYLEFS_DESKTOP_SCOPE) && !defined(STYLEOS_LBA48_BLOCK_19) && !defined(STYLEOS_WIDE_GUEST_20) && !defined(STYLEOS_PAGED_GUEST_34)
 status=sample_disk_launch(index,&out);
#else
 const struct sample69_entry *a=&sample69_catalog[index];
 if(a->package)status=s865_native_launch_tea(a->package,a->bytes,&a->pin,sample69_session,
    a->name,a->bounds,&out);
#endif
 if(status!=PS_OK)return false;
 return sample69_publish(index,out);
#endif
}
#ifdef STYLEOS_LIVE_VOLUME_39
struct sample69_file_launch {unsigned index;struct s865_window_launch out;};
static bool sample104_consume_file(void *opaque,const uint8_t *bytes,size_t size,unsigned slot){
 struct sample69_file_launch *c=opaque;
 struct nts_pin pin;
 const struct ntr104_record *a=ntr104_at(&approved104,slot);
 if(!a||!ntr104_pin(&approved104,slot,&pin)||!sample69_session_ready())return false;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 struct kr132_table *table=s132_pool_approval_live_table();
 if(!table)fail("132-approval-live-storage");
 while(slot>=table->capacity)if(!kr132_grow(table,sizeof(struct s865_window_launch))){
  kr132_reclaim(table,sizeof(struct s865_window_launch));return false;
 }
 if(((struct s865_window_launch*)table->data)[slot].pid)return false;
#else
 if(sample69_live[slot+1].pid)return false;
#endif
 /* Offset is a bounded visual cascade, not a catalog capacity. */
 struct ws_bounds bounds={280+(int)(slot%8)*24,80+(int)(slot%8)*24,160,120};
#if defined(STYLEOS_EXPLORER_APP_125) && !defined(STYLEOS_CLEAN_INSTALLED_130)
 /* Registry slot 0 is pinned to exact built Explorer bytes in this profile. */
 if(slot==0)bounds=(struct ws_bounds){80,80,640,400};
#endif
 if(s865_native_launch_tea(bytes,size,&pin,sample69_session,a->title,bounds,&c->out)!=PS_OK){
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
  kr132_reclaim(table,sizeof(struct s865_window_launch));
#endif
  return false;
 }
 c->index=slot+1;return true;
}
enum po64_status s106_install_tea_file(const struct po64_row *,const struct ntr104_registry *,uint64_t,unsigned *);
enum po64_status s106_resolve_tea_file(const struct ntr104_registry *,unsigned,uint64_t,struct po64_row *);
enum po64_status s106_install_approved(const struct po64_row *row,uint64_t apps_parent,unsigned *slot){
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PO64_BUSY;
 if(!sample69_session_ready())return PO64_DENIED;
 return s106_install_tea_file(row,&approved104,apps_parent,slot);
}
bool s865_launch_native_file(const struct po64_row *row){
 if(!row||row->entry.kind!=SD64_FILE||!styleos_package_size_valid(row->bytes)||
    !native_ready||!s865_executor_idle()||!native_audit(0))return false;
 struct sample69_file_launch c={0};
 if(!s104_use_tea_file(row,&approved104,sample104_consume_file,&c))return false;
 const unsigned index=c.index;
 arch_puts("STYLEOS TEA104 APPROVED");field("slot",index-1);field("pid",c.out.pid);arch_putc('\n');
/* Historical fixture privileges are never inferred from an external catalog slot in installed systems. */
#ifndef STYLEOS_CLEAN_INSTALLED_130
if(index==1){
#ifdef STYLEOS_FILE_PROBE_92
 /* Diagnostic package only: exact fixture file, granted after package
  * read completes and before first dispatch, no production auto grant. */
 const struct pr_entry *p=pr_find(pr_global(),c.out.pid);
 if(!p)fail("file92-owner");
 unsigned slot=0;
 while(slot<S846_ROOT_COUNT&&rt862_slot_const(&bank862,slot)->pid!=p->pid)++slot;
 uint64_t token=0;
 if(slot==S846_ROOT_COUNT||s92_file_probe_grant(p->pid,p->scheduler_handle,p->page_root,&token)!=PO64_OK)
  fail("file92-grant");
 if(s113_explorer_offer(p->pid,p->scheduler_handle,p->page_root,1)!=PO64_OK)
  fail("explorer114-grant");
 arch_puts("STYLEOS EXPLORER114 GRANT");field("pid",p->pid);arch_putc('\n');
 volatile uint8_t *dst=s865_native_data_span(slot,p->pid,p->scheduler_handle,p->page_root,S846_DATA+0x200,8);
 if(!dst)fail("file92-delivery");
 for(unsigned i=0;i<8;++i)dst[i]=(uint8_t)(token>>(8*i));
 arch_puts("STYLEOS FILE92 GRANT");field("pid",p->pid);field("token",token);arch_putc('\n');
#elif defined(STYLEOS_EXPLORER_APP_125)
 const struct pr_entry *p=pr_find(pr_global(),c.out.pid);
 if(!p)fail("explorer125-owner");
 /* No namespace write authority; trusted scope only after exact package
  * match and before the first user dispatch. On failure retire normally. */
 if(nwc_enable_keyboard_text((struct nwc_service *)nwc_global(),p->pid,p->scheduler_handle,p->page_root,c.out.window)!=NWC_OK||
    s113_explorer_offer(p->pid,p->scheduler_handle,p->page_root,1)!=PO64_OK
#ifdef STYLEOS_EXPLORER_EDIT_131
    ||s120_explorer_allow_edit(p->pid,p->scheduler_handle,p->page_root)!=PO64_OK
#endif
    ){
  if(s865_native_stop(p->pid,p->scheduler_handle,true)!=PS_OK||!native_audit(0))
   fail("explorer125-grant-rollback");
  return false;
 }
 arch_puts("STYLEOS EXPLORER125 GRANT");field("pid",p->pid);arch_putc('\n');
#ifdef STYLEOS_EXPLORER_EDIT_131
 arch_puts("STYLEOS EXPLORER131 EDIT GRANT");field("pid",p->pid);arch_putc('\n');
#endif
#elif defined(STYLEOS_EXPLORER_PROBE_121)
 const struct pr_entry *p=pr_find(pr_global(),c.out.pid);
 if(!p||s113_explorer_offer(p->pid,p->scheduler_handle,p->page_root,3)!=PO64_OK||
    s120_explorer_allow_edit(p->pid,p->scheduler_handle,p->page_root)!=PO64_OK)fail("explorer121-grant");
 arch_puts("STYLEOS EXPLORER121 GRANT");field("pid",p->pid);arch_putc('\n');
#elif defined(STYLEOS_FILE_PROBE_94)
 const struct pr_entry *p=pr_find(pr_global(),c.out.pid);
 if(!p||s94_file_probe_offer(p->pid,p->scheduler_handle,p->page_root)!=PO64_OK)
  fail("file94-offer");
 arch_puts("STYLEOS FILE94 OFFER");field("pid",p->pid);arch_putc('\n');
#elif defined(STYLEOS_FILE_PROBE_103)
 const struct pr_entry *p=pr_find(pr_global(),c.out.pid);
 if(!p||s103_file_probe_offer(p->pid,p->scheduler_handle,p->page_root)!=PO64_OK)
  fail("file103-offer");
 arch_puts("STYLEOS FILE103 OFFER");field("pid",p->pid);arch_putc('\n');
#endif
 }
#endif
 arch_puts("STYLEOS TEA69 STYLEFS");field("id",row->entry.target);
 field("revision",row->revision);field("bytes",row->bytes);arch_putc('\n');
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 struct kr132_table *table=s132_pool_approval_live_table();
 if(!table||!index||index-1>=table->capacity)fail("132-approval-live-publish");
 struct s865_window_launch *live=table->data;
 if(live[index-1].pid||live[index-1].window)fail("132-approval-live-publish");
 live[index-1]=c.out;return sample69_publish_receipt(c.out);
#else
 return sample69_publish(index,c.out);
#endif
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include <styleos/start_apps_132.h>
static enum po64_status s132_start_apps_parent(uint64_t *);
static enum po64_status s133_catalog_page(uint64_t,struct start132_app *,size_t,size_t *,bool *);
static bool s133_catalog_launch(const struct start132_app *);
static bool s133_catalog_remove(const struct start132_app *);
/* Page through approved packages actually installed in the selected profile.
 * Do not enumerate while drawing and do not infer trust from filenames. */
bool s132_start_apps_page(size_t offset,struct start132_app *out,size_t cap,size_t *count,bool *more){
 if(!out||!cap||!count||!more||cap>SIZE_MAX/sizeof *out||!native_ready||!s865_executor_idle()||!native_audit(0)||!sample69_session_ready())return false;
 *count=0;*more=false;uint64_t parent=0;
 enum po64_status rc=s132_start_apps_parent(&parent);
 if(rc!=PO64_OK&&rc!=PO64_END)return false;
 size_t skipped=0,used=0;const uint32_t sid=sample69_session;
 for(unsigned i=0;parent&&i<ntr104_capacity(&approved104);i++){
  const struct ntr104_record *record=ntr104_at(&approved104,i);if(!record)continue;
  struct po64_row row;rc=s106_resolve_tea_file(&approved104,i,parent,&row);
  if(rc==PO64_END)continue;
  if(rc!=PO64_OK)return false;
  if(skipped<offset){++skipped;continue;}
  if(used==cap){*more=true;break;}
  struct start132_app entry={.slot=i,.session=sid,.parent=parent,.id=row.entry.target,.revision=row.revision};
  for(size_t j=0;j<sizeof entry.title;j++)entry.title[j]=record->title[j];
  out[used++]=entry;
 }
 if(!*more){
  size_t local=0;rc=s133_catalog_page(offset-skipped,out+used,cap-used,&local,more);
  if(rc!=PO64_OK||local>cap-used)return false;
  used+=local;
 }
 if(s132_authenticated_session()!=sid)return false;
 *count=used;return true;
}
bool s132_start_app_launch(const struct start132_app *entry){
 if(!entry||!native_ready||!s865_executor_idle()||!native_audit(0)||!sample69_session_ready()||entry->session!=sample69_session)return false;
 if(entry->local)return s133_catalog_launch(entry);
 uint64_t parent=0;struct po64_row row;
 if(s132_start_apps_parent(&parent)!=PO64_OK||parent!=entry->parent||s106_resolve_tea_file(&approved104,entry->slot,parent,&row)!=PO64_OK||
    row.entry.target!=entry->id||row.revision!=entry->revision)return false;
 return s865_launch_native_file(&row);
}
bool s132_start_app_remove(const struct start132_app *entry){
 return entry&&entry->local&&native_ready&&s865_executor_idle()&&native_audit(0)&&sample69_session_ready()&&entry->session==sample69_session&&s133_catalog_remove(entry);
}
#endif
bool s106_launch_installed(unsigned slot,uint64_t apps_parent){
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return false;
 struct po64_row row;
 if(s106_resolve_tea_file(&approved104,slot,apps_parent,&row)!=PO64_OK)return false;
 return s865_launch_native_file(&row);
}
#endif
static void sample69_reconcile_record(struct s865_window_launch *a){
  if(!a->pid||pr_find(pr_global(),a->pid))return;
  const struct nwc_service *n=nwc_global();
  if(ws_find(ws_global(),a->window)||!n||!native_audit(0))fail("sample69-retire");
  for(unsigned j=0;j<nwc_capacity(n);++j)
   if(nwc_records_const(n)[j].window_id==a->window||nwc_records_const(n)[j].owner_pid==a->pid)
    fail("sample69-port-retire");
  arch_puts("STYLEOS TEA69 RETIRED");field("pid",a->pid);field("window",a->window);arch_putc('\n');
  sample70_resources(2,a->pid);
  *a=(struct s865_window_launch){0};
}
static void sample69_reconcile(void){
 for(unsigned i=0;i<SAMPLE104_LIVE;++i)sample69_reconcile_record(&sample69_live[i]);
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_DYNAMIC_RUNTIME_132)
 unsigned capacity=0;struct s865_window_launch *live=system_explorer_records(&capacity);
 for(unsigned i=0;i<capacity;i++)sample69_reconcile_record(&live[i]);
 struct kr132_table *table=s132_pool_explorer_live_table();
 if(!table)fail("132-explorer-live-storage");
 kr132_reclaim(table,sizeof(struct s865_window_launch));
 table=s132_pool_approval_live_table();if(!table)fail("132-approval-live-storage");
 live=table->data;capacity=table->capacity;
 for(unsigned i=0;i<capacity;i++)sample69_reconcile_record(&live[i]);
 kr132_reclaim(table,sizeof(struct s865_window_launch));
#endif
}
static bool shell66_read(void *opaque,uint32_t sector,uint8_t out[512]){
 if(opaque||!out||sector>=sizeof shell66_image/512u)return false;
 for(unsigned i=0;i<512;++i)out[i]=shell66_image[sector*512u+i];
 return true;
}
static bool shell66_register(void){
 struct rt865_launch_request request={.source={.read=shell66_read,
  .sectors=sizeof shell66_image/512u,.bytes=SHELL66_BYTES},.name="Shell controller"};
 for(unsigned i=0;i<32;++i)request.source.sha256[i]=shell66_hash[i];
 if(s865_shell_configure_recovery(&request)!=PS_OK)return false;
 arch_puts("STYLEOS SHELL PROVIDER READY\n");return true;
}
#endif
_Noreturn void s865_native_supervise(void (*shell_step)(void *),void *state){
 if(!native_ready||!shell_step||!state||!s865_executor_idle()||!native_audit(0))
  fail("native-supervisor-entry");
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
 if(!shell66_register())fail("shell-provider-register");
#ifdef STYLEOS_LIVE_VOLUME_39
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* The embedded system package is independently pinned. External
  * package registry remains empty until explicitly approved. */
 arch_puts("STYLEOS SYSTEM EXPLORER READY\n");
#else
 unsigned slot=0;
 if(s104_register_native_package(&sample69_catalog[1].pin,sample69_catalog[1].name,true,&slot)!=NTR104_OK||slot)
  fail("tea104-registry");
 arch_puts("STYLEOS TEA104 REGISTRY READY\n");
#endif
#endif
#endif
 for(;;){
  shell_step(state);
#ifdef STYLEOS_NATIVE_PINNED_CATALOG
  if(shell_gap_requested){
   shell_gap_requested=false;
   const unsigned slices=16;
   uint64_t start=runtime860->dispatcher.dispatches;
   arch_puts("STYLEOS NATIVE SHELL-GAP-BEGIN");field("dispatches",start);arch_putc('\n');
   for(unsigned i=0;i<slices;++i)s865_native_pump();
   arch_puts("STYLEOS NATIVE SHELL-GAP-END");field("dispatches",runtime860->dispatcher.dispatches);arch_putc('\n');
   if(!s865_native_probe_shell_controller())fail("shell-controller-probe");
  }
#endif
  s865_native_pump();
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
  sample69_reconcile();
#endif
  for(unsigned i=0;i<64;++i)__asm__ volatile("pause");
 }
}
