#include <styleos/native_tea_catalog_133.h>
static const char hex[]="0123456789abcdef";
static void wipe(uint8_t *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
static bool equal(const uint8_t *a,const uint8_t *b,size_t n){unsigned diff=0;while(n--)diff|=*a++^*b++;return !diff;}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];k.length++;}return k;}
struct identity_check {const struct ac132_identity *actor;bool found;};
static bool actor_visit(void *ctx,const struct ac132_summary *a){
 struct identity_check *c=ctx;
 if(a->ready&&a->identity.account_id==c->actor->account_id&&a->identity.profile_id==c->actor->profile_id&&a->identity.role==c->actor->role)c->found=true;
 return true;
}
static enum po64_status actor_check(struct po64_service *fs,const struct ac132_identity *a){
 if(!fs||!a||!a->account_id||!a->profile_id)return PO64_INVALID;
 if(!fs->active)return PO64_STALE;
 if(fs->namespace_root||fs->namespace_account||fs->namespace_session)return PO64_DENIED;
 struct po64_snapshot s;enum po64_status rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 struct identity_check c={a,false};rc=ac132_scan(fs,s,actor_visit,&c);
 return rc==PO64_OK&&!c.found?PO64_DENIED:rc;
}
static enum po64_status directory(struct po64_service *fs,struct sd64_key *k,bool create,uint64_t *id){
 struct po64_snapshot s;struct po64_row row;enum po64_status rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=po159_lookup(fs,s,k,&row);
 if(rc==PO64_END&&create){rc=po64_mkdir(fs,s,k,0);if(rc!=PO64_OK)return rc;rc=po64_snapshot(fs,&s);if(rc==PO64_OK)rc=po159_lookup(fs,s,k,&row);}
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
static enum po64_status location(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],bool create,struct sd64_key *out){
 uint64_t system,apps,account;struct sd64_key k=key(1,"System");
 enum po64_status rc=directory(fs,&k,false,&system);if(rc!=PO64_OK)return rc;
 k=key(system,"InstalledApps.v1");rc=directory(fs,&k,create,&apps);if(rc!=PO64_OK)return rc;
 k=(struct sd64_key){.parent=apps,.length=33};k.name[16]='-';
 for(unsigned i=0;i<16;i++){k.name[i]=hex[(a->account_id>>(60-4*i))&15u];k.name[17+i]=hex[(a->profile_id>>(60-4*i))&15u];}
 rc=directory(fs,&k,create,&account);if(rc!=PO64_OK)return rc;
 *out=nac133_package_key(account,sha);return PO64_OK;
}
struct sd64_key nac133_package_key(uint64_t parent,const uint8_t sha[32]){
 struct sd64_key k={.parent=parent,.length=68};
 for(unsigned i=0;i<32;i++){k.name[i*2]=hex[sha[i]>>4];k.name[i*2+1]=hex[sha[i]&15u];}
 k.name[64]='.';k.name[65]='t';k.name[66]='e';k.name[67]='a';return k;
}
static int nibble(uint8_t c){for(unsigned i=0;i<16;i++)if(c==(uint8_t)hex[i])return (int)i;return -1;}
static bool package_row(const struct po64_row *r,uint8_t digest[32]){
 const struct sd64_key *k=&r->entry.key;
 if(r->entry.kind!=SD64_FILE||!styleos_package_size_valid(r->bytes)||k->length!=68||k->name[64]!='.'||k->name[65]!='t'||k->name[66]!='e'||k->name[67]!='a')return false;
 for(unsigned i=0;i<32;i++){int hi=nibble(k->name[2*i]),lo=nibble(k->name[2*i+1]);if(hi<0||lo<0)return false;digest[i]=(uint8_t)(hi*16+lo);}
 return true;
}
static bool capsule_dir(const struct po64_row *r){
 const struct sd64_key *k=&r->entry.key;
 const char prefix[]="capsule-";
 if(r->entry.kind!=SD64_DIRECTORY||k->length!=136)return false;
 for(unsigned i=0;i<8;i++)if(k->name[i]!=(uint8_t)prefix[i])return false;
 for(unsigned i=8;i<136;i++)if(nibble(k->name[i])<0)return false;
 return true;
}
static enum po64_status packages(struct po64_service *fs,struct po64_snapshot s,const struct po64_row *bundle,uint64_t *parent){
 if(!capsule_dir(bundle))return PO64_CORRUPT;
 struct sd64_key k=key(bundle->entry.target,"packages");struct po64_row r;
 enum po64_status rc=po159_lookup(fs,s,&k,&r);
 if(rc==PO64_END||(rc==PO64_OK&&r.entry.kind!=SD64_DIRECTORY))return PO64_CORRUPT;
 if(rc==PO64_OK)*parent=r.entry.target;
 return rc;
}
/* Flat entries retain their original ordering and lookup cost. The single
 * protected bundle directory sorts after every canonical lowercase digest. */
