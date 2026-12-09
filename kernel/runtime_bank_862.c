#include <styleos/runtime_bank_862.h>
#define PAGE UINT64_C(4096)
#define IF UINT64_C(0x200)
static bool region(const void *p,size_t n,size_t a){return p&&!((uintptr_t)p%a)&&n<=UINTPTR_MAX-(uintptr_t)p;}
static bool apart(const void *a,size_t n,const void *b,size_t m){return (uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a;}
static bool root(uint64_t r){return r>=PAGE&&r<(UINT64_C(1)<<47)&&!(r&(PAGE-1));}
static bool zero(const void *p,size_t n){const unsigned char *b=p;for(size_t i=0;i<n;i++)if(b[i])return false;return true;}
static bool layout(const struct rt862_bank *b,const struct dpr_service *d,const void *x,size_t n,size_t align,const void *y,size_t m,size_t al){
 if(!region(b,sizeof *b,_Alignof(struct rt862_bank))||!region(d,sizeof *d,_Alignof(struct dpr_service))||!d->started||!region(d->dispatcher.registry,sizeof *d->dispatcher.registry,_Alignof(struct pr_table))||!region(d->windows,sizeof *d->windows,_Alignof(struct ws_service)))return false;
 if((n&&!region(x,n,align))||(m&&!region(y,m,al)))return false;
 const void *ptr[]={b,d,d->dispatcher.registry,d->windows,x,y};const size_t len[]={sizeof *b,sizeof *d,sizeof *d->dispatcher.registry,sizeof *d->windows,n,m};
 for(unsigned i=0;i<6;i++){
  if(len[i]&&(!kr132_separate(&b->dynamic_slots,sizeof(struct rt862_bank_slot),ptr[i],len[i])||!kr132_separate(&d->dispatcher.dynamic_slots,sizeof(struct ps_slot),ptr[i],len[i])||!kr132_separate(&d->dispatcher.registry->dynamic_processes,sizeof(struct pr_entry),ptr[i],len[i])||!kr132_separate(&d->windows->dynamic_windows,sizeof(struct ws_window),ptr[i],len[i])))return false;
  for(unsigned j=0;j<i;j++)if(len[i]&&len[j]&&!apart(ptr[i],len[i],ptr[j],len[j]))return false;
 }
 return true;
}
static bool extent_valid(struct s846_extent e){return s846_extent_valid(e);}
static bool context(const struct rt862_bank *b,const struct up_context *c,struct s846_extent e){
 if(!extent_valid(e)||c->cs!=b->cs||c->ss!=b->ss||!(c->status&2)||(c->status&~UINT64_C(0x8d7))||c->pc<s846_code(e)||c->pc>=s846_code(e)+e.code*PAGE||c->sp<=s846_stack(e)||c->sp>s846_stack(e)+e.stack*PAGE)return false;
 for(unsigned i=15;i<31;i++)if(c->gpr[i])return false;
 return true;
}
/* NWC window 0 resolves the caller's unique authenticated port. It is
 * not a missing input receipt. File request 0 is invalid. NONE alone
 * identifies an unoccupied receipt. Preserve the existing IPC ABI. */
static bool wait_token_valid(uint64_t kind,uint64_t token){
 return (kind==RT865_WAIT_NONE&&!token)||
        (kind==RT865_WAIT_INPUT&&token<=UINT32_MAX)||
        (kind==RT865_WAIT_FILE&&token);
}
static bool binding(const struct rt862_bank *b,const struct dpr_service *d){
 const struct ps_dispatcher *s=&d->dispatcher;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(s->lanes||s->lane_count)return false; /* no legacy bank mutation while SMP owns contexts */
#endif
 if(!kr132_shape(&b->dynamic_slots,sizeof(struct rt862_bank_slot))||!kr132_shape(&s->dynamic_slots,sizeof(struct ps_slot))||
    kr132_enabled(&b->dynamic_slots)!=kr132_enabled(&s->dynamic_slots))return false;
 const unsigned bc=rt862_capacity(b),sc=ps_capacity(s),cap=bc>sc?bc:sc;
 const struct rt862_bank_slot *records=rt862_records_const(b);
 const struct ps_slot *slots=ps_records_const(s);
 if(!root(b->safe)||b->safe!=s->safe_root||(b->cs&7)!=3||(b->ss&7)!=3||b->cs<11||b->ss<11||b->cs==b->ss||s->current< -1||
    (s->current>=0&&((unsigned)s->current>=bc||(unsigned)s->current>=sc))||(sc?s->next>=sc:s->next!=0))return false;
 unsigned live=0,registered=0;
 for(unsigned i=0;i<pr_capacity(s->registry);i++)if(pr_records_const(s->registry)[i].state!=PR_UNUSED)++registered;
 for(unsigned i=0;i<cap;i++){
  const struct rt862_bank_slot empty={0};const struct ps_slot vacant={0};
  const struct rt862_bank_slot *c=i<bc?&records[i]:&empty;
  const struct ps_slot *slot=i<sc?&slots[i]:&vacant;
  if(!c->pid){
#ifdef STYLEOS_OWNED_SHELL_865
   if(!kr132_enabled(&b->dynamic_slots)&&!zero(&b->extents[i],sizeof b->extents[i]))return false;
#endif
   #ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   if(c->exec_stack_base||c->exec_stack_pages)return false;
#endif
   if(c->handle||c->root||!zero(&c->extent,sizeof c->extent)||!zero(&c->context,sizeof c->context)||!zero(&c->wait,sizeof c->wait)||c->input_empty||c->input_delivered||c->input_other||slot->pid||slot->handle||slot->user_root||s->current==(int)i)return false;
   continue;
  }
  for(unsigned j=0;j<i;j++)if(records[j].pid&&(records[j].pid==c->pid||records[j].handle==c->handle||records[j].root==c->root))return false;
  const struct pr_entry *p=pr_find(s->registry,c->pid);
  if(!extent_valid(rt862_extent(b,i))||!c->handle||!root(c->root)||c->root==b->safe||slot->pid!=c->pid||slot->handle!=c->handle||slot->user_root!=c->root||!p||p->type!=PR_NATIVE_USER||p->scheduler_handle!=c->handle||p->page_root!=c->root||((p->state==PR_RUNNING)!=(s->current==(int)i)))return false;
  if(!wait_token_valid(c->wait.kind,c->wait.token)||
     (c->wait.kind&&p->state!=PR_WAITING))return false;
  if(p->state==PR_READY||p->state==PR_RUNNING
#ifdef STYLEOS_OWNED_SHELL_865
     ||p->state==PR_WAITING
#endif
    ){if(!context(b,&c->context,rt862_exec_extent(b,i)))return false;}
  else if(p->state==PR_EXITED||p->state==PR_FAULTED){if(!zero(&c->context,sizeof c->context))return false;}
  else return false;
  ++live;
 }
 return live==registered;
}
static bool ticket(const struct rt862_bank *b,const struct dpr_service *d,const struct rt862_selection *t,uint64_t live){
 if(!binding(b,d)||live!=b->safe||t->safe_root!=live||t->slot>=rt862_capacity(b)||d->dispatcher.current!=(int)t->slot||!t->dispatch||t->dispatch!=d->dispatcher.dispatches)return false;
 const struct rt862_bank_slot *c=&rt862_records_const(b)[t->slot];return c->pid&&t->pid==c->pid&&t->handle==c->handle&&t->child_root==c->root;
}
#ifdef STYLEOS_KERNEL_CAPACITY_32
/* Validate the entire initial dispatcher view before writing the bank. The
 * expanded context bank is too large for a temporary on the firmware stack.
 * No static scratch, compiler stack-probe stub or partial publication. */
static bool initial_view(const struct dpr_service *d,uint64_t live,uint16_t cs,uint16_t ss,bool populated){
 const struct ps_dispatcher *s=&d->dispatcher;
 if(kr132_enabled(&s->dynamic_slots)||!root(live)||live!=s->safe_root||(cs&7)!=3||(ss&7)!=3||cs<11||ss<11||cs==ss||s->current!=-1||s->next>=PS_MAX_SLOTS)return false;
 for(unsigned i=0;i<PS_MAX_SLOTS;i++){
  const struct ps_slot *slot=&s->slots[i];
  if(!populated){if(slot->pid||slot->handle||slot->user_root)return false;continue;}
  const struct pr_entry *entry=pr_find(s->registry,slot->pid);
  if(!slot->pid||!slot->handle||!root(slot->user_root)||slot->user_root==live||!entry||
     entry->type!=PR_NATIVE_USER||entry->state!=PR_READY||entry->scheduler_handle!=slot->handle||entry->page_root!=slot->user_root)return false;
  for(unsigned j=0;j<i;j++)if(s->slots[j].pid==slot->pid||s->slots[j].handle==slot->handle||s->slots[j].user_root==slot->user_root)return false;
 }
 unsigned seen[PS_MAX_SLOTS]={0};
 for(unsigned i=0;i<pr_capacity(s->registry);i++){
  const struct pr_entry *entry=&pr_records_const(s->registry)[i];if(entry->state==PR_UNUSED)continue;
  if(!populated||!entry->pid)return false;
  unsigned j=0;while(j<PS_MAX_SLOTS&&s->slots[j].pid!=entry->pid)++j;
  if(j==PS_MAX_SLOTS||++seen[j]!=1)return false;
 }
 if(populated)for(unsigned i=0;i<PS_MAX_SLOTS;i++)if(seen[i]!=1)return false;
 return true;
}
static void publish_initial(struct rt862_bank *b,const struct dpr_service *d,uint64_t live,uint16_t cs,uint16_t ss,bool populated){
 volatile unsigned char *bytes=(void *)b;for(size_t i=0;i<sizeof *b;i++)bytes[i]=0;
 b->safe=live;b->cs=cs;b->ss=ss;
 if(populated)for(unsigned i=0;i<PS_MAX_SLOTS;i++){
  const struct ps_slot *slot=&d->dispatcher.slots[i];
  b->slots[i]=(struct rt862_bank_slot){.pid=slot->pid,.handle=slot->handle,.root=slot->user_root,.context={.pc=S846_CODE,.sp=S846_STACK+PAGE,.status=2,.cs=cs,.ss=ss}};
 }
}
#endif
bool rt862_bank_init(struct rt862_bank *b,struct dpr_service *d,uint64_t live,uint16_t cs,uint16_t ss){
 if(!layout(b,d,0,0,1,0,0,1)||kr132_enabled(&d->dispatcher.dynamic_slots)||b->safe||d->dispatcher.current!=-1||d->dispatcher.dispatches||live!=d->dispatcher.safe_root)return false;
#ifdef STYLEOS_KERNEL_CAPACITY_32
 if(!initial_view(d,live,cs,ss,true))return false;
 publish_initial(b,d,live,cs,ss,true);return true;
#else
 struct rt862_bank v={.safe=live,.cs=cs,.ss=ss};
 for(unsigned i=0;i<PS_MAX_SLOTS;i++){const struct ps_slot *s=&d->dispatcher.slots[i];const struct pr_entry *p=pr_find(d->dispatcher.registry,s->pid);if(!p||p->state!=PR_READY)return false;v.slots[i]=(struct rt862_bank_slot){.pid=s->pid,.handle=s->handle,.root=s->user_root,.context={.pc=S846_CODE,.sp=S846_STACK+PAGE,.status=2,.cs=cs,.ss=ss}};}
 if(!binding(&v,d))return false;
 *b=v;return true;
#endif
}
bool rt862_bank_enter(const struct rt862_bank *b,const struct dpr_service *d,const struct rt862_selection *t,uint64_t live,struct up_context *out){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),out,sizeof *out,_Alignof(struct up_context))||!ticket(b,d,t,live))return false;
 *out=rt862_records_const(b)[t->slot].context;out->status|=IF;return true;
}
enum ps_status rt862_bank_tick(struct rt862_bank *b,struct dpr_service *d,const struct rt862_selection *t,uint64_t live,const struct rt860_tick *r){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),r,sizeof *r,_Alignof(struct rt860_tick))||!ticket(b,d,t,live)||r->slot!=t->slot||r->dispatch!=t->dispatch||r->pid!=t->pid||r->handle!=t->handle||r->safe_root!=live||r->child_root!=t->child_root)return PS_EVIDENCE;
 struct s846_extent e=rt862_exec_extent(b,t->slot);
 struct rt860_bounds bounds={{s846_code(e),s846_code(e)+e.code*PAGE},{s846_stack(e),s846_stack(e)+e.stack*PAGE},{S846_IST,S846_IST+PAGE},b->cs,b->ss};struct s847_raw saved;
 enum ps_status status=dpr_tick_860(d,&bounds,r,&saved);if(status!=PS_OK)return status;
 struct up_context c={.pc=saved.rip,.sp=saved.rsp,.cs=saved.cs,.ss=saved.ss,.status=saved.rflags&~IF};for(unsigned i=0;i<15;i++)c.gpr[i]=saved.gpr[i];
 rt862_records(b)[t->slot].context=c;return PS_OK;
}
enum ps_status rt862_bank_finish(struct rt862_bank *b,struct dpr_service *d,const struct rt862_selection *t,uint64_t live,uint64_t safe_flags,const struct s847_raw *f,uint64_t va,uint64_t cr2){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),f,sizeof *f,_Alignof(struct s847_raw))||!ticket(b,d,t,live)||(safe_flags&~UINT64_C(0x8d7))||!(safe_flags&2)||(f->rflags&0x202)!=0x202||f->rsp<=s846_stack(rt862_exec_extent(b,t->slot)))return PS_EVIDENCE;
 struct s847_raw normalized=*f;normalized.rflags&=~IF;struct up_context decoded;struct up_event event;
 if(!s875_decode(&normalized,va,cr2,t->child_root,b->cs,b->ss,rt862_exec_extent(b,t->slot),&decoded,&event))return PS_EVIDENCE;
 enum ps_event end;
 if(event.kind==UP_FAULT)end=PS_FAULT;
 else if(event.vector==128&&f->gpr[0]==S847_CALL_EXIT&&!cr2)end=PS_EXIT;
 else return PS_EVIDENCE;
 enum ps_status status=dpr_observe(d,t->slot,t->handle,t->child_root,live,end);if(status!=PS_OK)return status;
 volatile unsigned char *p=(void *)&rt862_records(b)[t->slot].context;for(size_t i=0;i<sizeof(struct up_context);i++)p[i]=0;
 return PS_OK;
}

