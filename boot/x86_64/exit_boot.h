#ifndef STYLEOS_EXIT_BOOT_H
#define STYLEOS_EXIT_BOOT_H
#include "efi.h"
#include <styleos/boot_info.h>
#include <styleos/uefi_table_census.h>

#define STYLEOS_EBS_MAX_ATTEMPTS 8u
/* Capacity follows firmware demand. Headroom covers descriptors introduced
 * by the allocation itself and optional reservations; it is not a quota. */
static inline EFI_STATUS styleos_map_capacity(UINTN required, UINTN stride,
                                              UINTN extra, UINTN *capacity)
{
    if (!capacity || !required || stride < sizeof(struct efi_memory_descriptor) ||
        stride > 4096u || (stride & 7u))
        return EFI_INVALID_PARAMETER;
    if (extra > SIZE_MAX / stride || required > SIZE_MAX - extra * stride)
        return EFI_OUT_OF_RESOURCES;
    *capacity = required + extra * stride;
    return EFI_SUCCESS;
}

/* The scratch follows the raw buffer in the same LoaderData allocation.
 * It is private to early boot, not a boot_info ABI or a free-memory claim. */
struct styleos_map_scratch {
 struct bm_efi_index_entry *index; size_t capacity;
 struct bm_efi_table_storage tables;
 struct bm_range_storage ranges;
};
static inline EFI_STATUS styleos_map_allocation(UINTN raw,UINTN *offset,UINTN *total){
 if(!raw||!offset||!total)return EFI_INVALID_PARAMETER;
 if(raw>SIZE_MAX-7)return EFI_OUT_OF_RESOURCES;
 UINTN at=(raw+7)&~(UINTN)7;
 size_t n=raw/40u;
 if(n>(SIZE_MAX-at)/sizeof(struct bm_efi_index_entry))return EFI_OUT_OF_RESOURCES;
 *offset=at;*total=at+n*sizeof(struct bm_efi_index_entry);return EFI_SUCCESS;
}
EFI_STATUS styleos_exit_boot_services_census(struct efi_boot_services *, EFI_HANDLE,
                                     struct boot_info *,struct styleos_map_scratch *);
EFI_STATUS styleos_exit_boot_services_indexed(struct efi_boot_services *, EFI_HANDLE,
                                     struct boot_info *,struct styleos_map_scratch *);
/* On success, the map allocation remains live and its physical address is
 * handed to the kernel. No boot-service call is legal after this returns OK. */
EFI_STATUS styleos_exit_boot_services(struct efi_boot_services *, EFI_HANDLE,
                                     struct boot_info *);
#endif
