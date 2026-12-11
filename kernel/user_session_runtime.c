#include <styleos/user_session_runtime.h>

static struct usr_runtime global_sessions;
static void clear(void *p, size_t n)
{
    unsigned char *b = (unsigned char *)p;
    for (size_t i=0;i<n;++i) b[i]=0;
}
static bool live(const struct pr_entry *p)
{
    return p && (p->state==PR_READY || p->state==PR_RUNNING ||
                 p->state==PR_WAITING);
}
const struct usr_session *usr_find(const struct usr_runtime *s, uint32_t id)
{
    if (!s || !s->ready || !id) return 0;
    for (size_t i=0;i<s->session_capacity;++i)
        if (s->sessions[i].id == id) return &s->sessions[i];
    return 0;
}
static struct usr_session *session_mut(struct usr_runtime *s,uint32_t id)
{
    return (struct usr_session *)usr_find(s,id);
}
static const struct usr_owner *owner(const struct usr_runtime *s,uint32_t pid)
{
    if(!s || !s->ready || !pid) return 0;
    for(unsigned i=0;i<usr_owner_capacity(s);++i)
        if(usr_owner_records_const(s)[i].pid==pid) return &usr_owner_records_const(s)[i];
    return 0;
}
enum usr_status usr_resolve_principal(const struct usr_runtime *s,uint32_t pid,
    uint64_t handle,bool require_active,struct usr_principal *out)
{
    if(!s || !s->ready || !pid || !handle || !out) return USR_INVALID;
    const struct usr_owner *o=owner(s,pid);
    struct pr_entry p_copy;
    const struct pr_entry *p=pr_copy(s->processes,pid,&p_copy)?&p_copy:0;
    if(!o || !live(p) || p->type!=PR_NATIVE_USER ||
       p->scheduler_handle!=handle || o->scheduler_handle!=handle)
        return USR_DENIED;
    const struct usr_session *t=usr_find(s,o->session_id);
    if(!t || !t->account_id ||
       (t->state!=USR_ACTIVE && t->state!=USR_LOCKED) ||
       ((t->state==USR_ACTIVE)!=(s->selected_session==t->id)) ||
       (require_active && t->state!=USR_ACTIVE))
        return USR_DENIED;
    *out=(struct usr_principal){t->account_id,t->id};
    return USR_OK;
}
enum usr_status usr_record_package(struct usr_runtime *s,uint32_t pid,uint64_t handle,uint64_t root,const uint8_t sha[32],uint64_t bytes){
    if(!sha||!root||!bytes)return USR_INVALID;
    struct usr_principal principal;
    if(usr_resolve_principal(s,pid,handle,true,&principal)!=USR_OK)return USR_DENIED;
    struct pr_entry p;
    if(!pr_copy(s->processes,pid,&p)||p.state!=PR_READY||p.page_root!=root)return USR_DENIED;
    struct usr_owner *o=(struct usr_owner *)owner(s,pid);
    if(!o||o->package.bytes)return USR_BUSY;
    struct usr_package_identity v={.root=root,.bytes=bytes};
    for(unsigned i=0;i<32;i++)v.sha[i]=sha[i];
    o->package=v;return USR_OK;
}
enum usr_status usr_resolve_package(const struct usr_runtime *s,uint32_t pid,uint64_t handle,uint64_t root,struct usr_package_identity *out,struct usr_principal *principal){
    if(!out||!principal||!root)return USR_INVALID;
    struct usr_principal who;
    if(usr_resolve_principal(s,pid,handle,true,&who)!=USR_OK)return USR_DENIED;
    const struct usr_owner *o=owner(s,pid);struct pr_entry p;
    if(!o||!o->package.bytes||o->package.root!=root||!pr_copy(s->processes,pid,&p)||p.page_root!=root)return USR_DENIED;
    *out=o->package;*principal=who;return USR_OK;
}
enum usr_status usr_init(struct usr_runtime *s,struct pr_table *p,
                         struct ws_service *w)
{
    if (!s || !p || !w) return USR_INVALID;
    if (s->ready) return USR_BUSY;
    if (pr_snapshot(p,0,0,true) || ws_snapshot(w,0,0)) return USR_BUSY;
    clear(s,sizeof(*s));
    s->processes=p; s->windows=w; s->next_session=1; s->ready=true;
    s->sessions=s->inline_sessions; s->session_capacity=USR_INLINE_SESSIONS;
    return USR_OK;
}
enum usr_status usr_set_allocator(struct usr_runtime *s,struct usr_allocator a)
{
    if(!s || !s->ready || !a.allocate || !a.release) return USR_INVALID;
    if(s->next_session!=1 || s->allocator.allocate) return USR_BUSY;
    s->allocator=a; return USR_OK;
}
/* Never turn geometric growth into a minimum-allocation requirement.
 * Try in-place first, then relocation, and progressively smaller requests
 * down to the exact one additional record needed. */
