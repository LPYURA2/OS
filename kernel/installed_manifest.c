#include <styleos/installed_manifest.h>
#include "monocypher-ed25519.h"

static uint32_t get32(const uint8_t *p){
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static uint64_t get64(const uint8_t *p){return get32(p)|((uint64_t)get32(p+4)<<32);}
static unsigned get16(const uint8_t *p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static bool blank(const uint8_t *p,size_t n){
    for(size_t i=0;i<n;i++)if(p[i])return false;
    return true;
}
enum im_result im_verify(im_read read,void *ctx,uint64_t total,uint64_t capacity,
                         const uint8_t key[32],struct im_manifest *out){
    if(!read||!key||!out||total<IM_HEADER||blank(key,32))return IM_INVALID;
    uint8_t h[IM_HEADER];
    if(!read(ctx,0,h,sizeof h))return IM_IO;
    if(!same(h,(const uint8_t *)"STYUPD02",8)||get32(h+8)!=2||
       get32(h+12)!=IM_ARCH_X64||get32(h+32)!=IM_FS_ABI||
       get32(h+36)!=IM_BOOT_ABI||!blank(h+IM_SIGNED+IM_SIGNATURE,IM_HEADER-IM_SIGNED-IM_SIGNATURE))
        return IM_INVALID;
    struct im_manifest m={.build=get64(h+16),.bytes=get64(h+24)};
    if(!m.build||m.bytes<128||m.bytes!=total-IM_HEADER)return IM_INVALID;
    if(crypto_ed25519_check(h+IM_SIGNED,key,h,IM_SIGNED))return IM_AUTH;
    if(m.bytes>capacity)return IM_CAPACITY;
    for(unsigned i=0;i<64;i++)m.digest[i]=h[40+i];
    crypto_sha512_ctx sha;crypto_sha512_init(&sha);
    /* Keep the freestanding PE/COFF kernel frame below the compiler's
     * stack-probe threshold. Hash the same complete byte stream. */
    uint8_t data[1024],pe[94]={0};
    uint64_t off=0,pe_at=0;
    while(off<m.bytes){
        uint64_t left=m.bytes-off;
        size_t n=left>sizeof data?sizeof data:(size_t)left;
        if(!read(ctx,IM_HEADER+off,data,n))return IM_IO;
        if(!off){
            if(!same(data,(const uint8_t *)"MZ",2))return IM_INVALID;
            pe_at=get32(data+60);
            if(pe_at<64||pe_at>m.bytes-sizeof pe)return IM_INVALID;
        }
        /* Extract PE fields from the same byte stream that is hashed. */
        uint64_t begin=off>pe_at?off:pe_at;
        uint64_t end=off+n<pe_at+sizeof pe?off+n:pe_at+sizeof pe;
        for(uint64_t at=begin;at<end;at++)pe[at-pe_at]=data[at-off];
        crypto_sha512_update(&sha,data,n);
        off+=n;
    }
    uint8_t digest[64];crypto_sha512_final(&sha,digest);
    if(!same(digest,m.digest,sizeof digest))return IM_AUTH;
    if(!same(pe,(const uint8_t *)"PE\0\0",4)||get16(pe+4)!=IM_ARCH_X64||
       !get16(pe+6)||get16(pe+20)<70||
       (uint64_t)get16(pe+20)>m.bytes-pe_at-24||
       get16(pe+24)!=0x20b||get16(pe+92)!=10)return IM_INVALID;
    *out=m;
    return IM_OK;
}
