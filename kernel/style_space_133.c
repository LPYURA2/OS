#include <styleos/style_space_133.h>
#include "monocypher-ed25519.h"
static uint64_t le(const uint8_t *p,unsigned n){uint64_t v=0;while(n)v=(v<<8)|p[--n];return v;}
static int32_t signed32(const uint8_t *p){uint32_t x=(uint32_t)le(p,4);return x<=INT32_MAX?(int32_t)x:-1-(int32_t)(UINT32_MAX-x);}
static bool equal(const uint8_t *a,const uint8_t *b,size_t n){unsigned d=0;while(n--)d|=*a++^*b++;return !d;}
struct parser {sp133_read read;void *ctx;uint64_t at,total;crypto_sha512_ctx sha;};
static enum po64_status take(struct parser *p,uint8_t *b,size_t n){
 if(n>p->total-p->at)return PO64_INVALID;
 if(!p->read(p->ctx,p->at,b,n))return PO64_IO;
 crypto_sha512_update(&p->sha,b,n);p->at+=n;return PO64_OK;
}
static bool idchar(uint8_t c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';}
static enum po64_status parse(sp133_read read,void *ctx,uint64_t total,struct sp133_manifest *manifest,uint64_t ordinal,struct sp133_window *window){
 uint8_t h[SP133_HEADER],buf[1024],digest[64];
 if(!read||total<sizeof h)return PO64_INVALID;
 if(!read(ctx,0,h,sizeof h))return PO64_IO;
 if(!equal(h,(const uint8_t *)"STYSPC01",8))return PO64_INVALID;
 /* The final two magic bytes identify the format version. */
 uint64_t count=le(h+8,8),bytes=le(h+16,8);
 if(bytes!=total-sizeof h||count>bytes/(SP133_RECORD+1u))return PO64_INVALID;
 struct parser p={.read=read,.ctx=ctx,.at=sizeof h,.total=total};crypto_sha512_init(&p.sha);
 struct sp133_window selected={0};bool focused=false;
 for(uint64_t i=0;i<count;i++){
  enum po64_status rc=take(&p,buf,SP133_RECORD);if(rc!=PO64_OK)return rc;
  struct sp133_window w={.runtime=(uint32_t)le(buf,4),.flags=(uint32_t)le(buf+4,4),
   .x=signed32(buf+8),.y=signed32(buf+12),.width=signed32(buf+16),.height=signed32(buf+20),
   .id_bytes=le(buf+24,8),.schema=le(buf+32,8),.state_bytes=le(buf+40,8),.id_at=p.at};
  if((w.runtime!=SP133_NATIVE&&w.runtime!=SP133_WINSTYLE)||(w.flags&~7u)||w.width<=0||w.height<=0||
     ((w.flags&SP133_FOCUSED)&&(focused||(w.flags&SP133_MINIMIZED)))||!w.id_bytes||
     (!w.schema&&w.state_bytes)||w.id_bytes>total-p.at||w.state_bytes>total-p.at-w.id_bytes)return PO64_INVALID;
  if(w.flags&SP133_FOCUSED)focused=true;
  uint8_t prev=0;
  for(uint64_t n=0;n<w.id_bytes;){
   size_t k=w.id_bytes-n>sizeof buf?sizeof buf:(size_t)(w.id_bytes-n);
   rc=take(&p,buf,k);if(rc!=PO64_OK)return rc;
   for(size_t j=0;j<k;j++){uint8_t c=buf[j];if(!idchar(c)||(!prev&&c=='.')||(prev=='.'&&c=='.'))return PO64_INVALID;prev=c;}
   n+=k;
  }
  if(prev=='.')return PO64_INVALID;
  w.state_at=p.at;
  for(uint64_t n=0;n<w.state_bytes;){
   size_t k=w.state_bytes-n>sizeof buf?sizeof buf:(size_t)(w.state_bytes-n);
   rc=take(&p,buf,k);if(rc!=PO64_OK)return rc;n+=k;
  }
  if(window&&i==ordinal)selected=w;
 }
 if(p.at!=total)return PO64_INVALID;
 crypto_sha512_final(&p.sha,digest);if(!equal(digest,h+24,64))return PO64_CORRUPT;
 if(window){if(ordinal>=count)return PO64_END;*window=selected;}
 if(manifest){struct sp133_manifest m={.count=count,.payload_bytes=bytes};for(unsigned i=0;i<64;i++)m.digest[i]=digest[i];*manifest=m;}
 return PO64_OK;
}
enum po64_status sp133_verify(sp133_read read,void *ctx,uint64_t total,struct sp133_manifest *out){
 return out?parse(read,ctx,total,out,0,0):PO64_INVALID;
}
enum po64_status sp133_window_at(sp133_read read,void *ctx,uint64_t total,uint64_t ordinal,struct sp133_window *out){
 return out?parse(read,ctx,total,0,ordinal,out):PO64_INVALID;
}
struct publish {sp133_read read;void *ctx;bool (*cancel)(void *);void *authority;uint64_t total,at;uint8_t header[SP133_HEADER];crypto_sha512_ctx sha;};
static bool stopped(struct publish *s){return s->cancel&&s->cancel(s->authority);}
static bool bound(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct publish *s=ctx;if(at>s->total||n>s->total-at||stopped(s))return false;
 size_t i=0;while(i<n&&at+i<SP133_HEADER){p[i]=s->header[at+i];i++;}
 while(i<n){size_t k=n-i>1024?1024:n-i;if(!s->read(s->ctx,at+i,p+i,k))return false;i+=k;}
 return true;
}
static bool copy(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct publish *s=ctx;if(at!=s->at||!bound(s,at,p,n))return false;
 size_t skip=at<SP133_HEADER?(size_t)(SP133_HEADER-at):0;if(skip>n)skip=n;
 crypto_sha512_update(&s->sha,p+skip,n-skip);s->at+=n;
 if(s->at==s->total){uint8_t d[64];crypto_sha512_final(&s->sha,d);if(!equal(d,s->header+24,64))return false;}
 return !stopped(s);
}
enum po64_status sp133_save(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,const struct po64_row *old,
 sp133_read read,void *ctx,uint64_t total,bool (*cancel)(void *),void *authority){
 if(!fs||!dest||!read||total<SP133_HEADER||!sd64_key_valid(dest)||po134_stage_name(dest))return PO64_INVALID;
 if(!fs->active||!fs->writable||!fs->namespace_root||!fs->namespace_account||!fs->namespace_session)return PO64_DENIED;
 if(old&&(old->entry.kind!=SD64_FILE||!sd64_key_valid(&old->entry.key)||sd64_compare(&old->entry.key,dest)))return PO64_INVALID;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 struct publish p={.read=read,.ctx=ctx,.total=total,.cancel=cancel,.authority=authority};
 if(stopped(&p))return PO64_CANCELLED;
 if(!read(ctx,0,p.header,sizeof p.header))return PO64_IO;
 struct sp133_manifest m;enum po64_status rc=sp133_verify(bound,&p,total,&m);
 if(stopped(&p))return PO64_CANCELLED;
 if(rc!=PO64_OK)return rc;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 crypto_sha512_init(&p.sha);
 if(!old){struct po64_row row;return po64_create_file(fs,snap,dest,total,copy,&p,&row);}
 uint64_t token=0;rc=po64_grant_access(fs,407,dest,old->entry.target,old->revision,PO64_WRITE,&token);
 if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,407,token,total,copy,&p);
 if(rc!=PO64_OK&&fs->active&&po64_revoke(fs,407,token)!=PO64_OK)return PO64_UNCERTAIN;
 return rc;
}
