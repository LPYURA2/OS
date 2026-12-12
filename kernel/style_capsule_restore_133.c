#include <styleos/style_capsule_restore_133.h>
#include <styleos/native_tea_local_133.h>
#include <styleos/native_tea_catalog_133.h>
#include "monocypher-ed25519.h"

struct restore {
 struct po64_service *fs;sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;
 uint64_t at,total,file_at,file_bytes;crypto_sha512_ctx sha;enum po64_status fault;
};
static bool cancelled(struct restore *r){return r->cancel&&r->cancel(r->authority);}
static bool take(struct restore *r,uint8_t *p,size_t n){
 if(cancelled(r)){r->fault=PO64_CANCELLED;return false;}
 if(n>r->total-r->at){r->fault=PO64_INVALID;return false;}
 if(!r->read(r->ctx,r->at,p,n)){r->fault=PO64_IO;return false;}
 crypto_sha512_update(&r->sha,p,n);r->at+=n;return true;
}
static uint64_t le(const uint8_t *p,unsigned n){uint64_t v=0;while(n)v=(v<<8)|p[--n];return v;}
static bool stream(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct restore *r=ctx;
 if(at!=r->file_at||at>r->file_bytes||n>r->file_bytes-at){r->fault=PO64_INVALID;return false;}
 for(size_t i=0;i<n;){size_t k=n-i>1024?1024:n-i;if(!take(r,p+i,k))return false;i+=k;}
 r->file_at+=n;return true;
}
struct memory {const uint8_t *p;size_t n;};
static bool memory_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct memory *m=ctx;if(at>m->n||n>m->n-at)return false;
 for(size_t i=0;i<n;i++)p[i]=m->p[at+i];
 return true;
}
static void wipe(uint8_t *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
static struct sd64_key key(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];k.length++;}return k;
}
static enum po64_status lookup(struct restore *r,const struct sd64_key *k,struct po64_row *row){
 struct po64_snapshot s;enum po64_status rc=po64_snapshot(r->fs,&s);return rc==PO64_OK?po159_lookup(r->fs,s,k,row):rc;
}
static enum po64_status mkdir_new(struct restore *r,const struct sd64_key *k,struct po64_row *row){
 struct po64_snapshot s;enum po64_status rc=po64_snapshot(r->fs,&s);if(rc!=PO64_OK)return rc;
 if(cancelled(r))return PO64_CANCELLED;
 rc=po64_mkdir(r->fs,s,k,0);return rc==PO64_OK?lookup(r,k,row):rc;
}
/* Every intermediate component must be an explicitly restored directory.
 * Names are checked by the real UTF-8 StyleFS validator; no stage aliases. */