static struct usr_session *grow(struct usr_runtime *s)
{
    const size_t old=s->session_capacity, max=SIZE_MAX/sizeof(struct usr_session);
    if(!s->allocator.allocate || old>=max) return 0;
    size_t n=old>max/2?max:old*2;
    for(;;){
        const size_t bytes=n*sizeof(struct usr_session), prior=old*sizeof(struct usr_session);
        if(s->sessions!=s->inline_sessions&&s->allocator.resize&&
           s->allocator.resize(s->allocator.context,s->sessions,prior,bytes)){
            clear(s->sessions+old,bytes-prior);s->session_capacity=n;
            return &s->sessions[old];
        }
        struct usr_session *v=s->allocator.allocate(s->allocator.context,bytes);
        if(v){
            clear(v,bytes);
            for(size_t i=0;i<old;i++) v[i]=s->sessions[i];
            if(s->sessions!=s->inline_sessions)
                s->allocator.release(s->allocator.context,s->sessions,prior);
            else clear(s->inline_sessions,sizeof s->inline_sessions);
            s->sessions=v;s->session_capacity=n;return &v[old];
        }
        if(n==old+1)return 0;
        n=old+(n-old)/2;
    }
}
static void reclaim(struct usr_runtime *s)
{
    if(s->sessions==s->inline_sessions) return;
    const size_t old=s->session_capacity;
    size_t count=0;
    for(size_t i=0;i<old;i++) if(s->sessions[i].id) ++count;
    if(count<=USR_INLINE_SESSIONS){
        clear(s->inline_sessions,sizeof s->inline_sessions);
        size_t j=0;
        for(size_t i=0;i<old;i++) if(s->sessions[i].id) s->inline_sessions[j++]=s->sessions[i];
        s->allocator.release(s->allocator.context,s->sessions,old*sizeof(*s->sessions));
        s->sessions=s->inline_sessions;s->session_capacity=USR_INLINE_SESSIONS;
        return;
    }
    /* Hysteresis avoids growth/shrink churn. Failed optional shrink does not
     * make closing a session fail or discard any remaining record. */
    if(count>old/2||!s->allocator.resize)return;
    size_t j=0;
    for(size_t i=0;i<old;i++)if(s->sessions[i].id)s->sessions[j++]=s->sessions[i];
    clear(s->sessions+j,(old-j)*sizeof(*s->sessions));
    size_t n=count+count/2;
    if(s->allocator.resize(s->allocator.context,s->sessions,old*sizeof(*s->sessions),n*sizeof(*s->sessions)))
        s->session_capacity=n;
}
enum usr_status usr_create(struct usr_runtime *s,uint64_t account_id,
                           uint32_t *session_id)
{
    if(!s || !s->ready || !session_id || !account_id) return USR_INVALID;
    if(!s->next_session || s->next_session==UINT32_MAX) return USR_EXHAUSTED;
    struct usr_session *free_slot=0;
    for(size_t i=0;i<s->session_capacity;++i){
        struct usr_session *t=&s->sessions[i];
        if(t->id && t->account_id==account_id) return USR_BUSY;
        if(!t->id && !free_slot) free_slot=t;
    }
    if(!free_slot) free_slot=grow(s);
    if(!free_slot) return USR_FULL;
    free_slot->id=s->next_session++;
    free_slot->account_id=account_id;
    free_slot->state=USR_LOCKED;
    *session_id=free_slot->id;
    return USR_OK;
}
enum usr_status usr_select(struct usr_runtime *s,uint32_t id)
{
    if(!s || !s->ready || !id) return USR_INVALID;
    struct usr_session *t=session_mut(s,id);
    if(!t) return USR_MISSING;
    if(s->selected_session==id)return t->state==USR_ACTIVE?USR_OK:USR_STALE;
    if(t->state!=USR_LOCKED)return USR_STALE;
    if(s->selection_epoch==UINT64_MAX)return USR_EXHAUSTED;
    if(s->selected_session){
        struct usr_session *old=session_mut(s,s->selected_session);
        if(!old || old->state!=USR_ACTIVE) return USR_STALE;
        old->state=USR_LOCKED;
    }
    t->state=USR_ACTIVE;
    s->selected_session=id;
    ++s->selection_epoch;
    return USR_OK;
}
enum usr_status usr_lock(struct usr_runtime *s)
{
    if(!s || !s->ready) return USR_INVALID;
    if(!s->selected_session) return USR_MISSING;
    struct usr_session *t=session_mut(s,s->selected_session);
    if(!t || t->state!=USR_ACTIVE) return USR_STALE;
    if(s->selection_epoch==UINT64_MAX)return USR_EXHAUSTED;
    t->state=USR_LOCKED;
    s->selected_session=0;
    ++s->selection_epoch;
    return USR_OK;
}
enum usr_status usr_close(struct usr_runtime *s,uint32_t id)
{
    if(!s || !s->ready || !id) return USR_INVALID;
    struct usr_session *t=session_mut(s,id);
    if(!t) return USR_MISSING;
    if(t->state==USR_ACTIVE || s->selected_session==id) return USR_BUSY;
    for(unsigned i=0;i<usr_owner_capacity(s);++i)
        if(usr_owner_records_const(s)[i].pid && usr_owner_records_const(s)[i].session_id==id)
            return USR_BUSY; /* must reconcile, never silently kill an app */
    clear(t,sizeof(*t));
    reclaim(s);
    return USR_OK;
}
enum usr_status usr_bind(struct usr_runtime *s,uint32_t sid,
                         uint32_t pid,uint64_t handle)
{
    if(!s || !s->ready || !sid || !pid || !handle) return USR_INVALID;
    const struct usr_session *sess=usr_find(s,sid);
    if(!sess || sess->state!=USR_ACTIVE || s->selected_session!=sid)
        return USR_DENIED;
    struct pr_entry p_copy;
    const struct pr_entry *p=pr_copy(s->processes,pid,&p_copy)?&p_copy:0;
    if(!live(p) || p->type!=PR_NATIVE_USER || p->scheduler_handle!=handle)
        return USR_DENIED;
    if(owner(s,pid)) return USR_BUSY;
    if(p->parent_pid){
        const struct usr_owner *parent=owner(s,p->parent_pid);
        struct usr_principal principal;
        if(!parent || usr_resolve_principal(s,parent->pid,parent->scheduler_handle,
             true,&principal)!=USR_OK || principal.session_id!=sid)
            return USR_DENIED;
    }
    struct usr_owner *free_slot=0;
    for(unsigned i=0;i<usr_owner_capacity(s);++i){
        struct usr_owner *o=&usr_owner_records(s)[i];
        if(o->pid && o->scheduler_handle==handle) return USR_STALE;
        if(!o->pid && !free_slot) free_slot=o;
    }
    if(!free_slot) free_slot=kr132_grow(&s->dynamic_owners,sizeof *free_slot);
    if(!free_slot) return USR_FULL;
    free_slot->pid=pid;
    free_slot->session_id=sid;
    free_slot->scheduler_handle=handle;
    return USR_OK;
}
size_t usr_reconcile(struct usr_runtime *s)
{
    if(!s || !s->ready) return 0;
    ws_reap_dead_owners(s->windows,s->processes);
    size_t removed=0;
    for(unsigned i=0;i<usr_owner_capacity(s);++i){
        struct usr_owner *o=&usr_owner_records(s)[i];
        if(!o->pid) continue;
        struct pr_entry p_copy;
        const struct pr_entry *p=pr_copy(s->processes,o->pid,&p_copy)?&p_copy:0;
        if(!live(p) || p->type!=PR_NATIVE_USER || p->scheduler_handle!=o->scheduler_handle){
            clear(o,sizeof(*o)); ++removed;
        }
    }
    kr132_reclaim(&s->dynamic_owners,sizeof(struct usr_owner));
    return removed;
}
size_t usr_visible_windows(const struct usr_runtime *s,
                           struct ws_window *out,size_t capacity)
{
    if(!s || !s->ready || (capacity && !out) || !s->selected_session) return 0;
    size_t n=0;
    for(unsigned i=0;i<ws_capacity(s->windows);++i){
        const struct ws_window *w=&ws_records_const(s->windows)[i];
        if(!w->id || w->role!=WS_APP_WINDOW) continue;
        const struct usr_owner *o=owner(s,w->owner_pid);
        struct usr_principal principal;
        if(!o || usr_resolve_principal(s,o->pid,o->scheduler_handle,true,
            &principal)!=USR_OK || principal.session_id!=s->selected_session)
            continue;
        if(n<capacity) out[n]=*w;
        ++n;
    }
    return n;
}
enum usr_status usr_processes(const struct usr_runtime *s,uint32_t caller,
                              struct usr_process_row *out,size_t cap,
                              size_t *total)
{
    if(!s || !s->ready || !total || (cap && !out) || !caller) return USR_INVALID;
    const struct usr_owner *self=owner(s,caller);
    struct usr_principal principal;
    if(!self || usr_resolve_principal(s,caller,self->scheduler_handle,false,
        &principal)!=USR_OK) return USR_DENIED;
    size_t count=0;
    for(unsigned i=0;i<usr_owner_capacity(s);++i){
        const struct usr_owner *o=&usr_owner_records_const(s)[i];
        struct usr_principal member;
        if(!o->pid || usr_resolve_principal(s,o->pid,o->scheduler_handle,false,
           &member)!=USR_OK || member.session_id!=principal.session_id) continue;
        struct pr_entry p_copy;
        const struct pr_entry *p=pr_copy(s->processes,o->pid,&p_copy)?&p_copy:0;
        if(!live(p)||p->scheduler_handle!=o->scheduler_handle)continue;
        if(count<cap){
            struct usr_process_row *r=&out[count];
            clear(r,sizeof(*r));
            r->pid=p->pid; r->parent_pid=p->parent_pid; r->state=p->state;
            for(unsigned j=0;j<PR_LABEL_BYTES;++j){
                r->label[j]=p->label[j]; if(!p->label[j]) break;
            }
        }
        ++count;
    }
    *total=count;
    return USR_OK;
}
enum usr_status usr_global_start(void)
{
    return usr_init(&global_sessions,pr_global(),ws_global());
}
const struct usr_runtime *usr_global(void)
{
    return global_sessions.ready ? &global_sessions : 0;
}
