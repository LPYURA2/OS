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
static enum po64_status install_bytes(struct po64_service *fs,const struct ac132_identity *a,
 const uint8_t sha[32],const uint8_t *p,size_t n){
 struct sd64_key dest;enum po64_status rc=location(fs,a,sha,true,&dest);struct po64_snapshot s;
 if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK){struct po64_row existing;rc=find_package(fs,s,&dest,&existing);if(rc==PO64_END)rc=PO64_OK;else if(rc==PO64_OK)rc=PO64_DENIED;}
 if(rc==PO64_OK){struct bytes b={(uint8_t *)p,n,0};struct po64_row installed;rc=po64_create_file(fs,s,&dest,b.n,source,&b,&installed);}
 return rc;
}
enum po64_status nac133_install_reviewed_bytes(struct po64_service *fs,const struct ac132_identity *a,
 const uint8_t sha[32],bool unsigned_only,bool consent,const uint8_t *p,size_t n){
 if(!sha||!p||!styleos_package_size_valid(n))return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 if(!fs->writable)return PO64_DENIED;
 struct nta133_review review;
 if(nta133_review_package(p,n,&review)!=NTA133_OK||!equal(sha,review.package_sha,32)||
    unsigned_only==review.signed_package)return PO64_DENIED;
 return install_bytes(fs,a,sha,p,n);
}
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
 if(rc==PO64_OK)rc=install_bytes(fs,a,sha,scratch,(size_t)row->bytes);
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

/* A state-only import for an existing flat installation owns an independent
 * protected directory, keyed by the lifetime-unique package row and revision.
 * It is never a catalog entry and cannot be inherited by a reinstall. */
enum po64_status nac133_state_flat_destination(struct po64_service *fs,const struct ac132_identity *a,
 const uint8_t sha[32],bool create,struct sd64_key *out){
 if(!sha||!out)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 if(create&&!fs->writable)return PO64_DENIED;
 struct sd64_key direct;rc=location(fs,a,sha,false,&direct);if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;struct po64_row pkg;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=po159_lookup(fs,s,&direct,&pkg);if(rc!=PO64_OK)return rc;
 uint8_t digest[32];if(!package_row(&pkg,digest)||!equal(digest,sha,32)||!pkg.entry.target||!pkg.revision)return PO64_CORRUPT;
 uint64_t system,root,account;struct sd64_key k=key(1,"System");
 rc=directory(fs,&k,false,&system);if(rc!=PO64_OK)return rc;
 k=key(system,"PortableState.v1");rc=directory(fs,&k,create,&root);if(rc!=PO64_OK)return rc;
 k=(struct sd64_key){.parent=root,.length=33};k.name[16]='-';
 for(unsigned i=0;i<16;i++){k.name[i]=hex[(a->account_id>>(60-4*i))&15u];k.name[17+i]=hex[(a->profile_id>>(60-4*i))&15u];}
 rc=directory(fs,&k,create,&account);if(rc!=PO64_OK)return rc;
 k=(struct sd64_key){.parent=account,.length=33};k.name[16]='-';
 for(unsigned i=0;i<16;i++){k.name[i]=hex[(pkg.entry.target>>(60-4*i))&15u];k.name[17+i]=hex[(pkg.revision>>(60-4*i))&15u];}
 *out=k;return PO64_OK;
}
/* Resolve a live bundle primary, never a dependency or stale marker. */
static enum po64_status live_bundle_primary(struct po64_service *fs,struct po64_snapshot s,
 const struct po64_row *pkg,const uint8_t sha[32],uint64_t *out){
 uint64_t bundle;struct po64_row marker;uint8_t digest[32];
 enum po64_status rc=po132_directory_parent(fs,s,pkg->entry.key.parent,&bundle);if(rc!=PO64_OK)return rc;
 struct sd64_key k=key(bundle,"primary");rc=po159_lookup(fs,s,&k,&marker);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 if(marker.entry.kind!=SD64_FILE||marker.bytes!=32)return PO64_CORRUPT;
 struct bytes b={digest,32,0};rc=po132_read_record(fs,s,&marker,sink,&b);
 if(rc!=PO64_OK)return rc;
 if(b.seen!=32)return PO64_CORRUPT;
 if(!equal(digest,sha,32))return PO64_DENIED;
 *out=bundle;return PO64_OK;
}
/* The same protected provider resolves flat and bundle-primary targets.
 * Bundle state already exists: only exact read-only repeat is permitted. */
