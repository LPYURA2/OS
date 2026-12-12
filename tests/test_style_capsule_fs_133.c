#include <styleos/style_capsule_fs_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=2+16*8,I=2+16*8,F=1024,N=2+D+I+F};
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
static uint8_t archive[SC133_HEADER+SC133_RECORD+7+131073];
static uint8_t pk[32];static unsigned pass;static bool tamper,stop;
static void put(uint8_t *p,uint64_t x,unsigned n){for(unsigned i=0;i<n;i++){p[i]=(uint8_t)x;x>>=8;}}
static void fixture(void){
 uint8_t seed[32]={9},sk[64];crypto_ed25519_key_pair(sk,pk,seed);
 memcpy(archive,"STYCAP01",8);put(archive+8,1,4);put(archive+12,0x8664,4);
 put(archive+16,1,8);put(archive+24,sizeof archive-SC133_HEADER,8);
 uint8_t *r=archive+SC133_HEADER;put(r,SC133_APP,4);put(r+8,7,8);put(r+16,131073,8);memcpy(r+24,"App.tea",7);
 for(size_t i=SC133_HEADER+SC133_RECORD+7;i<sizeof archive;i++)archive[i]=(uint8_t)(i*17u);
 crypto_sha512(archive+32,r,sizeof archive-SC133_HEADER);crypto_ed25519_sign(archive+96,sk,archive,96);
}
static bool read_stage(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;if(at>sizeof archive||n>sizeof archive-at||n>1024)return false;
 if(at==SC133_HEADER)pass++;
 memcpy(p,archive+at,n);if(tamper&&pass>=2&&at+n==sizeof archive)p[n-1]^=1;return true;
}
static bool cancel(void *ctx){(void)ctx;return stop&&pass>=2;}
static struct sd64_key name(char c){return (struct sd64_key){.parent=1,.length=9,.name={c,'.','c','a','p','s','u','l','e'}};}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static void cold(void){if(fs.active)assert(po64_unmount(&fs)==PO64_OK);reopen();mount();}
static bool check_bytes(void *ctx,uint64_t at,const uint8_t *p,size_t n){uint64_t *seen=ctx;assert(at==*seen&&at+n<=sizeof archive&&!memcmp(p,archive+at,n));*seen+=n;return true;}
static enum po64_status publish(char c,struct po64_row *out){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);struct sd64_key k=name(c);pass=0;return sc133_publish(&fs,s,&k,read_stage,0,sizeof archive,pk,cancel,0,out);}
static void absent(char c){struct po64_snapshot s;struct po64_row r;struct sd64_key k=name(c);assert(po64_snapshot(&fs,&s)==PO64_OK);assert(po159_lookup(&fs,s,&k,&r)==PO64_END);}
/* Real paired StyleFS test: two live and two staged directories, each
 * containing a distinguishable file. Cold recovery must expose all-old or
 * all-new state, never a partial settings/data combination. */
