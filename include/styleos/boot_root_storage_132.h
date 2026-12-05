#ifndef STYLEOS_BOOT_ROOT_STORAGE_132_H
#define STYLEOS_BOOT_ROOT_STORAGE_132_H
#include <styleos/paging.h>
/* Exact disjoint slices of one already owned firmware reservation. No writes
 * or grants: caller proves final-map ownership and inherited WB identity. */
struct pm132_boot_layout { struct boot_range usable, apic, desktop; };
static inline bool pm132_boot_layout(struct boot_range claim,size_t apic,size_t desktop,
    uint64_t minimum_usable_pages,struct pm132_boot_layout *out){
    if(!out||!claim.start||claim.start>=claim.end||((claim.start|claim.end)&(PG_PAGE-1))||
       !apic||!desktop||!minimum_usable_pages||apic>UINT64_MAX/PG_PAGE||desktop>UINT64_MAX/PG_PAGE)return false;
    uint64_t pages=(claim.end-claim.start)/PG_PAGE;
    if(apic>=pages||desktop>=pages-apic||minimum_usable_pages>pages-apic-desktop)return false;
    uint64_t split=claim.end-(uint64_t)desktop*PG_PAGE,first=split-(uint64_t)apic*PG_PAGE;
    *out=(struct pm132_boot_layout){{claim.start,first},{first,split},{split,claim.end}};
    return true;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Serialized boot only; preview may be repeated before final commit. The
 * original reservation remains mapped, but both table slices are excluded
 * from PM132 allocation permanently. No live CR3 may be returned to PM132. */
bool s132_pool_boot_layout(struct pg_experiment *,size_t,size_t,bool,struct pm132_boot_layout *);
bool s132_pool_boot_layout_get(struct pm132_boot_layout *);
#endif
#endif
