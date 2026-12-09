#include <styleos/stylefs_paged_object64.h>
#ifdef STYLEOS_NATIVE_FILE_85_TEST
#include <styleos/native_file_85.h>
#include <styleos/native_file_abi.h>
#endif
#ifdef STYLEOS_EXPLORER_111_TEST
#include <styleos/explorer_scope_111.h>
#ifdef STYLEOS_EXPLORER_112_TEST
#include <styleos/explorer_queue_112.h>
#include <styleos/explorer_v1.h>
#endif
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef STYLEOS_DYNAMIC_FILE_114_TEST
#include <stdlib.h>
#endif
enum {D=2+16*8,I=2+16*8,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512];
static struct bs_service b;static struct pp64_layout l;
static struct pp64_stream_workspace w;
static struct dc64_node nodes[128];
static struct sfs64_run current[128],previous[128];
static struct pp64_pair pair;
static unsigned writes,fail,reads;
static unsigned flushes27;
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
static bool accept(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 (void)ctx;(void)at;(void)p;(void)n;return true;
}
static struct po64_service service;
static uint64_t token;
static bool reenter(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 assert(po64_revoke(&service,10,token)==PO64_BUSY);
 assert(po64_unmount(&service)==PO64_BUSY);
 return sink(ctx,at,p,n);
}
static bool cancel(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;(void)at;(void)p;(void)n;return false;}
static void read_only(void){
 assert(bs_revoke_owner(&b,7)==BS_OK);
 uint64_t g=0;
 for(unsigned i=0;i<BS_DEVICES;i++)if(b.devices[i].generation)g=b.devices[i].generation;
 assert(g);
 assert(bs_grant_range(&b,g,7,0,2,BS_READ,&l.receipt)==BS_OK);
 assert(bs_grant_range(&b,g,7,2,D,BS_READ,&l.dir)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D,I,BS_READ,&l.inode)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D+I,F,BS_READ,&l.data)==BS_OK);
}
static bool write_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 assert(po64_write(&service,10,token,0,0,0)==PO64_BUSY);
 assert(po64_unmount(&service)==PO64_BUSY);
 return source(ctx,at,p,n);
}
#ifdef STYLEOS_NATIVE_FILE_85_TEST
static struct nf85_service nf;
static struct pr_table procs;
static struct ws_service wins;
static struct usr_runtime users;
static void native_file85(void){
 pr_init(&procs);ws_init(&wins);
 assert(usr_init(&users,&procs,&wins)==USR_OK);
 uint32_t a=0,z=0,pid=0,peer=0;
 assert(usr_create(&users,111,&a)==USR_OK&&usr_create(&users,222,&z)==USR_OK);
 assert(usr_select(&users,a)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Editor"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,a,pid,16)==USR_OK);
 spec.scheduler_handle=32;spec.page_root=131072;
 assert(pr_admit(&procs,&spec,&peer)==PR_OK);
 /* The inactive user must refuse binding; explicitly select and return. */
 assert(usr_bind(&users,z,peer,32)==USR_DENIED);
 assert(usr_select(&users,z)==USR_OK);
 assert(usr_bind(&users,z,peer,32)==USR_OK);
 assert(usr_select(&users,a)==USR_OK);
 assert(nf85_start(&nf,&service,&users)==PO64_OK);
 struct sd64_key k=key('a');uint64_t grant=0,other=0;
 unsigned before=writes;
 assert(nf85_grant_read(&nf,pid,17,65536,&k,2,1,&grant)==PO64_DENIED&&!grant);
 assert(nf85_grant_read(&nf,pid,16,65536,&k,3,1,&grant)==PO64_DENIED&&!grant);
 assert(nf85_grant_read(&nf,pid,16,65536,&k,2,1,&grant)==PO64_OK&&grant);
 uint8_t data[514];memset(data,0x5a,sizeof data);size_t n=999;
 assert(nf85_read(&nf,pid,16,65536,grant,data,512,&n)==PO64_FULL&&n==999);
 assert(nf85_read(&nf,pid,16,65536,grant,nf.scratch,512,&n)==PO64_INVALID&&n==999);
 assert(nf85_read(&nf,pid,16,65536,grant,(uint8_t *)&n,sizeof n,&n)==PO64_INVALID&&n==999);
 assert(nf85_read(&nf,pid,16,65536,grant,(uint8_t *)&service,sizeof service<=NF85_READ_MAX?sizeof service:1,&n)==PO64_INVALID&&n==999);
 for(unsigned i=0;i<sizeof data;++i)assert(data[i]==0x5a);
 assert(nf85_read(&nf,pid,16,69632,grant,data,513,&n)==PO64_DENIED&&n==999);
 assert(nf85_read(&nf,pid,16,65536,grant,data,513,&n)==PO64_OK&&n==513);
 for(unsigned i=0;i<513;++i)assert(data[i]==byte(31,i));
 assert(data[513]==0x5a);
 for(unsigned i=0;i<NF85_READ_MAX;++i)assert(nf.scratch[i]==0);
 assert(usr_lock(&users)==USR_OK);
 assert(nf85_read(&nf,pid,16,65536,grant,data,513,&n)==PO64_DENIED);
 assert(nf85_reconcile(&nf)==0);
 assert(usr_select(&users,z)==USR_OK);
 assert(nf85_read(&nf,peer,32,131072,grant,data,513,&n)==PO64_DENIED);
 k=key('b');
 assert(nf85_grant_read(&nf,peer,32,131072,&k,3,1,&other)==PO64_OK&&other!=grant);
 assert(nf85_read(&nf,peer,32,131072,other,data,513,&n)==PO64_OK&&n==513);
 for(unsigned i=0;i<513;++i)assert(data[i]==byte(44,i));
 assert(nf85_close(&nf,peer,32,131072,grant)==PO64_DENIED);
 assert(nf85_close(&nf,peer,32,131072,other)==PO64_OK);
 assert(nf85_read(&nf,peer,32,131072,other,data,513,&n)==PO64_DENIED);
 assert(usr_select(&users,a)==USR_OK);
 assert(nf85_read(&nf,pid,16,65536,grant,data,513,&n)==PO64_OK);
 /* Revoked exact object grant is stale, never silently reissued. */
 assert(nf85_grant_read(&nf,pid,16,65536,&(struct sd64_key){.parent=1,.length=1,.name={'a'}},2,1,&other)==PO64_OK);
 assert(po64_revoke(&service,UINT64_C(0x8000000000000000)|pid,other)==PO64_OK);
 n=999;
 assert(nf85_read(&nf,pid,16,65536,other,data,513,&n)==PO64_STALE&&n==999);
 assert(nf85_reconcile(&nf)==1);
 assert(pr_transition(&procs,pid,16,PR_FAULTED)==PR_OK);
 assert(nf85_reconcile(&nf)==1&&nf85_reconcile(&nf)==0);
 assert(po64_read(&service,UINT64_C(0x8000000000000000)|pid,grant,accept,0)==PO64_DENIED);
 assert(writes==before);
 assert(nf85_grant_access(&nf,peer,32,131072,&k,3,1,PO64_WRITE,&other)==PO64_DENIED);
 puts("Native file 85: real StyleFS object, owner/session, bounded read and cleanup PASS");
}
#ifdef STYLEOS_NATIVE_FILE_86_TEST
static void native_file86(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0;
 struct pr_admission spec={PR_NATIVE_USER,0,48,196608,4096,"Writer"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK);
 assert(usr_select(&users,1)==USR_OK&&usr_bind(&users,1,pid,48)==USR_OK);
 struct sd64_key a=key('a'),h=key('h');
 uint64_t ro=0,rw=0,other=0;
 assert(nf85_grant_access(&nf,pid,48,196608,&a,4,1,0,&rw)==PO64_INVALID);
 assert(nf85_grant_read(&nf,pid,48,196608,&a,4,1,&ro)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,48,196608,&a,4,1,PO64_READ|PO64_WRITE,&rw)==PO64_OK);
 assert(nf85_grant_read(&nf,pid,48,196608,&h,5,1,&other)==PO64_OK);
 uint8_t data[513],out[514];
 for(unsigned i=0;i<sizeof data;++i)data[i]=byte(91,i);
 unsigned before=writes;
 assert(nf85_write(&nf,pid,48,196608,ro,data,sizeof data)==PO64_DENIED);
 assert(nf85_write(&nf,pid,48,200704,rw,data,sizeof data)==PO64_DENIED);
 assert(nf85_write(&nf,pid,48,196608,rw,data,NF85_READ_MAX+1)==PO64_INVALID);
 assert(nf85_write(&nf,pid,48,196608,rw,nf.scratch,1)==PO64_INVALID);
 assert(usr_lock(&users)==USR_OK);
 assert(nf85_write(&nf,pid,48,196608,rw,data,sizeof data)==PO64_DENIED);
 assert(writes==before);
 assert(usr_select(&users,1)==USR_OK);
 assert(nf85_write(&nf,pid,48,196608,rw,data,sizeof data)==PO64_OK);
 assert(writes>before);
 for(unsigned i=0;i<NF85_READ_MAX;++i)assert(!nf.scratch[i]);
 for(unsigned i=0;i<NF85_HANDLES;++i)assert(!nf.grants[i].token);
 size_t n=999;
 assert(nf85_read(&nf,pid,48,196608,other,out,sizeof out,&n)==PO64_DENIED&&n==999);
 assert(nf85_write(&nf,pid,48,196608,rw,data,sizeof data)==PO64_DENIED);
 assert(nf85_grant_read(&nf,pid,48,196608,&a,4,1,&ro)==PO64_STALE);
 assert(nf85_grant_access(&nf,pid,48,196608,&a,4,2,PO64_WRITE,&rw)==PO64_OK);
 assert(nf85_read(&nf,pid,48,196608,rw,out,sizeof out,&n)==PO64_DENIED&&n==999);
 assert(po64_unmount(&service)==PO64_OK);
 assert(nf85_reconcile(&nf)==1);
 reopen();check('a',4,2,513,91);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,48,196608,&a,4,2,PO64_READ|PO64_WRITE,&rw)==PO64_OK);
 memset(out,0x5a,sizeof out);
 assert(nf85_read(&nf,pid,48,196608,rw,out,sizeof out,&n)==PO64_OK&&n==513);
 assert(!memcmp(out,data,513)&&out[513]==0x5a);
 fail=writes+1;data[0]^=0xff;
 assert(nf85_write(&nf,pid,48,196608,rw,data,sizeof data)==PO64_UNCERTAIN&&!service.active);
 assert(nf85_reconcile(&nf)==0);
 for(unsigned i=0;i<NF85_READ_MAX;++i)assert(!nf.scratch[i]);
 reopen();check('a',4,2,513,91);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,48,196608,&a,4,2,PO64_WRITE,&rw)==PO64_OK);
 assert(nf85_write(&nf,pid,48,196608,rw,0,0)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();check('a',4,3,0,0);check('h',5,1,0,0);
 puts("Native file 86: authorized durable save, cold reopen, write failure recovery, empty file and revocation PASS");
}
#ifdef STYLEOS_NATIVE_FILE_87_TEST
struct stream_probe {uint32_t pid;uint64_t token,seen,stop;uint8_t seed;unsigned calls;};
static bool stream_probe_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct stream_probe *v=ctx;
 assert(p==nf.scratch&&n&&n<=NF85_READ_MAX&&at==v->seen);
 assert(nf85_close(&nf,v->pid,64,262144,v->token)==PO64_BUSY);
 if(at>=v->stop)return false;
 for(size_t i=0;i<n;++i)assert(p[i]==byte(v->seed,at+i));
 v->seen+=n;++v->calls;return true;
}
static bool stream_probe_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct stream_probe *v=ctx;
 assert(p==nf.scratch&&n&&n<=NF85_READ_MAX&&at==v->seen);
 assert(nf85_close(&nf,v->pid,64,262144,v->token)==PO64_BUSY);
 if(at>=v->stop)return false;
 for(size_t i=0;i<n;++i)p[i]=byte(v->seed,at+i);
 v->seen+=n;++v->calls;return true;
}
#ifdef STYLEOS_NATIVE_FILE_96_TEST
static struct pp96_reader cursor96;
static bool sink96(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 assert(po96_cancel(&service,&cursor96)==PO64_BUSY);
 assert(po64_unmount(&service)==PO64_BUSY);
 return sink(ctx,at,p,n);
}
static void clean96(void){
 const uint8_t *p=(const void *)&cursor96;
 for(size_t i=0;i<sizeof cursor96;++i)assert(!p[i]);
 assert(!service.busy&&!service.reader);
}
static void read96(void){
 const uint64_t bytes=SFS64_WINDOW_BYTES+17;
 struct sd64_key a=key('a'),h=key('h');
 uint64_t grant=0,empty=0;unsigned before=writes;
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant(&service,888,&a,4,4,&grant)==PO64_OK);
 assert(po64_grant(&service,888,&h,5,1,&empty)==PO64_OK);
 assert(po96_begin(&service,889,grant,&cursor96)==PO64_DENIED);
 assert(po96_begin(&service,888,grant,&cursor96)==PO64_OK);
 struct pp96_reader other={0};bool done=true;
 struct pattern v={123,UINT64_MAX,0};
 assert(po96_step(&service,&other,sink96,&v,&done)==PO64_DENIED);
 assert(po64_revoke(&service,888,grant)==PO64_BUSY);
 unsigned start=reads;
 assert(po96_step(&service,&cursor96,sink96,&v,&done)==PO64_OK&&!done);
 assert(reads-start==8&&v.seen==4096);
 assert(po96_cancel(&service,&cursor96)==PO64_CANCELLED);clean96();
 assert(po96_begin(&service,888,grant,&cursor96)==PO64_OK);
 v.seen=0;unsigned steps=0;
 do{
  start=reads;
  assert(po96_step(&service,&cursor96,sink96,&v,&done)==PO64_OK);
  assert(reads-start>0&&reads-start<=PP96_STEP_SECTORS);
  ++steps;
 }while(!done);
 assert(steps==9&&v.seen==bytes&&writes==before);clean96();
 assert(po96_begin(&service,888,empty,&cursor96)==PO64_OK);
 start=reads;v.seen=0;done=false;
 assert(po96_step(&service,&cursor96,sink96,&v,&done)==PO64_OK&&done&&!v.seen&&reads==start);clean96();
 assert(po96_begin(&service,888,grant,&cursor96)==PO64_OK);
 done=true;start=reads;
 assert(po96_step(&service,&cursor96,cancel,0,&done)==PO64_CANCELLED&&done&&reads-start==1);clean96();
 assert(po96_begin(&service,888,grant,&cursor96)==PO64_OK);
 struct sfs64_map map;struct sfs_extent64 extent;uint64_t local;size_t take;
 assert(sfs64_map_decode(cursor96.manifest,cursor96.map_bytes,l.data_sectors,l.data_start,&map));
 assert(sfs64_map_chunk(&map,0,1,&extent,&local,&take));
 disk[2+D+I+extent.first][0]^=1;
 enum po64_status rc;done=false;
 do{start=reads;rc=po96_step(&service,&cursor96,accept,0,&done);assert(reads-start<=8);}while(rc==PO64_OK&&!done);
 assert(rc==PO64_CORRUPT&&!done&&!service.active&&writes==before);clean96();
 reopen();check('a',4,4,bytes,123);
 puts("Native file 96: resumable 8-sector data read, exclusive cursor, cancel and CRC rejection PASS");
}
#endif
static void native_file87(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0;
 struct pr_admission spec={PR_NATIVE_USER,0,64,262144,4096,"Streamer"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,64)==USR_OK);
 struct sd64_key a=key('a'),h=key('h');uint64_t token=0,ro=0,completed=999;
 const uint64_t bytes=SFS64_WINDOW_BYTES+17;
 assert(nf85_grant_access(&nf,pid,64,262144,&a,4,3,PO64_READ|PO64_WRITE,&token)==PO64_OK);
 assert(nf85_grant_read(&nf,pid,64,262144,&h,5,1,&ro)==PO64_OK);
 struct stream_probe v={pid,token,0,UINT64_MAX,123,0};
 unsigned before=writes;
 assert(nf85_stream_write(&nf,pid,64,262144,ro,bytes,stream_probe_source,&v)==PO64_DENIED&&!v.calls);
 assert(nf85_stream_write(&nf,pid,64,266240,token,bytes,stream_probe_source,&v)==PO64_DENIED&&!v.calls);
 assert(writes==before);
 /* Cancel after a full underlying 32 KiB window has been staged. */
 v.stop=SFS64_WINDOW_BYTES;
 assert(nf85_stream_write(&nf,pid,64,262144,token,bytes,stream_probe_source,&v)==PO64_CANCELLED);
 assert(v.seen==SFS64_WINDOW_BYTES&&service.active);
 assert(nf85_stream_read(&nf,pid,64,262144,token,stream_probe_sink,&v,&completed)==PO64_OK&&completed==0);
 v=(struct stream_probe){pid,token,0,UINT64_MAX,123,0};
 assert(nf85_stream_write(&nf,pid,64,262144,token,bytes,stream_probe_source,&v)==PO64_OK);
 assert(v.seen==bytes&&v.calls==(bytes+NF85_READ_MAX-1)/NF85_READ_MAX);
 for(unsigned i=0;i<NF85_HANDLES;++i)assert(!nf.grants[i].token);
 for(unsigned i=0;i<NF85_READ_MAX;++i)assert(!nf.scratch[i]);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 check('a',4,4,bytes,123);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_read(&nf,pid,64,262144,&a,4,4,&token)==PO64_OK);
 v=(struct stream_probe){pid,token,0,NF85_READ_MAX,123,0};completed=999;
 assert(nf85_stream_read(&nf,pid,64,262144,token,stream_probe_sink,&v,&completed)==PO64_CANCELLED&&completed==999);
 assert(v.seen==NF85_READ_MAX);
 v=(struct stream_probe){pid,token,0,UINT64_MAX,123,0};
 assert(nf85_stream_read(&nf,pid,64,262144,token,stream_probe_sink,&v,&completed)==PO64_OK&&completed==bytes);
 assert(v.seen==bytes&&v.calls==(bytes+NF85_READ_MAX-1)/NF85_READ_MAX);
 for(unsigned i=0;i<NF85_READ_MAX;++i)assert(!nf.scratch[i]);
 assert(nf85_close(&nf,pid,64,262144,token)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);
 puts("Native file 87: 64-bit offsets, 4KiB chunks, multi-window streaming, cancellation and durable reopen PASS");
#ifdef STYLEOS_NATIVE_FILE_96_TEST
 read96();
