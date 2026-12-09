#include <styleos/process_scheduler.h>
#include <limits.h>
#include <stdatomic.h>

static int valid_root(uint64_t root)
{ return root && !(root & UINT64_C(4095)); }

static const struct pr_entry *verified(const struct ps_dispatcher *d,
                                       const struct ps_slot *s,struct pr_entry *copy)
{
    const struct pr_entry *p = pr_copy(d->registry,s->pid,copy)?copy:0;
    return p && p->type == PR_NATIVE_USER &&
           p->scheduler_handle == s->handle && p->page_root == s->user_root
           ? p : 0;
}

enum ps_status ps_init(struct ps_dispatcher *d, struct pr_table *registry,
                       uint64_t safe_root)
{
    if (!d || !registry || !valid_root(safe_root)) return PS_ARGUMENT;
    *d = (struct ps_dispatcher){0};
    d->registry = registry;
    d->safe_root = safe_root;
    d->current = -1;
    return PS_OK;
}

static bool parallel(const struct ps_dispatcher *d){
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
    return d&&d->lanes;
#else
    (void)d;return false;
#endif
}
static bool shape(const struct ps_dispatcher *d)
{
    if(!d||!d->registry||!kr132_shape(&d->dynamic_slots,sizeof(struct ps_slot)))return false;
    unsigned cap=ps_capacity(d);
    return d->current>=-1&&(d->current<0||(unsigned)d->current<cap)&&
           (cap?d->next<cap:d->next==0);
}
bool ps_configure(struct ps_dispatcher *d,struct kr132_allocator a)
{
    if(!shape(d)||parallel(d)||d->current!=-1||d->next||d->dispatches||kr132_enabled(&d->dynamic_slots)||
       pr_snapshot(d->registry,0,0,true))return false;
    for(unsigned i=0;i<PS_MAX_SLOTS;i++)if(d->slots[i].pid||d->slots[i].handle||d->slots[i].user_root)return false;
    return kr132_configure(&d->dynamic_slots,a);
}
static void reclaim(struct ps_dispatcher *d)
{
    kr132_reclaim(&d->dynamic_slots,sizeof(struct ps_slot));
    if(d->next>=ps_capacity(d))d->next=0;
}
static bool output_safe(const struct ps_dispatcher *d,const void *p,size_t n)
{
    if(!p||n>UINTPTR_MAX-(uintptr_t)p)return false;
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)d,r=(uintptr_t)d->registry;
    return (a+n<=b||b+sizeof *d<=a)&&(a+n<=r||r+sizeof *d->registry<=a)&&
           kr132_separate(&d->dynamic_slots,sizeof(struct ps_slot),p,n)&&
           pr_output_separate(d->registry,p,n);
}
static enum ps_status register_slot(struct ps_dispatcher *d, unsigned slot,
                           uint64_t handle, uint64_t user_root,
                           uint32_t parent_pid, const char *name,
                           uint32_t *new_pid)
{
    if (!shape(d) || !new_pid || !name || !output_safe(d,new_pid,sizeof *new_pid)) return PS_ARGUMENT;
    unsigned cap=ps_capacity(d);
    if(slot>cap||(slot==cap&&!kr132_enabled(&d->dynamic_slots)))return PS_ARGUMENT;
    if (d->current != -1 || (slot<cap&&ps_records_const(d)[slot].pid) || !handle ||
        !valid_root(user_root) || user_root == d->safe_root) return PS_STATE;
    for (unsigned i = 0; i < cap; ++i)
        if (ps_records_const(d)[i].pid && (ps_records_const(d)[i].handle == handle ||
                                ps_records_const(d)[i].user_root == user_root))
            return PS_EVIDENCE;
    /* Copy the label before relocation; no borrowed pointer crosses growth. */
    char label[PR_LABEL_BYTES]={0};unsigned length=0;
    for(;length<PR_LABEL_BYTES&&name[length];length++)label[length]=name[length];
    if(!length||length==PR_LABEL_BYTES)return PS_ARGUMENT;
    bool grew=slot==cap;
    if(grew&&!kr132_grow(&d->dynamic_slots,sizeof(struct ps_slot)))return PS_FULL;
    const struct pr_admission a = { PR_NATIVE_USER, parent_pid,
                                    handle, user_root, 0, label };
    uint32_t pid = 0;
    if (pr_admit(d->registry, &a, &pid) != PR_OK){
        if(grew)reclaim(d);
        return PS_REGISTRY_ERROR;
    }
    ps_records(d)[slot] = (struct ps_slot){.pid=pid,.handle=handle,.user_root=user_root};
    *new_pid = pid;
    return PS_OK;
}

