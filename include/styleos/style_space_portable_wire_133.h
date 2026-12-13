#ifndef STYLEOS_SPACE_PORTABLE_WIRE_133_H
#define STYLEOS_SPACE_PORTABLE_WIRE_133_H
#include <styleos/style_space_portable_manifest_133.h>
#include <styleos/style_capsule_133.h>
#include <styleos/sha256.h>
#include "monocypher-ed25519.h"
/* STYCAP04 body: canonical STYPGM01 manifest, then package bytes in
 * package-table order, then file bytes in data-table order. Directories
 * have no payload. Manifest: 40-byte header (magic, LE64 name bytes,
 * package/data/window counts), UTF-8 space name, 40-byte package records
 * (SHA256, LE64 bytes), 88-byte data records (LE64 parent, LE32 kind/name
 * bytes, LE64 bytes, SHA512) followed by name, 48-byte window records
 * (LE32 kind/flags/x/y/w/h, LE64 package/schema/state bytes) followed by
 * portable state. STYPGM02 adds LE64 package owner and LE32 area at
 * offsets 88/96 of each data record (100 bytes before name). V1 unchanged.
 * No serialized pointers, local IDs or padding.
 * Immutable source, serialized trusted supervisor, disjoint caller-owned
 * buffers. Nothing in this layer installs, grants, dispatches or writes. */
enum { SP133_PW_HEADER=40,SP133_PW_PACKAGE=40,SP133_PW_DATA=88,SP133_PW_DATA_SCOPED=100,SP133_PW_WINDOW=48 };
struct sp133_pw_shape {
 struct sc133_workspace_manifest envelope;
 size_t packages,data,windows,name_bytes;uint32_t version;
};
struct sp133_pw_buffers {
 uint8_t *manifest;size_t manifest_bytes;
 struct sp133_pm_package *packages;size_t package_count;
 struct sp133_pm_data *data;size_t data_count;
 struct sp133_pm_window *windows;size_t window_count;
};
struct sp133_pw_reviewed {
 struct sp133_pm_group group;
 struct sd64_key name;
 struct sc133_workspace_manifest envelope;
};
static inline uint64_t sp133_pw_le(const uint8_t *p,unsigned n){
 uint64_t v=0;while(n)v=(v<<8)|p[--n];return v;
}
static inline int32_t sp133_pw_i32(const uint8_t *p){
 uint32_t v=(uint32_t)sp133_pw_le(p,4);return v<=INT32_MAX?(int32_t)v:-1-(int32_t)(UINT32_MAX-v);
}
static inline enum po64_status sp133_pw_status(enum sc133_status s){
 switch(s){case SC133_OK:return PO64_OK;case SC133_AUTH:return PO64_CORRUPT;
 case SC133_IO:return PO64_IO;case SC133_CANCELLED:return PO64_CANCELLED;default:return PO64_INVALID;}
}
static inline bool sp133_pw_header(const uint8_t *h,uint64_t total,struct sp133_pw_shape *s){
 if(total<SP133_PW_HEADER||total>SIZE_MAX)return false;
 uint32_t version=!sp133_pm_cmp(h,8,(const uint8_t *)"STYPGM01",8)?SP133_PM_VERSION:
                  !sp133_pm_cmp(h,8,(const uint8_t *)"STYPGM02",8)?SP133_PM_VERSION_SCOPED:0;
 if(!version)return false;
 size_t record=version==SP133_PM_VERSION?SP133_PW_DATA:SP133_PW_DATA_SCOPED;
 uint64_t left=total-SP133_PW_HEADER,n=sp133_pw_le(h+8,8),p=sp133_pw_le(h+16,8),d=sp133_pw_le(h+24,8),w=sp133_pw_le(h+32,8);
 if(!n||n>SD64_NAME||n>left||!w)return false;
 left-=n;
 if(p>left/SP133_PW_PACKAGE||p>SIZE_MAX/sizeof(struct sp133_pm_package))return false;
 left-=p*SP133_PW_PACKAGE;
 if(d>left/record||d>SIZE_MAX/sizeof(struct sp133_pm_data))return false;
 left-=d*record;
 if(w>left/SP133_PW_WINDOW||w>SIZE_MAX/sizeof(struct sp133_pm_window))return false;
 s->packages=(size_t)p;s->data=(size_t)d;s->windows=(size_t)w;s->name_bytes=(size_t)n;s->version=version;return true;
}
/* Sizing only after authenticated envelope. Review reauthenticates and
 * compares this exact identity, then hashes the bytes actually decoded. */