#endif
}
#ifdef STYLEOS_NATIVE_FILE_89_TEST
static struct nf89_queue queue;
static void native_file89(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0,peer=0;
 struct pr_admission spec={PR_NATIVE_USER,0,80,327680,4096,"Queue"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,80)==USR_OK);
 spec.scheduler_handle=96;spec.page_root=393216;
 assert(pr_admit(&procs,&spec,&peer)==PR_OK&&usr_bind(&users,1,peer,96)==USR_OK);
 assert(nf89_start(&queue,&nf)==PO64_OK&&nf89_start(&queue,&nf)==PO64_INVALID);
 struct sd64_key a=key('a'),h=key('h');
 uint64_t token=0,other=0,request=0,second=0;
 assert(nf85_grant_access(&nf,pid,80,327680,&a,4,4,PO64_READ|PO64_WRITE,&token)==PO64_OK);
 assert(nf85_grant_read(&nf,peer,96,393216,&h,5,1,&other)==PO64_OK);
 uint8_t data[513],out[514];size_t n=999;enum po64_status result=PO64_INVALID;
 for(unsigned i=0;i<sizeof data;++i)data[i]=byte(77,i);
 memset(out,0x5a,sizeof out);unsigned before=writes;
 assert(nf89_submit(&queue,peer,96,393216,token,NF89_WRITE,data,sizeof data,&request)==PO64_DENIED&&!request);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_WRITE,data,sizeof data,&request)==PO64_OK&&request);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&second)==PO64_BUSY&&!second);
 assert(nf89_submit(&queue,peer,96,393216,other,NF89_READ,0,1,&second)==PO64_OK&&second>request);
 assert(writes==before);
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_BUSY&&n==999);
 assert(nf89_cancel(&queue,peer,96,393216,request)==PO64_DENIED);
 assert(nf89_cancel(&queue,pid,80,327680,request)==PO64_OK);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&n==0&&result==PO64_CANCELLED);
 assert(usr_lock(&users)==USR_OK&&!nf89_pump(&queue)&&writes==before);
 assert(usr_select(&users,1)==USR_OK&&nf89_pump(&queue));
 assert(nf89_take(&queue,peer,96,393216,second,out,sizeof out,&n,&result)==PO64_OK&&n==0&&result==PO64_OK);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_WRITE,data,sizeof data,&request)==PO64_OK);
 memset(data,0,sizeof data);
 assert(nf89_pump(&queue)&&writes>before);
 assert(nf89_cancel(&queue,pid,80,327680,request)==PO64_BUSY);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&n==0&&result==PO64_OK);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_DENIED);
 assert(nf85_grant_read(&nf,pid,80,327680,&a,4,5,&token)==PO64_OK);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf89_pump(&queue));
 assert(nf89_take(&queue,pid,80,327680,request,out,512,&n,&result)==PO64_FULL);
 assert(nf89_take(&queue,peer,96,393216,request,out,sizeof out,&n,&result)==PO64_DENIED);
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_OK&&n==513&&result==PO64_OK);
 for(unsigned i=0;i<513;++i)assert(out[i]==byte(77,i));
 assert(out[513]==0x5a);
#ifdef STYLEOS_NATIVE_FILE_90_TEST
 /* Revoke after successful I/O, before collection; no cached disclosure. */
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf89_pump(&queue));
 assert(nf85_close(&nf,pid,80,327680,token)==PO64_OK);
 memset(out,0x5a,sizeof out);n=999;
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_OK&&n==0&&result==PO64_STALE);
 for(unsigned i=0;i<sizeof out;++i)assert(out[i]==0x5a);
 assert(nf85_grant_read(&nf,pid,80,327680,&a,4,5,&token)==PO64_OK);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf85_close(&nf,pid,80,327680,token)==PO64_OK);
 assert(!nf89_pump(&queue));
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_OK&&n==0&&result==PO64_STALE);
 assert(nf85_grant_read(&nf,pid,80,327680,&a,4,5,&token)==PO64_OK);
 puts("Native file 90: revoked pending and completed reads disclose no data PASS");
#endif
#ifdef STYLEOS_NATIVE_FILE_93_TEST
 /* No access until the exact selected process receives its approval. */
 assert(nf85_close(&nf,pid,80,327680,token)==PO64_OK);
 token=999;before=writes;
 assert(nf93_receive(&nf,pid,80,327680,&token)==PO64_END&&token==999);
 assert(nf93_offer(&nf,pid,80,327680,&a,4,4,PO64_READ)==PO64_STALE);
 assert(nf93_offer(&nf,pid,80,327680,&a,4,5,PO64_READ)==PO64_OK);
 assert(nf93_offer(&nf,pid,80,327680,&h,5,1,PO64_READ)==PO64_BUSY);
 uint64_t pending=0;
 for(unsigned i=0;i<NF85_HANDLES;++i)if(nf.grants[i].pending_delivery)pending=nf.grants[i].token;
 assert(pending);
 assert(nf89_submit(&queue,pid,80,327680,pending,NF89_READ,0,513,&request)==PO64_DENIED);
 assert(nf93_receive(&nf,peer,96,393216,&token)==PO64_END&&token==999);
 assert(nf93_receive(&nf,pid,80,331776,&token)==PO64_DENIED&&token==999);
 assert(usr_lock(&users)==USR_OK);
 assert(nf93_receive(&nf,pid,80,327680,&token)==PO64_DENIED&&token==999);
 assert(usr_select(&users,1)==USR_OK);
 assert(nf93_receive(&nf,pid,80,327680,&token)==PO64_OK&&token==pending);
 assert(nf93_receive(&nf,pid,80,327680,&other)==PO64_END);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_WRITE,data,sizeof data,&request)==PO64_DENIED);
 assert(writes==before);
 /* Pending approval for a different owner vanishes on process fault. */
 assert(nf93_offer(&nf,peer,96,393216,&h,5,1,PO64_READ)==PO64_OK);
 assert(pr_transition(&procs,peer,96,PR_FAULTED)==PR_OK);
 assert(nf85_reconcile(&nf)==1);
 assert(nf93_receive(&nf,peer,96,393216,&other)==PO64_DENIED);
 puts("Native file 93: explicit one-shot grant receipt, pending denial, session and fault cleanup PASS");
#endif
#ifdef STYLEOS_NATIVE_FILE_95_TEST
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf95_wait(&queue,pid,80,327680,request)==PO64_BUSY);
 assert(nf95_wait(&queue,peer,96,393216,request)==PO64_DENIED);
 assert(usr_lock(&users)==USR_OK&&nf95_wait(&queue,pid,80,327680,request)==PO64_BUSY&&!nf89_pump(&queue));
 assert(usr_select(&users,1)==USR_OK&&nf89_pump(&queue));
 assert(nf95_wait(&queue,pid,80,327680,request)==PO64_OK);
 assert(usr_lock(&users)==USR_OK&&nf95_wait(&queue,pid,80,327680,request)==PO64_BUSY);
 assert(usr_select(&users,1)==USR_OK&&nf95_wait(&queue,pid,80,327680,request)==PO64_OK);
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_OK&&n==513&&result==PO64_OK);
 assert(nf95_wait(&queue,pid,80,327680,request)==PO64_DENIED);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf89_cancel(&queue,pid,80,327680,request)==PO64_OK);
 assert(nf95_wait(&queue,pid,80,327680,request)==PO64_OK);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_CANCELLED);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf85_close(&nf,pid,80,327680,token)==PO64_OK);
 assert(nf95_wait(&queue,pid,80,327680,request)==PO64_OK);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_STALE);
 assert(nf85_grant_read(&nf,pid,80,327680,&a,4,5,&token)==PO64_OK);
 puts("Native file 95: wait readiness, lock, cancellation and revocation PASS");
#endif
#ifdef STYLEOS_NATIVE_FILE_97_TEST
 /* Small-file read now spans metadata admission and data step. */
 n=999;memset(out,0x5a,sizeof out);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf97_pump(&queue)&&queue.read97_id==request&&service.busy);
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_BUSY&&n==999);
 assert(nf89_cancel(&queue,peer,96,393216,request)==PO64_DENIED);
 assert(usr_lock(&users)==USR_OK);
 assert(nf97_reconcile(&queue)==1&&!queue.read97_id&&!service.busy);
 assert(!nf97_pump(&queue));
 assert(usr_select(&users,1)==USR_OK&&nf97_pump(&queue)&&service.busy);
 unsigned read_before=reads;
 assert(nf97_pump(&queue)&&reads-read_before==2&&!service.busy);
 assert(nf89_take(&queue,pid,80,327680,request,out,sizeof out,&n,&result)==PO64_OK&&n==513&&result==PO64_OK);
 for(unsigned i=0;i<513;++i)assert(out[i]==byte(77,i));
 assert(out[513]==0x5a);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,512,&request)==PO64_OK);
 assert(nf97_pump(&queue)&&!service.busy&&!queue.read97_id);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_FULL);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf97_pump(&queue)&&service.busy);
 assert(nf89_cancel(&queue,pid,80,327680,request)==PO64_OK&&!service.busy);
 assert(nf89_take(&queue,pid,80,327680,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_CANCELLED);
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf97_pump(&queue)&&service.busy);
 assert(pr_transition(&procs,pid,80,PR_FAULTED)==PR_OK);
 assert(nf97_reconcile(&queue)==1&&!queue.read97_id&&!service.busy);
 assert(nf85_reconcile(&nf)==1);
 for(unsigned i=0;i<NF89_SLOTS;++i){
  const uint8_t *p=(const void *)&queue.slots[i];
  for(size_t j=0;j<sizeof queue.slots[i];++j)assert(!p[j]);
 }
 const uint8_t *cp=(const void *)&queue.read97;
 for(size_t i=0;i<sizeof queue.read97;++i)assert(!cp[i]);
 puts("Native file 97: queued metadata/data steps, lock restart, size refusal, cancel and fault cleanup PASS");
#else
 assert(nf89_submit(&queue,pid,80,327680,token,NF89_READ,0,513,&request)==PO64_OK);
 assert(nf89_pump(&queue));
 assert(pr_transition(&procs,pid,80,PR_FAULTED)==PR_OK);
 assert(nf89_reconcile(&queue)==1&&nf89_reconcile(&queue)==0);
 for(unsigned i=0;i<NF89_SLOTS;++i){
  const uint8_t *p=(const void *)&queue.slots[i];
  for(size_t j=0;j<sizeof queue.slots[i];++j)assert(!p[j]);
 }
 assert(nf85_reconcile(&nf)==1);
