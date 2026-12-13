#include <styleos/capsule_v1.h>
#include <styleos/space_v1.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint64_t args[4],calls;
struct sty_reply sty_call(uint64_t op,uint64_t arg,uint64_t address,uint64_t length){
 calls++;args[0]=op;args[1]=arg;args[2]=address;args[3]=length;return (struct sty_reply){STY_CAP_OK,91};
}
static void rejected(uint64_t op,struct sty_capsule_request r){
 uint64_t before=calls;struct sty_reply result=sty_capsule_submit(op,&r);
 assert(result.status==STY_CAP_INVALID&&!result.value&&calls==before);
}
int main(void){
 char path[]="prefs/active";uint8_t input[9001]={0},output[sizeof(struct sty_capsule_receipt)+9001];
 struct sty_capsule_request r={STY_CAPSULE_VERSION,STY_CAPSULE_SETTINGS,(uintptr_t)path,sizeof path-1,0,9001,0,0,0};
 struct sty_reply a=sty_capsule_submit(STY_CAPSULE_READ,&r);
 assert(a.status==STY_CAP_OK&&a.value==91&&args[0]==STY_CAPSULE_READ&&!args[1]&&args[2]==(uintptr_t)&r&&args[3]==72);
 struct sty_capsule_request bad=r;bad.version=2;rejected(STY_CAPSULE_READ,bad);bad=r;bad.area=3;rejected(STY_CAPSULE_READ,bad);
 bad=r;bad.path_bytes=0;rejected(STY_CAPSULE_READ,bad);bad=r;bad.path=0;rejected(STY_CAPSULE_READ,bad);
 bad=r;bad.path=UINT64_MAX-1;rejected(STY_CAPSULE_READ,bad);bad=r;bad.offset=UINT64_MAX-9000;rejected(STY_CAPSULE_READ,bad);
 bad=r;bad.data=(uintptr_t)input;rejected(STY_CAPSULE_READ,bad);bad=r;bad.id=1;rejected(STY_CAPSULE_READ,bad);
 rejected(STY_CAPSULE_TAKE,r);rejected(STY_CAPSULE_WRITE,r);
 r.data=(uintptr_t)input;r.id=3;r.revision=7;
 assert(sty_capsule_submit(STY_CAPSULE_WRITE,&r).value==91&&args[0]==STY_CAPSULE_WRITE&&!args[1]);
 bad=r;bad.revision=0;rejected(STY_CAPSULE_WRITE,bad);bad=r;bad.offset=1;rejected(STY_CAPSULE_WRITE,bad);
 bad=r;bad.data=UINT64_MAX-2;rejected(STY_CAPSULE_WRITE,bad);
 bad=r;bad.path=1;bad.path_bytes=UINT64_MAX-1;bad.bytes=3;rejected(STY_CAPSULE_WRITE,bad);
 r.bytes=0;r.data=0;r.id=r.revision=0;assert(sty_capsule_submit(STY_CAPSULE_WRITE,&r).status==STY_CAP_OK);
 bad=r;bad.data=(uintptr_t)input;rejected(STY_CAPSULE_WRITE,bad);
 uint64_t before=calls;
 assert(sty_capsule_take(0,output,sizeof output).status==STY_CAP_INVALID);
 assert(sty_capsule_take(91,output,39).status==STY_CAP_INVALID);
 assert(sty_capsule_take(91,0,40).status==STY_CAP_INVALID);
 assert(sty_capsule_cancel(0).status==STY_CAP_INVALID&&calls==before);
 assert(sty_capsule_take(91,output,sizeof output).value==91&&args[0]==STY_CAPSULE_TAKE&&args[1]==91&&args[2]==(uintptr_t)output&&args[3]==sizeof output);
 assert(sty_capsule_cancel(91).status==STY_CAP_OK&&args[0]==STY_CAPSULE_CANCEL&&args[1]==91&&!args[2]&&!args[3]);
 assert(!sty_capsule_span(UINT64_MAX,1)&&!sty_capsule_span(1,0)&&sty_capsule_span(0,0));
 struct sty_space_info info={STY_SPACE_VERSION,91,STY_SPACE_CAPTURE,0,0};
 assert(sty_space_info_valid(&info));info.mode=STY_SPACE_APPLY;assert(!sty_space_info_valid(&info));info.schema=3;info.bytes=9001;assert(sty_space_info_valid(&info));
 struct sty_space_transfer t={STY_SPACE_VERSION,3,(uintptr_t)input,sizeof input};
 before=calls;assert(sty_space_query(0).status==STY_SPACE_INVALID&&calls==before);
 assert(sty_space_query(&info).value==91&&args[0]==STY_SPACE_QUERY&&!args[1]&&args[2]==(uintptr_t)&info&&args[3]==40);
 assert(sty_space_transfer(STY_SPACE_SUBMIT,91,&t).value==91&&args[0]==STY_SPACE_SUBMIT&&args[1]==91&&args[2]==(uintptr_t)&t&&args[3]==32);
 before=calls;t.position=0;assert(sty_space_transfer(STY_SPACE_SUBMIT,91,&t).status==STY_SPACE_INVALID&&calls==before);
 assert(sty_space_transfer(STY_SPACE_READ,91,&t).value==91&&args[0]==STY_SPACE_READ);
 before=calls;t.position=UINT64_MAX;assert(sty_space_transfer(STY_SPACE_READ,91,&t).status==STY_SPACE_INVALID&&calls==before);
 t.position=1;t.bytes=t.address=0;assert(sty_space_transfer(STY_SPACE_SUBMIT,91,&t).value==91);
 before=calls;assert(sty_space_transfer(STY_SPACE_READ,91,&t).status==STY_SPACE_INVALID&&sty_space_reply(0,true).status==STY_SPACE_INVALID&&calls==before);
 assert(sty_space_reply(91,false).value==91&&args[0]==STY_SPACE_REPLY&&args[1]==91&&!args[2]&&!args[3]);
 assert(sty_space_reply(91,true).value==91&&args[2]==1);
 puts("SPACE133 SDK wire: query, submit, read, reply, empty and malformed spans PASS");
 puts("CAPSULE133 SDK wire: exact 72/40-byte descriptors, read/write/collect/cancel, overflow/shape refusal before trap, no client authority PASS");
}
