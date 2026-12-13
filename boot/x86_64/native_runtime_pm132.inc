/* Installed runtime: single safe-root owner of PM132 images and roots.
 * No fixed process slot array or historical S844 firmware reservation. */
#include <styleos/native_vm_134.h>
static struct nr132_bank *native_bank132;
static uint8_t native_scratch[8192];
static bool native_pm_present(size_t id){return id<native_bank132->capacity&&native_bank132->records[id].root.ready;}
static size_t native_pm_capacity(void){size_t a=native_bank132->capacity,b=rt862_capacity(&bank862);return a>b?a:b;}
static bool native_pm_apart(uint64_t a,uint64_t n,uint64_t b,uint64_t m){
 return a&&b&&n&&m&&n<=UINT64_MAX-a&&m<=UINT64_MAX-b&&(a+n<=b||b+m<=a);
}
static bool native_pm_cross(const struct nr132_root *r){
 const struct pg_plan *p=&r->root.plan,*d=&composed.plan;
 const struct pg_mapping *g=&composed.gop.mapping;
 if(!native_pm_apart(p->tables_pa,p->capacity*4096u,d->tables_pa,d->capacity*4096u)||
    !native_pm_apart((uintptr_t)p->tables,p->capacity*4096u,(uintptr_t)d->tables,d->capacity*4096u))return false;
 for(size_t j=0;j<pg_plan_count(p);j++){
  const struct pg_mapping *m=pg_plan_map(p,j);
  if(!native_pm_apart(g->pa,g->bytes,m->pa,m->bytes)||!native_pm_apart(g->va,g->bytes,m->va,m->bytes))return false;
 }
 return true;
}
static bool native_session_storage(void){
 const struct usr_runtime *u=usr_global();
 if(!u||!u->sessions||u->session_capacity>SIZE_MAX/sizeof(*u->sessions))return false;
 return u->sessions==u->inline_sessions?s132_pool_session_matches(0,0):
  s132_pool_session_matches(u->sessions,u->session_capacity*sizeof(*u->sessions));
}
static bool native_audit(void *unused){
 (void)unused;
 if(!native_evidence||!native_bank132||read_cr3()!=composed.built.root||(flags()&0x200)||
    !same_cache(&native_cache)||!native_session_storage()||!s132_pool_runtime_matches()||
    !s132_pool_native_matches(native_bank132)||
    native_bank132->backing->vm->excluded.start!=composed.gop.mapping.va||
    native_bank132->backing->vm->excluded.end!=composed.gop.mapping.va+composed.gop.mapping.bytes||
    !s850_desktop_audit_frozen_861(base861,&native_cache,&frozen861,native_evidence,&native_guard,&composed)||
    !nr132_bank_audit(native_bank132,base861,&native_cache,&native_guard)||native_pm_capacity()>INT32_MAX)return false;
 for(unsigned i=0;i<native_pm_capacity();i++){
  const struct rt862_bank_slot *slot=rt862_slot_const(&bank862,i);
  if(!native_pm_present(i)){
   if(slot->pid){S865_PROCESS_READ(p,pr_global(),slot->pid);if(!p||(p->state!=PR_EXITED&&p->state!=PR_FAULTED))return false;}
   continue;
  }
  struct nr132_root r;
  if(!nr132_bank_copy_audited(native_bank132,i,&r)||!native_pm_cross(&r))return false;
  if(slot->pid){
   struct s846_extent e=rt862_extent(&bank862,i);
   if(slot->handle!=r.backing.image.generation||slot->root!=r.root.built.root||
      !s846_same_extent(e,r.extent))return false;
   if(slot->exec_stack_base||slot->exec_stack_pages){
    struct s846_extent x=rt862_exec_extent(&bank862,i);
    if(!s846_extent_valid(x)||!vm134_buffer(native_bank132->backing->vm,&r.root.plan,slot->handle,s846_stack(x),0,(size_t)x.stack*S846_PAGE,true))return false;
   }
  }
 }
 return true;
}
static bool native_accounting(void){
 if(!native_ready||!s865_executor_idle()||!runtime860||runtime860->dispatcher.registry!=pr_global()||
    runtime860->dispatcher.current!=-1||!native_audit(0))return false;
 size_t count=0;
 for(unsigned i=0;i<native_pm_capacity();i++){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,i);
  if(!native_pm_present(i)){if(s->pid)return false;continue;}
  struct nr132_root r;
  if(!s->pid||!nr132_bank_copy_audited(native_bank132,i,&r))return false;
  S865_PROCESS_READ(p,pr_global(),s->pid);
  if(!p||p->type!=PR_NATIVE_USER||(p->state!=PR_READY&&p->state!=PR_WAITING)||
     p->scheduler_handle!=s->handle||p->page_root!=s->root||p->resident_bytes!=(uint64_t)r.backing.image.pages*4096u+vm134_resident(native_bank132->backing->vm,s->root,s->handle))return false;
  ++count;
 }
 return count==pr_snapshot(pr_global(),0,0,true);
}
uint64_t s865_vm_resident(unsigned id,uint64_t root,uint64_t gen){
 if(!native_pm_present(id))return 0;
 const struct nr132_root *r=native_bank132->records+id;
 if(r->root.built.root!=root||r->backing.image.generation!=gen)return 0;
 return (uint64_t)r->backing.image.pages*4096u+vm134_resident(native_bank132->backing->vm,root,gen);
}
unsigned s865_vm_call(const struct rt862_selection *t,uint64_t op,uint64_t arg,uint64_t address,uint64_t length,uint64_t *value){
 if(!t||!value||!native_ready||!s132_ap_bsp_exclusive()||runtime860->dispatcher.current!=-1||!native_audit(0))fail("134-vm-boundary");
 const struct rt862_bank_slot *slot=rt862_slot_const(&bank862,t->slot);
 S865_PROCESS_READ(p,pr_global(),t->pid);struct nr132_root r;
 if(!p||p->state!=PR_READY||p->scheduler_handle!=t->handle||p->page_root!=t->child_root||slot->pid!=t->pid||slot->handle!=t->handle||slot->root!=t->child_root||
    !nr132_bank_copy_audited(native_bank132,t->slot,&r)||r.root.built.root!=t->child_root||r.backing.image.generation!=t->handle)fail("134-vm-owner");
 *value=0;if(length||pr_global()->change_serial>UINT64_MAX-128u)return VM134_INVALID;
 struct vm134_bank *b=native_bank132->backing->vm;enum vm134_status st=VM134_INVALID;
 if(op==S865_VM_ALLOC&&!address)st=vm134_allocate(b,&r.root.plan,t->handle,arg,value);
 else if(op==S865_VM_RESERVE&&!address)st=vm134_reserve(b,&r.root.plan,t->handle,arg,value);
 else if(op==S865_VM_COMMIT)st=vm134_commit(b,&r.root.plan,t->handle,arg,address);
 else if(op==S865_VM_RELEASE&&!address)st=vm134_release(b,&r.root.plan,t->handle,arg);
 else if(op==S865_VM_PROTECT&&address<=1)st=vm134_protect(b,&r.root.plan,t->handle,arg,address!=0);
 if(st==VM134_INTEGRITY)fail("134-vm-integrity");
 if(st==VM134_OK&&pr_account(pr_global(),t->pid,t->handle,0,s865_vm_resident(t->slot,t->child_root,t->handle))!=PR_OK)fail("134-vm-account");
 if(!native_audit(0))fail("134-vm-post-audit");
 return st;
}
static bool native_buffer_owner(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,struct nr132_root *r){
 if(!native_ready||!runtime860||runtime860->dispatcher.current!=-1||!native_audit(0))return false;
 S865_PROCESS_READ(p,pr_global(),pid);const struct rt862_bank_slot *s=rt862_slot_const(&bank862,id);
 return p&&p->state==PR_READY&&p->scheduler_handle==gen&&p->page_root==root&&s->pid==pid&&s->handle==gen&&s->root==root&&
    nr132_bank_copy_audited(native_bank132,id,r)&&r->backing.image.generation==gen&&r->root.built.root==root;
}
static volatile uint8_t *native_initial_span(unsigned id,const struct nr132_root *r,uint64_t va,size_t bytes){
 if(!bytes||va<s846_data(r->extent)||bytes>(size_t)r->extent.data*4096u||va-s846_data(r->extent)>(size_t)r->extent.data*4096u-bytes)return 0;
 volatile uint8_t *alias=nb132_image_alias(native_bank132->backing,id,r->backing);
 return alias?alias+(size_t)r->extent.code*4096u+(va-s846_data(r->extent)):0;
}
volatile uint8_t *s865_native_data_span(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,uint64_t va,size_t bytes){
 struct nr132_root r;
 return native_buffer_owner(id,pid,gen,root,&r)?native_initial_span(id,&r,va,bytes):0;
}
bool s865_native_buffer(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,uint64_t va,void *scratch,size_t bytes,bool write){
 struct nr132_root r;if(!native_buffer_owner(id,pid,gen,root,&r)||!bytes)return false;
 volatile uint8_t *alias=native_initial_span(id,&r,va,bytes);
 if(alias){
  if(scratch){uint8_t *v=scratch;for(size_t i=0;i<bytes;i++){if(write)alias[i]=v[i];else v[i]=alias[i];}}
  return true;
 }
 return vm134_buffer(native_bank132->backing->vm,&r.root.plan,gen,va,scratch,bytes,write);
}
bool s865_native_copy_data(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,uint64_t va,void *out,size_t bytes){
 return out&&s865_native_buffer(id,pid,gen,root,va,out,bytes,false);
}
static void native_pm_receipt(const char *event,unsigned id,struct pm132_lease l){
 arch_puts("STYLEOS PM132 ROOT ");arch_puts(event);field("slot",id);field("root",l.pa);
 field("gen",l.generation);field("pages",l.pages);arch_putc('\n');
 arch_puts("STYLEOS PM132 ROOT-RECEIPTS");field("capacity",native_bank132->capacity);arch_putc('\n');
}
static uint64_t native_pm_pages(void);
static bool native_release(void *unused,unsigned id,uint64_t root,uint64_t generation){
 (void)unused;struct nr132_root r;
 const uint64_t before=native_pm_pages();
 if(!native_audit(0)||!nr132_bank_copy_audited(native_bank132,id,&r)||r.root.built.root!=root||
    r.backing.image.generation!=generation||
    (vm134_present(native_bank132->backing->vm,root,generation)&&vm134_clear(native_bank132->backing->vm,&r.root.plan,generation)!=VM134_OK)||!nr132_bank_retire(native_bank132,base861,&native_cache,id,&native_guard,r.backing,root))return false;
 native_pm_receipt("RELEASE",id,r.backing.tables);
 if(!native_audit(0))return false;
 /* Exact image accounting for every native package, not just Explorer. */
 const uint64_t after=native_pm_pages();
 arch_puts("STYLEOS PM132 IMAGE RELEASE");field("root",root);field("gen",generation);
 field("pages",r.backing.image.pages);field("before",before);field("after",after);arch_putc('\n');
 return true;
}
static bool session_alloc_context(void *ctx){return ctx==native_bank132&&native_ready&&runtime860&&runtime860->dispatcher.current==-1&&read_cr3()==composed.built.root&&!(flags()&0x200);}
static void *session_allocate(void *ctx,size_t n){return session_alloc_context(ctx)?s132_pool_session_allocate(n):0;}
static bool session_resize(void *ctx,void *p,size_t old,size_t n){return session_alloc_context(ctx)&&s132_pool_session_resize(p,old,n);}
static void session_release(void *ctx,void *p,size_t n){if(!session_alloc_context(ctx)||!s132_pool_session_release(p,n))fail("132-session-release");}
static bool native_boot(struct pg_experiment *p,const struct s842_cache *cache,const struct s846_guard *guard){
 if(native_ready||!p||!p->evidence||!cache||!guard||!base861)return false;
 native_evidence=p->evidence;native_guard=*guard;native_cache=*cache;
 if(!s132_pool_runtime_bind())return false;
#ifdef STYLEOS_LIVE_VOLUME_39
 if(!s132_pool_approval_bind(&approved104))return false;
#endif
 native_bank132=s132_pool_native_open();
 if(!native_bank132||!vm134_exclude(native_bank132->backing->vm,(struct boot_range){composed.gop.mapping.va,composed.gop.mapping.va+composed.gop.mapping.bytes}))return false;
 arch_puts("STYLEOS PM132 DYNAMIC SERVICES BOUND\n");
 if(!native_audit(0)||!s865_executor_boot(composed.built.root,base861->lapic,native_audit,0))return false;
 native_ready=true;
 if(usr_set_allocator((struct usr_runtime*)usr_global(),(struct usr_allocator){native_bank132,session_allocate,session_release,session_resize})!=USR_OK||!native_audit(0))return false;
 struct pm132_stats st;if(!s132_pool_native_stats(&st))return false;
 arch_puts("STYLEOS NATIVE RUNTIME READY");field("slots",0);field("pages",st.total);field("root",read_cr3());arch_putc('\n');
 arch_puts("STYLEOS PM132 NATIVE EXECUTOR READY\n");
 arch_puts("STYLEOS PM132 LEGACY ARENA ABSENT\n");return true;
}
static bool native_pm_new(struct s846_extent e,unsigned *id,struct nr132_root *r){
 /* The desktop GOP mapping is absent from the child template. Refuse an
  * explicit image that would collide with it before acquiring a lease. */
 if(!s846_extent_valid(e))return false;
 const struct pg_mapping *g=&composed.gop.mapping;
 if(s846_explicit(e)){
  const uint64_t va[]={s846_code(e),s846_data(e),s846_stack(e)};
  const unsigned pages[]={e.code,e.data,e.stack};
  for(unsigned j=0;j<3;j++)if(!native_pm_apart(g->va,g->bytes,va[j]-S846_PAGE,((uint64_t)pages[j]+2)*S846_PAGE))return false;
 }
 unsigned i=0;while(i<native_pm_capacity()&&(native_pm_present(i)||rt862_slot_const(&bank862,i)->pid))++i;
 if(i>=INT32_MAX||!nr132_bank_create(native_bank132,base861,&native_cache,i,e,&native_guard))return false;
 if(!native_audit(0)||!nr132_bank_copy_audited(native_bank132,i,r))fail("132-native-new-audit");
 *id=i;native_pm_receipt("ACQUIRE",i,r->backing.tables);return true;
}
static void native_pm_discard(unsigned id,const struct nr132_root *r){if(!native_release(0,id,r->root.built.root,r->backing.image.generation))fail("132-native-discard");}
static void native_pm_publish(const struct nr132_root *r,uint32_t assigned,uint32_t *pid){
 if(pr_account(pr_global(),assigned,r->backing.image.generation,0,(uint64_t)r->backing.image.pages*4096u)!=PR_OK||!s865_executor_idle()||!native_audit(0))fail("132-native-publish");
 *pid=assigned;
}
enum ps_status s865_native_launch(const struct rt865_launch_request *request,uint32_t *pid){
 if(!request||!pid)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 if(pr_global()->change_serial>UINT64_MAX-128u)return PS_EXHAUSTED;
 if(!nb132_external(native_bank132->backing,request,sizeof *request,_Alignof(struct rt865_launch_request))||
    !nb132_external(native_bank132->backing,pid,sizeof *pid,_Alignof(uint32_t))||
    !native_pm_apart((uintptr_t)request,sizeof *request,(uintptr_t)pid,sizeof *pid))return PS_ARGUMENT;
 struct rt865_launch_request copy=*request;
 unsigned len=0;while(len<sizeof copy.name&&copy.name[len])++len;
 if(!len||len==sizeof copy.name||!copy.source.read)return PS_ARGUMENT;
 unsigned id;struct nr132_root r;
 if(!native_pm_new((struct s846_extent){.code=1,.data=1,.stack=1},&id,&r))return PS_FULL;
 uint8_t *alias=nb132_image_alias(native_bank132->backing,id,r.backing);
 struct nte_loaded image={0};uint32_t assigned=0;
 enum nte_status load=alias?nte_load_x64_reader(copy.source.read,copy.source.opaque,copy.source.lba,copy.source.sectors,copy.source.bytes,copy.source.sha256,native_scratch,sizeof native_scratch,alias,4096,&image):NTE_ARGUMENT;
 native_wipe(native_scratch,sizeof native_scratch);
 enum ps_status status=load==NTE_OK?s132_executor_admit_legacy(id,base861,&native_cache,native_bank132->backing,&native_guard,&r,&image,&copy,native_audit,0,&assigned):PS_EVIDENCE;
 if(status!=PS_OK){native_pm_discard(id,&r);return status;}
 native_pm_publish(&r,assigned,pid);return PS_OK;
}
enum ps_status s875_native_launch_image(const uint8_t *elf,size_t bytes,const uint8_t hash[32],unsigned stack,const char *name,uint32_t *pid){
 if(!elf||!hash||!name||!pid)return PS_ARGUMENT;
 if(!native_ready||!s865_executor_idle()||!native_audit(0))return PS_STATE;
 if(pr_global()->change_serial>UINT64_MAX-128u)return PS_EXHAUSTED;
 if(!styleos_elf_size_valid(bytes)||!nb132_image_source(native_bank132->backing,elf,bytes)||
    !nb132_external(native_bank132->backing,pid,sizeof *pid,_Alignof(uint32_t))||
    !native_pm_apart((uintptr_t)elf,bytes,(uintptr_t)pid,sizeof *pid)||!native_pm_apart((uintptr_t)hash,32,(uintptr_t)pid,sizeof *pid))return PS_ARGUMENT;
 uint8_t digest[32];for(unsigned j=0;j<32;j++)digest[j]=hash[j];
 char label[PR_LABEL_BYTES]={0};unsigned n=0;for(;n<sizeof label&&name[n];n++)label[n]=name[n];
 if(!n||n==sizeof label)return PS_ARGUMENT;
 struct nai75_layout plan={0},staged={0};if(nai75_inspect(elf,bytes,digest,stack,&plan)!=NTE_OK)return PS_EVIDENCE;
 unsigned id;struct nr132_root r;
 if(!native_pm_new(nai75_extent(&plan),&id,&r))return PS_FULL;
 uint32_t assigned=0;
 enum ps_status status=nai75_stage_pm132(native_bank132->backing,id,r.backing,elf,bytes,digest,stack,&staged)==NTE_OK?
  s132_executor_admit(id,base861,&native_cache,native_bank132->backing,&native_guard,&r,elf,bytes,digest,&staged,label,native_audit,0,&assigned):PS_EVIDENCE;
 if(status!=PS_OK){native_pm_discard(id,&r);return status;}
 native_pm_publish(&r,assigned,pid);return PS_OK;
}
enum ps_status s865_native_stop(uint32_t pid,uint64_t generation,bool authorized){
 if(!authorized||!pid||!generation)return PS_EVIDENCE;
 if(!native_ready||!s865_executor_idle()||runtime860->dispatcher.current!=-1)return PS_STATE;
 if(!native_audit(0))return PS_EVIDENCE;
 for(unsigned i=0;i<rt862_capacity(&bank862);i++){
  const struct rt862_bank_slot *s=rt862_slot_const(&bank862,i);if(s->pid!=pid)continue;
  struct nr132_root r;
  if(s->handle!=generation||!nr132_bank_copy_audited(native_bank132,i,&r)||r.backing.image.generation!=generation||r.root.built.root!=s->root)return PS_EVIDENCE;
  return s865_executor_stop(i,pid,generation,s->root,authorized,native_audit,native_release,0);
 }
 return PS_EVIDENCE;
}
static uint64_t native_pm_pages(void){
 if(!native_audit(0))fail("132-native-page-audit");
 uint64_t n=0;for(size_t i=0;i<native_bank132->capacity;i++)if(native_pm_present(i))n+=native_bank132->records[i].backing.image.pages;
 return n;
}
#ifdef STYLEOS_PM132_NATIVE_ACCEPTANCE
/* Explicit disposable CI-only workload. No test launch in ordinary ISO. */
static uint8_t capacity_elf[3*4096];
static struct pa_row capacity_page[PA_MAX_ROWS];
static void capacity_wr(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(i*8));}
static void capacity_ph(unsigned i,unsigned flags,uint64_t off,uint64_t va){
 uint8_t *p=capacity_elf+64+i*56;capacity_wr(p,1,4);capacity_wr(p+4,flags,4);capacity_wr(p+8,off,8);capacity_wr(p+16,va,8);
 capacity_wr(p+32,16,8);capacity_wr(p+40,64,8);capacity_wr(p+48,4096,8);
}
/* CI-only native user fixture: two workers share DATA, occupy separate
 * stack pages and spin until the main thread signals them. Main cannot
 * reach the signal without timer preemption. Each worker verifies XMM14
 * and a stack sentinel, then exits; main verifies both join results. */
