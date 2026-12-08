#include <styleos/process_runtime.h>
#include <stdatomic.h>

/* Registry gate precedes PM132 (dynamic table callbacks). No callbacks may
 * reenter the registry. Never hold this gate across a dispatch or an NMI.
 * Borrowed pr_find/record access is still a serialized supervisor API. */
static atomic_flag pr_gate=ATOMIC_FLAG_INIT;
static uintptr_t pr_enter(void){
    uintptr_t flags=0;
#if defined(__x86_64__) && !__STDC_HOSTED__
    __asm__ volatile("pushfq; pop %0; cli":"=r"(flags)::"memory");
#elif defined(__aarch64__) && !__STDC_HOSTED__
    __asm__ volatile("mrs %0, daif; msr daifset, #2":"=r"(flags)::"memory");
#endif
    while(atomic_flag_test_and_set_explicit(&pr_gate,memory_order_acquire)){
#if defined(__x86_64__) || defined(__i386__)
        __asm__ volatile("pause":::"memory");
#elif defined(__aarch64__)
        __asm__ volatile("yield":::"memory");
#endif
    }
    return flags;
}
static void pr_leave(uintptr_t flags){
    atomic_flag_clear_explicit(&pr_gate,memory_order_release);
#if defined(__x86_64__) && !__STDC_HOSTED__
    if(flags&0x200u)__asm__ volatile("sti":::"memory");
#elif defined(__aarch64__) && !__STDC_HOSTED__
    __asm__ volatile("msr daif, %0"::"r"(flags):"memory");
#else
    (void)flags;
#endif
}

