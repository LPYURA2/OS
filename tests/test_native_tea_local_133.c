#include <styleos/native_tea_local_133.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct ntr104_registry registry;
static uint8_t pkg[NTP105_MAX_PACKAGE];
static void *allocate(void *ctx,size_t n){(void)ctx;return malloc(n);}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
static size_t readfile(const char *path){FILE *f=fopen(path,"rb");assert(f);size_t n=fread(pkg,1,sizeof pkg,f);assert(n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));return n;}
int main(int argc,char **argv){
 assert(argc==23);assert(ntr104_configure(&registry,(struct kr132_allocator){0,allocate,release,0}));
 for(unsigned i=0;i<18;i++){
  size_t n=readfile(argv[i+1]);struct nta133_review review={0};unsigned slot=999;
  assert(nta133_review_local(pkg,n,&review)==NTA133_OK&&review.layout.code_pages&&review.title[0]);
  if(i==17)assert(!strcmp(review.title,"Пример \\\""));
  assert(ntr104_match(&registry,pkg,n,&slot)==NTR104_UNAPPROVED&&slot==999);
  assert(nta133_admit_local(&registry,pkg,n,review.package_sha,true,false,&slot)==NTA133_DENIED&&slot==999);
  assert(nta133_admit_local(&registry,pkg,n,review.package_sha,false,true,&slot)==NTA133_DENIED&&slot==999);
  uint8_t wrong[32]={0};assert(nta133_admit_local(&registry,pkg,n,wrong,true,true,&slot)==NTA133_DENIED&&slot==999);
  pkg[n-1]^=1;assert(nta133_admit_local(&registry,pkg,n,review.package_sha,true,true,&slot)==NTA133_PACKAGE&&slot==999);pkg[n-1]^=1;
  assert(nta133_admit_local(&registry,pkg,n,review.package_sha,true,true,&slot)==NTA133_OK&&slot==i);
  assert(ntr104_match(&registry,pkg,n,&slot)==NTR104_OK&&slot==i);
  slot=999;assert(nta133_admit_local(&registry,pkg,n,review.package_sha,true,true,&slot)==NTA133_DUPLICATE&&slot==999);
 }
 for(int i=19;i<argc;i++){
  size_t n=readfile(argv[i]);struct nta133_review review={0},before=review;unsigned slot=999;uint8_t hash[32];nte_sha256(pkg,n,hash);
  assert(nta133_review_local(pkg,n,&review)==NTA133_PACKAGE&&!memcmp(&review,&before,sizeof review));
  assert(nta133_admit_local(&registry,pkg,n,hash,true,true,&slot)==NTA133_PACKAGE&&slot==999);
 }
 assert(ntr104_capacity(&registry)>=18);kr132_zero(registry.dynamic.data,(size_t)registry.dynamic.capacity*sizeof(struct ntr104_record));kr132_reclaim(&registry.dynamic,sizeof(struct ntr104_record));
 puts("TEA133 local unsigned admission: 18 unknown packages, exact consent, no signature downgrade, UTF-8 title, malformed manifest, hash, permissions and ELF refusal PASS");
}