static void native_thread_acceptance132(void){
 static const uint8_t code[]={
  0xb8,0x44,0x33,0x22,0x11,0x66,0x4c,0x0f,0x6e,0xf0,0xb8,0x60,0x01,0x00,0x00,0x31,
  0xdb,0xb9,0x00,0x01,0x00,0x12,0xba,0x28,0x00,0x00,0x00,0xcd,0x80,0x48,0x85,0xc0,
  0x0f,0x85,0xa1,0x00,0x00,0x00,0x49,0x89,0xd4,0xb8,0x60,0x01,0x00,0x00,0x31,0xdb,
  0xb9,0x28,0x01,0x00,0x12,0xba,0x28,0x00,0x00,0x00,0xcd,0x80,0x48,0x85,0xc0,0x0f,
  0x85,0x82,0x00,0x00,0x00,0x49,0x89,0xd5,0x48,0x83,0x3c,0x25,0x08,0x00,0x00,0x12,
  0x00,0x74,0xf5,0x48,0x83,0x3c,0x25,0x10,0x00,0x00,0x12,0x00,0x74,0xea,0x48,0xc7,
  0x04,0x25,0x00,0x00,0x00,0x12,0x01,0x00,0x00,0x00,0xb8,0x62,0x01,0x00,0x00,0x4c,
  0x89,0xe3,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x83,0xf8,0x03,0x74,0xed,0x48,0x85,0xc0,
  0x75,0x45,0x48,0x81,0xfa,0x08,0x00,0x00,0x12,0x75,0x3c,0xb8,0x62,0x01,0x00,0x00,
  0x4c,0x89,0xeb,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x83,0xf8,0x03,0x74,0xed,0x48,0x85,
  0xc0,0x75,0x24,0x48,0x81,0xfa,0x10,0x00,0x00,0x12,0x75,0x1b,0x66,0x4c,0x0f,0x7e,
  0xf0,0x48,0x3d,0x44,0x33,0x22,0x11,0x75,0x0e,0x48,0xc7,0x04,0x25,0x18,0x00,0x00,
  0x12,0x28,0x21,0x13,0x00,0xeb,0xfe,0x48,0xc7,0x04,0x25,0x18,0x00,0x00,0x12,0xad,
  0x0b,0x00,0x00,0xeb,0xfe,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,
  0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,
  0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,
  0x57,0x66,0x4c,0x0f,0x6e,0xf7,0x48,0xff,0x07,0x48,0x83,0x3c,0x25,0x00,0x00,0x00,
  0x12,0x00,0x74,0xf2,0x66,0x4c,0x0f,0x7e,0xf0,0x48,0x39,0xf8,0x75,0xa9,0x58,0x48,
  0x39,0xf8,0x75,0xa3,0x48,0x89,0xfb,0xb8,0x61,0x01,0x00,0x00,0x31,0xc9,0x31,0xd2,
  0xcd,0x80,0x0f,0x0b,
 };
 for(size_t i=4096;i<sizeof capacity_elf;i++)capacity_elf[i]=0;
 capacity_wr(capacity_elf+64+32,sizeof code,8);capacity_wr(capacity_elf+64+40,sizeof code,8);
 capacity_wr(capacity_elf+120+32,0x150,8);capacity_wr(capacity_elf+120+40,0x150,8);
 for(size_t i=0;i<sizeof code;i++)capacity_elf[4096+i]=code[i];
 for(unsigned k=0;k<2;k++){
  uint8_t *q=capacity_elf+8192+0x100+40*k;
  capacity_wr(q,S846_CODE+256,8);capacity_wr(q+8,S846_DATA+8+8*k,8);
  capacity_wr(q+16,S846_STACK+4096*k,8);capacity_wr(q+24,S846_STACK+4096*(k+1),8);capacity_wr(q+32,S846_STACK+8192,8);
 }
 uint8_t hash[32];nte_sha256(capacity_elf,sizeof capacity_elf,hash);uint32_t pid=0;
 if(!s132_pool_thread_empty()||s875_native_launch_image(capacity_elf,sizeof capacity_elf,hash,3,"CI-threads",&pid)!=PS_OK)fail("132-thread-fixture-launch");
 uint64_t values[4]={0};
 for(unsigned i=0;i<96;i++){
  s865_executor_poll(native_audit,native_release,0);
  S865_PROCESS_READ(p,pr_global(),pid);
  if(!p||p->state!=PR_READY||!s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,S846_DATA,values,sizeof values)||values[3]==0xbad)fail("132-thread-fixture-execution");
  if(values[3]==0x132128){
   if(values[0]!=1||!values[1]||!values[2]||p->cpu_ticks<2||s865_native_stop(pid,p->scheduler_handle,true)!=PS_OK||!s132_pool_thread_empty()||!native_accounting())fail("132-thread-fixture-reclaim");
   arch_puts("STYLEOS PM132 USER THREADS PASS\n");return;
  }
 }
 fail("132-thread-fixture-timeout");
}
/* Prove that the actual installed image path consumes an ELF larger than
 * the old quota from a temporary supervisor workspace, then frees it before
 * the first user slice. This remains a disposable CI-only workload. */