enum ps_status ps_register(struct ps_dispatcher *d,unsigned slot,uint64_t handle,uint64_t root,
                           uint32_t parent,const char *name,uint32_t *pid){
    if(parallel(d))return PS_STATE;
    return register_slot(d,slot,handle,root,parent,name,pid);
}

enum ps_status ps_next(struct ps_dispatcher *d, unsigned *slot, uint32_t *pid)
{
    if (!shape(d) || !slot || !pid || !output_safe(d,slot,sizeof *slot)||
        !output_safe(d,pid,sizeof *pid)||
        !((uintptr_t)slot+sizeof *slot<=(uintptr_t)pid||(uintptr_t)pid+sizeof *pid<=(uintptr_t)slot))
        return PS_ARGUMENT;
    if (parallel(d)||d->current != -1) return PS_STATE;
    unsigned cap=ps_capacity(d);
    for (unsigned offset = 0; offset < cap; ++offset) {
        const unsigned i = (d->next + offset) % cap;
        const struct ps_slot *s = &ps_records_const(d)[i];
        if (!s->pid) continue;
        struct pr_entry copy;
        const struct pr_entry *p=verified(d,s,&copy);
        if (!p) return PS_EVIDENCE;
        if (p->state != PR_READY) continue;
        if (d->dispatches == UINT_MAX) return PS_EXHAUSTED;
        if (pr_transition_from(d->registry, s->pid, s->handle, PR_READY, PR_RUNNING) != PR_OK)
            return PS_REGISTRY_ERROR;
        d->current = (int)i;
        d->next = (i + 1u) % cap;
        ++d->dispatches;
        *slot = i;
        *pid = s->pid;
        return PS_OK;
    }
    return PS_EMPTY;
}

enum ps_status ps_accept(struct ps_dispatcher *d, unsigned slot,
                         uint64_t handle, uint64_t observed_user_root,
                         uint64_t observed_safe_root, enum ps_event event)
{
    if (!shape(d) || slot >= ps_capacity(d) ||
        (event != PS_YIELD && event != PS_EXIT && event != PS_FAULT))
        return PS_ARGUMENT;
    if (parallel(d)||d->current != (int)slot) return PS_STATE;
    const struct ps_slot *s = &ps_records_const(d)[slot];
    struct pr_entry copy;
    const struct pr_entry *p=verified(d,s,&copy);
    if (!p || p->state != PR_RUNNING || handle != s->handle ||
        observed_user_root != s->user_root ||
        observed_safe_root != d->safe_root) return PS_EVIDENCE;
    const enum pr_state target = event == PS_YIELD ? PR_READY :
                                 event == PS_EXIT ? PR_EXITED : PR_FAULTED;
    if (pr_transition_from(d->registry, s->pid, s->handle, PR_RUNNING, target) != PR_OK)
        return PS_REGISTRY_ERROR;
    d->current = -1;
    return PS_OK;
}

static enum ps_status reap_slot(struct ps_dispatcher *d, unsigned slot, uint64_t handle)
{
    if (!shape(d) || slot >= ps_capacity(d)) return PS_ARGUMENT;
    if (d->current != -1 || !ps_records_const(d)[slot].pid) return PS_STATE;
    struct ps_slot *s = &ps_records(d)[slot];
    struct pr_entry copy;
    const struct pr_entry *p=verified(d,s,&copy);
    if (!p || handle != s->handle ||
        (p->state != PR_FAULTED && p->state != PR_EXITED)) return PS_EVIDENCE;
    if (pr_reap(d->registry, s->pid, s->handle) != PR_OK)
        return PS_REGISTRY_ERROR;
    kr132_zero(s,sizeof *s);
    reclaim(d);
    return PS_OK;
}

enum ps_status ps_reap(struct ps_dispatcher *d,unsigned slot,uint64_t handle){
    if(parallel(d))return PS_STATE;
    return reap_slot(d,slot,handle);
}

