#include "exit_boot.h"

/* Reserve the census in the very same LoaderData allocation. The raw
 * map is retrieved again after every allocation, including census growth. */
static EFI_STATUS allocate_map(struct efi_boot_services *bs,UINTN capacity,bool indexed,bool census,
 UINTN table_bytes,void **buffer,struct styleos_map_scratch *out){
 UINTN total=capacity,offset=0,span_bytes=0,range_bytes=0,range_count=0;
 if(indexed){
  EFI_STATUS rc=styleos_map_allocation(capacity,&offset,&total);if(rc!=EFI_SUCCESS)return rc;
  if(census){
   size_t n=capacity/40u;
   if(n>(SIZE_MAX-total)/sizeof(struct bm_efi_table_span))return EFI_OUT_OF_RESOURCES;
   span_bytes=n*sizeof(struct bm_efi_table_span);
   if(table_bytes>SIZE_MAX-total-span_bytes)return EFI_OUT_OF_RESOURCES;
   total+=span_bytes+table_bytes;
   /* The raw map has at most n descriptors, plus the three live reserve
    * insertions. Subtracting disjoint reserved spans produces at most the
    * sum of RAM and reserved span counts. No guessed maximum. */
   if(n>SIZE_MAX-3)return EFI_OUT_OF_RESOURCES;
   if(n+3>BOOT_MEMORY_INPUT_MAX){
    range_count=n+3;range_bytes=bm_range_bytes(range_count);
    if(!range_bytes||total>SIZE_MAX-(BOOT_MEMORY_PAGE-1)||range_bytes>SIZE_MAX-total-(BOOT_MEMORY_PAGE-1))return EFI_OUT_OF_RESOURCES;
    total+=BOOT_MEMORY_PAGE-1+range_bytes;
   }
  }
 }
 void *p=NULL;EFI_STATUS rc=bs->allocate_pool(EFI_LOADER_DATA,total,&p);
 if(rc!=EFI_SUCCESS||!p)return rc==EFI_SUCCESS?EFI_OUT_OF_RESOURCES:rc;
 if((uintptr_t)p%8u||total>UINTPTR_MAX-(uintptr_t)p){
  return bs->free_pool(p)==EFI_SUCCESS?EFI_INVALID_PARAMETER:EFI_ABORTED;
 }
 *buffer=p;*out=(struct styleos_map_scratch){0};
 if(indexed){out->index=(void*)((uint8_t*)p+offset);out->capacity=capacity/40u;}
 if(census){
  size_t end=total-(range_count?BOOT_MEMORY_PAGE-1+range_bytes:0);
  out->tables.spans=(void*)((uint8_t*)p+end-table_bytes-span_bytes);
  out->tables.capacity=out->capacity;out->tables.bits=(uint8_t*)p+end-table_bytes;out->tables.bytes=table_bytes;
  if(range_count){
   uintptr_t a=((uintptr_t)p+end+BOOT_MEMORY_PAGE-1)&~(uintptr_t)(BOOT_MEMORY_PAGE-1);
   out->ranges=(struct bm_range_storage){(void*)a,range_count,{a,a+range_bytes}};
  }
 }
 return EFI_SUCCESS;
}
static EFI_STATUS exit_services(struct efi_boot_services *bs,
                                     EFI_HANDLE image, struct boot_info *info,struct styleos_map_scratch *scratch,bool census)
{
    void *buffer = NULL;
    UINTN capacity = 0, table_bytes=0;
    struct styleos_map_scratch allocated={0};
    EFI_STATUS status = EFI_ABORTED;
    if (scratch) *scratch=(struct styleos_map_scratch){0};

    if (bs == NULL || image == NULL || info == NULL ||
        bs->get_memory_map == NULL || bs->allocate_pool == NULL ||
        bs->free_pool == NULL || bs->exit_boot_services == NULL)
        return EFI_INVALID_PARAMETER;

    for (unsigned int attempt = 0; attempt < STYLEOS_EBS_MAX_ATTEMPTS; ++attempt) {
        UINTN map_size = capacity;
        UINTN map_key = 0;
        UINTN stride = sizeof(struct efi_memory_descriptor);
        uint32_t descriptor_version = 0;

        status = bs->get_memory_map(&map_size, buffer, &map_key, &stride,
                                    &descriptor_version);
        if (status == EFI_BUFFER_TOO_SMALL) {
            UINTN next;
            status = styleos_map_capacity(map_size, stride, 8u, &next);
            if (status != EFI_SUCCESS) break;
            if (map_size <= capacity) { status = EFI_INVALID_PARAMETER; break; }
            if (buffer != NULL) {
                status = bs->free_pool(buffer);
                buffer = NULL;
                capacity = 0;
                if (status != EFI_SUCCESS)
                    return status;
            }
            capacity = next;
            status=allocate_map(bs,capacity,scratch!=NULL,census,table_bytes,&buffer,&allocated);
            if(status!=EFI_SUCCESS)break;
            /* Allocation is not a completed handoff. In particular, exhaustion
             * immediately after the last growth must never return EFI_SUCCESS. */
            status = EFI_ABORTED;
            continue;
        }
        if (status != EFI_SUCCESS)
            break;
        if (buffer == NULL || map_size == 0 || map_size > capacity ||
            stride < sizeof(struct efi_memory_descriptor) || stride > 4096u ||
            (stride & 7u) || map_size % stride != 0 || descriptor_version != 1u) {
            status = EFI_INVALID_PARAMETER;
            break;
        }

        if(census){
            size_t spans=0,pages=0;
            if(bm_efi_index_build(buffer,map_size,stride,descriptor_version,allocated.index,allocated.capacity)!=BM_OK||
               !bm_efi_table_layout(buffer,allocated.index,map_size/stride,NULL,0,&spans,&pages)||!pages){status=EFI_INVALID_PARAMETER;break;}
            size_t needed=bm_table_storage_bytes(pages);
            if(!needed){status=EFI_OUT_OF_RESOURCES;break;}
            if(needed>table_bytes){
                status=bs->free_pool(buffer);buffer=NULL;
                if(status!=EFI_SUCCESS)break;
                table_bytes=needed;
                status=allocate_map(bs,capacity,true,true,table_bytes,&buffer,&allocated);
                if(status!=EFI_SUCCESS)break;
                status=EFI_ABORTED;continue;
            }
        }

        /* Direct memory writes only between the final map and ExitBootServices.
         * In particular, no console protocol, allocation or FreePool is called. */
        info->memory_map = (uint64_t)(uintptr_t)buffer;
        info->memory_map_size = map_size;
        info->descriptor_size = (uint32_t)stride;
        info->descriptor_version = descriptor_version;
        status = bs->exit_boot_services(image, map_key);
        if (status == EFI_SUCCESS) {
            info->flags |= STYLEOS_BOOT_EXITED_SERVICES;
            if(scratch)*scratch=allocated;
            return EFI_SUCCESS;
        }
        if (status != EFI_INVALID_PARAMETER)
            break;
        /* A changed map key is the one retryable ExitBootServices error. */
        status = EFI_ABORTED;
    }

    if (buffer != NULL)
        (void)bs->free_pool(buffer);
    info->memory_map = 0;
    info->memory_map_size = 0;
    info->descriptor_size = 0;
    info->descriptor_version = 0;
    return status;
}

EFI_STATUS styleos_exit_boot_services_indexed(struct efi_boot_services *bs,EFI_HANDLE image,struct boot_info *info,struct styleos_map_scratch *scratch){
 return exit_services(bs,image,info,scratch,false);
}
EFI_STATUS styleos_exit_boot_services_census(struct efi_boot_services *bs,EFI_HANDLE image,struct boot_info *info,struct styleos_map_scratch *scratch){
 if(!scratch)return EFI_INVALID_PARAMETER;
 return exit_services(bs,image,info,scratch,true);
}
EFI_STATUS styleos_exit_boot_services(struct efi_boot_services *bs,EFI_HANDLE image,struct boot_info *info){
 return exit_services(bs,image,info,0,false);
}
