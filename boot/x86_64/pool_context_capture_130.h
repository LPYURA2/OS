#ifndef STYLEOS_POOL_CONTEXT_CAPTURE_130_H
#define STYLEOS_POOL_CONTEXT_CAPTURE_130_H
#include "efi.h"
#include <styleos/pool_boot_context_130.h>
/* Pre-EBS only. Copies a unique table from the actual loaded-image
 * parent. Legacy trial context and single-pool context cannot coexist. */
bool pg130_capture(const struct efi_system_table *,const struct efi_loaded_image *);
#endif