bool rt862_bank_open(struct rt862_bank *b,struct dpr_service *d,uint64_t live,uint16_t cs,uint16_t ss){
 if(!layout(b,d,0,0,1,0,0,1)||kr132_enabled(&d->dispatcher.dynamic_slots)||!zero(b,sizeof *b)||d->dispatcher.current!=-1||live!=d->dispatcher.safe_root||ws_snapshot(d->windows,0,0))return false;
#ifdef STYLEOS_KERNEL_CAPACITY_32
 if(!initial_view(d,live,cs,ss,false))return false;
 publish_initial(b,d,live,cs,ss,false);return true;
#else
 struct rt862_bank v={.safe=live,.cs=cs,.ss=ss};
 if(!binding(&v,d))return false;
 *b=v;return true;
#endif
}
bool rt862_bank_configure(struct rt862_bank *b,const struct dpr_service *d,struct kr132_allocator a){
 if(!layout(b,d,0,0,1,0,0,1)||!root(b->safe)||b->safe!=d->dispatcher.safe_root||
    (b->cs&7)!=3||(b->ss&7)!=3||b->cs<11||b->ss<11||b->cs==b->ss||
    kr132_enabled(&b->dynamic_slots)||!kr132_enabled(&d->dispatcher.dynamic_slots)||
    d->dispatcher.current!=-1||d->dispatcher.next||d->dispatcher.dispatches||ps_capacity(&d->dispatcher)||
    pr_snapshot(d->dispatcher.registry,0,0,true)||ws_snapshot(d->windows,0,0)||!zero(b->slots,sizeof b->slots))return false;
#ifdef STYLEOS_OWNED_SHELL_865
 if(!zero(b->extents,sizeof b->extents))return false;
#endif
 return kr132_configure(&b->dynamic_slots,a);
}
static bool slot_admissible(const struct rt862_bank *b,const struct dpr_service *d,unsigned slot){
 unsigned bc=rt862_capacity(b),sc=ps_capacity(&d->dispatcher);
 return (slot<bc||(slot==bc&&kr132_enabled(&b->dynamic_slots)))&&
        (slot<sc||(slot==sc&&kr132_enabled(&d->dispatcher.dynamic_slots)));
}
enum ps_status rt862_bank_admit(struct rt862_bank *b,struct dpr_service *d,uint64_t live,unsigned slot,uint64_t handle,uint64_t child,const char *name,uint32_t *pid){
 if(!layout(b,d,pid,sizeof *pid,_Alignof(uint32_t),0,0,1)||!name||!binding(b,d)||live!=b->safe||d->dispatcher.current!=-1||!slot_admissible(b,d,slot)||!handle||!root(child)||child==live)return PS_EVIDENCE;
 if(slot<rt862_capacity(b)&&rt862_records_const(b)[slot].pid)return PS_STATE;
 /* Copy the trusted, bounded name before mutating the registry. */
 char label[PR_LABEL_BYTES]={0};unsigned i=0;
 for(;i<sizeof label;i++){label[i]=name[i];if(!label[i])break;}
 if(i==sizeof label||!i)return PS_ARGUMENT;
 bool grew=slot==rt862_capacity(b);
 if(grew&&!kr132_grow(&b->dynamic_slots,sizeof(struct rt862_bank_slot)))return PS_FULL;
 uint32_t assigned=0;enum ps_status status=dpr_admit(d,slot,handle,child,0,label,&assigned);
 if(status!=PS_OK){if(grew)kr132_reclaim(&b->dynamic_slots,sizeof(struct rt862_bank_slot));return status;}
 rt862_records(b)[slot]=(struct rt862_bank_slot){.pid=assigned,.handle=handle,.root=child,.context={.pc=S846_CODE,.sp=S846_STACK+PAGE,.status=2,.cs=b->cs,.ss=b->ss}};
 if(kr132_enabled(&b->dynamic_slots))rt862_records(b)[slot].extent=(struct s846_extent){.code=1,.data=1,.stack=1};
 *pid=assigned;return PS_OK;
}
#ifdef STYLEOS_OWNED_SHELL_865
/* Only a trusted, serialized supervisor may change the state of a saved
 * context. Caller independently proves the wait condition or wake event.
 * This API does not acquire an event, consume a queue or accept a user pointer. */
