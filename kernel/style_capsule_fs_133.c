#include <styleos/style_capsule_fs_133.h>
#include "monocypher-ed25519.h"
struct publish {
 sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;
 uint64_t size,at,payload_end;uint8_t header[SC133_HEADER],digest[64],key[32];crypto_sha512_ctx sha;
};
static bool read_bound(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct publish *s=ctx;
 if(at>s->size||n>s->size-at||(s->cancel&&s->cancel(s->authority)))return false;
 size_t i=0;
 while(i<n&&at+i<SC133_HEADER){p[i]=s->header[at+i];i++;}
 while(i<n){size_t k=n-i>1024?1024:n-i;if(!s->read(s->ctx,at+i,p+i,k))return false;i+=k;}
 return true;
}
static bool copy_bound(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct publish *s=ctx;
 if(at!=s->at||!read_bound(s,at,p,n))return false;
 size_t skip=at<SC133_HEADER?(size_t)(SC133_HEADER-at):0;if(skip>n)skip=n;
 size_t end=n;if(at>=s->payload_end)end=0;else if(n>s->payload_end-at)end=(size_t)(s->payload_end-at);
 if(end>skip)crypto_sha512_update(&s->sha,p+skip,end-skip);
 for(size_t i=end;i<n;i++)if(at+i>=s->payload_end&&p[i]!=s->key[at+i-s->payload_end])return false;
 s->at+=n;
 if(s->at==s->size){
  uint8_t digest[64];unsigned diff=0;crypto_sha512_final(&s->sha,digest);
  for(unsigned i=0;i<64;i++)diff|=digest[i]^s->digest[i];
  if(diff)return false;
 }
 return !s->cancel||!s->cancel(s->authority);
}
static enum po64_status publish(struct po64_service *fs,struct po64_snapshot snap,
 const struct sd64_key *dest,sc133_read read,void *ctx,uint64_t size,const uint8_t key[32],
 const struct sc133_manifest *expected,bool (*cancel)(void *),void *authority,struct po64_row *out,const struct po133_transient_stage *stage,const struct sc133_state_manifest *state){
 if(!fs||!dest||!read||!key||!out||size<SC133_HEADER||!sd64_key_valid(dest)||po134_stage_name(dest))return PO64_INVALID;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct publish s={.read=read,.ctx=ctx,.cancel=cancel,.authority=authority,.size=size};
 if(!read(ctx,0,s.header,sizeof s.header))return PO64_IO;
 struct sc133_manifest m={0};enum sc133_status rc;
 if(state){struct sc133_state_manifest sm;
  rc=sc133_state_verify_for(read_bound,&s,size,key,&state->target,&sm);
  if(rc==SC133_OK){m=sm.manifest;if(sm.settings!=state->settings||sm.data!=state->data||sm.paths!=state->paths)rc=SC133_AUTH;}
 }else rc=sc133_verify(read_bound,&s,size,key,&m);
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 if(rc!=SC133_OK)return rc==SC133_IO?PO64_IO:rc==SC133_AUTH?PO64_DENIED:PO64_INVALID;
 if(expected){unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=expected->digest[i]^m.digest[i];
  if(diff||expected->records!=m.records||expected->bytes!=m.bytes||expected->format!=m.format)return PO64_DENIED;}
 s.payload_end=SC133_HEADER+m.bytes;
 for(unsigned i=0;i<32;i++)s.key[i]=key[i];
 for(unsigned i=0;i<64;i++)s.digest[i]=m.digest[i];
 crypto_sha512_init(&s.sha);
 return stage?po133_create_file_staged(fs,snap,dest,stage,copy_bound,&s,out):po64_create_file(fs,snap,dest,size,copy_bound,&s,out);
}
enum po64_status sc133_publish(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t size,const uint8_t key[32],bool (*cancel)(void *),void *authority,struct po64_row *out){
 return publish(fs,snap,dest,read,ctx,size,key,0,cancel,authority,out,0,0);
}
enum po64_status sc133_publish_exact(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t size,const uint8_t key[32],const struct sc133_manifest *expected,
 bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!expected)return PO64_INVALID;
 return publish(fs,snap,dest,read,ctx,size,key,expected,cancel,authority,out,0,0);
}

enum po64_status sc133_publish_staged_exact(struct po64_service *fs,struct po64_snapshot snap,
 const struct sd64_key *dest,const struct po133_transient_stage *stage,sc133_read read,void *ctx,const uint8_t key[32],
 const struct sc133_manifest *expected,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!stage||!expected)return PO64_INVALID;
 return publish(fs,snap,dest,read,ctx,stage->bytes,key,expected,cancel,authority,out,stage,0);
}

enum po64_status sc133_publish_state_staged_exact(struct po64_service *fs,struct po64_snapshot snap,
 const struct sd64_key *dest,const struct po133_transient_stage *stage,sc133_read read,void *ctx,const uint8_t key[32],
 const struct sc133_state_manifest *expected,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!stage||!expected||expected->manifest.format!=3)return PO64_INVALID;
 return publish(fs,snap,dest,read,ctx,stage->bytes,key,&expected->manifest,cancel,authority,out,stage,expected);
}

enum po64_status sc133_publish_workspace_staged_exact(struct po64_service *fs,struct po64_snapshot snap,
 const struct sd64_key *dest,const struct po133_transient_stage *stage,sc133_read read,void *ctx,const uint8_t key[32],
 const struct sc133_workspace_manifest *expected,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!fs||!dest||!stage||!read||!key||!expected||!out||!sd64_key_valid(dest)||po134_stage_name(dest)||
    stage->bytes<SC133_HEADER+SC133_PUBLIC_KEY)return PO64_INVALID;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct publish s={.read=read,.ctx=ctx,.cancel=cancel,.authority=authority,.size=stage->bytes};
 if(!read(ctx,0,s.header,sizeof s.header))return cancel&&cancel(authority)?PO64_CANCELLED:PO64_IO;
 struct sc133_workspace_manifest m;
 enum sc133_status rc=sc133_workspace_verify(read_bound,&s,s.size,key,&m);
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 if(rc!=SC133_OK)return rc==SC133_IO?PO64_IO:rc==SC133_AUTH?PO64_DENIED:PO64_INVALID;
 unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=expected->digest[i]^m.digest[i];
 if(diff||expected->manifest_bytes!=m.manifest_bytes||expected->body_bytes!=m.body_bytes)return PO64_DENIED;
 s.payload_end=SC133_HEADER+m.body_bytes;
 for(unsigned i=0;i<32;i++)s.key[i]=key[i];
 for(unsigned i=0;i<64;i++)s.digest[i]=m.digest[i];
 crypto_sha512_init(&s.sha);
 return po133_create_file_staged(fs,snap,dest,stage,copy_bound,&s,out);
}
