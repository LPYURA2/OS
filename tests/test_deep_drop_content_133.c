#include <styleos/deep_drop_content_v1.h>
#include <styleos/deep_drop_memory_v1.h>
#include <styleos/deep_drop_ipc.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct pr_table p;
static struct ws_service w;
static struct usr_runtime u;
static struct nwc_service n;
static struct dd_ipc ipc;
static struct dd_endpoint caller,a,b;
static unsigned checks;
static uint64_t now=1;
#define C(x) do{assert(x);++checks;}while(0)
struct sty_reply sty_call(uint64_t op,uint64_t id,uint64_t addr,uint64_t len){
 uint64_t v=0;enum dd_status rc=dd_ipc_call(&ipc,caller,(unsigned)op,id,(uint8_t *)(uintptr_t)addr,(size_t)len,now,&v);
 return (struct sty_reply){rc,v};
}
static struct dd_endpoint app(uint32_t sid,uint64_t gen){
 struct dd_endpoint e={.generation=gen,.root=gen*4096};
 struct pr_admission ad={PR_NATIVE_USER,0,gen,e.root,0,"Content client"};
 C(pr_admit(&p,&ad,&e.pid)==PR_OK);C(usr_bind(&u,sid,e.pid,gen)==USR_OK);
 C(ws_open_app(&w,&p,e.pid,"Client",(struct ws_bounds){0,0,80,60},&e.window)==WS_OK);
 C(nwc_claim(&n,e.pid,gen,e.root,e.window)==NWC_OK);return e;
}
static uint64_t event(struct dd_endpoint e,unsigned code){
 struct nwc_event ev;C(nwc_receive(&n,e.pid,e.generation,e.root,e.window,&ev)==NWC_OK);
 C(ev.kind==DD_EVENT_KIND&&ev.code==code&&ev.size==8);
 uint64_t id=0;for(unsigned i=0;i<8;i++)id|=(uint64_t)ev.bytes[i]<<(8*i);C(id);return id;
}
struct sink {uint8_t staged[5000],visible[5000];size_t used,committed;unsigned retries,aborts;bool reject,invalid,fail_commit,confirmed;enum sty_drop_type type;};
static bool prep(void *ctx,enum sty_drop_type type,uint64_t total){struct sink *s=ctx;s->type=type;return !s->reject&&total<=sizeof s->staged;}
static enum sty_dc_stage stage(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct sink *s=ctx;C(at==s->used&&n<=sizeof s->staged-s->used&&!s->committed);if(s->retries){s->retries--;return STY_DC_RETRY;}memcpy(s->staged+s->used,p,n);s->used+=n;return STY_DC_STAGED;}
static bool valid(void *ctx){struct sink *s=ctx;C(!s->committed);return !s->invalid;}
static bool commit(void *ctx){struct sink *s=ctx;C(dd_pending(&ipc.broker)==s->confirmed&&!s->committed);if(s->fail_commit)return false;memcpy(s->visible,s->staged,s->used);s->committed=s->used;return true;}
static void abort_sink(void *ctx){struct sink *s=ctx;memset(s->staged,0,sizeof s->staged);s->used=0;s->aborts++;}
static struct sty_dc_sink sink_ops(struct sink *s){return (struct sty_dc_sink){s,prep,stage,valid,commit,abort_sink};}
static uint64_t gesture(bool minimized){
 ++now;
 if(minimized){struct nwc_task tasks[NWC_PORTS];size_t count=nwc_task_snapshot(&n,tasks,NWC_PORTS);bool found=false;
  for(size_t i=0;i<count;i++)if(tasks[i].window_id==b.window){C(nwc_task_set_minimized(&n,&tasks[i],true)==NWC_OK);tasks[i].minimized=true;C(dd_ipc_task_gesture(&ipc,a.window,&tasks[i],now,100)==DD_OK);found=true;break;}
  C(found&&!ws_find(&w,b.window)->minimized);
 }else C(dd_ipc_gesture(&ipc,a.window,b.window,now,100)==DD_OK);
 caller=a;return event(a,DD_REQUEST_TEXT);
}
static void clean(struct sty_drop_content_receiver *r){C(r->phase==STY_DC_DONE&&!r->id&&!r->pending&&!dd_pending(&ipc.broker));for(size_t i=0;i<sizeof r->chunk;i++)assert(!r->chunk[i]);}
static void run(const uint8_t *data,size_t len,enum sty_drop_type type,bool minimized,bool legacy,struct sink *s,enum sty_dc_status expected){
 struct sty_drop_memory_sender send={0};struct sty_drop_content_receiver recv={0};uint64_t g=gesture(minimized);
 if(legacy)C(sty_drop_offer(g,data,len).status==0);else C(sty_drop_memory_begin(&send,g,len,type));
 caller=b;unsigned code=legacy?STY_DROP_TEXT_OFFER:STY_DROP_STREAM_OFFER;uint64_t id=event(b,code);
 bool started=sty_drop_content_receive(&recv,code,id,sink_ops(s));C(started==!s->reject);
 for(unsigned i=0;started&&i<1000&&recv.phase!=STY_DC_DONE;i++){
  if(send.id){caller=a;(void)sty_drop_memory_step(&send,data,len);}
  caller=b;(void)sty_drop_content_step(&recv);
 }
 clean(&recv);C(recv.outcome==expected&&s->type==type);
 if(expected==STY_DC_OK)C(s->committed==len&&!memcmp(s->visible,data,len)&&!s->aborts);
 else C(!s->committed&&s->aborts==1);
}
static void receipt_case(bool fail,bool legacy_receiver,bool expire){
 struct sink s={.fail_commit=fail,.confirmed=!legacy_receiver};
 struct sty_drop_memory_sender send={0};struct sty_drop_content_receiver recv={0};
 const uint8_t bytes[]={1,2,3};uint64_t g=gesture(true);
 C(sty_drop_memory_begin(&send,g,sizeof bytes,STY_DROP_BYTES));C(sty_drop_memory_confirm(&send));
 uint64_t id=send.id;caller=b;C(event(b,STY_DROP_STREAM_OFFER)==id);
 C(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,id,sink_ops(&s)));
 if(!legacy_receiver)C(sty_drop_content_confirm(&recv));
 caller=a;C(sty_drop_prepare_commit(id).status==DD_STALE);C(sty_drop_receipt(id).status==DD_BUSY);
 caller=b;C(sty_drop_report_commit(id,true).status==DD_STALE);C(sty_drop_receipt(id).status==DD_DENIED);
 C(!sty_drop_content_step(&recv));caller=a;C(!sty_drop_memory_step(&send,bytes,sizeof bytes)&&send.queued==sizeof bytes);
 C(!sty_drop_memory_step(&send,0,0)&&send.id==id);
 caller=b;C(!sty_drop_content_step(&recv));C(!sty_drop_content_step(&recv));C(!sty_drop_content_step(&recv));
 caller=a;C(sty_drop_prepare_commit(id).status==DD_DENIED);caller=b;
 C(sty_drop_content_step(&recv));C(recv.outcome==(fail?STY_DC_REJECTED:STY_DC_OK));
 C(recv.receipt_sent==!legacy_receiver);C(s.committed==(fail?0:sizeof bytes));
 if(!legacy_receiver){C(sty_drop_report_commit(id,true).status==DD_STALE);C(sty_drop_receipt(id).status==DD_DENIED);
  caller=a;C(!sty_drop_memory_cancel(&send)&&send.id==id);
 }
 caller=a;
 if(expire)now+=100;
 C(sty_drop_memory_step(&send,0,0)&&!send.id);
 C(send.outcome==(expire||legacy_receiver?STY_DD_UNCONFIRMED:fail?STY_DD_RECEIVER_REJECTED:STY_DD_OK));
 C(sty_drop_receipt(id).status==DD_STALE&&!dd_pending(&ipc.broker));
}
int main(void){
 pr_init(&p);ws_init(&w);C(usr_init(&u,&p,&w)==USR_OK);C(nwc_start(&n,&p,&u,&w)==NWC_OK);C(dd_init(&ipc.broker,&n)==DD_OK);
 uint32_t sid,other;C(usr_create(&u,1,&sid)==USR_OK&&usr_create(&u,2,&other)==USR_OK&&usr_select(&u,sid)==USR_OK);a=app(sid,7);b=app(sid,8);
 static uint8_t text[4097],binary[4097];memset(text,'A',sizeof text);text[1023]=0xf0;text[1024]=0x9f;text[1025]=0x98;text[1026]=0x80;
 for(size_t i=0;i<sizeof binary;i++)binary[i]=(uint8_t)(i*19);
 struct sink s={.retries=2};run(text,sizeof text,STY_DROP_UTF8,false,false,&s,STY_DC_OK);
 s=(struct sink){.retries=1};run(text,sizeof text,STY_DROP_UTF8,true,false,&s,STY_DC_OK);
 s=(struct sink){0};run(text,100,STY_DROP_UTF8,true,true,&s,STY_DC_OK);
 s=(struct sink){0};run(binary,sizeof binary,STY_DROP_IMAGE,true,false,&s,STY_DC_OK);
 s=(struct sink){0};run(binary,sizeof binary,STY_DROP_FILE,false,false,&s,STY_DC_OK);
 s=(struct sink){0};run(binary,sizeof binary,STY_DROP_BYTES,false,false,&s,STY_DC_OK);
 text[1024]='x';s=(struct sink){0};run(text,sizeof text,STY_DROP_UTF8,false,false,&s,STY_DC_REJECTED);
 const uint8_t bad[]={0xe2,0x82};s=(struct sink){0};run(bad,sizeof bad,STY_DROP_UTF8,false,false,&s,STY_DC_REJECTED);
 s=(struct sink){.reject=true};run(binary,10,STY_DROP_IMAGE,false,false,&s,STY_DC_REJECTED);
 s=(struct sink){.invalid=true};run(binary,10,STY_DROP_IMAGE,false,false,&s,STY_DC_REJECTED);
 s=(struct sink){.fail_commit=true};run(binary,10,STY_DROP_IMAGE,false,false,&s,STY_DC_REJECTED);
 receipt_case(false,false,false);receipt_case(true,false,false);receipt_case(false,true,false);receipt_case(false,false,true);
 struct sty_drop_content_receiver recv={0};struct sty_drop_memory_sender send={0};s=(struct sink){0};uint64_t g=gesture(false);
 C(sty_drop_memory_begin(&send,g,sizeof binary,STY_DROP_BYTES));caller=b;uint64_t id=event(b,STY_DROP_STREAM_OFFER);
 C(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,id,sink_ops(&s)));C(!sty_drop_content_step(&recv));caller=a;C(!sty_drop_memory_step(&send,binary,sizeof binary));caller=b;C(!sty_drop_content_step(&recv));C(!sty_drop_content_step(&recv));C(s.used==1024);
 C(sty_drop_content_cancel(&recv));clean(&recv);C(recv.outcome==STY_DC_CANCELLED&&!s.committed&&s.aborts==1);
 recv=(struct sty_drop_content_receiver){0};send=(struct sty_drop_memory_sender){0};s=(struct sink){0};g=gesture(false);C(sty_drop_memory_begin(&send,g,sizeof binary,STY_DROP_BYTES));caller=b;id=event(b,STY_DROP_STREAM_OFFER);C(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,id,sink_ops(&s)));C(!sty_drop_content_step(&recv));C(usr_select(&u,other)==USR_OK);C(sty_drop_content_step(&recv));clean(&recv);C(recv.outcome==STY_DC_TRANSPORT&&s.aborts==1&&!s.committed);
 printf("Deep Drop content SDK + real host IPC: %u checks PASS; normal/minimized text, typed bytes, abort, UTF-8 boundaries, session revocation\n",checks);return 0;
}