static enum po64_status read_path(struct restore *r,uint64_t n,uint64_t parent,bool single,struct sd64_key *out){
 struct sd64_key k={.parent=parent};if(!n||n>r->total-r->at)return PO64_INVALID;
 while(n--){uint8_t c;if(!take(r,&c,1))return r->fault;
  if(c=='/'){
   if(single||!n||!sd64_key_valid(&k)||po134_stage_name(&k))return PO64_INVALID;
   struct po64_row dir;enum po64_status rc=lookup(r,&k,&dir);
   if(rc!=PO64_OK)return rc==PO64_END?PO64_INVALID:rc;
   if(dir.entry.kind!=SD64_DIRECTORY)return PO64_INVALID;
   k=(struct sd64_key){.parent=dir.entry.target};
  }else{if(c==':'||k.length==SD64_NAME)return PO64_INVALID;k.name[k.length++]=c;}
 }
 if(!sd64_key_valid(&k)||po134_stage_name(&k))return PO64_INVALID;
 *out=k;return PO64_OK;
}
static enum po64_status stage_record(struct restore *r,const struct sd64_key *k,unsigned kind,unsigned flags,uint64_t bytes,
 const struct ntr104_registry *registry,const struct ac132_identity *actor,uint64_t bundle,uint8_t *scratch,size_t cap){
 struct po64_snapshot s;struct po64_row row;enum po64_status rc=po64_snapshot(r->fs,&s);if(rc!=PO64_OK)return rc;
 if(flags)return mkdir_new(r,k,&row);
 if(kind<=SC133_DEPENDENCY){
  if(!styleos_package_size_valid(bytes))return PO64_DENIED;
  if(bytes>cap)return registry?PO64_DENIED:PO64_FULL;
  size_t n=(size_t)bytes;
  for(size_t i=0;i<n;){size_t k2=n-i>1024?1024:n-i;if(!take(r,scratch+i,k2)){wipe(scratch,n);return r->fault;}i+=k2;}
  unsigned slot=0;
  struct nta133_review review;
  if(registry?ntr104_match(registry,scratch,n,&slot)!=NTR104_OK:nta133_review_package(scratch,n,&review)!=NTA133_OK){wipe(scratch,n);return PO64_DENIED;}
  struct memory m={scratch,n};struct sd64_key dest=*k;
  if(actor){
   rc=nac133_package_absent(r->fs,actor,review.package_sha);
   if(rc!=PO64_OK){wipe(scratch,n);return rc;}
   dest=nac133_package_key(k->parent,review.package_sha);
  }
  rc=cancelled(r)?PO64_CANCELLED:po64_create_file(r->fs,s,&dest,bytes,memory_read,&m,&row);
  wipe(scratch,n);
  if(rc==PO64_OK&&actor&&kind==SC133_APP){
   struct sd64_key primary=key(bundle,"primary");struct memory digest={review.package_sha,32};
   rc=po64_snapshot(r->fs,&s);if(rc==PO64_OK)rc=po64_create_file(r->fs,s,&primary,32,memory_read,&digest,&row);
  }
  return rc;
 }
 r->file_at=0;r->file_bytes=bytes;r->fault=PO64_OK;
 rc=po64_create_file(r->fs,s,k,bytes,bytes?stream:0,r,&row);
 if(rc==PO64_UNCERTAIN||rc==PO64_CORRUPT)return rc;
 if(r->fault!=PO64_OK)return r->fault;
 return rc==PO64_OK&&r->file_at!=bytes?PO64_IO:rc;
}
/* Only discard the exact known hidden directory, never the final name.
 * On uncertain media do not make further mutations: recovery owns it. */
