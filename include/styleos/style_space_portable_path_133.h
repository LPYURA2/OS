#ifndef STYLEOS_SPACE_PORTABLE_PATH_133_H
#define STYLEOS_SPACE_PORTABLE_PATH_133_H
#include <styleos/style_space_restore_133.h>
/* Private Explorer portable locator v1: root-relative sequence of nonempty
 * StyleFS UTF-8 names, each prefixed by a little-endian uint16 length.
 * Empty stream denotes the profile root. No serialized local IDs/proofs.
 * Not a signed workspace envelope. Serialized supervisor owns immutable
 * inputs and disjoint scratch. No writes, grants, application admission. */
static inline bool sp133_portable_component(const struct sd64_key *k){
 return sd64_key_valid(k)&&!po134_stage_name(k);
}
static inline enum po64_status sp133_portable_path_check(const uint8_t *p,size_t n){
 if(n&&!p)return PO64_INVALID;
 for(size_t at=0;at<n;){
  if(n-at<2)return PO64_INVALID;
  size_t len=(size_t)p[at]|((size_t)p[at+1]<<8);at+=2;
  if(!len||len>SD64_NAME||len>n-at)return PO64_INVALID;
  struct sd64_key k={.parent=1,.length=(uint16_t)len};
  for(size_t j=0;j<len;j++)k.name[j]=p[at+j];
  if(!sp133_portable_component(&k))return PO64_INVALID;
  at+=len;
 }
 return PO64_OK;
}
/* Read the exact visible directory name from the same validated snapshot. */
static inline enum po64_status sp133_portable_parent_name(struct po64_service *fs,struct po64_snapshot s,
 uint64_t current,uint64_t *parent,struct sd64_key *name){
 uint64_t up=0;enum po64_status rc=po132_directory_parent(fs,s,current,&up);
 if(rc!=PO64_OK)return rc;
 for(uint64_t ordinal=0;;ordinal++){
  struct po64_row row;rc=po134_visible_child(fs,s,up,ordinal,&row);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(row.entry.target==current){
   if(row.entry.kind!=SD64_DIRECTORY||row.entry.key.parent!=up||!sp133_portable_component(&row.entry.key))return PO64_DENIED;
   *name=row.entry.key;*parent=up;return PO64_OK;
  }
  if(ordinal==UINT64_MAX)return PO64_INVALID;
 }
}
/* Measure with out=NULL,cap=0; then pass exact allocated storage. Output
 * bytes provisional on failure; written is assigned only on success.
 * No fixed depth quota: bounded by validated source route. */
static inline enum po64_status sp133_explorer_portable_export(struct po64_service *fs,struct po64_snapshot s,
 const uint8_t *local,size_t local_bytes,uint8_t *out,size_t cap,size_t *written){
 if(!fs||!local||!written||(!out&&cap))return PO64_INVALID;
 enum po64_status rc=sp133_explorer_validate_saved(0,fs,s,local,local_bytes);
 if(rc!=PO64_OK)return rc;
 if(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session)return PO64_DENIED;
 uint64_t root=fs->namespace_root,leaf=sp133_explorer_get(local+32),depth=sp133_explorer_get(local+40);
 if(!depth)return PO64_INVALID;
 size_t need=0;
 for(unsigned pass=0;pass<(out?2u:1u);pass++){
  uint64_t current=leaf;size_t at=need;
  for(uint64_t left=depth-1;left;left--){
   if(current==root)return PO64_STALE;
   struct sd64_key key;uint64_t parent=0;
   rc=sp133_portable_parent_name(fs,s,current,&parent,&key);if(rc!=PO64_OK)return rc;
   size_t n=(size_t)key.length+2;
   if(!pass){if(n>SIZE_MAX-need)return PO64_FULL;need+=n;}
   else{
    if(n>at)return PO64_STALE;
    at-=n;out[at]=(uint8_t)key.length;out[at+1]=(uint8_t)(key.length>>8);
    for(size_t i=0;i<key.length;i++)out[at+2+i]=key.name[i];
   }
   current=parent;
  }
  if(current!=root||(pass&&at))return PO64_STALE;
  if(!pass&&out&&need>cap)return PO64_FULL;
 }
 if(!po64_snapshot_available(fs,s))return PO64_STALE;
 *written=need;return PO64_OK;
}
/* Resolve existing directories within the new authenticated profile; build
 * ordinary STYEXSP1 with fresh local IDs and proof. Caller separately reviews
 * imported content/conflicts. No outputs on failure and no mutation. */
static inline enum po64_status sp133_explorer_portable_resolve(struct po64_service *fs,struct po64_snapshot s,
 const uint8_t *p,size_t n,struct sp133_explorer_state *out){
 if(!fs||!out)return PO64_INVALID;
 enum po64_status rc=sp133_portable_path_check(p,n);if(rc!=PO64_OK)return rc;
 if(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session)return PO64_DENIED;
 if(!po64_snapshot_available(fs,s))return PO64_STALE;
 uint64_t root=fs->namespace_root,current=root,depth=1;
 for(size_t at=0;at<n;){
  size_t len=(size_t)p[at]|((size_t)p[at+1]<<8);at+=2;
  struct sd64_key key={.parent=current,.length=(uint16_t)len};
  for(size_t j=0;j<len;j++)key.name[j]=p[at+j];
  struct po64_row row;rc=po159_lookup(fs,s,&key,&row);if(rc!=PO64_OK)return rc;
  if(row.entry.kind!=SD64_DIRECTORY||!row.entry.target||depth==UINT64_MAX)return PO64_DENIED;
  current=row.entry.target;depth++;at+=len;
 }
 struct po132_route route;rc=po132_directory_route(fs,s,root,current,0,&route);if(rc!=PO64_OK)return rc;
 if(route.depth!=depth)return PO64_STALE;
 struct sp133_explorer_state v={0};
 for(unsigned i=0;i<8;i++)v.bytes[i]=(uint8_t)"STYEXSP1"[i];
 sp133_explorer_put(v.bytes+8,fs->namespace_account);sp133_explorer_put(v.bytes+16,root);
 sp133_explorer_put(v.bytes+24,root);sp133_explorer_put(v.bytes+32,current);sp133_explorer_put(v.bytes+40,depth);
 for(unsigned i=0;i<32;i++)v.bytes[48+i]=route.proof[i];
 *out=v;return PO64_OK;
}
#endif