static void native_large_image132(void){
 const size_t bytes=3u*1024u*1024u, data_offset=bytes-4096u;
 uint8_t *elf=s132_pool_package_allocate(bytes);
 if(!elf||s132_pool_package_allocate(bytes))fail("132-large-image-workspace");
 for(size_t i=0;i<bytes;i++)if(elf[i])fail("132-large-image-zero");
 for(size_t i=0;i<176;i++)elf[i]=capacity_elf[i];
 const uint8_t code[]={0x50,0x58,0xbb,0x00,0x00,0x20,0x12,0x48,0xff,0x03,0xeb,0xfb};
 for(size_t i=0;i<sizeof code;i++)elf[4096+i]=code[i];
 capacity_wr(elf+64+32,data_offset-4096,8);capacity_wr(elf+64+40,data_offset-4096,8);
 capacity_wr(elf+120+8,data_offset,8);capacity_wr(elf+120+32,16,8);capacity_wr(elf+120+40,600u*4096u,8);
 elf[data_offset]=7;
 uint8_t hash[32];nte_sha256(elf,bytes,hash);uint32_t pid=0;
 if(s875_native_launch_image(elf,bytes,hash,600,"CI-large-image",&pid)!=PS_OK||
    !s132_pool_package_release(elf,bytes))fail("132-large-image-admit");
 s865_executor_poll(native_audit,native_release,0);
 S865_PROCESS_READ(p,pr_global(),pid);uint64_t value=0;
 if(!p||p->state!=PR_READY||!p->cpu_ticks||!s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,S846_DATA+0x200000,&value,sizeof value)||
    !value||s865_native_stop(pid,p->scheduler_handle,true)!=PS_OK||!native_accounting())fail("132-large-image-return");
 elf=s132_pool_package_allocate(bytes);if(!elf)fail("132-large-image-reacquire");
 for(size_t i=0;i<bytes;i++)if(elf[i])fail("132-large-image-residue");
 if(!s132_pool_package_release(elf,bytes))fail("132-large-image-release");
 arch_puts("STYLEOS PM132 LARGE ELF WORKSPACE PASS\n");
 const size_t big=65u*1024u*1024u;
 elf=s132_pool_package_allocate(big);if(!elf||elf[0]||elf[big-1])fail("132-package-beyond-old-workspace");
 elf[0]=0x52;elf[big-1]=0x76;
 if(!s132_pool_package_release(elf,big)||!native_accounting())fail("132-package-beyond-old-release");
 arch_puts("STYLEOS PM132 MULTI-PT AND SHARED PACKAGE PASS\n");
}
/* CI-only: execute an instruction beyond the old 16 MiB RX boundary,
 * touch a separately placed 17 MiB stack near its low end, then write an
 * independent RW virtual address above 4 GiB. Not present in clean ISO. */