static enum ps_status wait_state(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,
 enum rt865_wait_kind kind,uint64_t token,bool waiting){
 if(!layout(b,d,0,0,1,0,0,1)||!binding(b,d)||live!=b->safe||
    slot>=rt862_capacity(b)||!pid||!handle)return PS_EVIDENCE;
 if(d->dispatcher.current!=-1)return PS_STATE;
 struct rt862_bank_slot *c=&rt862_records(b)[slot];
 const struct pr_entry *p=pr_find(d->dispatcher.registry,pid);
 if(!p||c->pid!=pid||c->handle!=handle||c->root!=child||
    !wait_token_valid(kind,token))return PS_EVIDENCE;
 if(p->state!=(waiting?PR_READY:PR_WAITING))return PS_STATE;
 if(waiting?(c->wait.kind||c->wait.token):(c->wait.kind!=(uint64_t)kind||c->wait.token!=token))return PS_EVIDENCE;
 /* Leave sufficient serial space for wake and terminal cleanup. */
 if(d->dispatcher.registry->change_serial>UINT64_MAX-3u)return PS_EXHAUSTED;
 if(pr_transition(d->dispatcher.registry,pid,handle,waiting?PR_WAITING:PR_READY)!=PR_OK)return PS_REGISTRY_ERROR;
 c->wait=waiting?(struct rt865_wait){kind,token}:(struct rt865_wait){0};return PS_OK;
}
enum ps_status rt865_bank_wait_state(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,bool waiting){
 return wait_state(b,d,live,slot,pid,handle,child,RT865_WAIT_NONE,0,waiting);
}
enum ps_status rt865_bank_wait_event(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,enum rt865_wait_kind kind,uint64_t token,bool waiting){
 if(kind==RT865_WAIT_NONE||!wait_token_valid(kind,token))return PS_EVIDENCE;
 return wait_state(b,d,live,slot,pid,handle,child,kind,token,waiting);
}
static enum ps_status finish_ready(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,bool authorized,enum pr_state target){
 if(!authorized||!layout(b,d,0,0,1,0,0,1)||!binding(b,d)||
    live!=b->safe||slot>=rt862_capacity(b)||!pid||!handle)return PS_EVIDENCE;
 if(d->dispatcher.current!=-1)return PS_STATE;
 struct rt862_bank_slot *c=&rt862_records(b)[slot];
 const struct pr_entry *p=pr_find(d->dispatcher.registry,pid);
 if(!p||c->pid!=pid||c->handle!=handle||c->root!=child)return PS_EVIDENCE;
 if(p->state!=PR_READY&&p->state!=PR_WAITING)return PS_STATE;
 if(d->dispatcher.registry->change_serial>UINT64_MAX-2u)return PS_EXHAUSTED;
 if(pr_transition_from(d->dispatcher.registry,pid,handle,p->state,target)!=PR_OK)
  return PS_REGISTRY_ERROR;
 c->wait=(struct rt865_wait){0};
 volatile unsigned char *bytes=(void *)&c->context;
 for(size_t i=0;i<sizeof c->context;i++)bytes[i]=0;
 ws_reap_dead_owners(d->windows,d->dispatcher.registry);
 return PS_OK;
}
enum ps_status rt865_bank_stop_ready(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,bool authorized){
 return finish_ready(b,d,live,slot,pid,handle,child,authorized,PR_EXITED);
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Trusted supervisor authenticates the distinct sibling and actual CPU
 * return before this call, after all CPUs have joined. Recheck the raw
 * frame and owning process state here. A fatal sibling ends its process. */
enum ps_status rt132_bank_thread_terminal_extent(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,
 const struct s847_raw *f,uint64_t va,uint64_t cr2,size_t lane,struct s846_extent actual){
 if(!f||!layout(b,d,f,sizeof *f,_Alignof(struct s847_raw),0,0,1)||!binding(b,d)||
    slot>=rt862_capacity(b)||live!=b->safe)return PS_EVIDENCE;
 const struct pr_entry *p=pr_find(d->dispatcher.registry,pid);
 if(!p||p->state!=PR_READY||p->page_root!=child||p->scheduler_handle!=handle)return PS_EVIDENCE;
 const struct s846_extent image=rt862_extent(b,slot);
 if(!s846_extent_valid(actual)||actual.code!=image.code||actual.data!=image.data||s846_code(actual)!=s846_code(image)||s846_data(actual)!=s846_data(image))return PS_EVIDENCE;
 enum rt865_frame_kind k=s132_classify_cpu_frame(f,va,cr2,child,live,b->cs,b->ss,false,actual,lane);
 if(k!=RT865_TERMINAL&&k!=RT865_USER_FAULT)return PS_EVIDENCE;
 return finish_ready(b,d,live,slot,pid,handle,child,true,k==RT865_TERMINAL&&f->vector==128?PR_EXITED:PR_FAULTED);
}
enum ps_status rt132_bank_thread_terminal(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child,
 const struct s847_raw *f,uint64_t va,uint64_t cr2,size_t lane){
 if(!b||slot>=rt862_capacity(b))return PS_EVIDENCE;
 return rt132_bank_thread_terminal_extent(b,d,live,slot,pid,handle,child,f,va,cr2,lane,rt862_exec_extent(b,slot));
}
#endif
#endif
enum ps_status rt862_bank_release(struct rt862_bank *b,struct dpr_service *d,uint64_t live,unsigned slot,uint32_t pid,uint64_t handle,uint64_t child){
 if(!layout(b,d,0,0,1,0,0,1)||!binding(b,d)||live!=b->safe||d->dispatcher.current!=-1||slot>=rt862_capacity(b)||!pid)return PS_EVIDENCE;
 struct rt862_bank_slot *c=&rt862_records(b)[slot];
 if(c->pid!=pid||c->handle!=handle||c->root!=child||!zero(&c->context,sizeof c->context))return PS_EVIDENCE;
 for(unsigned i=0;i<ws_capacity(d->windows);i++)if(ws_records_const(d->windows)[i].id&&ws_records_const(d->windows)[i].owner_pid==pid)return PS_STATE;
 enum ps_status status=dpr_release(d,slot,handle);if(status!=PS_OK)return status;
 volatile unsigned char *p=(void *)c;for(size_t i=0;i<sizeof *c;i++)p[i]=0;
#ifdef STYLEOS_OWNED_SHELL_865
 if(!kr132_enabled(&b->dynamic_slots))b->extents[slot]=(struct s846_extent){0};
#endif
 kr132_reclaim(&b->dynamic_slots,sizeof(struct rt862_bank_slot));
 return PS_OK;
}

#if (defined(STYLEOS_TEST_RUNTIME_SYSCALL_863) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/user_copy_772.h>
enum ps_status rt863_bank_admit_initial(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,uint64_t handle,uint64_t child,const char *name,
 const struct up_context *initial,uint32_t *pid)
{
 /* Validate all independently owned objects before reading initial or
  * changing the registry. Copy once under the serialized supervisor. */
 if(!layout(b,d,initial,sizeof *initial,_Alignof(struct up_context),
            pid,sizeof *pid,_Alignof(uint32_t))||
    !binding(b,d)||live!=b->safe||d->dispatcher.current!=-1||
    !slot_admissible(b,d,slot))return PS_EVIDENCE;
 const struct up_context proposed=*initial;
 if(!context(b,&proposed,(struct s846_extent){.code=1,.data=1,.stack=1})||proposed.status!=2||(proposed.sp&15u))
    return PS_EVIDENCE;
 uint32_t assigned=0;
 enum ps_status status=rt862_bank_admit(b,d,live,slot,handle,child,name,&assigned);
 if(status!=PS_OK)return status;
 /* No further fallible operation and no dispatch can interleave here.
  * The sole published context is the validated loader-supplied state. */
 rt862_records(b)[slot].context=proposed;
 *pid=assigned;
 return PS_OK;
}

#if defined(STYLEOS_DYNAMIC_BACKING_CANDIDATE_132) && defined(STYLEOS_OWNED_SHELL_865)
#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_INTEGRATED_RUNTIME_864)
static bool smp_bank_shape(const struct rt862_bank *,const struct dpr_service *);
static bool smp_bank_span(const struct rt862_bank *,const struct dpr_service *,const void *,size_t,size_t);
#endif
/* Do not trust a layout record detached from its bytes. Re-inspect the ELF
 * and compare the entire staged image, including BSS, padding and stack.
 * No write to the detached backing on rejection. */
enum ps_status rt132_bank_admit_image(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,const struct s842_root *safe,const struct s842_cache *cache,
 const struct nb132_bank *backing,const struct s846_guard *guard,const struct nr132_root *child,
 const uint8_t *elf,size_t bytes,const uint8_t hash[32],const char *name,const struct up_context *initial,uint32_t *pid){
 if(!layout(b,d,child,sizeof *child,_Alignof(struct nr132_root),initial,sizeof *initial,_Alignof(struct up_context))||
    !layout(b,d,elf,bytes,1,hash,32,1)||!layout(b,d,pid,sizeof *pid,_Alignof(uint32_t),0,0,1)||
    !kr132_enabled(&b->dynamic_slots)||!safe||
#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_INTEGRATED_RUNTIME_864)
    !(d->dispatcher.lanes?(smp_bank_shape(b,d)&&smp_bank_span(b,d,pid,sizeof *pid,_Alignof(uint32_t))):binding(b,d))||
#else
    !binding(b,d)||
#endif
#ifndef STYLEOS_PM132_NATIVE_EXECUTOR
    live!=safe->built.root||
#endif
    live!=b->safe||
    d->dispatcher.current!=-1||!slot_admissible(b,d,slot)||rt862_slot_const(b,slot)->pid||
    !nb132_image_source(backing,elf,bytes)||!nb132_external(backing,hash,32,1)||
    !nb132_external(backing,initial,sizeof *initial,_Alignof(struct up_context))||
    !nb132_external(backing,pid,sizeof *pid,_Alignof(uint32_t))||
    !nr132_audit(safe,cache,backing,slot,guard,child))return PS_EVIDENCE;
 /* Output cannot alias input objects, even if they are supervisor memory. */
 const void *ptr[]={child,initial,elf,hash,safe,cache,guard,backing};
 const size_t len[]={sizeof *child,sizeof *initial,bytes,32,sizeof *safe,sizeof *cache,guard?sizeof *guard:0,sizeof *backing};
 for(unsigned i=0;i<sizeof ptr/sizeof ptr[0];i++)if(len[i]&&(!region(ptr[i],len[i],1)||!apart(pid,sizeof *pid,ptr[i],len[i])))return PS_ARGUMENT;
 if(!apart(pid,sizeof *pid,safe->plan.tables,safe->plan.capacity*PAGE))return PS_ARGUMENT;
 const struct s846_extent e=child->extent;
 struct nai75_layout image;
 if(nai75_inspect(elf,bytes,hash,e.stack,&image)!=NTE_OK||!s846_same_extent(nai75_extent(&image),e)||image.total_pages!=child->backing.image.pages||
    initial->pc!=image.entry||initial->sp!=s846_stack(e)+e.stack*PAGE||initial->status!=2||!context(b,initial,e))return PS_EVIDENCE;
 const uint8_t *staged=nb132_image_alias(backing,slot,child->backing);if(!staged)return PS_EVIDENCE;
 size_t data_start=(size_t)e.code*PAGE;
 for(size_t i=0;i<(size_t)image.total_pages*PAGE;i++){
  uint8_t expected=i<image.code_file?elf[image.code_offset+i]:
   i>=data_start&&i-data_start<image.data_file?elf[image.data_offset+i-data_start]:0;
  if(staged[i]!=expected)return PS_EVIDENCE;
 }
 const struct up_context proposed=*initial;uint32_t assigned=0;
#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_INTEGRATED_RUNTIME_864)
 if(d->dispatcher.lanes)return rt132_smp_admit_context(b,d,live,slot,child->backing.image.generation,child->root.built.root,name,e,&proposed,pid);
#endif
 enum ps_status status=rt862_bank_admit(b,d,live,slot,child->backing.image.generation,child->root.built.root,name,&assigned);
 if(status!=PS_OK)return status;
 rt862_records(b)[slot].extent=e;rt862_records(b)[slot].context=proposed;*pid=assigned;return PS_OK;
}
#endif

#if defined(STYLEOS_INTEGRATED_RUNTIME_864) || defined(STYLEOS_TEST_RUNTIME_IMAGE_ADMISSION_865)
#if !(defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
#error verified image admission requires lease-bound root metadata
#endif
static bool root_table_capacity(const struct s846_root *child){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 return child->plan.capacity&&child->plan.capacity<=PG_TABLE_PAGES&&child->built.used==child->plan.capacity;
#else
 return child->plan.capacity==PG_TABLE_PAGES;
#endif
}
enum ps_status rt865_bank_admit_image(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,const struct s846_root *child,const struct s844_lease *lease,
 const struct nte_loaded *image,const char *name,const struct up_context *initial,uint32_t *pid)
{
 if(!layout(b,d,child,sizeof *child,_Alignof(struct s846_root),lease,sizeof *lease,_Alignof(struct s844_lease))||
    !layout(b,d,image,sizeof *image,_Alignof(struct nte_loaded),initial,sizeof *initial,_Alignof(struct up_context))||
    !layout(b,d,pid,sizeof *pid,_Alignof(uint32_t),0,0,1)||
    !apart(child,sizeof *child,image,sizeof *image)||!apart(child,sizeof *child,initial,sizeof *initial)||
    !apart(lease,sizeof *lease,image,sizeof *image)||!apart(lease,sizeof *lease,initial,sizeof *initial)||
    !apart(pid,sizeof *pid,child,sizeof *child)||!apart(pid,sizeof *pid,lease,sizeof *lease)||
    !apart(pid,sizeof *pid,image,sizeof *image)||!apart(pid,sizeof *pid,initial,sizeof *initial)||
    !slot_admissible(b,d,slot)||slot>=S846_ROOT_COUNT||slot>=PS_MAX_SLOTS||!child->ready||child->built.error!=PG_OK||
    !root(child->built.root)||child->built.root==live||child->built.root!=child->plan.tables_pa||
    !child->built.used||child->built.used>child->plan.capacity||!root_table_capacity(child)||
    child->plan.arch!=PG_X86||child->plan.count<3||child->plan.count>PG_MAX_MAPS||pg_plan_count(&child->plan)!=child->plan.count||
    !root(lease->pa)||lease->pa>(UINT64_C(1)<<47)-3*PAGE||lease->pages!=3||
    lease->owner!=S846_OWNER_A+slot||!lease->generation||
    child->lease.pa!=lease->pa||child->lease.owner!=lease->owner||
    child->lease.pages!=lease->pages||child->lease.generation!=lease->generation||
    !image->code_bytes||image->code_bytes>image->memory_bytes||image->memory_bytes>PAGE||
    image->entry<S846_CODE||image->entry-S846_CODE>=image->code_bytes||
    initial->pc!=image->entry)return PS_EVIDENCE;
 const uint64_t vas[3]={S846_CODE,S846_DATA,S846_STACK};
 for(unsigned i=0;i<3;i++){
  const struct pg_mapping *m=&child->plan.maps[child->plan.count-3+i];
  if(m->va!=vas[i]||m->pa!=lease->pa+i*PAGE||m->bytes!=PAGE||
     m->flags!=(i?PG_WRITE:PG_EXEC))return PS_EVIDENCE;
 }
 return rt863_bank_admit_initial(b,d,live,slot,lease->generation,child->built.root,name,initial,pid);
}

#ifdef STYLEOS_OWNED_SHELL_865
enum ps_status rt875_bank_admit_image(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,const struct s846_root *child,const struct s844_lease *lease,
 const struct nai75_layout *image,const char *name,const struct up_context *initial,uint32_t *pid){
 if(!layout(b,d,child,sizeof *child,_Alignof(struct s846_root),lease,sizeof *lease,_Alignof(struct s844_lease))||
    !layout(b,d,image,sizeof *image,_Alignof(struct nai75_layout),initial,sizeof *initial,_Alignof(struct up_context))||
    !layout(b,d,pid,sizeof *pid,_Alignof(uint32_t),0,0,1)||
    !apart(child,sizeof *child,image,sizeof *image)||!apart(child,sizeof *child,initial,sizeof *initial)||
    !apart(lease,sizeof *lease,image,sizeof *image)||!apart(lease,sizeof *lease,initial,sizeof *initial)||
    !apart(pid,sizeof *pid,child,sizeof *child)||!apart(pid,sizeof *pid,lease,sizeof *lease)||
    !apart(pid,sizeof *pid,image,sizeof *image)||!apart(pid,sizeof *pid,initial,sizeof *initial)||
    !binding(b,d)||live!=b->safe||d->dispatcher.current!=-1||
    !slot_admissible(b,d,slot)||slot>=S846_ROOT_COUNT||slot>=PS_MAX_SLOTS||!child->ready||child->built.error!=PG_OK||
    !root(child->built.root)||child->built.root==live||child->built.root!=child->plan.tables_pa||
    !child->built.used||child->built.used>child->plan.capacity||!root_table_capacity(child)||
    child->plan.arch!=PG_X86||child->plan.count<3||child->plan.count>PG_MAX_MAPS||pg_plan_count(&child->plan)!=child->plan.count||
    !root(lease->pa)||lease->owner!=S846_OWNER_A+slot||!lease->generation||
    child->lease.pa!=lease->pa||child->lease.owner!=lease->owner||
    child->lease.pages!=lease->pages||child->lease.generation!=lease->generation)return PS_EVIDENCE;
 struct s846_extent e=nai75_extent(image);
 if(s846_explicit(e))return PS_EVIDENCE;
 if(!extent_valid(e)||lease->pages!=e.code+e.data+e.stack||image->total_pages!=lease->pages||
    lease->pa>(UINT64_C(1)<<47)-lease->pages*PAGE||
    !image->code_file||image->code_file>image->code_mem||
    image->code_mem>e.code*PAGE||image->code_mem<=(e.code-1u)*PAGE||
    !image->data_mem||image->data_file>image->data_mem||
    image->data_mem>e.data*PAGE||image->data_mem<=(e.data-1u)*PAGE||
    image->entry<S846_CODE||image->entry-S846_CODE>=image->code_file||
    initial->pc!=image->entry||initial->sp!=s846_stack(e)+e.stack*PAGE||
    initial->status!=2||!context(b,initial,e))return PS_EVIDENCE;
 const uint64_t vas[3]={S846_CODE,S846_DATA,S846_STACK};
 const unsigned pages[3]={e.code,e.data,e.stack};
 uint64_t pa=lease->pa;
 for(unsigned i=0;i<3;i++){
  const struct pg_mapping *m=&child->plan.maps[child->plan.count-3+i];
  if(m->va!=vas[i]||m->pa!=pa||m->bytes!=pages[i]*PAGE||m->flags!=(i?PG_WRITE:PG_EXEC))return PS_EVIDENCE;
  pa+=pages[i]*PAGE;
 }
 const struct up_context proposed=*initial;
 uint32_t assigned=0;
 enum ps_status status=rt862_bank_admit(b,d,live,slot,lease->generation,child->built.root,name,&assigned);
 if(status!=PS_OK)return status;
 if(kr132_enabled(&b->dynamic_slots))rt862_records(b)[slot].extent=e;else b->extents[slot]=e;
 rt862_records(b)[slot].context=proposed;*pid=assigned;
 return PS_OK;
}
#endif

enum ps_status rt865_launch_prepared(struct rt862_bank *b,struct dpr_service *d,
 uint64_t live,unsigned slot,const struct s846_root *child,const struct s844_arena *arena,
 const struct s844_lease *lease,const struct rt865_launch_request *request,
 uint8_t *scratch,size_t capacity,bool (*audit)(void *),void *opaque,
 struct nte_loaded *image,uint32_t *pid)
{
 if(!layout(b,d,child,sizeof *child,_Alignof(struct s846_root),
            lease,sizeof *lease,_Alignof(struct s844_lease))||
    !region(arena,sizeof *arena,_Alignof(struct s844_arena))||
    !region(request,sizeof *request,_Alignof(struct rt865_launch_request))||
    !region(scratch,capacity,1)||!capacity||
    !region(image,sizeof *image,_Alignof(struct nte_loaded))||
    !region(pid,sizeof *pid,_Alignof(uint32_t))||!audit||
    !slot_admissible(b,d,slot)||slot>=S846_ROOT_COUNT||slot>=PS_MAX_SLOTS||
    !binding(b,d)||live!=b->safe||d->dispatcher.current!=-1||
    !child->ready||child->built.error!=PG_OK||!root(child->built.root)||
    child->built.root==live||child->built.root!=child->plan.tables_pa||
    !root_table_capacity(child)||
    (uintptr_t)child->plan.tables!=child->plan.tables_pa||
    !region(child->plan.tables,child->plan.capacity*PAGE,PG_PAGE)||
    lease->owner!=S846_OWNER_A+slot||lease->pages!=3||
    child->lease.pa!=lease->pa||child->lease.generation!=lease->generation||
    child->lease.owner!=lease->owner||child->lease.pages!=lease->pages||
    !s844_lease_live(arena,*lease))return PS_EVIDENCE;
 if(rt862_slot_const(b,slot)->pid)return PS_STATE;
 /* Never let a reader's scratch or output alias the dispatcher, bank,
  * registry, root descriptors, target tables, arena or request. Other
  * live architecture objects remain the trusted caller's responsibility. */
 const void *ptr[]={b,d,d->dispatcher.registry,d->windows,child,arena,lease,
  request,scratch,image,pid,(const void *)(uintptr_t)arena->base,child->plan.tables};
 const size_t bytes[]={sizeof *b,sizeof *d,sizeof *d->dispatcher.registry,sizeof *d->windows,
  sizeof *child,sizeof *arena,sizeof *lease,sizeof *request,capacity,sizeof *image,
  sizeof *pid,S844_BYTES,child->plan.capacity*PAGE};
 for(unsigned i=0;i<sizeof ptr/sizeof ptr[0];i++){
  if(!region(ptr[i],bytes[i],1)||!kr132_separate(&b->dynamic_slots,sizeof(struct rt862_bank_slot),ptr[i],bytes[i])||!kr132_separate(&d->dispatcher.dynamic_slots,sizeof(struct ps_slot),ptr[i],bytes[i])||!kr132_separate(&d->dispatcher.registry->dynamic_processes,sizeof(struct pr_entry),ptr[i],bytes[i])||!kr132_separate(&d->windows->dynamic_windows,sizeof(struct ws_window),ptr[i],bytes[i]))return PS_ARGUMENT;
  for(unsigned j=0;j<i;j++)if(!apart(ptr[i],bytes[i],ptr[j],bytes[j]))return PS_ARGUMENT;
 }
 const struct rt865_launch_request copy=*request;
 unsigned n=0;while(n<sizeof copy.name&&copy.name[n])++n;
 if(!n||n==sizeof copy.name)return PS_ARGUMENT;
 if(!audit(opaque))return PS_EVIDENCE;
 struct nte_loaded loaded={0};
 enum nte_status status=s865_load_owned(arena,*lease,&copy.source,scratch,capacity,&loaded);
 volatile uint8_t *wipe=scratch;for(size_t i=0;i<capacity;i++)wipe[i]=0;
 if(status!=NTE_OK||!s844_lease_live(arena,*lease)||!audit(opaque))return PS_EVIDENCE;
 struct up_context initial={.pc=loaded.entry,.sp=S846_STACK+PAGE,.status=2,.cs=b->cs,.ss=b->ss};
 for(unsigned i=0;i<15;i++)initial.gpr[i]=copy.gpr[i];
 uint32_t assigned=0;
 enum ps_status result=rt865_bank_admit_image(b,d,live,slot,child,lease,&loaded,copy.name,&initial,&assigned);
 if(result!=PS_OK)return result;
 *image=loaded;*pid=assigned;return PS_OK;
}
#endif

/* Supervisor receipt after actual trap, safe-root restoration and FP save.
 * RANGE only validates a user interval; no user dereference. A returning
 * syscall is a scheduling boundary: save the result, transition to READY,
 * and let the existing dispatcher choose the next context. */
enum ps_status rt863_bank_syscall(struct rt862_bank *b,struct dpr_service *d,
 const struct rt862_selection *t,uint64_t live,uint64_t safe_flags,
 const struct s847_raw *f,uint64_t va,uint64_t cr2){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),f,sizeof *f,_Alignof(struct s847_raw))||
    !ticket(b,d,t,live)||(safe_flags&~UINT64_C(0x8d7))||!(safe_flags&2)||
    (f->rflags&0x202)!=0x202||f->rsp<=s846_stack(rt862_exec_extent(b,t->slot))||cr2||f->vector!=128||
    f->gpr[0]==S847_CALL_EXIT)return PS_EVIDENCE;
 struct s847_raw normalized=*f;normalized.rflags&=~IF;
 struct up_context saved;struct up_event event;
 const struct s846_extent extent=rt862_exec_extent(b,t->slot);
 if(!s875_decode(&normalized,va,cr2,t->child_root,b->cs,b->ss,extent,&saved,&event)||
    event.kind!=UP_EVENT_NONE||!context(b,&saved,extent))return PS_EVIDENCE;
 uint64_t result=UC772_BAD;
 if(f->gpr[0]==S847_CALL_YIELD)result=0;
 else if(f->gpr[0]==S847_CALL_RANGE){size_t offset=0;
    result=uc772_plan(event.active_root,t->child_root,s846_data(rt862_extent(b,t->slot)),f->gpr[1],f->gpr[2],&offset);}
 saved.gpr[0]=result;
 enum ps_status status=dpr_observe(d,t->slot,t->handle,t->child_root,live,PS_YIELD);
 if(status!=PS_OK)return status;
 rt862_records(b)[t->slot].context=saved;return PS_OK;
}
#endif

