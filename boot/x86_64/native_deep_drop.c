#include "native_deep_drop.h"
#include <styleos/arch.h>
#include <styleos/native_runtime_865.h>
#ifdef STYLEOS_OWNED_SHELL_865
#include "native_executor_865.h"
#endif

static struct dd_ipc ipc;
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
static struct dd133_file_source file_source;
static struct dd133_destination file_destination;
#ifdef STYLEOS_CLEAN_INSTALLED_130
static struct dd133_picker file_picker;
static struct dd133_picker_browser file_browser;
#endif
#endif
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#include "physical_pool_132.h"
#endif
static bool drop_ready(void){
 if(!ipc.broker.channel&&dd_init(&ipc.broker,(struct nwc_service *)nwc_global())!=DD_OK)return false;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 if(!kr132_enabled(&ipc.broker.transfers)&&!s132_pool_drop_bind(&ipc.broker))return false;
#endif
 return true;
}
/* Broker calls are serialized. Lifetime is in TSC ticks, independent of whether
 * either process runs. No promise of a calibrated wall-clock duration. */
#define DD_LIFETIME_TSC (UINT64_C(1)<<37)
static uint64_t ticks(void)
{
    uint32_t hi,lo;
    __asm__ volatile("lfence; rdtsc; lfence" : "=a"(lo),"=d"(hi) :: "memory");
    return ((uint64_t)hi<<32)|lo;
}
void native_drop_gesture(uint32_t from,uint32_t to)
{
    if (!drop_ready())
        return;
    if (dd_ipc_gesture(&ipc,from,to,ticks(),DD_LIFETIME_TSC)==DD_OK)
        arch_puts("STYLEOS DD72 GESTURE\n");
}
bool native_drop_task_gesture(uint32_t from,const struct nwc_task *target)
{
    if (!drop_ready())
        return false;
    if (dd_ipc_task_gesture(&ipc,from,target,ticks(),DD_LIFETIME_TSC)!=DD_OK)
        return false;
    arch_puts("STYLEOS DD73 TASK-GESTURE\n");
    return true;
}
bool native_drop_escape(uint32_t focused_window){return dd_ipc_escape(&ipc,focused_window,ticks());}
void native_drop_reconcile(void)
{
    if ((ipc.gesture.id || dd_pending(&ipc.broker)) && dd_ipc_reconcile(&ipc,ticks()))
        arch_puts("STYLEOS DD72 REVOKED\n");
}
enum dd_status native_drop_call(const struct rt862_selection *t,unsigned op,uint64_t id,
                                uint64_t address,uint64_t size,uint64_t *result)
{
    *result=0;
    if(op==DD_CALL_CREATE){
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
        if(address||size)return DD_INVALID;
        struct dd_endpoint e={.pid=t->pid,.generation=t->handle,.root=t->child_root};
#ifdef STYLEOS_CLEAN_INSTALLED_130
        if(!file_destination.offer)return dd133_picker_request(&file_picker,&file_destination,&ipc,e,id,ticks());
#endif
        return dd133_destination_request(&file_destination,&ipc,e,id,ticks());
#else
        return DD_INVALID;
#endif
    }
    if(op==DD_CALL_REPLACE){
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
        if(address)return DD_INVALID;
        return dd133_file_replace_request(&file_source,&ipc,(struct dd_endpoint){.pid=t->pid,.generation=t->handle,.root=t->child_root},id,size,ticks());
#else
        return DD_INVALID;
#endif
    }
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    uint8_t scratch[DD_TEXT_MAX]={0};
#endif
    uint8_t *alias=0;
    const bool reading=op==DD_CALL_READ || op==DD_CALL_STREAM_CHUNK || op==DD_CALL_FILE_NAME;
    const bool writing=op==DD_CALL_OFFER || op==DD_CALL_STREAM_WRITE;
    const bool stream_begin=op==DD_CALL_STREAM_BEGIN || (op>=DD_CALL_STREAM_BEGIN_TEXT && op<=DD_CALL_STREAM_BEGIN_IMAGE);
    if (writing || reading) {
        if (!size || size>DD_TEXT_MAX) return DD_INVALID;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
        if(!s865_native_buffer(t->slot,t->pid,t->handle,t->child_root,address,0,size,reading)||
           (writing&&!s865_native_copy_data(t->slot,t->pid,t->handle,t->child_root,address,scratch,size)))return DD_INVALID;
        alias=scratch;
#else
        alias=(uint8_t *)s865_native_data_span(t->slot,t->pid,t->handle,t->child_root,address,size);
#endif
        if (!alias) return DD_INVALID;
    } else if (address || (size && !stream_begin)) return DD_INVALID;
    struct dd_endpoint caller={.pid=t->pid,.generation=t->handle,.root=t->child_root};
    enum dd_status rc=dd_ipc_call(&ipc,caller,op,id,alias,size,ticks(),result);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    if(rc==DD_OK&&reading&&(*result>size||(!*result&&op==DD_CALL_READ)||
       (*result&&!s865_native_buffer(t->slot,t->pid,t->handle,t->child_root,address,scratch,(size_t)*result,true))))return DD_INVALID;
    volatile uint8_t *wipe=scratch;for(size_t i=0;i<sizeof scratch;i++)wipe[i]=0;
#endif
    return rc;
}

