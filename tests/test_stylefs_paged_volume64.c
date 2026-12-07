#include <styleos/stylefs_paged_volume64.h>
#ifdef STYLEOS_EXPLORER_115_TEST
#include <styleos/explorer_volume_115.h>
#ifdef STYLEOS_EXPLORER_117_TEST
#include <styleos/explorer_v1.h>
#endif
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef STYLEOS_EXPLORER_13129_TEST
#include <styleos/explorer_queue_112.h>
#include <styleos/pool_generation_130.h>
#endif
enum {D=2+16*8,I=2+16*8,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512];
static struct bs_service b;static struct pp64_layout l;
static struct pp64_stream_workspace w;
static struct dc64_node nodes[128];
static struct sfs64_run current[128],previous[128];
static struct pp64_pair pair;
static unsigned writes,fail;
static bool rd(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N)return false;memcpy(p,disk[n],512);return true;}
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
static struct pv64_volume v;
static unsigned grants(void){
 unsigned n=0;for(unsigned i=0;i<BS_GRANTS;i++)if(b.grants[i].token)n++;return n;
}
static uint64_t generation(void){
 for(unsigned i=0;i<BS_DEVICES;i++)if(b.devices[i].generation)return b.devices[i].generation;
 return 0;
}
static bool reentry(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 assert(pv64_close(&v)==PO64_BUSY);return sink(ctx,at,p,n);
}
#ifdef STYLEOS_EXPLORER_13129_TEST
static uint8_t second_disk[N][512],second_durable[N][512];
static unsigned second_writes;
static bool rd2(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N)return false;memcpy(p,second_disk[n],512);return true;}
static bool wr2(void *c,uint64_t n,const uint8_t *p){(void)c;if(n>=N)return false;++second_writes;memcpy(second_disk[n],p,512);return true;}
static bool fl2(void *c){(void)c;memcpy(second_durable,second_disk,sizeof second_disk);return true;}
static struct pv64_volume a29,z29;
static struct pp64_stream_workspace w29;
static struct dc64_node nodes29[128];
static struct sfs64_run runs29[128],prior29[128];
static struct pr_table proc29;
static struct ws_service win29;
static struct usr_runtime users29;
static struct ex112_queue q29;
static void provision29(uint64_t g,uint64_t owner,struct pp64_stream_workspace *work,struct dc64_node *ns,struct sfs64_run *rs){
 struct pp64_layout layout={.owner=owner,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&b,g,owner,0,2,3,&layout.receipt)==BS_OK);
 assert(bs_grant_range(&b,g,owner,2,D,3,&layout.dir)==BS_OK);
 assert(bs_grant_range(&b,g,owner,2+D,I,3,&layout.inode)==BS_OK);
 assert(bs_grant_range(&b,g,owner,2+D+I,F,3,&layout.data)==BS_OK);
 assert(dc64_provision(&b,owner,layout.dir,D)==DC64_OK);
 assert(ir64_provision(&b,owner,layout.inode,I,F,1)==IP64_OK);
 struct pp64_pair result;
 assert(pp64_provision_ids(&b,&layout,&work->pair,ns,128,rs,128,&result)==PP64_OK);
 assert(bs_revoke_owner(&b,owner)==BS_OK);
}
static struct pr_table proc30;
static struct ws_service win30;
static struct usr_runtime users30;
static struct ex112_queue q30;
static void cross30(void){
 memset(&b,0,sizeof b);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 memset(second_disk,0,sizeof second_disk);memset(second_durable,0,sizeof second_durable);
 writes=fail=second_writes=0;
 uint64_t ga=0,gz=0;
 struct bs_backend ba={0,1,N,true,false,rd,wr,fl},bz={0,2,N,true,false,rd2,wr2,fl2};
 assert(bs_attach(&b,&ba,&ga)==BS_OK&&bs_attach(&b,&bz,&gz)==BS_OK);
 provision29(ga,7,&w,nodes,current);provision29(gz,9,&w29,nodes29,runs29);
 struct pv64_geometry geom={0,N,D,I,1};
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct po64_snapshot sa,sz;
 struct sd64_key aa=key('a'),copy=key('c'),bad=key('b'),lost=key('l');
 struct po64_row row,checkrow;
 struct pattern p={73,UINT64_MAX,0};
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK);
 assert(po64_create_file(&a29.objects,sa,&aa,8193,source,&p,&row)==PO64_OK&&row.entry.target==2);
 assert(pv64_close(&a29)==PO64_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_snapshot(&z29.objects,&sz)==PO64_OK);
 struct po131_cross j={0};
 unsigned wa=writes,wz=second_writes;bool done=false;
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&a29.objects,sa,&copy)==PO64_INVALID);
 ++row.revision;
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&copy)==PO64_STALE);
 --row.revision;assert(writes==wa&&second_writes==wz);
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&copy)==PO64_OK&&j.active);
 assert(j.file.writer.file.id==row.entry.target); /* independent ID spaces */
 assert(pv64_close(&a29)==PO64_BUSY&&pv64_close(&z29)==PO64_BUSY);
 assert(po131_file_commit(&z29.objects,&j.file)==PO64_DENIED);
 assert(po131_cross_commit(&j)==PO64_INVALID);
 assert(po131_cross_step(&j,&done)==PO64_OK&&!done&&j.file.writer.offset==4096);
 assert(po131_cross_cancel(&j)==PO64_CANCELLED&&!j.active&&!a29.objects.busy&&!z29.objects.busy);
 assert(po64_child_at(&z29.objects,sz,1,0,&checkrow)==PO64_END);
 assert(writes==wa);
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&copy)==PO64_OK);
 done=false;unsigned steps=0;while(!done){assert(po131_cross_step(&j,&done)==PO64_OK);++steps;}
 assert(steps==3&&po131_cross_commit(&j)==PO64_OK&&!j.active&&writes==wa);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 assert(po64_child_at(&z29.objects,sz,1,0,&checkrow)==PO64_OK&&checkrow.bytes==8193&&checkrow.entry.target==2);
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&copy)==PO64_DENIED);
 /* Destination removal after staged bytes. Source remains readable. */
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&bad)==PO64_OK);
 assert(po131_cross_step(&j,&done)==PO64_OK&&!done);
 wz=second_writes;assert(bs_detach(&b,gz)==BS_OK);
 assert(po131_cross_step(&j,&done)==PO64_STALE&&!j.active&&a29.objects.active&&!a29.objects.busy&&!z29.objects.active);
 assert(writes==wa&&second_writes==wz);
 assert(pv64_close(&z29)==PO64_OK);
 memcpy(second_disk,second_durable,sizeof second_disk);
 assert(bs_attach(&b,&bz,&gz)==BS_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 assert(po64_child_at(&z29.objects,sz,1,0,&checkrow)==PO64_OK&&checkrow.entry.key.name[0]=='c');
 assert(po64_child_at(&z29.objects,sz,1,1,&checkrow)==PO64_END);
 uint64_t token=0;assert(po64_grant(&z29.objects,101,&copy,2,1,&token)==PO64_OK);
 p=(struct pattern){73,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 /* Source removed after all bytes but before commit: no publication. */
 assert(po131_cross_begin(&j,&a29.objects,sa,&row,&z29.objects,sz,&lost)==PO64_OK);
 done=false;while(!done)assert(po131_cross_step(&j,&done)==PO64_OK);
 wz=second_writes;assert(bs_detach(&b,ga)==BS_OK);
 assert(po131_cross_commit(&j)==PO64_STALE&&!j.active&&!a29.objects.active&&z29.objects.active&&!z29.objects.busy);
 assert(second_writes==wz&&writes==wa);
 assert(po64_child_at(&z29.objects,sz,1,1,&checkrow)==PO64_END);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(bs_attach(&b,&ba,&ga)==BS_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_grant(&a29.objects,101,&aa,2,1,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&a29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_grant(&z29.objects,101,&copy,2,1,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK&&po64_child_at(&z29.objects,sz,1,1,&checkrow)==PO64_END);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK&&grants()==0);
 puts("EXPLORER13130 CROSS VOLUME PASS: readonly source, equal IDs, cancel, both detach boundaries, independent cold bytes");
 /* Scoped queued clipboard transfer with a read-only source and an
  * explicitly editable destination. Mark COPY grants no source write. */
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 pr_init(&proc30);ws_init(&win30);
 assert(usr_init(&users30,&proc30,&win30)==USR_OK);
 uint32_t session=0,pid=0;
 assert(usr_create(&users30,111,&session)==USR_OK&&usr_select(&users30,session)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&proc30,&spec,&pid)==PR_OK&&usr_bind(&users30,session,pid,16)==USR_OK);
 assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&q30,&a29,previous)==PO64_OK);
 assert(ex135_search_poll(&q30,pid,17,65536,true)==PO64_DENIED);
 assert(ex135_search_poll(&q30,pid,16,65536,true)==PO64_OK&&ex131_poll_input(&q30,pid,16,65536));
 assert(!ex131_poll_input(&q30,pid,17,65536));
 assert(ex135_search_poll(&q30,pid,16,65536,false)==PO64_OK&&!ex131_poll_input(&q30,pid,16,65536));
 assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_DENIED);
 assert(ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
 uint8_t packet[STY_EX_EDIT_BYTES],receipt[STY_EX_RECEIPT_BYTES],progress[STY_EX_PROGRESS_BYTES];
 uint64_t request=0;struct sty_ex_receipt loc={q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_MOVE,0,loc,0,2,1,(const uint8_t *)"a",1));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_DENIED);
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_COPY,0,loc,0,2,1,(const uint8_t *)"a",1));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active);
 wa=writes;wz=second_writes;
 assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.scope.clip_op==EX131_MARK_COPY&&q30.cross_clip.active);
 for(unsigned cycle=0;cycle<2;++cycle){
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&!q30.scope.clip_op&&q30.cross_clip.active);
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.scope.clip_op==EX131_MARK_COPY&&q30.scope.clip.entry.target==2&&q30.cross_clip.active);
 }
 assert(writes==wa&&second_writes==wz);
 assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&!q30.scope.clip_op&&q30.cross_clip.active);
 puts("EXPLORER161 CLIPBOARD PASS: same-slot and repeated source return restore exact read-only COPY, zero writes");
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,0,2,1,(const uint8_t *)"c",1));
 wa=writes;wz=second_writes;
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_DENIED&&q30.cross_clip.active);
 assert(writes==wa&&second_writes==wz);
 assert(sty_ex_edit_encode_paused(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,0,2,1,(const uint8_t *)"n",1));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&q30.paused);
 assert(ex112_pump(&q30)&&q30.cross.active);
 assert(ex131_progress(&q30,pid,16,65536,request,progress,sizeof progress)==PO64_OK);
 struct sty_ex_progress decoded;
 assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.total==1&&!decoded.done&&!decoded.bytes_done&&decoded.bytes_total==8193);
 wz=second_writes;for(unsigned i=0;i<20;++i)assert(!ex112_pump(&q30));
 assert(writes==wa&&second_writes==wz);
 assert(ex131_pause(&q30,pid,16,65536,request,false)==PO64_OK);
 assert(ex112_pump(&q30)&&q30.cross.file.writer.offset==4096);
 assert(ex131_progress(&q30,pid,16,65536,request,progress,sizeof progress)==PO64_OK);
 assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.bytes_done==4096&&!decoded.done);
 while(q30.state==1)assert(ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&!q30.cross_clip.active&&!q30.cross.active);
 assert(writes==wa);
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_STALE); /* old destination receipt */
 ex112_discard(&q30);assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(second_disk,second_durable,sizeof second_disk);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 struct sd64_key n=key('n');
 assert(po64_grant(&z29.objects,101,&n,3,1,&token)==PO64_OK);
 p=(struct pattern){73,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(pv64_close(&z29)==PO64_OK&&grants()==0);
 puts("EXPLORER13131 CROSS QUEUE PASS: scoped clipboard, collision retry, pause/progress, one-shot receipt, cold clone");
 /* Independent nested directory on source, copied through the real queue.
  * Retain the already authenticated session; no fixture reinitialization. */
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct sd64_key srcdir=key('s'),childdir={.parent=3,.length=1,.name={'d'}};
 struct sd64_key data={.parent=4,.length=1,.name={'f'}},empty={.parent=3,.length=1,.name={'e'}};
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_mkdir(&a29.objects,sa,&srcdir,0)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_mkdir(&a29.objects,sa,&childdir,0)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK);
 p=(struct pattern){91,UINT64_MAX,0};
 assert(po64_create_file(&a29.objects,sa,&data,8193,source,&p,&row)==PO64_OK&&row.entry.target==5);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_create_empty(&a29.objects,sa,&empty,0)==PO64_OK);
 uint64_t copied_root=0,partial_root=0,detached_root=0;struct sd64_key partial_stage={0},detached_stage={0};
 wa=writes;
 for(unsigned pass=0;pass<3;++pass){
  assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
  assert(ex117_bind_volume(&q30,&a29,0)==PO64_OK);
  assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
  assert(ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_COPY,0,loc,1,3,0,(const uint8_t *)"s",1));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active);
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  const uint8_t name=(uint8_t)(pass==0?'t':pass==1?'u':'v');
  assert(sty_ex_edit_encode_paused(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,1,3,0,&name,1));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&q30.paused);
  assert(ex112_pump(&q30)&&q30.tree.active&&q30.tree.total==4&&q30.tree.bytes_total==8193);
  assert(ex131_progress(&q30,pid,16,65536,request,progress,sizeof progress)==PO64_OK);
  assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.total==4&&decoded.done==1&&!decoded.bytes_done);
  wz=second_writes;for(unsigned i=0;i<20;++i)assert(!ex112_pump(&q30));
  assert(second_writes==wz&&writes==wa);
  assert(ex131_pause(&q30,pid,16,65536,request,false)==PO64_OK);
  assert(ex112_pump(&q30)&&q30.tree.done==2); /* nested directory */
  assert(ex112_pump(&q30)&&q30.cross.active); /* nested file begin */
  assert(ex112_pump(&q30)&&q30.cross.file.writer.offset==4096);
  assert(ex131_progress(&q30,pid,16,65536,request,progress,sizeof progress)==PO64_OK);
  assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.done==2&&decoded.total==4&&decoded.bytes_done==4096);
  if(!pass){
   copied_root=q30.tree.first;
   while(q30.state==1)assert(ex112_pump(&q30));
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  }else if(pass==1){
   partial_root=q30.tree.first;partial_stage=q30.tree.stage;
   assert(ex131_pause(&q30,pid,16,65536,request,true)==PO64_OK);
   wz=second_writes;assert(!ex112_pump(&q30));
   assert(ex131_cancel(&q30,pid,16,65536,request)==PO64_OK&&q30.cross.active);
   assert(ex112_pump(&q30)&&!q30.cross.active&&!q30.tree.active);
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_CANCELLED);
   assert(second_writes==wz);
  }else{
   detached_root=q30.tree.first;detached_stage=q30.tree.stage;
   wz=second_writes;assert(bs_detach(&b,ga)==BS_OK);
   assert(ex112_pump(&q30)&&!q30.cross.active&&!q30.tree.active);
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_UNCERTAIN);
   assert(second_writes==wz&&z29.objects.active&&!z29.objects.busy);
  }
  assert(writes==wa&&!a29.objects.busy&&!z29.objects.busy);
  ex112_discard(&q30);
 }
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(bs_attach(&b,&ba,&ga)==BS_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 struct sd64_key target=key('t'),clone_data=data;clone_data.parent=copied_root+1;
 assert(po64_grant(&z29.objects,101,&clone_data,copied_root+2,1,&token)==PO64_OK);
 p=(struct pattern){91,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_grant(&a29.objects,101,&data,5,1,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&a29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_child_at(&z29.objects,sz,copied_root,0,&checkrow)==PO64_OK&&checkrow.entry.target==copied_root+1);
 assert(po64_child_at(&z29.objects,sz,copied_root,1,&checkrow)==PO64_OK&&checkrow.bytes==0&&checkrow.entry.target==copied_root+3);
 assert(po64_child_at(&z29.objects,sz,copied_root,2,&checkrow)==PO64_END);
 uint64_t found=0;uint8_t kind=0;
 assert(sd64_lookup(&b,10,z29.objects.layout.dir,&w29.pair.dir.root,&target,w29.pair.dw.page,&found,&kind)==SD64_OK&&found==copied_root);
 assert(sd64_lookup(&b,10,z29.objects.layout.dir,&w29.pair.dir.root,&partial_stage,w29.pair.dw.page,&found,&kind)==SD64_OK&&found==partial_root);
 assert(sd64_lookup(&b,10,z29.objects.layout.dir,&w29.pair.dir.root,&detached_stage,w29.pair.dw.page,&found,&kind)==SD64_OK&&found==detached_root);
 assert(po64_child_at(&z29.objects,sz,partial_root+1,0,&checkrow)==PO64_END);
 assert(po64_child_at(&z29.objects,sz,detached_root+1,0,&checkrow)==PO64_END);
 struct sd64_key cancelled=key('u'),removed=key('v');
 assert(sd64_lookup(&b,10,z29.objects.layout.dir,&w29.pair.dir.root,&cancelled,w29.pair.dw.page,&found,&kind)==SD64_MISSING);
 assert(sd64_lookup(&b,10,z29.objects.layout.dir,&w29.pair.dir.root,&removed,w29.pair.dw.page,&found,&kind)==SD64_MISSING);
 /* Raw cold diagnostics above retained both incomplete roots. The
  * Explorer-visible view must never expose or count either root. */
 struct po64_row visible[PO64_PAGE_MAX];size_t visible_count=0;
 assert(po134_visible_children(&z29.objects,sz,1,0,visible,PO64_PAGE_MAX,&visible_count)==PO64_OK);
 assert(visible_count==3&&visible[0].entry.target==2&&visible[1].entry.target==3&&visible[2].entry.target==copied_root);
 for(unsigned i=0;i<visible_count;++i){
  assert(po134_visible_child(&z29.objects,sz,1,i,&checkrow)==PO64_OK&&checkrow.entry.target==visible[i].entry.target);
 }
 assert(po134_visible_child(&z29.objects,sz,1,3,&checkrow)==PO64_END);
 assert(ex111_open(&q30.scope,&z29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&q30,&z29,prior29)==PO64_OK);
 uint8_t page[STY_EX_PAGE_BYTES];struct sty_explorer_row shown[STY_EX_PAGE_ROWS];unsigned shown_count=0;
 struct sty_ex_receipt shown_at;
 assert(ex112_submit(&q30,pid,16,65536,EX127_PAGE_OP,0,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,page,sizeof page)==PO64_OK);
 assert(sty_ex_page_decode(page,sizeof page,&shown_at,shown,STY_EX_PAGE_ROWS,&shown_count)&&shown_count==3&&shown[2].id==copied_root);
 assert(ex111_enter(&q30.scope,pid,16,65536,0)==PO64_DENIED); /* visible c, not raw staging directory */
 assert(ex111_enter(&q30.scope,pid,16,65536,2)==PO64_OK&&q30.scope.current==copied_root);
 assert(ex111_up(&q30.scope,pid,16,65536)==PO64_OK);
 struct po132_route proof={0};
 assert(po132_directory_route(&z29.objects,sz,1,partial_root+1,0,&proof)==PO64_DENIED&&!proof.depth);
 assert(po132_directory_route(&z29.objects,sz,1,detached_root,0,&proof)==PO64_DENIED&&!proof.depth);
 assert(po132_directory_route(&z29.objects,sz,1,copied_root+1,1,&proof)==PO64_OK&&proof.depth==3&&proof.ancestor==copied_root);
 assert(po134_stage_name(&partial_stage)&&po134_stage_name(&detached_stage));
 struct sd64_key ordinary=partial_stage;ordinary.name[27]='g';assert(!po134_stage_name(&ordinary));
 ex112_discard(&q30);
 puts("EXPLORER13134 HIDDEN STAGING PASS: raw cold evidence retained, visible page and navigation exclude incomplete roots");
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK&&grants()==0);
 puts("EXPLORER13132 CROSS TREE PASS: nested data, empty file, aggregate progress, cancel, source detach, cold absence and clone");
 /* Replacement uses real two-device queue and preserves existing target
  * on cancellation. IDs and original source must survive cold remount. */
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct sd64_key rkey=key('r'),wkey=key('w'),missing=key('y');
 struct po64_row oldr,oldw,source_row;
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_child_at(&a29.objects,sa,1,0,&source_row)==PO64_OK&&source_row.entry.target==2);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 p=(struct pattern){17,UINT64_MAX,0};
 assert(po64_create_file(&z29.objects,sz,&rkey,513,source,&p,&oldr)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 p=(struct pattern){19,UINT64_MAX,0};
 assert(po64_create_file(&z29.objects,sz,&wkey,513,source,&p,&oldw)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 uint64_t floor=z29.objects.pair.id_floor;
 wa=writes;wz=second_writes;
 assert(po131_cross_replace_begin(&j,&a29.objects,sa,&source_row,&z29.objects,sz,&missing)==PO64_STALE);
 assert(po131_cross_replace_begin(&j,&a29.objects,sa,&source_row,&z29.objects,sz,&target)==PO64_DENIED);
 assert(po131_cross_begin(&j,&a29.objects,sa,&source_row,&z29.objects,sz,&rkey)==PO64_DENIED);
 assert(writes==wa&&second_writes==wz);
 assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&q30,&a29,previous)==PO64_OK);
 assert(ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
 for(unsigned pass=0;pass<2;++pass){
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_COPY,0,loc,0,2,1,(const uint8_t *)"a",1));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active);
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode_replace(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,0,2,1,rkey.name,1,true));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&q30.paused);
  assert(ex112_pump(&q30)&&q30.cross.active&&q30.cross.file.replace&&!q30.cross.file.writer.create);
  assert(q30.cross.file.writer.file.id==oldr.entry.target&&q30.cross.file.writer.file.revision==2);
  wz=second_writes;assert(!ex112_pump(&q30)&&second_writes==wz);
  assert(ex131_pause(&q30,pid,16,65536,request,false)==PO64_OK);
  assert(ex112_pump(&q30)&&q30.cross.file.writer.offset==4096);
  if(!pass){
   assert(ex131_cancel(&q30,pid,16,65536,request)==PO64_OK&&ex112_pump(&q30));
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_CANCELLED);
   assert(po64_grant(&z29.objects,101,&rkey,oldr.entry.target,1,&token)==PO64_OK);
   p=(struct pattern){17,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==513);
   assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&request)==PO64_OK&&ex112_pump(&q30));
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  }else{
   while(q30.state==1)assert(ex112_pump(&q30));
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
   assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_DENIED);
  }
  assert(writes==wa&&z29.objects.pair.id_floor==floor);
 }
 /* Same-volume replacement through explicit COPY_FILE op. */
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 uint64_t ordinal=0;
 do{assert(po134_visible_child(&z29.objects,sz,1,ordinal,&source_row)==PO64_OK);if(source_row.entry.target==3)break;++ordinal;}while(ordinal<128);
 assert(source_row.entry.target==3&&source_row.bytes==8193&&source_row.revision==1);
 assert(po131_file_replace_begin(&z29.objects,sz,&source_row,&n,&q30.file)==PO64_DENIED);
 assert(po131_file_replace_begin(&z29.objects,sz,&source_row,&missing,&q30.file)==PO64_STALE);
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode_replace(packet,sizeof packet,STY_EX_COPY_FILE,0,loc,ordinal,3,1,wkey.name,1,false));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 assert(q30.file.writer.active&&q30.file.replace&&q30.file.writer.file.id==oldw.entry.target);
 while(q30.state==1)assert(ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
 assert(z29.objects.pair.id_floor==floor&&writes==wa);
 ex112_discard(&q30);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_grant(&a29.objects,101,&aa,2,1,&token)==PO64_OK);
 p=(struct pattern){73,UINT64_MAX,0};assert(po64_read(&a29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_grant(&z29.objects,101,&rkey,oldr.entry.target,2,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po64_grant(&z29.objects,101,&wkey,oldw.entry.target,2,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 /* Test a nested staging root and the reserved-name mutation gate after
  * the independent replacement cold checks, retaining all prior gates. */
 assert(pv64_close(&z29)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 assert(ex111_open(&q30.scope,&z29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_NEW_DIR,0,loc,0,0,0,partial_stage.name,partial_stage.length));
 wz=second_writes;
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_DENIED&&second_writes==wz);
 assert(ex119_edit(&q30.scope,pid,16,65536,EX119_DIRECTORY,0,0,0,0,partial_stage.name,partial_stage.length)==PO64_DENIED&&second_writes==wz);
 ex112_discard(&q30);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 struct po64_row trow;
 ordinal=0;do{assert(po134_visible_child(&z29.objects,sz,1,ordinal,&trow)==PO64_OK);if(trow.entry.target==copied_root)break;++ordinal;}while(ordinal<128);
 assert(trow.entry.target==copied_root);
 struct sd64_key nested={.parent=copied_root,.length=28,.name=".style-copy-"};
 uint64_t nested_id=z29.objects.pair.id_floor+1;static const char hex[]="0123456789abcdef";
 for(unsigned i=0;i<16;++i)nested.name[12+i]=(uint8_t)hex[(nested_id>>(60-4*i))&15u];
 assert(po64_mkdir(&z29.objects,sz,&nested,0)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
 struct po131_tree refused={0};
 wz=second_writes;
 assert(po131_tree_stream_begin(&z29.objects,sz,&trow,&missing,&refused)==PO64_DENIED&&!refused.active&&second_writes==wz);
 assert(po134_visible_children(&z29.objects,sz,copied_root,0,visible,PO64_PAGE_MAX,&visible_count)==PO64_OK&&visible_count==2);
 assert(po64_child_at(&z29.objects,sz,copied_root,0,&checkrow)==PO64_OK&&checkrow.entry.target==nested_id);
 /* Real cross-volume file CUT: independent writable mounts. Cancel
  * first; then commit destination and retire exactly the original file. */
 assert(pv64_close(&a29)==PO64_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 struct sd64_key move_src=key('m'),move_dst=key('y');
 struct po64_row move_row;uint64_t move_id=0;
 p=(struct pattern){91,UINT64_MAX,0};
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_create_file(&a29.objects,sa,&move_src,513,source,&p,&move_row)==PO64_OK);
 move_id=move_row.entry.target;
 for(unsigned pass=0;pass<2;++pass){
  assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
  assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
  assert(ex117_bind_volume(&q30,&a29,0)==PO64_OK&&ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
  ordinal=0;for(;;++ordinal){assert(ex111_row(&q30.scope,pid,16,65536,ordinal,&checkrow)==PO64_OK);if(checkrow.entry.target==move_id)break;}
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_MOVE,0,loc,ordinal,move_id,1,move_src.name,1));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active&&q30.cross_clip.op==EX131_MARK_MOVE);
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,ordinal,move_id,1,move_dst.name,1));
  wa=writes;
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30)&&q30.cross.active);
  if(!pass)assert(ex131_cancel(&q30,pid,16,65536,request)==PO64_OK);
  while(q30.state==1)assert(ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==(pass?PO64_OK:PO64_CANCELLED));
  assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_snapshot(&z29.objects,&sz)==PO64_OK);
  assert(po159_lookup(&a29.objects,sa,&move_src,&checkrow)==(pass?PO64_END:PO64_OK));
  assert(po159_lookup(&z29.objects,sz,&move_dst,&checkrow)==(pass?PO64_OK:PO64_END));
  if(!pass)assert(writes==wa);
  ex112_discard(&q30);
 }
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po159_lookup(&a29.objects,sa,&move_src,&checkrow)==PO64_END);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK&&po159_lookup(&z29.objects,sz,&move_dst,&checkrow)==PO64_OK&&checkrow.bytes==513);
 assert(po64_grant(&z29.objects,101,&move_dst,checkrow.entry.target,checkrow.revision,&token)==PO64_OK);
 p=(struct pattern){91,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==513);
 puts("EXPLORER162 CROSS MOVE PASS: cancel retains original, completed move verified after cold remount");
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct sd64_key fault_src={.parent=1,.length=10,.name="fault-move"},fault_dst=fault_src;
 p=(struct pattern){92,UINT64_MAX,0};
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_create_file(&a29.objects,sa,&fault_src,513,source,&p,&move_row)==PO64_OK);
 move_id=move_row.entry.target;
 assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
 assert(ex117_bind_volume(&q30,&a29,0)==PO64_OK&&ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
 ordinal=0;for(;;++ordinal){assert(ex111_row(&q30.scope,pid,16,65536,ordinal,&checkrow)==PO64_OK);if(checkrow.entry.target==move_id)break;}
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_MOVE,0,loc,ordinal,move_id,1,fault_src.name,fault_src.length));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
 assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,ordinal,move_id,1,fault_dst.name,fault_dst.length));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 while(!q30.file_staged){assert(q30.state==1&&q30.cross.active&&ex112_pump(&q30));}
 fail=writes+1; /* fail the very first source deletion write, not copy */
 assert(ex112_pump(&q30)&&q30.state==2);
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_UNCERTAIN&&writes==fail);
 fail=0;ex112_discard(&q30);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 /* A failed backend write quarantines that device generation. Simulate
  * a genuine cold re-admission, not just another filesystem mount. */
 assert(bs_detach(&b,ga)==BS_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(bs_attach(&b,&ba,&ga)==BS_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po159_lookup(&a29.objects,sa,&fault_src,&checkrow)==PO64_OK&&checkrow.entry.target==move_id);
 assert(po64_grant(&a29.objects,101,&fault_src,move_id,checkrow.revision,&token)==PO64_OK);
 p=(struct pattern){92,UINT64_MAX,0};assert(po64_read(&a29.objects,101,token,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK&&po159_lookup(&z29.objects,sz,&fault_dst,&checkrow)==PO64_OK&&checkrow.bytes==513);
 assert(po64_grant(&z29.objects,101,&fault_dst,checkrow.entry.target,checkrow.revision,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==513);
 puts("EXPLORER162 SOURCE FAILURE PASS: uncertain receipt and both exact copies after cold remount");
 /* Actual directory CUT uses the same durable cross-tree publication and
  * a single source-tree removal transaction. Source stays intact until
  * the destination's final name is visible. */
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct sd64_key move_tree={.parent=1,.length=10,.name="moved-tree"};
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po159_lookup(&a29.objects,sa,&srcdir,&checkrow)==PO64_OK);
 uint64_t tree_id=checkrow.entry.target;
 /* Before success, exercise CUT cancellation and a source-write failure
  * after the complete destination tree is published. Both must retain
  * the source tree, including its nonempty file and zero-byte sibling. */
 const struct sd64_key cancel_tree={.parent=1,.length=11,.name="cancel-tree"};
 const struct sd64_key fault_tree={.parent=1,.length=10,.name="fault-tree"};
 for(unsigned pass=0;pass<2;++pass){
  const struct sd64_key *dst=pass?&fault_tree:&cancel_tree;
  assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
  assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
  assert(ex117_bind_volume(&q30,&a29,0)==PO64_OK&&ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
  ordinal=0;for(;;++ordinal){assert(ex111_row(&q30.scope,pid,16,65536,ordinal,&checkrow)==PO64_OK);if(checkrow.entry.target==tree_id)break;}
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_MOVE,0,loc,ordinal,tree_id,0,srcdir.name,srcdir.length));
  assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active);
  assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
  assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
  loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,ordinal,tree_id,0,dst->name,dst->length));
  wa=writes;assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30)&&q30.tree.active);
  if(!pass){
   while(!q30.cross.active){assert(q30.state==1&&q30.tree.active&&ex112_pump(&q30));}
   assert(ex131_cancel(&q30,pid,16,65536,request)==PO64_OK&&ex112_pump(&q30));
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_CANCELLED&&writes==wa);
  }else{
   while(q30.tree.depth){assert(q30.state==1&&q30.tree.active&&writes==wa&&ex112_pump(&q30));}
   assert(q30.tree.active&&q30.tree.done==q30.tree.total&&!q30.cross.active&&writes==wa);
   fail=writes+1;
   assert(ex112_pump(&q30)&&q30.state==2);
   assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_UNCERTAIN&&writes==fail);
   fail=0;
  }
  ex112_discard(&q30);
  assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
  if(pass)assert(bs_detach(&b,ga)==BS_OK);
  memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
  if(pass)assert(bs_attach(&b,&ba,&ga)==BS_OK);
  assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
  assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
  assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po159_lookup(&a29.objects,sa,&srcdir,&checkrow)==PO64_OK&&checkrow.entry.target==tree_id);
  assert(po159_lookup(&a29.objects,sa,&data,&checkrow)==PO64_OK&&checkrow.bytes==8193);
  assert(po64_grant(&a29.objects,101,&data,checkrow.entry.target,checkrow.revision,&token)==PO64_OK);
  p=(struct pattern){91,UINT64_MAX,0};assert(po64_read(&a29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
  assert(po64_revoke(&a29.objects,101,token)==PO64_OK);
  assert(po159_lookup(&a29.objects,sa,&empty,&checkrow)==PO64_OK&&checkrow.bytes==0);
  assert(po64_snapshot(&z29.objects,&sz)==PO64_OK);
  if(!pass)assert(po159_lookup(&z29.objects,sz,dst,&checkrow)==PO64_END);
  else{
   assert(po159_lookup(&z29.objects,sz,dst,&checkrow)==PO64_OK&&checkrow.entry.kind==SD64_DIRECTORY);
   struct sd64_key nested_dst=childdir,empty_dst=empty; nested_dst.parent=empty_dst.parent=checkrow.entry.target;
   assert(po159_lookup(&z29.objects,sz,&empty_dst,&checkrow)==PO64_OK&&checkrow.bytes==0);
   assert(po159_lookup(&z29.objects,sz,&nested_dst,&checkrow)==PO64_OK&&checkrow.entry.kind==SD64_DIRECTORY);
   struct sd64_key file_dst=data;file_dst.parent=checkrow.entry.target;
   assert(po159_lookup(&z29.objects,sz,&file_dst,&checkrow)==PO64_OK&&checkrow.bytes==8193);
   assert(po64_grant(&z29.objects,101,&file_dst,checkrow.entry.target,checkrow.revision,&token)==PO64_OK);
   p=(struct pattern){91,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
   assert(po64_revoke(&z29.objects,101,token)==PO64_OK);
  }
 }
 puts("EXPLORER163 CROSS TREE FAILURE PASS: cancel and source-write failure preserve complete source");
 assert(ex111_open(&q30.scope,&a29.objects,&users30,pid,16,65536,1)==PO64_OK);
 assert(ex119_allow_edit(&q30.scope,pid,16,65536)==PO64_OK);
 assert(ex117_bind_volume(&q30,&a29,0)==PO64_OK&&ex131_admit_volume(&q30,&z29,0,1,true)==PO64_OK);
 ordinal=0;for(;;++ordinal){assert(ex111_row(&q30.scope,pid,16,65536,ordinal,&checkrow)==PO64_OK);if(checkrow.entry.target==tree_id)break;}
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_MARK_MOVE,0,loc,ordinal,tree_id,0,srcdir.name,srcdir.length));
 assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&q30.cross_clip.active);
 assert(ex112_submit(&q30,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&request)==PO64_OK&&ex112_pump(&q30));
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK);
 loc=(struct sty_ex_receipt){q30.scope.snapshot.mount,q30.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_CROSS_PASTE,0,loc,ordinal,tree_id,0,move_tree.name,move_tree.length));
 wa=writes;assert(ex120_submit_edit(&q30,pid,16,65536,packet,sizeof packet,&request)==PO64_OK&&ex112_pump(&q30)&&q30.tree.active);
 while(q30.state==1){assert(writes==wa);assert(ex112_pump(&q30));}
 assert(ex112_take(&q30,pid,16,65536,request,receipt,sizeof receipt)==PO64_OK&&writes>wa);
 ex112_discard(&q30);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);memcpy(second_disk,second_durable,sizeof second_disk);
 assert(pv64_mount(&a29,&b,ga,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,false,&w29,nodes29,128,runs29,0,128)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po159_lookup(&a29.objects,sa,&srcdir,&checkrow)==PO64_END);
 assert(po159_lookup(&a29.objects,sa,&fault_src,&checkrow)==PO64_OK);
 assert(po64_snapshot(&z29.objects,&sz)==PO64_OK&&po159_lookup(&z29.objects,sz,&move_tree,&checkrow)==PO64_OK);
 struct sd64_key moved_child=childdir;moved_child.parent=checkrow.entry.target;
 struct sd64_key moved_empty=empty;moved_empty.parent=checkrow.entry.target;
 assert(po159_lookup(&z29.objects,sz,&moved_empty,&checkrow)==PO64_OK&&checkrow.bytes==0);
 assert(po159_lookup(&z29.objects,sz,&moved_child,&checkrow)==PO64_OK);
 struct sd64_key moved_data=data;moved_data.parent=checkrow.entry.target;
 assert(po159_lookup(&z29.objects,sz,&moved_data,&checkrow)==PO64_OK&&checkrow.bytes==8193);
 assert(po64_grant(&z29.objects,101,&moved_data,checkrow.entry.target,checkrow.revision,&token)==PO64_OK);
 p=(struct pattern){91,UINT64_MAX,0};assert(po64_read(&z29.objects,101,token,sink,&p)==PO64_OK&&p.seen==8193);
 puts("EXPLORER163 CROSS TREE MOVE PASS: source removed only after complete destination, nested bytes cold");
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK&&grants()==0);
 puts("EXPLORER13134 RESERVED STAGING PASS: exact names blocked, nested incomplete copy refused without writes");
 puts("EXPLORER13133 REPLACE PASS: exact target, cross/local queue, cancel old bytes, stable ID, new revision, cold data");
}
/* Profile state on a real cold-remounted volume, with distinct owners. */
static void state153(void){
 memset(&b,0,sizeof b);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 writes=fail=0;uint64_t gen=0;
 struct bs_backend backend={0,1,N,true,false,rd,wr,fl};
 assert(bs_attach(&b,&backend,&gen)==BS_OK);
 provision29(gen,7,&w,nodes,current);
 struct pv64_geometry geom={0,N,D,I,1};
 assert(pv64_mount(&a29,&b,gen,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 struct po64_snapshot at;struct sd64_key profile=key('p');
 assert(po64_snapshot(&a29.objects,&at)==PO64_OK&&po64_mkdir(&a29.objects,at,&profile,0)==PO64_OK);
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime users;
 static struct ex112_queue queue;static uint8_t packet[EX153_STATE_BYTES],readback[EX153_STATE_BYTES];
 pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 uint32_t sid=0,pid=0;
 assert(usr_create(&users,1,&sid)==USR_OK&&usr_select(&users,sid)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&processes,&spec,&pid)==PR_OK&&usr_bind(&users,sid,pid,16)==USR_OK);
 assert(ex111_open(&queue.scope,&a29.objects,&users,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&queue,&a29,0)==PO64_OK&&ex153_bind_state(&queue,2)==PO64_OK);
 uint64_t id=0;unsigned before=writes;
 assert(ex153_submit_state(&queue,pid,17,65536,false,0,0,&id)==PO64_DENIED);
 assert(ex153_submit_state(&queue,pid,16,65536,false,0,0,&id)==PO64_OK&&writes==before);
 assert(ex112_pump(&queue)&&ex112_take(&queue,pid,16,65536,id,readback,sizeof readback)==PO64_END&&writes==before);
 memset(packet,0,sizeof packet);
 sty_put32(packet,UINT32_C(0x31535845));sty_put32(packet+4,1);sty_ex_put64(packet+8,1);sty_put32(packet+16,3);
 assert(!queue.scope.edit_allowed);
 assert(ex153_submit_state(&queue,pid,16,65536,true,packet,sizeof packet,&id)==PO64_OK&&writes==before);
 assert(ex112_pump(&queue)&&writes>before);
 uint8_t receipt[EX120_RECEIPT_BYTES];struct sty_ex_receipt decoded;
 assert(ex112_take(&queue,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK);
 assert(sty_ex_receipt_decode(receipt,sizeof receipt,&decoded)&&decoded.sequence==queue.scope.snapshot.sequence);
 assert(queue.state_id==3&&queue.state_revision==1);
 uint64_t old_mount=queue.state_mount;
 ex112_discard(&queue);assert(!queue.state_fs&&pv64_close(&a29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);
 assert(pv64_mount(&a29,&b,gen,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(ex111_open(&queue.scope,&a29.objects,&users,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&queue,&a29,0)==PO64_OK&&ex153_bind_state(&queue,2)==PO64_OK&&queue.state_mount!=old_mount);
 before=writes;
 assert(ex153_submit_state(&queue,pid,16,65536,false,0,0,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,readback,sizeof readback)==PO64_OK&&!memcmp(packet,readback,sizeof packet)&&writes==before);
 sty_put32(packet+16,1);
 assert(ex153_submit_state(&queue,pid,16,65536,true,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK&&queue.state_revision==2);
 assert(ex153_submit_state(&queue,pid,16,65536,false,0,0,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,readback,sizeof readback)==PO64_OK&&!memcmp(packet,readback,sizeof packet));
 before=writes;
 assert(usr_lock(&users)==USR_OK);
 assert(ex153_submit_state(&queue,pid,16,65536,true,packet,sizeof packet,&id)==PO64_DENIED&&writes==before);
 assert(usr_select(&users,sid)==USR_OK);
 assert(po64_snapshot(&a29.objects,&at)==PO64_OK);
 struct sd64_key k={.parent=2,.length=21,.name=".style-explorer-state"};
 struct po64_row row;
 assert(po64_child_at(&a29.objects,at,2,0,&row)==PO64_OK&&row.entry.target==3&&row.revision==2);
 assert(po64_change_file(&a29.objects,at,&row,0)==PO64_OK);
 assert(po64_snapshot(&a29.objects,&at)==PO64_OK);
 struct pattern p={11,UINT64_MAX,0};
 assert(po64_create_file(&a29.objects,at,&k,EX153_STATE_BYTES,source,&p,&row)==PO64_OK);
 assert(ex119_refresh(&queue.scope,pid,16,65536)==PO64_OK);
 before=writes;
 assert(ex153_submit_state(&queue,pid,16,65536,true,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE&&writes==before);
 assert(ex153_submit_state(&queue,pid,16,65536,false,0,0,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,readback,sizeof readback)==PO64_CORRUPT&&writes==before);
 assert(ex153_submit_state(&queue,pid,16,65536,true,packet,sizeof packet,&id)==PO64_DENIED);
 ex112_discard(&queue);assert(pv64_close(&a29)==PO64_OK&&grants()==0);
 puts("EXPLORER153 STATE PASS: atomic create/replace, cold mount, exact profile, lock, unrelated file refusal");
}
static bool image155_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;uint8_t head[54]={0};
 head[0]='B';head[1]='M';sty_put32(head+2,19254);sty_put32(head+10,54);sty_put32(head+14,40);
 sty_put32(head+18,80);sty_put32(head+22,80);head[26]=1;head[28]=24;
 for(size_t i=0;i<n;++i){
  uint64_t pos=at+i;
  if(pos<54)p[i]=head[pos];
  else{pos-=54;unsigned x=(unsigned)((pos%240)/3),y=79-(unsigned)(pos/240);
   p[i]=(uint8_t)(pos%3==0?17:pos%3==1?y:x);}
 }
 return true;
}
static void places154(void){
 memset(&b,0,sizeof b);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 writes=fail=0;uint64_t gen=0;struct bs_backend be={0,1,N,true,false,rd,wr,fl};
 assert(bs_attach(&b,&be,&gen)==BS_OK);provision29(gen,7,&w,nodes,current);
 struct pv64_geometry geom={0,N,D,I,1};
 assert(pv64_mount(&a29,&b,gen,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 struct po64_service *s=&a29.objects;struct po64_snapshot at;
 struct sd64_key u={.parent=1,.length=5,.name="Users"},p={.parent=2,.length=1,.name="1"};
 const char *names[]={"Документы","Проекты","Музыка","Изображения","Видео","Загрузки","Обновления"};
 assert(po64_snapshot(s,&at)==PO64_OK&&po64_mkdir(s,at,&u,0)==PO64_OK);
 assert(po64_snapshot(s,&at)==PO64_OK&&po64_mkdir(s,at,&p,0)==PO64_OK);
 for(unsigned i=0;i<7;++i){
  struct sd64_key key={.parent=i==6?1:3};key.length=(uint16_t)strlen(names[i]);memcpy(key.name,names[i],key.length);
  assert(po64_snapshot(s,&at)==PO64_OK&&po64_mkdir(s,at,&key,0)==PO64_OK);
 }
 struct sd64_key image_key={.parent=1,.length=10,.name="sample.bmp"};struct po64_row image_row;
 assert(po64_snapshot(s,&at)==PO64_OK&&po64_create_file(s,at,&image_key,19254,image155_source,0,&image_row)==PO64_OK);
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime users;
 static struct ex112_queue queue;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 uint32_t sid=0,pid=0;assert(usr_create(&users,1,&sid)==USR_OK&&usr_select(&users,sid)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&processes,&spec,&pid)==PR_OK&&usr_bind(&users,sid,pid,16)==USR_OK);
 assert(ex111_open(&queue.scope,s,&users,pid,16,65536,1)==PO64_OK&&ex117_bind_volume(&queue,&a29,0)==PO64_OK);
 uint64_t id=0;unsigned before=writes;
 assert(ex154_submit_places(&queue,pid,16,65536,&id)==PO64_DENIED);
 assert(ex153_bind_state(&queue,3)==PO64_OK&&ex154_bind_places(&queue,4)==PO64_DENIED&&ex154_bind_places(&queue,2)==PO64_OK);
 assert(ex154_submit_places(&queue,pid,17,65536,&id)==PO64_DENIED);
 assert(ex154_submit_places(&queue,pid,16,65536,&id)==PO64_OK&&ex112_pump(&queue));
 uint8_t wire[EX112_WIRE_BYTES];struct sty_ex_places got={0};
 assert(ex112_take(&queue,pid,16,65536,id,wire,sizeof wire)==PO64_OK&&sty_ex_places_decode(wire,sizeof wire,&got));
 assert(got.root==1&&got.container==2&&got.profile==3&&got.mount==queue.scope.snapshot.mount);
 for(unsigned i=0;i<7;++i)assert(got.ids[i]==4+i);
 wire[104]=1;assert(!sty_ex_places_decode(wire,sizeof wire,&got));wire[104]=0;
 uint8_t request[EX140_REQUEST_BYTES],result[EX151_PACKET_BYTES];struct sty_ex_image img;
 struct sty_ex_receipt loc={queue.scope.snapshot.mount,queue.scope.snapshot.sequence,1};
 struct po64_row row;uint64_t ordinal=0;
 assert(po64_snapshot(s,&at)==PO64_OK);
 for(;;++ordinal){assert(po64_child_at(s,at,1,ordinal,&row)==PO64_OK);if(row.entry.target==image_row.entry.target)break;}
 assert(sty_ex_image_encode(request,sizeof request,loc,ordinal,row.entry.target,row.revision));
 assert(ex140_submit_preview(&queue,pid,16,65536,request,sizeof request,&id)==PO64_OK);
 enum po64_status rc;
 do{(void)ex112_pump(&queue);rc=ex112_take(&queue,pid,16,65536,id,result,sizeof result);}while(rc==PO64_BUSY);
 assert(rc==PO64_OK&&sty_ex_image_decode(result,sizeof result,&img)&&img.width==80&&img.height==80&&img.file.count==1024);
 for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
  const uint8_t *rgb=result+40+1024+(y*32+x)*3;
  assert(rgb[0]==x*80/32&&rgb[1]==y*80/32&&rgb[2]==17);
 }
 assert(writes==before&&usr_lock(&users)==USR_OK&&ex154_submit_places(&queue,pid,16,65536,&id)==PO64_DENIED);
 ex112_discard(&queue);assert(!queue.state_container&&pv64_close(&a29)==PO64_OK&&grants()==0);
 puts("EXPLORER154 PLACES PASS: seven real profile directories, exact session, no new grants or writes");
 puts("EXPLORER155 IMAGE PASS: full verified 19254-byte BMP, 1024 exact RGB samples, no writes");
}
/* Exercise more than the former whole-system 256-object ceiling, then
 * cold remount using the same budgets as installed loader and runtime. */
enum { MANY_D=2+16*32,MANY_I=2+16*32,MANY_N=2+MANY_D+MANY_I+128,MANY_COUNT=300 };
static uint8_t many_disk[MANY_N][512];
static struct bs_service many_block;
static struct pg130_workspace many_work;
static struct pv64_volume many_volume;
static uint64_t many_reads;
static bool many_read(void *ctx,uint64_t at,uint8_t *p){(void)ctx;if(at>=MANY_N)return false;++many_reads;memcpy(p,many_disk[at],512);return true;}
static bool many_write(void *ctx,uint64_t at,const uint8_t *p){(void)ctx;if(at>=MANY_N)return false;memcpy(many_disk[at],p,512);return true;}
static bool many_flush(void *ctx){(void)ctx;return true;}
static struct sd64_key many_key(unsigned i){
 struct sd64_key key={.parent=1,.length=4,.name="d000"};
 key.name[1]=(uint8_t)('0'+i/100);key.name[2]=(uint8_t)('0'+i/10%10);key.name[3]=(uint8_t)('0'+i%10);
 return key;
}
static void capacity157(void){
 uint64_t gen=0;const struct bs_backend be={0,157,MANY_N,true,false,many_read,many_write,many_flush};
 struct pg130_workspace *workspace=&many_work;
 struct pv64_geometry g={0,MANY_N,MANY_D,MANY_I,1};
 struct pp64_layout layout={.owner=7,.dir_sectors=MANY_D,.inode_sectors=MANY_I,.data_sectors=128,.data_start=1};
 assert(PG130_NODES>256&&PG130_RUNS>256);
 assert(bs_attach(&many_block,&be,&gen)==BS_OK);
 assert(bs_grant_range(&many_block,gen,7,0,2,3,&layout.receipt)==BS_OK);
 assert(bs_grant_range(&many_block,gen,7,2,MANY_D,3,&layout.dir)==BS_OK);
 assert(bs_grant_range(&many_block,gen,7,2+MANY_D,MANY_I,3,&layout.inode)==BS_OK);
 assert(bs_grant_range(&many_block,gen,7,2+MANY_D+MANY_I,128,3,&layout.data)==BS_OK);
 struct pp64_pair initial;
 assert(dc64_provision(&many_block,7,layout.dir,MANY_D)==DC64_OK);
 assert(ir64_provision(&many_block,7,layout.inode,MANY_I,128,1)==IP64_OK);
 assert(pp64_provision_ids(&many_block,&layout,&workspace->work.pair,workspace->nodes,PG130_NODES,workspace->runs,PG130_RUNS,&initial)==PP64_OK);
 assert(bs_revoke_owner(&many_block,7)==BS_OK);
 assert(pv64_mount(&many_volume,&many_block,gen,8,&g,true,&workspace->work,workspace->nodes,PG130_NODES,workspace->runs,workspace->previous,PG130_RUNS)==PO64_OK);
 struct po64_service *fs=&many_volume.objects;
 struct po64_snapshot at;struct po64_row row;
 for(unsigned i=0;i<MANY_COUNT;++i){
  struct sd64_key key=many_key(i);
  assert(po64_snapshot(fs,&at)==PO64_OK&&po64_mkdir(fs,at,&key,0)==PO64_OK);
 }
 struct sd64_key file={.parent=1,.length=1,.name="z"};struct pattern p={42,UINT64_MAX,0};
 assert(po64_snapshot(fs,&at)==PO64_OK&&po64_create_file(fs,at,&file,513,source,&p,&row)==PO64_OK);
 uint64_t id=row.entry.target;
 uint64_t parent=2; /* d000; already one component below root */
 for(unsigned depth=1;depth<70;++depth){
  struct sd64_key key={.parent=parent,.length=1,.name="n"};
  assert(po64_snapshot(fs,&at)==PO64_OK&&po64_mkdir(fs,at,&key,0)==PO64_OK);
  assert(po64_snapshot(fs,&at)==PO64_OK&&po64_child_at(fs,at,parent,0,&row)==PO64_OK);
  parent=row.entry.target;
 }
 assert(pv64_close(&many_volume)==PO64_OK&&bs_detach(&many_block,gen)==BS_OK);
 assert(bs_attach(&many_block,&be,&gen)==BS_OK);
 assert(pv64_mount(&many_volume,&many_block,gen,8,&g,false,&workspace->work,workspace->nodes,PG130_NODES,workspace->runs,0,PG130_RUNS)==PO64_OK);
 assert(po64_snapshot(fs,&at)==PO64_OK);
 for(unsigned i=0;i<MANY_COUNT;++i){
  struct sd64_key key=many_key(i);
  assert(po64_child_at(fs,at,1,i,&row)==PO64_OK&&row.entry.kind==SD64_DIRECTORY&&sd64_compare(&key,&row.entry.key)==0);
 }
 assert(po64_child_at(fs,at,1,MANY_COUNT,&row)==PO64_OK&&row.entry.target==id&&row.bytes==513);
 assert(po64_child_at(fs,at,1,MANY_COUNT+1,&row)==PO64_END);
 /* Compare exactly the old page-scanning method against the new direct
  * lookup on the same cold mounted disk, excluding all earlier reads. */
 uint64_t before=many_reads;struct po64_row page[PO64_PAGE_MAX];
 for(uint64_t first=0;;){
  size_t n=0;assert(po64_children(fs,at,1,first,page,PO64_PAGE_MAX,&n)==PO64_OK);
  bool found=false;for(size_t i=0;i<n;++i)if(sd64_compare(&page[i].entry.key,&file)==0){row=page[i];found=true;break;}
  if(found)break;
  assert(n==PO64_PAGE_MAX);first+=n;
 }
 uint64_t scan_reads=many_reads-before;struct po64_row old=row;
 before=many_reads;
 assert(po159_lookup(fs,at,&file,&row)==PO64_OK&&row.entry.target==old.entry.target&&row.bytes==old.bytes&&row.revision==old.revision);
 uint64_t lookup_reads=many_reads-before;
 assert(lookup_reads&&scan_reads>lookup_reads*10);
 struct sd64_key absent={.parent=1,.length=1,.name="y"};
 assert(po159_lookup(fs,at,&absent,&row)==PO64_END&&row.entry.target==id);
 struct sd64_key bad_parent=file;bad_parent.parent=id;
 assert(po159_lookup(fs,at,&bad_parent,&row)==PO64_DENIED&&row.entry.target==id);
 struct po64_snapshot stale=at;++stale.sequence;
 assert(po159_lookup(fs,stale,&file,&row)==PO64_STALE&&row.entry.target==id);
 printf("STYLEFS159 LOOKUP PASS: scan=%llu sectors, direct=%llu sectors, missing/stale/invalid parent denied\\n",(unsigned long long)scan_reads,(unsigned long long)lookup_reads);
 uint64_t token=0;assert(po64_grant(fs,101,&file,id,1,&token)==PO64_OK);
 p=(struct pattern){42,UINT64_MAX,0};assert(po64_read(fs,101,token,sink,&p)==PO64_OK&&p.seen==513);
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime users;
 struct ex111_scope scope={0};uint32_t sid=0,pid=0;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 assert(usr_create(&users,1,&sid)==USR_OK&&usr_select(&users,sid)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&processes,&spec,&pid)==PR_OK&&usr_bind(&users,sid,pid,16)==USR_OK);
 assert(ex111_open(&scope,fs,&users,pid,16,65536,1)==PO64_OK);
 for(unsigned depth=0;depth<70;++depth)assert(ex111_enter(&scope,pid,16,65536,0)==PO64_OK);
 assert(scope.depth==71&&scope.current==parent);
 for(unsigned depth=0;depth<70;++depth)assert(ex111_up(&scope,pid,16,65536)==PO64_OK);
 assert(scope.depth==1&&ex111_up(&scope,pid,16,65536)==PO64_DENIED);
 ex111_close(&scope);
 static struct ex112_queue lookup_queue;
 assert(ex111_open(&lookup_queue.scope,fs,&users,pid,16,65536,1)==PO64_OK);
 uint8_t request[STY_EX_EDIT_BYTES],receipt[STY_EXPLORER_ROW_BYTES];
 struct sty_explorer_row found;uint64_t req=0;
 struct sty_ex_receipt loc={at.mount,at.sequence,1};
 assert(sty_ex_lookup_encode(request,sizeof request,loc,file.name,file.length));
 assert(ex160_submit_lookup(&lookup_queue,pid,17,65536,request,sizeof request,&req)==PO64_DENIED);
 request[319]=1;assert(ex160_submit_lookup(&lookup_queue,pid,16,65536,request,sizeof request,&req)==PO64_INVALID);request[319]=0;
 assert(ex160_submit_lookup(&lookup_queue,pid,16,65536,request,sizeof request,&req)==PO64_OK&&ex112_pump(&lookup_queue));
 assert(ex112_take(&lookup_queue,pid,16,65536,req,receipt,sizeof receipt)==PO64_OK&&sty_explorer_decode(receipt,sizeof receipt,&found)&&found.id==id&&found.bytes==513);
 assert(sty_ex_lookup_encode(request,sizeof request,loc,absent.name,absent.length));
 assert(ex160_submit_lookup(&lookup_queue,pid,16,65536,request,sizeof request,&req)==PO64_OK&&ex112_pump(&lookup_queue));
 assert(ex112_take(&lookup_queue,pid,16,65536,req,receipt,sizeof receipt)==PO64_END);
 loc.directory=2;assert(sty_ex_lookup_encode(request,sizeof request,loc,file.name,file.length));
 assert(ex160_submit_lookup(&lookup_queue,pid,16,65536,request,sizeof request,&req)==PO64_STALE);
 ex112_discard(&lookup_queue);
 puts("EXPLORER160 LOOKUP PASS: live scoped exact lookup, absent name, forged parent, malformed request and wrong owner");
 assert(pv64_close(&many_volume)==PO64_OK&&bs_detach(&many_block,gen)==BS_OK);
 puts("EXPLORER158 DEPTH PASS: 70 real nested folders after cold remount, exact return to root");
 puts("STYLEFS157 CAPACITY PASS: 300 directories + file, exact cold enumeration and bytes");
}
static void multi29(void){
 memset(&b,0,sizeof b);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 memset(second_disk,0,sizeof second_disk);memset(second_durable,0,sizeof second_durable);
 writes=fail=second_writes=0;
 uint64_t ga=0,gz=0;
 struct bs_backend ba={0,1,N,true,false,rd,wr,fl},bz={0,2,N,true,false,rd2,wr2,fl2};
 assert(bs_attach(&b,&ba,&ga)==BS_OK&&bs_attach(&b,&bz,&gz)==BS_OK&&ga!=gz);
 provision29(ga,7,&w,nodes,current);provision29(gz,9,&w29,nodes29,runs29);
 struct pv64_geometry geom={0,N,D,I,1};
 assert(pv64_mount(&a29,&b,ga,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(pv64_mount(&z29,&b,gz,10,&geom,true,&w29,nodes29,128,runs29,prior29,128)==PO64_OK);
 struct po64_snapshot sa,sz;
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK&&po64_snapshot(&z29.objects,&sz)==PO64_OK);
 assert(sa.mount==sz.mount&&sa.sequence==sz.sequence);
 struct sd64_key aa=key('a'),zz=key('z');struct po64_row made;
 struct pattern p={11,UINT64_MAX,0};
 assert(po64_create_file(&a29.objects,sa,&aa,513,source,&p,&made)==PO64_OK&&made.entry.target==2);
 p.seed=22;assert(po64_create_file(&z29.objects,sz,&zz,513,source,&p,&made)==PO64_OK&&made.entry.target==2);
 pr_init(&proc29);ws_init(&win29);
 assert(usr_init(&users29,&proc29,&win29)==USR_OK);
 uint32_t session=0,pid=0;
 assert(usr_create(&users29,111,&session)==USR_OK&&usr_select(&users29,session)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&proc29,&spec,&pid)==PR_OK&&usr_bind(&users29,session,pid,16)==USR_OK);
 assert(ex111_open(&q29.scope,&a29.objects,&users29,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&q29,&a29,0)==PO64_OK);
 assert(ex119_allow_edit(&q29.scope,pid,16,65536)==PO64_OK);
 assert(ex131_admit_volume(&q29,&z29,0,999,false)!=PO64_OK&&q29.volume_count==1);
 assert(ex131_admit_volume(&q29,&z29,0,1,false)==PO64_OK&&q29.volume_count==2);
 assert(ex131_admit_volume(&q29,&z29,0,1,true)==PO64_DENIED);
 uint64_t id=0;uint8_t wire[EX117_VOLUME_BYTES],receipt[EX120_RECEIPT_BYTES],packet[STY_EX_EDIT_BYTES];
 unsigned wa=writes,wz=second_writes;
 for(unsigned i=0;i<2;++i){
  assert(ex112_submit(&q29,pid,16,65536,4,i,&id)==PO64_OK&&ex112_pump(&q29));
  assert(ex112_take(&q29,pid,16,65536,id,wire,sizeof wire)==PO64_OK);
  struct sty_explorer_volume info;assert(sty_explorer_volume_decode(wire,sizeof wire,&info)&&info.volume_bytes==(uint64_t)N*512&&info.slots==2&&info.slot==i);
 }
 assert(ex112_submit(&q29,pid,16,65536,4,2,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,wire,sizeof wire)==PO64_END);
 assert(ex119_edit(&q29.scope,pid,16,65536,EX131_MARK_COPY,0,2,1,0,(const uint8_t *)"a",1)==PO64_OK);
 assert(ex112_submit(&q29,pid,17,65536,EX131_VOLUME_SELECT_OP,1,&id)==PO64_DENIED);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK);
 struct po64_row row;
 assert(q29.scope.fs==&z29.objects&&!q29.scope.clip_op&&!q29.scope.edit_allowed);
 assert(ex111_row(&q29.scope,pid,16,65536,0,&row)==PO64_OK&&row.entry.key.name[0]=='z');
 assert(ex119_edit(&q29.scope,pid,16,65536,EX119_FILE,0,0,0,0,(const uint8_t *)"x",1)==PO64_DENIED);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK&&q29.scope.edit_allowed);
 assert(writes==wa&&second_writes==wz);
 struct sty_ex_receipt loc={q29.scope.snapshot.mount,q29.scope.snapshot.sequence,1};
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_COPY_FILE,0,loc,0,2,1,(const uint8_t *)"c",1));
 assert(ex120_submit_edit(&q29,pid,16,65536,packet,sizeof packet,&id)==PO64_OK);
 assert(ex112_pump(&q29)&&q29.file.writer.active);
 assert(ex112_pump(&q29)&&q29.file_staged);
 wa=writes;assert(bs_detach(&b,ga)==BS_OK);
 assert(ex112_pump(&q29)&&!q29.file.writer.active&&!a29.objects.busy);
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE);
 assert(writes==wa&&second_writes==wz);
 assert(ex112_submit(&q29,pid,16,65536,4,0,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,wire,sizeof wire)==PO64_STALE);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK);
 assert(ex111_row(&q29.scope,pid,16,65536,0,&row)==PO64_OK&&row.entry.key.name[0]=='z');
 assert(pv64_close(&a29)==PO64_OK);
 memcpy(disk,durable,sizeof disk);uint64_t reconnect=0;
 assert(bs_attach(&b,&ba,&reconnect)==BS_OK&&reconnect!=ga);
 assert(pv64_mount(&a29,&b,reconnect,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE&&q29.scope.fs==&z29.objects);
 /* Explicit supervisor re-admission creates a new slot, not a restored
  * old ticket. Fresh policy may differ from the original edit grant. */
 assert(ex131_admit_volume(&q29,&a29,0,1,false)==PO64_OK&&q29.volume_count==3);
 assert(ex131_admit_volume(&q29,&a29,0,1,true)==PO64_DENIED);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,0,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE);
 assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,2,&id)==PO64_OK&&ex112_pump(&q29));
 assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK&&q29.scope.fs==&a29.objects&&!q29.scope.edit_allowed);
 assert(ex111_row(&q29.scope,pid,16,65536,0,&row)==PO64_OK&&row.entry.key.name[0]=='a');
 assert(ex119_edit(&q29.scope,pid,16,65536,EX119_FILE,0,0,0,0,(const uint8_t *)"x",1)==PO64_DENIED);
 assert(po64_snapshot(&a29.objects,&sa)==PO64_OK);
 assert(po64_child_at(&a29.objects,sa,1,0,&row)==PO64_OK&&row.entry.key.name[0]=='a');
 assert(po64_child_at(&a29.objects,sa,1,1,&row)==PO64_END);
 uint64_t grant=0;assert(po64_grant(&a29.objects,101,&aa,2,1,&grant)==PO64_OK);
 p=(struct pattern){11,UINT64_MAX,0};assert(po64_read(&a29.objects,101,grant,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_grant(&z29.objects,101,&zz,2,1,&grant)==PO64_OK);
 p=(struct pattern){22,UINT64_MAX,0};assert(po64_read(&z29.objects,101,grant,sink,&p)==PO64_OK&&p.seen==513);
 /* Reconnect the same service repeatedly. Old catalog selections cannot
  * access its new generation even when all historical slots are occupied. */
 for(unsigned cycle=0;cycle<9;++cycle){
  assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,1,&id)==PO64_OK&&ex112_pump(&q29));
  assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK);
  assert(pv64_close(&a29)==PO64_OK&&bs_detach(&b,reconnect)==BS_OK);
  assert(bs_attach(&b,&ba,&reconnect)==BS_OK);
  assert(pv64_mount(&a29,&b,reconnect,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK);
  uint64_t old=q29.volumes[2].mount;
  assert(ex131_admit_volume(&q29,&a29,0,1,false)==PO64_OK&&q29.volume_count==4);
  unsigned slot=cycle?2:3;uint8_t expected[8];
  sty_ex_put64(expected,old);
  assert(ex156_submit_select(&q29,pid,16,65536,slot,expected,sizeof expected,&id)==PO64_OK&&ex112_pump(&q29));
  assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE&&q29.scope.fs==&z29.objects);
  if(cycle){assert(ex112_submit(&q29,pid,16,65536,EX131_VOLUME_SELECT_OP,slot,&id)==PO64_OK&&ex112_pump(&q29));
   assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_STALE);}
  sty_ex_put64(expected,a29.objects.mount_id);
  assert(ex156_submit_select(&q29,pid,17,65536,slot,expected,sizeof expected,&id)==PO64_DENIED);
  assert(ex156_submit_select(&q29,pid,16,65536,slot,expected,sizeof expected,&id)==PO64_OK&&ex112_pump(&q29));
  assert(ex112_take(&q29,pid,16,65536,id,receipt,sizeof receipt)==PO64_OK&&q29.scope.fs==&a29.objects&&!q29.scope.edit_allowed);
  assert(ex111_row(&q29.scope,pid,16,65536,0,&row)==PO64_OK&&row.entry.key.name[0]=='a');
 }
 puts("EXPLORER156 RECONNECT PASS: nine repeated admissions, stale catalog rejected, no slot exhaustion");
 ex112_discard(&q29);assert(!q29.volume_count&&!q29.scope.active);
 assert(pv64_close(&a29)==PO64_OK&&pv64_close(&z29)==PO64_OK&&grants()==0);
 puts("EXPLORER13129 MULTI VOLUME PASS: independent devices, same local IDs, scoped select, detach cancellation, stale reattach refusal, cold bytes");
}
#endif
int main(void){
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
 struct pattern p={31,UINT64_MAX,0};
 assert(put('a',2,0,513,&p)==PP64_OK);reopen();check('a',2,1,513,31);
 uint64_t g=generation(),t=0,other=0;assert(g);
 struct pv64_geometry geom={0,N,D,I,1},bad=geom;
 assert(pv64_mount(&v,&b,g,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_DENIED&&grants()==4&&!v.attached);
 assert(bs_revoke_owner(&b,7)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D,I,BS_READ,&other)==BS_OK);
 assert(pv64_mount(&v,&b,g,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_DENIED&&grants()==1&&!v.attached);
 assert(bs_revoke(&b,7,other)==BS_OK);
 bad.start=UINT64_MAX;
 assert(pv64_mount(&v,&b,g,8,&bad,true,&w,nodes,128,current,previous,128)==PO64_INVALID&&grants()==0);
 unsigned before=writes;
 assert(pv64_mount(&v,&b,g,8,&geom,true,&w,nodes,128,current,previous,128)==PO64_OK&&grants()==4);
 struct sd64_key k=key('a');
#ifdef STYLEOS_EXPLORER_115_TEST
 struct ex115_volume_info info={0},saved={0};
 struct pv64_volume *list[]={&v};
 assert(ex115_volume_at(&b,list,1,0,&info)==PO64_OK);
 assert(info.device_generation==g&&info.mount==v.objects.mount_id&&info.sequence==v.objects.pair.sequence&&
        info.start_sector==0&&info.volume_bytes==(uint64_t)N*512&&info.device_bytes==(uint64_t)N*512&&info.writable);
 memcpy(&saved,&info,sizeof info);
 assert(ex115_volume_at(&b,list,1,1,&info)==PO64_END&&!memcmp(&info,&saved,sizeof info));
 assert(ex115_volume_at(&b,0,0,0,&info)==PO64_END&&!memcmp(&info,&saved,sizeof info));
 struct pv64_volume *dup[]={&v,&v};
 assert(ex115_volume_at(&b,dup,2,0,&info)==PO64_INVALID&&!memcmp(&info,&saved,sizeof info));
 assert(ex115_volume_info(&v,(struct ex115_volume_info *)&v)==PO64_INVALID);
 assert(writes==before);
#endif
#ifdef STYLEOS_EXPLORER_116_TEST
 struct po64_snapshot sp;
 struct sfs64_space free_space={0},saved_space={0};
 assert(po64_snapshot(&v.objects,&sp)==PO64_OK);
 assert(po116_space(&v.objects,sp,0,&free_space)==PO64_OK);
 assert(free_space.free_sectors==F-1-2);
 memcpy(&saved_space,&free_space,sizeof free_space);
 assert(po116_space(&v.objects,sp,previous,&free_space)==PO64_INVALID&&!memcmp(&saved_space,&free_space,sizeof free_space));
 assert(writes==before);
#endif
 assert(po64_grant_access(&v.objects,10,&k,2,1,PO64_READ|PO64_WRITE,&t)==PO64_OK);
 p.seen=0;assert(po64_read(&v.objects,10,t,reentry,&p)==PO64_OK&&p.seen==513);
 assert(writes==before);
 p.seed=55;assert(po64_write(&v.objects,10,t,513,source,&p)==PO64_OK);
#ifdef STYLEOS_EXPLORER_116_TEST
 assert(po116_space(&v.objects,sp,0,&free_space)==PO64_STALE&&!memcmp(&saved_space,&free_space,sizeof free_space));
 assert(po64_snapshot(&v.objects,&sp)==PO64_OK);
 unsigned after_write=writes;
 assert(po116_space(&v.objects,sp,0,&free_space)==PO64_OK);
 assert(free_space.free_sectors==F-1-4&&writes==after_write);
#endif
 assert(pv64_close(&v)==PO64_OK&&grants()==0);
 assert(pv64_close(&v)==PO64_OK);
 assert(pv64_mount(&v,&b,g,8,&geom,false,&w,nodes,128,current,0,128)==PO64_OK);
 assert(po64_grant(&v.objects,10,&k,2,2,&other)==PO64_OK&&other>t);
 p.seen=0;assert(po64_read(&v.objects,10,other,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_write(&v.objects,10,other,0,0,0)==PO64_DENIED);
#ifdef STYLEOS_EXPLORER_116_TEST
 assert(po64_snapshot(&v.objects,&sp)==PO64_OK);
 assert(po116_space(&v.objects,sp,0,&free_space)==PO64_INVALID);
 assert(po116_space(&v.objects,sp,current,&free_space)==PO64_INVALID);
 assert(po116_space(&v.objects,sp,previous,&free_space)==PO64_OK);
 assert(free_space.free_sectors==F-1-4&&writes==after_write);
#ifdef STYLEOS_EXPLORER_117_TEST
 uint8_t packet[EX117_VOLUME_BYTES],saved_packet[EX117_VOLUME_BYTES];
 struct sty_explorer_volume decoded={0};
 assert(ex117_volume_wire(&v,sp,previous,packet,sizeof packet)==PO64_OK);
 assert(sty_explorer_volume_decode(packet,sizeof packet,&decoded));
 assert(decoded.mount==sp.mount&&decoded.sequence==sp.sequence&&!decoded.writable&&
        decoded.volume_bytes==(uint64_t)N*512&&decoded.visible_block_bytes==(uint64_t)N*512&&
        decoded.free_bytes==(uint64_t)(F-1-4)*512&&decoded.largest_run_bytes==free_space.largest_run*512);
 memcpy(saved_packet,packet,sizeof packet);
 packet[56]=1;assert(!sty_explorer_volume_decode(packet,sizeof packet,&decoded));
 memcpy(packet,saved_packet,sizeof packet);
 assert(ex117_volume_wire(&v,sp,previous,packet,sizeof packet-1)==PO64_INVALID&&!memcmp(packet,saved_packet,sizeof packet));
 assert(writes==after_write);
 puts("EXPLORER117 real volume wire and SDK decoder PASS");
#endif
 memcpy(&saved_space,&free_space,sizeof free_space);
#endif
#ifdef STYLEOS_EXPLORER_115_TEST
 assert(ex115_volume_at(&b,list,1,0,&info)==PO64_OK&&!info.writable&&info.mount!=saved.mount);
 assert(info.sequence!=saved.sequence);
 memcpy(&saved,&info,sizeof info);
#endif
 assert(bs_detach(&b,g)==BS_OK);
#ifdef STYLEOS_EXPLORER_116_TEST
 assert(po116_space(&v.objects,sp,previous,&free_space)==PO64_STALE&&!memcmp(&saved_space,&free_space,sizeof free_space));
 puts("EXPLORER116 actual free sectors, retained snapshot protection, readonly and stale refusal PASS");
#endif
#ifdef STYLEOS_EXPLORER_115_TEST
 assert(ex115_volume_at(&b,list,1,0,&info)==PO64_STALE&&!memcmp(&info,&saved,sizeof info));
 puts("EXPLORER115 actual volume geometry, empty list, remount and detach PASS");
#endif
 assert(po64_read(&v.objects,10,other,sink,&p)==PO64_STALE);
 assert(pv64_close(&v)==PO64_OK&&grants()==0);
 puts("STYLEFS 38 MOUNTED VOLUME PASS: owned grants, partial rollback, persistent handles, readonly mount, detach");
#ifdef STYLEOS_EXPLORER_13129_TEST
 multi29();
 cross30();
 state153();
 places154();
 capacity157();
#endif
 return 0;
}
