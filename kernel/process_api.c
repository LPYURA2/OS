#include <styleos/process_api.h>

static int request_valid(const struct pa_request *r)
{
    if (!r || r->version != PA_VERSION || r->reserved ||
        r->descending > 1u || r->order < PI_BY_PID ||
        r->order > PI_BY_STATE) return 0;
    for (unsigned i = 0; i < PA_SEARCH_BYTES; ++i)
        if (!r->search[i]) return 1;
    return 0;
}

enum pa_status pa_read_supervisor(const struct pr_table *processes,
                       const struct ws_service *windows,
                       const struct pa_request *request,
                       struct pa_row *rows, size_t capacity,
                       struct pa_reply *reply)
{
    if (!processes || !windows || !request || !reply ||
        capacity > PA_MAX_ROWS || (capacity && !rows))
        return PA_BAD_REQUEST;
    if (!request_valid(request)) return PA_BAD_REQUEST;

    struct pi_row scratch[PA_MAX_ROWS];
    struct pi_view_info view;
    const struct pi_query q = {
        .by = (enum pi_order)request->order,
        .descending = request->descending != 0,
        .search = request->search,
    };
    enum pi_status status=pi_view(processes,windows,&q,scratch,capacity,&view);
    if(status!=PI_OK&&status!=PI_TRUNCATED)return PA_BAD_REQUEST;
    const size_t written = view.matched < capacity ? view.matched : capacity;
    for (size_t i = 0; i < written; ++i) {
        const struct pi_row *src = &scratch[i];
        struct pa_row *dst = &rows[i];
        dst->pid = src->pid;
        dst->parent_pid = src->parent_pid;
        dst->group = (uint32_t)src->group;
        dst->type = (uint32_t)src->type;
        dst->state = (uint32_t)src->state;
        dst->open_windows = src->open_windows;
        dst->cpu_ticks = src->cpu_ticks;
        dst->resident_bytes = src->resident_bytes;
        for (unsigned j = 0; j < PA_NAME_BYTES; ++j)
            dst->name[j] = src->name[j];
    }
    *reply = (struct pa_reply){
        .version = PA_VERSION,
        .process_serial = view.source.process_serial,
        .window_generation = view.source.window_generation,
        .total = (uint32_t)view.source.total,
        .matched = (uint32_t)view.matched,
        .returned = (uint32_t)written,
        .applications = (uint32_t)view.source.applications,
        .background = (uint32_t)view.source.background,
        .system = (uint32_t)view.source.system,
        .measurement_flags = 0, /* NO fabricated CPU% or RAM confidence */
    };
    return view.matched > capacity ? PA_TRUNCATED : PA_OK;
}

/* The scratch page is bounded but the registry is not. Advance a copied
 * sort key through earlier pages; no borrowed process pointer or heap
 * allocation survives the serialized query. */
enum pa_status pa_read_supervisor_page(const struct pr_table *p,const struct ws_service *w,
 const struct pa_request *request,size_t offset,struct pa_row *rows,size_t capacity,
 struct pa_reply *reply,uint64_t *resident_bytes){
    if(!p||!w||!request_valid(request)||!reply||!resident_bytes||capacity>PA_MAX_ROWS||
       (capacity&&!rows))return PA_BAD_REQUEST;
    struct pi_row scratch[PA_MAX_ROWS],anchor;bool have=false;
    struct pi_view_info view;uint64_t bytes=0;size_t skipped=0,written=0;
    const struct pi_query q={.by=(enum pi_order)request->order,.descending=request->descending!=0,.search=request->search};
    enum pi_status status;
    while(skipped<offset){
        size_t step=offset-skipped;if(step>PA_MAX_ROWS)step=PA_MAX_ROWS;
        status=pi_view_after(p,w,&q,have?&anchor:0,scratch,step,&view,&bytes);
        if(status!=PI_OK&&status!=PI_TRUNCATED)return PA_BAD_REQUEST;
        if(offset>=view.matched)goto publish;
        anchor=scratch[step-1];have=true;skipped+=step;
    }
    status=pi_view_after(p,w,&q,have?&anchor:0,scratch,capacity,&view,&bytes);
    if(status!=PI_OK&&status!=PI_TRUNCATED)return PA_BAD_REQUEST;
    written=view.matched-skipped;if(written>capacity)written=capacity;
publish:
    if(view.source.total>UINT32_MAX||view.matched>UINT32_MAX)return PA_BAD_REQUEST;
    for(size_t i=0;i<written;i++){
        const struct pi_row *src=&scratch[i];
        rows[i]=(struct pa_row){.pid=src->pid,.parent_pid=src->parent_pid,.group=src->group,
          .type=src->type,.state=src->state,.open_windows=src->open_windows,.cpu_ticks=src->cpu_ticks,.resident_bytes=src->resident_bytes};
        for(unsigned j=0;j<PA_NAME_BYTES;j++)rows[i].name[j]=src->name[j];
    }
    *reply=(struct pa_reply){.version=PA_VERSION,.process_serial=view.source.process_serial,
     .window_generation=view.source.window_generation,.total=(uint32_t)view.source.total,
     .matched=(uint32_t)view.matched,.returned=(uint32_t)written,.applications=(uint32_t)view.source.applications,
     .background=(uint32_t)view.source.background,.system=(uint32_t)view.source.system};
    *resident_bytes=bytes;
    return offset<view.matched&&written<view.matched-offset?PA_TRUNCATED:PA_OK;
}

/* Existing authenticated kernel broker contract remains unchanged. */
enum pa_status pa_read(const struct pr_table *processes,
                       const struct ws_service *windows,
                       uint32_t kernel_authenticated_pid,
                       bool kernel_inspect_granted,
                       const struct pa_request *request,
                       struct pa_row *rows, size_t capacity,
                       struct pa_reply *reply)
{
    if (!processes || !windows || !request || !reply ||
        capacity > PA_MAX_ROWS || (capacity && !rows)) return PA_BAD_REQUEST;
    if (!kernel_inspect_granted ||
        !pr_is_live(processes,kernel_authenticated_pid)) return PA_DENIED;
    return pa_read_supervisor(processes,windows,request,rows,capacity,reply);
}