#endif
 assert(po64_unmount(&service)==PO64_OK);reopen();
 check('a',4,5,513,77);check('h',5,1,0,0);
 puts("Native file 89: deferred immutable requests, owner isolation, cancellation, completion and cleanup PASS");
}
#endif
#endif
#endif
#endif
#ifdef STYLEOS_NATIVE_FILE_98_TEST
static struct pp98_writer writer98;
static bool source98(void *ctx,uint64_t at,uint8_t *p,size_t n){
 assert(po98_cancel(&service,&writer98)==PO64_BUSY);
 assert(po64_unmount(&service)==PO64_BUSY);
 return source(ctx,at,p,n);
}
static void clean98(void){
 const uint8_t *p=(const void *)&writer98;
 for(size_t i=0;i<sizeof writer98;++i)assert(!p[i]);
 assert(!service.busy&&!service.writer);
}
static void write98(void){
 struct sd64_key a=key('a'),h=key('h');
 uint64_t grant=0,ro=0,bytes=SFS64_WINDOW_BYTES+17;
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant_access(&service,999,&a,4,5,PO64_READ|PO64_WRITE,&grant)==PO64_OK);
 assert(po64_grant(&service,999,&h,5,1,&ro)==PO64_OK);
 assert(po98_begin(&service,999,ro,bytes,&writer98)==PO64_DENIED);
 assert(po98_begin(&service,998,grant,bytes,&writer98)==PO64_DENIED);
 assert(po98_begin(&service,999,grant,bytes,&writer98)==PO64_OK);
 struct pp98_writer wrong={0};bool done=true;
 struct pattern v={201,UINT64_MAX,0};
 assert(po98_step(&service,&wrong,source98,&v,&done)==PO64_DENIED);
 assert(po98_commit(&service,&writer98)==PO64_INVALID);
 unsigned start=writes,read_start=reads;
 assert(po98_step(&service,&writer98,source98,&v,&done)==PO64_OK&&!done);
 assert(writes-start==8&&reads-read_start<=16&&writer98.offset==4096);
 assert(po64_revoke(&service,999,grant)==PO64_BUSY);
 assert(po98_cancel(&service,&writer98)==PO64_CANCELLED);clean98();
 assert(po64_unmount(&service)==PO64_OK);reopen();
 check('a',4,5,513,77);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant_access(&service,999,&a,4,5,PO64_WRITE,&grant)==PO64_OK);
 assert(po98_begin(&service,999,grant,bytes,&writer98)==PO64_OK);
 fail=writes+1;done=true;
 assert(po98_step(&service,&writer98,source98,&v,&done)==PO64_UNCERTAIN&&done&&!service.active);
 clean98();reopen();check('a',4,5,513,77);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant_access(&service,999,&a,4,5,PO64_WRITE,&grant)==PO64_OK);
 assert(po98_begin(&service,999,grant,bytes,&writer98)==PO64_OK);
 unsigned steps=0;
 do{
  start=writes;read_start=reads;
  assert(po98_step(&service,&writer98,source98,&v,&done)==PO64_OK);
  assert(writes-start>0&&writes-start<=8&&reads-read_start<=16);
  ++steps;
 }while(!done);
 assert(steps==9&&writer98.offset==bytes&&service.pair.sequence==writer98.pair.sequence);
 assert(po98_commit(&service,&writer98)==PO64_OK);clean98();
 assert(po64_write(&service,999,grant,0,0,0)==PO64_DENIED);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 check('a',4,6,bytes,201);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant_access(&service,999,&a,4,6,PO64_WRITE,&grant)==PO64_OK);
 assert(po98_begin(&service,999,grant,0,&writer98)==PO64_OK);
 start=writes;done=false;
 assert(po98_step(&service,&writer98,0,0,&done)==PO64_OK&&done&&writes==start);
 assert(po98_commit(&service,&writer98)==PO64_OK);clean98();
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,7,0,0);check('h',5,1,0,0);
 puts("Native file 98: bounded staged write, cancellation, uncertain recovery, durable commit and empty replacement PASS");
}
#ifdef STYLEOS_NATIVE_FILE_99_TEST
static void write99(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0;
 struct pr_admission spec={PR_NATIVE_USER,0,112,458752,4096,"Writer99"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,112)==USR_OK);
 struct sd64_key a=key('a');
 uint64_t grant=0,request=0;
 assert(nf85_grant_access(&nf,pid,112,458752,&a,4,7,PO64_READ|PO64_WRITE,&grant)==PO64_OK);
 uint8_t data[513];for(unsigned i=0;i<sizeof data;++i)data[i]=byte(55,i);
 size_t n=999;enum po64_status result=PO64_INVALID;
 assert(nf89_submit(&queue,pid,112,458752,grant,NF89_WRITE,data,sizeof data,&request)==PO64_OK);
 assert(nf99_pump(&queue)&&service.busy&&queue.write99_id==request);
 unsigned before=writes,read_before=reads;
 assert(nf99_pump(&queue)&&queue.write99_staged&&writes-before==2);
 assert(nf89_take(&queue,pid,112,458752,request,0,0,&n,&result)==PO64_BUSY&&n==999);
 before=writes;read_before=reads;
 assert(nf89_cancel(&queue,pid,112,458752,request)==PO64_OK&&queue.write99_cancel);
 assert(writes==before&&reads==read_before&&service.busy);
 assert(nf99_pump(&queue)&&!service.busy&&!queue.write99_id);
 assert(nf89_take(&queue,pid,112,458752,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_CANCELLED);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,7,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,112,458752,&a,4,7,PO64_WRITE,&grant)==PO64_OK);
 assert(nf89_submit(&queue,pid,112,458752,grant,NF89_WRITE,data,sizeof data,&request)==PO64_OK);
 assert(nf99_pump(&queue)&&service.busy);
 assert(usr_lock(&users)==USR_OK&&nf99_reconcile(&queue)==1&&!service.busy);
 assert(usr_select(&users,1)==USR_OK);
 assert(nf89_take(&queue,pid,112,458752,request,0,0,&n,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(nf89_submit(&queue,pid,112,458752,grant,NF89_WRITE,data,sizeof data,&request)==PO64_OK);
 memset(data,0,sizeof data);
 uint64_t sequence=service.pair.sequence;
 assert(nf99_pump(&queue)&&service.busy);
 before=writes;
 assert(nf99_pump(&queue)&&queue.write99_staged&&writes-before==2&&service.pair.sequence==sequence);
 assert(nf95_wait(&queue,pid,112,458752,request)==PO64_BUSY);
 assert(nf99_pump(&queue)&&!service.busy&&service.pair.sequence>sequence);
 assert(nf95_wait(&queue,pid,112,458752,request)==PO64_OK);
 assert(nf89_take(&queue,pid,112,458752,request,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_OK);
 assert(nf89_submit(&queue,pid,112,458752,grant,NF89_WRITE,data,sizeof data,&request)==PO64_STALE);
 assert(nf85_grant_access(&nf,pid,112,458752,&a,4,8,PO64_WRITE,&grant)==PO64_OK);
 assert(nf89_submit(&queue,pid,112,458752,grant,NF89_WRITE,data,sizeof data,&request)==PO64_OK);
 assert(nf99_pump(&queue)&&service.busy);
 assert(pr_transition(&procs,pid,112,PR_FAULTED)==PR_OK);
 assert(nf99_reconcile(&queue)==1&&!service.busy&&!queue.write99_id);
 assert(nf85_reconcile(&nf)==1);
 const uint8_t *p=(const void *)&queue.write99;
 for(size_t i=0;i<sizeof queue.write99;++i)assert(!p[i]);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,8,513,55);check('h',5,1,0,0);
 puts("Native file 99: queued staged save, deferred cancellation, lock, fault and durable publication PASS");
}
#ifdef STYLEOS_NATIVE_FILE_100_TEST
static struct nf100_stream stream100;
static void write100(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0,peer=0;
 struct pr_admission spec={PR_NATIVE_USER,0,128,524288,4096,"Stream100"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,128)==USR_OK);
 spec.scheduler_handle=144;spec.page_root=589824;
 assert(pr_admit(&procs,&spec,&peer)==PR_OK&&usr_bind(&users,1,peer,144)==USR_OK);
 struct sd64_key a=key('a');uint64_t grant=0,id=0,old=0;
 const uint64_t total=SFS64_WINDOW_BYTES+17;
 uint8_t data[NF85_READ_MAX];enum po64_status result=PO64_INVALID;
 assert(nf100_start(&stream100,&nf)==PO64_OK&&nf100_start(&stream100,&nf)==PO64_INVALID);
 assert(nf85_grant_access(&nf,pid,128,524288,&a,4,8,PO64_WRITE,&grant)==PO64_OK);
 unsigned before=writes,rd_before=reads;
 assert(nf100_open(&stream100,peer,144,589824,grant,total,&id)==PO64_DENIED&&!id);
 assert(nf100_open(&stream100,pid,128,524288,grant,total,&id)==PO64_OK&&id);
 assert(writes==before&&reads==rd_before);
 assert(nf100_finish(&stream100,pid,128,524288,id)==PO64_BUSY);
 assert(nf100_pump(&stream100)&&stream100.state==NF100_NEED&&service.busy);
 for(unsigned i=1;i<NF100_IDLE_LIMIT;++i)assert(!nf100_pump(&stream100));
 assert(nf100_pump(&stream100)&&!service.busy&&stream100.state==NF100_DONE);
 assert(nf100_result(&stream100,pid,128,524288,id,&result)==PO64_OK&&result==PO64_CANCELLED);
 old=id;
 assert(nf100_open(&stream100,pid,128,524288,grant,total,&id)==PO64_OK&&id>old);
 assert(nf100_pump(&stream100));
 assert(nf100_feed(&stream100,pid,128,524288,id,1,data,sizeof data)==PO64_INVALID);
 assert(nf100_feed(&stream100,peer,144,589824,id,0,data,sizeof data)==PO64_DENIED);
 assert(nf100_feed(&stream100,pid,128,524288,old,0,data,sizeof data)==PO64_DENIED);
 assert(nf100_feed(&stream100,pid,128,524288,id,0,data,sizeof data-1)==PO64_INVALID);
 for(unsigned i=0;i<sizeof data;++i)data[i]=byte(88,i);
 before=writes;rd_before=reads;
 assert(nf100_feed(&stream100,pid,128,524288,id,0,data,sizeof data)==PO64_OK);
 assert(writes==before&&reads==rd_before);
 assert(nf100_pump(&stream100)&&stream100.offset==4096&&writes-before==8);
 assert(usr_lock(&users)==USR_OK&&nf100_pump(&stream100)&&!service.busy);
 assert(usr_select(&users,1)==USR_OK);
 assert(nf100_result(&stream100,pid,128,524288,id,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,8,513,55);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,128,524288,&a,4,8,PO64_WRITE,&grant)==PO64_OK);
 assert(nf100_open(&stream100,pid,128,524288,grant,total,&id)==PO64_OK);
 assert(nf100_pump(&stream100));
 uint64_t sequence=service.pair.sequence;
 for(uint64_t at=0;at<total;){
  size_t n=total-at>sizeof data?sizeof data:(size_t)(total-at);
  for(size_t i=0;i<n;++i)data[i]=byte(88,at+i);
  before=writes;rd_before=reads;
  assert(nf100_feed(&stream100,pid,128,524288,id,at,data,n)==PO64_OK);
  memset(data,0,sizeof data);
  assert(writes==before&&reads==rd_before);
  assert(nf100_pump(&stream100)&&writes-before>0&&writes-before<=8&&stream100.offset==at+n);
  assert(service.pair.sequence==sequence);
  for(unsigned i=0;i<sizeof stream100.data;++i)assert(!stream100.data[i]);
  at+=n;
 }
 assert(stream100.state==NF100_STAGED&&service.busy);
 assert(nf100_result(&stream100,pid,128,524288,id,&result)==PO64_BUSY);
 before=writes;rd_before=reads;
 assert(nf100_finish(&stream100,pid,128,524288,id)==PO64_OK&&writes==before&&reads==rd_before);
 assert(nf100_pump(&stream100)&&!service.busy&&service.pair.sequence>sequence);
 assert(nf100_result(&stream100,pid,128,524288,id,&result)==PO64_OK&&result==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,9,total,88);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,128,524288,&a,4,9,PO64_WRITE,&grant)==PO64_OK);
 assert(nf100_open(&stream100,pid,128,524288,grant,0,&id)==PO64_OK);
 assert(nf100_pump(&stream100)&&stream100.state==NF100_STAGED);
 assert(nf100_finish(&stream100,pid,128,524288,id)==PO64_OK);
 assert(nf100_cancel(&stream100,pid,128,524288,id)==PO64_OK);
 assert(nf100_pump(&stream100)&&!service.busy);
 assert(nf100_result(&stream100,pid,128,524288,id,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(nf100_open(&stream100,pid,128,524288,grant,total,&id)==PO64_OK);
 assert(nf100_pump(&stream100)&&service.busy);
 assert(pr_transition(&procs,pid,128,PR_FAULTED)==PR_OK);
 assert(nf100_pump(&stream100)&&stream100.state==NF100_IDLE&&!service.busy);
 assert(nf85_reconcile(&nf)==1);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,9,total,88);
 puts("Native file 100: bounded write stream, explicit commit, idle cancel, lock and owner cleanup PASS");
}
#ifdef STYLEOS_NATIVE_FILE_101_TEST
static struct nf101_stream read101;
static void stream_read101(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0,peer=0;
 struct pr_admission spec={PR_NATIVE_USER,0,160,655360,4096,"Reader101"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,160)==USR_OK);
 spec.scheduler_handle=176;spec.page_root=720896;
 assert(pr_admit(&procs,&spec,&peer)==PR_OK&&usr_bind(&users,1,peer,176)==USR_OK);
 struct sd64_key a=key('a'),h=key('h');
 uint64_t grant=0,empty=0,id=0,old=0;
 const uint64_t total=SFS64_WINDOW_BYTES+17;
 uint8_t data[NF85_READ_MAX];size_t n=999;enum po64_status result=PO64_INVALID;
 assert(nf101_start(&read101,&nf)==PO64_OK&&nf101_start(&read101,&nf)==PO64_INVALID);
 assert(nf85_grant_read(&nf,pid,160,655360,&a,4,9,&grant)==PO64_OK);
 assert(nf85_grant_read(&nf,pid,160,655360,&h,5,1,&empty)==PO64_OK);
 unsigned before=writes,rd_before=reads;
 assert(nf101_open(&read101,peer,176,720896,grant,&id)==PO64_DENIED&&!id);
 assert(nf101_open(&read101,pid,160,655360,grant,&id)==PO64_OK&&id);
 assert(writes==before&&reads==rd_before);
 assert(nf101_pump(&read101)&&read101.state==NF101_PULL);
 rd_before=reads;
 assert(nf101_pump(&read101)&&read101.state==NF101_READY&&reads-rd_before==8);
 for(unsigned i=1;i<NF100_IDLE_LIMIT;++i)assert(!nf101_pump(&read101));
 assert(nf101_pump(&read101)&&!service.busy);
 assert(nf101_result(&read101,pid,160,655360,id,&result)==PO64_OK&&result==PO64_CANCELLED);
 old=id;
 assert(nf101_open(&read101,pid,160,655360,grant,&id)==PO64_OK&&id>old);
 assert(nf101_pump(&read101)&&nf101_pump(&read101));
 assert(nf101_take(&read101,peer,176,720896,id,0,data,sizeof data,&n)==PO64_DENIED&&n==999);
 assert(nf101_take(&read101,pid,160,655360,old,0,data,sizeof data,&n)==PO64_DENIED&&n==999);
 assert(nf101_take(&read101,pid,160,655360,id,1,data,sizeof data,&n)==PO64_INVALID&&n==999);
 assert(nf101_take(&read101,pid,160,655360,id,0,data,sizeof data-1,&n)==PO64_FULL&&n==999);
 assert(usr_lock(&users)==USR_OK&&nf101_pump(&read101)&&!service.busy);
 assert(usr_select(&users,1)==USR_OK);
 assert(nf101_result(&read101,pid,160,655360,id,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(nf101_open(&read101,pid,160,655360,grant,&id)==PO64_OK);
 assert(nf101_pump(&read101));
 for(uint64_t at=0;at<total;){
  rd_before=reads;
  assert(nf101_pump(&read101)&&reads-rd_before>0&&reads-rd_before<=8);
  assert(read101.state==NF101_READY&&read101.verified==(total-at<=sizeof data));
  rd_before=reads;
  assert(nf101_take(&read101,pid,160,655360,id,at,data,sizeof data,&n)==PO64_OK);
  assert(n&&n<=sizeof data&&reads==rd_before&&writes==before);
  for(size_t i=0;i<n;++i)assert(data[i]==byte(88,at+i));
  for(size_t i=0;i<sizeof read101.data;++i)assert(!read101.data[i]);
  at+=n;
 }
 assert(nf101_result(&read101,pid,160,655360,id,&result)==PO64_OK&&result==PO64_OK);
 assert(nf101_open(&read101,pid,160,655360,empty,&id)==PO64_OK);
 assert(nf101_pump(&read101));
 rd_before=reads;
 assert(nf101_pump(&read101)&&reads==rd_before&&!service.busy);
 assert(nf101_result(&read101,pid,160,655360,id,&result)==PO64_OK&&result==PO64_OK);
 /* Corrupt the last data sector after begin; earlier delivered chunks are
  * provisional, final chunk must never be released on failed checksum. */
 assert(nf101_open(&read101,pid,160,655360,grant,&id)==PO64_OK);
 assert(nf101_pump(&read101));
 struct sfs64_map map;struct sfs_extent64 ex;uint64_t local;size_t take;
 assert(sfs64_map_decode(read101.reader.manifest,read101.reader.map_bytes,l.data_sectors,l.data_start,&map));
 assert(sfs64_map_chunk(&map,total-1,1,&ex,&local,&take));
 disk[2+D+I+ex.first+local/512][local%512]^=1;
 for(uint64_t at=0;at<total-17;at+=4096){
  assert(nf101_pump(&read101));
  assert(nf101_take(&read101,pid,160,655360,id,at,data,sizeof data,&n)==PO64_OK&&n==4096);
 }
 assert(nf101_pump(&read101)&&!service.active&&!service.busy&&read101.state==NF101_DONE);
 memset(data,0x5a,sizeof data);n=999;
 assert(nf101_take(&read101,pid,160,655360,id,total-17,data,sizeof data,&n)==PO64_END&&n==999&&data[0]==0x5a);
 assert(nf101_result(&read101,pid,160,655360,id,&result)==PO64_OK&&result==PO64_CORRUPT);
 reopen();check('a',4,9,total,88);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_read(&nf,pid,160,655360,&a,4,9,&grant)==PO64_OK);
 assert(nf101_open(&read101,pid,160,655360,grant,&id)==PO64_OK);
 assert(nf101_pump(&read101)&&nf101_pump(&read101)&&service.busy);
 assert(pr_transition(&procs,pid,160,PR_FAULTED)==PR_OK);
 assert(nf101_pump(&read101)&&!service.busy&&read101.state==NF101_IDLE);
 assert(nf85_reconcile(&nf)==1);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,9,total,88);
 puts("Native file 101: bounded provisional read stream, final CRC, idle cancel and owner cleanup PASS");
}
#ifdef STYLEOS_NATIVE_FILE_102_TEST
static struct nf102_service stream102;
static void packet102(uint8_t *p,uint64_t at){
 for(unsigned i=0;i<8;++i)p[i]=(uint8_t)(at>>(i*8));
}
static void stream_test102(void){
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint32_t pid=0,peer=0;
 struct pr_admission spec={PR_NATIVE_USER,0,192,786432,4096,"Stream102"};
 assert(pr_admit(&procs,&spec,&pid)==PR_OK&&usr_bind(&users,1,pid,192)==USR_OK);
 spec.scheduler_handle=208;spec.page_root=851968;
 assert(pr_admit(&procs,&spec,&peer)==PR_OK&&usr_bind(&users,1,peer,208)==USR_OK);
 struct sd64_key a=key('a'),h=key('h');
 uint64_t grant=0,other=0,id=0,value=0,req=0;
 const uint64_t total=SFS64_WINDOW_BYTES+17;
 uint8_t packet[NF102_PACKET_MAX];
 assert(nf102_start(&stream102,&queue)==PO64_OK&&nf102_start(&stream102,&queue)==PO64_INVALID);
 assert(nf85_grant_access(&nf,pid,192,786432,&a,4,9,PO64_READ|PO64_WRITE,&grant)==PO64_OK);
 assert(nf85_grant_read(&nf,peer,208,851968,&h,5,1,&other)==PO64_OK);
 assert(nf102_submit(&stream102,peer,208,851968,other,NF89_READ,0,1,&req)==PO64_OK);
 assert(nf102_call(&stream102,pid,192,786432,NF102_ROPEN,grant,0,0,&id)==PO64_BUSY&&!id);
 assert(nf102_pump(&stream102)&&nf102_pump(&stream102));
 size_t n=999;enum po64_status result=PO64_INVALID;
 assert(nf89_take(&queue,peer,208,851968,req,0,0,&n,&result)==PO64_OK&&!n&&result==PO64_OK);
 unsigned before=writes,rd_before=reads;
 assert(nf102_call(&stream102,pid,192,786432,NF102_ROPEN,grant,0,0,&id)==PO64_OK&&id);
 assert(writes==before&&reads==rd_before);
 assert(nf102_submit(&stream102,peer,208,851968,other,NF89_READ,0,1,&req)==PO64_BUSY);
 assert(nf102_call(&stream102,pid,192,786432,NF102_WOPEN,grant,0,total,&value)==PO64_BUSY);
 assert(nf102_pump(&stream102));
 for(uint64_t at=0;at<total;){
  assert(nf102_pump(&stream102));
  packet102(packet,at+1);
  assert(nf102_call(&stream102,pid,192,786432,NF102_RTAKE,id,packet,sizeof packet,&value)==PO64_INVALID&&!value);
  packet102(packet,at);
  rd_before=reads;
  assert(nf102_call(&stream102,peer,208,851968,NF102_RTAKE,id,packet,sizeof packet,&value)==PO64_DENIED&&!value);
  assert(nf102_call(&stream102,pid,192,786432,NF102_RTAKE,id,packet,sizeof packet,&value)==PO64_OK&&value&&value<=4096);
  assert(reads==rd_before&&writes==before);
  for(uint64_t i=0;i<value;++i)assert(packet[8+i]==byte(88,at+i));
  at+=value;
 }
 assert(nf102_call(&stream102,pid,192,786432,NF102_RRESULT,id,0,0,&value)==PO64_OK&&value==PO64_OK);
 assert(nf102_call(&stream102,pid,192,786432,NF102_RRESULT,id,0,0,&value)==PO64_DENIED);
 assert(nf102_call(&stream102,pid,192,786432,NF102_WOPEN,grant,0,total,&id)==PO64_OK);
 assert(nf102_pump(&stream102));
 for(uint64_t at=0;at<total;){
  size_t bytes=total-at>4096?4096:(size_t)(total-at);
  packet102(packet,at);
  for(size_t i=0;i<bytes;++i)packet[8+i]=byte(93,at+i);
  before=writes;rd_before=reads;
  assert(nf102_call(&stream102,pid,192,786432,NF102_WFEED,id,packet,8+bytes,&value)==PO64_OK&&!value);
  assert(writes==before&&reads==rd_before);
  assert(nf102_pump(&stream102));
  at+=bytes;
 }
 assert(nf102_call(&stream102,pid,192,786432,NF102_WFINISH,id,0,0,&value)==PO64_OK);
 assert(nf102_pump(&stream102));
 assert(nf102_call(&stream102,pid,192,786432,NF102_WRESULT,id,0,0,&value)==PO64_OK&&value==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,10,total,93);check('h',5,1,0,0);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_access(&nf,pid,192,786432,&a,4,10,PO64_WRITE,&grant)==PO64_OK);
 assert(nf102_call(&stream102,pid,192,786432,NF102_WOPEN,grant,0,total,&id)==PO64_OK);
 assert(nf102_pump(&stream102)&&service.busy);
 assert(nf102_reconcile(&stream102)==0&&stream102.write.idle==0);
 assert(pr_transition(&procs,pid,192,PR_FAULTED)==PR_OK);
 assert(nf102_reconcile(&stream102)==1&&!service.busy&&stream102.write.state==NF100_IDLE);
 assert(nf85_reconcile(&nf)==1);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('a',4,10,total,93);
 puts("Native file 102: stream register transport, arbitration, exact offsets, durable reopen and fault cleanup PASS");
}
#endif
#endif
#endif
#endif
#endif
#ifdef STYLEOS_UPDATE_HOLD_TEST
static void scoped_broker(void){
 struct sfs64_inventory empty={0};
 struct po64_snapshot snap;
 struct po64_row system_file,user_file,user_dir,dir,child;
 struct sd64_key system=key('s'),user=key('u'),secret=key('k'),doc=key('d'),nested=key('n');
 struct pattern p={42,UINT64_MAX,0};
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_mkdir(&service,snap,&system,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_mkdir(&service,snap,&user,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,1,&user_dir)==PO64_OK&&user_dir.entry.target==3);
 secret.parent=2;doc.parent=3;nested.parent=3;
 assert(po64_create_file(&service,snap,&secret,513,source,&p,&system_file)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_create_file(&service,snap,&doc,513,source,&p,&user_file)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 assert(po130_mount_subtree(&service,&b,&l,&w,nodes,128,current,previous,128,empty,1)==PO64_INVALID);
 assert(po130_mount_subtree(&service,&b,&l,&w,nodes,128,current,previous,128,empty,4)==PO64_DENIED);
 assert(po130_mount_subtree(&service,&b,&l,&w,nodes,128,current,previous,128,empty,3)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 unsigned before=writes;uint64_t denied_token=0;size_t returned=99;
 assert(po64_children(&service,snap,1,0,&dir,1,&returned)==PO64_DENIED&&returned==99);
 assert(po64_children(&service,snap,2,0,&dir,1,&returned)==PO64_DENIED&&returned==99);
 assert(po64_grant_access(&service,10,&secret,system_file.entry.target,1,PO64_READ|PO64_WRITE,&denied_token)==PO64_DENIED&&!denied_token);
 assert(po64_create_file(&service,snap,&secret,513,source,&p,&child)==PO64_DENIED);
 assert(po64_change_file(&service,snap,&system_file,0)==PO64_DENIED);
 assert(po64_change_file(&service,snap,&user_file,&secret)==PO64_DENIED);
 assert(po64_copy_file(&service,snap,&system_file,&nested,0)==PO64_DENIED);
 assert(po64_copy_file(&service,snap,&user_file,&secret,0)==PO64_DENIED);
 assert(po64_change_directory(&service,snap,&user_dir,0)==PO64_DENIED);
 assert(po64_create_empty(&service,snap,&system,0)==PO64_DENIED&&writes==before);
 assert(po64_child_at(&service,snap,3,0,&child)==PO64_OK&&child.entry.target==user_file.entry.target);
 assert(po64_mkdir(&service,snap,&nested,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,3,1,&dir)==PO64_OK&&dir.entry.kind==SD64_DIRECTORY);
 struct sd64_key inside=key('i');inside.parent=dir.entry.target;
 assert(po64_change_file(&service,snap,&user_file,&inside)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,dir.entry.target,0,&child)==PO64_OK&&child.entry.target==user_file.entry.target);
 assert(po64_grant_access(&service,10,&inside,child.entry.target,1,PO64_WRITE,&token)==PO64_OK);
 p.seed=83;assert(po64_write(&service,10,token,513,source,&p)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK&&!service.namespace_root);
 reopen();assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant(&service,10,&secret,system_file.entry.target,1,&token)==PO64_OK);
 p=(struct pattern){42,UINT64_MAX,0};
 assert(po64_read(&service,10,token,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_grant(&service,10,&inside,child.entry.target,2,&token)==PO64_OK);
 p=(struct pattern){83,UINT64_MAX,0};
 assert(po64_read(&service,10,token,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_unmount(&service)==PO64_OK);
 puts("STYLEFS SUBTREE BROKER PASS: stable root, cross-tree grant/enumeration/create/move/copy/delete refused, nested user write and cold readback");
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
}
static void fenced_broker(void){
 struct sfs64_run held[]={{1,24},{100,8}};
 struct sfs64_inventory fence={held,2};
 struct pattern p={77,UINT64_MAX,0};
 struct sd64_key a=key('x'),c=key('y'),e=key('z');
 struct po64_snapshot snap;
 struct po64_row row;
 struct sfs64_space space;
 for(unsigned i=0;i<2;i++)for(uint64_t j=0;j<held[i].sectors;j++)
  memset(disk[2+D+I+held[i].first+j],0x5a,512);
 assert(fl(0));reopen();
 assert(po130_mount_rw_fenced(&service,&b,&l,&w,nodes,128,current,previous,128,
  (struct sfs64_inventory){current,1})==PO64_INVALID);
 assert(po130_mount_rw_fenced(&service,&b,&l,&w,nodes,128,current,previous,128,fence)==PO64_OK);
 /* The caller buffer is not retained; supervisor still freezes the durable hold. */
 held[0].first=50;held[0].sectors=1;
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po116_space(&service,snap,0,&space)==PO64_OK&&space.free_sectors==267);
 assert(po64_create_file(&service,snap,&a,513,source,&p,&row)==PO64_OK&&row.entry.target==2);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_copy_file(&service,snap,&row,&c,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_create_empty(&service,snap,&e,0)==PO64_OK);
 assert(po64_grant_access(&service,10,&a,2,1,PO64_WRITE,&token)==PO64_OK);
 p.seed=88;assert(po64_write(&service,10,token,4097,source,&p)==PO64_OK);
 assert(po64_grant_access(&service,10,&a,2,2,PO64_WRITE,&token)==PO64_OK);
 struct pp98_writer cursor={0};bool done=false;
 assert(po98_begin(&service,10,token,8193,&cursor)==PO64_OK);
 assert(po98_step(&service,&cursor,source,&p,&done)==PO64_OK&&!done);
 assert(po64_unmount(&service)==PO64_BUSY);
 assert(po98_cancel(&service,&cursor)==PO64_CANCELLED);
 p.seed=99;
 assert(po98_begin(&service,10,token,8193,&cursor)==PO64_OK);
 do{assert(po98_step(&service,&cursor,source,&p,&done)==PO64_OK);}while(!done);
 assert(po98_commit(&service,&cursor)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK&&!service.hold_count);
 reopen();check('x',2,3,8193,99);check('y',3,1,513,77);check('z',4,1,0,0);
 for(unsigned i=1;i<=24;i++)for(unsigned k=0;k<512;k++)assert(disk[2+D+I+i][k]==0x5a);
 for(unsigned i=100;i<108;i++)for(unsigned k=0;k<512;k++)assert(disk[2+D+I+i][k]==0x5a);
 puts("STYLEFS FENCED BROKER PASS: immutable mount fence, space, create/copy/replace, resumable cancel/commit, sentinel integrity");
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
}
#endif
/* Separate real, larger in-memory block device. No synthetic rows or
 * special copy implementation; reopen from independent durable bytes. */
enum { D27=2+64*8,I27=2+64*8,F27=8192,N27=2+D27+I27+F27 };
static uint8_t disk27[N27][512],durable27[N27][512];
static bool rd27(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N27)return false;++reads;memcpy(p,disk27[n],512);return true;}
static bool wr27(void *c,uint64_t n,const uint8_t *p){(void)c;assert(n<N27);if(++writes==fail)return false;memcpy(disk27[n],p,512);return true;}
static bool fl27(void *c){(void)c;++flushes27;memcpy(durable27,disk27,sizeof disk27);return true;}
static void attach27(void){
 memset(&b,0,sizeof b);uint64_t g;
 struct bs_backend be={0,1,N27,true,false,rd27,wr27,fl27};assert(bs_attach(&b,&be,&g)==BS_OK);
 l=(struct pp64_layout){.owner=7,.dir_sectors=D27,.inode_sectors=I27,.data_sectors=F27,.data_start=1};
 assert(bs_grant_range(&b,g,7,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&b,g,7,2,D27,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D27,I27,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D27+I27,F27,3,&l.data)==BS_OK);
}
static void tree13127(void){
 memset(disk27,0,sizeof disk27);memset(durable27,0,sizeof durable27);writes=fail=0;attach27();
 assert(dc64_provision(&b,7,l.dir,D27)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I27,F27,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 struct po64_snapshot snap;assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key src=key('s'),dst=key('d');
 assert(po64_mkdir(&service,snap,&src,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key large={.parent=2,.length=1,.name={'a'}};
 const uint64_t bytes=UINT64_C(1048576)+17;
 struct pattern p={42,UINT64_MAX,0};struct po64_row created;
 assert(po64_create_file(&service,snap,&large,bytes,source,&p,&created)==PO64_OK);
 assert(created.entry.target==3);
 for(unsigned i=0;i<17;++i){
  assert(po64_snapshot(&service,&snap)==PO64_OK);
  struct sd64_key empty={.parent=2,.length=1,.name={(uint8_t)('b'+i)}};
  assert(po64_create_empty(&service,snap,&empty,0)==PO64_OK);
 }
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct po64_row original={.entry={src,2,SD64_DIRECTORY}};
 struct po131_tree job={0};struct pp131_copy file={0};bool staged=false;
 unsigned before=writes;
 assert(po131_tree_begin(&service,snap,&original,&dst,&job)==PO64_FULL&&writes==before);
 assert(po131_tree_stream_begin(&service,snap,&original,&dst,&job)==PO64_OK);
 assert(job.total==19&&job.bytes_total==bytes&&job.streamed);
 assert(po131_tree_step(&service,&job)==PO64_INVALID);
 const uint64_t dest_id=job.first,first_seq=job.at.sequence;
 unsigned payload_steps=0;
 while(job.active){
  bool active=file.writer.active,was_staged=staged;
  uint64_t offset=file.writer.offset,seq=job.at.sequence;
  before=writes;unsigned rd0=reads,fl0=flushes27;
  assert(po131_tree_stream_step(&service,&job,&file,&staged)==PO64_OK);
  if(active&&!was_staged&&file.writer.file.bytes){
   assert(file.writer.offset>offset&&file.writer.offset-offset<=32768);
   assert(writes-before<=64&&reads-rd0<=128&&job.at.sequence==seq);
   assert(flushes27-fl0==writes-before); /* ATA-compatible per-sector flush */
   ++payload_steps;
  }
  assert(job.at.sequence>=seq&&job.at.sequence-seq<=1);
 }
 assert(payload_steps==33&&job.done==19&&job.bytes_done==bytes&&job.at.sequence==first_seq+19);
 assert(!service.busy&&!file.writer.active&&!staged);
 assert(po64_unmount(&service)==PO64_OK);
 memcpy(disk27,durable27,sizeof disk27);attach27();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct po64_row row;
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==dest_id);
 for(unsigned i=0;i<18;++i){
  assert(po64_child_at(&service,snap,dest_id,i,&row)==PO64_OK&&row.entry.target==dest_id+1+i&&row.bytes==(i?0:bytes));
 }
 assert(po64_child_at(&service,snap,dest_id,18,&row)==PO64_END);
 struct sd64_key clone=large;clone.parent=dest_id;
 uint64_t grant=0;
 assert(po64_grant(&service,101,&clone,dest_id+1,1,&grant)==PO64_OK);
 p=(struct pattern){42,UINT64_MAX,0};assert(po64_read(&service,101,grant,sink,&p)==PO64_OK&&p.seen==bytes);
 assert(po64_grant(&service,101,&large,3,1,&grant)==PO64_OK);
 p.seen=0;assert(po64_read(&service,101,grant,sink,&p)==PO64_OK&&p.seen==bytes);
#ifdef STYLEOS_EXPLORER_112_TEST
 /* Reuse the actual cold-mounted 1 MiB+17 source, not a synthetic size.
  * A separate read-only session gets only its approved directory. */
 static struct pr_table verify_procs;
 static struct ws_service verify_windows;
 static struct usr_runtime verify_users;
 static struct ex112_queue verify_queue;
 static uint8_t prefix[STY_EX_SNAPSHOT_BYTES];
 pr_init(&verify_procs);ws_init(&verify_windows);
 assert(usr_init(&verify_users,&verify_procs,&verify_windows)==USR_OK);
 uint32_t sid=0,pid=0;
 assert(usr_create(&verify_users,987,&sid)==USR_OK&&usr_select(&verify_users,sid)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&verify_procs,&spec,&pid)==PR_OK&&usr_bind(&verify_users,sid,pid,16)==USR_OK);
 assert(ex111_open(&verify_queue.scope,&service,&verify_users,pid,16,65536,2)==PO64_OK);
 assert(!verify_queue.scope.edit_allowed);
 struct sty_ex_receipt loc={verify_queue.scope.snapshot.mount,verify_queue.scope.snapshot.sequence,2};
 uint8_t request[STY_EX_PREVIEW_REQUEST],progress[STY_EX_PROGRESS_BYTES];
 struct sty_ex_progress measured;
 struct sty_ex_snapshot summary;
 uint64_t req=0;
 unsigned written=writes;
 memset(prefix,0xa5,sizeof prefix);
 assert(sty_ex_snapshot_encode(request,sizeof request,loc,0,3,1));
 assert(ex140_submit_preview(&verify_queue,pid,16,65536,request,sizeof request,&req)==PO64_OK&&ex112_pump(&verify_queue));
 assert(ex112_take(&verify_queue,pid,16,65536,req,prefix,sizeof prefix)==PO64_FULL&&prefix[0]==0xa5);
 assert(sty_ex_verify_encode(request,sizeof request,loc,0,3,1));
 assert(ex140_submit_preview(&verify_queue,pid,16,65536,request,sizeof request,&req)==PO64_OK&&ex112_pump(&verify_queue));
 assert(verify_queue.preview_reader.active&&ex131_poll_input(&verify_queue,pid,16,65536));
 unsigned rd0=reads;
 assert(ex112_pump(&verify_queue)&&reads>rd0&&reads-rd0<=PP96_STEP_SECTORS);
 assert(ex131_progress(&verify_queue,pid,16,65536,req,progress,sizeof progress)==PO64_OK);
 assert(sty_ex_progress_decode(progress,sizeof progress,&measured)&&measured.bytes_done>0&&measured.bytes_done<bytes&&measured.bytes_total==bytes);
 assert(ex112_take(&verify_queue,pid,16,65536,req,prefix,sizeof prefix)==PO64_BUSY&&prefix[0]==0xa5);
 rd0=reads;
 assert(ex131_cancel(&verify_queue,pid,16,65536,req)==PO64_OK&&reads==rd0);
 assert(ex112_pump(&verify_queue)&&!service.busy&&!verify_queue.preview_token&&reads==rd0);
 assert(ex112_take(&verify_queue,pid,16,65536,req,prefix,sizeof prefix)==PO64_CANCELLED&&prefix[0]==0xa5);
 assert(ex140_submit_preview(&verify_queue,pid,16,65536,request,sizeof request,&req)==PO64_OK&&ex112_pump(&verify_queue));
 uint64_t seen=0;
 unsigned steps=0;
 while(verify_queue.preview_reader.active){
  rd0=reads;
  assert(ex112_pump(&verify_queue)&&reads>rd0&&reads-rd0<=PP96_STEP_SECTORS);
  assert(verify_queue.preview_seen>seen&&verify_queue.preview_seen<=bytes);
  seen=verify_queue.preview_seen;++steps;
  if(verify_queue.preview_reader.active)
   assert(ex112_take(&verify_queue,pid,16,65536,req,prefix,sizeof prefix)==PO64_BUSY&&prefix[0]==0xa5);
 }
 assert(seen==bytes&&steps>1&&!service.busy&&!verify_queue.preview_token&&writes==written);
 rd0=reads;
 assert(ex112_take(&verify_queue,pid,16,65536,req,prefix,sizeof prefix)==PO64_OK&&reads==rd0);
 assert(sty_le32(prefix)==4&&sty_ex_snapshot_decode(prefix,sizeof prefix,&summary)&&summary.id==3&&summary.revision==1&&summary.total==bytes&&summary.count==4096);
 for(unsigned i=0;i<summary.count;++i)assert(prefix[40+i]==byte(42,i));
 assert(!ex131_poll_input(&verify_queue,pid,16,65536));
 ex112_discard(&verify_queue);
 assert(!verify_queue.scope.active&&!service.busy&&writes==written);
 puts("EXPLORER152 REAL LARGE VERIFY PASS: 1048593 bytes, bounded steps, cancellation, no early publication, zero writes");
#endif
 assert(po64_unmount(&service)==PO64_OK);
 puts("STYLEFS 13128 STREAM TREE PASS: 19 objects, 1048593 bytes, 33 bounded payload steps, per-sector flush, cold source and clone");
 /* A third large file leaves less than a full tree copy available.
  * Capacity preflight must not create even the temporary directory. */
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key filler=key('f');
 const uint64_t filler_bytes=UINT64_C(1048576)+4096;
 p=(struct pattern){17,UINT64_MAX,0};
 assert(po64_create_file(&service,snap,&filler,filler_bytes,source,&p,&created)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key refused=key('r');
 struct po131_tree refused_job={0};
 before=writes;uint64_t floor=service.pair.id_floor;
 assert(po131_tree_stream_begin(&service,snap,&original,&refused,&refused_job)==PO64_FULL);
 assert(writes==before&&!refused_job.active&&service.pair.id_floor==floor&&service.pair.sequence==snap.sequence);
 assert(po64_unmount(&service)==PO64_OK);
 memcpy(disk27,durable27,sizeof disk27);attach27();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==dest_id);
 assert(po64_child_at(&service,snap,1,1,&row)==PO64_OK&&row.entry.target==floor);
 assert(po64_child_at(&service,snap,1,2,&row)==PO64_OK&&row.entry.target==2);
 assert(po64_child_at(&service,snap,1,3,&row)==PO64_END);
 assert(po64_unmount(&service)==PO64_OK);
 puts("STYLEFS 13128 TREE SPACE PASS: insufficient rounded capacity refused before any write, cold namespace intact");
}
static void copy13122(void){
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
 const struct sfs64_run hold_run={1,8};const struct sfs64_inventory fence={&hold_run,1};
 for(unsigned i=1;i<=8;++i)memset(disk[2+D+I+i],0x5a,512);
 assert(fl(0));
 struct sd64_key a=key('a'),z=key('z'),e=key('e'),q=key('q');
 struct pattern p={117,UINT64_MAX,0};
 assert(pp130_put_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,fence,&a,2,0,8193,source,&p,&pair)==PP64_OK);
 uint64_t seq=pair.sequence;struct pp131_copy c={0};struct pp64_pair result={0};bool done=false;
 unsigned before=writes;
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,2,8193,&z,3)==PP64_INVALID);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,1,8192,&z,3)==PP64_INVALID);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,1,8193,&z,4)==PP64_INVALID);
 assert(writes==before&&!c.writer.active);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,1,8193,&z,3)==PP64_OK);
 assert(pp131_copy_commit(&c,&result)==PP64_INVALID&&c.writer.active&&!result.sequence);
 before=writes;unsigned r0=reads;
 assert(pp131_copy_step(&c,&done)==PP64_OK&&!done&&c.writer.offset==4096);
 assert(writes-before<=8&&reads-r0<=16);
 assert(pp131_copy_cancel(&c)==PP64_CANCELLED&&!c.writer.active&&!c.source_bytes);
 reopen();assert(pair.sequence==seq&&pair.id_floor==2);check('a',2,1,8193,117);
 uint64_t id=0;uint8_t kind=0;
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&z,w.pair.dw.page,&id,&kind)==SD64_MISSING);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,1,8193,&z,3)==PP64_OK);
 unsigned steps=0;done=false;
 while(!done){
  before=writes;r0=reads;uint64_t old=c.writer.offset;
  assert(pp131_copy_step(&c,&done)==PP64_OK&&c.writer.offset>old&&c.writer.offset-old<=4096);
  assert(writes-before<=8&&reads-r0<=16);++steps;
 }
 assert(steps==3&&pp131_copy_commit(&c,&result)==PP64_OK&&result.sequence==seq+1&&result.id_floor==3&&!c.writer.active);
 reopen();check('a',2,1,8193,117);check('z',3,1,8193,117);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,pair.sequence,fence,&a,2,1,8193,&z,4)==PP64_INVALID);
 assert(pp130_put_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,fence,&e,4,0,0,0,0,&pair)==PP64_OK);
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,pair.sequence,fence,&e,4,1,0,&q,5)==PP64_OK);
 done=false;assert(pp131_copy_step(&c,&done)==PP64_OK&&done);
 assert(pp131_copy_commit(&c,&result)==PP64_OK&&result.id_floor==5);
 reopen();check('e',4,1,0,0);check('q',5,1,0,0);
 size_t len=0;assert(ip64_export(&b,7,l.inode,&w.pair.inode.root,2,&w.source,&len)==IP64_OK);
 struct sfs64_map map;assert(sfs64_map_decode(w.source.map,len,F,1,&map));
 struct sfs_extent64 extent;uint64_t local=0;size_t take=0;
 assert(sfs64_map_chunk(&map,8192,1,&extent,&local,&take)&&take==1);
 uint64_t physical=2+D+I+extent.first+local/512;
 disk[physical][0]^=1;assert(fl(0));reopen();seq=pair.sequence;
 struct sd64_key bad=key('b');
 assert(pp131_copy_begin_fenced(&c,&b,&l,&w,nodes,128,current,previous,128,seq,fence,&a,2,1,8193,&bad,6)==PP64_OK);
 done=false;assert(pp131_copy_step(&c,&done)==PP64_OK&&!done);
 assert(pp131_copy_step(&c,&done)==PP64_OK&&!done);
 assert(pp131_copy_step(&c,&done)==PP64_CORRUPT&&!c.writer.active);
 reopen();assert(pair.sequence==seq&&pair.id_floor==5);
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&bad,w.pair.dw.page,&id,&kind)==SD64_MISSING);
 disk[physical][0]^=1;assert(fl(0));reopen();check('a',2,1,8193,117);check('z',3,1,8193,117);
 for(unsigned i=1;i<=8;++i)for(unsigned j=0;j<512;++j)assert(disk[2+D+I+i][j]==0x5a);
 puts("STYLEFS 13122 RESUMABLE COPY PASS: 4KiB steps, cancel, cold bytes, empty, stale identity, CRC, allocation fence");
 assert(po130_mount_rw_fenced(&service,&b,&l,&w,nodes,128,current,previous,128,fence)==PO64_OK);
 struct po64_snapshot snap;struct po64_row row;
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==2&&row.bytes==8193);
 struct pp131_copy other={0};struct sd64_key dest=key('g');
 uint64_t grant=0;
 assert(po64_grant(&service,101,&a,2,1,&grant)==PO64_OK);
 before=writes;
 assert(po131_file_begin(&service,snap,&row,&z,&c)==PO64_DENIED&&writes==before);
 ++row.revision;
 assert(po131_file_begin(&service,snap,&row,&dest,&c)==PO64_STALE&&writes==before);
 --row.revision;
 assert(po131_file_begin(&service,snap,&row,&dest,&c)==PO64_OK&&service.busy&&service.copy==&c);
 assert(po131_file_begin(&service,snap,&row,&dest,&other)==PO64_BUSY);
 assert(po131_file_step(&service,&other,&done)==PO64_DENIED);
 assert(po131_file_cancel(&service,&other)==PO64_DENIED);
 assert(po131_file_commit(&service,&other)==PO64_DENIED);
 assert(po64_unmount(&service)==PO64_BUSY);
 assert(po64_create_empty(&service,snap,&dest,0)==PO64_BUSY);
 assert(po64_read(&service,101,grant,accept,0)==PO64_BUSY);
 assert(po131_file_commit(&service,&c)==PO64_INVALID);
 assert(po131_file_step(&service,&c,&done)==PO64_OK&&!done&&c.writer.offset==4096);
 assert(po131_file_cancel(&service,&c)==PO64_CANCELLED&&!service.busy&&!service.copy&&service.active);
 p=(struct pattern){117,UINT64_MAX,0};
 assert(po64_read(&service,101,grant,sink,&p)==PO64_OK&&p.seen==8193);
 assert(po131_file_begin(&service,snap,&row,&dest,&c)==PO64_OK);
 done=false;while(!done)assert(po131_file_step(&service,&c,&done)==PO64_OK);
 assert(po131_file_commit(&service,&c)==PO64_OK&&!service.busy&&!service.copy);
 assert(po64_read(&service,101,grant,accept,0)==PO64_DENIED);
 assert(po131_file_begin(&service,snap,&row,&dest,&c)==PO64_STALE);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 check('a',2,1,8193,117);check('g',6,1,8193,117);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key removed=key('h');
 assert(po131_file_begin(&service,snap,&row,&removed,&c)==PO64_OK);
 assert(po131_file_step(&service,&c,&done)==PO64_OK&&!done);
 assert(bs_revoke_owner(&b,7)==BS_OK);
 before=writes;r0=reads;
 assert(po131_file_step(&service,&c,&done)==PO64_STALE&&!service.active&&!service.busy&&!service.copy&&!c.writer.active);
 assert(writes==before&&reads==r0);
 reopen();assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&removed,w.pair.dw.page,&id,&kind)==SD64_MISSING);
 check('a',2,1,8193,117);check('g',6,1,8193,117);
 puts("STYLEFS 13123 COPY BROKER PASS: exclusive cursor, busy isolation, cancellation, revoke, cold identity");
}
/* Durable copy and recursive removal above the former depth bound. */
static void deep_tree132(void){
 static struct dc64_node dn[256];static struct sfs64_run cr[256],pr[256];
 memset(disk27,0,sizeof disk27);memset(durable27,0,sizeof durable27);writes=fail=0;attach27();
 assert(dc64_provision(&b,7,l.dir,D27)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I27,F27,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,dn,256,cr,256,&pair)==PP64_OK);
 assert(po64_mount_rw(&service,&b,&l,&w,dn,256,cr,pr,256)==PO64_OK);
 struct po64_snapshot snap;struct po64_row row;
 struct sd64_key src=key('s'),dst=key('d');
 assert(po64_snapshot(&service,&snap)==PO64_OK&&po64_mkdir(&service,snap,&src,0)==PO64_OK);
 uint64_t id=2;
 for(unsigned i=1;i<70;i++){
  struct sd64_key k={.parent=id,.length=1,.name={'a'}};
  assert(po64_snapshot(&service,&snap)==PO64_OK&&po64_mkdir(&service,snap,&k,0)==PO64_OK);++id;
 }
 struct sd64_key leaf={.parent=id,.length=1,.name={'f'}},sibling={.parent=2,.length=1,.name={'z'}};
 struct pattern p={42,UINT64_MAX,0};
 assert(po64_snapshot(&service,&snap)==PO64_OK&&po64_create_file(&service,snap,&leaf,513,source,&p,&row)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK&&po64_create_empty(&service,snap,&sibling,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct po64_row original={.entry={src,2,SD64_DIRECTORY}};
 struct po131_tree job={0};struct pp131_copy file={0};bool staged=false;size_t peak=0;
 assert(po131_tree_stream_begin(&service,snap,&original,&dst,&job)==PO64_OK&&job.total==72);
 for(unsigned i=0;job.active;i++){
  assert(i<1000&&po131_tree_stream_step(&service,&job,&file,&staged)==PO64_OK);
  if(job.depth>peak)peak=job.depth;
 }
 assert(peak==70&&job.done==72&&job.bytes_done==513&&!service.busy&&!staged);
 assert(po64_unmount(&service)==PO64_OK);memcpy(disk27,durable27,sizeof disk27);attach27();
 assert(po64_mount_rw(&service,&b,&l,&w,dn,256,cr,pr,256)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key path[71]={0};path[0]=dst;
 for(unsigned i=1;i<70;i++){path[i].length=1;path[i].name[0]='a';}path[70].length=1;path[70].name[0]='f';
 assert(po132_lookup_path(&service,snap,path,71,&row)==PO64_OK&&row.bytes==513);
 uint64_t grant=0;struct pattern verify={42,UINT64_MAX,0};
 assert(po64_grant(&service,101,&row.entry.key,row.entry.target,row.revision,&grant)==PO64_OK);
 assert(po64_read(&service,101,grant,sink,&verify)==PO64_OK&&verify.seen==513);
 assert(po159_lookup(&service,snap,&dst,&row)==PO64_OK);sibling.parent=row.entry.target;
 struct po64_row check;assert(po159_lookup(&service,snap,&sibling,&check)==PO64_OK&&check.bytes==0);
 assert(po162_remove_tree(&service,snap,&row)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK&&po159_lookup(&service,snap,&dst,&row)==PO64_END);
 path[0]=src;assert(po132_lookup_path(&service,snap,path,71,&row)==PO64_OK&&row.bytes==513);
 assert(po64_unmount(&service)==PO64_OK);
 assert(po130_mount_subtree(&service,&b,&l,&w,dn,256,cr,pr,256,(struct sfs64_inventory){0},2)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);uint64_t parent=0;
 assert(po132_directory_parent(&service,snap,id,&parent)==PO64_OK&&parent==id-1);
 assert(po132_directory_parent(&service,snap,2,&parent)==PO64_END);
 assert(po132_directory_parent(&service,snap,1,&parent)==PO64_DENIED);
 assert(po64_child_at(&service,snap,id,0,&row)==PO64_OK&&row.bytes==513);
 assert(po64_unmount(&service)==PO64_OK);
 puts("STYLEFS 132 DEEP TREE PASS: 70 directories, copy, ascent, cold bytes, recursive remove, scoped parent");
}
#ifdef STYLEOS_DYNAMIC_FILE_114_TEST
/* Exercise the actual object service and native broker, not a model of its
 * capacity. Allocation may relocate every table; exact tokens must survive. */
struct file_alloc114 {size_t live;bool refuse;};
static void *file_alloc114(void *ctx,size_t n){
 struct file_alloc114 *a=ctx;if(a->refuse)return 0;void *p=malloc(n);if(p)a->live+=n;return p;
}
static void file_free114(void *ctx,void *p,size_t n){
 struct file_alloc114 *a=ctx;assert(p&&a->live>=n);memset(p,0,n);free(p);a->live-=n;
}
static void dynamic_file114(void){
 enum { APPS=17, GRANTS=129 };
 static struct po64_service fs;static struct nf85_service broker;static struct nf89_queue q;
 static struct pr_table registry;static struct ws_service windows;static struct usr_runtime sessions;
 struct file_alloc114 a[3]={{0}};struct kr132_allocator alloc[3];
 for(unsigned i=0;i<3;i++)alloc[i]=(struct kr132_allocator){a+i,file_alloc114,file_free114,0};
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK&&ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};assert(put('a',2,0,513,&p)==PP64_OK);
 assert(po64_configure_handles(&fs,alloc[0])&&!po64_configure_handles(&fs,alloc[0]));
 assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 pr_init(&registry);ws_init(&windows);assert(usr_init(&sessions,&registry,&windows)==USR_OK);
 uint32_t sid=0,pids[APPS];uint64_t ids[GRANTS],requests[APPS];
 assert(usr_create(&sessions,123,&sid)==USR_OK&&usr_select(&sessions,sid)==USR_OK);
 for(unsigned i=0;i<APPS;i++){
  struct pr_admission spec={PR_NATIVE_USER,0,i+1,0x10000+4096ull*i,4096,"File worker"};
  assert(pr_admit(&registry,&spec,&pids[i])==PR_OK&&usr_bind(&sessions,sid,pids[i],i+1)==USR_OK);
 }
 assert(nf85_start(&broker,&fs,&sessions)==PO64_OK&&nf85_configure_grants(&broker,alloc[1]));
 assert(nf89_start(&q,&broker)==PO64_OK&&nf89_configure_requests(&q,alloc[2]));
 struct sd64_key k=key('a');uint64_t out=123;
 for(unsigned i=0;i<GRANTS;i++){
  unsigned j=i%APPS;
  if(i==4){
   a[1].refuse=true;assert(nf85_grant_read(&broker,pids[j],j+1,0x10000+4096ull*j,&k,2,1,&out)==PO64_FULL&&out==123);a[1].refuse=false;
   a[0].refuse=true;assert(nf85_grant_read(&broker,pids[j],j+1,0x10000+4096ull*j,&k,2,1,&out)==PO64_FULL&&out==123);a[0].refuse=false;
  }
  assert(nf85_grant_read(&broker,pids[j],j+1,0x10000+4096ull*j,&k,2,1,ids+i)==PO64_OK);
  if(i)assert(ids[i]>ids[i-1]);
 }
 assert(po64_handle_capacity(&fs)>=GRANTS&&nf85_grant_capacity(&broker)>=GRANTS);
 /* Output alias to either movable table must refuse before growth. */
 assert(nf85_grant_read(&broker,pids[0],1,0x10000,&k,2,1,broker.dynamic_grants.data)==PO64_INVALID);
 assert(po64_grant(&fs,77,&k,2,1,fs.dynamic_handles.data)==PO64_INVALID);
 for(unsigned i=0;i<APPS;i++){
  if(i==4){a[2].refuse=true;assert(nf89_submit(&q,pids[i],i+1,0x10000+4096ull*i,ids[i],NF89_READ,0,513,&out)==PO64_FULL&&out==123);a[2].refuse=false;}
  assert(nf89_submit(&q,pids[i],i+1,0x10000+4096ull*i,ids[i],NF89_READ,0,513,requests+i)==PO64_OK);
 }
 assert(nf89_capacity(&q)>=APPS&&nf89_submit(&q,pids[0],1,0x10000,ids[0],NF89_READ,0,513,&out)==PO64_BUSY&&out==123);
 assert(nf89_submit(&q,pids[0],1,0x10000,ids[0],NF89_READ,0,513,q.dynamic_requests.data)==PO64_INVALID);
 assert(nf89_cancel(&q,pids[0],1,0x10000,requests[0])==PO64_OK);
 assert(nf89_cancel(&q,pids[0],1,0x10000,requests[1])==PO64_DENIED);
 for(unsigned i=1;i<APPS;i++)assert(nf89_pump(&q));
 assert(!nf89_pump(&q));
 for(unsigned i=0;i<APPS;i++){
  uint8_t bytes[513];size_t n=999;enum po64_status status=PO64_BUSY;
  assert(nf89_take(&q,pids[i],i+1,0x10000+4096ull*i,requests[i],bytes,sizeof bytes,&n,&status)==PO64_OK);
  assert(status==(i?PO64_OK:PO64_CANCELLED)&&n==(i?513u:0u));
  for(size_t j=0;j<n;j++)assert(bytes[j]==byte(31,j));
 }
 assert(!q.dynamic_requests.capacity&&!a[2].live);
 for(unsigned i=0;i<GRANTS;i++){
  unsigned j=i%APPS;uint8_t bytes[513];size_t n=0;
  assert(nf85_read(&broker,pids[j],j+1,0x10000+4096ull*j,ids[i],bytes,sizeof bytes,&n)==PO64_OK&&n==513);
  for(size_t k2=0;k2<n;k2++)assert(bytes[k2]==byte(31,k2));
  if(i<GRANTS/2)assert(nf85_close(&broker,pids[j],j+1,0x10000+4096ull*j,ids[i])==PO64_OK);
 }
 assert(nf85_reconcile(&broker)==0);
 /* Remount invalidates all outstanding grants; both tables must release. */
 assert(po64_unmount(&fs)==PO64_OK&&nf85_reconcile(&broker)==GRANTS-GRANTS/2);
 assert(!fs.dynamic_handles.capacity&&!broker.dynamic_grants.capacity&&!a[0].live&&!a[1].live);
 assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(nf85_grant_read(&broker,pids[0],1,0x10000,&k,2,1,&out)==PO64_OK&&out>ids[GRANTS-1]);
 uint8_t data[513];size_t n=0;assert(nf85_read(&broker,pids[0],1,0x10000,ids[0],data,sizeof data,&n)==PO64_DENIED);
 assert(po64_unmount(&fs)==PO64_OK&&nf85_reconcile(&broker)==1&&!a[0].live&&!a[1].live);
 puts("StyleFS 132.114 dynamic broker: 129 live file grants, 17 independent app requests, relocation, allocation refusal, aliases, isolation, remount and full reclaim PASS");
}
#endif
int main(void){
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
#ifdef STYLEOS_UPDATE_HOLD_TEST
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
 scoped_broker();
 fenced_broker();
#else
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
#endif
 struct pattern p={31,UINT64_MAX,0};
 assert(put('a',2,0,513,&p)==PP64_OK);reopen();check('a',2,1,513,31);
 p.seed=44;assert(put('b',3,0,513,&p)==PP64_OK);reopen();check('b',3,1,513,44);
 assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_DENIED);
 read_only();unsigned before=writes;
 assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_OK);