static struct pr_table global_processes;
static bool process_global_ready;
struct pr_table *pr_global(void)
{
    uintptr_t flags=pr_enter();
    if (!process_global_ready) {
        pr_init(&global_processes);
        process_global_ready = true;
    }
    pr_leave(flags);return &global_processes;
}
static void zero(void *ptr, size_t count)
{
    unsigned char *p = ptr;
    for (size_t i = 0; i < count; ++i) p[i] = 0;
}
static int valid_label(const char *name)
{
    if (!name) return 0;
    for (unsigned i = 0; i < PR_LABEL_BYTES; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (!c) return i > 0;
        if (c < 0x20 || c == 0x7f) return 0;
    }
    return 0;
}
static int live(enum pr_state s)
{ return s == PR_READY || s == PR_RUNNING || s == PR_WAITING; }
static struct pr_entry *find_mutable(struct pr_table *t, uint32_t pid)
{
    if (!t || !pid) return 0;
    for (unsigned i = 0; i < pr_capacity(t); ++i)
        if (pr_records_const(t)[i].state != PR_UNUSED && pr_records_const(t)[i].pid == pid)
            return &pr_records(t)[i];
    return 0;
}
void pr_init(struct pr_table *t)
{
    if (!t) return;
    zero(t, sizeof(*t));
    t->next_pid = 1;
}
const struct pr_entry *pr_find(const struct pr_table *t, uint32_t pid)
{
    if (!t || !pid) return 0;
    for (unsigned i = 0; i < pr_capacity(t); ++i)
        if (pr_records_const(t)[i].state != PR_UNUSED && pr_records_const(t)[i].pid == pid)
            return &pr_records_const(t)[i];
    return 0;
}
static bool pr_is_live_locked(const struct pr_table *t, uint32_t pid)
{
    const struct pr_entry *p = pr_find(t, pid);
    return p && live(p->state);
}
static enum pr_status pr_admit_locked(struct pr_table *t, const struct pr_admission *s,
                        uint32_t *pid)
{
    if (!t || !s || !pid || !valid_label(s->label)) return PR_BAD_ARGUMENT;
    /* Trusted scheduler callback provides a real context handle; this is a
     * kernel-only interface, never a registration syscall from an app. */
    if (!s->scheduler_handle ||
        (s->type != PR_KERNEL_TASK && s->type != PR_NATIVE_USER) ||
        (s->type == PR_NATIVE_USER &&
         (!s->page_root || (s->page_root & 4095u))) ||
        (s->type == PR_KERNEL_TASK && s->page_root)) return PR_BAD_EVIDENCE;
    if (s->parent_pid && !pr_is_live_locked(t, s->parent_pid)) return PR_BAD_EVIDENCE;
    if (!t->next_pid || t->next_pid == UINT32_MAX) return PR_EXHAUSTED;
    struct pr_entry *free_slot = 0;
    for (unsigned i = 0; i < pr_capacity(t); ++i) {
        struct pr_entry *e = &pr_records(t)[i];
        if (e->state == PR_UNUSED && !free_slot) free_slot = e;
        if (e->state != PR_UNUSED && e->scheduler_handle == s->scheduler_handle)
            return PR_CONFLICT;
    }
    if (t->change_serial == UINT64_MAX) return PR_EXHAUSTED;
    struct pr_admission spec=*s; char label[PR_LABEL_BYTES]={0};
    for(unsigned i=0;i<PR_LABEL_BYTES&&s->label[i];i++)label[i]=s->label[i];
    spec.label=label;s=&spec;
    if (!kr132_separate(&t->dynamic_processes,sizeof(struct pr_entry),pid,sizeof *pid)) return PR_BAD_ARGUMENT;
    if (!free_slot) free_slot=kr132_grow(&t->dynamic_processes,sizeof *free_slot);
    if (!free_slot) return PR_FULL;
    zero(free_slot, sizeof(*free_slot));
    free_slot->pid = t->next_pid++;
    free_slot->parent_pid = s->parent_pid;
    free_slot->type = s->type;
    free_slot->state = PR_READY;
    free_slot->scheduler_handle = s->scheduler_handle;
    free_slot->page_root = s->page_root;
    free_slot->resident_bytes = s->resident_bytes;
    for (unsigned i = 0; i < PR_LABEL_BYTES; ++i) {
        free_slot->label[i] = s->label[i];
        if (!s->label[i]) break;
    }
    *pid = free_slot->pid;
    ++t->change_serial;
    return PR_OK;
}
static enum pr_status pr_transition_locked(struct pr_table *t, uint32_t pid,
                             uint64_t handle, enum pr_state next)
{
    struct pr_entry *e = find_mutable(t, pid);
    if (!e) return PR_NOT_FOUND;
    if (!handle || handle != e->scheduler_handle) return PR_BAD_EVIDENCE;
    if (!live(e->state)) return PR_INVALID_STATE;
    if (next != PR_RUNNING && next != PR_READY && next != PR_WAITING &&
        next != PR_EXITED && next != PR_FAULTED) return PR_INVALID_STATE;
    if (next == PR_RUNNING && e->state == PR_RUNNING) return PR_INVALID_STATE;
    if (t->change_serial == UINT64_MAX) return PR_EXHAUSTED;
    e->state = next;
    ++t->change_serial;
    return PR_OK;
}
static enum pr_status pr_account_locked(struct pr_table *t, uint32_t pid,
                          uint64_t handle, uint64_t ticks, uint64_t memory)
{
    struct pr_entry *e = find_mutable(t, pid);
    if (!e) return PR_NOT_FOUND;
    if (!handle || handle != e->scheduler_handle) return PR_BAD_EVIDENCE;
    if (!live(e->state)) return PR_INVALID_STATE;
    if (ticks > UINT64_MAX - e->cpu_ticks ||
        t->change_serial == UINT64_MAX) return PR_EXHAUSTED;
    e->cpu_ticks += ticks;
    e->resident_bytes = memory;
    ++t->change_serial;
    return PR_OK;
}
static enum pr_status pr_reap_locked(struct pr_table *t, uint32_t pid,
                       uint64_t handle)
{
    struct pr_entry *e = find_mutable(t, pid);
    if (!e) return PR_NOT_FOUND;
    if (!handle || handle != e->scheduler_handle) return PR_BAD_EVIDENCE;
    if (e->state != PR_EXITED && e->state != PR_FAULTED) return PR_INVALID_STATE;
    if (t->change_serial == UINT64_MAX) return PR_EXHAUSTED;
    for (unsigned i = 0; i < pr_capacity(t); ++i)
        if (pr_records_const(t)[i].state != PR_UNUSED &&
            pr_records_const(t)[i].parent_pid == pid)
            pr_records(t)[i].parent_pid = 0;
    zero(e, sizeof(*e));
    kr132_reclaim(&t->dynamic_processes,sizeof *e);
    ++t->change_serial;
    return PR_OK;
}
static size_t pr_snapshot_locked(const struct pr_table *t, struct pr_entry *out,
                   size_t capacity, bool include_terminated)
{
    if (!t || (capacity && !out)) return 0;
    size_t count = 0;
    for (unsigned i = 0; i < pr_capacity(t); ++i) {
        const struct pr_entry *e = &pr_records_const(t)[i];
        if (e->state == PR_UNUSED || (!include_terminated && !live(e->state)))
            continue;
        if (count < capacity) out[count] = *e;
        ++count;
    }
    return count;
}

