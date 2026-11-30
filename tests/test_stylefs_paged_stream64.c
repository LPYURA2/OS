#include <styleos/stylefs_paged_pair64.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=2+16*8,I=2+16*8,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512],saved[N][512];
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
static bool accept(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;(void)at;(void)p;(void)n;return true;}
static enum pp64_status put(char name,uint64_t id,uint64_t rev,uint64_t bytes,struct pattern *s){
 struct sd64_key k=key(name);
 return pp64_put(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,&k,id,rev,bytes,source,s,&pair);
}
static void check(char name,uint64_t id,uint64_t rev,uint64_t bytes,uint8_t seed){
 struct sd64_key k=key(name);struct pattern s={seed,UINT64_MAX,0};
 assert(pp64_get(&b,&l,&w,nodes,128,current,128,pair.sequence,&k,id,rev,sink,&s)==PP64_OK&&s.seen==bytes);
}
#ifdef STYLEOS_UPDATE_HOLD_TEST
static void fenced_writes(void){
 /* Fresh empty volume. Place sentinels in the first 32 free sectors.
  * The immutable hold excludes them from all three allocation paths. */
 const struct sfs64_run held[]={{1,32},{80,8}};
 const struct sfs64_inventory fence={held,2};
 struct pattern p={77,UINT64_MAX,0};
 struct sd64_key a=key('x'),c=key('y');
 for(unsigned i=0;i<2;i++)for(uint64_t j=0;j<held[i].sectors;j++)
  memset(disk[2+D+I+held[i].first+j],0x5a,512);
 assert(fl(0));reopen();
 unsigned before=writes;
 assert(pp130_put_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  (struct sfs64_inventory){current,1},&a,2,0,512,source,&p,&pair)==PP64_INVALID&&writes==before);
 assert(pp130_put_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  fence,&a,2,0,UINT64_C(300)*512,source,&p,&pair)==PP64_FULL&&writes==before);
 assert(pp130_put_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  fence,&a,2,0,4097,source,&p,&pair)==PP64_OK);
 reopen();check('x',2,1,4097,77);
 assert(pp130_copy_fenced(&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  fence,&a,2,1,4097,&c,3,&pair)==PP64_OK);
 reopen();check('y',3,1,4097,77);
 struct pp98_writer cursor={0};p.seed=91;bool done=false;
 assert(pp130_begin_fenced(&cursor,&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  fence,&a,2,1,8193)==PP64_OK);
 assert(pp98_step(&cursor,source,&p,&done)==PP64_OK&&!done);
 assert(pp98_cancel(&cursor)==PP64_CANCELLED);
 reopen();check('x',2,1,4097,77);
 assert(pp130_begin_fenced(&cursor,&b,&l,&w,nodes,128,current,previous,128,pair.sequence,
  fence,&a,2,1,8193)==PP64_OK);
 do{assert(pp98_step(&cursor,source,&p,&done)==PP64_OK);}while(!done);
 assert(pp98_commit(&cursor,&pair)==PP64_OK);
 reopen();check('x',2,2,8193,91);check('y',3,1,4097,77);
 for(unsigned i=0;i<2;i++)for(uint64_t j=0;j<held[i].sectors;j++)
  for(unsigned k=0;k<512;k++)assert(disk[2+D+I+held[i].first+j][k]==0x5a);
 puts("STYLEFS FENCED WRITERS PASS: create, copy, resumable cancel/commit, no held sector overwritten");
 /* Independent fixture; retain the exact historical 13-cut regression. */
 memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
}
#endif
int main(void){
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);reopen();
#ifdef STYLEOS_UPDATE_HOLD_TEST
 fenced_writes();
#endif
 struct pattern s={31,UINT64_MAX,0};
 assert(put('b',9,0,32769,&s)==PP64_OK);reopen();check('b',9,1,32769,31);
 s.seed=44;assert(put('a',2,0,513,&s)==PP64_OK);reopen();
 check('a',2,1,513,44);check('b',9,1,32769,31);
 s.seed=55;assert(put('c',15,0,0,&s)==PP64_OK);reopen();check('c',15,1,0,55);
 s.seed=66;s.cancel=32768;
 assert(put('b',9,1,32769,&s)==PP64_CANCELLED);reopen();check('b',9,1,32769,31);
 s.cancel=UINT64_MAX;memcpy(saved,durable,sizeof saved);
 assert(put('a',2,1,513,&s)==PP64_OK);unsigned ops=writes;assert(ops==13);
 reopen();check('a',2,2,513,66);check('b',9,1,32769,31);
 for(unsigned cut=1;cut<=ops;cut++){
  memcpy(durable,saved,sizeof durable);reopen();fail=cut;
  assert(put('a',2,1,513,&s)==PP64_UNCERTAIN);
  reopen();check('a',2,1,513,44);check('b',9,1,32769,31);
  assert(put('a',2,1,513,&s)==PP64_OK);reopen();check('a',2,2,513,66);
 }
 struct sd64_key k=key('a');struct pattern p={66,UINT64_MAX,0};
 assert(pp64_get(&b,&l,&w,nodes,128,current,128,pair.sequence-1,&k,2,2,sink,&p)==PP64_INVALID);
 /* Corrupt actual file contents, use accepting sink to exercise CRC. */
 size_t len=0;assert(ip64_export(&b,7,l.inode,&w.pair.inode.root,2,&w.source,&len)==IP64_OK);
 struct sfs64_map m;assert(sfs64_map_decode(w.source.map,len,F,1,&m));
 struct sfs_extent64 e;uint64_t local;size_t take;
 assert(sfs64_map_chunk(&m,0,1,&e,&local,&take));
 durable[2+D+I+e.first][0]^=1;reopen();
 assert(pp64_get(&b,&l,&w,nodes,128,current,128,pair.sequence,&k,2,2,accept,0)==PP64_CORRUPT);
 puts("STYLEFS 32 PAGED STREAM PASS: real bytes, multi-window, sorted merge, zero length, cancellation, 13 interrupted replacement writes");
 return 0;
}