static struct sd64_key state_key(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};k.length=(uint16_t)strlen(name);assert(k.length<=sizeof k.name);memcpy(k.name,name,k.length);return k;
}
static struct po64_snapshot snapshot(void){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);return s;}
static struct po64_row dir(uint64_t parent,const char *name){
 struct sd64_key k=state_key(parent,name);struct po64_row row;
 assert(po64_mkdir(&fs,snapshot(),&k,0)==PO64_OK);assert(po159_lookup(&fs,snapshot(),&k,&row)==PO64_OK);return row;
}
static bool one_byte(void *ctx,uint64_t at,uint8_t *p,size_t n){assert(at==0&&n==1);*p=*(uint8_t *)ctx;return true;}
static bool read_byte(void *ctx,uint64_t at,const uint8_t *p,size_t n){assert(at==0&&n==1);*(uint8_t *)ctx=*p;return true;}
static void add_state_file(uint64_t parent,uint8_t value){
 struct sd64_key k=state_key(parent,"value");struct po64_row row;
 assert(po64_create_file(&fs,snapshot(),&k,1,one_byte,&value,&row)==PO64_OK);
}
static uint8_t get_state_file(uint64_t parent,const char *area){
 struct po64_row row;struct sd64_key k=state_key(parent,area);uint8_t value=0;
 assert(po159_lookup(&fs,snapshot(),&k,&row)==PO64_OK);k=state_key(row.entry.target,"value");
 assert(po159_lookup(&fs,snapshot(),&k,&row)==PO64_OK&&row.bytes==1);
 assert(po132_read_record(&fs,snapshot(),&row,read_byte,&value)==PO64_OK);return value;
}
static unsigned verify_state_pair(const struct po64_row *live,const struct po64_row *stage){
 uint8_t s=get_state_file(live->entry.target,"settings"),d=get_state_file(live->entry.target,"data");
 uint8_t ss=get_state_file(stage->entry.target,"settings"),sd=get_state_file(stage->entry.target,"data");
 if(s==1){assert(d==2&&ss==3&&sd==4);return 0;}
 assert(s==3&&d==4&&ss==1&&sd==2);return 1;
}
static void state_swap_test(void){
 struct po64_row live=dir(1,"AppState"),ls=dir(live.entry.target,"settings"),ld=dir(live.entry.target,"data");
 char hidden[29];assert(snprintf(hidden,sizeof hidden,".style-copy-%016llx",(unsigned long long)(fs.pair.id_floor+1))==28);
 struct po64_row stage={.entry={state_key(live.entry.target,hidden),fs.pair.id_floor+1,SD64_DIRECTORY}};
 assert(po64_mkdir(&fs,snapshot(),&stage.entry.key,0)==PO64_OK);
 struct po64_row ss=dir(stage.entry.target,"settings"),sd=dir(stage.entry.target,"data");
 add_state_file(ls.entry.target,1);add_state_file(ld.entry.target,2);add_state_file(ss.entry.target,3);add_state_file(sd.entry.target,4);
 assert(verify_state_pair(&live,&stage)==0);
 /* The new gateway must never become an application scope operation. */
 assert(po64_unmount(&fs)==PO64_OK);
 assert(po130_mount_subtree(&fs,&b,&l,&w,nodes,128,current,previous,128,(struct sfs64_inventory){0},live.entry.target)==PO64_OK);
 unsigned scoped_writes=writes;
 assert(po133_swap_state(&fs,snapshot(),&live,&stage)==PO64_DENIED&&writes==scoped_writes);
 cold();assert(verify_state_pair(&live,&stage)==0);
 struct po64_row wrong=stage;wrong.entry.target=ls.entry.target;
 unsigned before=writes;assert(po133_swap_state(&fs,snapshot(),&live,&wrong)==PO64_INVALID&&writes==before);
 struct po64_snapshot old=snapshot();assert(po64_mkdir(&fs,old,&(struct sd64_key){.parent=1,.length=5,.name="Other"},0)==PO64_OK);
 before=writes;assert(po133_swap_state(&fs,old,&live,&stage)==PO64_STALE&&writes==before);
 static uint8_t base[sizeof disk];memcpy(base,durable,sizeof base);
 uint64_t seq=snapshot().sequence, floor=fs.pair.id_floor;
 before=writes;assert(po133_swap_state(&fs,snapshot(),&live,&stage)==PO64_OK);unsigned operations=writes-before;
 assert(operations&&snapshot().sequence==seq+1&&fs.pair.id_floor==floor&&verify_state_pair(&live,&stage)==1);
 cold();assert(verify_state_pair(&live,&stage)==1);
 /* Failure at each physical write of this transaction. */
 for(unsigned cut=1;cut<=operations;cut++){
  assert(po64_unmount(&fs)==PO64_OK);memcpy(durable,base,sizeof base);reopen();mount();
  fail=writes+cut;enum po64_status rc=po133_swap_state(&fs,snapshot(),&live,&stage);assert(rc!=PO64_OK);
  cold();unsigned published=verify_state_pair(&live,&stage);assert(snapshot().sequence==seq+published&&fs.pair.id_floor==floor);
 }
 assert(po64_unmount(&fs)==PO64_OK);memcpy(durable,base,sizeof base);reopen();mount();
 assert(po133_swap_state(&fs,snapshot(),&live,&stage)==PO64_OK);cold();assert(verify_state_pair(&live,&stage)==1);
 /* Existing stage marker remains valid after exchange; old trees are
  * still hidden, not destroyed until explicit post-publication cleanup. */
 struct po64_row visible;assert(po134_visible_child(&fs,snapshot(),live.entry.target,0,&visible)==PO64_OK);
 assert(!po134_stage_name(&visible.entry.key));assert(po134_visible_child(&fs,snapshot(),live.entry.target,2,&visible)==PO64_END);
 assert(po162_remove_tree(&fs,snapshot(),&stage)==PO64_OK);cold();
 assert(get_state_file(live.entry.target,"settings")==3&&get_state_file(live.entry.target,"data")==4);
 printf("CAPSULE133 atomic state pair: both trees, old-state retention, stale/stage refusal, %u write faults, cold recovery and cleanup PASS\n",operations);
}
int main(void){
 fixture();attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 struct po64_row r={0};assert(publish('a',&r)==PO64_OK);assert(r.bytes==sizeof archive);cold();
 struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);struct sd64_key k=name('a');assert(po159_lookup(&fs,s,&k,&r)==PO64_OK);uint64_t seen=0;assert(po132_read_record(&fs,s,&r,check_bytes,&seen)==PO64_OK&&seen==sizeof archive);
 struct po64_row saved=r;assert(publish('a',&r)==PO64_DENIED&&!memcmp(&r,&saved,sizeof r));
 tamper=true;assert(publish('b',&r)!=PO64_OK&&!memcmp(&r,&saved,sizeof r));tamper=false;cold();absent('b');
 stop=true;assert(publish('c',&r)!=PO64_OK&&!memcmp(&r,&saved,sizeof r));stop=false;cold();absent('c');
 archive[sizeof archive-1]^=1;assert(publish('d',&r)==PO64_DENIED);archive[sizeof archive-1]^=1;absent('d');
 fail=writes+1;assert(publish('e',&r)!=PO64_OK);cold();absent('e');
 assert(po64_snapshot(&fs,&s)==PO64_OK);struct sd64_key users={.parent=1,.length=5,.name="Users"};assert(po64_mkdir(&fs,s,&users,0)==PO64_OK);
 assert(po64_snapshot(&fs,&s)==PO64_OK);struct po64_row u;assert(po159_lookup(&fs,s,&users,&u)==PO64_OK);
 struct sd64_key profile={.parent=u.entry.target,.length=5,.name="Alice"};assert(po64_mkdir(&fs,s,&profile,0)==PO64_OK);
 assert(po64_snapshot(&fs,&s)==PO64_OK);struct po64_row a;assert(po159_lookup(&fs,s,&profile,&a)==PO64_OK);
 assert(po132_restrict_profile(&fs,a.entry.target,u.entry.target,1,1)==PO64_OK);
 assert(publish('f',&r)==PO64_DENIED);assert(po64_snapshot(&fs,&s)==PO64_OK);k=name('g');k.parent=a.entry.target;pass=0;
 assert(sc133_publish(&fs,s,&k,read_stage,0,sizeof archive,pk,cancel,0,&r)==PO64_OK);
 cold();assert(po64_snapshot(&fs,&s)==PO64_OK);assert(po159_lookup(&fs,s,&k,&r)==PO64_OK);seen=0;assert(po132_read_record(&fs,s,&r,check_bytes,&seen)==PO64_OK&&seen==sizeof archive);absent('f');
 puts("CAPSULE133 StyleFS durable publication, cold exact bytes, no overwrite, changed staging, cancellation, signature, write failure and profile scope PASS");
 state_swap_test();
}
