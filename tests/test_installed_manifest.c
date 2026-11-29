#include <styleos/installed_manifest.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { SIZE=2*1024*1024+37 };
static uint8_t package[IM_HEADER+SIZE];
struct reader { size_t count;uint64_t length;bool fail; };
static bool read_bytes(void *ctx,uint64_t at,uint8_t *out,size_t n){
    struct reader *r=ctx;r->count++;
    assert(n<=1024&&at<=r->length&&n<=r->length-at);
    if(r->fail&&at>=IM_HEADER+4096)return false;
    memcpy(out,package+(size_t)at,n);return true;
}
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void put64(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(8*i));}
static void sign(const uint8_t sk[64]){
    crypto_sha512(package+40,package+IM_HEADER,SIZE);
    crypto_ed25519_sign(package+IM_SIGNED,sk,package,IM_SIGNED);
}
int main(void){
    uint8_t seed[32]={1},sk[64],pk[32],other[32]={2};
    crypto_ed25519_key_pair(sk,pk,seed);
    memcpy(package,"STYUPD02",8);put32(package+8,2);put32(package+12,IM_ARCH_X64);
    put64(package+16,UINT64_C(0x100000001));put64(package+24,SIZE);
    put32(package+32,IM_FS_ABI);put32(package+36,IM_BOOT_ABI);
    uint8_t *p=package+IM_HEADER;
    memcpy(p,"MZ",2);put32(p+60,4090);
    uint8_t *pe=p+4090;memcpy(pe,"PE\0\0",4);
    pe[4]=0x64;pe[5]=0x86;pe[6]=1;pe[20]=112;pe[24]=0x0b;pe[25]=2;pe[92]=10;
    p[SIZE-1]=0x55;sign(sk);
    struct reader r={.length=sizeof package};
    struct im_manifest m={0};
    assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_OK);
    assert(m.build==UINT64_C(0x100000001)&&m.bytes==SIZE&&!memcmp(m.digest,package+40,64));
    assert(r.count==1+(SIZE+1023)/1024);
    struct im_manifest old=m;
    r.count=0;assert(im_verify(read_bytes,&r,r.length,SIZE-1,pk,&m)==IM_CAPACITY&&r.count==1);
    assert(im_verify(read_bytes,&r,r.length-1,SIZE,pk,&m)==IM_INVALID);
    r.count=0;assert(im_verify(read_bytes,&r,r.length,SIZE,other,&m)==IM_AUTH&&r.count==1);
    package[IM_SIGNED]^=1;
    assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_AUTH);package[IM_SIGNED]^=1;
    p[SIZE-1]^=1;assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_AUTH);p[SIZE-1]^=1;
    r.fail=true;assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_IO);r.fail=false;
    package[511]=1;assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_INVALID);package[511]=0;
    put32(package+32,2);sign(sk);
    assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_INVALID);put32(package+32,IM_FS_ABI);
    pe[92]=3;sign(sk);assert(im_verify(read_bytes,&r,r.length,SIZE,pk,&m)==IM_INVALID);
    assert(m.build==old.build&&m.bytes==old.bytes&&!memcmp(m.digest,old.digest,64));
    puts("INSTALLED MANIFEST PASS: Ed25519, streamed >1MiB payload, 64-bit build, PE boundary, compatibility and rejection");
    return 0;
}
