#ifndef STYLEOS_UEFI_MEMORY_MAP_H
#define STYLEOS_UEFI_MEMORY_MAP_H
#include <stdbool.h>
#include <styleos/boot_memory.h>

/* Read-only view of the actual firmware buffer. No allocation, sorting or
 * modification of descriptors, and no authority inferred from classification.
 * Ordered maps (usual UEFI) validate in one pass. Unordered firmware maps
 * retain the full pairwise overlap check. The byte limit is the existing EBS
 * buffer contract, not a count of physical regions. */
static inline uint64_t bm_efi_le(const uint8_t *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;++i)v|=(uint64_t)p[i]<<(8*i);return v;
}
static inline enum boot_memory_error bm_efi_extent(const uint8_t *p,struct boot_range *r){
 uint64_t base=bm_efi_le(p+8,8),pages=bm_efi_le(p+24,8);
 if((base&(BOOT_MEMORY_PAGE-1))||!pages)return BM_UEFI_FORMAT;
 if(pages>(UINT64_MAX-base)/BOOT_MEMORY_PAGE)return BM_OVERFLOW;
 *r=(struct boot_range){base,base+pages*BOOT_MEMORY_PAGE};return BM_OK;
}
static inline enum boot_memory_error bm_efi_validate(const void *data,size_t size,size_t stride,uint32_t version,bool *ordered){
 if(!data||version!=1||stride<40||stride>4096||(stride&7)||!size||size%stride||size>UINTPTR_MAX-(uintptr_t)data)return BM_UEFI_FORMAT;
 if(size>STYLEOS_UEFI_MAP_BYTES_MAX)return BM_LIMIT;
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
#endif
