#include <styleos/native_tea_local_133.h>
#include <styleos/native_tea_stylefs.h>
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
static struct ntr104_registry reg;
static uint8_t pkg[NTP105_MAX_PACKAGE],scratch[NTP105_MAX_PACKAGE];static size_t bytes;
static struct po64_snapshot snap(void){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);return s;}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent,.length=(uint16_t)strlen(name)};memcpy(k.name,name,k.length);return k;}
static struct po64_row find(const struct sd64_key *k){struct po64_row r;assert(po159_lookup(&fs,snap(),k,&r)==PO64_OK);return r;}
static uint64_t mkdir(uint64_t p,const char *name){struct sd64_key k=key(p,name);assert(po64_mkdir(&fs,snap(),&k,0)==PO64_OK);return find(&k).entry.target;}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static void cold(void){if(fs.active)assert(po64_unmount(&fs)==PO64_OK);reopen();mount();}
static bool read_pkg(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>bytes||n>bytes-at)return false;memcpy(p,pkg+at,n);return true;}
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);bytes=fread(pkg,1,sizeof pkg,f);assert(bytes&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));
 struct nta133_review review;assert(nta133_review_local(pkg,bytes,&review)==NTA133_OK);
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 uint64_t users=mkdir(1,"Users"),alice=mkdir(users,"Alice"),bob=mkdir(users,"Bob"),apps=mkdir(alice,"Apps"),other=mkdir(bob,"Apps");
 assert(po132_restrict_profile(&fs,alice,users,1,1)==PO64_OK);
 struct sd64_key src=key(alice,"External.tea");struct po64_row source,installed;
 assert(po64_create_file(&fs,snap(),&src,bytes,read_pkg,0,&source)==PO64_OK);
 source=find(&src);unsigned slot=999;
 assert(nts106_install(&fs,&reg,406,&source,apps,scratch,bytes,&slot)==PO64_DENIED&&slot==999);
 assert(nta133_admit_local(&reg,pkg,bytes,review.package_sha,true,true,&slot)==NTA133_OK);
 assert(nts106_install(&fs,&reg,406,&source,other,scratch,bytes,&slot)==PO64_DENIED);
 fail=writes+1;assert(nts106_install(&fs,&reg,406,&source,apps,scratch,bytes,&slot)!=PO64_OK);
 cold();assert(po132_restrict_profile(&fs,alice,users,1,1)==PO64_OK);source=find(&src);
 assert(nts106_resolve(&fs,&reg,406,slot,apps,scratch,bytes,&installed)==PO64_END);
 assert(nts106_install(&fs,&reg,406,&source,apps,scratch,bytes,&slot)==PO64_OK);
 assert(po64_change_file(&fs,snap(),&source,0)==PO64_OK);
 cold();assert(po132_restrict_profile(&fs,alice,users,1,1)==PO64_OK);
 assert(nts106_resolve(&fs,&reg,406,slot,apps,scratch,bytes,&installed)==PO64_OK&&installed.bytes==bytes);
 assert(nts106_resolve(&fs,&reg,406,slot,other,scratch,bytes,&installed)==PO64_DENIED);
 memset(&reg,0,sizeof reg);assert(nts106_resolve(&fs,&reg,406,slot,apps,scratch,bytes,&installed)==PO64_DENIED);
 assert(po64_unmount(&fs)==PO64_OK);
 puts("TEA133 unknown unsigned package with existing StyleFS installer: atomic copy, failure recovery, profile isolation, source deletion, cold resolve and no implicit persisted trust PASS");
}
