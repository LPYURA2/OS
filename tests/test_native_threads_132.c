#include <styleos/native_threads_132.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
static bool refuse;
static void *alloc(void *unused,size_t bytes){(void)unused;return refuse?0:malloc(bytes);}
static void release(void *unused,void *ptr,size_t bytes){(void)unused;(void)bytes;free(ptr);}
/* Use the exact thread bank selected by the installed broker path. Test
 * both a detached waiter and an all-waiting carrier, and a last runnable
 * worker exiting while its siblings remain blocked. */
static void waits(void){
 struct th132_bank b={0};assert(kr132_configure(&b.records,(struct kr132_allocator){0,alloc,release,0}));
 struct th132_owner a={1,0x2000,7},foreign={2,0x3000,8};
 struct s846_extent e={.code=2,.data=1,.stack=4};
 struct up_context ctx={.pc=S846_CODE,.sp=S846_STACK+4*4096,.status=2,.cs=0x5b,.ss=0x63};
 struct s849_image fp;assert(s849_image_reset(&fp,0xffbf));
 struct th132_request q={S846_CODE+32,77,S846_STACK,S846_STACK+4096,S846_STACK+3*4096};
 uint64_t a1=0,a2=0,out=0;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&a1)==TH132_OK);q.low+=4096;q.high+=4096;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&a2)==TH132_OK);
 ctx.gpr[0]=6;fp.bytes[160]=11;
 assert(!th132_park(&b,a,RT865_WAIT_FILE,0));
 assert(!th132_park(&b,a,RT865_WAIT_INPUT,UINT64_MAX));
 assert(th132_park(&b,a,RT865_WAIT_INPUT,0)&&th132_ready(&b,a));
 assert(!th132_park(&b,a,RT865_WAIT_FILE,3));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&th132_active(&b,a)->id==a1);
 ctx.gpr[0]=22;fp.bytes[160]=22;
 assert(th132_park(&b,a,RT865_WAIT_FILE,123)&&th132_ready(&b,a));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&th132_active(&b,a)->id==a2);
 ctx.gpr[0]=33;fp.bytes[160]=33;
 assert(th132_park(&b,a,RT865_WAIT_FILE,456)&&!th132_ready(&b,a));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&th132_active(&b,a)->id==a2);
 assert(!th132_wake(&b,foreign,a1,RT865_WAIT_FILE,123));
 assert(!th132_wake(&b,a,a1,RT865_WAIT_FILE,456));
 assert(th132_wake(&b,a,a1,RT865_WAIT_FILE,123)&&th132_ready(&b,a));
 assert(!th132_wake(&b,a,a1,RT865_WAIT_FILE,123));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&th132_active(&b,a)->id==a1&&ctx.gpr[0]==22&&fp.bytes[160]==22);
 assert(th132_exit(&b,a,99)==TH132_OK);
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&!th132_ready(&b,a)&&th132_active(&b,a)->id==0&&ctx.gpr[0]==6&&fp.bytes[160]==11);
 assert(th132_join(&b,a,a1,&out)==TH132_OK&&out==99);
 assert(th132_wake(&b,a,a2,RT865_WAIT_FILE,456));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&th132_active(&b,a)->id==a2&&ctx.gpr[0]==33&&fp.bytes[160]==33);
 assert(th132_wake(&b,a,0,RT865_WAIT_INPUT,0));
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&!th132_active(&b,a)->id&&ctx.gpr[0]==6&&fp.bytes[160]==11);
 th132_reap(&b,a);assert(!b.records.capacity&&!b.records.data);
 puts("Native thread waits: detached input/file, all blocked, foreign/stale receipt refusal, carrier handoff on exit, independent wake and FP/context persistence PASS (host model)");
}
/* A hardware wave borrows detached ready contexts without mutating their
 * owner. After all returns, select exact IDs, not table indexes or stale
 * pointers. Broker waits/exit can precede the next sibling's commit. */