#if (defined(STYLEOS_TEST_RUNTIME_TICK_860) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/runtime_tick_860.h>
enum ps_status ps_tick_860(struct ps_dispatcher *d,const struct rt860_tick *t)
{
    if(!shape(d)||!t||t->slot>=ps_capacity(d))return PS_ARGUMENT;
    if(parallel(d)||d->current!=(int)t->slot)return PS_STATE;
    const struct ps_slot *s=&ps_records_const(d)[t->slot];
    struct pr_entry copy;
    const struct pr_entry *p=verified(d,s,&copy);
    if(!p||p->state!=PR_RUNNING||!d->dispatches||t->dispatch!=d->dispatches||
       t->pid!=s->pid||t->handle!=s->handle||t->child_root!=s->user_root||
       !valid_root(t->safe_root)||t->safe_root!=d->safe_root||
       t->child_root==t->safe_root||t->vector!=0x50u||t->isr!=1||t->eoi!=1||
       (t->safe_flags&2u)!=2u||(t->safe_flags&~UINT64_C(0x8d7)))return PS_EVIDENCE;
    enum pr_status status=pr_tick_860(d->registry,s->pid,s->handle,s->user_root);
    if(status!=PR_OK)return status==PR_EXHAUSTED?PS_EXHAUSTED:PS_REGISTRY_ERROR;
    d->current=-1;
    return PS_OK;
}
#endif

#ifdef STYLEOS_DYNAMIC_RUNTIME_132
/* Dispatcher -> registry -> physical allocator. Never enter from NMI or
 * hold across a switch; no callback may acquire these gates in reverse. */
static atomic_flag ps_gate=ATOMIC_FLAG_INIT;
static uintptr_t ps_enter(void){
    uintptr_t flags=0;
#if defined(__x86_64__) && !__STDC_HOSTED__
    __asm__ volatile("pushfq; pop %0; cli":"=r"(flags)::"memory");
#elif defined(__aarch64__) && !__STDC_HOSTED__
    __asm__ volatile("mrs %0, daif; msr daifset, #2":"=r"(flags)::"memory");
#endif
    while(atomic_flag_test_and_set_explicit(&ps_gate,memory_order_acquire)){
#if defined(__x86_64__) || defined(__i386__)
        __asm__ volatile("pause":::"memory");
#elif defined(__aarch64__)
        __asm__ volatile("yield":::"memory");
#endif
    }
    return flags;
}
static void ps_leave(uintptr_t flags){
    atomic_flag_clear_explicit(&ps_gate,memory_order_release);
#if defined(__x86_64__) && !__STDC_HOSTED__
    if(flags&0x200u)__asm__ volatile("sti":::"memory");
#elif defined(__aarch64__) && !__STDC_HOSTED__
    __asm__ volatile("msr daif, %0"::"r"(flags):"memory");
#else
    (void)flags;
#endif
}
static bool ticket_empty(const struct ps_ticket *t){
    return !t->serial&&!t->handle&&!t->user_root&&!t->cpu_id&&!t->pid&&!t->slot;
}
static bool ticket_equal(struct ps_ticket a,struct ps_ticket b){
    return a.serial==b.serial&&a.handle==b.handle&&a.user_root==b.user_root&&a.cpu_id==b.cpu_id&&a.pid==b.pid&&a.slot==b.slot;
}
static bool lane_storage(const struct ps_dispatcher *d,const void *p,size_t n){
    return p&&n<=UINTPTR_MAX-(uintptr_t)p&&output_safe(d,p,n);
}
/* CR3 writes on every hardware return invalidate non-global translations
 * when PCID/PGE are off. Do not silently use this exclusive-root contract
 * on another architecture or with a different TLB mode. */
static bool smp_safe(const struct ps_dispatcher *d){
    if(!d)return false;
#if defined(__x86_64__) && !__STDC_HOSTED__
    uint64_t cr3,cr4;
    __asm__ volatile("mov %%cr3,%0;mov %%cr4,%1":"=r"(cr3),"=r"(cr4)::"memory");
    return ps_smp_root_state_ok(d->safe_root,cr3,cr4);
#elif __STDC_HOSTED__
    return true; /* host models cannot attest hardware */
#else
    return false;
#endif
}
static bool smp_shape(const struct ps_dispatcher *d){
    return shape(d)&&smp_safe(d)&&d->current==-1&&d->lanes&&d->lane_count&&
        d->lane_count<=SIZE_MAX/sizeof *d->lanes&&lane_storage(d,d->lanes,d->lane_count*sizeof *d->lanes);
}
/* Roster is pinned; the slot table may move while no raw pointer escapes
 * the gate. Caller-owned output may not alias either control structure. */