enum po64_status nac133_state_destination(struct po64_service *fs,const struct ac132_identity *a,
 const uint8_t sha[32],bool create,struct sd64_key *out){
 if(!sha||!out)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 struct sd64_key direct;rc=location(fs,a,sha,false,&direct);if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;struct po64_row pkg;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=find_package(fs,s,&direct,&pkg);if(rc!=PO64_OK)return rc;
 uint8_t digest[32];if(!package_row(&pkg,digest)||!equal(digest,sha,32))return PO64_CORRUPT;
 if(pkg.entry.key.parent==direct.parent)return nac133_state_flat_destination(fs,a,sha,create,out);
 uint64_t bundle,root;rc=live_bundle_primary(fs,s,&pkg,sha,&bundle);if(rc!=PO64_OK)return rc;
 rc=bundle_root(fs,s,direct.parent,&root);if(rc!=PO64_OK)return rc;
 for(uint64_t i=0;;i++){
  struct po64_row row;rc=po134_visible_child(fs,s,root,i,&row);if(rc!=PO64_OK)return rc;
  if(row.entry.target==bundle){if(!capsule_dir(&row))return PO64_CORRUPT;*out=row.entry.key;return PO64_OK;}
  if(i==UINT64_MAX)return PO64_FULL;
 }
}
/* Resolve the exact *currently installed* primary of a published bundle.
 * The old primary marker of an uninstalled bundle grants nothing; dependencies
 * and a normal reinstall of the same digest cannot inherit the old data. */