static void joined_wave(void){
 struct th132_bank b={0};assert(kr132_configure(&b.records,(struct kr132_allocator){0,alloc,release,0}));
 struct th132_owner a={1,0x2000,7},foreign={2,0x3000,8};
 struct s846_extent e={.code=2,.data=1,.stack=4};struct up_context ctx={.pc=S846_CODE,.sp=S846_STACK+4*4096,.status=2,.cs=0x5b,.ss=0x63};
 struct s849_image fp;assert(s849_image_reset(&fp,0xffbf));fp.bytes[160]=17;
 struct th132_request q={S846_CODE+32,77,S846_STACK,S846_STACK+4096,S846_STACK+3*4096};
 uint64_t a1=0,a2=0,out=0;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&a1)==TH132_OK);q.low+=4096;q.high+=4096;q.arg=88;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&a2)==TH132_OK);
 assert(!th132_select(&b,foreign,a1,&ctx,&fp,0xffbf));assert(!th132_select(&b,a,0,&ctx,&fp,0xffbf));
 assert(th132_park(&b,a,RT865_WAIT_INPUT,0));
 assert(th132_select(&b,a,a1,&ctx,&fp,0xffbf)&&ctx.gpr[5]==77&&fp.bytes[160]==0);
 ctx.gpr[14]=1;fp.bytes[160]=11;assert(th132_exit(&b,a,123)==TH132_OK);
 assert(!th132_select(&b,a,0,&ctx,&fp,0xffbf));
 assert(th132_select(&b,a,a2,&ctx,&fp,0xffbf)&&ctx.gpr[5]==88&&fp.bytes[160]==0);
 assert(!th132_select(&b,a,a1,&ctx,&fp,0xffbf));assert(th132_join(&b,a,a1,&out)==TH132_OK&&out==123);
 ctx.gpr[14]=2;fp.bytes[160]=22;assert(th132_wake(&b,a,0,RT865_WAIT_INPUT,0));
 assert(th132_select(&b,a,0,&ctx,&fp,0xffbf)&&fp.bytes[160]==17);
 assert(th132_select(&b,a,a2,&ctx,&fp,0xffbf)&&ctx.gpr[14]==2&&fp.bytes[160]==22);
 th132_reap(&b,a);assert(!b.records.capacity&&!b.records.data);
 puts("Native sibling-wave commit: exact detached ID, wait/exit then next result, independent FP, foreign/active/dead refusal PASS (host model)");
}
static void managed_stack(void){
 struct th132_bank b={0};assert(kr132_configure(&b.records,(struct kr132_allocator){0,alloc,release,0}));
 struct th132_owner a={1,0x2000,7},foreign={2,0x3000,8};
 struct s846_extent e={.code=2,.data=1,.stack=1};
 struct up_context ctx={.pc=S846_CODE,.sp=S846_STACK+4096,.status=2,.cs=0x5b,.ss=0x63};
 struct s849_image fp;assert(s849_image_reset(&fp,0xffbf));
 uint64_t base=UINT64_C(1)<<40,id=0,out=0;
 struct th132_request q={S846_CODE+32,77,base,base+0x1100000,S846_STACK};
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&id)==TH132_INVALID);
 assert(th132_create_managed(&b,a,e,&ctx,&q,0xffbf,&id)==TH132_OK&&id);
 assert(th132_stack_owned(&b,a,base)&&!th132_stack_owned(&b,foreign,base));
 assert(th132_create_managed(&b,a,e,&ctx,&q,0xffbf,&out)==TH132_INVALID);
 assert(th132_rotate(&b,a,&ctx,&fp,0xffbf)&&ctx.sp==q.high-8);
 struct th132_record *r=th132_active(&b,a);struct s846_extent x=th132_extent(r,e);
 assert(s846_extent_valid(x)&&s846_stack(x)==base&&x.stack==0x1100&&s846_stack(e)==S846_STACK);
 assert(th132_exit(&b,a,99)==TH132_OK&&th132_rotate(&b,a,&ctx,&fp,0xffbf)&&ctx.sp==S846_STACK+4096);
 assert(th132_join(&b,a,id,&out)==TH132_BUSY);
 r=th132_find(&b,a,id);r->stack_freed=true;
 assert(!th132_stack_owned(&b,a,base)&&th132_join(&b,a,id,&out)==TH132_OK&&out==99);
 th132_reap(&b,a);assert(!b.records.capacity);
 puts("Managed worker stack: independent 17 MiB geometry, legacy/overlap/foreign refusal, context restoration and join-after-reclaim PASS");
}
int main(void){
 waits();joined_wave();managed_stack();
 struct th132_bank b={0};assert(kr132_configure(&b.records,(struct kr132_allocator){0,alloc,release,0}));
 struct th132_owner a={1,0x2000,7},peer={2,0x3000,8},stale={1,0x2000,6};
 struct s846_extent e={.code=2,.data=1,.stack=128};
 struct up_context ctx={.pc=S846_CODE,.sp=S846_STACK+128*4096,.status=2,.cs=0x5b,.ss=0x63};
 struct s849_image fp;assert(s849_image_reset(&fp,0xffbf));fp.bytes[160]=1;
 struct th132_request q={S846_CODE+32,77,S846_STACK,S846_STACK+4096,S846_STACK+127*4096};
 uint64_t ids[65],out=99;refuse=true;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&out)==TH132_NO_MEMORY&&out==99&&!b.records.capacity);refuse=false;
 for(unsigned i=0;i<65;i++){
  q.low=S846_STACK+4096*i;q.high=q.low+4096;q.arg=100+i;
  assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&ids[i])==TH132_OK);
 }
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&out)==TH132_INVALID&&out==99);
 q.low=S846_STACK+66*4096;q.high=q.low+4096;q.entry=S846_DATA;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&out)==TH132_INVALID);q.entry=S846_CODE;
 assert(th132_create(&b,peer,e,&ctx,&q,0xffbf,&out)==TH132_OK);
 const uint64_t peer_id=out;
 assert(th132_join(&b,peer,ids[0],&out)==TH132_MISSING&&out==peer_id);
 assert(th132_join(&b,stale,ids[0],&out)==TH132_MISSING&&out==peer_id);
 assert(th132_join(&b,a,ids[0],&out)==TH132_BUSY);
 assert(th132_exit(&b,a,0)==TH132_INVALID);
 for(unsigned round=0;round<3;round++){
  for(unsigned i=0;i<65;i++){
   assert(th132_rotate(&b,a,&ctx,&fp,0xffbf));
   assert(th132_active(&b,a)->id==ids[i]&&ctx.gpr[5]==100+i&&ctx.sp==S846_STACK+(i+1)*4096-8);
   assert(ctx.gpr[14]==round&&fp.bytes[160]==round);ctx.gpr[14]++;fp.bytes[160]++;
   if(round==2)assert(th132_exit(&b,a,500+i)==TH132_OK);
  }
  assert(th132_rotate(&b,a,&ctx,&fp,0xffbf));assert(!th132_active(&b,a)->id&&ctx.sp==S846_STACK+128*4096&&fp.bytes[160]==1);
 }
 for(unsigned i=0;i<65;i++){
  assert(th132_join(&b,a,ids[i],&out)==TH132_OK&&out==500+i);
  assert(th132_join(&b,a,ids[i],&out)==TH132_MISSING);
 }
 q.low=S846_STACK;q.high=q.low+4096;
 assert(th132_create(&b,a,e,&ctx,&q,0xffbf,&out)==TH132_OK&&out>ids[64]);
 th132_reap(&b,a);assert(!th132_active(&b,a)&&th132_active(&b,peer));
 th132_reap(&b,peer);assert(!b.records.capacity&&!b.records.data);
 puts("Native thread bank: 65 worker contexts + main, 3 rounds, per-thread integer/FP persistence, stack overlap/foreign/stale/refusal checks, join/reuse/reclaim PASS (host model)");
}