static enum po64_status abort_stage(struct restore *r,const struct sd64_key *k,uint64_t id,enum po64_status reason){
 if(reason==PO64_UNCERTAIN||reason==PO64_CORRUPT||!r->fs->active)return PO64_UNCERTAIN;
 struct po64_row row;struct po64_snapshot s;enum po64_status rc=po64_snapshot(r->fs,&s);
 if(rc!=PO64_OK)return PO64_UNCERTAIN;
 row=(struct po64_row){.entry={*k,id,SD64_DIRECTORY}};
 rc=po162_remove_tree(r->fs,s,&row);return rc==PO64_OK?reason:PO64_UNCERTAIN;
}
static bool apart(const void *p,size_t n,const void *q,size_t m){
 return p&&q&&n&&m&&n<=UINTPTR_MAX-(uintptr_t)p&&m<=UINTPTR_MAX-(uintptr_t)q&&
 ((uintptr_t)p+n<=(uintptr_t)q||(uintptr_t)q+m<=(uintptr_t)p);
}
static enum po64_status restore_tree(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],const struct ntr104_registry *registry,const struct sc133_manifest *expected,const struct ac132_identity *actor,
 uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!fs||!fs->active||!fs->block||!fs->work||!dest||!read||!pk||(!registry&&!expected)||!scratch||!cap||!out||!sd64_key_valid(dest)||po134_stage_name(dest)||
    (registry&&!ntr104_external(registry,scratch,cap))||(expected&&!apart(scratch,cap,expected,sizeof *expected))||!apart(scratch,cap,out,sizeof *out)||!apart(scratch,cap,dest,sizeof *dest)||
    !apart(scratch,cap,pk,32)||!apart(scratch,cap,fs,sizeof *fs)||!bs_external(fs->block,scratch,cap)||
    !apart(scratch,cap,fs->work,sizeof *fs->work)||!apart(scratch,cap,fs->nodes,fs->node_cap*sizeof *fs->nodes)||
    !apart(scratch,cap,fs->runs,fs->run_cap*sizeof *fs->runs)||
    (fs->previous&&!apart(scratch,cap,fs->previous,fs->run_cap*sizeof *fs->previous))||!po64_handle_separate(fs,scratch,cap))return PO64_INVALID;
 if(!consent||(actor?fs->namespace_root||fs->namespace_account||fs->namespace_session:!fs->namespace_root))return PO64_DENIED;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 struct restore r={.fs=fs,.read=read,.ctx=ctx,.cancel=cancel,.authority=authority,.at=SC133_HEADER,.total=total};
 if(cancelled(&r))return PO64_CANCELLED;
 struct sc133_manifest m={0};enum sc133_status verified=sc133_verify(read,ctx,total,pk,&m);
 if(cancelled(&r))return PO64_CANCELLED;
 if(verified!=SC133_OK)return verified==SC133_AUTH?PO64_DENIED:verified==SC133_IO?PO64_IO:PO64_INVALID;
 if(expected){
  unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=m.digest[i]^expected->digest[i];
  if(diff||m.records!=expected->records||m.bytes!=expected->bytes||m.format!=expected->format)return PO64_DENIED;
 }
 total=SC133_HEADER+m.bytes;r.total=total;
 struct po64_row row;enum po64_status rc=po159_lookup(fs,snap,dest,&row);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 if(!fs->pair.id_floor||fs->pair.id_floor==UINT64_MAX)return PO64_FULL;
 uint64_t id=fs->pair.id_floor+1;struct sd64_key stage=key(dest->parent,".style-copy-");stage.length=28;
 static const uint8_t hex[]="0123456789abcdef";
 for(unsigned i=0;i<16;i++)stage.name[12+i]=hex[(id>>(60-4*i))&15u];
 rc=po64_mkdir(fs,snap,&stage,0);
 if(rc!=PO64_OK)return rc; /* no deletion of a pre-existing colliding name */
 const char *names[]={"app","dependencies","settings","data"};uint64_t roots[4];
 for(unsigned i=0;i<4;i++){
  if(actor&&i==1){roots[i]=roots[0];continue;}
  struct sd64_key k=key(id,actor&&i==0?"packages":names[i]);rc=mkdir_new(&r,&k,&row);if(rc!=PO64_OK)goto fail;roots[i]=row.entry.target;
 }
 crypto_sha512_init(&r.sha);unsigned prev=0;
 for(uint64_t i=0;i<m.records;i++){
  uint8_t h[SC133_RECORD];if(!take(&r,h,sizeof h)){rc=r.fault;goto fail;}
  unsigned kind=(unsigned)le(h,4),flags=(unsigned)le(h+4,4);uint64_t n=le(h+8,8),bytes=le(h+16,8);
  if(kind<SC133_APP||kind>SC133_DATA||kind<prev||(i==0?kind!=SC133_APP:kind==SC133_APP)||
     (kind<=SC133_DEPENDENCY?flags||!bytes:flags>SC133_DIRECTORY||(flags&&bytes))){rc=PO64_INVALID;goto fail;}
  prev=kind;struct sd64_key k;
  rc=read_path(&r,n,roots[kind-1],kind<=SC133_DEPENDENCY,&k);if(rc!=PO64_OK)goto fail;
  if(bytes>total-r.at){rc=PO64_INVALID;goto fail;}
  rc=stage_record(&r,&k,kind,flags,bytes,registry,actor,id,scratch,cap);if(rc!=PO64_OK)goto fail;
 }
 if(r.at!=total){rc=PO64_INVALID;goto fail;}
 uint8_t digest[64];crypto_sha512_final(&r.sha,digest);unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=digest[i]^m.digest[i];
 if(diff){rc=PO64_DENIED;goto fail;}
 if(cancelled(&r)){rc=PO64_CANCELLED;goto fail;}
 rc=po64_snapshot(fs,&snap);if(rc!=PO64_OK)goto fail;
 row=(struct po64_row){.entry={stage,id,SD64_DIRECTORY}};
 rc=po64_change_directory(fs,snap,&row,dest);if(rc!=PO64_OK)goto fail;
 row.entry.key=*dest;*out=row;return PO64_OK;
