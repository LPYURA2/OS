#ifndef STYLEOS_ACPI_MADT_SPAN_132_H
#define STYLEOS_ACPI_MADT_SPAN_132_H
#include "exit_boot.h"
/* For an ACPI table larger than its historical input quota, prove the complete
 * extent using the current firmware map before reading its body. The
 * original trusted UEFI identity-pointer contract still applies to headers. */
static inline bool acpi132_madt_span(struct efi_boot_services *bs,const uint8_t *table,size_t bytes){
 if(!bs||!bs->get_memory_map||!bs->allocate_pool||!bs->free_pool||!bytes||bytes>UINTPTR_MAX-(uintptr_t)table)return false;
 UINTN n=0,key=0,stride=0;uint32_t version=0;
 if(bs->get_memory_map(&n,0,&key,&stride,&version)!=EFI_BUFFER_TOO_SMALL)return false;
 for(unsigned attempt=0;attempt<STYLEOS_EBS_MAX_ATTEMPTS;attempt++){
  UINTN capacity,offset,total;void *mem=0;
  if(styleos_map_capacity(n,stride,8,&capacity)!=EFI_SUCCESS||styleos_map_allocation(capacity,&offset,&total)!=EFI_SUCCESS)return false;
  if(bs->allocate_pool(EFI_LOADER_DATA,total,&mem)!=EFI_SUCCESS||!mem)return false;
  bool valid=false;
  if((uintptr_t)mem%8u||total>UINTPTR_MAX-(uintptr_t)mem){bs->free_pool(mem);return false;}
  n=capacity;
  EFI_STATUS rc=bs->get_memory_map(&n,mem,&key,&stride,&version);
  struct bm_efi_index_entry *index=(void*)((uint8_t*)mem+offset);
  if(rc==EFI_SUCCESS&&n<=capacity&&bm_efi_index_build(mem,n,stride,version,index,capacity/40u)==BM_OK){
   uint64_t cursor=(uintptr_t)table,end=cursor+bytes;
   const uint8_t *raw=mem;
   for(size_t i=0;i<n/stride&&cursor<end;i++){
    struct boot_range r=index[i].range;
    if(r.end<=cursor)continue;
    if(r.start>cursor)break;
    uint64_t type=bm_efi_le(raw+index[i].offset,4);
    if(type!=9&&type!=10)break; /* ACPI reclaim/NVS only; never MMIO or candidate RAM. */
    cursor=r.end<end?r.end:end;
   }
   valid=cursor==end;
  }
  if(bs->free_pool(mem)!=EFI_SUCCESS)return false;
  if(rc!=EFI_BUFFER_TOO_SMALL)return valid;
  if(n<=capacity)return false;
 }
 return false;
}
#endif
