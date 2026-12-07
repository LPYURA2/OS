#ifndef STYLEOS_UEFI_MEMORY_MAP_H
#define STYLEOS_UEFI_MEMORY_MAP_H
#include <stdbool.h>
#include <styleos/boot_memory.h>

/* Read-only view of the actual firmware buffer. No allocation, sorting or
 * modification of descriptors, and no authority inferred from classification.
 * Ordered maps (usual UEFI) validate in one pass. Unordered firmware maps
 * retain the full pairwise overlap check. Capacity is the actual firmware
 * allocation, with numerical bounds checked before traversal. */
static inline uint64_t bm_efi_le(const uint8_t *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;++i)v|=(uint64_t)p[i]<<(8*i);return v;
}
static inline enum boot_memory_error bm_efi_extent(const uint8_t *p,struct boot_range *r){
 uint64_t base=bm_efi_le(p+8,8),pages=bm_efi_le(p+24,8);
 if((base&(BOOT_MEMORY_PAGE-1))||!pages)return BM_UEFI_FORMAT;
 if(pages>(UINT64_MAX-base)/BOOT_MEMORY_PAGE)return BM_OVERFLOW;
 *r=(struct boot_range){base,base+pages*BOOT_MEMORY_PAGE};return BM_OK;
}
/* A caller-owned, disjoint index. Entries contain checked extents and the
 * original byte offset, never replacement descriptors or ownership claims. */
struct bm_efi_index_entry { struct boot_range range; size_t offset; };
/* Sparse address-to-bitmap index, independent of the mutable raw-map index. */
struct bm_efi_table_span { struct boot_range range; size_t first; };
static inline void bm_efi_index_sift(struct bm_efi_index_entry *a,size_t n,size_t root){
 while(root<n/2){
  size_t child=root*2+1;
  if(child+1<n&&a[child].range.start<a[child+1].range.start)++child;
  if(a[root].range.start>=a[child].range.start)break;
  struct bm_efi_index_entry tmp=a[root];a[root]=a[child];a[child]=tmp;root=child;
 }
}
static inline enum boot_memory_error bm_efi_index_build(const void *data,size_t size,size_t stride,uint32_t version,
 struct bm_efi_index_entry *index,size_t capacity){
 if(!data||version!=1||stride<40||stride>4096||(stride&7)||!size||size%stride||size>UINTPTR_MAX-(uintptr_t)data)return BM_UEFI_FORMAT;
 size_t n=size/stride;
 if(!index||capacity<n||n>SIZE_MAX/sizeof(*index))return BM_LIMIT;
 uintptr_t a=(uintptr_t)data,b=(uintptr_t)index;size_t bytes=n*sizeof(*index);
 if(b%_Alignof(struct bm_efi_index_entry)||bytes>UINTPTR_MAX-b||(a<b+bytes&&b<a+size))return BM_METADATA;
 const uint8_t *raw=data;bool ordered=true;
 for(size_t i=0;i<n;++i){
  enum boot_memory_error rc=bm_efi_extent(raw+i*stride,&index[i].range);if(rc)return rc;
  index[i].offset=i*stride;
  if(i&&index[i].range.start<index[i-1].range.start)ordered=false;
 }
 /* Iterative heapsort: O(n log n) worst case, bounded stack, no raw writes. */
 if(!ordered){
  for(size_t i=n/2;i>0;--i)bm_efi_index_sift(index,n,i-1);
  for(size_t i=n;i>1;--i){struct bm_efi_index_entry tmp=index[0];index[0]=index[i-1];index[i-1]=tmp;bm_efi_index_sift(index,i-1,0);}
 }
 for(size_t i=1;i<n;++i)if(index[i].range.start<index[i-1].range.end)return BM_CONFLICT;
 return BM_OK;
}
static inline enum boot_memory_error bm_efi_validate(const void *data,size_t size,size_t stride,uint32_t version,bool *ordered){
 if(!data||version!=1||stride<40||stride>4096||(stride&7)||!size||size%stride||size>UINTPTR_MAX-(uintptr_t)data)return BM_UEFI_FORMAT;
 const uint8_t *raw=data;uint64_t start=0,end=0;bool sorted=true;
 for(size_t i=0;i<size;i+=stride){
  struct boot_range a;enum boot_memory_error rc=bm_efi_extent(raw+i,&a);if(rc)return rc;
  if(i&&a.start<end&&start<a.end)return BM_CONFLICT;
  if(i&&a.start<start)sorted=false;
  start=a.start;end=a.end;
 }
 if(!sorted)for(size_t i=0;i<size;i+=stride){
  struct boot_range a;enum boot_memory_error rc=bm_efi_extent(raw+i,&a);if(rc)return rc;
  for(size_t j=0;j<i;j+=stride){
   struct boot_range b;rc=bm_efi_extent(raw+j,&b);if(rc)return rc;
   if(a.start<b.end&&b.start<a.end)return BM_CONFLICT;
  }
 }
 if(ordered)*ordered=sorted;
 return BM_OK;
}
/* Compute the complete live allocation envelope (including unused map
 * headroom). This does not grant ownership of any page. */