#ifdef STYLEOS_NATIVE_FILE_85_TEST
 native_file85();
#endif
 struct sd64_key a=key('a'),k=key('b');uint64_t other=0;
 assert(po64_grant(&service,10,&a,3,1,&token)==PO64_DENIED);
 assert(po64_grant(&service,10,&a,2,2,&token)==PO64_STALE);
 assert(po64_grant(&service,10,&a,2,1,&token)==PO64_OK);
 assert(po64_grant(&service,20,&k,3,1,&other)==PO64_OK&&other!=token);
 p=(struct pattern){31,UINT64_MAX,0};
 assert(po64_read(&service,20,token,sink,&p)==PO64_DENIED&&!p.seen);
 assert(po64_read(&service,10,other,sink,&p)==PO64_DENIED);
 assert(po64_read(&service,10,token,reenter,&p)==PO64_OK&&p.seen==513);
 assert(po64_read(&service,10,token,cancel,0)==PO64_CANCELLED);
 p=(struct pattern){44,UINT64_MAX,0};
 assert(po64_read(&service,20,other,sink,&p)==PO64_OK&&p.seen==513);
 for(unsigned i=2;i<PO64_HANDLES;i++){uint64_t tmp;assert(po64_grant(&service,30,&a,2,1,&tmp)==PO64_OK);}
 uint64_t tmp=0;assert(po64_grant(&service,30,&a,2,1,&tmp)==PO64_FULL&&!tmp);
 assert(po64_revoke_owner(&service,30)==PO64_OK);
 assert(po64_revoke(&service,20,token)==PO64_DENIED);
 assert(po64_revoke(&service,10,token)==PO64_OK);
 assert(po64_read(&service,10,token,sink,&p)==PO64_DENIED);
 assert(po64_unmount(&service)==PO64_OK);
 assert(po64_read(&service,20,other,sink,&p)==PO64_STALE);
 assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_OK);
 assert(po64_grant(&service,10,&a,2,1,&tmp)==PO64_OK&&tmp>other);
 assert(bs_revoke(&b,7,l.data)==BS_OK);
 assert(po64_read(&service,10,tmp,sink,&p)==PO64_STALE&&!service.active);
 assert(writes==before);
 /* Restore the grant using a cold attach. A valid metadata snapshot with
  * damaged file contents must not return a successful read. */
 reopen();read_only();
 assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_OK);
 assert(po64_grant(&service,10,&a,2,1,&tmp)==PO64_OK);
 size_t len=0;struct sfs64_map m;
 assert(ip64_export(&b,7,l.inode,&w.pair.inode.root,2,&w.source,&len)==IP64_OK);
 assert(sfs64_map_decode(w.source.map,len,F,1,&m));
 struct sfs_extent64 extent;uint64_t local;size_t take;
 assert(sfs64_map_chunk(&m,0,1,&extent,&local,&take));
 disk[2+D+I+extent.first][0]^=1;
 assert(po64_read(&service,10,tmp,accept,0)==PO64_CORRUPT&&!service.active);
 assert(po64_read(&service,10,tmp,accept,0)==PO64_STALE);
 assert(writes==0);
 /* Cold attach restores intact durable bytes and RW grants. */
 reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,current,128)==PO64_INVALID);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_grant(&service,10,&a,2,1,&tmp)==PO64_OK);
 p=(struct pattern){55,UINT64_MAX,0};before=writes;
 assert(po64_write(&service,10,tmp,513,source,&p)==PO64_DENIED&&writes==before);
 assert(po64_grant_access(&service,10,&a,2,1,PO64_WRITE,&token)==PO64_OK);
 assert(po64_read(&service,10,token,sink,&p)==PO64_DENIED);
 assert(po64_write(&service,20,token,513,source,&p)==PO64_DENIED&&writes==before);
 assert(po64_grant(&service,20,&k,3,1,&other)==PO64_OK);
 p.cancel=0;
 assert(po64_write(&service,10,token,513,source,&p)==PO64_CANCELLED);
 p.cancel=UINT64_MAX;
 assert(po64_write(&service,10,token,513,write_source,&p)==PO64_OK);
 assert(po64_read(&service,20,other,sink,&p)==PO64_DENIED);
 assert(po64_write(&service,10,token,513,source,&p)==PO64_DENIED);
 assert(po64_grant(&service,10,&a,2,1,&tmp)==PO64_STALE);
 assert(po64_grant_access(&service,10,&a,2,2,PO64_READ|PO64_WRITE,&token)==PO64_OK);
 p.seen=0;assert(po64_read(&service,10,token,sink,&p)==PO64_OK&&p.seen==513);
 assert(po64_grant(&service,20,&k,3,1,&other)==PO64_OK);
 p=(struct pattern){44,UINT64_MAX,0};
 assert(po64_read(&service,20,other,sink,&p)==PO64_OK&&p.seen==513);
 fail=writes+1;p.seed=66;
 assert(po64_write(&service,10,token,513,source,&p)==PO64_UNCERTAIN&&!service.active);
 assert(po64_read(&service,20,other,sink,&p)==PO64_STALE);
 reopen();check('a',2,2,513,55);check('b',3,1,513,44);
 /* Stage 45: exact namespace snapshot; no old grants survive commits. */
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 struct po64_snapshot snap,old_snap;
 struct po64_row row,created;
 struct sd64_key c=key('c'),d=key('d');
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 old_snap=snap;before=writes;
 assert(po64_create_empty(&service,snap,&a,4)==PO64_DENIED&&writes==before);
 assert(po64_create_empty(&service,snap,&c,2)==PO64_DENIED&&writes==before);
 assert(po64_grant(&service,20,&k,3,1,&other)==PO64_OK);
 assert(po64_create_empty(&service,snap,&c,4)==PO64_OK);
 assert(po64_read(&service,20,other,accept,0)==PO64_DENIED);
 assert(po64_create_empty(&service,old_snap,&d,5)==PO64_STALE);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,2,&created)==PO64_OK);
 assert(created.entry.target==4&&created.revision==1&&created.bytes==0);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==2);
 before=writes;
 assert(po64_change_file(&service,snap,&row,&k)==PO64_DENIED&&writes==before);
 row.revision++;
 assert(po64_change_file(&service,snap,&row,&d)==PO64_STALE&&writes==before);
 row.revision--;
 assert(po64_change_file(&service,snap,&row,&d)==PO64_OK);
 assert(po64_change_file(&service,snap,&created,0)==PO64_STALE);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,1,&created)==PO64_OK&&created.entry.target==4);
 assert(po64_change_file(&service,snap,&created,0)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();check('d',2,2,513,55);check('b',3,1,513,44);
 read_only();assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);before=writes;
 assert(po64_create_empty(&service,snap,&c,5)==PO64_DENIED);
 assert(po64_child_at(&service,snap,1,2,&created)==PO64_END);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK);
 assert(po64_change_file(&service,snap,&row,0)==PO64_DENIED&&writes==before);
 assert(po64_unmount(&service)==PO64_OK);
 /* Stage 47: directories, cross-parent move, cycle and nonempty refusal. */
 reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 struct sd64_key folder=key('f'),inner=key('i'),moved=key('m'),nested=key('n');
 struct po64_row folder_row,inner_row,file_row;
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 before=writes;
 assert(po64_mkdir(&service,snap,&folder,2)==PO64_DENIED&&writes==before);
 assert(po64_mkdir(&service,snap,&folder,5)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,2,&folder_row)==PO64_OK&&folder_row.entry.target==5);
 assert(folder_row.entry.kind==SD64_DIRECTORY&&!folder_row.bytes&&!folder_row.revision);
 inner.parent=5;
 assert(po64_mkdir(&service,snap,&inner,6)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,5,0,&inner_row)==PO64_OK&&inner_row.entry.target==6);
 before=writes;
 nested.parent=6;
 assert(po64_change_directory(&service,snap,&folder_row,&nested)==PO64_DENIED&&writes==before);
 assert(po64_change_directory(&service,snap,&folder_row,0)==PO64_DENIED&&writes==before);
 assert(po64_child_at(&service,snap,1,1,&file_row)==PO64_OK&&file_row.entry.target==2);
 moved.parent=6;
 assert(po64_grant(&service,20,&k,3,1,&other)==PO64_OK);
 assert(po64_change_file(&service,snap,&file_row,&moved)==PO64_OK);
 assert(po64_read(&service,20,other,accept,0)==PO64_DENIED);
 assert(po64_change_directory(&service,snap,&inner_row,0)==PO64_STALE);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,6,0,&file_row)==PO64_OK);
 assert(file_row.entry.target==2&&file_row.bytes==513&&file_row.revision==2);
 assert(po64_grant(&service,10,&moved,2,2,&token)==PO64_OK);
 p=(struct pattern){55,UINT64_MAX,0};
 assert(po64_read(&service,10,token,sink,&p)==PO64_OK&&p.seen==513);
