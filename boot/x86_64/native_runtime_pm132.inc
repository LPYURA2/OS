/* Installed runtime: single safe-root owner of PM132 images and roots.
 * No fixed process slot array or historical S844 firmware reservation. */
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
 for(size_t j=0;j<p->count;j++){
  const struct pg_mapping *m=&p->maps[j];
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
    !s850_desktop_audit_frozen_861(base861,&native_cache,&frozen861,native_evidence,&native_guard,&composed)||
    !nr132_bank_audit(native_bank132,base861,&native_cache,&native_guard)||native_pm_capacity()>INT32_MAX)return false;
 for(unsigned i=0;i<native_pm_capacity();i++){
  const struct rt862_bank_slot *slot=rt862_slot_const(&bank862,i);
  if(!native_pm_present(i)){
   if(slot->pid){const struct pr_entry *p=pr_find(pr_global(),slot->pid);if(!p||(p->state!=PR_EXITED&&p->state!=PR_FAULTED))return false;}
   continue;
  }
  struct nr132_root r;
  if(!nr132_bank_copy_audited(native_bank132,i,&r)||!native_pm_cross(&r))return false;
  if(slot->pid){
   struct s846_extent e=rt862_extent(&bank862,i);
   if(slot->handle!=r.backing.image.generation||slot->root!=r.root.built.root||
      e.code!=r.extent.code||e.data!=r.extent.data||e.stack!=r.extent.stack)return false;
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
  const struct pr_entry *p=pr_find(pr_global(),s->pid);
  if(!p||p->type!=PR_NATIVE_USER||(p->state!=PR_READY&&p->state!=PR_WAITING)||
     p->scheduler_handle!=s->handle||p->page_root!=s->root||p->resident_bytes!=(uint64_t)r.backing.image.pages*4096u)return false;
  ++count;
 }
 return count==pr_snapshot(pr_global(),0,0,true);
}
volatile uint8_t *s865_native_data_span(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,uint64_t va,size_t bytes){
 if(!native_ready||!bytes||va<S846_DATA||!runtime860||runtime860->dispatcher.current!=-1||!native_audit(0))return 0;
 const struct pr_entry *p=pr_find(pr_global(),pid);const struct rt862_bank_slot *s=rt862_slot_const(&bank862,id);
 struct nr132_root r;
 if(!p||p->state!=PR_READY||p->scheduler_handle!=gen||p->page_root!=root||s->pid!=pid||s->handle!=gen||s->root!=root||
    !nr132_bank_copy_audited(native_bank132,id,&r)||r.backing.image.generation!=gen||r.root.built.root!=root||
    bytes>(size_t)r.extent.data*4096u||va-S846_DATA>(size_t)r.extent.data*4096u-bytes)return 0;
 volatile uint8_t *alias=nb132_image_alias(native_bank132->backing,id,r.backing);
 return alias?alias+(size_t)r.extent.code*4096u+(va-S846_DATA):0;
}
bool s865_native_copy_data(unsigned id,uint32_t pid,uint64_t gen,uint64_t root,uint64_t va,void *out,size_t bytes){
 if(!out)return false;
 const volatile uint8_t *src=s865_native_data_span(id,pid,gen,root,va,bytes);
 if(!src)return false;
 uint8_t *dst=out;for(size_t i=0;i<bytes;i++)dst[i]=src[i];return true;
}
static void native_pm_receipt(const char *event,unsigned id,struct pm132_lease l){
 arch_puts("STYLEOS PM132 ROOT ");arch_puts(event);field("slot",id);field("root",l.pa);
 field("gen",l.generation);field("pages",l.pages);arch_putc('\n');
 arch_puts("STYLEOS PM132 ROOT-RECEIPTS");field("capacity",native_bank132->capacity);arch_putc('\n');
}
static bool native_release(void *unused,unsigned id,uint64_t root,uint64_t generation){
 (void)unused;struct nr132_root r;
 if(!native_audit(0)||!nr132_bank_copy_audited(native_bank132,id,&r)||r.root.built.root!=root||
    r.backing.image.generation!=generation||!nr132_bank_retire(native_bank132,base861,&native_cache,id,&native_guard,r.backing,root))return false;
 native_pm_receipt("RELEASE",id,r.backing.tables);return native_audit(0);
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
 if(!native_bank132)return false;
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
 if(!native_pm_new((struct s846_extent){1,1,1},&id,&r))return PS_FULL;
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
 if(!bytes||bytes>NAI75_MAX_ELF||!nb132_external(native_bank132->backing,elf,bytes,1)||
    !nb132_external(native_bank132->backing,pid,sizeof *pid,_Alignof(uint32_t))||
    !native_pm_apart((uintptr_t)elf,bytes,(uintptr_t)pid,sizeof *pid)||!native_pm_apart((uintptr_t)hash,32,(uintptr_t)pid,sizeof *pid))return PS_ARGUMENT;
 uint8_t digest[32];for(unsigned j=0;j<32;j++)digest[j]=hash[j];
 char label[PR_LABEL_BYTES]={0};unsigned n=0;for(;n<sizeof label&&name[n];n++)label[n]=name[n];
 if(!n||n==sizeof label)return PS_ARGUMENT;
 struct nai75_layout plan={0},staged={0};if(nai75_inspect(elf,bytes,digest,stack,&plan)!=NTE_OK)return PS_EVIDENCE;
 unsigned id;struct nr132_root r;
 if(!native_pm_new((struct s846_extent){plan.code_pages,plan.data_pages,plan.stack_pages},&id,&r))return PS_FULL;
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
  const struct pr_entry *p=pr_find(pr_global(),pids[i]);if(!p)fail("132-capacity-pid");generations[i]=p->scheduler_handle;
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
  const struct pr_entry *p=pr_find(pr_global(),pids[i]);uint64_t value=0;
  if(!p||!p->cpu_ticks||p->state!=PR_READY||p->scheduler_handle!=generations[i]||
     !s865_native_copy_data(i,pids[i],generations[i],p->page_root,S846_DATA,&value,sizeof value)||!value)fail("132-capacity-execution");
  arch_puts("STYLEOS PM132 CAPACITY EXECUTED");field("slot",i);field("pid",pids[i]);field("ticks",p->cpu_ticks);field("counter",value);arch_putc('\n');
 }
 for(unsigned i=0;i<N;i++)if(s865_native_stop(pids[i],generations[i],true)!=PS_OK)fail("132-capacity-stop");
 if(!native_accounting()||native_bank132->capacity||rt862_capacity(&bank862)||ps_capacity(&runtime860->dispatcher)||
    !s132_pool_native_stats(&after)||before.used!=after.used)fail("132-capacity-reclaim");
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