static enum po64_status capsule_area(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,struct po64_snapshot *s,uint64_t *parent){
 if(area!=NAC133_SETTINGS&&area!=NAC133_DATA)return PO64_INVALID;
 enum po64_status rc=actor_check(fs,a);if(rc!=PO64_OK)return rc;
 struct sd64_key direct;rc=location(fs,a,sha,false,&direct);if(rc!=PO64_OK)return rc;
 rc=po64_snapshot(fs,s);if(rc!=PO64_OK)return rc;
 struct po64_row pkg,dir;
 rc=find_package(fs,*s,&direct,&pkg);if(rc!=PO64_OK)return rc;
 uint8_t digest[32];if(!package_row(&pkg,digest)||!equal(digest,sha,32))return PO64_CORRUPT;
 if(pkg.entry.key.parent==direct.parent){
  struct sd64_key state;rc=nac133_state_flat_destination(fs,a,sha,false,&state);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_DENIED:rc;
  rc=po64_snapshot(fs,s);if(rc!=PO64_OK)return rc;
  rc=po159_lookup(fs,*s,&state,&dir);if(rc!=PO64_OK)return rc==PO64_END?PO64_DENIED:rc;
  if(dir.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
  struct sd64_key area_key=key(dir.entry.target,area==NAC133_SETTINGS?"settings":"data");
  rc=po159_lookup(fs,*s,&area_key,&dir);
  if(rc==PO64_END||(rc==PO64_OK&&dir.entry.kind!=SD64_DIRECTORY))return PO64_CORRUPT;
  if(rc==PO64_OK)*parent=dir.entry.target;
  return rc;
 }
 uint64_t bundle;rc=live_bundle_primary(fs,*s,&pkg,sha,&bundle);if(rc!=PO64_OK)return rc;
 struct sd64_key k=key(bundle,area==NAC133_SETTINGS?"settings":"data");rc=po159_lookup(fs,*s,&k,&dir);
 if(rc==PO64_END||(rc==PO64_OK&&dir.entry.kind!=SD64_DIRECTORY))return PO64_CORRUPT;
 if(rc==PO64_OK)*parent=dir.entry.target;
 return rc;
}
bool nac133_data_path_valid(const uint8_t *path,size_t length){
 if(!path||!length)return false;
 struct sd64_key k={.parent=1};
 for(size_t i=0;i<length;i++){
  uint8_t c=path[i];if(c=='/'){
   if(!sd64_key_valid(&k)||po134_stage_name(&k))return false;
   k=(struct sd64_key){.parent=1};
  }else{if(c==':'||k.length==SD64_NAME)return false;k.name[k.length++]=c;}
 }
 return sd64_key_valid(&k)&&!po134_stage_name(&k);
}
static enum po64_status data_path(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,struct po64_snapshot *s,struct sd64_key *out){
 if(!sha||!path||!length)return PO64_INVALID;
 uint64_t parent;enum po64_status rc=capsule_area(fs,a,sha,area,s,&parent);if(rc!=PO64_OK)return rc;
 struct sd64_key k={.parent=parent};
 for(size_t i=0;i<length;i++){
  uint8_t c=path[i];if(c=='/'){
   if(i==length-1||!sd64_key_valid(&k)||po134_stage_name(&k))return PO64_INVALID;
   struct po64_row r;rc=po159_lookup(fs,*s,&k,&r);if(rc!=PO64_OK)return rc;
   if(r.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
   k=(struct sd64_key){.parent=r.entry.target};
  }else{if(c==':'||k.length==SD64_NAME)return PO64_INVALID;k.name[k.length++]=c;}
 }
 if(!sd64_key_valid(&k)||po134_stage_name(&k))return PO64_INVALID;
 *out=k;return PO64_OK;
}
enum po64_status nac133_state_export_page(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t first,struct po64_row *out,size_t cap,size_t *count){
 if(!fs||!a||!sha||!out||!cap||!count||(!path!=!length)||(length&&!nac133_data_path_valid(path,length)))return PO64_INVALID;
 struct po64_snapshot s;uint64_t parent;enum po64_status rc;
 if(length){struct sd64_key k;struct po64_row r;rc=data_path(fs,a,sha,area,path,length,&s,&k);
  if(rc==PO64_OK)rc=po159_lookup(fs,s,&k,&r);
  if(rc!=PO64_OK)return rc;
  if(r.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
  parent=r.entry.target;
 }else{rc=capsule_area(fs,a,sha,area,&s,&parent);if(rc!=PO64_OK)return rc;}
 return po134_visible_children(fs,s,parent,first,out,cap,count);
}
enum po64_status nac133_state_export_row(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,struct po64_row *out){
 if(!out||!nac133_data_path_valid(path,length))return PO64_INVALID;
 struct po64_snapshot s;struct sd64_key k;struct po64_row r;
 enum po64_status rc=data_path(fs,a,sha,area,path,length,&s,&k);
 if(rc==PO64_OK)rc=po159_lookup(fs,s,&k,&r);
 if(rc==PO64_OK)*out=r;
 return rc;
}
struct data_range {uint8_t *p;size_t cap,copied;uint64_t offset,total,seen;};
static bool range_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct data_range *r=ctx;if(at!=r->seen||at>r->total||n>r->total-at)return false;
 r->seen+=n;
 if(r->seen<=r->offset||r->copied==r->cap)return true;
 size_t skip=at<r->offset?(size_t)(r->offset-at):0;
 size_t take=n-skip;if(take>r->cap-r->copied)take=r->cap-r->copied;
 for(size_t i=0;i<take;i++)r->p[r->copied+i]=p[skip+i];
 r->copied+=take;return true;
}
enum po64_status nac133_data_read(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint8_t *buf,size_t cap,struct nac133_data_version *out){
 if(!out||(!buf&&cap))return PO64_INVALID;
 struct po64_snapshot s;struct sd64_key k;struct po64_row r;
 enum po64_status rc=data_path(fs,a,sha,area,path,length,&s,&k);
 if(rc==PO64_OK)rc=po159_lookup(fs,s,&k,&r);
 if(rc==PO64_OK&&r.entry.kind!=SD64_FILE)rc=PO64_DENIED;
 if(rc==PO64_OK&&offset>r.bytes)rc=PO64_INVALID;
 if(rc==PO64_OK){
  struct data_range w={.p=buf,.cap=cap,.offset=offset,.total=r.bytes};
  rc=po132_read_record(fs,s,&r,range_sink,&w);
  uint64_t n=r.bytes-offset;if(n>cap)n=cap;
  if(rc==PO64_OK&&(w.seen!=r.bytes||w.copied!=n))rc=PO64_IO;
  if(rc==PO64_OK){if(cap>w.copied)wipe(buf+w.copied,cap-w.copied);*out=(struct nac133_data_version){r.entry.target,r.revision,r.bytes,w.copied};return rc;}
 }
 wipe(buf,cap);return rc;
}
struct data_input {const uint8_t *p;size_t n;};
static bool data_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct data_input *b=ctx;if(at>b->n||n>b->n-at)return false;
 for(size_t i=0;i<n;i++)p[i]=b->p[at+i];
 return true;
}
/* The first approved SDK create on an ordinary installed package must not
 * require an earlier Capsule import. Publish its initial private state tree
 * only after the requested file has been completely written. Subsequent
 * writes use the existing exact-id/revision broker; no implicit replacement. */
static enum po64_status first_state_write(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,const uint8_t *buf,size_t n,enum po64_status missing){
 if(!fs||!fs->writable||(area!=NAC133_SETTINGS&&area!=NAC133_DATA)||!nac133_data_path_valid(path,length))return missing;
 struct sd64_key dest;enum po64_status rc=nac133_state_flat_destination(fs,a,sha,true,&dest);
 if(rc==PO64_END||rc==PO64_DENIED)return missing;
 if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 struct po64_row row;rc=po159_lookup(fs,s,&dest,&row);
 if(rc==PO64_OK)return missing;
 if(rc!=PO64_END)return rc;
 if(!fs->pair.id_floor||fs->pair.id_floor==UINT64_MAX)return PO64_FULL;
 uint64_t id=fs->pair.id_floor+1;struct sd64_key stage=key(dest.parent,".style-copy-");stage.length=28;
 for(unsigned i=0;i<16;i++)stage.name[12+i]=hex[(id>>(60-4*i))&15u];
 rc=po64_mkdir(fs,s,&stage,0);if(rc!=PO64_OK)return rc;
 uint64_t roots[2];for(unsigned i=0;i<2;i++){
  struct sd64_key k=key(id,i?"data":"settings");rc=directory(fs,&k,true,&roots[i]);if(rc!=PO64_OK)goto fail;
 }
 struct sd64_key k={.parent=roots[area==NAC133_DATA]};
 for(size_t i=0;i<length;i++){
  if(path[i]=='/'){uint64_t parent;rc=directory(fs,&k,true,&parent);if(rc!=PO64_OK)goto fail;k=(struct sd64_key){.parent=parent};}
  else k.name[k.length++]=path[i];
 }
 struct data_input b={buf,n};rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK)rc=po64_create_file(fs,s,&k,n,n?data_source:0,&b,&row);
 if(rc!=PO64_OK)goto fail;
 rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)goto fail;
 row=(struct po64_row){.entry={stage,id,SD64_DIRECTORY}};
 rc=po64_change_directory(fs,s,&row,&dest);if(rc==PO64_OK)return rc;
 fail:
 if(rc==PO64_UNCERTAIN||rc==PO64_CORRUPT||!fs->active)return PO64_UNCERTAIN;
 row=(struct po64_row){.entry={stage,id,SD64_DIRECTORY}};
 if(po64_snapshot(fs,&s)!=PO64_OK||po162_remove_tree(fs,s,&row)!=PO64_OK)return PO64_UNCERTAIN;
 return rc;
}
enum po64_status nac133_data_write(struct po64_service *fs,const struct ac132_identity *a,const uint8_t sha[32],
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t id,uint64_t rev,const uint8_t *buf,size_t n){
 if((!buf&&n)||(!id!=!rev))return PO64_INVALID;
 struct po64_snapshot s;struct sd64_key k;struct po64_row r;
 enum po64_status rc=data_path(fs,a,sha,area,path,length,&s,&k);
 if(rc!=PO64_OK){
  if(!id&&(rc==PO64_DENIED||rc==PO64_END))return first_state_write(fs,a,sha,area,path,length,buf,n,rc);
  return rc;
 }
 if(!fs->writable)return PO64_DENIED;
 rc=po159_lookup(fs,s,&k,&r);
 struct data_input b={buf,n};
 if(!id){if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
  return po64_create_file(fs,s,&k,n,n?data_source:0,&b,&r);}
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(r.entry.kind!=SD64_FILE||r.entry.target!=id||r.revision!=rev)return PO64_STALE;
 uint64_t token=0;rc=po64_grant_access(fs,407,&k,id,rev,PO64_WRITE,&token);if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,407,token,n,n?data_source:0,&b);
 /* Success revokes all handles; cancelled write may retain the grant. */
 if(rc!=PO64_OK&&fs->active){enum po64_status rr=po64_revoke(fs,407,token);if(rr!=PO64_OK)return rr;}
 return rc;
}