#ifdef STYLEOS_EXPLORER_111_TEST
 {
  struct ex111_scope scope={0};
  struct po64_row actual={0},saved={0};
  uint32_t peer=0;
  for(unsigned i=0;i<PR_MAX_PROCESSES;++i)
   if(users.owners[i].session_id==2)peer=users.owners[i].pid;
  assert(peer&&usr_select(&users,2)==USR_OK);
  unsigned initial_writes=writes;
  assert(ex111_open(&scope,&service,&users,peer,33,131072,5)==PO64_DENIED&&!scope.active);
  assert(ex111_open(&scope,&service,&users,peer,32,131072,5)==PO64_OK);
  assert(ex111_open(&scope,&service,&users,peer,32,131072,1)==PO64_INVALID);
  assert(ex111_up(&scope,peer,32,131072)==PO64_DENIED);
  assert(ex111_row(&scope,peer,32,131072,0,&actual)==PO64_OK);
  assert(actual.entry.target==6&&actual.entry.kind==SD64_DIRECTORY);
  memcpy(&saved,&actual,sizeof saved);
  assert(ex111_row(&scope,peer,32,135168,0,&actual)==PO64_DENIED&&!memcmp(&actual,&saved,sizeof actual));
  assert(ex111_row(&scope,peer,32,131072,1,&actual)==PO64_END&&!memcmp(&actual,&saved,sizeof actual));
  assert(ex111_enter(&scope,peer,32,131072,0)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&actual)==PO64_OK&&actual.entry.target==2&&actual.bytes==513&&actual.revision==2);
  assert(ex111_enter(&scope,peer,32,131072,0)==PO64_DENIED);
  assert(usr_lock(&users)==USR_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&actual)==PO64_DENIED);
  assert(usr_select(&users,2)==USR_OK);
  assert(ex111_up(&scope,peer,32,131072)==PO64_OK);
  assert(ex111_up(&scope,peer,32,131072)==PO64_DENIED);
