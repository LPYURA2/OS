#include "../boot/x86_64/pool_read_window_132.h"
#include <assert.h>
#include <stdio.h>
struct fixture { uint64_t sectors; unsigned calls; bool fail_bulk,fail_all; uint8_t epoch; };
static bool read(void *ctx,uint64_t first,size_t count,uint8_t *out){
    struct fixture *f=ctx;
    assert(count&&first<f->sectors&&count<=f->sectors-first);
    assert((uintptr_t)out%4096==0);
    f->calls++;
    for(size_t i=0;i<count*512;i++)out[i]=(uint8_t)(first+i/512+f->epoch);
    return !f->fail_all&&(!f->fail_bulk||count==1);
}
int main(void){
    struct prw132_window w={0};struct fixture f={.sectors=67};uint8_t out[512];
    for(uint64_t i=0;i<f.sectors;i++){
        assert(prw132_get(&w,&f,1,f.sectors,i,read,&f,out));
        for(size_t j=0;j<512;j++)assert(out[j]==i);
    }
    assert(f.calls==9);
    assert(!prw132_get(&w,&f,1,f.sectors,67,read,&f,out));
    f.epoch=10;assert(prw132_get(&w,&f,2,f.sectors,66,read,&f,out)&&out[0]==76&&f.calls==10);
    prw132_invalidate(&w);f.epoch=20;
    assert(prw132_get(&w,&f,2,f.sectors,66,read,&f,out)&&out[0]==86&&f.calls==11);
    f.fail_bulk=true;assert(prw132_get(&w,&f,2,f.sectors,1,read,&f,out)&&out[0]==21&&f.calls==13);
    f.fail_all=true;assert(!prw132_get(&w,&f,2,f.sectors,2,read,&f,out)&&!w.count&&f.calls==15);
    f.fail_all=f.fail_bulk=false;assert(prw132_get(&w,&f,2,f.sectors,2,read,&f,out)&&out[0]==22);
    struct fixture other={.sectors=67,.epoch=30};
    assert(prw132_get(&w,&other,2,other.sectors,2,read,&other,out)&&out[0]==32&&other.calls==1);
    puts("PRW132 PASS: 67 sequential sectors / 9 reads, final partial window, media/device identity, invalidation, failed bulk fallback, failed read refusal");
}
