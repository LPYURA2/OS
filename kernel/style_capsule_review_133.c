#include <styleos/style_capsule_review_133.h>
#include "monocypher-ed25519.h"

struct scan {
 sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;
 uint64_t at,total;crypto_sha512_ctx sha;bool stopped;
};
static bool read_checked(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct scan *s=ctx;
 if(s->cancel&&s->cancel(s->authority)){s->stopped=true;return false;}
 return s->read(s->ctx,at,p,n);
}
static bool take(struct scan *s,uint8_t *p,size_t n){
 if(n>s->total-s->at||!read_checked(s,s->at,p,n))return false;
 crypto_sha512_update(&s->sha,p,n);s->at+=n;return true;
}
static uint64_t le(const uint8_t *p,unsigned n){uint64_t v=0;while(n)v=(v<<8)|p[--n];return v;}
static bool apart(const void *p,size_t n,const void *q,size_t m){
 return p&&q&&n&&m&&n<=UINTPTR_MAX-(uintptr_t)p&&m<=UINTPTR_MAX-(uintptr_t)q&&
 ((uintptr_t)p+n<=(uintptr_t)q||(uintptr_t)q+m<=(uintptr_t)p);
}
static void wipe(void *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
enum sc133_review_status sc133_review_packages(sc133_read read,void *ctx,uint64_t total,
 const uint8_t pk[32],uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 bool (*cancel)(void *),void *authority,struct sc133_package_list *out){
 if(!read||!pk||!scratch||!cap||!rows||!slots||!out||slots>SIZE_MAX/sizeof *rows)return SCR133_INVALID;
 size_t extent=slots*sizeof *rows;
 if(!apart(scratch,cap,rows,extent)||!apart(scratch,cap,pk,32)||!apart(scratch,cap,out,sizeof *out)||
    !apart(rows,extent,pk,32)||!apart(rows,extent,out,sizeof *out)||!apart(pk,32,out,sizeof *out))return SCR133_INVALID;
 wipe(rows,extent);
 struct scan s={.read=read,.ctx=ctx,.cancel=cancel,.authority=authority,.at=SC133_HEADER,.total=total};
 struct sc133_manifest m;
 enum sc133_status v=sc133_verify(read_checked,&s,total,pk,&m);
 if(v!=SC133_OK)return s.stopped?SCR133_CANCELLED:v==SC133_AUTH?SCR133_AUTH:v==SC133_IO?SCR133_IO:SCR133_INVALID;
 total=SC133_HEADER+m.bytes;s.total=total;
 crypto_sha512_init(&s.sha);
 enum sc133_review_status rc=SCR133_INVALID;size_t count=0,used=0;unsigned prev=0;
 uint8_t buf[1024];
 for(uint64_t i=0;i<m.records;i++){
  if(total-s.at<SC133_RECORD)goto fail;
  if(!take(&s,buf,SC133_RECORD))goto io;
  unsigned kind=(unsigned)le(buf,4),flags=(unsigned)le(buf+4,4);
  uint64_t names=le(buf+8,8),bytes=le(buf+16,8);
  if(kind<SC133_APP||kind>SC133_DATA||kind<prev||(i==0?kind!=SC133_APP:kind==SC133_APP)||
     (kind<=SC133_DEPENDENCY?flags||!bytes:flags>SC133_DIRECTORY||(flags&&bytes))||
     !names||names>total-s.at||bytes>total-s.at-names)goto fail;
  prev=kind;
  if(kind<=SC133_DEPENDENCY){
   if(names>SD64_NAME||!styleos_package_size_valid(bytes))goto fail;
   if(count==slots||bytes>cap){rc=SCR133_RESOURCE;goto fail;}
   struct sc133_package_review *r=&rows[count];
   struct sd64_key k={.parent=1,.length=(uint16_t)names};
   if(!take(&s,k.name,(size_t)names))goto io;
   if(!sd64_key_valid(&k))goto fail;
   for(size_t j=0;j<(size_t)names;j++)r->name[j]=(char)k.name[j];
   used=(size_t)bytes;
   for(size_t j=0;j<used;){size_t n=used-j>sizeof buf?sizeof buf:used-j;
    if(!take(&s,scratch+j,n))goto io;
    j+=n;
   }
   if(nta133_review_package(scratch,used,&r->tea)!=NTA133_OK){rc=SCR133_PACKAGE;goto fail;}
   wipe(scratch,used);used=0;r->ordinal=i;r->kind=kind;r->bytes=bytes;count++;
  }else{
   uint64_t left=names+bytes;
   while(left){size_t n=left>sizeof buf?sizeof buf:(size_t)left;if(!take(&s,buf,n))goto io;left-=n;}
  }
 }
 if(s.at!=total)goto fail;
 crypto_sha512_final(&s.sha,buf);unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=buf[i]^m.digest[i];
 if(diff){rc=SCR133_AUTH;goto fail;}
 if(cancel&&cancel(authority)){rc=SCR133_CANCELLED;goto fail;}
 *out=(struct sc133_package_list){.manifest=m,.count=count};return SCR133_OK;
io:
 rc=s.stopped?SCR133_CANCELLED:SCR133_IO;
fail:
 if(used)wipe(scratch,used);
 wipe(rows,extent);return rc;
}