fail:
 return abort_stage(&r,&stage,id,rc);
}
/* The legacy pin path remains available to its trusted callers. */
enum po64_status sc133_restore_tree(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],const struct ntr104_registry *registry,
 uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!registry)return PO64_INVALID;
 return restore_tree(fs,snap,dest,read,ctx,total,pk,registry,0,0,scratch,cap,consent,cancel,authority,out);
}
enum po64_status sc133_restore_reviewed_tree(struct po64_service *fs,struct po64_snapshot snap,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],const struct sc133_manifest *expected,
 uint8_t *scratch,size_t cap,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!expected)return PO64_INVALID;
 return restore_tree(fs,snap,dest,read,ctx,total,pk,0,expected,0,scratch,cap,true,cancel,authority,out);
}

enum po64_status sc133_publish_capsule(struct po64_service *fs,const struct ac132_identity *actor,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],const struct sc133_manifest *expected,
 uint8_t *scratch,size_t cap,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!actor||!expected||!read||!pk||!scratch||!cap||!out)return PO64_INVALID;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct sd64_key dest;enum po64_status rc=nac133_capsule_target(fs,actor,expected->digest,&dest);
 if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 return restore_tree(fs,s,&dest,read,ctx,total,pk,0,expected,actor,scratch,cap,true,cancel,authority,out);
}

/* Compare existing state without writing or re-entering the filesystem
 * from a source callback. Extra live entries are preserved. */
struct state_compare {crypto_sha512_ctx sha;uint64_t seen,total;struct restore *r;};
static bool state_compare_chunk(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct state_compare *c=ctx;if(cancelled(c->r)||at!=c->seen||at>c->total||n>c->total-at)return false;
 crypto_sha512_update(&c->sha,p,n);c->seen+=n;return true;
}
static enum po64_status state_match_record(struct restore *r,const struct sd64_key *k,unsigned flags,uint64_t bytes){
 struct po64_row row;enum po64_status rc=lookup(r,k,&row);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_DENIED:rc;
 if(flags)return row.entry.kind==SD64_DIRECTORY?PO64_OK:PO64_DENIED;
 if(row.entry.kind!=SD64_FILE||row.bytes!=bytes)return PO64_DENIED;
 struct po64_snapshot s;rc=po64_snapshot(r->fs,&s);if(rc!=PO64_OK)return rc;
 struct state_compare c={.total=bytes,.r=r};crypto_sha512_init(&c.sha);
 rc=po132_read_record(r->fs,s,&row,state_compare_chunk,&c);
 if(rc!=PO64_OK||c.seen!=bytes){wipe((uint8_t *)&c.sha,sizeof c.sha);return rc!=PO64_OK?rc:PO64_IO;}
 uint8_t live[64],incoming[64],buf[1024];crypto_sha512_final(&c.sha,live);crypto_sha512_init(&c.sha);
 for(uint64_t left=bytes;left;){size_t n=left>sizeof buf?sizeof buf:(size_t)left;
  if(!take(r,buf,n)){wipe(buf,sizeof buf);wipe(live,sizeof live);wipe((uint8_t *)&c.sha,sizeof c.sha);return r->fault;}
  crypto_sha512_update(&c.sha,buf,n);left-=n;
 }
 crypto_sha512_final(&c.sha,incoming);unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=live[i]^incoming[i];
 wipe(buf,sizeof buf);wipe(live,sizeof live);wipe(incoming,sizeof incoming);
 return diff?PO64_DENIED:PO64_OK;
}
/* Compare two already stored files under the same exclusive mount. */
static enum po64_status stored_equal(struct restore *r,struct po64_snapshot s,const struct po64_row *a,const struct po64_row *b){
 if(a->bytes!=b->bytes)return PO64_DENIED;
 uint8_t hashes[2][64];const struct po64_row *rows[2]={a,b};
 for(unsigned i=0;i<2;i++){
  struct state_compare c={.total=rows[i]->bytes,.r=r};crypto_sha512_init(&c.sha);
  enum po64_status rc=po132_read_record(r->fs,s,rows[i],state_compare_chunk,&c);
  if(rc!=PO64_OK||c.seen!=c.total){wipe((uint8_t *)&c.sha,sizeof c.sha);wipe((uint8_t *)hashes,sizeof hashes);return cancelled(r)?PO64_CANCELLED:rc==PO64_OK?PO64_IO:rc;}
  crypto_sha512_final(&c.sha,hashes[i]);
 }
 unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=hashes[0][i]^hashes[1][i];wipe((uint8_t *)hashes,sizeof hashes);
 return diff?PO64_DENIED:PO64_OK;
}
/* Incoming records already form a private, authenticated tree. Fill in
 * unselected old entries; compare collisions for MERGE. Iterative walk
 * ascends through the validated directory graph, not recursive stacks.
 * Only stage is ever edited. Reject diagnostic hidden subtrees. */
