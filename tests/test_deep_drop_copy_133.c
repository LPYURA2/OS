#include <styleos/native_file_85.h>
#include <styleos/explorer_scope_111.h>
#include <styleos/deep_drop_file_source_133.h>
#include <styleos/deep_drop_ipc.h>
#include <styleos/deep_drop_file_sender_v1.h>
#include <styleos/deep_drop_content_v1.h>
#include <styleos/deep_drop_file_v1.h>
#include <styleos/deep_drop_direct_copy_133.h>
#include <styleos/deep_drop_destination_133.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=2+16*8,I=2+16*8,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512];
static struct bs_service b;static struct pp64_layout l;
static struct pp64_stream_workspace w;
static struct dc64_node nodes[128];
static struct sfs64_run current[128],previous[128];
static struct pp64_pair pair;
static unsigned writes,fail,reads;
static bool rd(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N)return false;++reads;memcpy(p,disk[n],512);return true;}
static bool wr(void *c,uint64_t n,const uint8_t *p){(void)c;assert(n<N);if(++writes==fail)return false;memcpy(disk[n],p,512);return true;}
static bool fl(void *c){(void)c;memcpy(durable,disk,sizeof disk);return true;}
static void attach(void){
 memset(&b,0,sizeof b);uint64_t g;
 struct bs_backend be={0,1,N,true,false,rd,wr,fl};assert(bs_attach(&b,&be,&g)==BS_OK);
 l=(struct pp64_layout){.owner=7,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&b,g,7,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&b,g,7,2,D,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D,I,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D+I,F,3,&l.data)==BS_OK);
}
static void reopen(void){
 memcpy(disk,durable,sizeof disk);writes=fail=0;attach();
 assert(pp64_mount(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
}
static struct sd64_key key(char name){struct sd64_key k={.parent=1,.length=1};k.name[0]=(uint8_t)name;return k;}
struct pattern{uint8_t seed;uint64_t cancel,seen;};
static uint8_t byte(uint8_t seed,uint64_t i){return (uint8_t)(seed+i*17u);}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct pattern *s=ctx;if(at>=s->cancel)return false;
 for(size_t i=0;i<n;i++)p[i]=byte(s->seed,at+i);
 return true;
}
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct pattern *s=ctx;assert(at==s->seen);
 for(size_t i=0;i<n;i++)if(p[i]!=byte(s->seed,at+i))return false;
 s->seen+=n;return true;
}
static enum pp64_status put(char name,uint64_t id,uint64_t rev,uint64_t bytes,struct pattern *s){
 struct sd64_key k=key(name);
 return pp64_put(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,&k,id,rev,bytes,source,s,&pair);
}
static void check(char name,uint64_t id,uint64_t rev,uint64_t bytes,uint8_t seed){
 struct sd64_key k=key(name);struct pattern s={seed,UINT64_MAX,0};
 assert(pp64_get(&b,&l,&w,nodes,128,current,128,pair.sequence,&k,id,rev,sink,&s)==PP64_OK&&s.seen==bytes);
}

