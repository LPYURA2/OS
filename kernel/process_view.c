#include <styleos/process_view.h>
static unsigned lower(unsigned c) {return c>=65 && c<=90 ? c+32 : c;}
static int valid_search(const char *s)
{
    if (!s) return 1;
    for (unsigned i=0;i<PI_MAX_SEARCH;++i) if(!s[i]) return 1;
    return 0;
}
static int has(const char *text, unsigned len, const char *search)
{
    if (!search || !*search) return 1;
    for (unsigned p=0;p<len && text[p];++p) {
        unsigned n=0;
        while(n<PI_MAX_SEARCH && search[n] && p+n<len && text[p+n] &&
              lower((unsigned char)text[p+n])==lower((unsigned char)search[n])) ++n;
        if (!search[n]) return 1;
    }
    return 0;
}
static int matches(const struct pi_row *r,const char *search)
{
    if (has(r->name,PR_LABEL_BYTES,search)) return 1;
    char reverse[11], digits[11]; unsigned n=0; uint32_t pid=r->pid;
    do {reverse[n++]=(char)('0'+pid%10);pid/=10;} while(pid && n<10);
    for (unsigned i=0;i<n;++i) digits[i]=reverse[n-i-1];
    digits[n]=0;
    return has(digits,n+1,search);
}
static int cmp64(uint64_t a,uint64_t b) {return a<b?-1:a>b?1:0;}
static int cmpname(const char *a,const char *b)
{
    for(unsigned i=0;i<PR_LABEL_BYTES;++i) {
        const unsigned x=lower((unsigned char)a[i]),y=lower((unsigned char)b[i]);
        if(x!=y)return x<y?-1:1;
        if(!x)return 0;
    }
    return 0;
}
static int compare(const struct pi_row *a,const struct pi_row *b,
                   const struct pi_query *q)
{
    if(a->group!=b->group) return a->group<b->group?-1:1;
    int n=0;
    switch(q->by){
    case PI_BY_NAME: n=cmpname(a->name,b->name);break;
    case PI_BY_CPU_TICKS: n=cmp64(a->cpu_ticks,b->cpu_ticks);break;
    case PI_BY_MEMORY: n=cmp64(a->resident_bytes,b->resident_bytes);break;
    case PI_BY_STATE: n=cmp64(a->state,b->state);break;
    default: n=cmp64(a->pid,b->pid);break;
    }
    if(q->descending)n=-n;
    return n?n:cmp64(a->pid,b->pid);
}
enum pi_status pi_view_after(const struct pr_table *p,const struct ws_service *w,
                       const struct pi_query *q,const struct pi_row *after,struct pi_row *out,
                       size_t cap,struct pi_view_info *info,uint64_t *resident_bytes)
{
    if(!p||!w||!q||!info||(cap&&!out)||
       q->by<PI_BY_PID||q->by>PI_BY_STATE||!valid_search(q->search))
        return PI_ARGUMENT;
    struct pi_snapshot_info snapshot={.process_serial=p->change_serial,.window_generation=w->compositor_generation};
    size_t total=0,written=0,remaining=0;uint64_t bytes=0;
    for(unsigned i=0;i<pr_capacity(p);i++){
        const struct pr_entry *entry=&pr_records_const(p)[i];
        if(entry->state!=PR_READY&&entry->state!=PR_RUNNING&&entry->state!=PR_WAITING)continue;
        struct pi_row row={.pid=entry->pid,.parent_pid=entry->parent_pid,.type=entry->type,.state=entry->state,
            .cpu_ticks=entry->cpu_ticks,.resident_bytes=entry->resident_bytes};
        for(unsigned j=0;j<ws_capacity(w);j++){
            const struct ws_window *win=&ws_records_const(w)[j];
            if(win->id&&win->role==WS_APP_WINDOW&&win->owner_pid==entry->pid)++row.open_windows;
        }
        row.group=entry->type==PR_KERNEL_TASK?PI_SYSTEM:row.open_windows?PI_APPLICATIONS:PI_BACKGROUND;
        ++snapshot.total;
        if(resident_bytes){
            if(row.resident_bytes>UINT64_MAX-bytes)return PI_ARGUMENT;
            bytes+=row.resident_bytes;
        }
        if(row.group==PI_SYSTEM)++snapshot.system;
        else if(row.group==PI_APPLICATIONS)++snapshot.applications;
        else ++snapshot.background;
        for(unsigned j=0;j<PR_LABEL_BYTES;j++)row.name[j]=entry->label[j];
        if(!matches(&row,q->search))continue;
        ++total;
        if(after&&compare(&row,after,q)<=0)continue;
        ++remaining;
        if(!cap)continue;
        size_t pos=written;
        if(pos==cap){if(compare(&row,&out[pos-1],q)>=0)continue;--pos;}
        else ++written;
        while(pos&&compare(&row,&out[pos-1],q)<0){out[pos]=out[pos-1];--pos;}
        out[pos]=row;
    }
    info->source=snapshot;
    info->matched=total;
    if(resident_bytes)*resident_bytes=bytes;
    return remaining>cap?PI_TRUNCATED:PI_OK;
}
enum pi_status pi_view(const struct pr_table *p,const struct ws_service *w,
                       const struct pi_query *q,struct pi_row *out,
                       size_t cap,struct pi_view_info *info){
    return pi_view_after(p,w,q,0,out,cap,info,0);
}