static bool smp_output(const struct ps_dispatcher *d,const void *p,size_t n){
    if(!lane_storage(d,p,n))return false;
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)d->lanes;
    return a+n<=b||b+d->lane_count*sizeof *d->lanes<=a;
}
static struct ps_lane *find_lane(struct ps_dispatcher *d,uint32_t cpu){
    for(size_t i=0;i<d->lane_count;i++)if(d->lanes[i].cpu_id==cpu)return &d->lanes[i];
    return 0;
}
static enum ps_status bind_locked(struct ps_dispatcher *d,struct ps_lane *lanes,size_t n,bool wave){
    if(!shape(d)||!n||n>SIZE_MAX/sizeof *lanes||!lane_storage(d,lanes,n*sizeof *lanes)||
       (uintptr_t)lanes%_Alignof(struct ps_lane))return PS_ARGUMENT;
    if(!smp_safe(d)||parallel(d)||d->lane_count||d->wave||d->current!=-1)return PS_STATE;
    for(size_t i=0;i<n;i++){
        if(!ticket_empty(&lanes[i].active))return PS_STATE;
        for(size_t j=0;j<i;j++)if(lanes[i].cpu_id==lanes[j].cpu_id)return PS_EVIDENCE;
    }
    for(unsigned i=0;i<ps_capacity(d);i++){
        const struct ps_slot *s=ps_slot_const(d,i);struct pr_entry copy;
        if(!s->pid)continue;
        const struct pr_entry *p=verified(d,s,&copy);
        if(!p||p->state==PR_RUNNING||(!wave&&p->state==PR_WAITING)||s->wait_serial||s->wait_cpu)return PS_EVIDENCE;
    }
    d->lanes=lanes;d->lane_count=n;d->wave=wave;return PS_OK;
}
enum ps_status ps_smp_bind(struct ps_dispatcher *d,struct ps_lane *lanes,size_t n){
    uintptr_t flags=ps_enter();enum ps_status rc=bind_locked(d,lanes,n,false);ps_leave(flags);return rc;
}
enum ps_status ps_smp_wave_bind(struct ps_dispatcher *d,struct ps_lane *lanes,size_t n){
    uintptr_t flags=ps_enter();enum ps_status rc=bind_locked(d,lanes,n,true);ps_leave(flags);return rc;
}
static enum ps_status unbind_locked(struct ps_dispatcher *d){
    if(!smp_shape(d))return PS_STATE;
    for(size_t i=0;i<d->lane_count;i++)if(!ticket_empty(&d->lanes[i].active))return PS_STATE;
    for(unsigned i=0;i<ps_capacity(d);i++){
        const struct ps_slot *s=ps_slot_const(d,i);
        if(s->wait_serial||s->wait_cpu)return PS_STATE;
    }
    d->lanes=0;d->lane_count=0;d->wave=false;return PS_OK;
}
enum ps_status ps_smp_unbind(struct ps_dispatcher *d){
    uintptr_t flags=ps_enter();enum ps_status rc=unbind_locked(d);ps_leave(flags);return rc;
}
static enum ps_status next_locked(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket *out){
    if(!smp_shape(d))return PS_STATE;
    if(!smp_output(d,out,sizeof *out)||(uintptr_t)out%_Alignof(struct ps_ticket))return PS_ARGUMENT;
    struct ps_lane *lane=find_lane(d,cpu);
    if(!lane)return PS_EVIDENCE;
    if(!ticket_empty(&lane->active))return PS_STATE;
    unsigned cap=ps_capacity(d);
    for(unsigned off=0;off<cap;off++){
        unsigned i=(d->next+off)%cap;
        const struct ps_slot *s=ps_slot_const(d,i);struct pr_entry copy;
        if(!s->pid)continue;
        const struct pr_entry *p=verified(d,s,&copy);
        if(!p)return PS_EVIDENCE;
        if(d->wave?(s->wait_serial||s->wait_cpu):((p->state==PR_WAITING)!=(s->wait_serial!=0)||(!s->wait_serial&&s->wait_cpu)))return PS_EVIDENCE;
        if(p->state!=PR_READY)continue;
        if(d->ticket_serial==UINT64_MAX||(d->wave&&d->dispatches==UINT_MAX))return PS_EXHAUSTED;
        if(pr_transition_from(d->registry,s->pid,s->handle,PR_READY,PR_RUNNING)!=PR_OK)return PS_REGISTRY_ERROR;
        lane->active=(struct ps_ticket){.serial=++d->ticket_serial,.handle=s->handle,.user_root=s->user_root,.cpu_id=cpu,.pid=s->pid,.slot=i};
        if(d->wave)++d->dispatches;
        d->next=(i+1u)%cap;*out=lane->active;return PS_OK;
    }
    return PS_EMPTY;
}
enum ps_status ps_smp_next(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket *out){
    uintptr_t flags=ps_enter();enum ps_status rc=next_locked(d,cpu,out);ps_leave(flags);return rc;
}
/* Online admission chooses a free stable index under the same gate as
 * dispatch. Growth cannot invalidate a live ticket (which stores values).
 * Roots and context storage are separately owned by the architecture. */
