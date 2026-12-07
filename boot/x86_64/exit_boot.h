#ifndef STYLEOS_EXIT_BOOT_H
#define STYLEOS_EXIT_BOOT_H
#include "efi.h"
#include <styleos/boot_info.h>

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

/* On success, the map allocation remains live and its physical address is
 * handed to the kernel. No boot-service call is legal after this returns OK. */
EFI_STATUS styleos_exit_boot_services(struct efi_boot_services *, EFI_HANDLE,
                                     struct boot_info *);
#endif
