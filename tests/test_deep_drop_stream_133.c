#include <styleos/deep_drop_ipc.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct pr_table p;
static struct ws_service w;
static struct usr_runtime u;
static struct nwc_service n;
static struct dd_ipc ipc;
static unsigned checks;
static unsigned allocations,releases;
static bool refuse;
static void *allocate(void *ctx,size_t n){(void)ctx;if(refuse)return 0;void *p=malloc(n);if(p)allocations++;return p;}
static void release(void *ctx,void *p,size_t n){(void)ctx;memset(p,0,n);free(p);releases++;}
#define C(x) do{assert(x);++checks;}while(0)
static struct dd_endpoint app(uint32_t sid,uint64_t gen){
 struct dd_endpoint e={.generation=gen,.root=gen*4096};
 struct pr_admission a={PR_NATIVE_USER,0,gen,e.root,0,"Stream test"};
 C(pr_admit(&p,&a,&e.pid)==PR_OK);C(usr_bind(&u,sid,e.pid,gen)==USR_OK);
 C(ws_open_app(&w,&p,e.pid,"App",(struct ws_bounds){0,0,80,60},&e.window)==WS_OK);
 C(nwc_claim(&n,e.pid,gen,e.root,e.window)==NWC_OK);return e;
}
static uint64_t event(struct dd_endpoint e,unsigned code){
 struct nwc_event ev;C(nwc_receive(&n,e.pid,e.generation,e.root,e.window,&ev)==NWC_OK);
 C(ev.kind==DD_EVENT_KIND&&ev.code==code&&ev.size==8);
 uint64_t id=0;for(unsigned i=0;i<8;i++)id|=(uint64_t)ev.bytes[i]<<(i*8);C(id);return id;
}
static uint64_t begin(struct dd_endpoint a,struct dd_endpoint b,uint64_t total,uint64_t now){
 uint64_t id=0;C(dd_ipc_gesture(&ipc,a.window,b.window,now,100)==DD_OK);
 uint64_t g=event(a,DD_REQUEST_TEXT);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_BEGIN,g,0,total,now,&id)==DD_OK&&id);
 C(event(b,DD_STREAM_OFFER)==id);return id;
}
int main(void){
 pr_init(&p);ws_init(&w);C(usr_init(&u,&p,&w)==USR_OK);C(nwc_start(&n,&p,&u,&w)==NWC_OK);
 C(dd_init(&ipc.broker,&n)==DD_OK);uint32_t sid,other;
 C(usr_create(&u,1,&sid)==USR_OK&&usr_create(&u,2,&other)==USR_OK&&usr_select(&u,sid)==USR_OK);
 struct dd_endpoint a=app(sid,7),b=app(sid,8),bad=app(sid,9);
 uint8_t in[DD_TEXT_MAX],out[DD_TEXT_MAX+1];uint64_t v=0;
 const uint64_t total=1024*1024+17;uint64_t id=begin(a,b,total,1);
 C(dd_ipc_call(&ipc,bad,DD_CALL_STREAM_INFO,id,0,0,1,&v)==DD_DENIED&&!v);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_INFO,id,0,0,1,&v)==DD_DENIED&&!v);
 C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_INFO,id,0,0,1,&v)==DD_OK&&v==total);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,1,1,&v)==DD_BUSY);
 C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,id,0,0,1,&v)==DD_OK);
 C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,id,out,sizeof in,1,&v)==DD_BUSY);
 C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,id,0,0,1,&v)==DD_STALE);
 for(uint64_t at=0;at<total;){
  size_t len=total-at>sizeof in?sizeof in:(size_t)(total-at);
  for(size_t i=0;i<len;i++)in[i]=(uint8_t)((at+i)*37u);
  memset(out,0xaa,sizeof out);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_WRITE,id,in,len,2,&v)==DD_DENIED);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,len,2,&v)==DD_OK);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,len,2,&v)==DD_BUSY);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_CHUNK,id,out,sizeof in,2,&v)==DD_DENIED);
  C(dd_ipc_call(&ipc,b,DD_CALL_READ,id,out,sizeof in,2,&v)==DD_INVALID);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,id,out,len-1,2,&v)==DD_CAPACITY&&!v);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,id,out,sizeof in,2,&v)==DD_OK&&v==len);
  C(!memcmp(in,out,len)&&out[len]==0xaa);at+=len;
  for(size_t i=0;i<sizeof in;i++)assert(!ipc.broker.active.text[i]);
 }
 C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,id,0,0,3,&v)==DD_OK);
 C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,id,0,0,3,&v)==DD_STALE);
 id=begin(a,b,UINT64_C(1)<<40,4);C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_INFO,id,0,0,4,&v)==DD_OK&&v==(UINT64_C(1)<<40));
 C(dd_ipc_call(&ipc,b,DD_CALL_CANCEL,id,0,0,4,&v)==DD_OK);
 id=begin(a,b,2,5);C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,id,0,0,5,&v)==DD_OK);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,3,5,&v)==DD_INVALID);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,2,5,&v)==DD_OK);
 C(usr_select(&u,other)==USR_OK&&dd_ipc_reconcile(&ipc,6));
 struct dd_transfer empty={0};C(!memcmp(&ipc.broker.active,&empty,sizeof empty));
 C(usr_select(&u,sid)==USR_OK);id=begin(a,b,10,7);
 C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,id,0,0,7,&v)==DD_OK);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,10,7,&v)==DD_OK);
 C(dd_ipc_reconcile(&ipc,107)&&!memcmp(&ipc.broker.active,&empty,sizeof empty));
 /* Independent type and progress authority; receiver progress renews the idle lease. */
 uint64_t now=108;
 for(unsigned type=DD_TYPE_BYTES;type<=DD_TYPE_IMAGE;type++){
  C(dd_ipc_gesture(&ipc,a.window,b.window,now,10)==DD_OK);
  uint64_t g=event(a,DD_REQUEST_TEXT);
  unsigned op=type==DD_TYPE_BYTES?DD_CALL_STREAM_BEGIN:DD_CALL_STREAM_BEGIN_TEXT+type-1;
  C(dd_ipc_call(&ipc,a,op,g,0,3,now,&id)==DD_OK);C(event(b,DD_STREAM_OFFER)==id);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_TYPE,id,0,0,now,&v)==DD_OK&&v==type);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_TYPE,id,0,0,now,&v)==DD_DENIED&&!v);
  C(dd_ipc_call(&ipc,bad,DD_CALL_STREAM_PROGRESS,id,0,0,now,&v)==DD_DENIED&&!v);
  C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,id,0,0,now+8,&v)==DD_OK);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,2,now+16,&v)==DD_OK);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,id,out,sizeof out-1,now+17,&v)==DD_OK&&v==2);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_PROGRESS,id,0,0,now+18,&v)==DD_OK&&v==2);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_PROGRESS,id,0,0,now+24,&v)==DD_OK&&v==2);
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in+2,1,now+25,&v)==DD_OK);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,id,out,1,now+26,&v)==DD_OK&&v==1);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_PROGRESS,id,0,0,now+27,&v)==DD_OK&&v==3);
  C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,id,0,0,now+35,&v)==DD_OK);
  now+=40;
 }
 id=begin(a,b,3,now);C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,id,0,0,now,&v)==DD_OK);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,id,in,3,now+99,&v)==DD_OK);
 C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_PROGRESS,id,0,0,now+99,&v)==DD_OK&&!v);
 C(dd_ipc_reconcile(&ipc,now+100)&&!memcmp(&ipc.broker.active,&empty,sizeof empty));
 /* A configured broker has no fixed transfer count. Legacy tests above
  * still exercise the inline fallback; this is a fresh service. */
 memset(&ipc,0,sizeof ipc);C(dd_init(&ipc.broker,&n)==DD_OK);
 C(dd_configure(&ipc.broker,(struct kr132_allocator){0,allocate,release,0}));
 uint64_t ids[65]; now+=200;
 refuse=true;C(dd_ipc_gesture(&ipc,a.window,b.window,now,100)==DD_OK);
 uint64_t g=event(a,DD_REQUEST_TEXT);
 C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_BEGIN,g,0,2,now,&v)==DD_CAPACITY&&!v);
 C(!dd_pending(&ipc.broker)&&!ipc.broker.transfers.data);
 refuse=false;C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_BEGIN,g,0,2,now,&ids[0])==DD_OK);
 C(event(b,DD_STREAM_OFFER)==ids[0]);
 for(unsigned i=1;i<65;i++)ids[i]=begin(a,b,2,now);
 C(ipc.broker.transfers.capacity>=65&&dd_pending(&ipc.broker));
 for(unsigned i=0;i<65;i++){
  C(dd_ipc_call(&ipc,b,DD_CALL_ACCEPT,ids[i],0,0,now,&v)==DD_OK);
  uint8_t bytes[2]={(uint8_t)i,(uint8_t)(i^0xaa)};
  C(dd_ipc_call(&ipc,a,DD_CALL_STREAM_WRITE,ids[i],bytes,2,now,&v)==DD_OK);
 }
 for(unsigned i=65;i-->0;){
  C(dd_ipc_call(&ipc,bad,DD_CALL_STREAM_CHUNK,ids[i],out,2,now,&v)==DD_DENIED&&!v);
  C(dd_ipc_call(&ipc,b,DD_CALL_STREAM_CHUNK,ids[i],out,2,now,&v)==DD_OK&&v==2&&out[0]==i&&out[1]==(i^0xaa));
  C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,ids[i],0,0,now,&v)==DD_OK);
  C(dd_ipc_call(&ipc,b,DD_CALL_FINISH,ids[i],0,0,now,&v)==DD_STALE);
 }
 C(!dd_pending(&ipc.broker)&&!ipc.broker.transfers.data&&allocations==releases);
 ids[0]=begin(a,b,2,now+1);ids[1]=begin(a,b,2,now+50);
 C(dd_ipc_reconcile(&ipc,now+101)&&!dd_lookup(&ipc.broker,ids[0])&&dd_lookup(&ipc.broker,ids[1]));
 C(usr_select(&u,other)==USR_OK&&dd_ipc_reconcile(&ipc,now+102));
 C(!dd_pending(&ipc.broker)&&!ipc.broker.transfers.data&&allocations==releases);
 printf("Deep Drop stream 133 HOST: %u checks PASS; 1 MiB+17 transferred, 1 TiB declared only\n",checks);return 0;
}
