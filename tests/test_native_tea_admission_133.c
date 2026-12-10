#include <styleos/native_tea_admission_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct ntr104_registry registry;
static uint8_t pkg[NTP105_MAX_PACKAGE],elf[NTP105_MAX_ELF],manifest[NTR104_MANIFEST];
static bool oom;
static void *allocate(void *ctx,size_t n){(void)ctx;return oom?0:malloc(n);}
static void release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
static size_t readfile(const char *path,uint8_t *p,size_t cap){FILE *f=fopen(path,"rb");assert(f);size_t n=fread(p,1,cap,f);assert(n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));return n;}
int main(int argc,char **argv){
 assert(argc==36);assert(ntr104_configure(&registry,(struct kr132_allocator){0,allocate,release,0}));
 uint8_t sk[64],pk[32],seed[32]={3},other_sk[64],other_pk[32],other_seed[32]={4};
 crypto_ed25519_key_pair(sk,pk,seed);crypto_ed25519_key_pair(other_sk,other_pk,other_seed);
 size_t en=readfile(argv[1],elf,sizeof elf);uint8_t eh[32];nte_sha256(elf,en,eh);
 for(unsigned i=0;i<17;i++){
  size_t n=readfile(argv[2+i*2],pkg,sizeof pkg),m=readfile(argv[3+i*2],manifest,sizeof manifest);
  uint8_t hash[32],msg[NTA133_MESSAGE_BYTES],sig[64],bad[64];nte_sha256(pkg,n,hash);nta133_message(hash,msg);
  assert(!memcmp(msg,"STYLEOS-TEA-SIG1",16)&&!memcmp(msg+16,hash,32));
  crypto_ed25519_sign(sig,sk,msg,sizeof msg);crypto_ed25519_sign(bad,other_sk,msg,sizeof msg);
  struct nts_pin pin={hash,eh,manifest,m,(uint32_t)n};unsigned slot=999;
  assert(ntr104_match(&registry,pkg,n,&slot)==NTR104_UNAPPROVED&&slot==999);
  assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,false,&slot)==NTA133_DENIED&&slot==999);
  assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,bad,true,&slot)==NTA133_SIGNATURE&&slot==999);
  pkg[n-1]^=1;assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,true,&slot)==NTA133_SIGNATURE&&slot==999);pkg[n-1]^=1;
  uint8_t zero[32]={0};assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,zero,sig,true,&slot)==NTA133_DENIED&&slot==999);
  pkg[n-1]^=1;uint8_t corrupt_hash[32],corrupt_sig[64];nte_sha256(pkg,n,corrupt_hash);nta133_message(corrupt_hash,msg);
  crypto_ed25519_sign(corrupt_sig,sk,msg,sizeof msg);struct nts_pin corrupt=pin;corrupt.package_sha=corrupt_hash;
  assert(nta133_admit(&registry,pkg,n,&corrupt,"New app",false,pk,corrupt_sig,true,&slot)==NTA133_PACKAGE&&slot==999);pkg[n-1]^=1;
  manifest[0]^=1;assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,true,&slot)==NTA133_PACKAGE&&slot==999);manifest[0]^=1;
  if(i==16){oom=true;assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,true,&slot)==NTA133_RESOURCE&&slot==999);oom=false;}
  assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,true,&slot)==NTA133_OK&&slot==i);
  assert(ntr104_match(&registry,pkg,n,&slot)==NTR104_OK&&slot==i);
  slot=999;assert(nta133_admit(&registry,pkg,n,&pin,"New app",false,pk,sig,true,&slot)==NTA133_DUPLICATE&&slot==999);
 }
 assert(ntr104_capacity(&registry)>=17);
 size_t n=readfile(argv[2],pkg,sizeof pkg);unsigned slot=999;assert(ntr104_match(&registry,pkg,n,&slot)==NTR104_OK&&slot==0);
 kr132_zero(registry.dynamic.data,(size_t)registry.dynamic.capacity*sizeof(struct ntr104_record));kr132_reclaim(&registry.dynamic,sizeof(struct ntr104_record));assert(!registry.dynamic.data&&!registry.dynamic.capacity);
 puts("TEA133 publisher admission: 17 previously unknown real .tea packages, no consent, foreign signature, mutation, signed malformed ZIP, zero key, manifest mismatch, duplicate, allocator refusal and growth PASS");
}
