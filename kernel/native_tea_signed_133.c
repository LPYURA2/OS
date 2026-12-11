#include <styleos/native_tea_local_133.h>
#include "monocypher-ed25519.h"
static bool equal(const uint8_t *a,const uint8_t *b,size_t n){unsigned diff=0;while(n--)diff|=*a++^*b++;return !diff;}
/* Monocypher's cofactored equation accepts low-order A. Refuse keys
 * for which [8]A=0 and noncanonical compressed y encodings. */
static bool signer_key(const uint8_t key[32]){
 static const uint8_t dummy[64]={1},one[32]={1};
 unsigned top=key[31]&127u;
 if(top==127){unsigned i=30;while(i&&key[i]==255)--i;if(!i&&key[0]>=237)return false;}
 return crypto_eddsa_check_equation(dummy,key,one)!=0;
}
enum nta133_status nta133_review_package(const uint8_t *p,size_t n,struct nta133_review *out){
 if(!p||!out||!styleos_package_size_valid(n)||n>UINTPTR_MAX-(uintptr_t)p||sizeof *out>UINTPTR_MAX-(uintptr_t)out||
    !((uintptr_t)p+n<=(uintptr_t)out||(uintptr_t)out+sizeof *out<=(uintptr_t)p))return NTA133_INVALID;
 struct nta133_review r={0};
 bool signed_package=n>=8&&equal(p,(const uint8_t *)"STYTSG01",8);
 size_t offset=signed_package?NTA133_SIGNED_HEADER:0;
 if(n<=offset)return NTA133_PACKAGE;
 enum nta133_status rc=nta133_review_local(p+offset,n-offset,&r);if(rc!=NTA133_OK)return rc;
 for(unsigned i=0;i<32;i++)r.payload_sha[i]=r.package_sha[i];
 if(signed_package){
  uint8_t msg[NTA133_MESSAGE_BYTES];static const uint8_t domain[16]="STYLEOS-TEA-SIG1";
  for(unsigned i=0;i<16;i++)msg[i]=domain[i];
  for(unsigned i=0;i<32;i++)msg[16+i]=r.payload_sha[i];
  if(!signer_key(p+8)||crypto_ed25519_check(p+40,p+8,msg,sizeof msg))return NTA133_SIGNATURE;
  nte_sha256(p+8,32,r.signer_sha);nte_sha256(p,n,r.package_sha);
 }
 r.signed_package=signed_package;r.payload_offset=offset;*out=r;return NTA133_OK;
}