enum ps_status ps_smp_register(struct ps_dispatcher *d,uint64_t handle,uint64_t root,
                               uint32_t parent,const char *name,struct ps_admitted *out){
    uintptr_t flags=ps_enter();enum ps_status rc=PS_STATE;
    if(smp_shape(d)){
        rc=PS_ARGUMENT;
        if(smp_output(d,out,sizeof *out)&&!((uintptr_t)out%_Alignof(struct ps_admitted))){
            unsigned slot=0,cap=ps_capacity(d);uint32_t pid=0;
            while(slot<cap&&ps_slot_const(d,slot)->pid)++slot;
            rc=slot==cap&&!kr132_enabled(&d->dynamic_slots)?PS_FULL:
                register_slot(d,slot,handle,root,parent,name,&pid);
            if(rc==PS_OK)*out=(struct ps_admitted){slot,pid};
        }
    }
    ps_leave(flags);return rc;
}
enum ps_status ps_smp_register_at(struct ps_dispatcher *d,unsigned slot,uint64_t handle,uint64_t root,
                                  uint32_t parent,const char *name,uint32_t *out){
    uintptr_t flags=ps_enter();enum ps_status rc=PS_STATE;
    if(smp_shape(d)){
        rc=PS_ARGUMENT;
        if(smp_output(d,out,sizeof *out)&&!((uintptr_t)out%_Alignof(uint32_t)))
            rc=register_slot(d,slot,handle,root,parent,name,out);
    }
    ps_leave(flags);return rc;
}
/* Retire only the exact terminal record, not another process that reused
 * its index. An active lane must never refer to it. This retires metadata,
 * not user mappings; root/FP/context reclamation remains an arch obligation. */
static enum ps_status reap_smp(struct ps_dispatcher *d,struct ps_admitted a,uint64_t handle,uint64_t root){
    uintptr_t flags=ps_enter();enum ps_status rc=PS_STATE;
    if(smp_shape(d)){
        rc=PS_EVIDENCE;
        if(a.pid&&a.slot<ps_capacity(d)){
            const struct ps_slot *s=ps_slot_const(d,a.slot);
            if(s->pid==a.pid&&s->handle==handle&&(!root||s->user_root==root)){
                bool busy=false;
                for(size_t i=0;i<d->lane_count;i++)if(d->lanes[i].active.serial&&
                    (d->lanes[i].active.slot==a.slot||d->lanes[i].active.pid==a.pid))busy=true;
                rc=busy?PS_STATE:reap_slot(d,a.slot,handle);
            }
        }
    }
    ps_leave(flags);return rc;
}