static void native_vm2_acceptance(void){
 const uint64_t code_va=UINT64_C(0x180000000),data_va=UINT64_C(0x2000000000);
 const unsigned pages=4352;const size_t rx=(size_t)pages*4096u,data_off=rx+4096u,bytes=data_off+16;
 const uint64_t stack_va=S846_USER_END-S846_PAGE-rx;
 uint8_t *elf=s132_pool_package_allocate(bytes);if(!elf)fail("132-vm2-workspace");
 for(size_t i=0;i<176;i++)elf[i]=capacity_elf[i];
 elf[7]=NAI75_VM2_OSABI;elf[8]=NAI75_VM2_ABIVERSION;
 capacity_wr(elf+24,code_va,8);capacity_wr(elf+64+16,code_va,8);
 capacity_wr(elf+64+32,rx,8);capacity_wr(elf+64+40,rx,8);
 capacity_wr(elf+120+8,data_off,8);capacity_wr(elf+120+16,data_va,8);
 capacity_wr(elf+120+32,16,8);capacity_wr(elf+120+40,4096,8);
 /* movabs rax,far RX address; jmp rax */
 uint8_t *entry=elf+4096;entry[0]=0x48;entry[1]=0xb8;capacity_wr(entry+2,code_va+rx-4096,8);entry[10]=0xff;entry[11]=0xe0;
 /* movabs rsp,stack low + 8192; push/pop; movabs rbx,data; inc [rbx]; loop */
 uint8_t *far=elf+rx;far[0]=0x48;far[1]=0xbc;capacity_wr(far+2,stack_va+8192,8);
 far[10]=0x50;far[11]=0x58;far[12]=0x48;far[13]=0xbb;capacity_wr(far+14,data_va,8);
 far[22]=0x48;far[23]=0xff;far[24]=0x03;far[25]=0xeb;far[26]=0xfb;
 uint8_t hash[32];nte_sha256(elf,bytes,hash);uint32_t pid=0;
 if(s875_native_launch_image(elf,bytes,hash,pages,"CI-VM2",&pid)!=PS_OK||!s132_pool_package_release(elf,bytes))fail("132-vm2-launch");
 uint64_t value=0;bool worked=false;
 for(unsigned i=0;i<8;i++){
  s865_executor_poll(native_audit,native_release,0);S865_PROCESS_READ(p,pr_global(),pid);
  if(!p||p->state!=PR_READY||!s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,data_va,&value,sizeof value))fail("132-vm2-return");
  if(value&&p->cpu_ticks){if(s865_native_stop(pid,p->scheduler_handle,true)!=PS_OK||!native_accounting())fail("132-vm2-reclaim");worked=true;break;}
 }
 if(!worked)fail("132-vm2-no-progress");
 arch_puts("STYLEOS PM132 VM2 LARGE RX STACK AND HIGH DATA PASS\n");
}
/* CI-only: actual CPL3 anonymous memory calls, page permissions, refusal,
 * zero-fill and process exit while an allocation remains live. */