static inline bool bm_efi_index_envelope(struct boot_range source,const struct bm_efi_index_entry *index,size_t capacity,struct boot_range *out){
 uintptr_t ptr=(uintptr_t)index;
 if(!out||!index||!capacity||source.start>=source.end||source.end>ptr||ptr%_Alignof(struct bm_efi_index_entry)||capacity>SIZE_MAX/sizeof(*index))return false;
 size_t bytes=capacity*sizeof(*index);
 if(bytes>UINTPTR_MAX-ptr)return false;
 *out=(struct boot_range){source.start,ptr+bytes};return true;
}
/* The already validated raw map must cover the entire known firmware-owned
 * allocation with LoaderData/WB, not only the used descriptor bytes. */
static inline bool bm_efi_index_protected(const void *data,size_t size,size_t stride,struct boot_range allocation){
 const uint8_t *raw=data;uint64_t covered=0;
 if(allocation.start>=allocation.end)return false;
 for(size_t i=0;i<size;i+=stride){
  struct boot_range r;if(bm_efi_extent(raw+i,&r))return false;
  if(r.start>=allocation.end||allocation.start>=r.end)continue;
  uint64_t attr=bm_efi_le(raw+i+32,8);
  if(bm_efi_le(raw+i,4)!=2||!(attr&8u)||(attr>>63))return false;
  uint64_t lo=r.start>allocation.start?r.start:allocation.start,hi=r.end<allocation.end?r.end:allocation.end;
  if(hi-lo>allocation.end-allocation.start-covered)return false;
  covered+=hi-lo;
 }
 return covered==allocation.end-allocation.start;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
static inline bool bm_efi_evidence_envelope(struct boot_range source,const struct boot_memory_map *m,struct boot_range *out){
 if(!m||!bm_efi_index_envelope(source,m->uefi_index,m->uefi_index_capacity,out))return false;
 const struct bm_efi_table_storage *t=&m->uefi_tables;
 if(!t->spans&&!t->capacity&&!t->bits&&!t->bytes)return !m->uefi_ranges.base&&bm_storage_shape(m->uefi_ranges);
 if(!t->spans||!t->bits||!t->bytes||t->capacity!=m->uefi_index_capacity||
    t->capacity>SIZE_MAX/sizeof(struct bm_efi_table_span)||
    (uintptr_t)t->spans!=out->end)return false;
 size_t n=t->capacity*sizeof(struct bm_efi_table_span);
 if(n>UINTPTR_MAX-out->end||(uintptr_t)t->bits!=out->end+n||t->bytes>UINTPTR_MAX-(uintptr_t)t->bits)return false;
 out->end=(uintptr_t)t->bits+t->bytes;
 struct bm_range_storage r=m->uefi_ranges;
 if(!bm_storage_shape(r))return false;
 if(r.base){
  if(m->uefi_index_capacity>SIZE_MAX-3||r.capacity!=m->uefi_index_capacity+3||out->end>UINTPTR_MAX-(BOOT_MEMORY_PAGE-1)||
     r.backing.start!=((out->end+BOOT_MEMORY_PAGE-1)&~(BOOT_MEMORY_PAGE-1)))return false;
  out->end=r.backing.end;
 }
 return true;
}
#endif
/* Only early inherited-root consumers may use this scratch; runtime audits
 * use normalized evidence, never the temporary raw-map index. Rebuild on
 * every call, so changed descriptor bytes cannot borrow a cached proof. */
static inline enum boot_memory_error bm_efi_validate_evidence(const struct boot_memory_evidence *e,
 const void *data,size_t size,size_t stride,uint32_t version){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(e&&e->map&&e->map->uefi_index){
  if(e->live.source.start!=(uintptr_t)data||e->live.source.end<e->live.source.start||
     e->live.source.end-e->live.source.start!=size)return BM_METADATA;
  struct boot_range allocation;
  if(!bm_efi_evidence_envelope(e->live.source,e->map,&allocation))return BM_METADATA;
  enum boot_memory_error rc=bm_efi_index_build(data,size,stride,version,e->map->uefi_index,e->map->uefi_index_capacity);
  if(rc)return rc;
  return bm_efi_index_protected(data,size,stride,allocation)?BM_OK:BM_METADATA;
 }
#else
 (void)e;
#endif
 return bm_efi_validate(data,size,stride,version,0);
}
#endif