#ifdef STYLEOS_EXPLORER_112_TEST
  struct ex112_queue q={0};
  struct sty_explorer_row decoded={0};
  uint8_t packet[STY_EXPLORER_ROW_BYTES];
  uint64_t req=0,prior=0;
  assert(ex111_open(&q.scope,&service,&users,peer,32,131072,5)==PO64_OK);
  unsigned nr=reads;
  assert(ex112_submit(&q,peer,33,131072,STY_EX_ROW,0,&req)==PO64_DENIED&&!req);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_ROW,0,&req)==PO64_OK&&req);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_BUSY);
  assert(reads==nr);
  assert(ex112_pump(&q));
  nr=reads;
  assert(ex112_take(&q,peer,32,135168,req,packet,sizeof packet)==PO64_DENIED);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_OK);
  assert(reads==nr&&sty_explorer_decode(packet,sizeof packet,&decoded)&&decoded.id==6&&decoded.kind==2);
  /* Page receipt, exact row identity, zero tail, lock and recovery between pump and take. */
  uint8_t page[STY_EX_PAGE_BYTES];
  struct sty_explorer_row page_rows[STY_EX_PAGE_ROWS];
  struct sty_ex_receipt where={0};
  unsigned count=0;
  assert(ex112_submit(&q,peer,33,131072,STY_EX_PAGE,0,&req)==PO64_DENIED);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_PAGE,0,&req)==PO64_OK&&ex112_pump(&q));
  assert(ex112_take(&q,peer,32,131072,req,page,sizeof page-1)==PO64_INVALID);
  assert(usr_lock(&users)==USR_OK);
  assert(ex112_take(&q,peer,32,131072,req,page,sizeof page)==PO64_DENIED);
  assert(usr_select(&users,2)==USR_OK);
  assert(ex112_take(&q,peer,32,131072,req,page,sizeof page)==PO64_OK);
  assert(sty_ex_page_decode(page,sizeof page,&where,page_rows,STY_EX_PAGE_ROWS,&count));
  assert(count==1&&where.directory==5&&where.mount==q.scope.snapshot.mount&&where.sequence==q.scope.snapshot.sequence);
  assert(page_rows[0].id==6&&page_rows[0].kind==2);
  page[sizeof page-1]=42;page_rows[0].id=12345;
  assert(!sty_ex_page_decode(page,sizeof page,&where,page_rows,STY_EX_PAGE_ROWS,&count)&&page_rows[0].id==12345);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_PAGE,UINT64_MAX,&req)==PO64_OK&&ex112_pump(&q));
  assert(ex112_take(&q,peer,32,131072,req,page,sizeof page)==PO64_OK);
  assert(sty_ex_page_decode(page,sizeof page,&where,page_rows,STY_EX_PAGE_ROWS,&count)&&!count);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_PAGE,0,&req)==PO64_OK&&ex112_pump(&q));
  b.devices[0].recovery=true;page[0]=0xab;
  assert(ex112_take(&q,peer,32,131072,req,page,sizeof page)==PO64_STALE&&page[0]==0xab);
  b.devices[0].recovery=false;
  prior=req;packet[295]=1;
  assert(!sty_explorer_decode(packet,sizeof packet,&decoded)&&decoded.id==6);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_ENTER,0,&req)==PO64_OK&&req>prior);
  assert(ex112_pump(&q)&&ex112_take(&q,peer,32,131072,req,0,0)==PO64_OK);
  assert(ex112_submit(&q,peer,32,131072,STY_EX_ROW,0,&req)==PO64_OK);
  assert(ex112_pump(&q));
  assert(usr_lock(&users)==USR_OK);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_DENIED);
  assert(usr_select(&users,2)==USR_OK);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_OK);
  assert(sty_explorer_decode(packet,sizeof packet,&decoded)&&decoded.id==2&&decoded.bytes==513&&decoded.revision==2);
  /* Exact scoped preview of the real 513-byte revision. The whole file
   * is verified even though only its 256-byte prefix leaves the queue. */
  uint8_t preq[STY_EX_PREVIEW_REQUEST];
  struct sty_ex_preview preview={0};
  struct sty_ex_receipt actual_at={q.scope.snapshot.mount,q.scope.snapshot.sequence,6};
  assert(sty_ex_preview_encode(preq,sizeof preq,actual_at,0,2,2));
  nr=reads;unsigned handles_before=0;
  for(unsigned i=0;i<PO64_HANDLES;++i)handles_before+=service.handles[i].token!=0;
  assert(ex140_submit_preview(&q,peer,33,131072,preq,sizeof preq,&req)==PO64_DENIED);
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&reads==nr);
  memset(preq,0,sizeof preq);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_BUSY&&reads==nr);
  assert(ex112_pump(&q));
  nr=reads;unsigned handles_after=0;
  for(unsigned i=0;i<PO64_HANDLES;++i)handles_after+=service.handles[i].token!=0;
  assert(handles_after==handles_before);
  assert(ex112_take(&q,peer,32,135168,req,packet,sizeof packet)==PO64_DENIED);
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_OK&&reads==nr);
  assert(sty_ex_preview_decode(packet,sizeof packet,&preview)&&preview.total==513&&preview.count==256&&preview.id==2&&preview.revision==2);
  for(unsigned i=0;i<preview.count;++i)assert(preview.data[i]==byte(55,i));
  /* Version 2 reaches every byte, including the final one-byte slice. */
  for(unsigned offset=256;offset<=512;offset+=256){
   assert(sty_ex_preview_slice_encode(preq,sizeof preq,actual_at,0,2,2,offset));
   assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q));
   assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_OK);
   assert(sty_ex_preview_decode(packet,sizeof packet,&preview)&&preview.offset==offset&&preview.count==(offset==512?1:256));
   for(unsigned j=0;j<preview.count;++j)assert(preview.data[j]==byte(55,offset+j));
  }
  assert(!sty_ex_preview_slice_encode(preq,sizeof preq,actual_at,0,2,2,1));
  assert(sty_ex_preview_slice_encode(preq,sizeof preq,actual_at,0,2,2,768));
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q));
  packet[0]=0xab;
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_INVALID&&packet[0]==0xab);
  assert(sty_ex_preview_encode(preq,sizeof preq,actual_at,0,2,1));
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q));
  packet[0]=0xab;
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_STALE&&packet[0]==0xab);
  assert(sty_ex_preview_encode(preq,sizeof preq,actual_at,0,2,2));
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q));
  b.devices[0].recovery=true;
  assert(ex112_take(&q,peer,32,131072,req,packet,sizeof packet)==PO64_STALE&&packet[0]==0xab);
  b.devices[0].recovery=false;
  /* V3: submit/take perform no disk I/O; no publication until the
   * sector-budgeted reader finishes the CRC and retires the grant. */
  static uint8_t whole[STY_EX_SNAPSHOT_BYTES];
  struct sty_ex_snapshot summary={0};
  assert(sty_ex_snapshot_encode(preq,sizeof preq,actual_at,0,2,2));
  nr=reads;assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&reads==nr);
  memset(whole,0xa5,sizeof whole);
  assert(ex112_pump(&q)&&q.preview_reader.active&&service.busy);
  nr=reads;assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_BUSY&&whole[0]==0xa5&&reads==nr);
  assert(ex112_pump(&q)&&!q.preview_reader.active&&!service.busy&&!q.preview_token);
  nr=reads;assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_OK&&reads==nr);
  assert(sty_ex_snapshot_decode(whole,sizeof whole,&summary)&&summary.total==513&&summary.count==513);
  for(unsigned i=0;i<summary.count;++i)assert(whole[40+i]==byte(55,i));
  for(unsigned i=0;i<sizeof q.preview_packet;++i)assert(!q.preview_packet[i]);
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q)&&q.preview_reader.active);
  assert(usr_lock(&users)==USR_OK&&ex112_pump(&q)&&!q.preview_reader.active&&!service.busy&&!q.preview_token);
  assert(usr_select(&users,2)==USR_OK);
  whole[0]=0xa5;assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_DENIED&&whole[0]==0xa5);
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q)&&q.preview_reader.active);
  b.devices[0].recovery=true;
  assert(ex112_pump(&q)&&!q.preview_reader.active&&!service.busy&&!q.preview_token);
  assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_STALE&&whole[0]==0xa5);
  b.devices[0].recovery=false;
  /* Explicit V4 is still scoped read-only and cancellable even without edit grants. */
  assert(sty_ex_verify_encode(preq,sizeof preq,actual_at,0,2,2));
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK);
  assert(ex131_poll_input(&q,peer,32,131072));
  assert(ex131_cancel(&q,peer,32,131072,req+1)==PO64_DENIED);
  nr=reads;assert(ex131_cancel(&q,peer,32,131072,req)==PO64_OK&&reads==nr);
  assert(ex112_pump(&q)&&!q.preview_reader.active&&!q.preview_token&&reads==nr);
  whole[0]=0xa5;assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_CANCELLED&&whole[0]==0xa5);
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q)&&q.preview_reader.active);
  uint8_t verify_progress[EX131_PROGRESS_BYTES];struct sty_ex_progress vp;
  nr=reads;assert(ex131_progress(&q,peer,32,131072,req,verify_progress,sizeof verify_progress)==PO64_OK&&reads==nr);
  assert(sty_ex_progress_decode(verify_progress,sizeof verify_progress,&vp)&&vp.bytes_total==513&&!vp.bytes_done);
  assert(ex131_cancel(&q,peer,32,131072,req)==PO64_OK&&reads==nr&&q.preview_reader.active);
  assert(ex112_pump(&q)&&!q.preview_reader.active&&!q.preview_token&&!service.busy&&reads==nr);
  assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_CANCELLED&&whole[0]==0xa5);
  assert(ex140_submit_preview(&q,peer,32,131072,preq,sizeof preq,&req)==PO64_OK&&ex112_pump(&q)&&ex112_pump(&q));
  assert(ex112_take(&q,peer,32,131072,req,whole,sizeof whole)==PO64_OK&&sty_le32(whole)==4);
  assert(sty_ex_snapshot_decode(whole,sizeof whole,&summary)&&summary.total==513&&summary.count==513);
  for(unsigned i=0;i<summary.count;++i)assert(whole[40+i]==byte(55,i));
  puts("EXPLORER152 explicit verification, exact progress and cancel PASS");
  puts("EXPLORER151 verified streaming snapshot, lock and media loss PASS");
  puts("EXPLORER140 scoped verified prefix, identity refusal and no leaked grant PASS");
  ex112_discard(&q);
  assert(!q.scope.active&&!q.id&&q.serial==req);
  puts("EXPLORER112 deferred actual rows, SDK wire, identity and retirement PASS");
#endif
  assert(writes==initial_writes);
  assert(po64_create_empty(&service,snap,&(struct sd64_key){.parent=5,.length=1,.name={'x'}},7)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&actual)==PO64_STALE);
  ex111_close(&scope);
  assert(po64_snapshot(&service,&snap)==PO64_OK);
  assert(ex111_open(&scope,&service,&users,peer,32,131072,5)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,1,&actual)==PO64_OK&&actual.entry.target==7);
  ex111_close(&scope);
  assert(po64_change_file(&service,snap,&actual,0)==PO64_OK);
  assert(po64_snapshot(&service,&snap)==PO64_OK);
  puts("EXPLORER111 real scoped directory navigation, owner denial, mutation refresh PASS");
 }