static enum po64_status fill_state(struct restore *r,uint64_t old_root,uint64_t new_root,enum sc133_state_policy policy){
 uint64_t from=old_root,to=new_root,ordinal=0;
 for(;;){
  if(cancelled(r))return PO64_CANCELLED;
  struct po64_snapshot s;enum po64_status rc=po64_snapshot(r->fs,&s);if(rc!=PO64_OK)return rc;
  struct po64_row old,new;rc=po64_child_at(r->fs,s,from,ordinal,&old);
  if(rc==PO64_END){
   if(from==old_root)return to==new_root?PO64_OK:PO64_CORRUPT;
   uint64_t parent,other;rc=po132_directory_parent(r->fs,s,from,&parent);if(rc!=PO64_OK)return rc;
   rc=po132_directory_parent(r->fs,s,to,&other);if(rc!=PO64_OK)return rc;
   for(ordinal=0;;ordinal++){
    rc=po64_child_at(r->fs,s,parent,ordinal,&old);if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
    if(old.entry.target==from){
     struct sd64_key k=old.entry.key;k.parent=other;rc=po159_lookup(r->fs,s,&k,&new);
     if(rc!=PO64_OK)return rc;
     if(old.entry.kind!=SD64_DIRECTORY||new.entry.kind!=SD64_DIRECTORY||new.entry.target!=to)return PO64_CORRUPT;
     break;
    }
    if(ordinal==UINT64_MAX)return PO64_FULL;
   }
   from=parent;to=other;
  }else{
   if(rc!=PO64_OK)return rc;
   if(po134_stage_name(&old.entry.key))return PO64_DENIED;
   struct sd64_key dest=old.entry.key;dest.parent=to;
   rc=po159_lookup(r->fs,s,&dest,&new);
   if(rc==PO64_END){
    if(old.entry.kind==SD64_DIRECTORY)rc=mkdir_new(r,&dest,&new);
    else if(old.entry.kind==SD64_FILE)rc=po64_copy_file(r->fs,s,&old,&dest,0);
    else return PO64_CORRUPT;
    if(rc!=PO64_OK)return rc;
   }else{
    if(rc!=PO64_OK)return rc;
    if(old.entry.kind!=new.entry.kind)return PO64_DENIED;
    if(old.entry.kind==SD64_FILE&&policy==SC133_STATE_MERGE){rc=stored_equal(r,s,&old,&new);if(rc!=PO64_OK)return rc;}
   }
   if(old.entry.kind==SD64_DIRECTORY){from=old.entry.target;to=new.entry.target;ordinal=0;continue;}
   if(old.entry.kind!=SD64_FILE)return PO64_CORRUPT;
  }
  if(ordinal==UINT64_MAX)return PO64_FULL;
  ++ordinal;
 }
}
/* Pull-based StyleFS provider: create exact files in a private hidden tree
 * with the same bounded streaming primitive as full Capsule restoration.
 * Hash the actual staged stream again before a single durable rename. */
