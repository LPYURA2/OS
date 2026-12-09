#include <styleos/deep_drop_memory_v1.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls,busy=2,err;static size_t pos;static uint8_t source[4097],sink[4097];
struct sty_reply sty_call(uint64_t op,uint64_t arg,uint64_t addr,uint64_t n){
 ++calls;
 if(op==STY_DROP_STREAM_BEGIN_IMAGE){assert(arg==1&&addr==0&&n==sizeof source);return (struct sty_reply){0,2};}
 if(op==STY_DROP_STREAM_WRITE){assert(arg==2&&addr&&n&&n<=1024&&n<=sizeof source-pos);if(busy){--busy;return (struct sty_reply){STY_DD_BUSY,0};}if(err)return (struct sty_reply){err,0};memcpy(sink+pos,(void *)(uintptr_t)addr,n);pos+=n;return (struct sty_reply){0,0};}
 if(op==STY_DROP_CANCEL){assert(arg==2&&!addr&&!n);return (struct sty_reply){0,0};}
 if(op==STY_DROP_DECLINE){assert(arg==1&&!addr&&!n);return (struct sty_reply){0,0};}
 if(op==STY_INPUT_POLL){assert(!arg&&addr&&n==64);return (struct sty_reply){STY_EMPTY,0};}
 assert(0);return (struct sty_reply){1,0};
}
int main(void){
 for(size_t i=0;i<sizeof source;i++)source[i]=(uint8_t)(i*19+i/7);
 struct sty_drop_memory_sender s={0};assert(sty_drop_memory_begin(&s,1,sizeof source,STY_DROP_IMAGE));assert(!sty_drop_memory_begin(&s,1,sizeof source,STY_DROP_IMAGE));
 assert(!sty_drop_memory_step(&s,source,sizeof source)&&!s.queued);assert(!sty_drop_memory_step(&s,source,sizeof source)&&!s.queued);
 while(!sty_drop_memory_step(&s,source,sizeof source)){}assert(!s.id&&s.outcome==0&&s.queued==sizeof source&&pos==sizeof source&&!memcmp(source,sink,sizeof source));
 pos=0;assert(sty_drop_memory_begin(&s,1,sizeof source,STY_DROP_IMAGE));assert(sty_drop_memory_cancel(&s)&&!s.id);assert(!sty_drop_memory_cancel(&s));
 assert(sty_drop_memory_begin(&s,1,sizeof source,STY_DROP_IMAGE));err=STY_DD_DENIED;assert(sty_drop_memory_step(&s,source,sizeof source)&&s.outcome==STY_DD_DENIED&&!s.id);err=0;
 assert(sty_drop_memory_begin(&s,1,sizeof source,STY_DROP_IMAGE));assert(sty_drop_memory_step(&s,source,1)&&s.outcome==STY_DD_INVALID&&!s.id);
 assert(sty_drop_decline(1).status==0);uint8_t wire[64];assert(sty_window_poll(0,wire,sizeof wire)==STY_EMPTY);
 printf("Deep Drop memory sender SDK PASS: %u mock calls, 4097 bytes, retry/cancel/error/decline/poll\n",calls);return 0;
}