#endif
 assert(po64_child_at(&service,snap,5,0,&inner_row)==PO64_OK);
 before=writes;
 assert(po64_change_directory(&service,snap,&inner_row,0)==PO64_DENIED&&writes==before);
 nested.parent=1;
 assert(po64_change_directory(&service,snap,&inner_row,&nested)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,6,0,&file_row)==PO64_OK&&file_row.entry.target==2);


 assert(po64_change_file(&service,snap,&file_row,&d)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,3,&inner_row)==PO64_OK&&inner_row.entry.target==6);
 assert(po64_change_directory(&service,snap,&inner_row,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,2,&folder_row)==PO64_OK&&folder_row.entry.target==5);
 assert(po64_change_directory(&service,snap,&folder_row,0)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();check('d',2,2,513,55);check('b',3,1,513,44);
 read_only();assert(po64_mount(&service,&b,&l,&w,nodes,128,current,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);before=writes;
 assert(po64_child_at(&service,snap,1,2,&folder_row)==PO64_END);
 assert(po64_mkdir(&service,snap,&folder,7)==PO64_DENIED&&writes==before);
 assert(po64_unmount(&service)==PO64_OK);
 /* Stage 48: multi-window copy, independent destination, corruption refusal. */
 reopen();
 p=(struct pattern){77,UINT64_MAX,0};
 const uint64_t big=SFS64_WINDOW_BYTES+17;
 assert(put('g',7,0,big,&p)==PP64_OK);
 reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 struct sd64_key g=key('g'),h=key('h'),j=key('j'),z=key('z');
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,2,&file_row)==PO64_OK&&file_row.entry.target==7);
 before=writes;
 assert(po64_copy_file(&service,snap,&file_row,&k,8)==PO64_DENIED&&writes==before);
 assert(po64_copy_file(&service,snap,&file_row,&h,2)==PO64_DENIED&&writes==before);
 file_row.bytes++;
 assert(po64_copy_file(&service,snap,&file_row,&h,8)==PO64_STALE&&writes==before);
 file_row.bytes--;
 assert(po64_grant(&service,10,&g,7,1,&token)==PO64_OK);
 assert(po64_copy_file(&service,snap,&file_row,&h,8)==PO64_OK);
 assert(po64_read(&service,10,token,accept,0)==PO64_DENIED);
 assert(po64_copy_file(&service,snap,&file_row,&j,9)==PO64_STALE);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();check('g',7,1,big,77);check('h',8,1,big,77);
 /* A write to a copy must not modify the source. */
 p=(struct pattern){88,UINT64_MAX,0};
 assert(put('h',8,1,513,&p)==PP64_OK);reopen();
 check('g',7,1,big,77);check('h',8,2,513,88);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_create_empty(&service,snap,&z,9)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,4,&created)==PO64_OK&&created.entry.target==9);
 assert(po64_copy_file(&service,snap,&created,&j,10)==PO64_OK);
 assert(po64_unmount(&service)==PO64_OK);
 reopen();check('z',9,1,0,0);check('j',10,1,0,0);
 /* Corrupt the final window of the source, not its metadata. A provisional
  * first window may have been written, but no destination is published. */
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,2,&file_row)==PO64_OK&&file_row.entry.target==7);
 assert(ip64_export(&b,7,l.inode,&w.pair.inode.root,7,&w.source,&len)==IP64_OK);
 assert(sfs64_map_decode(w.source.map,len,F,1,&m));
 assert(sfs64_map_chunk(&m,big-1,1,&extent,&local,&take));
 disk[2+D+I+extent.first+local/512][local%512]^=1;
 struct sd64_key bad=key('q');uint64_t seq=snap.sequence;
 assert(po64_copy_file(&service,snap,&file_row,&bad,11)==PO64_CORRUPT&&!service.active);
 reopen();assert(pair.sequence==seq);
 uint64_t absent=0;uint8_t absent_kind=0;
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&bad,w.pair.dw.page,&absent,&absent_kind)==SD64_MISSING);
 check('h',8,2,513,88);
 /* Stage 49: explicitly new ID-managed volume, not an in-place upgrade. */
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
 reopen();assert(pair.id_floor==1);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);before=writes;
 assert(po64_create_empty(&service,snap,&a,8)==PO64_DENIED&&writes==before);
 assert(po64_create_empty(&service,snap,&a,0)==PO64_OK&&service.pair.id_floor==2);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==2);
 assert(po64_change_file(&service,snap,&row,0)==PO64_OK&&service.pair.id_floor==2);
 assert(po64_unmount(&service)==PO64_OK);reopen();assert(pair.id_floor==2);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);before=writes;
 assert(po64_create_empty(&service,snap,&a,2)==PO64_DENIED&&writes==before);
 assert(po64_mkdir(&service,snap,&folder,0)==PO64_OK&&service.pair.id_floor==3);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_create_empty(&service,snap,&a,0)==PO64_OK&&service.pair.id_floor==4);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,1,0,&row)==PO64_OK&&row.entry.target==4);
 assert(po64_copy_file(&service,snap,&row,&h,0)==PO64_OK&&service.pair.id_floor==5);
 assert(po64_unmount(&service)==PO64_OK);reopen();assert(pair.id_floor==5);
 check('a',4,1,0,0);check('h',5,1,0,0);
 /* Damage to latest receipt is not allowed to roll the watermark back. */
 disk[pair.slot][112]^=1;
 assert(pp64_mount(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_CORRUPT);
 reopen();assert(pair.id_floor==5);
#ifdef STYLEOS_EXPLORER_119_TEST
 {
  assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
  struct ex111_scope scope={0};
  struct po64_row item;
  uint32_t peer=0;
  for(unsigned i=0;i<PR_MAX_PROCESSES;++i)
   if(users.owners[i].session_id==2)peer=users.owners[i].pid;
  assert(peer&&usr_select(&users,2)==USR_OK);
  assert(ex111_open(&scope,&service,&users,peer,32,131072,1)==PO64_OK);
  unsigned old_writes=writes;
  assert(ex119_edit(&scope,peer,32,131072,EX119_DIRECTORY,0,0,0,0,(const uint8_t *)"z",1)==PO64_DENIED);
  assert(ex119_allow_edit(&scope,peer,33,131072)==PO64_DENIED);
  assert(ex119_allow_edit(&scope,peer,32,131072)==PO64_OK);
  assert(ex119_edit(&scope,peer,32,131072,EX119_FILE,0,0,0,0,(const uint8_t *)"../x",4)==PO64_INVALID);
  assert(ex119_edit(&scope,peer,32,131072,EX119_FILE,0,0,0,0,(const uint8_t *)"a",1)==PO64_DENIED);
  assert(writes==old_writes);
  assert(ex119_edit(&scope,peer,32,131072,EX119_DIRECTORY,0,0,0,0,(const uint8_t *)"z",1)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,3,&item)==PO64_OK&&item.entry.target==6);
  old_writes=writes;
  assert(ex119_edit(&scope,peer,32,131072,EX131_MARK_COPY,3,6,0,0,(const uint8_t *)"z",1)==PO64_OK);
  assert(ex111_enter(&scope,peer,32,131072,3)==PO64_OK);
  assert(ex119_edit(&scope,peer,32,131072,EX131_PASTE,3,6,0,0,(const uint8_t *)"self",4)==PO64_DENIED);
  assert(ex111_up(&scope,peer,32,131072)==PO64_OK);
  assert(ex119_edit(&scope,peer,32,131072,EX131_MARK_MOVE,3,6,0,0,(const uint8_t *)"z",1)==PO64_OK);
  assert(ex111_enter(&scope,peer,32,131072,3)==PO64_OK);
  assert(ex119_edit(&scope,peer,32,131072,EX131_PASTE,3,6,0,0,(const uint8_t *)"self",4)==PO64_DENIED);
  assert(writes==old_writes);
  assert(ex119_edit(&scope,peer,32,131072,EX119_FILE,0,0,0,0,(const uint8_t *)"p",1)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&item)==PO64_OK&&item.entry.target==7&&item.revision==1);
  old_writes=writes;
  assert(ex119_edit(&scope,peer,32,131072,EX119_RENAME,0,8,1,0,(const uint8_t *)"q",1)==PO64_STALE);
  assert(ex119_edit(&scope,peer,32,131072,EX119_MOVE_UP,0,7,1,1,(const uint8_t *)"q",1)==PO64_INVALID);
  assert(writes==old_writes);
  assert(ex119_edit(&scope,peer,32,131072,EX119_RENAME,0,7,1,0,(const uint8_t *)"q",1)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&item)==PO64_OK&&item.entry.key.name[0]=='q');
  assert(ex119_edit(&scope,peer,32,131072,EX119_MOVE_UP,0,7,item.revision,0,(const uint8_t *)"q",1)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&item)==PO64_END);
  assert(ex111_up(&scope,peer,32,131072)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,3,&item)==PO64_OK&&item.entry.target==7);
  assert(ex119_edit(&scope,peer,32,131072,EX119_DELETE,3,7,item.revision,0,0,0)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,3,&item)==PO64_OK&&item.entry.target==6);
  assert(ex119_edit(&scope,peer,32,131072,EX119_DELETE,3,6,0,0,0,0)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,3,&item)==PO64_END);
  assert(po64_snapshot(&service,&snap)==PO64_OK);
  assert(po64_create_empty(&service,snap,&(struct sd64_key){.parent=1,.length=1,.name={'v'}},0)==PO64_OK);
  assert(ex111_row(&scope,peer,32,131072,0,&item)==PO64_STALE);
  assert(ex119_refresh(&scope,peer,32,131072)==PO64_OK&&scope.depth==1);
  assert(ex111_row(&scope,peer,32,131072,3,&item)==PO64_OK&&item.entry.target==8);
  assert(ex119_edit(&scope,peer,32,131072,EX119_DELETE,3,8,item.revision,0,0,0)==PO64_OK);
  ex111_close(&scope);
  assert(po64_unmount(&service)==PO64_OK);
  reopen();assert(pair.id_floor==8);
#ifdef STYLEOS_EXPLORER_120_TEST
  assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
  struct ex112_queue q={0};
  struct sty_ex_receipt at={0};
  uint8_t request[STY_EX_EDIT_BYTES],receipt[STY_EX_RECEIPT_BYTES];
  uint64_t id=0,prior_id=0;
  assert(ex111_open(&q.scope,&service,&users,peer,32,131072,1)==PO64_OK);
  assert(ex112_submit(&q,peer,32,131072,6,0,&id)==PO64_OK&&ex112_pump(&q));
  assert(ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt)==PO64_OK);
  assert(sty_ex_receipt_decode(receipt,sizeof receipt,&at)&&at.directory==1);
  assert(sty_ex_edit_encode(request,sizeof request,STY_EX_NEW_FILE,0,at,0,0,0,(const uint8_t *)"z",1));
  assert(ex120_submit_edit(&q,peer,32,131072,request,sizeof request,&id)==PO64_DENIED);
  assert(ex119_allow_edit(&q.scope,peer,32,131072)==PO64_OK);
  request[319]=1;
  assert(ex120_submit_edit(&q,peer,32,131072,request,sizeof request,&id)==PO64_INVALID);
  request[319]=0;
  old_writes=writes;unsigned old_reads=reads;
  assert(ex120_submit_edit(&q,peer,33,131072,request,sizeof request,&id)==PO64_DENIED);
  assert(ex120_submit_edit(&q,peer,32,131072,request,sizeof request,&id)==PO64_OK);
  assert(ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt)==PO64_BUSY);
  assert(writes==old_writes&&reads==old_reads);
  request[64]='y'; /* caller changes buffer after submit; queued copy immutable */
  assert(ex112_pump(&q));
  assert(ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt-1)==PO64_INVALID);
  assert(ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt)==PO64_OK);
  assert(ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt)==PO64_DENIED);
  assert(ex120_submit_edit(&q,peer,32,131072,request,sizeof request,&id)==PO64_STALE);
  assert(sty_ex_receipt_decode(receipt,sizeof receipt,&at)&&at.directory==1);
  assert(ex111_row(&q.scope,peer,32,131072,3,&item)==PO64_OK&&item.entry.target==9&&item.entry.key.name[0]=='z');
  assert(sty_ex_edit_encode(request,sizeof request,STY_EX_DELETE,0,at,3,9,item.revision,0,0));
  prior_id=id;
  assert(ex120_submit_edit(&q,peer,32,131072,request,sizeof request,&id)==PO64_OK&&id>prior_id);
  assert(ex112_pump(&q)&&ex112_take(&q,peer,32,131072,id,receipt,sizeof receipt)==PO64_OK);
  assert(ex111_row(&q.scope,peer,32,131072,3,&item)==PO64_END);
  assert(ex111_row(&q.scope,peer,32,131072,0,&item)==PO64_OK&&item.entry.kind==SD64_FILE);
  old_writes=writes;
  assert(ex119_edit(&q.scope,peer,33,131072,EX131_MARK_COPY,0,item.entry.target,item.revision,0,item.entry.key.name,item.entry.key.length)==PO64_DENIED);
  assert(ex119_edit(&q.scope,peer,32,131072,EX131_PASTE,0,item.entry.target,item.revision,0,(const uint8_t *)"zz",2)==PO64_STALE);
  assert(ex119_edit(&q.scope,peer,32,131072,EX131_MARK_COPY,0,item.entry.target,item.revision,0,item.entry.key.name,item.entry.key.length)==PO64_OK);
  assert(ex119_edit(&q.scope,peer,32,131072,EX131_PASTE,0,item.entry.target+1,item.revision,0,(const uint8_t *)"zz",2)==PO64_STALE);
  assert(ex119_edit(&q.scope,peer,32,131072,EX131_PASTE,0,item.entry.target,item.revision,0,item.entry.key.name,item.entry.key.length)==PO64_DENIED);
  assert(ex119_refresh(&q.scope,peer,32,131072)==PO64_OK);
  assert(ex119_edit(&q.scope,peer,32,131072,EX131_PASTE,0,item.entry.target,item.revision,0,(const uint8_t *)"zz",2)==PO64_STALE);
  assert(writes==old_writes);
  ex112_discard(&q);
  assert(po64_unmount(&service)==PO64_OK);reopen();assert(pair.id_floor==9);
  puts("EXPLORER120 deferred namespace wire, immutable input, stale refusal and durable receipt PASS");
#endif
  check('a',4,1,0,0);check('h',5,1,0,0);
  puts("EXPLORER119 scoped namespace edits, refresh and durable preservation PASS");
 }
#endif
#ifdef STYLEOS_NATIVE_FILE_86_TEST
 native_file86();
#ifdef STYLEOS_NATIVE_FILE_87_TEST
 native_file87();
#ifdef STYLEOS_NATIVE_FILE_89_TEST
 native_file89();
#ifdef STYLEOS_NATIVE_FILE_98_TEST
 write98();
#ifdef STYLEOS_NATIVE_FILE_99_TEST
 write99();
#ifdef STYLEOS_NATIVE_FILE_100_TEST
 write100();
#ifdef STYLEOS_NATIVE_FILE_101_TEST
 stream_read101();
#ifdef STYLEOS_NATIVE_FILE_102_TEST
 stream_test102();
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
 /* Atomic new draft: managed ID, exact payload and stale/collision denial. */
 reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key draft129=key('w');struct po64_row created129={0};
 uint64_t next129=service.pair.id_floor+1;
 p=(struct pattern){91,UINT64_MAX,0};before=writes;
 assert(po64_create_file(&service,snap,&a,513,source,&p,&created129)==PO64_DENIED&&writes==before&&!created129.entry.target);
 assert(po64_create_file(&service,snap,&draft129,513,source,&p,&created129)==PO64_OK);
 assert(created129.entry.target==next129&&created129.revision==1&&created129.bytes==513);
 before=writes;
 assert(po64_create_file(&service,snap,&draft129,513,source,&p,&created129)==PO64_STALE&&writes==before);
 assert(po64_unmount(&service)==PO64_OK);reopen();check('w',next129,1,513,91);
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key cancelled129=key('v');struct po64_row sentinel129={0};
 p.cancel=0;
 assert(po64_create_file(&service,snap,&cancelled129,513,source,&p,&sentinel129)!=PO64_OK&&!sentinel129.entry.target);
 reopen();
 assert(pair.id_floor==next129);
 uint64_t absent129=0;uint8_t kind129=0;
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&cancelled129,w.pair.dw.page,&absent129,&kind129)==SD64_MISSING);
 check('w',next129,1,513,91);
 puts("STYLEFS 129 ATOMIC DRAFT PASS");
 /* Real nested source, independent cloned identity, content and collision. */
 {
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key tree=key('m'),target=key('n');
 uint64_t root_id=service.pair.id_floor+1;
 assert(po64_mkdir(&service,snap,&tree,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key child={.parent=root_id,.length=1,.name={'f'}};
 p=(struct pattern){71,UINT64_MAX,0};
 assert(po64_create_file(&service,snap,&child,513,source,&p,&created129)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key sub={.parent=root_id,.length=1,.name={'s'}};
 uint64_t sub_id=service.pair.id_floor+1;
 assert(po64_mkdir(&service,snap,&sub,0)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct sd64_key nested={.parent=sub_id,.length=1,.name={'t'}};
 p=(struct pattern){73,UINT64_MAX,0};
 assert(po64_create_file(&service,snap,&nested,515,source,&p,&created129)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 struct po64_row original={.entry={tree,root_id,SD64_DIRECTORY}};
 before=writes;
 assert(po131_copy_tree(&service,snap,&original,&tree)==PO64_DENIED&&writes==before);
 struct sd64_key inside={.parent=sub_id,.length=1,.name={'r'}};
 assert(po131_copy_tree(&service,snap,&original,&inside)==PO64_DENIED&&writes==before);
 uint64_t copy_id=service.pair.id_floor+1,seq=snap.sequence;
 struct po131_tree job={0};
 assert(po131_tree_begin(&service,snap,&original,&target,&job)==PO64_OK);
 assert(job.active&&job.done==1&&job.total==4&&job.bytes_done==0&&job.bytes_total==1028&&job.at.sequence==seq+1);
 assert(po131_tree_begin(&service,job.at,&original,&target,&job)==PO64_INVALID);
 uint64_t absent=0;uint8_t kind=0;
 while(job.active){
  assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&target,w.pair.dw.page,&absent,&kind)==SD64_MISSING);
  uint64_t step_seq=job.at.sequence;unsigned step_done=job.done;
  assert(po131_tree_step(&service,&job)==PO64_OK);
  assert(job.at.sequence>=step_seq&&job.at.sequence-step_seq<=1&&job.done>=step_done&&job.done-step_done<=1);
  assert(job.bytes_done<=job.bytes_total);
 }
 assert(job.done==4&&job.bytes_done==1028);
 assert(po131_tree_step(&service,&job)==PO64_INVALID);
 assert(po64_snapshot(&service,&snap)==PO64_OK&&snap.sequence==seq+5&&service.pair.id_floor==copy_id+3);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(po64_child_at(&service,snap,copy_id,0,&row)==PO64_OK&&row.entry.target==copy_id+1&&row.bytes==513&&row.revision==1);
 assert(po64_child_at(&service,snap,copy_id,1,&row)==PO64_OK&&row.entry.target==copy_id+2&&row.entry.kind==SD64_DIRECTORY);
 assert(po64_child_at(&service,snap,copy_id+2,0,&row)==PO64_OK&&row.entry.target==copy_id+3&&row.bytes==515&&row.revision==1);
 assert(po64_child_at(&service,snap,sub_id,0,&row)==PO64_OK&&row.entry.target==sub_id+1&&row.bytes==515);
 /* A foreign namespace commit invalidates the cursor; never finish the
  * named copy from an old snapshot or automatically overwrite anything. */
 struct sd64_key interrupted=key('j'),other=key('i');
 po131_tree_abandon(&job);
 assert(po131_tree_begin(&service,snap,&original,&interrupted,&job)==PO64_OK&&job.active);
 assert(po131_tree_step(&service,&job)==PO64_OK&&job.done==2&&job.bytes_done==513);
 assert(po64_create_empty(&service,job.at,&other,0)==PO64_OK);
 before=writes;
 assert(po131_tree_step(&service,&job)==PO64_UNCERTAIN&&!job.active&&writes==before);
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&interrupted,w.pair.dw.page,&absent,&kind)==SD64_MISSING);
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&job.stage,w.pair.dw.page,&absent,&kind)==SD64_OK&&absent==job.first&&kind==SD64_DIRECTORY);
 po131_tree_abandon(&job);
 assert(!job.active&&!job.service);
