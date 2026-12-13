#ifndef STYLEOS_SPACE_PORTABLE_MANIFEST_133_H
#define STYLEOS_SPACE_PORTABLE_MANIFEST_133_H
#include <styleos/style_space_portable_path_133.h>
#include <styleos/native_extent_policy.h>
/* Private decoded group manifest. NOT an on-disk format: the eventual
 * authenticated reader owns immutable, disjoint, size-checked arrays and
 * byte spans for the duration of review. No pointer is serialized.
 * All references are one-based ordinals within this group, not local IDs.
 * Zero parent means profile root. Package table sorted by exact digest,
 * data table by parent then canonical UTF-8 name; windows retain z-order.
 * File and package digest fields describe content; this review does not
 * authenticate those bytes. Separate envelope/payload verification needed. */
enum { SP133_PM_VERSION=1,SP133_PM_VERSION_SCOPED=2,SP133_PM_EXPLORER=1,SP133_PM_PACKAGE=2 };
struct sp133_pm_package {uint8_t digest[32];uint64_t bytes;};
struct sp133_pm_data {
 uint64_t parent;uint32_t kind;uint16_t name_bytes;uint8_t name[SD64_NAME];
 uint64_t bytes;uint8_t digest[64];
 /* v2: owner package ordinal and area (0=profile, 1=settings, 2=data). */
 uint64_t owner;uint32_t area;
};
struct sp133_pm_window {
 uint32_t kind,flags;int32_t x,y,width,height;
 uint64_t package,schema;const uint8_t *state;size_t state_bytes;
};
struct sp133_pm_group {
 uint32_t version;
 const struct sp133_pm_package *packages;size_t package_count;
 const struct sp133_pm_data *data;size_t data_count;
 const struct sp133_pm_window *windows;size_t window_count;
};
/* Provider review is read-only. Must validate explicit portable schema and
 * any data references in its payload, not just local checkpoint support.
 * No admission, execution, write or capability grant. */
typedef enum po64_status (*sp133_pm_provider)(void *,const struct sp133_pm_group *,const struct sp133_pm_package *,const struct sp133_pm_window *);
static inline int sp133_pm_cmp(const uint8_t *a,size_t n,const uint8_t *b,size_t m){
 size_t k=n<m?n:m;for(size_t i=0;i<k;i++)if(a[i]!=b[i])return a[i]<b[i]?-1:1;
 return n==m?0:n<m?-1:1;
}
static inline bool sp133_pm_zero(const uint8_t *p,size_t n){
 for(size_t i=0;i<n;i++)if(p[i])return false;
 return true;
}
static inline int sp133_pm_data_cmp(const struct sp133_pm_data *a,uint64_t parent,const uint8_t *name,size_t n){
 if(a->parent!=parent)return a->parent<parent?-1:1;
 return sp133_pm_cmp(a->name,a->name_bytes,name,n);
}
/* Canonical v2 order: owner, area, parent, name. Version 1 has all
 * owners and areas zero. A parent is always in the same scope. */
static inline int sp133_pm_scoped_cmp(const struct sp133_pm_data *a,const struct sp133_pm_data *b){
 if(a->owner!=b->owner)return a->owner<b->owner?-1:1;
 if(a->area!=b->area)return a->area<b->area?-1:1;
 return sp133_pm_data_cmp(a,b->parent,b->name,b->name_bytes);
}
/* Internal lookup on a structurally validated group. Path must already be
 * canonical per portable_path_check. Directory-only, root allowed. */
