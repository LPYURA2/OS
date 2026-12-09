#include "native_deep_drop.h"
#include <styleos/arch.h>
#include <styleos/native_runtime_865.h>

static struct dd_ipc ipc;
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
void native_drop_reconcile(void)
{
    if ((ipc.gesture.id || dd_pending(&ipc.broker)) && dd_ipc_reconcile(&ipc,ticks()))
        arch_puts("STYLEOS DD72 REVOKED\n");
}
enum dd_status native_drop_call(const struct rt862_selection *t,unsigned op,uint64_t id,
                                uint64_t address,uint64_t size,uint64_t *result)
{
    *result=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    uint8_t scratch[DD_TEXT_MAX]={0};
#endif
    uint8_t *alias=0;
    const bool reading=op==DD_CALL_READ || op==DD_CALL_STREAM_CHUNK;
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
    if(rc==DD_OK&&reading&&(!*result||*result>size||
       !s865_native_buffer(t->slot,t->pid,t->handle,t->child_root,address,scratch,(size_t)*result,true)))return DD_INVALID;
    volatile uint8_t *wipe=scratch;for(size_t i=0;i<sizeof scratch;i++)wipe[i]=0;
#endif
    return rc;
}