static enum po64_status bundle_root(struct po64_service *fs,struct po64_snapshot s,uint64_t account,uint64_t *root){
 struct sd64_key k=key(account,"~Capsules.v1");struct po64_row r;
 enum po64_status rc=po159_lookup(fs,s,&k,&r);
 if(rc==PO64_OK){if(r.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;*root=r.entry.target;}
 return rc;
}
static enum po64_status find_package(struct po64_service *fs,struct po64_snapshot s,const struct sd64_key *direct,struct po64_row *out){
 enum po64_status rc=po159_lookup(fs,s,direct,out);
 if(rc!=PO64_END)return rc;
 uint64_t root;rc=bundle_root(fs,s,direct->parent,&root);if(rc!=PO64_OK)return rc;
 for(uint64_t i=0;;i++){
  struct po64_row r;rc=po134_visible_child(fs,s,root,i,&r);if(rc!=PO64_OK)return rc;
  uint64_t parent;rc=packages(fs,s,&r,&parent);if(rc!=PO64_OK)return rc;
  struct sd64_key k=*direct;k.parent=parent;
  rc=po159_lookup(fs,s,&k,out);if(rc!=PO64_END)return rc;
  if(i==UINT64_MAX)return PO64_FULL;
 }
}
enum po64_status nac133_package_absent(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32]){
 if(!sha)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 struct sd64_key k;rc=location(fs,a,sha,false,&k);if(rc==PO64_END)return PO64_OK;if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;struct po64_row row;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=find_package(fs,s,&k,&row);return rc==PO64_END?PO64_OK:rc==PO64_OK?PO64_DENIED:rc;
}
enum po64_status nac133_capsule_target(struct po64_service *fs,const struct ac132_identity *a,const uint8_t digest[64],struct sd64_key *out){
 if(!digest||!out)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;if(!fs->writable)return PO64_DENIED;
 const uint8_t zero[32]={0};struct sd64_key k;
 rc=location(fs,a,zero,true,&k);if(rc!=PO64_OK)return rc;
 uint64_t root;k=key(k.parent,"~Capsules.v1");rc=directory(fs,&k,true,&root);if(rc!=PO64_OK)return rc;
 k=key(root,"capsule-");k.length=136;
 for(unsigned i=0;i<64;i++){k.name[8+2*i]=hex[digest[i]>>4];k.name[9+2*i]=hex[digest[i]&15u];}
 *out=k;return PO64_OK;
}
struct bytes {uint8_t *p;size_t n,seen;};
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct bytes *b=ctx;if(at!=b->seen||at>b->n||n>b->n-at)return false;for(size_t i=0;i<n;i++)b->p[at+i]=p[i];b->seen+=n;return true;}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){struct bytes *b=ctx;if(at>b->n||n>b->n-at)return false;for(size_t i=0;i<n;i++)p[i]=b->p[at+i];return true;}
static enum po64_status read_package(struct po64_service *fs,struct po64_snapshot s,const struct po64_row *row,const uint8_t sha[32],uint8_t *scratch,size_t cap,struct nta133_review *review){
 if(row->entry.kind!=SD64_FILE||!styleos_package_size_valid(row->bytes)||row->bytes>cap)return PO64_INVALID;
 struct bytes b={scratch,(size_t)row->bytes,0};enum po64_status rc=po132_read_record(fs,s,row,sink,&b);
 if(rc!=PO64_OK)return rc;
 if(b.seen!=b.n)return PO64_IO;
 if(nta133_review_package(scratch,b.n,review)!=NTA133_OK||!equal(sha,review->package_sha,32))return PO64_DENIED;
 return PO64_OK;
}
/* Caller scratch must not overlap any trusted mutable state. This is a
 * supervisor-only API, never a syscall or application-provided pointer. */