static inline enum po64_status sp133_pm_directory(const struct sp133_pm_group *g,const uint8_t *p,size_t n,uint64_t *out){
 enum po64_status rc=sp133_portable_path_check(p,n);if(rc!=PO64_OK)return rc;
 uint64_t parent=0;
 for(size_t at=0;at<n;){
  size_t len=(size_t)p[at]|((size_t)p[at+1]<<8);at+=2;
  size_t lo=0,hi=g->data_count;
  while(lo<hi){size_t mid=lo+(hi-lo)/2;
   if(!g->data[mid].owner&&sp133_pm_data_cmp(&g->data[mid],parent,p+at,len)<0)lo=mid+1;else hi=mid;}
  if(lo==g->data_count||g->data[lo].owner||sp133_pm_data_cmp(&g->data[lo],parent,p+at,len))return PO64_END;
  if(g->data[lo].kind!=SD64_DIRECTORY)return PO64_DENIED;
  parent=(uint64_t)lo+1;at+=len;
 }
 *out=parent;return PO64_OK;
}
/* Entire structure and built-in locator references must pass BEFORE any
 * package provider is consulted. No count quota, no second payload copy.
 * Unreferenced package entries can be explicit dependencies; review of
 * actual package/data contents and dependency closure belongs to the
 * authenticated envelope layer. Unsupported providers refuse, not skip. */
static inline enum po64_status sp133_pm_review(const struct sp133_pm_group *g,sp133_pm_provider provider,void *ctx){
 if(!g||(g->version!=SP133_PM_VERSION&&g->version!=SP133_PM_VERSION_SCOPED)||!g->window_count||
    !g->windows||(!g->packages&&g->package_count)||(!g->data&&g->data_count)||
    g->window_count>SIZE_MAX/sizeof *g->windows||g->package_count>SIZE_MAX/sizeof *g->packages||
    g->data_count>SIZE_MAX/sizeof *g->data)return PO64_INVALID;
 for(size_t i=0;i<g->package_count;i++){
  const struct sp133_pm_package *p=&g->packages[i];
  if(!styleos_package_size_valid(p->bytes)||
     (i&&sp133_pm_cmp(g->packages[i-1].digest,32,p->digest,32)>=0))return PO64_INVALID;
 }
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];
  if((g->version==SP133_PM_VERSION&&(d->owner||d->area))||
     d->owner>g->package_count||(!d->owner&&d->area)||(d->owner&&(d->area<1||d->area>2))||
     d->parent>i||(d->parent&&(g->data[d->parent-1].kind!=SD64_DIRECTORY||
       g->data[d->parent-1].owner!=d->owner||g->data[d->parent-1].area!=d->area))||
     (d->kind!=SD64_DIRECTORY&&d->kind!=SD64_FILE)||!d->name_bytes||d->name_bytes>SD64_NAME)return PO64_INVALID;
  struct sd64_key k={.parent=1,.length=d->name_bytes};
  for(size_t j=0;j<SD64_NAME;j++)k.name[j]=d->name[j];
  if(!sp133_portable_component(&k)||
     (d->kind==SD64_DIRECTORY&&(d->bytes||!sp133_pm_zero(d->digest,64)))||
     (i&&sp133_pm_scoped_cmp(&g->data[i-1],d)>=0))return PO64_INVALID;
 }
 bool focused=false;
 for(size_t i=0;i<g->window_count;i++){
  const struct sp133_pm_window *w=&g->windows[i];
  if(!w->schema||(w->state_bytes&&!w->state)||w->width<=0||w->height<=0||(w->flags&~7u)||
     ((w->flags&SP133_FOCUSED)&&(focused||(w->flags&SP133_MINIMIZED))))return PO64_INVALID;
  if(w->flags&SP133_FOCUSED)focused=true;
  if(w->kind==SP133_PM_EXPLORER){
   if(w->package||w->schema!=1)return PO64_INVALID;
   uint64_t directory;enum po64_status rc=sp133_pm_directory(g,w->state,w->state_bytes,&directory);
   if(rc!=PO64_OK)return rc;
  }else if(w->kind==SP133_PM_PACKAGE){
   if(!w->package||w->package>g->package_count)return PO64_INVALID;
   if(!provider)return PO64_DENIED;
  }else return PO64_INVALID;
 }
 for(size_t i=0;i<g->window_count;i++){
  const struct sp133_pm_window *w=&g->windows[i];
  if(w->kind==SP133_PM_PACKAGE){
   enum po64_status rc=provider(ctx,g,&g->packages[w->package-1],w);
   if(rc!=PO64_OK)return rc;
  }
 }
 return PO64_OK;
}
#endif