#ifdef STYLEOS_TEST_RUNTIME_COOP_863
#include <styleos/user_copy_772.h>
/* Separate IF=0 integer-only fixture. No fabricated interrupt bit and no
 * relaxation of the existing timer-profile gates. */
bool rt863_coop_enter(const struct rt862_bank *b,const struct dpr_service *d,
 const struct rt862_selection *t,uint64_t live,struct up_context *out){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),out,sizeof *out,_Alignof(struct up_context))||!ticket(b,d,t,live))return false;
 *out=rt862_records_const(b)[t->slot].context;return true;
}
enum ps_status rt863_coop_commit(struct rt862_bank *b,struct dpr_service *d,
 const struct rt862_selection *t,uint64_t live,uint64_t flags,
 const struct s847_raw *f,uint64_t va,uint64_t cr2){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),f,sizeof *f,_Alignof(struct s847_raw))||
    !ticket(b,d,t,live)||(flags&~UINT64_C(0x8d7))||!(flags&2)||f->rsp<=s846_stack(rt862_exec_extent(b,t->slot)))return PS_EVIDENCE;
 struct up_context saved;struct up_event event;
 if(!s847_decode(f,va,cr2,t->child_root,b->cs,b->ss,&saved,&event)||!context(b,&saved,(struct s846_extent){.code=1,.data=1,.stack=1}))return PS_EVIDENCE;
 enum ps_event kind=PS_YIELD;
 if(event.kind==UP_FAULT)kind=PS_FAULT;
 else if(cr2)return PS_EVIDENCE;
 else if(f->gpr[0]==S847_CALL_EXIT)kind=PS_EXIT;
 else if(f->gpr[0]==S847_CALL_YIELD)saved.gpr[0]=0;
 else if(f->gpr[0]==S847_CALL_RANGE){size_t off=0;saved.gpr[0]=uc772_plan(event.active_root,t->child_root,s846_data(rt862_extent(b,t->slot)),f->gpr[1],f->gpr[2],&off);}
 else saved.gpr[0]=UC772_BAD;
 enum ps_status status=dpr_observe(d,t->slot,t->handle,t->child_root,live,kind);
 if(status!=PS_OK)return status;
 if(kind==PS_YIELD)rt862_records(b)[t->slot].context=saved;
 else{volatile unsigned char *q=(void *)&rt862_records(b)[t->slot].context;for(size_t i=0;i<sizeof saved;i++)q[i]=0;}
 return PS_OK;
}
#endif

