#include <styleos/process_scheduler.h>
#include <limits.h>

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

static bool shape(const struct ps_dispatcher *d)
{
    if(!d||!d->registry||!kr132_shape(&d->dynamic_slots,sizeof(struct ps_slot)))return false;
    unsigned cap=ps_capacity(d);
    return d->current>=-1&&(d->current<0||(unsigned)d->current<cap)&&
           (cap?d->next<cap:d->next==0);
}
bool ps_configure(struct ps_dispatcher *d,struct kr132_allocator a)
{
    if(!shape(d)||d->current!=-1||d->next||d->dispatches||kr132_enabled(&d->dynamic_slots)||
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
           kr132_separate(&d->registry->dynamic_processes,sizeof(struct pr_entry),p,n);
}
enum ps_status ps_register(struct ps_dispatcher *d, unsigned slot,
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
    ps_records(d)[slot] = (struct ps_slot){pid, handle, user_root};
    *new_pid = pid;
    return PS_OK;
}

enum ps_status ps_next(struct ps_dispatcher *d, unsigned *slot, uint32_t *pid)
{
    if (!shape(d) || !slot || !pid || !output_safe(d,slot,sizeof *slot)||
        !output_safe(d,pid,sizeof *pid)||
        !((uintptr_t)slot+sizeof *slot<=(uintptr_t)pid||(uintptr_t)pid+sizeof *pid<=(uintptr_t)slot))
        return PS_ARGUMENT;
    if (d->current != -1) return PS_STATE;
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
    if (d->current != (int)slot) return PS_STATE;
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

enum ps_status ps_reap(struct ps_dispatcher *d, unsigned slot, uint64_t handle)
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

#if (defined(STYLEOS_TEST_RUNTIME_TICK_860) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/runtime_tick_860.h>
enum ps_status ps_tick_860(struct ps_dispatcher *d,const struct rt860_tick *t)
{
    if(!shape(d)||!t||t->slot>=ps_capacity(d))return PS_ARGUMENT;
    if(d->current!=(int)t->slot)return PS_STATE;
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
