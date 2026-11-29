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
static enum im_result header_check(const uint8_t h[IM_HEADER],uint64_t total,uint64_t capacity,
                                    const uint8_t key[32],struct im_manifest *out){
    if(!same(h,(const uint8_t *)"STYUPD02",8)||get32(h+8)!=2||
       get32(h+12)!=IM_ARCH_X64||get32(h+32)!=IM_FS_ABI||
       get32(h+36)!=IM_BOOT_ABI||!blank(h+IM_SIGNED+IM_SIGNATURE,IM_HEADER-IM_SIGNED-IM_SIGNATURE))
        return IM_INVALID;
    struct im_manifest m={.build=get64(h+16),.bytes=get64(h+24)};
    if(!m.build||m.bytes<128||m.bytes!=total-IM_HEADER)return IM_INVALID;
    if(crypto_ed25519_check(h+IM_SIGNED,key,h,IM_SIGNED))return IM_AUTH;
    if(m.bytes>capacity)return IM_CAPACITY;
    for(unsigned i=0;i<64;i++)m.digest[i]=h[40+i];
    *out=m;return IM_OK;
}
static bool pe_valid(const uint8_t pe[94],uint64_t bytes,uint64_t pe_at){
    if(!same(pe,(const uint8_t *)"PE\0\0",4)||get16(pe+4)!=IM_ARCH_X64||
       !get16(pe+6)||get16(pe+20)<70||
       (uint64_t)get16(pe+20)>bytes-pe_at-24||
       get16(pe+24)!=0x20b||get16(pe+92)!=10)return false;
    return true;
}
enum im_result im_verify(im_read read,void *ctx,uint64_t total,uint64_t capacity,
                         const uint8_t key[32],struct im_manifest *out){
    if(!read||!key||!out||total<IM_HEADER||blank(key,32))return IM_INVALID;
    uint8_t h[IM_HEADER];
    if(!read(ctx,0,h,sizeof h))return IM_IO;
    struct im_manifest m;
    enum im_result rc=header_check(h,total,capacity,key,&m);
    if(rc!=IM_OK)return rc;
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
    if(!pe_valid(pe,m.bytes,pe_at))return IM_INVALID;
    *out=m;
    return IM_OK;
}

/* No package-sized storage. The DOS/PE fields are gathered from exactly
 * the same sequential bytes as the authenticated hash. No seeking or
 * second read, so even a split header cannot change interpretation. */
struct im_stream {
    crypto_sha512_ctx sha;
    struct im_manifest manifest;
    const uint8_t *key;
    uint64_t total,capacity,offset,pe_at;
    enum im_result result;
    uint8_t header[IM_HEADER],dos[64],pe[94];
    bool header_ok,dos_ok;
};
static bool stream_error(struct im_stream *s,enum im_result rc){
    s->result=rc;return false;
}
static bool stream_sink(void *ctx,uint64_t at,const uint8_t *data,size_t n){
    struct im_stream *s=ctx;
    if(s->result!=IM_OK)return false;
    if(!data||!n||at!=s->offset||at>s->total||n>s->total-at)
        return stream_error(s,IM_IO);
    while(n){
        if(!s->header_ok){
            size_t take=IM_HEADER-(size_t)s->offset;if(take>n)take=n;
            for(size_t i=0;i<take;i++)s->header[(size_t)s->offset+i]=data[i];
            s->offset+=take;data+=take;n-=take;
            if(s->offset==IM_HEADER){
                enum im_result rc=header_check(s->header,s->total,s->capacity,s->key,&s->manifest);
                if(rc!=IM_OK)return stream_error(s,rc);
                s->header_ok=true;crypto_sha512_init(&s->sha);
            }
            continue;
        }
        uint64_t off=s->offset-IM_HEADER;
        if(!s->dos_ok){
            size_t take=sizeof s->dos-(size_t)off;if(take>n)take=n;
            for(size_t i=0;i<take;i++)s->dos[(size_t)off+i]=data[i];
            crypto_sha512_update(&s->sha,data,take);
            s->offset+=take;data+=take;n-=take;
            if(s->offset==IM_HEADER+sizeof s->dos){
                if(!same(s->dos,(const uint8_t *)"MZ",2))return stream_error(s,IM_INVALID);
                s->pe_at=get32(s->dos+60);
                if(s->pe_at<64||s->manifest.bytes<sizeof s->pe||
                   s->pe_at>s->manifest.bytes-sizeof s->pe)return stream_error(s,IM_INVALID);
                s->dos_ok=true;
            }
            continue;
        }
        uint64_t begin=off>s->pe_at?off:s->pe_at;
        uint64_t end=off+n<s->pe_at+sizeof s->pe?off+n:s->pe_at+sizeof s->pe;
        for(uint64_t i=begin;i<end;i++)s->pe[i-s->pe_at]=data[i-off];
        crypto_sha512_update(&s->sha,data,n);
        s->offset+=n;n=0;
    }
    return true;
}
enum im_result im_verify_stream(im_pump pump,void *ctx,uint64_t total,uint64_t capacity,
                                const uint8_t key[32],struct im_manifest *out){
    if(!pump||!key||!out||total<IM_HEADER||blank(key,32))return IM_INVALID;
    struct im_stream s={.key=key,.total=total,.capacity=capacity,.result=IM_OK};
    bool ok=pump(ctx,stream_sink,&s);
    if(s.result!=IM_OK)return s.result;
    if(!ok||s.offset!=total||!s.header_ok||!s.dos_ok)return IM_IO;
    uint8_t digest[64];crypto_sha512_final(&s.sha,digest);
    if(!same(digest,s.manifest.digest,sizeof digest))return IM_AUTH;
    if(!pe_valid(s.pe,s.manifest.bytes,s.pe_at))return IM_INVALID;
    *out=s.manifest;return IM_OK;
}