#if (defined(STYLEOS_TEST_RUNTIME_SYSCALL_863) || defined(STYLEOS_OWNED_SHELL_865))
/* Unified supervisor receipt, after the architecture has authenticated the
 * real trap, suspended FP, restored the safe root/stack and retired the IRQ.
 * A software receipt cannot itself prove any of those hardware facts. */
enum ps_status rt863_bank_event(struct rt862_bank *b,struct dpr_service *d,
 const struct rt862_selection *t,uint64_t live,const struct rt860_tick *r,uint64_t cr2){
 if(!layout(b,d,t,sizeof *t,_Alignof(struct rt862_selection),r,sizeof *r,_Alignof(struct rt860_tick))||
    !ticket(b,d,t,live)||r->slot!=t->slot||r->dispatch!=t->dispatch||r->pid!=t->pid||
    r->handle!=t->handle||r->child_root!=t->child_root||r->safe_root!=live||r->vector!=r->frame.vector)return PS_EVIDENCE;
#ifdef STYLEOS_INTEGRATED_RUNTIME_864
 /* Recheck the original raw receipt on the safe root. Never commit a
  * normalized user context or execute a syscall from an invalid stack. */
 if(s875_classify_native_frame(&r->frame,r->frame_va,cr2,t->child_root,live,b->cs,b->ss,r->vector==0x50,rt862_exec_extent(b,t->slot))==RT865_USER_FAULT){
  if((r->safe_flags&~UINT64_C(0x8d7))||!(r->safe_flags&2)||
     r->isr!=(r->vector==0x50)||r->eoi!=(r->vector==0x50))return PS_EVIDENCE;
  enum ps_status status=dpr_observe(d,t->slot,t->handle,t->child_root,live,PS_FAULT);
  if(status!=PS_OK)return status;
  volatile unsigned char *p=(void *)&rt862_records(b)[t->slot].context;
  for(size_t i=0;i<sizeof(struct up_context);i++)p[i]=0;
  return PS_OK;
 }
#endif
 if(r->vector==0x50){
  if(cr2||r->isr!=1||r->eoi!=1)return PS_EVIDENCE;
  return rt862_bank_tick(b,d,t,live,r);
 }
 if(r->isr||r->eoi||(r->vector!=128&&r->vector!=14
#if (defined(STYLEOS_TEST_FOUR_GUEST_864) || defined(STYLEOS_OWNED_SHELL_865))
     &&r->vector!=6&&r->vector!=13
#endif
     )||(r->vector!=14&&cr2))return PS_EVIDENCE;
 if(r->vector!=128||r->frame.gpr[0]==S847_CALL_EXIT)
  return rt862_bank_finish(b,d,t,live,r->safe_flags,&r->frame,r->frame_va,cr2);
 return rt863_bank_syscall(b,d,t,live,r->safe_flags,&r->frame,r->frame_va,cr2);
}
#endif

#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_OWNED_SHELL_865) && defined(STYLEOS_INTEGRATED_RUNTIME_864)
#include "runtime_bank_smp_132.inc"
#endif