static struct po64_service fs;
static struct nf85_service broker;
static struct pr_table processes;
static struct ws_service windows;
static struct usr_runtime users;
static struct nf133_copy job;
static struct nf85_owner app(uint32_t sid,uint64_t gen){
 struct nf85_owner e={.session=sid,.handle=gen,.root=gen*4096};
 struct pr_admission a={PR_NATIVE_USER,0,gen,e.root,4096,"copy app"};
 assert(pr_admit(&processes,&a,&e.pid)==PR_OK);
 assert(usr_bind(&users,sid,e.pid,gen)==USR_OK);return e;
}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static uint64_t grant(struct nf85_owner e,char name,uint64_t id,uint64_t rev,unsigned rights){
 struct sd64_key k=key(name);uint64_t t=0;
 assert(nf85_grant_access(&broker,e.pid,e.handle,e.root,&k,id,rev,rights,&t)==PO64_OK);return t;
}
static void stage(void){bool done=false;for(unsigned i=0;i<100&&!done;i++)assert(nf133_copy_step(&job,&done)==PO64_OK);assert(done&&job.staged);}
static void cold(void){assert(!fs.busy&&!job.files);assert(po64_unmount(&fs)==PO64_OK);reopen();}
static struct nf89_queue queue;
static struct nf102_service streams;
static struct nwc_service channel;
static struct dd_ipc ipc;
static struct dd_endpoint src,dst,caller;
static uint64_t now=1;
static struct dd133_file_source replace_worker;
static struct dd133_destination destination;
static struct dd133_picker picker;
struct sty_reply sty_call(uint64_t op,uint64_t id,uint64_t addr,uint64_t size){
 uint64_t v=0;uint8_t *p=(uint8_t *)(uintptr_t)addr;
 unsigned rc=op==STY_DROP_CREATE?(unsigned)(destination.offer?dd133_destination_request(&destination,&ipc,caller,id,now):dd133_picker_request(&picker,&destination,&ipc,caller,id,now)):op==STY_DROP_REPLACE?(unsigned)dd133_file_replace_request(&replace_worker,&ipc,caller,id,size,now):op>=STY_STREAM_ROPEN&&op<=STY_STREAM_WRESULT?
  (unsigned)nf102_call(&streams,caller.pid,caller.generation,caller.root,op,id,p,size,&v):
  (unsigned)dd_ipc_call(&ipc,caller,(unsigned)op,id,p,size,now,&v);
 return (struct sty_reply){rc,v};
}
static struct dd_endpoint open_window(struct nf85_owner o){
 struct dd_endpoint e={.pid=o.pid,.generation=o.handle,.root=o.root};
 assert(ws_open_app(&windows,&processes,e.pid,"File client",(struct ws_bounds){0,0,80,60},&e.window)==WS_OK);
 assert(nwc_claim(&channel,e.pid,e.generation,e.root,e.window)==NWC_OK);return e;
}
static uint64_t event_id(struct dd_endpoint e,unsigned code){
 struct nwc_event ev;assert(nwc_receive(&channel,e.pid,e.generation,e.root,e.window,&ev)==NWC_OK);
 assert(ev.kind==DD_EVENT_KIND&&ev.code==code&&ev.size==8);
 uint64_t id=0;for(unsigned i=0;i<8;i++)id|=(uint64_t)ev.bytes[i]<<(8*i);assert(id);return id;
}
struct staged_file {uint64_t bytes;bool committed,aborted;};
static bool receive_prepare(void *p,enum sty_drop_type type,uint64_t size){(void)p;return type==STY_DROP_FILE&&size>0;}
static enum sty_dc_stage receive_stage(void *p,uint64_t offset,const uint8_t *data,size_t size){
 struct staged_file *s=p;assert(!s->committed&&offset==s->bytes);
 for(size_t i=0;i<size;i++)assert(data[i]==byte(31,offset+i));
 s->bytes+=size;return STY_DC_STAGED;
}
static bool receive_validate(void *p){return ((struct staged_file *)p)->bytes==8193;}
static bool receive_commit(void *p){struct staged_file *s=p;assert(s->bytes==8193);s->committed=true;return true;}
static void receive_abort(void *p){struct staged_file *s=p;s->bytes=0;s->aborted=true;}
static void send_case(uint64_t token,uint64_t length,bool success,bool cancel){
 struct sty_drop_file_sender send={0};struct sty_drop_content_receiver recv={0};struct staged_file staged={0};
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);
 caller=src;assert(sty_drop_file_send(&send,event_id(src,DD_REQUEST_TEXT),token,length));
 caller=dst;assert(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,event_id(dst,DD_STREAM_OFFER),
  (struct sty_dc_sink){&staged,receive_prepare,receive_stage,receive_validate,receive_commit,receive_abort}));
 assert(sty_drop_content_confirm(&recv));
 for(unsigned i=0;i<1000&&(send.phase!=STY_DFS_DONE||recv.phase!=STY_DC_DONE);i++){
  ++now;caller=src;
  if(cancel&&send.queued>0&&send.phase<STY_DFS_RECEIPT)assert(sty_drop_file_send_cancel(&send));
  (void)sty_drop_file_send_step(&send);(void)nf102_pump(&streams);
  caller=dst;(void)sty_drop_content_step(&recv);
 }
 assert(send.phase==STY_DFS_DONE&&recv.phase==STY_DC_DONE&&!fs.busy&&!dd_pending(&ipc.broker));
 assert(streams.read.state==NF101_IDLE&&!send.reader&&!send.drop);
 for(size_t i=0;i<sizeof send.packet;i++)assert(!send.packet[i]);
 if(success)assert(staged.committed&&!staged.aborted&&send.file_status==STY_F_OK&&send.drop_status==STY_DD_OK&&send.queued==8193);
 else assert(!staged.committed&&staged.aborted&&send.drop_status!=STY_DD_OK&&send.queued<length);
}
static void scoped_grant_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 struct ex111_scope scope={0};
 assert(ex111_open(&scope,&fs,&users,a.pid,a.handle,a.root,1)==PO64_OK);
 struct po64_snapshot at=scope.snapshot;uint64_t token=0;
 assert(ex133_grant_read(&scope,&broker,d.pid,d.handle,d.root,at,1,0,2,1,8193,&token)==PO64_DENIED&&!token);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,2,0,2,1,8193,&token)==PO64_STALE&&!token);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,(struct po64_snapshot){at.mount,at.sequence+1},1,0,2,1,8193,&token)==PO64_STALE&&!token);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,1,2,1,8193,&token)==PO64_STALE&&!token);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,0,2,2,8193,&token)==PO64_STALE&&!token);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,0,2,1,8192,&token)==PO64_STALE&&!token);
 assert(usr_select(&users,other)==USR_OK);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,0,2,1,8193,&token)==PO64_DENIED&&!token);
 assert(usr_select(&users,a.session)==USR_OK);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,0,2,1,8193,&token)==PO64_OK&&token);
 bool found=false;for(unsigned i=0;i<nf85_grant_capacity(&broker);i++){
  const struct nf85_grant *g=nf85_grant_at(&broker,i);if(g->token==token){assert(g->rights==PO64_READ&&g->owner.pid==a.pid);found=true;}
 }assert(found);
 send_case(token,8193,true,false);
 assert(nf85_close(&broker,a.pid,a.handle,a.root,token)==PO64_OK);
 send_case(token,8193,false,false);
 ex111_close(&scope);
 assert(ex133_grant_read(&scope,&broker,a.pid,a.handle,a.root,at,1,0,2,1,8193,&token)==PO64_DENIED);
 puts("Deep Drop scoped grant PASS: exact row, snapshot, owner, rights, session, stream and revocation");
}
static void gesture_grant_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 struct ex111_scope scope={0};struct dd133_file_source job={0};
 assert(ex111_open(&scope,&fs,&users,a.pid,a.handle,a.root,1)==PO64_OK);
 struct dd133_file_request r={0,scope.snapshot.mount,scope.snapshot.sequence,scope.current,0,2,1,8193};
 r.gesture=1;assert(dd133_file_submit(&job,&ipc,&scope,&broker,a,r,now)==PO64_DENIED);
 struct nwc_task tasks[NWC_PORTS],target={0};size_t count=nwc_task_snapshot(&channel,tasks,NWC_PORTS);
 for(size_t i=0;i<count;i++)if(tasks[i].window_id==dst.window)target=tasks[i];
 assert(target.window_id==dst.window&&nwc_task_set_minimized(&channel,&target,true)==NWC_OK);target.minimized=true;
 assert(dd_ipc_task_gesture(&ipc,src.window,&target,++now,10000)==DD_OK&&!ws_find(&windows,dst.window)->minimized);
 r.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&job,&ipc,&scope,&broker,d,r,now)==PO64_DENIED);
 assert(dd133_file_submit(&job,&ipc,&scope,&broker,a,r,now)==PO64_OK);
 struct dd133_file_receipt receipt={0};
 assert(dd133_file_take(&job,&ipc,a,&receipt,now)==PO64_BUSY&&!receipt.grant);
 assert(dd133_file_pump(&job,&ipc,&scope,&broker,++now));
 assert(dd133_file_take(&job,&ipc,d,&receipt,now)==PO64_DENIED&&!receipt.grant);
 assert(dd133_file_take(&job,&ipc,a,&receipt,now)==PO64_OK&&receipt.grant&&receipt.transfer&&receipt.bytes==8193&&receipt.gesture==r.gesture);
 struct dd133_file_receipt duplicate={0};assert(dd133_file_take(&job,&ipc,a,&duplicate,now)==PO64_DENIED&&!duplicate.grant);
 struct sty_drop_file_sender send={0};struct sty_drop_content_receiver recv={0};struct staged_file staged={0};
 caller=src;assert(sty_drop_file_send_adopt(&send,receipt.transfer,receipt.grant,receipt.bytes));
 caller=dst;assert(event_id(dst,DD_STREAM_OFFER)==receipt.transfer);
 uint8_t filename[255]={0};struct sty_reply named=sty_drop_file_name(receipt.transfer,filename,sizeof filename);
 assert(named.status==DD_OK&&named.value==1&&filename[0]=='a'&&!filename[1]);
 caller=src;assert(sty_drop_file_name(receipt.transfer,filename,sizeof filename).status==DD_DENIED);caller=dst;
 assert(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,receipt.transfer,(struct sty_dc_sink){&staged,receive_prepare,receive_stage,receive_validate,receive_commit,receive_abort}));
 assert(sty_drop_content_confirm(&recv));
 for(unsigned i=0;i<1000&&(send.phase!=STY_DFS_DONE||recv.phase!=STY_DC_DONE);i++){
  ++now;caller=src;(void)sty_drop_file_send_step(&send);(void)nf102_pump(&streams);
  caller=dst;(void)sty_drop_content_step(&recv);(void)dd133_file_pump(&job,&ipc,&scope,&broker,now);
 }
 assert(send.phase==STY_DFS_DONE&&recv.phase==STY_DC_DONE&&staged.committed&&send.drop_status==STY_DD_OK&&!job.grant&&!dd_pending(&ipc.broker));
 send_case(receipt.grant,8193,false,false);
 /* Pending cancellation, invalidated source row, and session revocation. */
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);r.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&job,&ipc,&scope,&broker,a,r,now)==PO64_OK);
 assert(dd133_file_cancel(&job,&ipc,d,r.gesture,now)==PO64_DENIED);
 assert(dd133_file_cancel(&job,&ipc,a,r.gesture,now)==PO64_OK&&!job.pending&&!job.grant&&!ipc.gesture.id);
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);r.gesture=event_id(src,DD_REQUEST_TEXT);r.revision=2;
 assert(dd133_file_submit(&job,&ipc,&scope,&broker,a,r,now)==PO64_OK&&dd133_file_pump(&job,&ipc,&scope,&broker,now));
 assert(dd133_file_take(&job,&ipc,a,&duplicate,now)==PO64_STALE&&!job.grant&&!ipc.gesture.id);r.revision=1;
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);r.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&job,&ipc,&scope,&broker,a,r,now)==PO64_OK&&dd133_file_pump(&job,&ipc,&scope,&broker,now));
 uint64_t revoked=job.grant;assert(revoked);(void)event_id(dst,DD_STREAM_OFFER);
 assert(usr_select(&users,other)==USR_OK&&dd133_file_pump(&job,&ipc,&scope,&broker,++now)&&!job.grant);
 assert(usr_select(&users,a.session)==USR_OK);send_case(revoked,8193,false,false);
 ex111_close(&scope);
 puts("Deep Drop scoped gesture PASS: real host source worker, exact grant, one-shot receipt, taskbar restore, 8193 bytes, automatic retire, cancel, session revoke");
}
static bool empty_prepare(void *p,enum sty_drop_type type,uint64_t size){(void)p;return type==STY_DROP_FILE&&!size;}
static enum sty_dc_stage empty_stage(void *p,uint64_t at,const uint8_t *data,size_t size){(void)p;(void)at;(void)data;(void)size;assert(0);return STY_DC_REFUSE;}
static bool empty_validate(void *p){return !((struct staged_file *)p)->bytes;}
static bool empty_commit(void *p){struct staged_file *s=p;assert(!s->bytes);s->committed=true;return true;}
static void empty_file_case(struct nf85_owner a,bool mismatch){
 struct ex111_scope scope={0};struct dd133_file_source worker={0};
 assert(ex111_open(&scope,&fs,&users,a.pid,a.handle,a.root,1)==PO64_OK);
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);
 uint64_t g=event_id(src,DD_REQUEST_TEXT);struct dd133_file_receipt r={0};
 struct sty_drop_file_sender send={0};struct sty_drop_content_receiver recv={0};struct staged_file staged={0};
 caller=src;
 if(mismatch){uint64_t token=grant(a,'a',2,1,PO64_READ);assert(sty_drop_file_send(&send,g,token,0));r.transfer=send.drop;r.grant=token;}
 else{
  struct dd133_file_request req={g,scope.snapshot.mount,scope.snapshot.sequence,scope.current,2,4,1,0};
  assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,req,now)==PO64_OK);
  assert(dd133_file_pump(&worker,&ipc,&scope,&broker,now));
  assert(dd133_file_take(&worker,&ipc,a,&r,now)==PO64_OK&&r.bytes==0&&r.grant&&r.transfer);
  assert(sty_drop_file_send_adopt(&send,r.transfer,r.grant,0));
 }
 assert(sty_drop_seal_empty(r.transfer).status==DD_BUSY); /* before acceptance */
 caller=dst;assert(event_id(dst,DD_STREAM_OFFER)==r.transfer);
 uint8_t name[255]={0};struct sty_reply q=sty_drop_file_name(r.transfer,name,sizeof name);
 assert(q.status==DD_OK&&q.value==(mismatch?0:1)&&(mismatch||name[0]=='c'));
 assert(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,r.transfer,(struct sty_dc_sink){&staged,empty_prepare,empty_stage,empty_validate,empty_commit,receive_abort}));
 assert(sty_drop_content_confirm(&recv));assert(!sty_drop_content_step(&recv));
 assert(sty_drop_seal_empty(r.transfer).status==DD_DENIED);
 assert(sty_drop_prepare_commit(r.transfer).status==DD_STALE);
 assert(!sty_drop_content_step(&recv)&&recv.phase==STY_DC_READ&&!staged.committed);
 for(unsigned i=0;i<1000&&(send.phase!=STY_DFS_DONE||recv.phase!=STY_DC_DONE);i++){
  ++now;caller=src;(void)sty_drop_file_send_step(&send);(void)nf102_pump(&streams);
  caller=dst;(void)sty_drop_content_step(&recv);(void)dd133_file_pump(&worker,&ipc,&scope,&broker,now);
 }
 assert(send.phase==STY_DFS_DONE&&recv.phase==STY_DC_DONE&&!fs.busy&&!dd_pending(&ipc.broker));
 assert(staged.committed==!mismatch&&staged.aborted==mismatch);
 assert((send.drop_status==STY_DD_OK)==!mismatch);
 if(mismatch)assert(nf85_close(&broker,a.pid,a.handle,a.root,r.grant)==PO64_OK);
 else assert(!worker.grant&&send.file_status==STY_F_OK);
 ex111_close(&scope);
}
static void empty_disk_case(struct nf85_owner a,struct nf85_owner d){
 uint64_t read=grant(a,'c',4,1,PO64_READ),write=grant(d,'d',5,1,PO64_WRITE);
 struct sty_drop_file_sender send={0};struct sty_drop_file_receiver recv={0};
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);
 caller=src;assert(sty_drop_file_send(&send,event_id(src,DD_REQUEST_TEXT),read,0));
 caller=dst;assert(sty_drop_file_receive(&recv,event_id(dst,DD_STREAM_OFFER),write));
 assert(sty_drop_file_confirm(&recv));
 for(unsigned i=0;i<1000&&(send.phase!=STY_DFS_DONE||recv.state!=STY_DF_DONE);i++){
  ++now;caller=src;(void)sty_drop_file_send_step(&send);(void)nf102_pump(&streams);
  caller=dst;(void)sty_drop_file_step(&recv);(void)nf102_pump(&streams);
 }
 assert(send.phase==STY_DFS_DONE&&recv.state==STY_DF_DONE&&send.drop_status==STY_DD_OK&&recv.outcome==STY_F_OK&&recv.receipt_sent);
 assert(!fs.busy&&!dd_pending(&ipc.broker)&&streams.read.state==NF101_IDLE&&streams.write.state==NF100_IDLE);
 cold();check('c',4,1,0,0);check('d',5,2,0,0);
 puts("Deep Drop empty file disk-to-disk PASS: source reader released before writer, durable result and authenticated receipt");
}
static void file_sender_cases(struct nf85_owner a,struct nf85_owner d,uint64_t grant_token,uint64_t wrong){
 assert(nf89_start(&queue,&broker)==PO64_OK&&nf102_start(&streams,&queue)==PO64_OK);
 src=open_window(a);dst=open_window(d);
 send_case(grant_token,8193,true,false);
 send_case(grant_token,4096,false,false);
 send_case(grant_token,8194,false,false);
 send_case(wrong,8193,false,false);
 send_case(grant_token,8193,false,true);
 puts("Deep Drop file sender PASS: real host StyleFS and IPC, 8193 bytes, length mismatch, wrong owner, cancellation, receipt");
}
/* A second independent mounted disk. The direct service uses existing
 * fenced copy cursors, not a simultaneous native read/write stream. */
