#include <styleos/style_capsule_session_133.h>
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
static struct ntr104_registry registry,empty_registry;
static uint8_t pkg[NTP105_MAX_PACKAGE],elf[NTP105_MAX_ELF],meta[4096],scratch[NTP105_MAX_PACKAGE],archive[2*NTP105_MAX_PACKAGE+140000],signed_dep[NTP105_MAX_PACKAGE];
static uint8_t sk[64],pk[32];static size_t pkg_n,archive_n;static unsigned pass;static bool tamper,stop,bad_dependency,open_dependency;static size_t dep_n;
static uint64_t profile,users;
static char long_name[201];
static size_t load(const char *path,uint8_t *p,size_t cap){FILE *f=fopen(path,"rb");assert(f);size_t n=fread(p,1,cap,f);assert(n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));return n;}
static void put(uint8_t *p,uint64_t x,unsigned n){for(unsigned i=0;i<n;i++){p[i]=(uint8_t)x;x>>=8;}}
static void add(unsigned kind,unsigned flags,const char *name,const uint8_t *data,size_t bytes){
 size_t n=strlen(name);assert(archive_n+SC133_RECORD+n+bytes<=sizeof archive);
 uint8_t *p=archive+archive_n;put(p,kind,4);put(p+4,flags,4);put(p+8,n,8);put(p+16,bytes,8);memcpy(p+24,name,n);
 for(size_t i=0;i<bytes;i++)p[24+n+i]=data?data[i]:(uint8_t)(i*37u+(i>>8));
 archive_n+=24+n+bytes;
}
static void fixture(const char *last){
 archive_n=SC133_HEADER;add(SC133_APP,0,"Explorer.tea",pkg,pkg_n);
 if(bad_dependency)add(SC133_DEPENDENCY,0,"Unknown.tea",0,64);
 if(open_dependency)add(SC133_DEPENDENCY,0,"Dependency.tea",signed_dep,dep_n);
 add(SC133_SETTINGS,SC133_DIRECTORY,"prefs",0,0);add(SC133_SETTINGS,0,"prefs/config",(const uint8_t *)"graphite",8);
 add(SC133_DATA,0,"empty",0,0);add(SC133_DATA,0,last,0,131073);add(SC133_DATA,0,long_name,0,0);
 memcpy(archive,"STYCAP01",8);put(archive+8,1,4);put(archive+12,0x8664,4);put(archive+16,6+bad_dependency+open_dependency,8);put(archive+24,archive_n-SC133_HEADER,8);
 crypto_sha512(archive+32,archive+SC133_HEADER,archive_n-SC133_HEADER);crypto_ed25519_sign(archive+96,sk,archive,96);
}
static bool read_stage(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;if(at>archive_n||n>archive_n-at||n>1024)return false;
 if(at==SC133_HEADER)pass++;
 memcpy(p,archive+at,n);if(tamper&&pass>=2&&at+n==archive_n)p[n-1]^=1;return true;
}
static bool cancel(void *ctx){(void)ctx;return stop&&pass>=2;}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent,.length=(uint16_t)strlen(name)};memcpy(k.name,name,k.length);return k;}
static struct po64_snapshot snap(void){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);return s;}
static struct po64_row find(uint64_t parent,const char *name){struct sd64_key k=key(parent,name);struct po64_row row;assert(po159_lookup(&fs,snap(),&k,&row)==PO64_OK);return row;}
static uint64_t mkdir(uint64_t parent,const char *name){struct sd64_key k=key(parent,name);assert(po64_mkdir(&fs,snap(),&k,0)==PO64_OK);return find(parent,name).entry.target;}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static void cold(void){if(fs.active)assert(po64_unmount(&fs)==PO64_OK);reopen();mount();assert(po132_restrict_profile(&fs,profile,users,1,1)==PO64_OK);}
struct check {const uint8_t *p;uint64_t n,seen;};
static bool check_bytes(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct check *c=ctx;assert(at==c->seen&&at+n<=c->n);for(size_t i=0;i<n;i++)assert(p[i]==(c->p?c->p[at+i]:(uint8_t)((at+i)*37u+((at+i)>>8))));c->seen+=n;return true;}
static void check_file(uint64_t parent,const char *name,const uint8_t *p,uint64_t bytes){struct po64_row row=find(parent,name);struct check c={p,bytes,0};uint64_t token=0;assert(row.bytes==bytes&&po64_grant(&fs,17,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK);assert(po64_read(&fs,17,token,check_bytes,&c)==PO64_OK&&c.seen==bytes);assert(po64_revoke(&fs,17,token)==PO64_OK);}
static enum po64_status restore(uint64_t parent,const char *name,const struct ntr104_registry *r,bool consent,struct po64_row *out){struct sd64_key k=key(parent,name);pass=0;return sc133_restore_tree(&fs,snap(),&k,read_stage,0,archive_n,pk,r,scratch,sizeof scratch,consent,cancel,0,out);}
static void absent(const char *name){struct sd64_key k=key(profile,name);struct po64_row row;assert(po159_lookup(&fs,snap(),&k,&row)==PO64_END);}
static void only_one(void){struct po64_row row;assert(po64_child_at(&fs,snap(),profile,1,&row)==PO64_END);}
static struct usr_runtime u;
static struct sc133_restore_ticket ticket;
static struct sc133_package_review reviews[2];static struct sc133_package_list list;
static enum po64_status prepare(uint64_t parent,const char *name){
 struct sd64_key k=key(parent,name);pass=0;
 return sc133_prepare_restore(&fs,&u,&k,read_stage,0,archive_n,pk,scratch,sizeof scratch,reviews,2,&list,cancel,0,&ticket);
}
static enum po64_status commit(bool consent,size_t cap,struct po64_row *row){
 pass=0;return sc133_commit_restore(&fs,&u,&ticket,read_stage,0,scratch,cap,consent,cancel,0,row);
}
static void resign(void){crypto_sha512(archive+32,archive+SC133_HEADER,archive_n-SC133_HEADER);crypto_ed25519_sign(archive+96,sk,archive,96);}
static void open_restore(const char *app,const char *dep,uint64_t bob){
 static struct pr_table processes;static struct ws_service windows;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&u,&processes,&windows)==USR_OK);
 uint32_t sid,other;assert(usr_create(&u,1,&sid)==USR_OK&&sid==1&&usr_create(&u,2,&other)==USR_OK&&usr_select(&u,sid)==USR_OK);
 pkg_n=load(app,pkg,sizeof pkg);dep_n=load(dep,signed_dep+104,sizeof signed_dep-104)+104;
 uint8_t seed[32]={11},dsk[64],dpk[32],msg[48],sha[32];crypto_ed25519_key_pair(dsk,dpk,seed);
 memcpy(signed_dep,"STYTSG01",8);memcpy(signed_dep+8,dpk,32);memcpy(msg,"STYLEOS-TEA-SIG1",16);
 nte_sha256(signed_dep+104,dep_n-104,msg+16);crypto_ed25519_sign(signed_dep+40,dsk,msg,sizeof msg);
 open_dependency=true;fixture("media.bin");struct po64_row row={0},unchanged=row;
 assert(prepare(bob,"foreign")==PO64_DENIED);assert(prepare(profile,"restored")==PO64_DENIED);
 assert(prepare(profile,"refused")==PO64_OK);assert(prepare(profile,"another")==PO64_BUSY);
 assert(commit(false,sizeof scratch,&row)==PO64_DENIED);assert(commit(true,sizeof scratch,&row)==PO64_STALE);absent("refused");only_one();
 assert(prepare(profile,"cancel-ticket")==PO64_OK);sc133_cancel_restore(&ticket);assert(commit(true,sizeof scratch,&row)==PO64_STALE);only_one();
 assert(prepare(profile,"locked")==PO64_OK);assert(usr_lock(&u)==USR_OK&&usr_select(&u,sid)==USR_OK);
 assert(commit(true,sizeof scratch,&row)==PO64_STALE);absent("locked");only_one();
 assert(prepare(profile,"switched")==PO64_OK);assert(usr_select(&u,other)==USR_OK);
 assert(commit(true,sizeof scratch,&row)==PO64_STALE);assert(usr_select(&u,sid)==USR_OK);absent("switched");only_one();
 assert(prepare(profile,"remounted")==PO64_OK);cold();assert(commit(true,sizeof scratch,&row)==PO64_STALE);absent("remounted");only_one();
 assert(prepare(profile,"substituted")==PO64_OK);archive[archive_n-1]^=1;resign();
 assert(commit(true,sizeof scratch,&row)==PO64_DENIED);archive[archive_n-1]^=1;resign();absent("substituted");only_one();
 assert(prepare(profile,"mutation")==PO64_OK);tamper=true;assert(commit(true,sizeof scratch,&row)==PO64_DENIED);tamper=false;absent("mutation");only_one();
 assert(prepare(profile,"cancelled-open")==PO64_OK);stop=true;assert(commit(true,sizeof scratch,&row)==PO64_CANCELLED);stop=false;absent("cancelled-open");only_one();
 assert(prepare(profile,"small")==PO64_OK);assert(commit(true,1,&row)==PO64_FULL);absent("small");only_one();
 assert(prepare(profile,"io-open")==PO64_OK);fail=writes+100;enum po64_status io=commit(true,sizeof scratch,&row);
 assert(io==PO64_IO||io==PO64_UNCERTAIN);cold();absent("io-open");
 struct po64_row visible;assert(po134_visible_child(&fs,snap(),profile,1,&visible)==PO64_END);
 assert(!memcmp(&row,&unchanged,sizeof row));
 assert(prepare(profile,"open-restored")==PO64_OK&&list.count==2&&!reviews[0].tea.signed_package&&reviews[1].tea.signed_package);
 nte_sha256(pkg,pkg_n,sha);assert(!memcmp(sha,reviews[0].tea.package_sha,32));nte_sha256(signed_dep,dep_n,sha);assert(!memcmp(sha,reviews[1].tea.package_sha,32));
 assert(commit(true,sizeof scratch,&row)==PO64_OK);assert(commit(true,sizeof scratch,&row)==PO64_STALE);cold();
 uint64_t root=find(profile,"open-restored").entry.target;assert(root==row.entry.target);
 check_file(find(root,"app").entry.target,"Explorer.tea",pkg,pkg_n);
 check_file(find(root,"dependencies").entry.target,"Dependency.tea",signed_dep,dep_n);
 check_file(find(find(root,"settings").entry.target,"prefs").entry.target,"config",(const uint8_t *)"graphite",8);
 check_file(find(root,"data").entry.target,"media.bin",0,131073);
 puts("CAPSULE133 session-bound open restore: unsigned + signed packages, exact consent, lock/switch/remount/replay refusal, signed substitution, mutation, cancel, write failure, resource refusal and cold exact bytes PASS");
}
int main(int argc,char **argv){
 assert(argc==6);pkg_n=load(argv[1],pkg,sizeof pkg);size_t m=load(argv[2],meta,sizeof meta),e=load(argv[3],elf,sizeof elf);
 uint8_t sha[32],eh[32],seed[32]={5};nte_sha256(pkg,pkg_n,sha);nte_sha256(elf,e,eh);crypto_ed25519_key_pair(sk,pk,seed);
 struct nts_pin pin={sha,eh,meta,m,(uint32_t)pkg_n};unsigned slot;assert(ntr104_register(&registry,&pin,"Explorer",false,&slot)==NTR104_OK);
 memset(long_name,'x',200);fixture("media.bin");attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 users=mkdir(1,"Users");profile=mkdir(users,"Alice");uint64_t bob=mkdir(users,"Bob");assert(po132_restrict_profile(&fs,profile,users,1,1)==PO64_OK);
 struct po64_row row={0};assert(restore(profile,"restored",&registry,true,&row)==PO64_OK);cold();uint64_t root=find(profile,"restored").entry.target;assert(root==row.entry.target);
 check_file(find(root,"app").entry.target,"Explorer.tea",pkg,pkg_n);check_file(find(find(root,"settings").entry.target,"prefs").entry.target,"config",(const uint8_t *)"graphite",8);
 uint64_t data=find(root,"data").entry.target;check_file(data,"media.bin",0,131073);check_file(data,"empty",0,0);check_file(data,long_name,0,0);
 struct po64_row saved=row;
 assert(restore(profile,"restored",&registry,true,&row)==PO64_DENIED);
 assert(restore(profile,"no-consent",&registry,false,&row)==PO64_DENIED);
 assert(restore(bob,"foreign",&registry,true,&row)==PO64_DENIED);
 assert(restore(profile,"unapproved",&empty_registry,true,&row)==PO64_DENIED);absent("unapproved");only_one();
 tamper=true;assert(restore(profile,"changed",&registry,true,&row)==PO64_DENIED);tamper=false;absent("changed");only_one();
 stop=true;assert(restore(profile,"cancelled",&registry,true,&row)==PO64_CANCELLED);stop=false;absent("cancelled");only_one();
 bad_dependency=true;fixture("media.bin");assert(restore(profile,"bad-dependency",&registry,true,&row)==PO64_DENIED);absent("bad-dependency");only_one();bad_dependency=false;
 fixture("empty");assert(restore(profile,"duplicate",&registry,true,&row)==PO64_DENIED);absent("duplicate");only_one();
 fixture(".style-copy-0000000000000001");assert(restore(profile,"reserved",&registry,true,&row)==PO64_INVALID);absent("reserved");only_one();
 fixture("media.bin");archive[archive_n-1]^=1;assert(restore(profile,"signature",&registry,true,&row)==PO64_DENIED);absent("signature");archive[archive_n-1]^=1;
 assert(!memcmp(&row,&saved,sizeof row));cold();only_one();check_file(data,"media.bin",0,131073);
 puts("CAPSULE133 restore tree, real Explorer approval, cold settings/data/package, consent/scope/collision/tamper/cancel/duplicate/reserved/unapproved dependency refusal, 200-byte name and cleanup PASS");
 open_restore(argv[4],argv[5],bob);
}
