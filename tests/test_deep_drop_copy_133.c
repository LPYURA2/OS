#include <styleos/native_file_85.h>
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
int main(void){
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
 struct pattern p={31,UINT64_MAX,0};const uint64_t total=8193;
 assert(put('a',2,0,total,&p)==PP64_OK);p.seed=44;
 assert(put('b',3,0,513,&p)==PP64_OK);assert(put('c',4,0,0,&p)==PP64_OK);
 mount();pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 uint32_t sid=0,other=0;assert(usr_create(&users,1,&sid)==USR_OK&&usr_create(&users,2,&other)==USR_OK&&usr_select(&users,sid)==USR_OK);
 struct nf85_owner a=app(sid,7),d=app(sid,8),bad=app(sid,9);
 assert(nf85_start(&broker,&fs,&users)==PO64_OK);
 uint64_t r=grant(a,'a',2,1,PO64_READ),t=grant(d,'b',3,1,PO64_WRITE),wrong=grant(d,'b',3,1,PO64_READ);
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
 puts("Deep Drop 133 broker copy PASS: two grants, wrong owner/rights, cancellation, session switch, verified durable copy 8193 bytes and empty file");return 0;
}