static uint8_t disk2[N][512],durable2[N][512];
static struct bs_service b2;static struct pp64_layout l2;
static struct pp64_stream_workspace w2;static struct dc64_node nodes2[128];
static struct sfs64_run current2[128],previous2[128];static struct pp64_pair pair2;
static struct po64_service fs2;static struct dd133_direct_copy direct;
static bool rd2(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N)return false;memcpy(p,disk2[n],512);return true;}
static bool wr2(void *c,uint64_t n,const uint8_t *p){(void)c;if(n>=N)return false;memcpy(disk2[n],p,512);return true;}
static bool fl2(void *c){(void)c;memcpy(durable2,disk2,sizeof disk2);return true;}
static void attach2(void){
 memset(&b2,0,sizeof b2);uint64_t g;
 struct bs_backend be={0,2,N,true,false,rd2,wr2,fl2};assert(bs_attach(&b2,&be,&g)==BS_OK);
 l2=(struct pp64_layout){.owner=8,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&b2,g,8,0,2,3,&l2.receipt)==BS_OK);
 assert(bs_grant_range(&b2,g,8,2,D,3,&l2.dir)==BS_OK);
 assert(bs_grant_range(&b2,g,8,2+D,I,3,&l2.inode)==BS_OK);
 assert(bs_grant_range(&b2,g,8,2+D+I,F,3,&l2.data)==BS_OK);
}
static void open_scope(struct ex111_scope *s,struct po64_service *f,struct nf85_owner o,bool write){
 assert(ex111_open(s,f,&users,o.pid,o.handle,o.root,1)==PO64_OK);
 if(write)assert(ex119_allow_edit(s,o.pid,o.handle,o.root)==PO64_OK);
}
static struct dd133_file_request direct_request(struct ex111_scope *s){
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);
 return (struct dd133_file_request){event_id(src,DD_REQUEST_TEXT),s->snapshot.mount,s->snapshot.sequence,s->current,0,2,1,8193};
}
static void direct_stage(void){for(unsigned i=0;i<100&&!direct.staged;i++)assert(dd133_direct_step(&direct,&ipc,++now)==PO64_OK);assert(direct.staged);}
static void direct_receipt(bool ok){caller=src;struct sty_reply r=sty_drop_receipt(direct.transfer);assert(r.status==DD_OK&&r.value==ok);assert(!dd_pending(&ipc.broker));}
static void direct_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 struct ex111_scope sa={0},sb={0};mount();open_scope(&sa,&fs,a,false);open_scope(&sb,&fs,d,false);
 struct dd133_file_request req=direct_request(&sa);
 const uint8_t name='e';assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_DENIED);
 assert(ex119_allow_edit(&sb,d.pid,d.handle,d.root)==PO64_OK);
 assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,2,&name,1,now)==PO64_STALE);
 req.revision=2;assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_STALE);req.revision=1;
 const uint8_t existing='b';assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&existing,1,now)==PO64_DENIED);
 assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK&&!ipc.gesture.id&&fs.busy);
 assert(dd133_direct_commit(&direct,&ipc,now)==PO64_INVALID);
 caller=dst;assert(sty_drop_report_commit(direct.transfer,true).status==DD_DENIED);
 uint8_t x=1;caller=src;assert(sty_drop_stream_write(direct.transfer,&x,1).status==DD_DENIED);
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_OK&&!direct.staged);
 caller=src;assert(sty_drop_stream_progress(direct.transfer).value==4096);
 caller=dst;assert(sty_drop_control(STY_DROP_CANCEL,direct.transfer).status==DD_OK);
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_CANCELLED&&!direct.active&&!fs.busy);
 assert(!dd_pending(&ipc.broker));
 struct po64_row row;struct sd64_key dest=key('e');
 assert(po159_lookup(&fs,sb.snapshot,&dest,&row)==PO64_END);
 req=direct_request(&sa);assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK);
 sb.edit_allowed=false;assert(dd133_direct_step(&direct,&ipc,++now)==PO64_CANCELLED&&!direct.active);direct_receipt(false);
 assert(ex119_allow_edit(&sb,d.pid,d.handle,d.root)==PO64_OK);
 req=direct_request(&sa);assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK);
 now+=10000;assert(dd133_direct_step(&direct,&ipc,now)==PO64_CANCELLED&&!direct.active&&!dd_pending(&ipc.broker));
 assert(po159_lookup(&fs,sb.snapshot,&dest,&row)==PO64_END);
 req=direct_request(&sa);assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK);direct_stage();
 assert(usr_select(&users,other)==USR_OK);assert(dd133_direct_commit(&direct,&ipc,++now)==PO64_CANCELLED&&!direct.active);
 assert(usr_select(&users,a.session)==USR_OK&&!dd_pending(&ipc.broker));
 assert(po159_lookup(&fs,sb.snapshot,&dest,&row)==PO64_END);
 req=direct_request(&sa);assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK);direct_stage();
 assert(dd133_direct_commit(&direct,&ipc,++now)==PO64_OK&&!direct.active&&!fs.busy);direct_receipt(true);
 struct po64_snapshot at;assert(po64_snapshot(&fs,&at)==PO64_OK&&po159_lookup(&fs,at,&dest,&row)==PO64_OK&&row.bytes==8193);
 uint64_t created=row.entry.target;ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);check('e',created,1,8193,31);
 mount();attach2();assert(dc64_provision(&b2,8,l2.dir,D)==DC64_OK);assert(ir64_provision(&b2,8,l2.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 open_scope(&sa,&fs,a,false);open_scope(&sb,&fs2,d,true);
 req=direct_request(&sa);unsigned source_writes=writes;
 assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK&&fs.busy&&fs2.busy);
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_OK&&!direct.staged);
 assert(dd133_direct_cancel(&direct,&ipc,++now)==PO64_CANCELLED&&!fs.busy&&!fs2.busy);direct_receipt(false);
 assert(po159_lookup(&fs2,sb.snapshot,&dest,&row)==PO64_END);
 struct nwc_task tasks[NWC_PORTS],target={0};size_t count=nwc_task_snapshot(&channel,tasks,NWC_PORTS);
 for(size_t i=0;i<count;i++)if(tasks[i].window_id==dst.window)target=tasks[i];
 assert(target.window_id==dst.window&&nwc_task_set_minimized(&channel,&target,true)==NWC_OK);target.minimized=true;
 assert(dd_ipc_task_gesture(&ipc,src.window,&target,++now,10000)==DD_OK&&!ws_find(&windows,dst.window)->minimized);
 req.gesture=event_id(src,DD_REQUEST_TEXT);assert(dd133_direct_begin(&direct,&ipc,&sa,&sb,req,sb.snapshot,1,&name,1,now)==PO64_OK);direct_stage();
 assert(dd133_direct_commit(&direct,&ipc,++now)==PO64_OK&&!fs.busy&&!fs2.busy&&writes==source_writes);direct_receipt(true);
 assert(po64_snapshot(&fs2,&at)==PO64_OK&&po159_lookup(&fs2,at,&dest,&row)==PO64_OK&&row.bytes==8193);created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);
 assert(po64_unmount(&fs2)==PO64_OK);memcpy(disk2,durable2,sizeof disk2);attach2();
 assert(pp64_mount(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(pp64_get(&b2,&l2,&w2,nodes2,128,current2,128,pair2.sequence,&dest,created,1,sink,&p)==PP64_OK&&p.seen==8193);
 puts("Deep Drop direct new file PASS: same/cross-volume, consent, exact scopes, no overwrite, cancel, session/edit revoke, expiry, taskbar restore, forged completion denied, durable bytes and receipt");
}
/* Secondary volume source uses the real production worker, and the primary
 * destination uses the ordinary independently granted native writer. */
static void managed_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 mount();struct sd64_key zero=key('z');uint64_t zero_id=pair2.id_floor+1;struct pattern pattern={0,UINT64_MAX,0};
 assert(pp64_put(&b2,&l2,&w2,nodes2,128,current2,previous2,128,pair2.sequence,&zero,zero_id,0,0,source,&pattern,&pair2)==PP64_OK);
 assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 struct ex111_scope scope={0};open_scope(&scope,&fs2,a,false);
 struct po64_row row;assert(ex111_row(&scope,a.pid,a.handle,a.root,0,&row)==PO64_OK&&row.entry.key.name[0]=='e'&&row.bytes==8193);
 struct dd133_file_source worker={0};
 struct dd133_file_request req={0,scope.snapshot.mount,scope.snapshot.sequence,scope.current,0,row.entry.target,row.revision,row.bytes};
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);req.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&worker,&ipc,&scope,&broker,d,req,now)==PO64_DENIED);
 req.revision++;assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,req,now)==PO64_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,now));
 assert(!worker.managed_fs&&!fs2.busy&&!ipc.gesture.id);req.revision--;
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);req.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,req,now)==PO64_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,now));
 struct dd133_file_receipt r={0};assert(dd133_file_take(&worker,&ipc,d,&r,now)==PO64_DENIED);
 assert(dd133_file_take(&worker,&ipc,a,&r,now)==PO64_OK&&!r.grant&&r.transfer&&r.bytes==8193);
 assert(!dd133_file_pump(&worker,&ipc,&scope,&broker,now)&&!fs2.busy);
 caller=src;uint8_t forged=0;assert(sty_drop_stream_write(r.transfer,&forged,1).status==DD_DENIED);
 caller=dst;assert(event_id(dst,DD_STREAM_OFFER)==r.transfer);uint8_t filename[255]={0};
 assert(sty_drop_file_name(r.transfer,filename,sizeof filename).value==1&&filename[0]=='e');
 assert(sty_drop_control(STY_DROP_ACCEPT,r.transfer).status==DD_OK);
 assert(dd133_file_pump(&worker,&ipc,&scope,&broker,++now)&&fs2.busy&&worker.managed_reader.active);
 assert(usr_select(&users,other)==USR_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,++now)&&!fs2.busy&&!worker.managed_fs&&!worker.managed_token);
 assert(usr_select(&users,a.session)==USR_OK&&!dd_pending(&ipc.broker));
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);req.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,req,now)==PO64_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,now));
 assert(dd133_file_take(&worker,&ipc,a,&r,now)==PO64_OK&&!r.grant);
 caller=dst;assert(event_id(dst,DD_STREAM_OFFER)==r.transfer);assert(sty_drop_control(STY_DROP_ACCEPT,r.transfer).status==DD_OK);
 assert(dd133_file_pump(&worker,&ipc,&scope,&broker,++now)&&fs2.busy);
 assert(dd133_file_before_unmount(&worker,&ipc,&fs2,++now)&&!fs2.busy&&!worker.managed_fs&&!dd_pending(&ipc.broker));
 /* Empty secondary file must be verified before the trusted seal. */
 struct dd133_file_request empty=req;empty.ordinal=1;empty.id=zero_id;empty.revision=1;empty.bytes=0;
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);empty.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,empty,now)==PO64_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,now));
 assert(dd133_file_take(&worker,&ipc,a,&r,now)==PO64_OK&&!r.grant&&!r.bytes);
 caller=src;assert(sty_drop_seal_empty(r.transfer).status==DD_DENIED);
 caller=dst;assert(event_id(dst,DD_STREAM_OFFER)==r.transfer);
 struct sty_drop_content_receiver empty_recv={0};struct staged_file empty_sink={0};
 assert(sty_drop_content_receive(&empty_recv,STY_DROP_STREAM_OFFER,r.transfer,(struct sty_dc_sink){&empty_sink,empty_prepare,empty_stage,empty_validate,empty_commit,receive_abort}));
 assert(sty_drop_content_confirm(&empty_recv));struct sty_drop_file_sender empty_send={0};assert(sty_drop_file_send_adopt(&empty_send,r.transfer,r.grant,0));
 for(unsigned i=0;i<1000&&(empty_send.phase!=STY_DFS_DONE||empty_recv.phase!=STY_DC_DONE||worker.managed_fs);i++){
  ++now;caller=dst;(void)sty_drop_content_step(&empty_recv);(void)dd133_file_pump(&worker,&ipc,&scope,&broker,now);caller=src;(void)sty_drop_file_send_step(&empty_send);
 }
 assert(empty_send.phase==STY_DFS_DONE&&empty_send.drop_status==STY_DD_OK&&empty_sink.committed&&!fs2.busy&&!worker.managed_fs&&!dd_pending(&ipc.broker));
 /* Real concurrent read/write on independent volumes, including durable
  * verification and a receipt issued by the ordinary file receiver. */
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);req.gesture=event_id(src,DD_REQUEST_TEXT);
 assert(dd133_file_submit(&worker,&ipc,&scope,&broker,a,req,now)==PO64_OK&&dd133_file_pump(&worker,&ipc,&scope,&broker,now));
 assert(dd133_file_take(&worker,&ipc,a,&r,now)==PO64_OK&&!r.grant);
 struct sty_drop_file_sender sender={0};assert(sty_drop_file_send_adopt(&sender,r.transfer,r.grant,r.bytes));
 struct sty_drop_file_receiver receiver={0};uint64_t token=grant(d,'b',3,3,PO64_WRITE);
 caller=dst;assert(sty_drop_file_receive(&receiver,event_id(dst,DD_STREAM_OFFER),token)&&sty_drop_file_confirm(&receiver));
 bool concurrent=false;
 for(unsigned i=0;i<1000&&(sender.phase!=STY_DFS_DONE||receiver.state!=STY_DF_DONE||worker.managed_fs);i++){
  ++now;caller=dst;(void)sty_drop_file_step(&receiver);(void)nf102_pump(&streams);
  (void)dd133_file_pump(&worker,&ipc,&scope,&broker,now);concurrent|=fs.busy&&fs2.busy;
  caller=src;(void)sty_drop_file_send_step(&sender);
 }
 assert(concurrent&&sender.phase==STY_DFS_DONE&&sender.drop_status==STY_DD_OK&&receiver.state==STY_DF_DONE&&receiver.outcome==STY_F_OK&&receiver.receipt_sent);
 assert(!fs.busy&&!fs2.busy&&!worker.managed_fs&&!worker.managed_token&&!dd_pending(&ipc.broker));
 for(size_t i=0;i<sizeof worker.data;i++)assert(!worker.data[i]);
 ex111_close(&scope);assert(po64_unmount(&fs2)==PO64_OK);cold();check('b',3,4,8193,31);
 puts("Deep Drop managed secondary source PASS: private grant, verified empty file, no premature read, session/unmount cancel, independent read/write overlap, durable 8193 bytes and authenticated receipt");
}
/* Same primary volume, target chooses replacement with its own existing
 * WRITE grant before the managed source can start a reader. */