enum po64_status sc133_publish_state_policy(struct po64_service *fs,struct po64_snapshot snap,
 const struct ac132_identity *actor,const struct sc133_state_target *target,sc133_read read,void *ctx,uint64_t total,
 const uint8_t pk[32],const struct sc133_state_manifest *expected,enum sc133_state_policy policy,bool consent,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!consent)return PO64_DENIED;
 if(policy!=SC133_STATE_EXACT&&policy!=SC133_STATE_MERGE&&policy!=SC133_STATE_REPLACE_SELECTED)return PO64_INVALID;
 if(!fs||!actor||!target||!read||!pk||!expected||!out||target->kind!=SC133_STATE_CATALOG||target->schema!=1)return PO64_INVALID;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct sc133_state_manifest m;enum sc133_status verified=sc133_state_verify_for(read,ctx,total,pk,target,&m);
 if(verified!=SC133_OK)return verified==SC133_AUTH?PO64_DENIED:verified==SC133_IO?PO64_IO:PO64_INVALID;
 unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=m.manifest.digest[i]^expected->manifest.digest[i];
 for(unsigned i=0;i<32;i++)diff|=m.target.identity[i]^expected->target.identity[i];
 if(diff||m.manifest.records!=expected->manifest.records||m.manifest.bytes!=expected->manifest.bytes||
    m.manifest.format!=expected->manifest.format||m.target.kind!=expected->target.kind||m.target.schema!=expected->target.schema||
    m.settings!=expected->settings||m.data!=expected->data||m.paths!=expected->paths)return PO64_DENIED;
 struct sd64_key dest;enum po64_status rc=nac133_state_destination(fs,actor,target->identity,true,&dest);if(rc!=PO64_OK)return rc;
 rc=po64_snapshot(fs,&snap);if(rc!=PO64_OK)return rc;
 struct po64_row row={0};rc=po159_lookup(fs,snap,&dest,&row);
 bool exists=rc==PO64_OK;if(!exists&&rc!=PO64_END)return rc;
 if(exists&&row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 const struct po64_row live=row;
 bool repeat=exists&&policy==SC133_STATE_EXACT;
 bool update=exists&&!repeat;
 uint64_t id=repeat?row.entry.target:0;struct sd64_key stage={0};
 if(!repeat){
  if(!fs->pair.id_floor||fs->pair.id_floor==UINT64_MAX)return PO64_FULL;
  id=fs->pair.id_floor+1;stage=key(update?live.entry.target:dest.parent,".style-copy-");stage.length=28;
  static const uint8_t hex[]="0123456789abcdef";
  for(unsigned i=0;i<16;i++)stage.name[12+i]=hex[(id>>(60-4*i))&15u];
 }
 struct restore r={.fs=fs,.read=read,.ctx=ctx,.cancel=cancel,.authority=authority,.at=SC133_HEADER,.total=total-SC133_PUBLIC_KEY};
 if(cancelled(&r))return PO64_CANCELLED;
 if(!repeat){rc=po64_mkdir(fs,snap,&stage,0);if(rc!=PO64_OK)return rc;}
 uint64_t roots[2];for(unsigned i=0;i<2;i++){
  struct sd64_key k=key(id,i?"data":"settings");rc=repeat?lookup(&r,&k,&row):mkdir_new(&r,&k,&row);
  if(rc!=PO64_OK)goto fail;
  if(row.entry.kind!=SD64_DIRECTORY){rc=PO64_CORRUPT;goto fail;}roots[i]=row.entry.target;
 }
 crypto_sha512_init(&r.sha);uint8_t h[SC133_RECORD],binding[46];
 if(!take(&r,h,sizeof h)||!take(&r,binding,sizeof binding)){rc=r.fault;goto fail;}
 if(le(h,4)!=SC133_STATE_TARGET||le(h+4,4)||le(h+8,8)!=6||le(h+16,8)!=40||le(binding+6,4)!=target->kind||le(binding+10,4)!=target->schema){rc=PO64_DENIED;goto fail;}
 diff=0;for(unsigned i=0;i<6;i++)diff|=binding[i]^(uint8_t)"target"[i];for(unsigned i=0;i<32;i++)diff|=binding[14+i]^target->identity[i];
 if(diff){rc=PO64_DENIED;goto fail;}
 unsigned previous=0;
 for(uint64_t i=1;i<m.manifest.records;i++){
  if(!take(&r,h,sizeof h)){rc=r.fault;goto fail;}
  unsigned kind=(unsigned)le(h,4),flags=(unsigned)le(h+4,4);uint64_t n=le(h+8,8),bytes=le(h+16,8);
  if(kind<SC133_SETTINGS||kind>SC133_DATA||kind<previous||flags>SC133_DIRECTORY||(flags&&bytes)){rc=PO64_INVALID;goto fail;}
  previous=kind;struct sd64_key k;rc=read_path(&r,n,roots[kind-SC133_SETTINGS],false,&k);if(rc!=PO64_OK)goto fail;
  if(bytes>r.total-r.at){rc=PO64_INVALID;goto fail;}
  rc=repeat?state_match_record(&r,&k,flags,bytes):stage_record(&r,&k,kind,flags,bytes,0,0,id,0,0);if(rc!=PO64_OK)goto fail;
 }
 if(r.at!=r.total){rc=PO64_INVALID;goto fail;}
 uint8_t digest[64];crypto_sha512_final(&r.sha,digest);diff=0;for(unsigned i=0;i<64;i++)diff|=digest[i]^m.manifest.digest[i];
 if(diff){rc=PO64_DENIED;goto fail;}
 if(cancelled(&r)){rc=PO64_CANCELLED;goto fail;}
 if(update){
  for(unsigned i=0;i<2;i++){
   struct sd64_key k=key(live.entry.target,i?"data":"settings");
   rc=lookup(&r,&k,&row);if(rc!=PO64_OK)goto fail;
   if(row.entry.kind!=SD64_DIRECTORY){rc=PO64_CORRUPT;goto fail;}
   rc=fill_state(&r,row.entry.target,roots[i],policy);if(rc!=PO64_OK)goto fail;
  }
  if(cancelled(&r)){rc=PO64_CANCELLED;goto fail;}
 }
 struct sd64_key again;rc=nac133_state_destination(fs,actor,target->identity,false,&again);if(rc!=PO64_OK)goto fail;
 if(again.parent!=dest.parent||again.length!=dest.length){rc=PO64_STALE;goto fail;}
 for(unsigned i=0;i<dest.length;i++)if(again.name[i]!=dest.name[i]){rc=PO64_STALE;goto fail;}
 if(repeat){
  if(!po64_snapshot_available(fs,snap))return PO64_STALE;
  rc=po159_lookup(fs,snap,&dest,&row);if(rc!=PO64_OK)return rc;
  if(row.entry.kind!=SD64_DIRECTORY||row.entry.target!=id)return PO64_STALE;
  *out=row;return PO64_OK;
 }
 rc=po64_snapshot(fs,&snap);if(rc!=PO64_OK)goto fail;
 row=(struct po64_row){.entry={stage,id,SD64_DIRECTORY}};
 if(update){
  rc=po133_swap_state(fs,snap,&live,&row);if(rc!=PO64_OK)goto fail;
  /* Publication succeeded. The private stage now owns OLD trees. Cleanup
   * failure is uncertain to the caller; never retry the import blindly. */
  rc=abort_stage(&r,&stage,id,PO64_OK);if(rc!=PO64_OK)return rc;
  *out=live;return PO64_OK;
 }
 rc=po64_change_directory(fs,snap,&row,&dest);if(rc!=PO64_OK)goto fail;
 row.entry.key=dest;*out=row;return PO64_OK;
fail:
 return repeat?rc:abort_stage(&r,&stage,id,rc);
}
enum po64_status sc133_publish_state_flat(struct po64_service *fs,struct po64_snapshot snap,
 const struct ac132_identity *actor,const struct sc133_state_target *target,sc133_read read,void *ctx,uint64_t total,
 const uint8_t pk[32],const struct sc133_state_manifest *expected,bool consent,bool (*cancel)(void *),void *authority,struct po64_row *out){
 return sc133_publish_state_policy(fs,snap,actor,target,read,ctx,total,pk,expected,SC133_STATE_EXACT,consent,cancel,authority,out);
}