enum po64_status nac133_install(struct po64_service *fs,const struct ac132_identity *a,const struct po64_row *row,const uint8_t sha[32],bool unsigned_only,bool consent,uint8_t *scratch,size_t cap){
 if(!row||!sha||!scratch||!styleos_package_size_valid(cap)||row->bytes>cap)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 if(!fs->writable)return PO64_DENIED;
 struct po64_snapshot s;struct po132_route route;
 rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=po132_directory_route(fs,s,a->profile_id,row->entry.key.parent,0,&route);if(rc!=PO64_OK)return rc;
 struct nta133_review review;rc=read_package(fs,s,row,sha,scratch,cap,&review);
 if(rc==PO64_OK&&unsigned_only==review.signed_package)rc=PO64_DENIED;
 if(rc==PO64_OK){
  struct sd64_key dest;rc=location(fs,a,sha,true,&dest);
  if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
  if(rc==PO64_OK){struct po64_row existing;rc=find_package(fs,s,&dest,&existing);if(rc==PO64_END)rc=PO64_OK;else if(rc==PO64_OK)rc=PO64_DENIED;}
  if(rc==PO64_OK){struct bytes b={scratch,(size_t)row->bytes,0};struct po64_row installed;rc=po64_create_file(fs,s,&dest,b.n,source,&b,&installed);}
 }
 wipe(scratch,cap);return rc;
}
enum po64_status nac133_load(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],uint8_t *scratch,size_t cap,struct nta133_review *out,size_t *bytes){
 if(!sha||!scratch||!styleos_package_size_valid(cap)||!out||!bytes)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);struct sd64_key dest;struct po64_snapshot s;struct po64_row row;struct nta133_review review;
 if(rc==PO64_OK)rc=location(fs,a,sha,false,&dest);
 if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK)rc=find_package(fs,s,&dest,&row);
 if(rc==PO64_OK)rc=read_package(fs,s,&row,sha,scratch,cap,&review);
 if(rc==PO64_OK){*out=review;*bytes=(size_t)row.bytes;}else wipe(scratch,cap);
 return rc;
}
enum po64_status nac133_remove(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],bool consent){
 if(!sha)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 enum po64_status rc=actor_check(fs,a);struct sd64_key dest;struct po64_snapshot s;struct po64_row row;
 if(rc==PO64_OK)rc=location(fs,a,sha,false,&dest);
 if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK)rc=find_package(fs,s,&dest,&row);
 if(rc==PO64_OK)rc=po64_change_file(fs,s,&row,0);
 return rc;
}
static enum po64_status entry(const struct po64_row *r,uint8_t sha[32],uint64_t *bytes){
 uint8_t digest[32];if(!package_row(r,digest))return PO64_CORRUPT;
 for(unsigned i=0;i<32;i++)sha[i]=digest[i];
 *bytes=r->bytes;return PO64_OK;
}
enum po64_status nac133_entry_at(struct po64_service *fs,const struct ac132_identity *a,uint64_t ordinal,uint8_t sha[32],uint64_t *bytes){
 if(!sha||!bytes)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 const uint8_t zero[32]={0};struct sd64_key path;rc=location(fs,a,zero,false,&path);if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 struct po64_row r;rc=po64_child_at(fs,s,path.parent,ordinal,&r);
 if(rc==PO64_OK&&r.entry.kind==SD64_FILE)return entry(&r,sha,bytes);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 uint64_t root;rc=bundle_root(fs,s,path.parent,&root);if(rc!=PO64_OK)return rc;
 /* Locate the final directory among flat files without reading their
  * payloads or walking all earlier entries. */
 uint64_t lo=0,hi=ordinal;
 while(lo<hi){uint64_t mid=lo+(hi-lo)/2;rc=po64_child_at(fs,s,path.parent,mid,&r);
  if(rc==PO64_OK&&r.entry.kind==SD64_FILE)lo=mid+1;
  else if(rc==PO64_END||(rc==PO64_OK&&r.entry.kind==SD64_DIRECTORY))hi=mid;
  else return rc==PO64_OK?PO64_CORRUPT:rc;
 }
 rc=po64_child_at(fs,s,path.parent,lo,&r);
 if(rc!=PO64_OK||r.entry.kind!=SD64_DIRECTORY||r.entry.target!=root)return rc==PO64_OK||rc==PO64_END?PO64_CORRUPT:rc;
 ordinal-=lo;
 for(uint64_t i=0;;i++){
  rc=po134_visible_child(fs,s,root,i,&r);if(rc!=PO64_OK)return rc;
  uint64_t parent;rc=packages(fs,s,&r,&parent);if(rc!=PO64_OK)return rc;
  for(uint64_t j=0;;j++){
   rc=po64_child_at(fs,s,parent,j,&r);if(rc==PO64_END)break;if(rc!=PO64_OK)return rc;
   if(!ordinal)return entry(&r,sha,bytes);
   uint8_t digest[32];if(!package_row(&r,digest))return PO64_CORRUPT;
   ordinal--;if(j==UINT64_MAX)return PO64_FULL;
  }
  if(i==UINT64_MAX)return PO64_FULL;
 }
}