static inline enum po64_status sp133_pw_inspect(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],struct sp133_pw_shape *out){
 if(!out)return PO64_INVALID;
 struct sp133_pw_shape s={0};
 enum po64_status rc=sp133_pw_status(sc133_workspace_verify(read,ctx,total,key,&s.envelope));if(rc!=PO64_OK)return rc;
 uint8_t h[SP133_PW_HEADER];
 if(s.envelope.manifest_bytes<sizeof h)return PO64_INVALID;
 if(!read(ctx,SC133_HEADER,h,sizeof h))return PO64_IO;
 if(!sp133_pw_header(h,s.envelope.manifest_bytes,&s))return PO64_INVALID;
 *out=s;return PO64_OK;
}
/* Reuse the existing SHA256 compression primitive. Bounded buffer, one
 * sequential pass over package bytes; the same bytes feed the body hash. */
static inline enum po64_status sp133_pw_package_hash(sc133_read read,void *ctx,uint64_t start,uint64_t bytes,
 crypto_sha512_ctx *whole,uint8_t out[32]){
 if(!bytes||bytes>UINT32_MAX)return PO64_INVALID;
 uint32_t h[8]={0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
 uint8_t b[1024],tail[128]={0};size_t rem=0;
 for(uint64_t at=0;at<bytes;){
  size_t n=bytes-at>sizeof b?sizeof b:(size_t)(bytes-at);
  if(!read(ctx,start+at,b,n))return PO64_IO;
  crypto_sha512_update(whole,b,n);
  size_t i=0;for(;n-i>=64;i+=64)s_sha_block(h,b+i);
  rem=n-i;for(size_t j=0;j<rem;j++)tail[j]=b[i+j];
  at+=n;
 }
 tail[rem]=0x80;size_t end=rem>=56?120:56;uint64_t bits=bytes*8;
 for(unsigned i=0;i<8;i++)tail[end+i]=(uint8_t)(bits>>(56-8*i));
 s_sha_block(h,tail);if(end==120)s_sha_block(h,tail+64);
 for(unsigned i=0;i<8;i++)for(unsigned j=0;j<4;j++)out[i*4+j]=(uint8_t)(h[i]>>(24-8*j));
 return PO64_OK;
}
static inline enum po64_status sp133_pw_file_hash(sc133_read read,void *ctx,uint64_t start,uint64_t bytes,
 crypto_sha512_ctx *whole,uint8_t out[64]){
 crypto_sha512_ctx h;crypto_sha512_init(&h);uint8_t b[1024];
 for(uint64_t at=0;at<bytes;){
  size_t n=bytes-at>sizeof b?sizeof b:(size_t)(bytes-at);
  if(!read(ctx,start+at,b,n))return PO64_IO;
  crypto_sha512_update(&h,b,n);crypto_sha512_update(whole,b,n);at+=n;
 }
 crypto_sha512_final(&h,out);return PO64_OK;
}
/* All decoded buffers provisional until OK. No provider callback until
 * every package/file byte and whole body digest have matched. A successful
 * review is not consent, package admission, dependency closure or import. */
static inline enum po64_status sp133_pw_review(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],
 const struct sp133_pw_shape *expected,const struct sp133_pw_buffers *b,sp133_pm_provider provider,void *provider_ctx,
 struct sp133_pw_reviewed *out){
 if(!expected||!b||!out||!b->manifest||!b->windows||(!b->packages&&b->package_count)||(!b->data&&b->data_count))return PO64_INVALID;
 struct sp133_pw_shape s;enum po64_status rc=sp133_pw_inspect(read,ctx,total,key,&s);if(rc!=PO64_OK)return rc;
 if(s.envelope.manifest_bytes!=expected->envelope.manifest_bytes||s.envelope.body_bytes!=expected->envelope.body_bytes||
    sp133_pm_cmp(s.envelope.digest,64,expected->envelope.digest,64)||s.packages!=expected->packages||
    s.data!=expected->data||s.windows!=expected->windows||s.name_bytes!=expected->name_bytes||s.version!=expected->version)return PO64_STALE;
 if(b->manifest_bytes!=s.envelope.manifest_bytes||b->package_count!=s.packages||b->data_count!=s.data||b->window_count!=s.windows)return PO64_FULL;
 size_t n=b->manifest_bytes;
 for(size_t at=0;at<n;){size_t k=n-at>1024?1024:n-at;
  if(!read(ctx,SC133_HEADER+at,b->manifest+at,k))return PO64_IO;
  at+=k;
 }
 struct sp133_pw_shape parsed={0};
 if(!sp133_pw_header(b->manifest,n,&parsed)||parsed.packages!=s.packages||parsed.data!=s.data||
    parsed.windows!=s.windows||parsed.name_bytes!=s.name_bytes||parsed.version!=s.version)return PO64_INVALID;
 size_t at=SP133_PW_HEADER;
 struct sd64_key name={.parent=1,.length=(uint16_t)s.name_bytes};
 for(size_t j=0;j<s.name_bytes;j++)name.name[j]=b->manifest[at+j];
 if(!sp133_portable_component(&name))return PO64_INVALID;
 at+=s.name_bytes;
 for(size_t i=0;i<s.packages;i++){
  if(n-at<SP133_PW_PACKAGE)return PO64_INVALID;
  const uint8_t *p=b->manifest+at;struct sp133_pm_package v={.bytes=sp133_pw_le(p+32,8)};
  for(unsigned j=0;j<32;j++)v.digest[j]=p[j];
  if(!styleos_package_size_valid(v.bytes))return PO64_INVALID;
  b->packages[i]=v;at+=SP133_PW_PACKAGE;
 }
 size_t data_record=s.version==SP133_PM_VERSION?SP133_PW_DATA:SP133_PW_DATA_SCOPED;
 for(size_t i=0;i<s.data;i++){
  if(n-at<data_record)return PO64_INVALID;
  const uint8_t *p=b->manifest+at;uint64_t len=sp133_pw_le(p+12,4);
  if(!len||len>SD64_NAME||len>n-at-data_record)return PO64_INVALID;
  struct sp133_pm_data v={.parent=sp133_pw_le(p,8),.kind=(uint32_t)sp133_pw_le(p+8,4),
      .name_bytes=(uint16_t)len,.bytes=sp133_pw_le(p+16,8)};
  if(v.kind!=SD64_DIRECTORY&&v.kind!=SD64_FILE)return PO64_INVALID;
  for(unsigned j=0;j<64;j++)v.digest[j]=p[24+j];
  if(s.version==SP133_PM_VERSION_SCOPED){v.owner=sp133_pw_le(p+88,8);v.area=(uint32_t)sp133_pw_le(p+96,4);}
  for(size_t j=0;j<len;j++)v.name[j]=p[data_record+j];
  b->data[i]=v;at+=data_record+(size_t)len;
 }
 for(size_t i=0;i<s.windows;i++){
  if(n-at<SP133_PW_WINDOW)return PO64_INVALID;
  const uint8_t *p=b->manifest+at;uint64_t len=sp133_pw_le(p+40,8);
  if(len>n-at-SP133_PW_WINDOW)return PO64_INVALID;
  b->windows[i]=(struct sp133_pm_window){.kind=(uint32_t)sp133_pw_le(p,4),.flags=(uint32_t)sp133_pw_le(p+4,4),
   .x=sp133_pw_i32(p+8),.y=sp133_pw_i32(p+12),.width=sp133_pw_i32(p+16),.height=sp133_pw_i32(p+20),
   .package=sp133_pw_le(p+24,8),.schema=sp133_pw_le(p+32,8),.state_bytes=(size_t)len,.state=len?p+SP133_PW_WINDOW:0};
  at+=SP133_PW_WINDOW+(size_t)len;
 }
 if(at!=n)return PO64_INVALID;
 struct sp133_pm_group g={s.version,b->packages,s.packages,b->data,s.data,b->windows,s.windows};
 uint64_t pos=s.envelope.manifest_bytes,body=s.envelope.body_bytes;
 crypto_sha512_ctx whole;crypto_sha512_init(&whole);crypto_sha512_update(&whole,b->manifest,n);
 uint8_t digest[64];
 for(size_t i=0;i<s.packages;i++){
  uint64_t bytes=b->packages[i].bytes;if(bytes>body-pos)return PO64_INVALID;
  rc=sp133_pw_package_hash(read,ctx,SC133_HEADER+pos,bytes,&whole,digest);if(rc!=PO64_OK)return rc;
  if(sp133_pm_cmp(digest,32,b->packages[i].digest,32))return PO64_CORRUPT;
  pos+=bytes;
 }
 for(size_t i=0;i<s.data;i++){
  if(b->data[i].kind==SD64_DIRECTORY)continue;
  uint64_t bytes=b->data[i].bytes;if(bytes>body-pos)return PO64_INVALID;
  rc=sp133_pw_file_hash(read,ctx,SC133_HEADER+pos,bytes,&whole,digest);if(rc!=PO64_OK)return rc;
  if(sp133_pm_cmp(digest,64,b->data[i].digest,64))return PO64_CORRUPT;
  pos+=bytes;
 }
 if(pos!=body)return PO64_INVALID;
 crypto_sha512_final(&whole,digest);
 if(sp133_pm_cmp(digest,64,s.envelope.digest,64))return PO64_CORRUPT;
 rc=sp133_pm_review(&g,provider,provider_ctx);if(rc!=PO64_OK)return rc;
 *out=(struct sp133_pw_reviewed){g,name,s.envelope};return PO64_OK;
}
#endif