static uint64_t replace_offer(struct ex111_scope *scope,struct nf85_owner a){
 assert(dd_ipc_gesture(&ipc,src.window,dst.window,++now,10000)==DD_OK);
 struct dd133_file_request req={event_id(src,DD_REQUEST_TEXT),scope->snapshot.mount,scope->snapshot.sequence,scope->current,0,2,1,8193};
 assert(dd133_file_submit_supervised(&replace_worker,&ipc,scope,&broker,a,req,now)==PO64_OK);
 assert(dd133_file_pump(&replace_worker,&ipc,scope,&broker,now));
 assert(!dd133_file_pump(&replace_worker,&ipc,scope,&broker,now)&&!fs.busy);
 return event_id(dst,DD_STREAM_OFFER);
}
static void replace_finish(struct ex111_scope *scope){
 for(unsigned i=0;i<100&&!replace_worker.replace_finished;i++)(void)dd133_file_pump(&replace_worker,&ipc,scope,&broker,++now);
 assert(replace_worker.replace_finished&&!fs.busy&&!replace_worker.replacement.files);
}
static void replace_drain(struct ex111_scope *scope){
 for(unsigned i=0;i<100&&replace_worker.managed_fs;i++)(void)dd133_file_pump(&replace_worker,&ipc,scope,&broker,++now);
 assert(!replace_worker.managed_fs&&!replace_worker.grant&&!replace_worker.managed_token&&!replace_worker.replace_token&&!fs.busy);
}
static void replace_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 mount();struct ex111_scope scope={0};open_scope(&scope,&fs,a,false);
 uint64_t write=grant(d,'b',3,4,PO64_WRITE),read=grant(d,'b',3,4,PO64_READ),foreign=grant(a,'b',3,4,PO64_WRITE);
 for(unsigned k=0;k<2;k++){
  uint64_t id=replace_offer(&scope,a);struct dd133_file_receipt r={0};
  assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant&&r.transfer==id);
  caller=src;assert(sty_drop_replace(id,write).status==DD_DENIED);
  caller=dst;assert(sty_drop_replace(id,k?foreign:read).status==DD_OK);
  assert(sty_drop_replace(id,write).status==DD_STALE);
  replace_finish(&scope);
  /* Either endpoint can collect first, without consuming the other's result. */
  caller=dst;struct sty_reply negative=sty_drop_replace_result(id);assert(negative.status==DD_OK&&!negative.value);assert(sty_drop_replace_result(id).status==DD_STALE);
  caller=src;negative=sty_drop_receipt(id);assert(negative.status==DD_OK&&!negative.value);assert(!dd_pending(&ipc.broker));replace_drain(&scope);
 }
 uint64_t id=replace_offer(&scope,a);struct dd133_file_receipt r={0};
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant);
 caller=dst;assert(sty_drop_replace(id,write).status==DD_OK);
 assert(dd133_file_pump(&replace_worker,&ipc,&scope,&broker,++now)&&fs.busy);
 assert(dd133_file_pump(&replace_worker,&ipc,&scope,&broker,++now));
 assert(sty_drop_control(STY_DROP_CANCEL,id).status==DD_OK);replace_finish(&scope);replace_drain(&scope);
 assert(!dd_pending(&ipc.broker));
 id=replace_offer(&scope,a);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant);
 caller=dst;assert(sty_drop_replace(id,write).status==DD_OK);
 assert(dd133_file_pump(&replace_worker,&ipc,&scope,&broker,++now)&&fs.busy);
 assert(usr_select(&users,other)==USR_OK);replace_finish(&scope);replace_drain(&scope);
 assert(usr_select(&users,a.session)==USR_OK&&!dd_pending(&ipc.broker));
 /* Normal in-application import on the primary is still possible. */
 id=replace_offer(&scope,a);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant);
 struct sty_drop_content_receiver recv={0};struct staged_file staged={0};struct sty_drop_file_sender send={0};
 assert(sty_drop_file_send_adopt(&send,id,r.grant,r.bytes));caller=dst;
 assert(sty_drop_content_receive(&recv,STY_DROP_STREAM_OFFER,id,(struct sty_dc_sink){&staged,receive_prepare,receive_stage,receive_validate,receive_commit,receive_abort}));assert(sty_drop_content_confirm(&recv));
 for(unsigned i=0;i<1000&&(recv.phase!=STY_DC_DONE||send.phase!=STY_DFS_DONE||replace_worker.managed_fs);i++){
  ++now;caller=dst;(void)sty_drop_content_step(&recv);(void)dd133_file_pump(&replace_worker,&ipc,&scope,&broker,now);caller=src;(void)sty_drop_file_send_step(&send);
 }
 assert(staged.committed&&send.drop_status==STY_DD_OK&&!replace_worker.managed_fs&&!fs.busy);
 id=replace_offer(&scope,a);caller=dst;assert(sty_drop_replace(id,write).status==DD_OK);
 /* The worker may start before source collects its admission. No READ token
  * is exposed even once the trusted replacement grant exists. */
 assert(dd133_file_pump(&replace_worker,&ipc,&scope,&broker,++now)&&replace_worker.grant);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant&&r.transfer==id);
 assert(sty_drop_replace_result(id).status==DD_BUSY);
 assert(sty_drop_report_commit(id,true).status==DD_DENIED);
 caller=src;uint8_t forged=0;assert(sty_drop_stream_write(id,&forged,1).status==DD_DENIED);
 assert(sty_drop_replace_result(id).status==DD_DENIED);
 replace_finish(&scope);replace_drain(&scope);
 struct sty_reply q=sty_drop_receipt(id);assert(q.status==DD_OK&&q.value==1);
 assert(sty_drop_receipt(id).status==DD_STALE&&dd_pending(&ipc.broker));
 caller=dst;q=sty_drop_replace_result(id);assert(q.status==DD_OK&&q.value==1&&!dd_pending(&ipc.broker));
 assert(sty_drop_replace_result(id).status==DD_STALE);
 ex111_close(&scope);cold();check('a',2,1,8193,31);check('b',3,5,8193,31);
 puts("Deep Drop scoped primary replacement PASS: normal import, same-volume nonempty overwrite by explicit grant, wrong owner/rights, cancel/session revoke, dual receipts, durable reopen");
}
/* Consent arrives after the ordinary selected-file offer, not before it. */
static void adopted_cases(struct nf85_owner a,struct nf85_owner d){
 mount();struct ex111_scope sa={0},sb={0};open_scope(&sa,&fs,a,false);open_scope(&sb,&fs,d,false);
 uint64_t id=replace_offer(&sa,a);struct dd133_file_receipt r={0};const uint8_t name='f',existing='b';
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_BUSY);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&!r.grant&&r.transfer==id);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_DENIED);
 assert(ex119_allow_edit(&sb,d.pid,d.handle,d.root)==PO64_OK);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,2,&name,1,now)==PO64_STALE);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&existing,1,now)==PO64_DENIED);
 assert(dd_lookup(&ipc.broker,id)->phase==DD_OFFERED&&replace_worker.managed_token&&!fs.busy);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_OK&&direct.transfer==id);
 assert(replace_worker.direct_handoff&&!dd133_file_pump(&replace_worker,&ipc,&sa,&broker,now));
 assert(!dd133_file_before_unmount(&replace_worker,&ipc,&fs,now));
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_OK);caller=dst;
 assert(sty_drop_control(STY_DROP_CANCEL,id).status==DD_OK);
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_CANCELLED&&!replace_worker.managed_fs&&!replace_worker.managed_token);
 struct po64_row row;struct sd64_key dest=key('f');assert(po159_lookup(&fs,sb.snapshot,&dest,&row)==PO64_END);
 id=replace_offer(&sa,a);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_OK);
 direct_stage();assert(dd133_direct_commit(&direct,&ipc,++now)==PO64_OK&&!replace_worker.direct_handoff&&!replace_worker.managed_token);
 caller=dst;assert(sty_drop_replace_result(id).value==1);caller=src;assert(sty_drop_receipt(id).value==1&&!dd_pending(&ipc.broker));
 struct po64_snapshot at;assert(po64_snapshot(&fs,&at)==PO64_OK&&po159_lookup(&fs,at,&dest,&row)==PO64_OK);uint64_t created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('f',created,1,8193,31);check('a',2,1,8193,31);
 mount();assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 open_scope(&sa,&fs,a,false);open_scope(&sb,&fs2,d,true);
 id=replace_offer(&sa,a);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_OK&&fs.busy&&fs2.busy);
 assert(dd133_direct_step(&direct,&ipc,++now)==PO64_OK);
 assert(dd133_direct_before_unmount(&direct,&ipc,&fs2,++now)&&!fs.busy&&!fs2.busy&&!replace_worker.managed_fs);
 caller=dst;struct sty_reply negative=sty_drop_replace_result(id);assert(negative.status==DD_OK&&!negative.value);caller=src;negative=sty_drop_receipt(id);assert(negative.status==DD_OK&&!negative.value&&!dd_pending(&ipc.broker));
 assert(po159_lookup(&fs2,sb.snapshot,&dest,&row)==PO64_END);
 id=replace_offer(&sa,a);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_direct_adopt(&direct,&ipc,&replace_worker,&sa,&sb,sb.snapshot,1,&name,1,now)==PO64_OK&&fs.busy&&fs2.busy);
 direct_stage();assert(dd133_direct_commit(&direct,&ipc,++now)==PO64_OK&&!replace_worker.managed_fs&&!replace_worker.managed_token);
 caller=src;assert(sty_drop_receipt(id).value==1);caller=dst;assert(sty_drop_replace_result(id).value==1&&!dd_pending(&ipc.broker));
 assert(po64_snapshot(&fs2,&at)==PO64_OK&&po159_lookup(&fs2,at,&dest,&row)==PO64_OK);created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);
 assert(po64_unmount(&fs2)==PO64_OK);memcpy(disk2,durable2,sizeof disk2);attach2();
 assert(pp64_mount(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(pp64_get(&b2,&l2,&w2,nodes2,128,current2,128,pair2.sequence,&dest,created,1,sink,&p)==PP64_OK&&p.seen==8193);
 puts("Deep Drop existing offer adoption PASS: same/cross-volume creation, destination consent, no overwrite, cancel, handoff cleanup and dual receipts");
}
static void destination_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 mount();struct ex111_scope sa={0},sb={0};open_scope(&sa,&fs,a,false);open_scope(&sb,&fs,d,false);
 uint64_t id=replace_offer(&sa,a);const uint8_t name='g',existing='b';struct dd133_file_receipt r={0};
 caller=dst;assert(dd133_destination_request(&destination,&ipc,dst,id,now)==DD_DENIED);
 assert(dd133_destination_admit(&destination,&ipc,id,&sa,&name,1,now)==PO64_DENIED);
 assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_DENIED);
 assert(ex119_allow_edit(&sb,d.pid,d.handle,d.root)==PO64_OK);
 assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_OK);
 assert(!dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,now)&&!fs.busy);
 now+=10000;
 assert(dd133_destination_before_unmount(&destination,&ipc,&fs,now)&&!destination.offer&&!dd_pending(&ipc.broker));
 replace_drain(&sa);id=replace_offer(&sa,a);
 assert(dd133_destination_admit(&destination,&ipc,id,&sb,&existing,1,now)==PO64_OK);
 caller=src;assert(sty_drop_create(id).status==DD_DENIED);caller=dst;
 assert(sty_drop_create(id).status==DD_OK&&sty_drop_create(id).status==DD_BUSY);
 assert(sty_drop_control(STY_DROP_ACCEPT,id).status==DD_BUSY);
 assert(sty_drop_replace(id,123).status==DD_STALE);
 assert(!dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,now)&&!fs.busy);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now)&&!destination.offer&&!fs.busy);
 caller=dst;struct sty_reply q=sty_drop_replace_result(id);assert(q.status==DD_OK&&!q.value);
 caller=src;q=sty_drop_receipt(id);assert(q.status==DD_OK&&!q.value);replace_drain(&sa);
 id=replace_offer(&sa,a);assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_OK);
 caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 /* The original picker context can close; the one-shot lease owns its scope. */
 ex111_close(&sb);
 for(unsigned i=0;i<100&&destination.offer;i++)(void)dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now);
 assert(!destination.offer&&!destination.scope.active&&!fs.busy&&!replace_worker.managed_fs);
 caller=dst;q=sty_drop_replace_result(id);assert(q.status==DD_OK&&q.value==1);
 caller=src;q=sty_drop_receipt(id);assert(q.status==DD_OK&&q.value==1);
 struct po64_snapshot at;struct po64_row row;struct sd64_key keyg=key('g');
 assert(po64_snapshot(&fs,&at)==PO64_OK&&po159_lookup(&fs,at,&keyg,&row)==PO64_OK);uint64_t created=row.entry.target;
 ex111_close(&sa);cold();check('g',created,1,8193,31);
 mount();assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 open_scope(&sa,&fs,a,false);open_scope(&sb,&fs2,d,true);
 id=replace_offer(&sa,a);assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_OK);
 caller=dst;assert(sty_drop_create(id).status==DD_OK);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now)&&destination.copy.active);
 assert(usr_select(&users,other)==USR_OK);assert(dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now)&&!destination.offer&&!fs.busy&&!fs2.busy);
 assert(usr_select(&users,a.session)==USR_OK);assert(po159_lookup(&fs2,sb.snapshot,&keyg,&row)==PO64_END);
 id=replace_offer(&sa,a);assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_OK);
 caller=dst;assert(sty_drop_create(id).status==DD_OK);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now)&&destination.copy.active);
 assert(dd133_destination_before_unmount(&destination,&ipc,&fs2,++now)&&!destination.offer&&!fs.busy&&!fs2.busy);
 caller=dst;q=sty_drop_replace_result(id);assert(q.status==DD_OK&&!q.value);caller=src;q=sty_drop_receipt(id);assert(q.status==DD_OK&&!q.value);
 id=replace_offer(&sa,a);assert(dd133_destination_admit(&destination,&ipc,id,&sb,&name,1,now)==PO64_OK);
 caller=dst;assert(sty_drop_create(id).status==DD_OK);assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 for(unsigned i=0;i<100&&destination.offer;i++)(void)dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now);
 assert(!destination.offer&&!destination.scope.active&&!fs.busy&&!fs2.busy&&!replace_worker.managed_fs);
 caller=dst;q=sty_drop_replace_result(id);assert(q.status==DD_OK&&q.value==1);caller=src;q=sty_drop_receipt(id);assert(q.status==DD_OK&&q.value==1);
 assert(po64_snapshot(&fs2,&at)==PO64_OK&&po159_lookup(&fs2,at,&keyg,&row)==PO64_OK);created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);
 assert(po64_unmount(&fs2)==PO64_OK);memcpy(disk2,durable2,sizeof disk2);attach2();
 assert(pp64_mount(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(pp64_get(&b2,&l2,&w2,nodes2,128,current2,128,pair2.sequence,&keyg,created,1,sink,&p)==PP64_OK&&p.seen==8193);
 puts("Deep Drop destination lease PASS: exact target consent, no competing accept, owned directory, same/cross-volume, session revoke, unmount and durable result");
}
static void picker_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 mount();assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 struct ex111_scope sa={0},sb={0};open_scope(&sa,&fs,a,false);open_scope(&sb,&fs2,d,true);
 struct dd133_file_receipt r={0};
 uint64_t id=replace_offer(&sa,a);unsigned before=writes;
 caller=src;assert(sty_drop_create(id).status==DD_DENIED);
 caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(sty_drop_create(id).status==DD_BUSY);
 assert(dd133_picker_live(&picker,&ipc,now)->name[0]=='a');
 caller=src;assert(sty_drop_replace_result(id).status==DD_DENIED);
 caller=dst;assert(sty_drop_replace_result(id).status==DD_BUSY);
 caller=dst;assert(sty_drop_control(STY_DROP_ACCEPT,id).status==DD_BUSY);
 assert(!dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,now)&&!fs.busy&&!fs2.busy&&writes==before);
 assert(dd133_picker_choose(&picker,&destination,&ipc,&sa,now)==PO64_DENIED&&picker.offer==id);
 assert(dd133_picker_cancel(&picker,&ipc,now)&&!picker.offer&&!fs.busy&&!fs2.busy&&writes==before);
 caller=dst;struct sty_reply cancelled=sty_drop_replace_result(id);assert(cancelled.status==DD_OK&&!cancelled.value);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK&&r.transfer==id);
 caller=src;cancelled=sty_drop_receipt(id);assert(cancelled.status==DD_OK&&!cancelled.value&&!dd_pending(&ipc.broker));replace_drain(&sa);
 id=replace_offer(&sa,a);caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(usr_select(&users,other)==USR_OK&&!dd133_picker_live(&picker,&ipc,++now)&&!picker.offer);
 assert(usr_select(&users,a.session)==USR_OK);replace_drain(&sa);
 id=replace_offer(&sa,a);caller=dst;assert(sty_drop_create(id).status==DD_OK);
 now+=10000;assert(!dd133_picker_live(&picker,&ipc,now)&&!picker.offer);replace_drain(&sa);
 id=replace_offer(&sa,a);caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_picker_choose(&picker,&destination,&ipc,&sb,now)==PO64_OK&&!picker.offer&&destination.requested&&destination.offer==id);
 caller=dst;assert(sty_drop_replace_result(id).status==DD_BUSY);
 for(unsigned i=0;i<100&&destination.offer;i++)(void)dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now);
 assert(!destination.offer&&!replace_worker.managed_fs&&!fs.busy&&!fs2.busy);
 caller=dst;struct sty_reply q=sty_drop_replace_result(id);assert(q.status==DD_OK&&q.value==1);caller=src;q=sty_drop_receipt(id);assert(q.status==DD_OK&&q.value==1);
 struct po64_snapshot at;struct po64_row row;struct sd64_key k=key('a');assert(po64_snapshot(&fs2,&at)==PO64_OK&&po159_lookup(&fs2,at,&k,&row)==PO64_OK&&row.bytes==8193);uint64_t created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);
 assert(po64_unmount(&fs2)==PO64_OK);memcpy(disk2,durable2,sizeof disk2);attach2();
 assert(pp64_mount(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(pp64_get(&b2,&l2,&w2,nodes2,128,current2,128,pair2.sequence,&k,created,1,sink,&p)==PP64_OK&&p.seen==8193);
 puts("Deep Drop picker PASS: exact target, no pre-consent write, cancellation, session expiry, verified basename and durable copy");
}
static unsigned browser_find(struct dd133_picker_browser *b,char name){
 for(unsigned i=0;i<b->page.count;i++)if(b->page.folder[i]&&b->page.names[i][0]==name&&!b->page.names[i][1])return i;
 return DD133_PICK_ROWS;
}
static void browser_cases(struct nf85_owner a,struct nf85_owner d,uint32_t other){
 mount();assert(po64_mount_rw(&fs2,&b2,&l2,&w2,nodes2,128,current2,previous2,128)==PO64_OK);
 struct ex111_scope sa={0},sb={0};open_scope(&sa,&fs,a,false);open_scope(&sb,&fs2,d,true);
 for(uint8_t name='h';name<='o';name++)assert(ex119_edit(&sb,d.pid,d.handle,d.root,EX119_DIRECTORY,0,0,0,0,&name,1)==PO64_OK);
 struct po64_row row;struct sd64_key outer=key('o');assert(po159_lookup(&fs2,sb.snapshot,&outer,&row)==PO64_OK);uint64_t folder=row.entry.target;
 struct ex111_scope nested={0};assert(ex111_open(&nested,&fs2,&users,d.pid,d.handle,d.root,folder)==PO64_OK);
 assert(ex119_allow_edit(&nested,d.pid,d.handle,d.root)==PO64_OK);
 uint8_t name='q';assert(ex119_edit(&nested,d.pid,d.handle,d.root,EX119_DIRECTORY,0,0,0,0,&name,1)==PO64_OK);
 struct sd64_key inner={.parent=folder,.length=1,.name={'q'}};assert(po159_lookup(&fs2,nested.snapshot,&inner,&row)==PO64_OK);uint64_t dest_dir=row.entry.target;
 ex111_close(&nested);assert(ex119_refresh(&sb,d.pid,d.handle,d.root)==PO64_OK);
 struct dd133_picker_browser browser={0};struct dd133_file_receipt r={0};
 uint64_t id=replace_offer(&sa,a);caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(dd133_browser_open(&browser,&picker,&ipc,&sa,now)==PO64_DENIED);
 assert(dd133_browser_open(&browser,&picker,&ipc,&sb,now)==PO64_OK&&browser.page.next&&!browser.page.previous&&!browser.page.up);
 assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_UP,now)==PO64_DENIED);
 assert(dd133_browser_move(&browser,&picker,&ipc,0,now)==PO64_DENIED); /* ordinary file */
 assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_NEXT,++now)==PO64_OK&&browser.page.previous);
 assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_PREV,++now)==PO64_OK&&!browser.page.previous);
 unsigned found=browser_find(&browser,'o');
 while(found==DD133_PICK_ROWS&&browser.page.next){assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_NEXT,++now)==PO64_OK);found=browser_find(&browser,'o');}
 assert(found<DD133_PICK_ROWS&&dd133_browser_move(&browser,&picker,&ipc,found,++now)==PO64_OK&&browser.page.up&&browser.scope.current==folder&&browser.page.directory[0]=='o');
 assert(dd133_browser_move(&browser,&picker,&ipc,0,++now)==PO64_OK&&browser.scope.current==dest_dir&&!browser.page.count&&browser.page.directory[0]=='q');
 assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_UP,++now)==PO64_OK&&browser.scope.current==folder);
 assert(dd133_browser_move(&browser,&picker,&ipc,0,++now)==PO64_OK&&browser.scope.current==dest_dir);
 /* The displayed snapshot is not silently rebound to a changed namespace. */
 name='p';assert(ex119_edit(&sb,d.pid,d.handle,d.root,EX119_DIRECTORY,0,0,0,0,&name,1)==PO64_OK);
 assert(dd133_browser_save(&browser,&picker,&destination,&ipc,now)==PO64_STALE&&!destination.offer);
 assert(dd133_browser_open(&browser,&picker,&ipc,&sb,now)==PO64_OK);
 assert(usr_select(&users,other)==USR_OK&&!dd133_browser_live(&browser,&picker,&ipc,++now)&&!browser.offer);
 assert(usr_select(&users,a.session)==USR_OK);replace_drain(&sa);
 id=replace_offer(&sa,a);caller=dst;assert(sty_drop_create(id).status==DD_OK);
 assert(dd133_file_take(&replace_worker,&ipc,a,&r,now)==PO64_OK);
 assert(dd133_browser_open(&browser,&picker,&ipc,&sb,now)==PO64_OK);
 found=browser_find(&browser,'o');while(found==DD133_PICK_ROWS&&browser.page.next){assert(dd133_browser_move(&browser,&picker,&ipc,DD133_PICK_NEXT,++now)==PO64_OK);found=browser_find(&browser,'o');}
 assert(found<DD133_PICK_ROWS&&dd133_browser_move(&browser,&picker,&ipc,found,++now)==PO64_OK);
 assert(dd133_browser_move(&browser,&picker,&ipc,0,++now)==PO64_OK&&browser.scope.current==dest_dir);
 assert(dd133_browser_save(&browser,&picker,&destination,&ipc,now)==PO64_OK&&!browser.offer);
 for(unsigned i=0;i<100&&destination.offer;i++)(void)dd133_destination_pump(&destination,&ipc,&replace_worker,&sa,++now);
 assert(!destination.offer&&!fs.busy&&!fs2.busy&&!replace_worker.managed_fs);
 caller=dst;assert(sty_drop_replace_result(id).value==1);caller=src;assert(sty_drop_receipt(id).value==1);
 struct po64_snapshot at;struct sd64_key k={.parent=dest_dir,.length=1,.name={'a'}};
 assert(po64_snapshot(&fs2,&at)==PO64_OK&&po159_lookup(&fs2,at,&k,&row)==PO64_OK&&row.bytes==8193);uint64_t created=row.entry.target;
 ex111_close(&sa);ex111_close(&sb);cold();check('a',2,1,8193,31);
 assert(po64_unmount(&fs2)==PO64_OK);memcpy(disk2,durable2,sizeof disk2);attach2();
 assert(pp64_mount(&b2,&l2,&w2.pair,nodes2,128,current2,128,&pair2)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(pp64_get(&b2,&l2,&w2,nodes2,128,current2,128,pair2.sequence,&k,created,1,sink,&p)==PP64_OK&&p.seen==8193);
 puts("Deep Drop directory browser PASS: paging, nested folders, no parent escape, stale snapshot, session revoke, durable nested copy");
}
int main(void){
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};const uint64_t total=8193;
 assert(put('a',2,0,total,&p)==PP64_OK);p.seed=44;
 assert(put('b',3,0,513,&p)==PP64_OK);assert(put('c',4,0,0,&p)==PP64_OK);assert(put('d',5,0,513,&p)==PP64_OK);
 mount();pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 uint32_t sid=0,other=0;assert(usr_create(&users,1,&sid)==USR_OK&&usr_create(&users,2,&other)==USR_OK&&usr_select(&users,sid)==USR_OK);
 assert(nwc_start(&channel,&processes,&users,&windows)==NWC_OK&&dd_init(&ipc.broker,&channel)==DD_OK);
 struct nf85_owner a=app(sid,7),d=app(sid,8),bad=app(sid,9);
 assert(nf85_start(&broker,&fs,&users)==PO64_OK);
 uint64_t r=grant(a,'a',2,1,PO64_READ),t=grant(d,'b',3,1,PO64_WRITE),wrong=grant(d,'b',3,1,PO64_READ);
 file_sender_cases(a,d,r,wrong);
 scoped_grant_cases(a,d,other);
 gesture_grant_cases(a,d,other);
 empty_file_case(a,false);empty_file_case(a,true);
 puts("Deep Drop empty file + basename PASS: scoped name, zero-byte verified seal, wrong length rejected, recipient receipt and grant retirement");
 unsigned before=writes;
 assert(nf133_copy_begin(&job,&broker,bad,r,d,t)==PO64_DENIED);
 assert(nf133_copy_begin(&job,&broker,a,r,d,wrong)==PO64_DENIED);
 assert(nf133_copy_begin(&job,&broker,a,r,a,r)==PO64_DENIED);
 assert(writes==before&&!fs.busy);
 assert(nf133_copy_begin(&job,&broker,a,r,d,t)==PO64_OK&&fs.busy);
 assert(nf133_copy_commit(&job)==PO64_INVALID);stage();
 assert(nf133_copy_cancel(&job)==PO64_CANCELLED);cold();check('a',2,1,total,31);check('b',3,1,513,44);
 mount();r=grant(a,'a',2,1,PO64_READ);t=grant(d,'b',3,1,PO64_WRITE);
 assert(nf133_copy_begin(&job,&broker,a,r,d,t)==PO64_OK);stage();
 assert(usr_select(&users,other)==USR_OK);assert(nf133_copy_commit(&job)==PO64_CANCELLED);
 assert(usr_select(&users,sid)==USR_OK);cold();check('b',3,1,513,44);
 mount();r=grant(a,'a',2,1,PO64_READ);t=grant(d,'b',3,1,PO64_WRITE);
 assert(nf133_copy_begin(&job,&broker,a,r,d,t)==PO64_OK);stage();assert(nf133_copy_commit(&job)==PO64_OK);
 cold();check('a',2,1,total,31);check('b',3,2,total,31);
 mount();r=grant(a,'c',4,1,PO64_READ);t=grant(d,'b',3,2,PO64_WRITE);
 assert(nf133_copy_begin(&job,&broker,a,r,d,t)==PO64_OK);stage();assert(nf133_copy_commit(&job)==PO64_OK);
 cold();check('c',4,1,0,0);check('b',3,3,0,0);
 mount();empty_disk_case(a,d);
 direct_cases(a,d,other);
 managed_cases(a,d,other);
 replace_cases(a,d,other);
 adopted_cases(a,d);
 destination_cases(a,d,other);
 picker_cases(a,d,other);
 browser_cases(a,d,other);
 puts("Deep Drop 133 broker copy PASS: two grants, wrong owner/rights, cancellation, session switch, verified durable copy 8193 bytes and empty file");return 0;
}