#ifdef STYLEOS_EXPLORER_120_TEST
 /* Exact live request owner; cancellation before and after staging, no
  * disk I/O in progress/cancel; final take remains single-use. */
 struct ex112_queue queue={0};
 uint32_t owner=0;
 for(unsigned i=0;i<PR_MAX_PROCESSES;++i)
  if(users.owners[i].session_id==2)owner=users.owners[i].pid;
 assert(owner&&usr_select(&users,2)==USR_OK);
 assert(ex111_open(&queue.scope,&service,&users,owner,32,131072,1)==PO64_OK);
 assert(ex119_allow_edit(&queue.scope,owner,32,131072)==PO64_OK);
 struct sd64_key stages[2]={0};uint64_t stage_ids[2]={0};
 uint8_t packet[STY_EX_EDIT_BYTES],progress[STY_EX_PROGRESS_BYTES],result[STY_EX_RECEIPT_BYTES];
 for(unsigned pass=0;pass<3;++pass){
  uint64_t ordinal=0;
  do{assert(ex111_row(&queue.scope,owner,32,131072,ordinal,&row)==PO64_OK);if(row.entry.target==root_id)break;++ordinal;}while(ordinal<128);
  assert(row.entry.target==root_id&&row.entry.kind==SD64_DIRECTORY);
  assert(ex119_edit(&queue.scope,owner,32,131072,EX131_MARK_COPY,ordinal,root_id,0,0,(const uint8_t *)"m",1)==PO64_OK);
  struct sty_ex_receipt loc={queue.scope.snapshot.mount,queue.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_PASTE,0,loc,ordinal,root_id,0,(const uint8_t *)"l",1));
  uint64_t request_id;
  assert(!ex131_poll_input(&queue,owner,32,131072));
  assert(ex120_submit_edit(&queue,owner,32,131072,packet,sizeof packet,&request_id)==PO64_OK);
  assert(ex131_poll_input(&queue,owner,32,131072));
  assert(ex131_pause(&queue,owner,33,131072,request_id,true)==PO64_DENIED);
  assert(ex131_pause(&queue,owner,32,131072,request_id+1,true)==PO64_DENIED);
  if(pass){
   if(pass==2)assert(ex131_pause(&queue,owner,32,131072,request_id,true)==PO64_OK);
   assert(ex112_pump(&queue)&&queue.tree.active);
   stages[pass-1]=queue.tree.stage;stage_ids[pass-1]=queue.tree.first;
   if(pass==2){
    unsigned frozen_w=writes,frozen_r=reads;
    for(unsigned i=0;i<20;++i)assert(!ex112_pump(&queue));
    assert(writes==frozen_w&&reads==frozen_r&&queue.tree.done==1);
    assert(ex131_progress(&queue,owner,32,131072,request_id,progress,sizeof progress)==PO64_OK);
    assert(!ex131_poll_input(&queue,owner,32,131072));
    assert(ex131_pause(&queue,owner,32,131072,request_id,false)==PO64_OK);
    assert(ex131_poll_input(&queue,owner,32,131072));
    assert(ex112_pump(&queue)&&queue.tree.active&&queue.file.writer.active&&service.busy&&queue.tree.done==1);
    assert(ex112_pump(&queue)&&queue.file_staged&&queue.file.writer.offset==513&&queue.tree.done==1);
    struct sty_ex_progress mid;
    assert(ex131_progress(&queue,owner,32,131072,request_id,progress,sizeof progress)==PO64_OK);
    assert(sty_ex_progress_decode(progress,sizeof progress,&mid)&&mid.done==1&&mid.total==4&&mid.bytes_done==513&&mid.bytes_total==1028);
    assert(ex112_pump(&queue)&&queue.tree.active&&!service.busy&&queue.tree.done==2&&queue.tree.bytes_done==513);
   }
   assert(ex131_pause(&queue,owner,32,131072,request_id,true)==PO64_OK);
   assert(ex112_take(&queue,owner,32,131072,request_id,result,sizeof result)==PO64_BUSY);
   assert(ex131_poll_input(&queue,owner,32,131072));
  }
  unsigned w0=writes,r0=reads;
  assert(ex131_poll_input(&queue,owner,32,131072));
  assert(!ex131_poll_input(&queue,owner,33,131072));
  assert(!ex131_poll_input(&queue,owner,32,135168));
  assert(!ex131_poll_input(&queue,0,32,131072));
  assert(ex131_progress(&queue,owner,33,131072,request_id,progress,sizeof progress)==PO64_DENIED);
  assert(ex131_progress(&queue,owner,32,131072,request_id+1,progress,sizeof progress)==PO64_DENIED);
  assert(ex131_progress(&queue,owner,32,131072,request_id,progress,sizeof progress)==(pass?PO64_OK:PO64_BUSY));
  if(pass){
   struct sty_ex_progress decoded;
   assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.done==pass&&decoded.total==4&&decoded.bytes_done==(pass==2?513u:0u)&&decoded.bytes_total==1028);
   assert(!ex131_poll_input(&queue,owner,32,131072));
   for(unsigned i=0;i<20;++i)assert(!ex112_pump(&queue));
   assert(writes==w0&&reads==r0);
  }
  assert(ex131_cancel(&queue,owner,33,131072,request_id)==PO64_DENIED);
  assert(ex131_cancel(&queue,owner,32,131072,request_id)==PO64_OK);
  assert(ex131_cancel(&queue,owner,32,131072,request_id)==PO64_END);
  assert(ex131_pause(&queue,owner,32,131072,request_id,false)==PO64_END);
  assert(ex131_poll_input(&queue,owner,32,131072));
  for(unsigned j=0;j<20;++j)assert(!ex112_pump(&queue));
  assert(writes==w0&&reads==r0);
  assert(ex112_take(&queue,owner,32,131072,request_id,result,sizeof result)==PO64_CANCELLED);
  assert(!ex131_poll_input(&queue,owner,32,131072));
  assert(ex112_take(&queue,owner,32,131072,request_id,result,sizeof result)==PO64_DENIED);
 }
 ex112_discard(&queue);
 struct sd64_key unfinished=key('l');
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&unfinished,w.pair.dw.page,&absent,&kind)==SD64_MISSING);
 /* Independent cold reopen: the final name is absent; the first stage is
  * empty and the second contains only its durably completed file. */
 assert(po64_unmount(&service)==PO64_OK);reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&unfinished,w.pair.dw.page,&absent,&kind)==SD64_MISSING);
 for(unsigned j=0;j<2;++j){
  assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&stages[j],w.pair.dw.page,&absent,&kind)==SD64_OK&&absent==stage_ids[j]&&kind==SD64_DIRECTORY);
  if(!j)assert(po64_child_at(&service,snap,stage_ids[j],0,&row)==PO64_END);
  else{
   assert(po64_child_at(&service,snap,stage_ids[j],0,&row)==PO64_OK&&row.entry.target==stage_ids[j]+1&&row.bytes==513&&row.revision==1);
   assert(po64_child_at(&service,snap,stage_ids[j],1,&row)==PO64_END);
   struct sd64_key staged_child={.parent=stage_ids[j],.length=1,.name={'f'}};
   uint64_t grant=0;struct pattern verify={71,UINT64_MAX,0};
   assert(po64_grant(&service,101,&staged_child,stage_ids[j]+1,1,&grant)==PO64_OK);
   assert(po64_read(&service,101,grant,sink,&verify)==PO64_OK&&verify.seen==513);
   assert(po64_revoke(&service,101,grant)==PO64_OK);
  }
 }
 assert(po64_child_at(&service,snap,root_id,0,&row)==PO64_OK&&row.entry.target==root_id+1&&row.bytes==513&&row.revision==1);
 uint64_t source_grant=0;struct pattern source_verify={71,UINT64_MAX,0};
 assert(po64_grant(&service,101,&child,root_id+1,1,&source_grant)==PO64_OK);
 assert(po64_read(&service,101,source_grant,sink,&source_verify)==PO64_OK&&source_verify.seen==513);
 assert(po64_revoke(&service,101,source_grant)==PO64_OK);
 puts("EXPLORER13119 cancellation before begin, after stage and after file; cold partial and source bytes PASS");
 /* Cancel an active nested file after staging its bytes but before commit.
  * A separate retirement pass exercises the exact same exclusive cursor. */
 assert(ex111_open(&queue.scope,&service,&users,owner,32,131072,1)==PO64_OK);
 assert(ex119_allow_edit(&queue.scope,owner,32,131072)==PO64_OK);
 struct sd64_key nested_stages[2];uint64_t nested_ids[2];
 for(unsigned pass=0;pass<2;++pass){
  uint64_t ordinal=0;
  do{assert(ex111_row(&queue.scope,owner,32,131072,ordinal,&row)==PO64_OK);if(row.entry.target==root_id)break;++ordinal;}while(ordinal<128);
  assert(row.entry.target==root_id);
  assert(ex119_edit(&queue.scope,owner,32,131072,EX131_MARK_COPY,ordinal,root_id,0,0,(const uint8_t *)"m",1)==PO64_OK);
  struct sty_ex_receipt loc={queue.scope.snapshot.mount,queue.scope.snapshot.sequence,1};
  assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_PASTE,0,loc,ordinal,root_id,0,(const uint8_t *)"l",1));
  uint64_t request_id=0;
  assert(ex120_submit_edit(&queue,owner,32,131072,packet,sizeof packet,&request_id)==PO64_OK);
  assert(ex112_pump(&queue)&&queue.tree.active);
  nested_stages[pass]=queue.tree.stage;nested_ids[pass]=queue.tree.first;
  assert(ex112_pump(&queue)&&queue.file.writer.active&&service.copy==&queue.file);
  assert(ex112_pump(&queue)&&queue.file_staged&&queue.file.writer.offset==513);
  unsigned w0=writes,r0=reads;
  assert(ex131_pause(&queue,owner,32,131072,request_id,true)==PO64_OK);
  for(unsigned i=0;i<20;++i)assert(!ex112_pump(&queue));
  assert(writes==w0&&reads==r0);
  if(!pass){
   assert(ex131_cancel(&queue,owner,32,131072,request_id)==PO64_OK&&service.busy);
   assert(ex131_cancel(&queue,owner,32,131072,request_id)==PO64_END);
   assert(writes==w0&&reads==r0);
   assert(ex112_pump(&queue)&&!service.busy&&!queue.tree.active&&!queue.file.writer.active);
   assert(ex112_take(&queue,owner,32,131072,request_id,result,sizeof result)==PO64_CANCELLED);
  }else{
   ex112_discard(&queue);assert(!service.busy&&!service.copy&&!queue.scope.active);
  }
  assert(writes==w0);
 }
 ex112_discard(&queue);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 assert(po64_snapshot(&service,&snap)==PO64_OK);
 for(unsigned pass=0;pass<2;++pass){
  assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&nested_stages[pass],w.pair.dw.page,&absent,&kind)==SD64_OK&&absent==nested_ids[pass]);
  assert(po64_child_at(&service,snap,nested_ids[pass],0,&row)==PO64_END);
 }
 assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&unfinished,w.pair.dw.page,&absent,&kind)==SD64_MISSING);
 assert(po64_grant(&service,101,&child,root_id+1,1,&source_grant)==PO64_OK);
 source_verify=(struct pattern){71,UINT64_MAX,0};
 assert(po64_read(&service,101,source_grant,sink,&source_verify)==PO64_OK&&source_verify.seen==513);
 assert(po64_revoke(&service,101,source_grant)==PO64_OK);
 puts("EXPLORER13126 nested file streamed progress, paused cancel, retirement, cold absence and source PASS");
 /* Actual deferred single-file copy, exact scope and retirement.
  * The existing 513-byte w is an independent nonempty source. */
 assert(ex111_open(&queue.scope,&service,&users,owner,32,131072,1)==PO64_OK);
 assert(ex119_allow_edit(&queue.scope,owner,32,131072)==PO64_OK);
 uint64_t file_ordinal=0;
 do{assert(ex111_row(&queue.scope,owner,32,131072,file_ordinal,&row)==PO64_OK);
  if(row.entry.target==next129)break;
  ++file_ordinal;
 }while(file_ordinal<128);
 assert(row.entry.target==next129&&row.bytes==513&&row.revision==1);
 struct sty_ex_receipt loc={queue.scope.snapshot.mount,queue.scope.snapshot.sequence,1};
 const struct sd64_key file_dest={.parent=1,.length=9,.name="copy13124"};
 uint64_t copy_req=0,new_file_id=service.pair.id_floor+1;
 assert(sty_ex_edit_encode(packet,sizeof packet,STY_EX_COPY_FILE,0,loc,file_ordinal,row.entry.target,row.revision,file_dest.name,file_dest.length));
 for(unsigned pass=0;pass<3;++pass){
  unsigned w0=writes,r0=reads;
  assert(ex120_submit_edit(&queue,owner,32,131072,packet,sizeof packet,&copy_req)==PO64_OK);
  assert(ex131_pause(&queue,owner,32,131072,copy_req,true)==PO64_OK);
  assert(writes==w0&&reads==r0);
  assert(ex112_pump(&queue)&&queue.file.writer.active&&service.busy);
  assert(ex131_progress(&queue,owner,32,131072,copy_req,progress,sizeof progress)==PO64_OK);
  struct sty_ex_progress decoded;
  assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.total==1&&!decoded.done&&!decoded.bytes_done&&decoded.bytes_total==513);
  w0=writes;r0=reads;
  assert(!ex112_pump(&queue)&&writes==w0&&reads==r0);
  assert(!ex131_poll_input(&queue,owner,32,131072));
  assert(ex131_pause(&queue,owner,32,131072,copy_req,false)==PO64_OK);
  assert(ex112_pump(&queue)&&queue.file_staged&&queue.file.writer.offset==513);
  assert(ex112_take(&queue,owner,32,131072,copy_req,result,sizeof result)==PO64_BUSY);
  assert(ex131_progress(&queue,owner,32,131072,copy_req,progress,sizeof progress)==PO64_OK);
  assert(sty_ex_progress_decode(progress,sizeof progress,&decoded)&&decoded.bytes_done==513&&!decoded.done);
  if(!pass){
   w0=writes;r0=reads;
   assert(ex131_cancel(&queue,owner,33,131072,copy_req)==PO64_DENIED);
   assert(ex131_cancel(&queue,owner,32,131072,copy_req)==PO64_OK);
   assert(writes==w0&&reads==r0&&service.busy);
   assert(ex112_pump(&queue)&&!service.busy);
   assert(ex112_take(&queue,owner,32,131072,copy_req,result,sizeof result)==PO64_CANCELLED);
  }else if(pass==1){
   ex112_discard(&queue);assert(!service.busy&&!service.copy&&!queue.scope.active);
   assert(ex111_open(&queue.scope,&service,&users,owner,32,131072,1)==PO64_OK);
   assert(ex119_allow_edit(&queue.scope,owner,32,131072)==PO64_OK);
  }else{
   assert(ex112_pump(&queue)&&!service.busy);
   assert(ex112_take(&queue,owner,32,131072,copy_req,result,sizeof result)==PO64_OK);
  }
  assert(sd64_lookup(&b,7,l.dir,&w.pair.dir.root,&file_dest,w.pair.dw.page,&absent,&kind)==(pass==2?SD64_OK:SD64_MISSING));
 }
 ex112_discard(&queue);
 assert(po64_unmount(&service)==PO64_OK);reopen();
 assert(po64_mount_rw(&service,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);
 uint64_t copied_grant=0;struct pattern copied_verify={91,UINT64_MAX,0};
 assert(po64_grant(&service,101,&file_dest,new_file_id,1,&copied_grant)==PO64_OK);
 assert(po64_read(&service,101,copied_grant,sink,&copied_verify)==PO64_OK&&copied_verify.seen==513);
 puts("EXPLORER13124 queued file copy, pause, deferred cancel, retirement, cold bytes PASS");
#endif
 assert(po64_unmount(&service)==PO64_OK);
 puts("STYLEFS 131 BOUNDED TREE COPY PASS");
 }
 puts("STYLEFS 49 ID SERVICE PASS: explicit v2, auto allocate, no reuse after unlink and cold boot, folder and copy, damaged receipt refusal");
 puts("STYLEFS 48 COPY PASS: 32KiB+17, exact source, independent data, zero file, CRC rejection, no partial publication");
 puts("STYLEFS 47 DIRECTORY SERVICE PASS: mkdir, cross-parent move, cold reopen, cycle and nonempty refusal, empty rmdir");
 puts("STYLEFS 45 NAMESPACE SERVICE PASS: create, rename, unlink, stale snapshot, no overwrite, token invalidation, cold reopen, RO denial");
 puts("STYLEFS 36 OBJECT WRITE PASS: authorized replacement, readonly/wrong principal denial, revocation, cancellation, uncertain close");
 puts("STYLEFS 35 OBJECT SERVICE PASS: exact revision, principal isolation, revoke, reentry, stale grant, readonly media");
 copy13122();
 tree13127();
 deep_tree132();
#ifdef STYLEOS_DYNAMIC_FILE_114_TEST
 dynamic_file114();
#endif
 return 0;
}
