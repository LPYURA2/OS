#include <styleos/style_capsule_review_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t app[1048576],dep[1048576],signed_dep[1048576+104],scratch[1048576+104],capsule[2200000],sk[64],pk[32];
static struct sc133_package_review rows[2];static size_t app_n,dep_n,total;static unsigned passes;static bool change,stop;
static size_t load(const char *path,uint8_t *p,size_t cap){FILE *f=fopen(path,"rb");assert(f);size_t n=fread(p,1,cap,f);assert(n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));return n;}
static void put(uint8_t *p,uint64_t x,unsigned n){while(n--){*p++=(uint8_t)x;x>>=8;}}
static void add(unsigned kind,const char *name,const uint8_t *p,size_t n){size_t len=strlen(name);assert(total+24+len+n<=sizeof capsule);uint8_t *h=capsule+total;put(h,kind,4);put(h+4,0,4);put(h+8,len,8);put(h+16,n,8);memcpy(h+24,name,len);memcpy(h+24+len,p,n);total+=24+len+n;}
static void fixture(bool bad){
 total=SC133_HEADER;add(SC133_APP,"app.tea",app,app_n);if(bad)signed_dep[40]^=1;
 add(SC133_DEPENDENCY,"dep.tea",signed_dep,dep_n+104);if(bad)signed_dep[40]^=1;
 add(SC133_DATA,"note",(const uint8_t *)"abc",3);
 memcpy(capsule,"STYCAP01",8);put(capsule+8,1,4);put(capsule+12,0x8664,4);put(capsule+16,3,8);put(capsule+24,total-SC133_HEADER,8);
 crypto_sha512(capsule+32,capsule+SC133_HEADER,total-SC133_HEADER);crypto_ed25519_sign(capsule+96,sk,capsule,96);
}
static bool read_at(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;assert(n<=1024);if(at>total||n>total-at)return false;if(at==SC133_HEADER)passes++;memcpy(p,capsule+at,n);if(change&&passes==2&&at+n==total)p[n-1]^=1;return true;}
static bool cancel(void *ctx){(void)ctx;return stop&&passes==2;}
static enum sc133_review_status review(size_t slots,size_t cap,struct sc133_package_list *out){passes=0;return sc133_review_packages(read_at,0,total,pk,scratch,cap,rows,slots,cancel,0,out);}
static void cleared(size_t n){const uint8_t *p=(const uint8_t *)rows;for(size_t i=0;i<n*sizeof *rows;i++)assert(!p[i]);}
int main(int argc,char **argv){
 assert(argc==3);app_n=load(argv[1],app,sizeof app);dep_n=load(argv[2],dep,sizeof dep);uint8_t seed[32]={9},psk[64],ppk[32],msg[48],sha[32];crypto_ed25519_key_pair(sk,pk,seed);seed[0]=10;crypto_ed25519_key_pair(psk,ppk,seed);
 memcpy(signed_dep,"STYTSG01",8);memcpy(signed_dep+8,ppk,32);memcpy(signed_dep+104,dep,dep_n);memcpy(msg,"STYLEOS-TEA-SIG1",16);nte_sha256(dep,dep_n,msg+16);crypto_ed25519_sign(signed_dep+40,psk,msg,sizeof msg);
 fixture(false);struct sc133_package_list out={0};assert(review(2,sizeof scratch,&out)==SCR133_OK);assert(out.count==2&&out.manifest.records==3&&!memcmp(out.manifest.digest,capsule+32,64));
 assert(rows[0].ordinal==0&&rows[0].kind==SC133_APP&&!rows[0].tea.signed_package&&!strcmp(rows[0].name,"app.tea"));nte_sha256(app,app_n,sha);assert(!memcmp(sha,rows[0].tea.package_sha,32));
 assert(rows[1].ordinal==1&&rows[1].kind==SC133_DEPENDENCY&&rows[1].tea.signed_package&&!strcmp(rows[1].name,"dep.tea"));nte_sha256(signed_dep,dep_n+104,sha);assert(!memcmp(sha,rows[1].tea.package_sha,32));for(size_t i=0;i<dep_n+104;i++)assert(!scratch[i]);
 struct sc133_package_list before=out;
 assert(review(1,sizeof scratch,&out)==SCR133_RESOURCE);cleared(1);
 assert(review(2,1,&out)==SCR133_RESOURCE);cleared(2);
 change=true;assert(review(2,sizeof scratch,&out)==SCR133_AUTH);change=false;cleared(2);
 stop=true;assert(review(2,sizeof scratch,&out)==SCR133_CANCELLED);stop=false;cleared(2);
 fixture(true);assert(review(2,sizeof scratch,&out)==SCR133_PACKAGE);cleared(2);
 fixture(false);capsule[96]^=1;assert(review(2,sizeof scratch,&out)==SCR133_AUTH);cleared(2);
 assert(out.count==before.count&&!memcmp(out.manifest.digest,before.manifest.digest,64));
 puts("CAPSULE133 open package review: real unsigned app + signed dependency, exact digests, no signature downgrade, changed data, cancellation and workspace refusal PASS");
}
