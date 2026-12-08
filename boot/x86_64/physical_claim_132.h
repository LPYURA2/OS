#ifndef STYLEOS_PHYSICAL_CLAIM_132_H
#define STYLEOS_PHYSICAL_CLAIM_132_H
#include "efi.h"
#include <styleos/physical_memory_132.h>
#include <styleos/physical_mapping_132.h>
/* Exact pre-EBS firmware reservations, with caller-owned receipt storage.
 * Call on boot thread. Never pass a candidate range straight to PM132.
 * Caller chooses ranges from its current resource policy, retains enough
 * free firmware memory for EBS, and owns all buffer/control objects. */
struct pm132_claim { struct boot_range range; bool held; };
/* Fresh receipts (held=false). GetMemoryMap is called inside this function;
 * on EFI_BUFFER_TOO_SMALL *map_bytes reports required capacity. Allocation
 * failure rolls back prior successful claims, except any FreePages failure
 * which leaves a held receipt and returns EFI_ABORTED. Do not exit boot
 * services on any error or use a partial reservation. Unexpected address
 * on firmware success is a fatal unknown ownership condition: abort boot,
 * never free an unverified address. */
EFI_STATUS pm132_efi_claim(struct efi_boot_services *,struct pm132_claim *,size_t,
 void *map,UINTN *map_bytes);
EFI_STATUS pm132_efi_unclaim(struct efi_boot_services *,struct pm132_claim *,size_t);
/* After EBS: validate ALL receipts against final map and exact detached tree.
 * Carve ledger pages out of each reservation; no access to the actual pages
 * here. Caller must independently prove WB attributes and activate an audited
 * complete supervisor root before calling pm132_init on returned regions.
 * Does not transfer ownership of unreserved RAM or switch CR3. */
bool pm132_efi_regions(const struct boot_memory_evidence *,const struct boot_info *,
 const struct pm132_claim *,const struct pm132_mapping *,size_t,
 const struct pm132_tables *,struct pm132_region *);
/* Select an aligned span from fresh conventional WB descriptors and reserve
 * it via the exact claim path. No output except an actual held receipt. */
EFI_STATUS pm132_efi_claim_aligned(struct efi_boot_services *,struct pm132_claim *,uint64_t bytes,uint64_t alignment,void *,UINTN *);
/* Resource-derived reservation of one largest aligned conventional WB
 * extent, keeping an explicit firmware headroom in that descriptor.
 * The result still requires final-map proof and safe-root admission. */
EFI_STATUS pm132_efi_claim_largest(struct efi_boot_services *,struct pm132_claim *,uint64_t minimum,
 uint64_t alignment,uint64_t keep,void *,UINTN *);
/* Index storage belongs to the caller, is disjoint from the raw map and
 * receipt, and is rebuilt on every GetMemoryMap. keep=0 requests exact size. */
struct bm_efi_index_entry;
EFI_STATUS pm132_efi_claim_with_index(struct efi_boot_services *,struct pm132_claim *,uint64_t minimum,
 uint64_t alignment,uint64_t keep,void *,UINTN *,struct bm_efi_index_entry *,size_t);
/* Installed policy: retain one global aligned firmware reserve. Prefer one
 * contiguous low-address span; small eligible fragments remain claimable. */
EFI_STATUS pm132_efi_claim_global_with_index(struct efi_boot_services *,struct pm132_claim *,uint64_t minimum,
 uint64_t alignment,uint64_t keep,void *,UINTN *,struct bm_efi_index_entry *,size_t);
#endif
