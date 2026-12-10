#include <styleos/native_tea_admission_133.h>
#include "monocypher-ed25519.h"
static bool separate(const void *p,size_t n,const void *q,size_t m){
 return p&&q&&n&&m&&n<=UINTPTR_MAX-(uintptr_t)p&&m<=UINTPTR_MAX-(uintptr_t)q&&
 ((uintptr_t)p+n<=(uintptr_t)q||(uintptr_t)q+m<=(uintptr_t)p);
}
void nta133_message(const uint8_t digest[32],uint8_t message[NTA133_MESSAGE_BYTES]){
 static const uint8_t domain[16]={'S','T','Y','L','E','O','S','-','T','E','A','-','S','I','G','1'};
 for(unsigned i=0;i<16;i++)message[i]=domain[i];
 for(unsigned i=0;i<32;i++)message[16+i]=digest[i];
}
enum nta133_status nta133_admit(struct ntr104_registry *r,const uint8_t *pkg,size_t n,
 const struct nts_pin *pin,const char *title,bool wait_input,const uint8_t key[32],const uint8_t sig[64],bool consent,unsigned *slot){
 if(!pin||!title||!key||!sig||!slot||!styleos_package_size_valid(n)||
    !ntr104_external(r,pin,sizeof *pin)||!ntr104_external(r,pkg,n)||
    !ntr104_external(r,key,32)||!ntr104_external(r,sig,64)||!ntr104_external(r,slot,sizeof *slot)||
    !separate(pkg,n,slot,sizeof *slot)||!separate(key,32,slot,sizeof *slot)||!separate(sig,64,slot,sizeof *slot)||
    pin->package_bytes!=n||!pin->manifest_bytes||pin->manifest_bytes>NTR104_MANIFEST||
    !ntr104_external(r,pin->package_sha,32)||!ntr104_external(r,pin->elf_sha,32)||
    !ntr104_external(r,pin->manifest,pin->manifest_bytes))return NTA133_INVALID;
 if(!consent)return NTA133_DENIED;
 unsigned nonzero=0;for(unsigned i=0;i<32;i++)nonzero|=key[i];if(!nonzero)return NTA133_DENIED;
 uint8_t digest[32],message[NTA133_MESSAGE_BYTES];nte_sha256(pkg,n,digest);nta133_message(digest,message);
 if(crypto_ed25519_check(sig,key,message,sizeof message))return NTA133_SIGNATURE;
 struct ntp_payload view={0};
 if(ntp105_open(pkg,n,pin->package_sha,pin->elf_sha,pin->manifest,pin->manifest_bytes,&view)!=NTP_OK)return NTA133_PACKAGE;
 /* Registry copies immutable pins only after the actual package and trusted
  * signature passed. No central pre-registration of the package digest. */
 switch(ntr104_register(r,pin,title,wait_input,slot)){
 case NTR104_OK:return NTA133_OK;
 case NTR104_DUPLICATE:return NTA133_DUPLICATE;
 case NTR104_FULL:return NTA133_RESOURCE;
 default:return NTA133_INVALID;
 }
}