static void native_vm_heap_acceptance(void){
 static const uint8_t code[]={
  0xb8,0x73,0x01,0x00,0x00,0x48,0xbb,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x31,
  0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0x5a,0x02,0x00,0x00,0x48,0x85,
  0xd2,0x0f,0x84,0x51,0x02,0x00,0x00,0x49,0x89,0xd6,0xb8,0x74,0x01,0x00,0x00,0x4c,
  0x89,0xf3,0xb9,0x00,0x10,0x00,0x00,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,
  0x34,0x02,0x00,0x00,0x49,0x83,0x3e,0x00,0x0f,0x85,0x2a,0x02,0x00,0x00,0x49,0xc7,
  0x06,0x36,0x01,0x00,0x00,0xb8,0x74,0x01,0x00,0x00,0x4c,0x89,0xf3,0xb9,0x00,0x10,
  0x20,0x00,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0x09,0x02,0x00,0x00,0x49,
  0x81,0x3e,0x36,0x01,0x00,0x00,0x0f,0x85,0xfc,0x01,0x00,0x00,0x49,0x83,0xbe,0xf8,
  0x0f,0x20,0x00,0x00,0x0f,0x85,0xee,0x01,0x00,0x00,0x49,0xc7,0x86,0xf8,0x0f,0x20,
  0x00,0x37,0x01,0x00,0x00,0xb8,0x74,0x01,0x00,0x00,0x4c,0x89,0xf3,0x48,0xb9,0x00,
  0x10,0x00,0x00,0x02,0x00,0x00,0x00,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x01,0x0f,
  0x85,0xc3,0x01,0x00,0x00,0x49,0x81,0xbe,0xf8,0x0f,0x20,0x00,0x37,0x01,0x00,0x00,
  0x0f,0x85,0xb2,0x01,0x00,0x00,0xb8,0x71,0x01,0x00,0x00,0x4c,0x89,0xf3,0x31,0xc9,
  0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0x9b,0x01,0x00,0x00,0xb8,0x73,0x01,
  0x00,0x00,0x48,0xbb,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x31,0xc9,0x31,0xd2,
  0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0x7d,0x01,0x00,0x00,0xb8,0x70,0x01,0x00,0x00,
  0xbb,0x00,0x10,0x20,0x00,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,
  0x64,0x01,0x00,0x00,0x48,0x85,0xd2,0x0f,0x84,0x5b,0x01,0x00,0x00,0x49,0x89,0xd4,
  0x49,0x83,0x3c,0x24,0x00,0x0f,0x85,0x4d,0x01,0x00,0x00,0x49,0x83,0xbc,0x24,0xf8,
  0x0f,0x20,0x00,0x00,0x0f,0x85,0x3e,0x01,0x00,0x00,0x49,0xc7,0x04,0x24,0x34,0x12,
  0x00,0x00,0x49,0xc7,0x84,0x24,0xf8,0x0f,0x20,0x00,0x78,0x56,0x00,0x00,0xb8,0x70,
  0x01,0x00,0x00,0xbb,0x00,0x30,0x00,0x00,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,
  0xc0,0x0f,0x85,0x11,0x01,0x00,0x00,0x49,0x89,0xd5,0x4d,0x39,0xe5,0x0f,0x84,0x05,
  0x01,0x00,0x00,0x49,0xc7,0x45,0x00,0xbc,0x9a,0x00,0x00,0xb8,0x72,0x01,0x00,0x00,
  0x4c,0x89,0xe3,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0xe6,0x00,
  0x00,0x00,0x49,0x81,0xbc,0x24,0xf8,0x0f,0x20,0x00,0x78,0x56,0x00,0x00,0x0f,0x85,
  0xd4,0x00,0x00,0x00,0xb8,0x72,0x01,0x00,0x00,0x4c,0x89,0xe3,0xb9,0x01,0x00,0x00,
  0x00,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0xba,0x00,0x00,0x00,0x49,0xc7,
  0x04,0x24,0x76,0x98,0x00,0x00,0xb8,0x71,0x01,0x00,0x00,0x49,0x8d,0x9c,0x24,0x00,
  0x10,0x00,0x00,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x01,0x0f,0x85,0x95,
  0x00,0x00,0x00,0x49,0x81,0x3c,0x24,0x76,0x98,0x00,0x00,0x0f,0x85,0x87,0x00,0x00,
  0x00,0xb8,0x70,0x01,0x00,0x00,0x48,0xbb,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,
  0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x02,0x75,0x6c,0xb8,0x71,0x01,0x00,
  0x00,0x4c,0x89,0xe3,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x75,0x59,0x49,
  0x81,0x7d,0x00,0xbc,0x9a,0x00,0x00,0x75,0x4f,0xb8,0x70,0x01,0x00,0x00,0xbb,0x00,
  0x10,0x20,0x00,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x85,0xc0,0x75,0x3a,0x49,0x89,
  0xd4,0x49,0x83,0x3c,0x24,0x00,0x75,0x30,0x49,0x83,0xbc,0x24,0xf8,0x0f,0x20,0x00,
  0x00,0x75,0x25,0xb8,0x71,0x01,0x00,0x00,0x4c,0x89,0xeb,0x31,0xc9,0x31,0xd2,0xcd,
  0x80,0x48,0x85,0xc0,0x75,0x12,0xbb,0x00,0x00,0x00,0x12,0x4c,0x89,0x63,0x08,0x48,
  0xc7,0x03,0x34,0x41,0x13,0x00,0xeb,0xfe,0xbb,0x00,0x00,0x00,0x12,0x48,0xc7,0x03,
  0xad,0x0b,0x00,0x00,0xeb,0xfe,
 };
 struct pm132_stats before,after;
 if(!native_accounting()||!s132_pool_native_stats(&before))fail("134-vm-fixture-start");
 for(size_t i=4096;i<sizeof capacity_elf;i++)capacity_elf[i]=0;
 capacity_wr(capacity_elf+64+32,sizeof code,8);capacity_wr(capacity_elf+64+40,sizeof code,8);
 capacity_wr(capacity_elf+120+32,16,8);capacity_wr(capacity_elf+120+40,16,8);
 for(size_t i=0;i<sizeof code;i++)capacity_elf[4096+i]=code[i];
 uint8_t hash[32];nte_sha256(capacity_elf,sizeof capacity_elf,hash);uint32_t pid=0;
 if(s875_native_launch_image(capacity_elf,sizeof capacity_elf,hash,1,"CI-VM-heap",&pid)!=PS_OK)fail("134-vm-fixture-launch");
 for(unsigned i=0;i<96;i++){
  s865_executor_poll(native_audit,native_release,0);S865_PROCESS_READ(p,pr_global(),pid);uint64_t result[2]={0};
  if(!p||p->state!=PR_READY||!s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,S846_DATA,result,sizeof result)||result[0]==0xbad)fail("134-vm-fixture-return");
  if(result[0]==0x134134){
   uint8_t wire[32],copy[32]={0};for(unsigned z=0;z<sizeof wire;z++)wire[z]=(uint8_t)(z+1);
   if(!result[1]||!s865_native_buffer(0,pid,p->scheduler_handle,p->page_root,result[1]+4096-16,wire,sizeof wire,true)||
      !s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,result[1]+4096-16,copy,sizeof copy)||
      s865_native_buffer(0,pid,p->scheduler_handle,p->page_root,result[1]+0x201000-16,wire,sizeof wire,true))fail("137-heap-buffer");
   for(unsigned z=0;z<sizeof wire;z++)if(wire[z]!=copy[z])fail("137-heap-copy");
   arch_puts("STYLEOS PM132 DYNAMIC BROKER BUFFER PASS\n");
   if(!result[1]||p->resident_bytes!=3*4096u+0x201000u||!native_accounting()||
      s865_native_stop(pid,p->scheduler_handle,true)!=PS_OK||!native_accounting()||native_bank132->backing->vm->capacity||
      !s132_pool_native_stats(&after)||before.used!=after.used)fail("134-vm-fixture-reclaim");
   arch_puts("STYLEOS PM132 VM RESERVE COMMIT LIVE PASS\n");
   arch_puts("STYLEOS PM132 VM HEAP LIVE ALLOC PROTECT FREE RECLAIM PASS\n");return;
  }
 }
 fail("134-vm-fixture-timeout");
}
/* Real worker stacks exceeding the old shared initial-stack limit. */
static void native_managed_thread_acceptance132(void){
 static const uint8_t code[]={
  0x48,0x8d,0x1d,0xd5,0x00,0x00,0x00,0xb9,0x08,0x00,0x00,0x12,0xba,0x00,0x00,0x10,
  0x01,0xb8,0x63,0x01,0x00,0x00,0xcd,0x80,0x48,0x85,0xc0,0x0f,0x85,0xad,0x00,0x00,
  0x00,0x49,0x89,0xd4,0x48,0x8d,0x1d,0xb1,0x00,0x00,0x00,0xb9,0x10,0x00,0x00,0x12,
  0xba,0x00,0x00,0x10,0x01,0xb8,0x63,0x01,0x00,0x00,0xcd,0x80,0x48,0x85,0xc0,0x0f,
  0x85,0x89,0x00,0x00,0x00,0x49,0x89,0xd5,0x48,0x83,0x3c,0x25,0x08,0x00,0x00,0x12,
  0x00,0x74,0xf5,0x48,0x83,0x3c,0x25,0x10,0x00,0x00,0x12,0x00,0x74,0xea,0x48,0x8b,
  0x04,0x25,0x08,0x00,0x00,0x12,0x48,0x39,0x04,0x25,0x10,0x00,0x00,0x12,0x74,0x5e,
  0x48,0xc7,0x04,0x25,0x00,0x00,0x00,0x12,0x01,0x00,0x00,0x00,0xb8,0x62,0x01,0x00,
  0x00,0x4c,0x89,0xe3,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x03,0x74,0xec,
  0x48,0x85,0xc0,0x75,0x39,0x48,0x81,0xfa,0x08,0x00,0x00,0x12,0x75,0x30,0xb8,0x62,
  0x01,0x00,0x00,0x4c,0x89,0xeb,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x03,
  0x74,0xec,0x48,0x85,0xc0,0x75,0x17,0x48,0x81,0xfa,0x10,0x00,0x00,0x12,0x75,0x0e,
  0x48,0xc7,0x04,0x25,0x18,0x00,0x00,0x12,0x37,0x71,0x13,0x00,0xeb,0xfe,0x48,0xc7,
  0x04,0x25,0x18,0x00,0x00,0x12,0xad,0x0b,0x00,0x00,0xeb,0xfe,0x49,0x89,0xe2,0x48,
  0x81,0xec,0x00,0x10,0x00,0x01,0x48,0x89,0x3c,0x24,0x66,0x4c,0x0f,0x6e,0xf7,0x49,
  0x8d,0x5a,0x08,0x48,0x81,0xeb,0x00,0x00,0x10,0x01,0xb8,0x71,0x01,0x00,0x00,0x31,
  0xc9,0x31,0xd2,0xcd,0x80,0x48,0x83,0xf8,0x01,0x75,0xc3,0x48,0x89,0x27,0x48,0x83,
  0x3c,0x25,0x00,0x00,0x00,0x12,0x01,0x75,0xf5,0x66,0x4c,0x0f,0x7e,0xf0,0x48,0x39,
  0xf8,0x75,0xab,0x48,0x39,0x3c,0x24,0x75,0xa5,0x4c,0x89,0xd4,0x48,0x89,0xfb,0xb8,
  0x61,0x01,0x00,0x00,0x31,0xc9,0x31,0xd2,0xcd,0x80,0x0f,0x0b,
 };
 struct pm132_stats before,after;
 if(!native_accounting()||!s132_pool_native_stats(&before)||!s132_pool_thread_empty())fail("137-thread-start");
 for(size_t i=4096;i<sizeof capacity_elf;i++)capacity_elf[i]=0;
 capacity_wr(capacity_elf+64+32,sizeof code,8);capacity_wr(capacity_elf+64+40,sizeof code,8);
 capacity_wr(capacity_elf+120+32,32,8);capacity_wr(capacity_elf+120+40,32,8);
 for(size_t i=0;i<sizeof code;i++)capacity_elf[4096+i]=code[i];
 uint8_t hash[32];nte_sha256(capacity_elf,sizeof capacity_elf,hash);uint32_t pid=0;
 if(s875_native_launch_image(capacity_elf,sizeof capacity_elf,hash,1,"CI-managed-threads",&pid)!=PS_OK)fail("137-thread-launch");
 for(unsigned i=0;i<128;i++){
  s865_executor_poll(native_audit,native_release,0);S865_PROCESS_READ(p,pr_global(),pid);uint64_t values[4]={0};
  if(!p||p->state!=PR_READY||!s865_native_copy_data(0,pid,p->scheduler_handle,p->page_root,S846_DATA,values,sizeof values)||values[3]==0xbad)fail("137-thread-execution");
  if(values[3]==0x137137){
   if(values[0]!=1||!values[1]||!values[2]||values[1]==values[2]||p->resident_bytes!=3*S846_PAGE||native_bank132->backing->vm->capacity||
      s865_native_stop(pid,p->scheduler_handle,true)!=PS_OK||!native_accounting()||!s132_pool_thread_empty()||
      !s132_pool_native_stats(&after)||before.used!=after.used)fail("137-thread-reclaim");
   arch_puts("STYLEOS PM132 MANAGED THREAD STACKS PASS\n");return;
  }
 }
 fail("137-thread-timeout");
}
static void native_pm_capacity_acceptance(void){
 enum {N=40};uint32_t pids[N]={0};uint64_t generations[N]={0};
 struct pm132_stats before,after;
 if(!native_accounting()||!s132_pool_native_stats(&before)||native_bank132->capacity)fail("132-capacity-start");
 const uint8_t ident[]={0x7f,'E','L','F',2,1,1};for(unsigned i=0;i<sizeof ident;i++)capacity_elf[i]=ident[i];
 capacity_wr(capacity_elf+16,2,2);capacity_wr(capacity_elf+18,62,2);capacity_wr(capacity_elf+20,1,4);
 capacity_wr(capacity_elf+24,S846_CODE,8);capacity_wr(capacity_elf+32,64,8);
 capacity_wr(capacity_elf+52,64,2);capacity_wr(capacity_elf+54,56,2);capacity_wr(capacity_elf+56,2,2);
 capacity_ph(0,5,4096,S846_CODE);capacity_ph(1,6,8192,S846_DATA);
 /* mov ebx,0x12000000; inc qword [rbx]; jmp inc. Every task must
  * change its own private page and take a real LAPIC timer interrupt. */
 const uint8_t code[]={0xbb,0x00,0x00,0x00,0x12,0x48,0xff,0x03,0xeb,0xfb};
 for(unsigned i=0;i<sizeof code;i++)capacity_elf[4096+i]=code[i];
 uint8_t hash[32];nte_sha256(capacity_elf,sizeof capacity_elf,hash);
 arch_puts("STYLEOS PM132 CAPACITY BEGIN\n");
 for(unsigned i=0;i<N;i++){
  if(s875_native_launch_image(capacity_elf,sizeof capacity_elf,hash,1,"CI-capacity",&pids[i])!=PS_OK)fail("132-capacity-admit");
  S865_PROCESS_READ(p,pr_global(),pids[i]);if(!p)fail("132-capacity-pid");generations[i]=p->scheduler_handle;
 }
 if(pr_snapshot(pr_global(),0,0,true)!=N||!native_accounting())fail("132-capacity-count");
 const struct pa_request q={.version=PA_VERSION,.order=PI_BY_PID};
 struct pa_reply reply;uint64_t bytes;
 for(unsigned off=0;off<N;off+=PA_MAX_ROWS){
  unsigned count=N-off<PA_MAX_ROWS?N-off:PA_MAX_ROWS;
  enum pa_status rc=pa_read_supervisor_page(pr_global(),ws_global(),&q,off,capacity_page,PA_MAX_ROWS,&reply,&bytes);
  if(rc!=(off+count<N?PA_TRUNCATED:PA_OK)||reply.total!=N||reply.returned!=count||bytes!=N*3u*4096u)fail("132-capacity-panel");
  for(unsigned i=0;i<count;i++)if(capacity_page[i].pid!=pids[off+i])fail("132-capacity-panel-pid");
 }
 arch_puts("STYLEOS PM132 PROCESS PANEL 40 ROWS PASS\n");
 for(unsigned i=0;i<N;i++)s865_executor_poll(native_audit,native_release,0);
 for(unsigned i=0;i<N;i++){
  S865_PROCESS_READ(p,pr_global(),pids[i]);uint64_t value=0;
  if(!p||!p->cpu_ticks||p->state!=PR_READY||p->scheduler_handle!=generations[i]||
     !s865_native_copy_data(i,pids[i],generations[i],p->page_root,S846_DATA,&value,sizeof value)||!value)fail("132-capacity-execution");
  arch_puts("STYLEOS PM132 CAPACITY EXECUTED");field("slot",i);field("pid",pids[i]);field("ticks",p->cpu_ticks);field("counter",value);arch_putc('\n');
 }
 for(unsigned i=0;i<N;i++)if(s865_native_stop(pids[i],generations[i],true)!=PS_OK)fail("132-capacity-stop");
 if(!native_accounting()||native_bank132->capacity||rt862_capacity(&bank862)||ps_capacity(&runtime860->dispatcher)||
    !s132_pool_native_stats(&after)||before.used!=after.used)fail("132-capacity-reclaim");
 native_thread_acceptance132();
 native_large_image132();
 native_vm2_acceptance();
 native_vm_heap_acceptance();
 native_managed_thread_acceptance132();
 /* Real mapped supervisor backing beyond the entire previous 70 MiB
  * reservation. Touch both ends and prove owner release; no test in ISO. */
 const size_t big=UINT64_C(80)*1024*1024;
 volatile uint8_t *memory=s132_pool_session_allocate(big);
 if(!memory||memory[0]||memory[big-1])fail("132-capacity-large-alloc");
 memory[0]=0x52;memory[big-1]=0x73;
 if(memory[0]!=0x52||memory[big-1]!=0x73||!s132_pool_session_matches((const void*)memory,big)||
    !s132_pool_session_release((void*)memory,big)||!s132_pool_session_matches(0,0)||
    !s132_pool_native_stats(&after)||before.used!=after.used)fail("132-capacity-large-release");
 arch_puts("STYLEOS PM132 80 MIB LEASE RECLAIMED\n");
 if(!s132_pool_accept_regions()||!native_accounting())fail("132-capacity-regions");
 arch_puts("STYLEOS PM132 EVERY REGION ALLOCATED AND RECLAIMED\n");
 arch_puts("STYLEOS PM132 CAPACITY PASS");field("executed",N);field("reclaimed",1);arch_putc('\n');
}
#endif