#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
static uint64_t drop_file_get(const uint8_t *p){uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void drop_file_put(uint8_t *p,uint64_t v){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(v>>(8*i));}
enum po64_status native_drop_file_request(struct ex111_scope *scope,struct nf85_service *f,struct nf85_owner o,const uint8_t *p,size_t n){
 if(!p||n!=64)return PO64_INVALID;
 struct dd133_file_request r={drop_file_get(p),drop_file_get(p+8),drop_file_get(p+16),drop_file_get(p+24),
  drop_file_get(p+32),drop_file_get(p+40),drop_file_get(p+48),drop_file_get(p+56)};
 return dd133_file_submit_supervised(&file_source,&ipc,scope,f,o,r,ticks());
}
enum po64_status native_drop_file_take(struct nf85_owner o,uint8_t *p,size_t n){
 if(!p||n!=32)return PO64_INVALID;
 struct dd133_file_receipt r;
 enum po64_status status=dd133_file_take(&file_source,&ipc,o,&r,ticks());
 if(status==PO64_OK){drop_file_put(p,r.gesture);drop_file_put(p+8,r.grant);drop_file_put(p+16,r.transfer);drop_file_put(p+24,r.bytes);}
 return status;
}
enum po64_status native_drop_file_cancel(struct nf85_owner o,uint64_t gesture){
 return dd133_file_cancel(&file_source,&ipc,o,gesture,ticks());
}
enum po64_status native_drop_file_admit_destination(uint64_t id,struct ex111_scope *approved,const uint8_t *name,size_t n){
 if(!s865_executor_idle())return PO64_DENIED;
 return dd133_destination_admit(&file_destination,&ipc,id,approved,name,n,ticks());
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
extern enum po64_status s133_drop_root_scope(struct ex111_scope *,struct dd_endpoint,unsigned);
uint64_t native_drop_picker_view(char *name,size_t cap){
 struct dd_transfer *t=dd133_picker_live(&file_picker,&ipc,ticks());
 if(file_browser.offer&&(!t||file_browser.offer!=t->id))dd133_browser_clear(&file_browser);
 if(!name||!cap)return 0;
 if(!t||cap<=t->name_length){name[0]=0;return 0;}
 for(size_t i=0;i<t->name_length;i++)name[i]=(char)t->name[i];
 name[t->name_length]=0;return t->id;
}
bool native_drop_picker_browse(uint64_t id,unsigned root,struct dd133_picker_page *page){
 if(!page||!id||id!=file_picker.offer||!s865_executor_idle()||!dd133_picker_live(&file_picker,&ipc,ticks()))return false;
 struct ex111_scope approved={0};
 enum po64_status rc=s133_drop_root_scope(&approved,file_picker.target,root);
 if(rc==PO64_OK)rc=dd133_browser_open(&file_browser,&file_picker,&ipc,&approved,ticks());
 ex111_close(&approved);if(rc!=PO64_OK)return false;*page=file_browser.page;return true;
}
bool native_drop_picker_move(uint64_t id,unsigned action,struct dd133_picker_page *page){
 if(!page||!id||id!=file_picker.offer||!s865_executor_idle()||dd133_browser_move(&file_browser,&file_picker,&ipc,action,ticks())!=PO64_OK)return false;
 *page=file_browser.page;return true;
}
bool native_drop_picker_choose(uint64_t id){
 return id&&id==file_picker.offer&&s865_executor_idle()&&dd133_browser_save(&file_browser,&file_picker,&file_destination,&ipc,ticks())==PO64_OK;
}
void native_drop_picker_cancel(uint64_t id){if(id&&id==file_picker.offer){(void)dd133_picker_cancel(&file_picker,&ipc,ticks());dd133_browser_clear(&file_browser);}}

#endif
bool native_drop_scope_borrowed(const struct ex111_scope *scope){
 return file_destination.copy.active&&(file_destination.copy.source==scope||file_destination.copy.target==scope);
}
bool native_drop_file_idle(void){
 native_drop_reconcile();
 return !file_source.pending&&!file_source.grant&&!file_source.managed_fs&&!file_destination.offer&&!file_destination.copy.active
#ifdef STYLEOS_CLEAN_INSTALLED_130
  &&!dd133_picker_live(&file_picker,&ipc,ticks())
#endif
  ;
}
bool native_drop_file_before_unmount(struct po64_service *fs){
 uint64_t now=ticks();
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(file_browser.scope.fs==fs){(void)dd133_picker_cancel(&file_picker,&ipc,now);dd133_browser_clear(&file_browser);}
#endif
 return dd133_destination_before_unmount(&file_destination,&ipc,fs,now)&&dd133_file_before_unmount(&file_source,&ipc,fs,now);
}
void native_drop_file_pump(struct ex133_contexts *contexts,struct nf85_service *f){
 struct nf85_owner o=file_source.owner;
 struct ex112_queue *q=ex133_context_find(contexts,o.pid,o.handle,o.root);
 struct ex111_scope *scope=q?&q->scope:0;
 uint64_t now=ticks();
 (void)dd133_destination_pump(&file_destination,&ipc,&file_source,scope,now);
 (void)dd133_file_pump(&file_source,&ipc,scope,f,now);
}
#endif
