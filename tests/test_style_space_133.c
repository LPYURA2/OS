#include <styleos/style_space_restore_133.h>
#include <styleos/style_space_portable_path_133.h>
#include <styleos/style_space_portable_manifest_133.h>
#include <styleos/style_space_portable_wire_133.h>
#include <styleos/style_space_portable_export_133.h>
#include <styleos/style_space_portable_source_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=2+16*8,I=2+16*8,F=4096,N=2+D+I+F};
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
static struct po64_service fs;
static uint8_t image[140000],saved[140000],restored[140000],thesis[4096];
static size_t used,old_bytes,seen;static unsigned pass;static bool tamper,cancel_copy;
static uint64_t users,alice,bob;
static void put(uint8_t *p,uint64_t x,unsigned n){for(unsigned i=0;i<n;i++){p[i]=(uint8_t)x;x>>=8;}}
static void record(unsigned runtime,unsigned flags,int32_t x,int32_t y,const char *id,uint64_t schema,size_t bytes,unsigned salt){
 size_t n=strlen(id);assert(used+SP133_RECORD+n+bytes<=sizeof image);
 uint8_t *p=image+used;put(p,runtime,4);put(p+4,flags,4);put(p+8,(uint32_t)x,4);put(p+12,(uint32_t)y,4);put(p+16,640,4);put(p+20,400,4);
 put(p+24,n,8);put(p+32,schema,8);put(p+40,bytes,8);memcpy(p+48,id,n);
 for(size_t i=0;i<bytes;i++)p[48+n+i]=(uint8_t)(i*37u+(i>>8)+salt);
 used+=48+n+bytes;
}
static void header(uint64_t count){memcpy(image,"STYSPC01",8);put(image+8,count,8);put(image+16,used-SP133_HEADER,8);crypto_sha512(image+24,image+SP133_HEADER,used-SP133_HEADER);}
static void fixture(unsigned salt){used=SP133_HEADER;record(SP133_NATIVE,0,-80,40,"styleos.explorer",1,13,salt);record(SP133_WINSTYLE,SP133_MAXIMIZED|SP133_FOCUSED,100,20,"win.audio.project",2,131073,salt);record(SP133_NATIVE,SP133_MINIMIZED,20,0,"styleos.explorer",0,0,0);header(3);}
static bool reader(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>used||n>used-at||n>1024)return false;if(at==SP133_HEADER)pass++;memcpy(p,image+at,n);if(tamper&&pass>=2&&at+n==used)p[n-1]^=1;return true;}
static bool stopped(void *ctx){(void)ctx;return cancel_copy&&pass>=2;}
static struct po64_snapshot snap(void){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);return s;}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent,.length=(uint16_t)strlen(name)};memcpy(k.name,name,k.length);return k;}
static struct po64_row find(const struct sd64_key *k){struct po64_row r;assert(po159_lookup(&fs,snap(),k,&r)==PO64_OK);return r;}
static uint64_t mkdir(uint64_t parent,const char *name){struct sd64_key k=key(parent,name);assert(po64_mkdir(&fs,snap(),&k,0)==PO64_OK);return find(&k).entry.target;}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static void cold(uint64_t profile){if(fs.active)assert(po64_unmount(&fs)==PO64_OK);reopen();mount();assert(po132_restrict_profile(&fs,profile,users,profile==alice?1:2,1)==PO64_OK);}
static bool collect(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;if(at!=seen||n>sizeof restored-seen)return false;memcpy(restored+seen,p,n);seen+=n;return true;}
static bool recovered(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>seen||n>seen-at)return false;memcpy(p,restored+at,n);return true;}
static void read_exact(const struct sd64_key *k,const uint8_t *expected,size_t bytes){
 struct po64_row r=find(k);uint64_t t=0;seen=0;assert(r.bytes==bytes&&po64_grant(&fs,17,k,r.entry.target,r.revision,&t)==PO64_OK);
 assert(po64_read(&fs,17,t,collect,0)==PO64_OK&&seen==bytes&&!memcmp(expected,restored,bytes));assert(po64_revoke(&fs,17,t)==PO64_OK);
}
static void check(const struct sd64_key *k,const uint8_t *expected,size_t bytes){
 read_exact(k,expected,bytes);
 struct sp133_manifest m;struct sp133_window w;assert(sp133_verify(recovered,0,seen,&m)==PO64_OK&&m.count==3);
 assert(sp133_window_at(recovered,0,seen,1,&w)==PO64_OK&&w.runtime==SP133_WINSTYLE&&w.state_bytes==131073&&w.schema==2);
}
static enum po64_status save(const struct sd64_key *k,const struct po64_row *old){pass=0;return sp133_save(&fs,snap(),k,old,reader,0,used,stopped,0);}
static bool cancel_now(void *ctx){(void)ctx;return true;}
static void capture_test(void){
 struct sd64_key k=key(alice,"Captured");
 struct sp133_capture_window windows[40]={0};
 static uint8_t state[131073];
 for(size_t i=0;i<sizeof state;i++)state[i]=(uint8_t)(i*37u+(i>>8)+19);
 used=SP133_HEADER;
 for(unsigned i=0;i<40;i++){
  const char *id=i==1?"win.audio.project":"styleos.explorer";
  unsigned flags=i==1?SP133_MAXIMIZED|SP133_FOCUSED:i==39?SP133_MINIMIZED:0;
  unsigned runtime=i==1?SP133_WINSTYLE:SP133_NATIVE;
  size_t n=i==1?sizeof state:0;
  windows[i]=(struct sp133_capture_window){.runtime=runtime,.flags=flags,.x=(int32_t)i-20,.y=40,.width=640,.height=400,
    .identity=(const uint8_t *)id,.identity_bytes=strlen(id),.schema=n?2:0,.state=n?state:0,.state_bytes=n};
  record(runtime,flags,(int32_t)i-20,40,id,n?2:0,n,19);
 }
 header(40);
 unsigned before=writes;
 assert(sp133_capture_save(&fs,snap(),&k,0,windows,40,cancel_now,0)==PO64_CANCELLED&&writes==before);
 windows[39].flags=SP133_FOCUSED;
 assert(sp133_capture_save(&fs,snap(),&k,0,windows,40,0,0)==PO64_INVALID&&writes==before);
 windows[39].flags=SP133_MINIMIZED;
 windows[1].state=0;assert(sp133_capture_save(&fs,snap(),&k,0,windows,40,0,0)==PO64_INVALID&&writes==before);windows[1].state=state;
 assert(sp133_capture_save(&fs,snap(),&k,0,windows,40,0,0)==PO64_OK);
 cold(alice);read_exact(&k,image,used);
 struct sp133_manifest m;assert(sp133_verify(recovered,0,seen,&m)==PO64_OK&&m.count==40);
 struct po64_row old=find(&k);windows[0].x=-100;
 fail=writes+1;assert(sp133_capture_save(&fs,snap(),&k,&old,windows,40,0,0)!=PO64_OK);
 cold(alice);read_exact(&k,image,used);
 old=find(&k);assert(sp133_capture_save(&fs,snap(),&k,&old,windows,40,0,0)==PO64_OK);
 cold(alice);old=find(&k);seen=0;uint64_t t;assert(po64_grant(&fs,17,&k,old.entry.target,old.revision,&t)==PO64_OK);
 assert(po64_read(&fs,17,t,collect,0)==PO64_OK&&po64_revoke(&fs,17,t)==PO64_OK);
 struct sp133_window w;assert(sp133_window_at(recovered,0,seen,0,&w)==PO64_OK&&w.x==-100);
 cold(bob);assert(sp133_capture_save(&fs,snap(),&k,0,windows,40,0,0)==PO64_DENIED);
 cold(alice);old=find(&k);assert(sp133_capture_save(&fs,snap(),&k,&old,0,0,0,0)==PO64_OK);
 cold(alice);old=find(&k);assert(old.bytes==SP133_HEADER);seen=0;assert(po64_grant(&fs,17,&k,old.entry.target,old.revision,&t)==PO64_OK);
 assert(po64_read(&fs,17,t,collect,0)==PO64_OK&&po64_revoke(&fs,17,t)==PO64_OK);
 assert(sp133_verify(recovered,0,seen,&m)==PO64_OK&&!m.count);
 puts("SPACE133 streaming capture: 40 records, 131073 state bytes, independent byte comparison, cancellation, invalid focus and null state, failed write preserves old capture, cold replace, cross-profile refusal, empty capture PASS");
}
struct state_expect {size_t bytes;unsigned salt,calls;};
static enum po64_status validate_fixture_state(void *ctx,struct po64_service *f,struct po64_snapshot s,const uint8_t *p,size_t n){
 struct state_expect *e=ctx;e->calls++;
 if(f->namespace_account!=1||f->namespace_root!=alice||s.mount!=f->mount_id)return PO64_DENIED;
 if(n!=e->bytes)return PO64_INVALID;
 for(size_t i=0;i<n;i++)if(p[i]!=(uint8_t)(i*37u+(i>>8)+e->salt))return PO64_CORRUPT;
 return PO64_OK;
}
static void registered_restore_test(void){
 /* Distinct mock providers exercise a real mixed, disk-backed envelope.
  * These are validator fixtures, not applications installed in the OS. */
 struct state_expect a={13,7,0},b={131073,19,0};
 const struct sp133_restore_provider providers[]={
  {.runtime=SP133_NATIVE,.identity=(const uint8_t *)"fixture.notes",.identity_bytes=13,.schema=1,.validate=validate_fixture_state,.context=&a},
  {.runtime=SP133_NATIVE,.identity=(const uint8_t *)"fixture.game",.identity_bytes=12,.schema=3,.validate=validate_fixture_state,.context=&b}};
 used=SP133_HEADER;record(SP133_NATIVE,0,10,20,"fixture.notes",1,a.bytes,a.salt);
 record(SP133_NATIVE,SP133_FOCUSED,50,60,"fixture.game",3,b.bytes,b.salt);header(2);
 struct sd64_key k=key(alice,"Mixed-providers");assert(save(&k,0)==PO64_OK);cold(alice);read_exact(&k,image,used);
 struct sp133_restore_bytes data={restored,seen,seen};struct sp133_restore_item plan[2]={0};size_t count=99;unsigned before=writes;
 assert(sp133_restore_plan_registered(&fs,&data,providers,1,plan,2,&count)==PO64_DENIED&&count==99&&!a.calls&&!b.calls);
 struct sp133_restore_provider wrong[2]={providers[0],providers[1]};wrong[1].schema=4;
 assert(sp133_restore_plan_registered(&fs,&data,wrong,2,plan,2,&count)==PO64_DENIED&&count==99&&!a.calls&&!b.calls);
 struct sp133_restore_provider duplicates[3]={providers[0],providers[1],providers[0]};
 assert(sp133_restore_plan_registered(&fs,&data,duplicates,3,plan,2,&count)==PO64_INVALID&&count==99&&!a.calls&&!b.calls);
 assert(sp133_restore_plan_registered(&fs,&data,providers,2,plan,1,&count)==PO64_FULL&&count==99&&!a.calls&&!b.calls);
 assert(sp133_restore_plan(&fs,&data,plan,2,&count)==PO64_DENIED&&count==99);
 assert(sp133_restore_plan_registered(&fs,&data,providers,2,plan,2,&count)==PO64_OK&&count==2&&a.calls==1&&b.calls==1);
 assert(plan[0].provider==0&&plan[0].state_bytes==a.bytes&&plan[0].schema==1&&plan[0].bounds.x==10&&plan[0].flags==0);
 assert(plan[1].provider==1&&plan[1].state_bytes==b.bytes&&plan[1].schema==3&&plan[1].bounds.x==50&&plan[1].flags==SP133_FOCUSED);
 assert(plan[1].state==restored+SP133_HEADER+SP133_RECORD+13+a.bytes+SP133_RECORD+12);
 count=99;b.salt++;assert(sp133_restore_plan_registered(&fs,&data,providers,2,plan,2,&count)==PO64_CORRUPT&&count==99&&writes==before);b.salt--;
 restored[seen-1]^=1;unsigned calls=a.calls+b.calls;
 assert(sp133_restore_plan_registered(&fs,&data,providers,2,plan,2,&count)==PO64_CORRUPT&&count==99&&a.calls+b.calls==calls);restored[seen-1]^=1;
 cold(bob);before=writes;assert(sp133_restore_plan_registered(&fs,&data,providers,2,plan,2,&count)==PO64_DENIED&&count==99&&writes==before);cold(alice);
 puts("SPACE133 registered restore: two identities and schemas, 131073 state bytes, cold read, unknown/duplicate/schema/corrupt/foreign refusal, whole-plan validation before dispatch PASS");
}
static void portable_path_test(void){
 cold(alice);uint64_t a=mkdir(alice,"Project"),a2=mkdir(a,"Материалы");
 struct po64_snapshot s=snap();struct po132_route route;
 assert(po132_directory_route(&fs,s,alice,a2,0,&route)==PO64_OK&&route.depth==3);
 struct sp133_explorer_state source={0},resolved={0};
 memcpy(source.bytes,"STYEXSP1",8);sp133_explorer_put(source.bytes+8,1);
 sp133_explorer_put(source.bytes+16,alice);sp133_explorer_put(source.bytes+24,alice);
 sp133_explorer_put(source.bytes+32,a2);sp133_explorer_put(source.bytes+40,route.depth);
 memcpy(source.bytes+48,route.proof,32);
 uint8_t path[512]={0};size_t need=99,actual=99;unsigned before=writes;
 assert(sp133_explorer_portable_export(&fs,s,source.bytes,sizeof source.bytes,0,0,&need)==PO64_OK);
 const char second[]="Материалы";size_t len=strlen(second);
 assert(need==2+7+2+len);
 assert(sp133_explorer_portable_export(&fs,s,source.bytes,sizeof source.bytes,path,need-1,&actual)==PO64_FULL&&actual==99);
 assert(sp133_explorer_portable_export(&fs,s,source.bytes,sizeof source.bytes,path,sizeof path,&actual)==PO64_OK&&actual==need&&writes==before);
 assert(path[0]==7&&!path[1]&&!memcmp(path+2,"Project",7)&&path[9]==len&&!path[10]&&!memcmp(path+11,second,len));
 assert(sp133_explorer_portable_resolve(&fs,s,path,need,&resolved)==PO64_OK&&!memcmp(&resolved,&source,sizeof source));
 assert(sp133_explorer_portable_resolve(&fs,s,0,0,&resolved)==PO64_OK&&sp133_explorer_get(resolved.bytes+32)==alice);
 source.bytes[48]^=1;assert(sp133_explorer_portable_export(&fs,s,source.bytes,sizeof source.bytes,path,sizeof path,&actual)==PO64_STALE);source.bytes[48]^=1;
 cold(bob);s=snap();before=writes;
 struct sp133_explorer_state untouched=resolved;
 assert(sp133_explorer_portable_export(&fs,s,source.bytes,sizeof source.bytes,path,sizeof path,&actual)==PO64_DENIED);
 assert(sp133_explorer_portable_resolve(&fs,s,path,need,&resolved)==PO64_END&&!memcmp(&resolved,&untouched,sizeof resolved)&&writes==before);
 uint64_t b=mkdir(bob,"Project");struct sd64_key file=key(b,second);
 assert(po64_create_empty(&fs,snap(),&file,0)==PO64_OK);
 s=snap();before=writes;
 assert(sp133_explorer_portable_resolve(&fs,s,path,need,&resolved)==PO64_DENIED&&!memcmp(&resolved,&untouched,sizeof resolved)&&writes==before);
 struct po64_row row=find(&file);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 uint64_t b2=mkdir(b,second);assert(b2!=a2);s=snap();before=writes;
 assert(sp133_explorer_portable_resolve(&fs,s,path,need,&resolved)==PO64_OK&&writes==before);
 assert(sp133_explorer_get(resolved.bytes+8)==2&&sp133_explorer_get(resolved.bytes+16)==bob&&sp133_explorer_get(resolved.bytes+32)==b2);
 assert(sp133_explorer_validate_saved(0,&fs,s,resolved.bytes,sizeof resolved.bytes)==PO64_OK);
 assert(memcmp(source.bytes+48,resolved.bytes+48,32));
 untouched=resolved;
 const uint8_t bad[][5]={{2,0,'.','.',0},{1,0,'/',0,0},{1,0,0xc0,0,0},{0,0,0,0,0}};
 const size_t sizes[]={4,3,3,2};
 for(unsigned i=0;i<4;i++)assert(sp133_explorer_portable_resolve(&fs,s,bad[i],sizes[i],&resolved)==PO64_INVALID&&!memcmp(&resolved,&untouched,sizeof resolved));
 assert(sp133_explorer_portable_resolve(&fs,s,path,need-1,&resolved)==PO64_INVALID);
 assert(writes==before);mkdir(bob,"Later");
 assert(sp133_explorer_portable_resolve(&fs,s,path,need,&resolved)==PO64_STALE);
 cold(alice);
 puts("SPACE133 portable Explorer path: exact UTF-8, fresh profile IDs and proof, root, missing/file/malformed/stale/foreign refusal, read-only PASS");
}
struct pm_fixture {unsigned calls;bool refuse;};
static enum po64_status pm_provider(void *ctx,const struct sp133_pm_group *g,const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 struct pm_fixture *f=ctx;f->calls++;
 assert(g->package_count==2&&p==g->packages&&p->digest[0]==1);
 if(f->refuse||w->schema!=7)return PO64_DENIED;
 return w->state_bytes==1&&w->state[0]>=1&&w->state[0]<=2?PO64_OK:PO64_INVALID;
}
static void portable_manifest_test(void){
 const uint8_t nested[]={7,0,'P','r','o','j','e','c','t',3,0,'S','u','b'};
 const uint8_t absent[]={7,0,'P','r','o','j','e','c','t',3,0,'B','a','d'};
 const uint8_t file_path[]={5,0,'z','.','t','x','t'};
 const uint8_t states[]={1,2};
 struct sp133_pm_package packages[2]={{.digest={1},.bytes=4096},{.digest={2},.bytes=8192}};
 struct sp133_pm_data data[4]={
  {.kind=SD64_DIRECTORY,.name_bytes=7,.name="Project"},
  {.kind=SD64_FILE,.name_bytes=5,.name="z.txt",.bytes=0,.digest={3}},
  {.parent=1,.kind=SD64_DIRECTORY,.name_bytes=3,.name="Sub"},
  {.parent=3,.kind=SD64_FILE,.name_bytes=4,.name="data",.bytes=17,.digest={4}}};
 struct sp133_pm_window windows[40]={0};
 for(size_t i=0;i<40;i++)windows[i]=(struct sp133_pm_window){.kind=SP133_PM_EXPLORER,.width=640,.height=480,.schema=1};
 windows[1].state=nested;windows[1].state_bytes=sizeof nested;
 windows[2]=(struct sp133_pm_window){.kind=SP133_PM_PACKAGE,.width=640,.height=480,.package=1,.schema=7,.state=states,.state_bytes=1};
 windows[39]=windows[2];windows[39].state=states+1;windows[39].flags=SP133_FOCUSED;
 struct sp133_pm_group g={.version=1,.packages=packages,.package_count=2,.data=data,.data_count=4,.windows=windows,.window_count=40};
 struct pm_fixture f={0};unsigned before=writes;
 assert(sp133_pm_review(&g,pm_provider,&f)==PO64_OK&&f.calls==2&&writes==before);
 uint64_t dir=99;assert(sp133_pm_directory(&g,nested,sizeof nested,&dir)==PO64_OK&&dir==3);
 f.calls=0;assert(sp133_pm_review(&g,0,0)==PO64_DENIED);
 windows[39].package=3;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);windows[39].package=1;
 windows[0].flags=SP133_FOCUSED;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);windows[0].flags=0;
 windows[39].flags=SP133_FOCUSED|SP133_MINIMIZED;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);windows[39].flags=SP133_FOCUSED;
 windows[38].kind=99;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);windows[38].kind=SP133_PM_EXPLORER;
 windows[38].state=absent;windows[38].state_bytes=sizeof absent;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_END&&!f.calls);
 windows[38].state=file_path;windows[38].state_bytes=sizeof file_path;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_DENIED&&!f.calls);
 windows[38].state=nested;windows[38].state_bytes=sizeof nested-1;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);
 windows[38].state=0;windows[38].state_bytes=0;
 packages[1].digest[0]=1;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);packages[1].digest[0]=2;
 data[3].parent=2;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);data[3].parent=3;
 data[2].parent=3;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);data[2].parent=1;
 struct sp133_pm_data old=data[1];data[1]=data[0];assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);data[1]=old;
 data[2].digest[0]=1;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);data[2].digest[0]=0;
 data[2].name[0]='/';assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);data[2].name[0]='S';
 g.version=3;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_INVALID&&!f.calls);g.version=1;
 f.refuse=true;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_DENIED&&f.calls==1);f.refuse=false;
 f.calls=0;windows[39].schema=8;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_DENIED&&f.calls==2);windows[39].schema=7;
 f.calls=0;assert(sp133_pm_review(&g,pm_provider,&f)==PO64_OK&&f.calls==2&&writes==before);
 puts("SPACE133 portable group review: 40 ordered windows, shared package, data tree, portable directory binding, structural and provider refusal PASS");
}
static uint8_t pw_image[140000],pw_manifest[2048];
struct pw_fixture {size_t size;unsigned calls;};
static bool pw_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct pw_fixture *f=ctx;if(at>f->size||n>f->size-at||n>1024)return false;
 memcpy(p,pw_image+(size_t)at,n);return true;
}
static enum po64_status pw_provider(void *ctx,const struct sp133_pm_group *g,const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 struct pw_fixture *f=ctx;f->calls++;
 return g->package_count==1&&p==g->packages&&w->schema==7&&w->state_bytes==1&&w->state[0]==42?PO64_OK:PO64_DENIED;
}
static void pw_sign(size_t m,size_t body,const uint8_t sk[64],const uint8_t pk[32]){
 uint8_t *h=pw_image;memcpy(h,"STYCAP04",8);put(h+8,4,4);put(h+12,0x8664,4);
 put(h+16,m,8);put(h+24,body,8);crypto_sha512(h+32,h+SC133_HEADER,body);
 crypto_ed25519_sign(h+SC133_SIGNED,sk,h,SC133_SIGNED);memcpy(h+SC133_HEADER+body,pk,32);
}
static void portable_wire_test(void){
 uint8_t seed[32]={3},sk[64],pk[32];crypto_ed25519_key_pair(sk,pk,seed);
 const size_t pkg_bytes=4097,file_bytes=131073;
 uint8_t *h=pw_image+SC133_HEADER;memset(pw_image,0,sizeof pw_image);
 memcpy(h,"STYPGM01",8);put(h+8,4,8);put(h+16,1,8);put(h+24,2,8);put(h+32,2,8);memcpy(h+40,"Work",4);
 size_t at=44,pkg=at;put(h+at+32,pkg_bytes,8);at+=40;
 put(h+at+8,SD64_DIRECTORY,4);put(h+at+12,7,4);memcpy(h+at+88,"Project",7);at+=95;
 size_t file=at;put(h+at,1,8);put(h+at+8,SD64_FILE,4);put(h+at+12,4,4);put(h+at+16,file_bytes,8);
 memcpy(h+at+88,"data",4);at+=92;
 put(h+at,SP133_PM_EXPLORER,4);put(h+at+16,640,4);put(h+at+20,480,4);put(h+at+32,1,8);put(h+at+40,9,8);
 h[at+48]=7;memcpy(h+at+50,"Project",7);at+=57;
 size_t window=at;put(h+at,SP133_PM_PACKAGE,4);put(h+at+4,SP133_FOCUSED,4);put(h+at+8,(uint32_t)-5,4);
 put(h+at+16,640,4);put(h+at+20,480,4);put(h+at+24,1,8);put(h+at+32,7,8);put(h+at+40,1,8);h[at+48]=42;at+=49;
 size_t m=at,body=m+pkg_bytes+file_bytes;assert(SC133_HEADER+body+SC133_PUBLIC_KEY<=sizeof pw_image);
 for(size_t i=0;i<pkg_bytes+file_bytes;i++)h[m+i]=(uint8_t)(i*19u+(i>>7));
 styleos_sha256(h+m,pkg_bytes,h+pkg);crypto_sha512(h+file+24,h+m+pkg_bytes,file_bytes);
 pw_sign(m,body,sk,pk);
 struct pw_fixture f={SC133_HEADER+body+SC133_PUBLIC_KEY,0};struct sp133_pw_shape s;
 struct sp133_pm_package packages[1];struct sp133_pm_data data[2];struct sp133_pm_window windows[2];
 struct sp133_pw_buffers b={pw_manifest,m,packages,1,data,2,windows,2};struct sp133_pw_reviewed out={0};
 unsigned before=writes;
 assert(sp133_pw_inspect(pw_read,&f,f.size,pk,&s)==PO64_OK&&s.packages==1&&s.data==2&&s.windows==2&&s.name_bytes==4);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&s,&b,pw_provider,&f,&out)==PO64_OK&&f.calls==1&&writes==before);
 assert(out.name.length==4&&!memcmp(out.name.name,"Work",4)&&out.group.windows[1].x==-5&&out.group.windows[1].state[0]==42);
 f.calls=0;b.window_count=1;assert(sp133_pw_review(pw_read,&f,f.size,pk,&s,&b,pw_provider,&f,&out)==PO64_FULL&&!f.calls);b.window_count=2;
 h[m]^=1;assert(sp133_pw_review(pw_read,&f,f.size,pk,&s,&b,pw_provider,&f,&out)==PO64_CORRUPT&&!f.calls);
 pw_sign(m,body,sk,pk);struct sp133_pw_shape changed;assert(sp133_pw_inspect(pw_read,&f,f.size,pk,&changed)==PO64_OK);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&s,&b,pw_provider,&f,&out)==PO64_STALE&&!f.calls);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&changed,&b,pw_provider,&f,&out)==PO64_CORRUPT&&!f.calls);
 h[m]^=1;h[m+pkg_bytes]^=1;pw_sign(m,body,sk,pk);assert(sp133_pw_inspect(pw_read,&f,f.size,pk,&changed)==PO64_OK);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&changed,&b,pw_provider,&f,&out)==PO64_CORRUPT&&!f.calls);h[m+pkg_bytes]^=1;
 put(h+window+24,2,8);pw_sign(m,body,sk,pk);assert(sp133_pw_inspect(pw_read,&f,f.size,pk,&changed)==PO64_OK);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&changed,&b,pw_provider,&f,&out)==PO64_INVALID&&!f.calls);put(h+window+24,1,8);
 put(h+window+40,UINT64_MAX,8);pw_sign(m,body,sk,pk);assert(sp133_pw_inspect(pw_read,&f,f.size,pk,&changed)==PO64_OK);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&changed,&b,pw_provider,&f,&out)==PO64_INVALID&&!f.calls);put(h+window+40,1,8);
 pw_sign(m,body,sk,pk);
 assert(sp133_pw_review(pw_read,&f,f.size,pk,&s,&b,pw_provider,&f,&out)==PO64_OK&&f.calls==1&&writes==before);
 puts("SPACE133 portable wire: signed group, bounded payload SHA256/SHA512, exact name/window/path, stale review, signed mismatched payload, malformed reference/length PASS");
}
static uint8_t px_stage[140000],px_expected[140000],px_manifest[2048],px_review_manifest[2048];
struct px_fixture {size_t total;unsigned calls,writes;uint8_t sk[64];bool bad,cancel;};
static bool px_readback(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct px_fixture *f=ctx;if(at>f->total||n>f->total-at||n>1024)return false;
 memcpy(p,px_stage+(size_t)at,n);return true;
}
static bool px_write(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct px_fixture *f=ctx;if(at>f->total||n>f->total-at||n>1024)return false;
 memcpy(px_stage+(size_t)at,p,n);f->writes++;return true;
}
static bool px_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){
 struct px_fixture *f=ctx;crypto_ed25519_sign(sig,f->sk,h,SC133_SIGNED);return true;
}
static bool px_cancel(void *ctx){struct px_fixture *f=ctx;return f->cancel&&f->writes>2;}
static bool px_package(void *ctx,size_t i,uint64_t at,uint8_t *p,size_t n){
 struct px_fixture *f=ctx;if(i||at>4097||n>4097-at)return false;
 for(size_t j=0;j<n;j++)p[j]=(uint8_t)((at+j)*19u+((at+j)>>7));
 if(f->bad&&!at&&n)p[0]^=1;
 return true;
}
static bool px_file(void *ctx,size_t i,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;if(i!=1||at>131073||n>131073-at)return false;
 for(size_t j=0;j<n;j++){uint64_t k=4097+at+j;p[j]=(uint8_t)(k*19u+(k>>7));}
 return true;
}
static enum po64_status px_provider(void *ctx,const struct sp133_pm_group *g,const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 struct px_fixture *f=ctx;f->calls++;
 return g->package_count==1&&p==g->packages&&w->schema==7&&w->state_bytes==1&&w->state[0]==42?PO64_OK:PO64_DENIED;
}
static void portable_export_test(void){
 /* Reuse the independently encoded signed fixture from portable_wire_test.
  * Decode its metadata; then serialize from typed records and separate
  * package/file readers and compare every byte with that independent oracle. */
 uint8_t seed[32]={3},pk[32];struct px_fixture f={0};crypto_ed25519_key_pair(f.sk,pk,seed);
 size_t m=(size_t)sp133_pw_le(pw_image+16,8),body=(size_t)sp133_pw_le(pw_image+24,8);
 f.total=SC133_HEADER+body+SC133_PUBLIC_KEY;assert(f.total<=sizeof px_stage);
 memcpy(px_expected,pw_image,f.total);
 struct pw_fixture source={f.total,0};struct sp133_pw_shape shape;
 struct sp133_pm_package packages[1],rp[1];struct sp133_pm_data data[2],rd[2];struct sp133_pm_window windows[2],rw[2];
 struct sp133_pw_buffers b={pw_manifest,m,packages,1,data,2,windows,2},r={px_review_manifest,m,rp,1,rd,2,rw,2};
 struct sp133_pw_reviewed decoded;
 assert(sp133_pw_inspect(pw_read,&source,f.total,pk,&shape)==PO64_OK);
 assert(sp133_pw_review(pw_read,&source,f.total,pk,&shape,&b,pw_provider,&source,&decoded)==PO64_OK);
 struct sp133_px_sizes size;
 assert(sp133_px_measure(&decoded.group,&decoded.name,px_provider,&f,&size)==PO64_OK&&size.manifest==m&&size.body==body);
 struct sp133_px_ops o={.source=&f,.stage=&f,.authority=&f,.package=px_package,.file=px_file,
    .write=px_write,.readback=px_readback,.sign=px_sign,.cancelled=px_cancel};
 struct sc133_workspace_manifest out={0};unsigned disk_before=writes;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m-1,&r,&out)==PO64_FULL&&!f.writes);
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m,&r,&out)==PO64_OK);
 assert(!memcmp(px_stage,px_expected,f.total)&&writes==disk_before);
 struct sc133_workspace_manifest saved=out;f.bad=true;f.writes=0;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m,&r,&out)==PO64_CORRUPT&&!memcmp(&saved,&out,sizeof out));f.bad=false;
 f.cancel=true;f.writes=0;memset(px_stage,0,f.total);
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m,&r,&out)==PO64_CANCELLED&&!px_stage[0]&&!memcmp(&saved,&out,sizeof out));
 f.cancel=false;f.writes=0;windows[1].schema=99;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m,&r,&out)==PO64_DENIED&&!f.writes);windows[1].schema=7;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,m,&r,&out)==PO64_OK&&!memcmp(px_stage,px_expected,f.total));
 /* V2 keeps the same payload order but explicitly binds this file to
  * package settings. Explorer can still resolve only the profile tree. */
 decoded.group.version=SP133_PM_VERSION_SCOPED;data[1].owner=1;data[1].area=1;data[1].parent=0;
 assert(sp133_px_measure(&decoded.group,&decoded.name,px_provider,&f,&size)==PO64_OK&&size.manifest==m+24&&size.body==body+24);
 r.manifest_bytes=size.manifest;f.total+=24;f.writes=0;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,size.manifest,&r,&out)==PO64_OK);
 assert(!memcmp(px_stage+SC133_HEADER,"STYPGM02",8)&&rd[1].owner==1&&rd[1].area==1&&rd[1].parent==0);
 data[1].parent=1;f.writes=0;
 assert(sp133_px_export(&decoded.group,&decoded.name,px_provider,&f,&o,pk,px_manifest,size.manifest,&r,&out)==PO64_INVALID&&!f.writes);
 data[1].parent=0;data[1].owner=2;
 assert(sp133_px_measure(&decoded.group,&decoded.name,px_provider,&f,&size)==PO64_INVALID);
 puts("SPACE133 portable export: canonical byte-for-byte signed group, separate streamed package/file sources, exact readback, mismatched source/cancel/provider refusal PASS");
 puts("SPACE133 scoped v2 wire: package-owned settings, profile separation and cross-scope parent refusal PASS");
}
struct ps_fixture {unsigned calls;};
static enum po64_status ps_review(void *ctx,const struct sp133_pm_group *g,const struct sp133_pm_package *p,
 const struct sp133_pm_window *w,uint64_t schema,const uint8_t *local,size_t bytes){
 struct ps_fixture *f=ctx;f->calls++;
 return p==g->packages&&schema==7&&bytes==1&&w->schema==8&&w->state_bytes==1&&w->state[0]==local[0]+1?PO64_OK:PO64_DENIED;
}
static void portable_source_test(void){
 cold(alice);struct po64_row project=find(&(struct sd64_key){.parent=alice,.length=7,.name="Project"});
 struct po64_snapshot s=snap();struct po132_route route;
 assert(po132_directory_route(&fs,s,alice,project.entry.target,0,&route)==PO64_OK);
 struct sp133_explorer_state ex={0};
 memcpy(ex.bytes,"STYEXSP1",8);sp133_explorer_put(ex.bytes+8,1);sp133_explorer_put(ex.bytes+16,alice);
 sp133_explorer_put(ex.bytes+24,alice);sp133_explorer_put(ex.bytes+32,project.entry.target);sp133_explorer_put(ex.bytes+40,route.depth);
 memcpy(ex.bytes+48,route.proof,32);
 struct nas133_entry entry={.sha={5},.bytes=4097};struct sp133_package_id id;
 assert(sp133_package_encode(&entry,&id));
 const uint8_t states[]={10,20},portable[]={11,21},path[]={7,0,'P','r','o','j','e','c','t'};
 struct sp133_capture_window local[3]={
  {.runtime=SP133_NATIVE,.width=640,.height=480,.identity=(const uint8_t *)"org.styleos.explorer",.identity_bytes=20,.schema=1,.state=ex.bytes,.state_bytes=sizeof ex.bytes},
  {.runtime=SP133_NATIVE,.width=640,.height=480,.identity=id.bytes,.identity_bytes=sizeof id.bytes,.schema=7,.state=states,.state_bytes=1},
  {.runtime=SP133_NATIVE,.flags=SP133_FOCUSED,.x=-5,.width=640,.height=480,.identity=id.bytes,.identity_bytes=sizeof id.bytes,.schema=7,.state=states+1,.state_bytes=1}};
 struct sd64_key k=key(alice,"Portable-source");
 assert(sp133_capture_save(&fs,s,&k,0,local,3,0,0)==PO64_OK);
 cold(alice);s=snap();struct po64_row row=find(&k);uint64_t token;seen=0;
 assert(po64_grant(&fs,17,&k,row.entry.target,row.revision,&token)==PO64_OK);
 assert(po64_read(&fs,17,token,collect,0)==PO64_OK&&po64_revoke(&fs,17,token)==PO64_OK);
 struct sp133_restore_bytes snapshot={restored,seen,seen};
 struct sp133_pm_package packages[1]={{.digest={5},.bytes=4097}};
 struct sp133_pm_data data[1]={{.kind=SD64_DIRECTORY,.name_bytes=7,.name="Project"}};
 struct sp133_pm_window windows[3]={
  {.kind=SP133_PM_EXPLORER,.width=640,.height=480,.schema=1,.state=path,.state_bytes=sizeof path},
  {.kind=SP133_PM_PACKAGE,.width=640,.height=480,.package=1,.schema=8,.state=portable,.state_bytes=1},
  {.kind=SP133_PM_PACKAGE,.flags=SP133_FOCUSED,.x=-5,.width=640,.height=480,.package=1,.schema=8,.state=portable+1,.state_bytes=1}};
 struct sp133_pm_group g={SP133_PM_VERSION,packages,1,data,1,windows,3};
 struct ps_fixture f={0};struct sp133_manifest m={0};uint8_t scratch[32];unsigned before=writes;
 assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_OK&&m.count==3&&f.calls==2&&writes==before);
 struct sp133_manifest saved=m;f.calls=0;
 assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,1,ps_review,&f,&m)==PO64_FULL&&!f.calls);
 windows[2].x=-6;assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_DENIED&&!f.calls);windows[2].x=-5;
 packages[0].digest[0]=6;assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_STALE&&!f.calls);packages[0].digest[0]=5;
 windows[0].state=0;windows[0].state_bytes=0;assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_STALE&&!f.calls);
 windows[0].state=path;windows[0].state_bytes=sizeof path;
 assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,0,0,&m)==PO64_DENIED);
 windows[2].state=portable;assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_DENIED&&f.calls==2);
 windows[2].state=portable+1;f.calls=0;
 restored[seen-1]^=1;assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_CORRUPT&&!f.calls);restored[seen-1]^=1;
 assert(!memcmp(&saved,&m,sizeof m)&&writes==before);
 cold(bob);s=snap();assert(sp133_ps_bind(&fs,s,&snapshot,&g,scratch,sizeof scratch,ps_review,&f,&m)==PO64_DENIED&&!f.calls);
 cold(alice);
 puts("SPACE133 portable source: real cold StyleFS saved group, exact window/package/path, explicit state conversion, mismatch/foreign refusal PASS");
}
int main(void){
 used=SP133_HEADER;header(0);struct sp133_manifest m;assert(sp133_verify(reader,0,used,&m)==PO64_OK&&!m.count);
 for(unsigned i=0;i<40;i++){record(SP133_NATIVE,0,10,20,"styleos.explorer",0,0,i);}
 header(40);
 assert(sp133_verify(reader,0,used,&m)==PO64_OK&&m.count==40);
 fixture(0);struct sp133_window win={0};assert(sp133_verify(reader,0,used,&m)==PO64_OK&&m.count==3);
 assert(sp133_window_at(reader,0,used,0,&win)==PO64_OK&&win.x==-80&&win.id_bytes==16&&win.width==640);
 assert(sp133_window_at(reader,0,used,2,&win)==PO64_OK&&win.flags==SP133_MINIMIZED&&!win.schema&&!win.state_bytes);
 struct sp133_window before=win;assert(sp133_window_at(reader,0,used,3,&win)==PO64_END&&!memcmp(&before,&win,sizeof win));
 image[used-1]^=1;assert(sp133_verify(reader,0,used,&m)!=PO64_OK);image[used-1]^=1;
 put(image+SP133_HEADER+16,0,4);header(3);assert(sp133_verify(reader,0,used,&m)==PO64_INVALID);fixture(0);
 put(image+SP133_HEADER+4,SP133_FOCUSED,4);header(3);assert(sp133_verify(reader,0,used,&m)==PO64_INVALID);fixture(0);
 image[SP133_HEADER+48]='/';header(3);assert(sp133_verify(reader,0,used,&m)==PO64_INVALID);fixture(0);
 put(image+SP133_HEADER+40,UINT64_MAX,8);header(3);assert(sp133_verify(reader,0,used,&m)==PO64_INVALID);fixture(0);
 assert(sp133_verify(reader,0,used-1,&m)==PO64_INVALID);
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 users=mkdir(1,"Users");alice=mkdir(users,"Alice");bob=mkdir(users,"Bob");struct sd64_key track=key(alice,"Трек_1"),foreign=key(bob,"Трек_1");
 assert(save(&track,0)==PO64_DENIED);assert(po132_restrict_profile(&fs,alice,users,1,1)==PO64_OK);
 assert(save(&foreign,0)==PO64_DENIED);assert(save(&track,0)==PO64_OK);old_bytes=used;memcpy(saved,image,used);cold(alice);check(&track,saved,old_bytes);
 assert(save(&track,0)==PO64_DENIED);
 struct sd64_key diploma=key(alice,"Диплом");used=SP133_HEADER;
 record(SP133_NATIVE,0,0,20,"styleos.documents",1,100,0);
 record(SP133_NATIVE,0,300,20,"styleos.presentations",1,80,0);
 record(SP133_NATIVE,SP133_FOCUSED,120,40,"styleos.browser",3,200,0);
 record(SP133_NATIVE,SP133_MINIMIZED,50,60,"styleos.pdf",1,30,0);header(4);
 size_t thesis_bytes=used;assert(used<=sizeof thesis);memcpy(thesis,image,used);assert(save(&diploma,0)==PO64_OK);
 struct po64_row old=find(&track);fixture(1);
 tamper=true;assert(save(&track,&old)!=PO64_OK);tamper=false;cold(alice);check(&track,saved,old_bytes);
 old=find(&track);cancel_copy=true;assert(save(&track,&old)!=PO64_OK);cancel_copy=false;cold(alice);check(&track,saved,old_bytes);
 old=find(&track);fail=writes+1;assert(save(&track,&old)!=PO64_OK);cold(alice);check(&track,saved,old_bytes);
 old=find(&track);assert(save(&track,&old)==PO64_OK);cold(alice);check(&track,image,used);
 read_exact(&diploma,thesis,thesis_bytes);assert(sp133_verify(recovered,0,seen,&m)==PO64_OK&&m.count==4);
 assert(save(&track,&old)==PO64_STALE);cold(bob);struct po64_row r;assert(po159_lookup(&fs,snap(),&track,&r)==PO64_DENIED);assert(po159_lookup(&fs,snap(),&foreign,&r)==PO64_END);
 assert(save(&foreign,0)==PO64_OK);cold(bob);check(&foreign,image,used);cold(alice);check(&track,image,used);read_exact(&diploma,thesis,thesis_bytes);
 capture_test();
 registered_restore_test();
 portable_path_test();
 portable_manifest_test();
 portable_wire_test();
 portable_export_test();
 portable_source_test();
 puts("SPACE133 scoped durable snapshot: empty/40 windows, two named spaces, stable IDs, 131073 state bytes, cold read, atomic update, corruption/cancellation/write failure, stale and cross-profile refusal PASS");
}