#if (defined(STYLEOS_TEST_RUNTIME_TICK_860) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/runtime_tick_860.h>
static enum pr_status pr_tick_860_locked(struct pr_table *t,uint32_t pid,uint64_t handle,uint64_t root)
{
    struct pr_entry *e=find_mutable(t,pid);
    if(!e)return PR_NOT_FOUND;
    if(e->type!=PR_NATIVE_USER||!handle||handle!=e->scheduler_handle||
       !root||(root&4095u)||root!=e->page_root)return PR_BAD_EVIDENCE;
    if(e->state!=PR_RUNNING)return PR_INVALID_STATE;
    if(e->cpu_ticks==UINT64_MAX||t->change_serial==UINT64_MAX)return PR_EXHAUSTED;
    ++e->cpu_ticks;
    e->state=PR_READY;
    ++t->change_serial;
    return PR_OK;
}
#endif

/* Snapshot output must be outside registry/control and relocatable storage. */
static bool pr_output(const struct pr_table *t,const void *out,size_t bytes){
    if(!t||!out||bytes>UINTPTR_MAX-(uintptr_t)out)return false;
    uintptr_t a=(uintptr_t)out,b=(uintptr_t)t;
    return (a+bytes<=b||b+sizeof *t<=a)&&kr132_separate(&t->dynamic_processes,sizeof(struct pr_entry),out,bytes);
}
bool pr_output_separate(const struct pr_table *t,const void *out,size_t bytes){
    uintptr_t flags=pr_enter();bool ok=pr_output(t,out,bytes);pr_leave(flags);return ok;
}
bool pr_copy(const struct pr_table *t,uint32_t pid,struct pr_entry *out){
    uintptr_t flags=pr_enter();
    const struct pr_entry *e=pr_output(t,out,sizeof *out)?pr_find(t,pid):0;
    if(e)*out=*e;
    bool found=e!=0;pr_leave(flags);return found;
}
/* Compare and transition in one transaction. A competing CPU cannot claim a
 * READY process twice or overwrite a state that changed since inspection. */
enum pr_status pr_transition_from(struct pr_table *t,uint32_t pid,uint64_t handle,enum pr_state expected,enum pr_state next){
    uintptr_t flags=pr_enter();
    const struct pr_entry *e=pr_find(t,pid);
    enum pr_status rc=!e?PR_NOT_FOUND:(!handle||e->scheduler_handle!=handle)?PR_BAD_EVIDENCE:
        e->state!=expected?PR_INVALID_STATE:pr_transition_locked(t,pid,handle,next);
    pr_leave(flags);return rc;
}
bool pr_is_live(const struct pr_table *t, uint32_t pid){
    uintptr_t flags=pr_enter();
    bool rc=pr_is_live_locked(t,pid);
    pr_leave(flags);return rc;
}
enum pr_status pr_admit(struct pr_table *t, const struct pr_admission *s,
                        uint32_t *pid){
    uintptr_t flags=pr_enter();
    enum pr_status rc=!pr_output(t,pid,sizeof *pid)?PR_BAD_ARGUMENT:pr_admit_locked(t,s,pid);
    pr_leave(flags);return rc;
}
enum pr_status pr_transition(struct pr_table *t, uint32_t pid,
                             uint64_t handle, enum pr_state next){
    uintptr_t flags=pr_enter();
    enum pr_status rc=pr_transition_locked(t,pid,handle,next);
    pr_leave(flags);return rc;
}
enum pr_status pr_account(struct pr_table *t, uint32_t pid,
                          uint64_t handle, uint64_t ticks, uint64_t memory){
    uintptr_t flags=pr_enter();
    enum pr_status rc=pr_account_locked(t,pid,handle,ticks,memory);
    pr_leave(flags);return rc;
}
enum pr_status pr_reap(struct pr_table *t, uint32_t pid,
                       uint64_t handle){
    uintptr_t flags=pr_enter();
    enum pr_status rc=pr_reap_locked(t,pid,handle);
    pr_leave(flags);return rc;
}
size_t pr_snapshot(const struct pr_table *t, struct pr_entry *out,
                   size_t capacity, bool include_terminated){
    uintptr_t flags=pr_enter();
    size_t rc=(capacity&&(capacity>SIZE_MAX/sizeof *out||!pr_output(t,out,capacity*sizeof *out)))?0:pr_snapshot_locked(t,out,capacity,include_terminated);
    pr_leave(flags);return rc;
}
#if (defined(STYLEOS_TEST_RUNTIME_TICK_860) || defined(STYLEOS_OWNED_SHELL_865))
enum pr_status pr_tick_860(struct pr_table *t,uint32_t pid,uint64_t handle,uint64_t root){
    uintptr_t flags=pr_enter();
    enum pr_status rc=pr_tick_860_locked(t,pid,handle,root);
    pr_leave(flags);return rc;
}
#endif
