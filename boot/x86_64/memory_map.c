#include <styleos/uefi_memory_map.h>

#define EFI_CONVENTIONAL_MEMORY 7u
/* For this diagnostic subset require WB capability. Known cache/XP bits
 * alone are harmless; unknown, runtime, special or protected bits are not. */
#define EFI_ATTR_WB UINT64_C(8)
#define EFI_ATTR_ALLOWED (UINT64_C(0x1f) | UINT64_C(0x4000))

static bool usable(const uint8_t *p){
 uint64_t attr=bm_efi_le(p+32,8);
 return bm_efi_le(p,4)==EFI_CONVENTIONAL_MEMORY&&(attr&EFI_ATTR_WB)&&!(attr&~EFI_ATTR_ALLOWED);
}

enum boot_memory_error bm_uefi_parse_indexed(struct boot_memory_map *m,const void *data,
                                     size_t size,size_t stride,uint32_t version,
                                     struct bm_efi_index_entry *index,size_t capacity){
 if(!m)return BM_METADATA;
 if(!bm_map_shape(m))return BM_LIMIT;
 if(index){
  uintptr_t a=(uintptr_t)m,b=(uintptr_t)index;
  if(capacity>SIZE_MAX/sizeof(*index)||capacity*sizeof(*index)>UINTPTR_MAX-b||sizeof(*m)>UINTPTR_MAX-a||
     (a<b+capacity*sizeof(*index)&&b<a+sizeof(*m)))return BM_METADATA;
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(m->uefi_ranges.base){
  struct boot_range r=m->uefi_ranges.backing;
  uintptr_t a=(uintptr_t)data,b=(uintptr_t)index,c=(uintptr_t)m;
  if(size>UINTPTR_MAX-a||sizeof(*m)>UINTPTR_MAX-c||
     (a<r.end&&r.start<a+size)||(c<r.end&&r.start<c+sizeof(*m))||
     (index&&b<r.end&&r.start<b+capacity*sizeof(*index)))return BM_METADATA;
 }
#endif
 bool ordered=false;
 enum boot_memory_error rc=index?bm_efi_index_build(data,size,stride,version,index,capacity):bm_efi_validate(data,size,stride,version,&ordered);
 if(rc)return rc;

 const uint8_t *raw=data;
 /* Preserve raw diagnostic shape for the old small-map profiles. Large maps
  * are compacted by adjacent identical diagnostic policy, NOT by EFI type
  * or ownership. All later device/claim checks still inspect original bytes.
  * Unordered input is traversed by physical address without modifying it. */
 bool compact=size/stride>BOOT_MEMORY_INPUT_MAX;
 uint64_t cursor=0;
 struct boot_range run={0};bool run_usable=false;
 for(size_t i=0;i<size;i+=stride){
  const uint8_t *p=raw+i;struct boot_range r;
  if(index)p=raw+index[i/stride].offset;
  else if(compact&&!ordered){
   p=0;uint64_t lowest=UINT64_MAX;
   for(size_t j=0;j<size;j+=stride){
    struct boot_range a;rc=bm_efi_extent(raw+j,&a);if(rc)return rc;
    if(a.start>=cursor&&a.start<lowest){lowest=a.start;p=raw+j;}
   }
   if(!p)return BM_CONFLICT;
  }
  rc=bm_efi_extent(p,&r);if(rc)return rc;
  bool can=usable(p);cursor=r.end;
  if(compact&&run.end==r.start&&run.start<run.end&&run_usable==can){run.end=r.end;continue;}
  if(run.start<run.end){rc=bm_add(m,run.start,run.end-run.start,!run_usable);if(rc)return rc;}
  run=r;run_usable=can;
 }
 return bm_add(m,run.start,run.end-run.start,!run_usable);
}

enum boot_memory_error bm_uefi_parse(struct boot_memory_map *m,const void *data,
                                    size_t size,size_t stride,uint32_t version){
 return bm_uefi_parse_indexed(m,data,size,stride,version,0,0);
}