enum ps_status ps_smp_reap(struct ps_dispatcher *d,struct ps_admitted a,uint64_t handle){return reap_smp(d,a,handle,0);}
enum ps_status ps_smp_reap_root(struct ps_dispatcher *d,struct ps_admitted a,uint64_t handle,uint64_t root){
    if(!valid_root(root))return PS_ARGUMENT;
    return reap_smp(d,a,handle,root);
}
bool ps_smp_ticket_live(struct ps_dispatcher *d,struct ps_ticket t){
    uintptr_t flags=ps_enter();bool ok=false;
    if(smp_shape(d)&&t.serial&&t.slot<ps_capacity(d)){
        struct ps_lane *lane=find_lane(d,t.cpu_id);
        const struct ps_slot *s=ps_slot_const(d,t.slot);struct pr_entry copy;
        const struct pr_entry *p=verified(d,s,&copy);
        ok=lane&&ticket_equal(lane->active,t)&&p&&p->state==PR_RUNNING&&
            s->pid==t.pid&&s->handle==t.handle&&s->user_root==t.user_root&&!s->wait_serial&&!s->wait_cpu;
    }
    ps_leave(flags);return ok;
}
static enum ps_status complete_locked(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket t,uint64_t child,uint64_t safe,enum pr_state target,bool tick){
    if(!smp_shape(d)||(d->wave&&target==PR_WAITING))return PS_STATE;
    struct ps_lane *lane=find_lane(d,cpu);
    if(!lane||!t.serial||t.cpu_id!=cpu||!ticket_equal(lane->active,t)||t.slot>=ps_capacity(d)||child!=t.user_root||safe!=d->safe_root)return PS_EVIDENCE;
    struct ps_slot *s=&ps_records(d)[t.slot];struct pr_entry copy;
    const struct pr_entry *p=verified(d,s,&copy);
    if(!p||p->state!=PR_RUNNING||s->pid!=t.pid||s->handle!=t.handle||s->user_root!=t.user_root||s->wait_serial||s->wait_cpu)return PS_EVIDENCE;
    enum pr_status rc;
#ifdef STYLEOS_OWNED_SHELL_865
    if(tick){if(target!=PR_READY)return PS_ARGUMENT;rc=pr_tick_860(d->registry,t.pid,t.handle,t.user_root);}
    else
#else
    if(tick)return PS_ARGUMENT;
#endif
    rc=pr_transition_from(d->registry,t.pid,t.handle,PR_RUNNING,target);
    if(rc!=PR_OK)return rc==PR_EXHAUSTED?PS_EXHAUSTED:PS_REGISTRY_ERROR;
    if(target==PR_WAITING){s->wait_serial=t.serial;s->wait_cpu=t.cpu_id;}
    lane->active=(struct ps_ticket){0};return PS_OK;
}
enum ps_status ps_smp_accept(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket t,uint64_t child,uint64_t safe,enum ps_event event){
    if(event!=PS_YIELD&&event!=PS_EXIT&&event!=PS_FAULT)return PS_ARGUMENT;
    enum pr_state target=event==PS_YIELD?PR_READY:event==PS_EXIT?PR_EXITED:PR_FAULTED;
    uintptr_t flags=ps_enter();enum ps_status rc=complete_locked(d,cpu,t,child,safe,target,false);ps_leave(flags);return rc;
}
#ifdef STYLEOS_OWNED_SHELL_865
enum ps_status ps_smp_tick(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket t,uint64_t child,uint64_t safe){
    uintptr_t flags=ps_enter();enum ps_status rc=complete_locked(d,cpu,t,child,safe,PR_READY,true);ps_leave(flags);return rc;
}
#endif
enum ps_status ps_smp_park(struct ps_dispatcher *d,uint32_t cpu,struct ps_ticket t,uint64_t child,uint64_t safe){
    uintptr_t flags=ps_enter();enum ps_status rc=complete_locked(d,cpu,t,child,safe,PR_WAITING,false);ps_leave(flags);return rc;
}
static enum ps_status finish_wait_locked(struct ps_dispatcher *d,struct ps_ticket t,enum pr_state target){
    if(!smp_shape(d))return PS_STATE;
    if(!t.serial||t.slot>=ps_capacity(d))return PS_EVIDENCE;
    struct ps_slot *s=&ps_records(d)[t.slot];struct pr_entry copy;
    if(s->pid!=t.pid||s->handle!=t.handle||s->user_root!=t.user_root||
       s->wait_serial!=t.serial||s->wait_cpu!=t.cpu_id)return PS_EVIDENCE;
    const struct pr_entry *p=verified(d,s,&copy);
    if(!p||p->state!=PR_WAITING)return PS_EVIDENCE;
    for(size_t i=0;i<d->lane_count;i++)if(d->lanes[i].active.serial&&
        (d->lanes[i].active.slot==t.slot||d->lanes[i].active.pid==t.pid))return PS_EVIDENCE;
    if(pr_transition_from(d->registry,t.pid,t.handle,PR_WAITING,target)!=PR_OK)return PS_REGISTRY_ERROR;
    s->wait_serial=0;s->wait_cpu=0;return PS_OK;
}
enum ps_status ps_smp_wake(struct ps_dispatcher *d,struct ps_ticket t){
    uintptr_t flags=ps_enter();enum ps_status rc=finish_wait_locked(d,t,PR_READY);ps_leave(flags);return rc;
}
enum ps_status ps_smp_stop_waiting(struct ps_dispatcher *d,struct ps_ticket t){
    uintptr_t flags=ps_enter();enum ps_status rc=finish_wait_locked(d,t,PR_EXITED);ps_leave(flags);return rc;
}
#endif
