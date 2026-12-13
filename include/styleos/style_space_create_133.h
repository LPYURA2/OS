#ifndef STYLEOS_SPACE_CREATE_133_H
#define STYLEOS_SPACE_CREATE_133_H
#include <styleos/style_space_catalog_133.h>
#include <styleos/style_space_live_133.h>
/* Shared create command for either shell entry point. The caller owns all
 * capture storage, freezes selected windows and provider bytes until final
 * decision, and retires ordinary brokers before an exclusive remount of the
 * same pool. This is not a user IPC token. Zero-init; never copy/replay. */
struct sp133_create_request {
 struct sp133_catalog_binding binding;
 struct sd64_key name;
 const struct sp133_capture_window *windows;
 size_t count;
 bool ready;
};
static inline void sp133_create_discard(struct sp133_create_request *r){if(r)*r=(struct sp133_create_request){0};}
static inline enum po64_status sp133_create_prepare(struct po64_service *fs,const struct nwc_service *n,
 const struct sp133_selection *selection,const uint32_t *order,size_t count,uint32_t focus,
 sp133_live_provider provider,void *context,struct sp133_capture_window *scratch,size_t cap,
 const uint8_t *name,size_t length,struct sp133_create_request *out){
 if(!fs||!n||!selection||!out||!name||!length||length>SD64_NAME||!count||!scratch||cap<count)return PO64_INVALID;
 if(out->ready)return PO64_BUSY;
 struct sp133_create_request r={.name={.parent=1,.length=(uint16_t)length},.windows=scratch,.count=count};
 for(size_t i=0;i<length;i++)r.name.name[i]=name[i];
 if(!sd64_key_valid(&r.name)||po134_stage_name(&r.name))return PO64_INVALID;
 enum po64_status rc=sp133_catalog_bind(fs,n->sessions,&r.binding);if(rc!=PO64_OK)return rc;
 if(selection->session!=r.binding.session||selection->epoch!=r.binding.epoch)return PO64_STALE;
 rc=sp133_live_collect(n,selection,order,count,focus,provider,context,scratch,cap);if(rc!=PO64_OK)return rc;
 if(!sp133_selection_current(n,selection))return PO64_STALE;
 r.ready=true;*out=r;return PO64_OK;
}
/* Both confirmation and cancellation retire the preparation. No implicit
 * overwrite, close, launch or retry, even after an uncertain media result. */
static inline enum po64_status sp133_create_commit(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot s,struct sp133_create_request *r,bool consent,bool (*cancel)(void *),void *ctx){
 if(!r)return PO64_INVALID;
 if(!r->ready)return PO64_STALE;
 struct sp133_create_request v=*r;sp133_create_discard(r);
 if(!consent)return PO64_CANCELLED;
 return sp133_catalog_save(fs,u,&v.binding,s,v.name.name,v.name.length,0,v.windows,v.count,cancel,ctx);
}
/* Supervisor-only same-pool transaction. Requires quiescent brokers and
 * rebind by caller after remount. Consumes the preparation on every result. */
enum po64_status sp133_create_scoped_commit(struct po64_service *,const struct usr_runtime *,struct sp133_create_request *,bool consent);
/* Same transaction with an exact committed catalog object receipt. Output
 * is unchanged on any non-OK result, including a failed scope restoration. */
enum po64_status sp133_create_scoped_commit_row(struct po64_service *,const struct usr_runtime *,struct sp133_create_request *,bool,struct po64_row *);
#endif
