#include <styleos/deep_drop_file_v1.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define C(x) do{assert(x);++checks;}while(0)
static struct {uint64_t total,read,fed;unsigned type,feed_busy,finish_busy,open_busy,open_error,read_error,drop_error,result_error,commit_result;
 bool accepted,drop_finished,drop_cancelled,opened,submitted,cancelled,reported,receipt,receipt_ok; } m;
static uint8_t bytes[10000],disk[10000];
static struct sty_reply reply(uint64_t status,uint64_t value){return (struct sty_reply){status,value};}
static void reset(size_t n){memset(&m,0,sizeof m);m.total=n;m.type=STY_DROP_FILE;m.feed_busy=2;m.finish_busy=2;m.open_busy=1;memset(disk,0,sizeof disk);for(size_t i=0;i<sizeof bytes;i++)bytes[i]=(uint8_t)(i*13+i/7);}
struct sty_reply sty_call(uint64_t op,uint64_t arg,uint64_t addr,uint64_t len){
 uint8_t *p=(uint8_t *)(uintptr_t)addr;
 switch(op){
 case STY_DROP_STREAM_TYPE:C(arg==10);return reply(0,m.type);
 case STY_DROP_STREAM_INFO:C(arg==10);return reply(0,m.total);
 case STY_STREAM_WOPEN:C(arg==20&&len==m.total&&!m.opened);if(m.open_busy){--m.open_busy;return reply(STY_F_BUSY,0);}if(m.open_error)return reply(m.open_error,0);m.opened=true;return reply(0,30);
 case STY_DROP_ACCEPT:C(arg==10&&(m.opened||!m.total)&&!m.accepted);m.accepted=true;return reply(0,0);
 case STY_DROP_STREAM_CHUNK:{C(arg==10&&m.accepted&&!m.drop_cancelled&&len==1024);if(m.read_error)return reply(m.read_error,0);if(!m.total)return reply(0,0);
  size_t n=m.total-m.read>777?777:(size_t)(m.total-m.read);C(n);memcpy(p,bytes+m.read,n);m.read+=n;return reply(0,n);}
 case STY_STREAM_WFEED:{C(arg==30&&m.opened&&!m.submitted&&!m.cancelled);if(m.feed_busy){--m.feed_busy;return reply(STY_F_BUSY,0);}
  uint64_t off=(uint64_t)sty_le32(p)|((uint64_t)sty_le32(p+4)<<32);size_t n=len-8;C(off==m.fed&&n==(m.total-m.fed>4096?4096:m.total-m.fed));
  C(!memcmp(p+8,bytes+off,n));memcpy(disk+off,p+8,n);m.fed+=n;return reply(0,0);}
 case STY_DROP_COMMIT_PREPARE:case STY_DROP_FINISH:C(arg==10&&m.read==m.total&&m.fed==m.total);if(m.drop_error)return reply(m.drop_error,0);m.drop_finished=true;return reply(0,0);
 case STY_STREAM_WFINISH:C(arg==30&&m.drop_finished&&!m.cancelled);if(m.finish_busy){--m.finish_busy;return reply(STY_F_BUSY,0);}m.submitted=true;return reply(0,0);
 case STY_STREAM_WRESULT:C(arg==30&&m.opened&&!m.reported);if(m.result_error)return reply(m.result_error,0);if(!m.submitted&&!m.cancelled)return reply(STY_F_BUSY,0);m.reported=true;return reply(0,m.cancelled?STY_F_CANCELLED:m.commit_result);
 case STY_DROP_COMMIT_OK:case STY_DROP_COMMIT_FAIL:C(arg==10&&m.drop_finished&&m.reported&&!m.receipt);m.receipt=true;m.receipt_ok=op==STY_DROP_COMMIT_OK;return reply(0,0);
 case STY_DROP_CANCEL:C(arg==10);m.drop_cancelled=true;return reply(0,0);
 case STY_STREAM_WCANCEL:C(arg==30&&!m.submitted);m.cancelled=true;return reply(0,0);
 default:assert(0);return reply(1,0);
 }
}
static void finish(struct sty_drop_file_receiver *r){for(unsigned i=0;i<200;i++)if(sty_drop_file_step(r))return;assert(0);}
static void clean(struct sty_drop_file_receiver *r){C(r->state==STY_DF_DONE&&!r->writer&&!r->drop&&!r->grant&&!r->buffered);for(size_t i=0;i<sizeof r->packet;i++)assert(!r->packet[i]);for(size_t i=0;i<sizeof r->chunk;i++)assert(!r->chunk[i]);}
int main(void){
 const size_t sizes[]={0,1,777,1024,4095,4096,4097,8192,9001};
 for(size_t i=0;i<sizeof sizes/sizeof sizes[0];i++){
  struct sty_drop_file_receiver r={0};reset(sizes[i]);C(sty_drop_file_receive(&r,10,20));C(!sty_drop_file_receive(&r,10,20));finish(&r);clean(&r);C(r.outcome==STY_F_OK&&r.committed&&m.reported&&m.drop_finished&&m.fed==sizes[i]&&!memcmp(bytes,disk,sizes[i]));
 }
 struct sty_drop_file_receiver r={0};reset(5000);m.type=STY_DROP_IMAGE;C(!sty_drop_file_receive(&r,10,20)&&r.state==STY_DF_IDLE&&!m.opened);
 m.type=STY_DROP_FILE;m.total=0;C(sty_drop_file_receive(&r,10,20)&&!m.opened);C(sty_drop_file_confirm(&r));finish(&r);clean(&r);C(r.outcome==STY_F_OK&&r.receipt_sent&&m.receipt&&m.receipt_ok);
 r=(struct sty_drop_file_receiver){0};reset(5000);C(sty_drop_file_receive(&r,10,20)&&sty_drop_file_confirm(&r));m.commit_result=STY_F_IO;finish(&r);clean(&r);C(r.outcome==STY_F_IO&&m.receipt&&!m.receipt_ok);
 r=(struct sty_drop_file_receiver){0};reset(5000);C(sty_drop_file_receive(&r,10,20)&&sty_drop_file_confirm(&r));m.commit_result=STY_F_UNCERTAIN;finish(&r);clean(&r);C(r.outcome==STY_F_UNCERTAIN&&!m.receipt);
 r=(struct sty_drop_file_receiver){0};
 reset(5000);m.open_error=STY_F_DENIED;C(sty_drop_file_receive(&r,10,20));finish(&r);clean(&r);C(r.outcome==STY_F_DENIED&&m.drop_cancelled&&!m.accepted);
 r=(struct sty_drop_file_receiver){0};reset(5000);C(sty_drop_file_receive(&r,10,20));while(r.received<777)C(!sty_drop_file_step(&r));C(sty_drop_file_cancel(&r));finish(&r);clean(&r);C(r.outcome==STY_F_CANCELLED&&m.cancelled&&m.drop_cancelled&&!m.submitted);
 r=(struct sty_drop_file_receiver){0};reset(5000);m.read_error=STY_DD_STALE;C(sty_drop_file_receive(&r,10,20));finish(&r);clean(&r);C(r.outcome==STY_F_CANCELLED&&m.cancelled&&!m.submitted);
 r=(struct sty_drop_file_receiver){0};reset(5000);m.drop_error=STY_DD_STALE;C(sty_drop_file_receive(&r,10,20));finish(&r);clean(&r);C(m.fed==5000&&r.outcome==STY_F_CANCELLED&&m.cancelled&&!m.submitted);
 r=(struct sty_drop_file_receiver){0};reset(5000);m.commit_result=STY_F_UNCERTAIN;C(sty_drop_file_receive(&r,10,20));while(!r.committed)C(!sty_drop_file_step(&r));C(!sty_drop_file_cancel(&r));finish(&r);clean(&r);C(r.outcome==STY_F_UNCERTAIN&&m.submitted);
 r=(struct sty_drop_file_receiver){0};reset(5000);m.result_error=STY_F_DENIED;C(sty_drop_file_receive(&r,10,20));finish(&r);clean(&r);C(r.outcome==STY_F_UNCERTAIN&&!m.submitted&&m.drop_cancelled);
 printf("Deep Drop file receiver SDK: %u checks PASS (mock syscall transport, not guest or disk acceptance)\n",checks);return 0;
}
