#ifndef STYLEOS_CPU_INVENTORY_132_H
#define STYLEOS_CPU_INVENTORY_132_H
#include "efi.h"
#include <styleos/cpu_inventory_132.h>
/* Read-only PI MP Services observation before EBS. Only these first two
 * protocol functions are accessible; there is no AP startup operation here.
 * Legacy location fields describe firmware-reported package/core/thread IDs.
 * The trailing 24 bytes accommodate the extended EFI information structure;
 * no extended-location flag is requested. */
struct cpu132_info {
    uint64_t id;
    uint32_t flags, package, core, thread;
    uint32_t extended[6];
};
struct cpu132_mp;
struct cpu132_mp {
    EFI_STATUS (EFIAPI *number)(struct cpu132_mp *,UINTN *,UINTN *);
    EFI_STATUS (EFIAPI *info)(struct cpu132_mp *,UINTN,struct cpu132_info *);
};
struct cpu132_services {
    struct efi_boot_services prefix;
    void *other[10];
    EFI_STATUS (EFIAPI *locate)(struct efi_guid *,void *,void **);
};
_Static_assert(offsetof(struct cpu132_services,locate)==320,"UEFI LocateProtocol offset");
_Static_assert(sizeof(struct cpu132_info)==48 && offsetof(struct cpu132_info,package)==12,"PI processor info layout");
/* Sorting is bounded by the reported count, not a built-in CPU array. */
static inline bool cpu132_less(const struct cpu132_info *a,const struct cpu132_info *b,bool location){
    if(location){
        if(a->package!=b->package)return a->package<b->package;
        if(a->core!=b->core)return a->core<b->core;
        if(a->thread!=b->thread)return a->thread<b->thread;
    }
    return a->id<b->id;
}
static inline void cpu132_sift(struct cpu132_info *v,size_t n,size_t root,bool location){
    while(root<n/2){
        size_t child=root*2+1;
        if(child+1<n&&cpu132_less(&v[child],&v[child+1],location))++child;
        if(!cpu132_less(&v[root],&v[child],location))break;
        struct cpu132_info tmp=v[root];v[root]=v[child];v[child]=tmp;root=child;
    }
}
static inline void cpu132_sort(struct cpu132_info *v,size_t n,bool location){
    for(size_t i=n/2;i>0;--i)cpu132_sift(v,n,i-1,location);
    for(size_t i=n;i>1;--i){struct cpu132_info tmp=v[0];v[0]=v[i-1];v[i-1]=tmp;cpu132_sift(v,i-1,0,location);}
}
static inline EFI_STATUS cpu132_read(struct efi_boot_services *bs,struct cpu132_summary *out){
    struct efi_guid guid={0x3fdda605,0xa76e,0x4f46,{0xad,0x29,0x12,0xf4,0x53,0x1b,0x3d,0x08}};
    if(!out)return EFI_INVALID_PARAMETER;
    if(!bs||bs->hdr.header_size<sizeof(struct cpu132_services)||!bs->allocate_pool||!bs->free_pool)return EFI_UNSUPPORTED;
    const struct cpu132_services *ext=(const void*)bs;
    void *interface=0;
    if(!ext->locate)return EFI_UNSUPPORTED;
    EFI_STATUS rc=ext->locate(&guid,0,&interface);
    if(rc!=EFI_SUCCESS)return rc;
    struct cpu132_mp *mp=interface;
    if(!mp||!mp->number||!mp->info)return EFI_INVALID_PARAMETER;
    struct cpu132_summary s={0};
    rc=mp->number(mp,&s.present,&s.enabled);
    if(rc!=EFI_SUCCESS)return rc;
    /* Bit 24 in the legacy PI processor number selects extended topology.
     * Do not pass an ambiguous handle, or overflow the requested allocation. */
    if(!s.present||!s.enabled||s.enabled>s.present||s.present>(UINT64_C(1)<<24)||s.present>SIZE_MAX/sizeof(struct cpu132_info))return EFI_INVALID_PARAMETER;
    size_t bytes=(size_t)s.present*sizeof(struct cpu132_info);
    void *storage=0;
    rc=bs->allocate_pool(EFI_LOADER_DATA,bytes,&storage);
    if(rc!=EFI_SUCCESS)return rc;
    if(!storage)return EFI_OUT_OF_RESOURCES;
    struct cpu132_info *v=storage;
    UINTN enabled=0,bsp=0,again=0,again_enabled=0;
    if((uintptr_t)v%_Alignof(struct cpu132_info)||bytes>UINTPTR_MAX-(uintptr_t)v){rc=EFI_INVALID_PARAMETER;goto done;}
    for(size_t i=0;i<s.present;++i){
        v[i]=(struct cpu132_info){0};
        rc=mp->info(mp,i,&v[i]);
        if(rc!=EFI_SUCCESS)goto done;
        if((v[i].flags&~7u)||((v[i].flags&1u)&&!(v[i].flags&2u))){rc=EFI_INVALID_PARAMETER;goto done;}
        if(v[i].flags&1u){++bsp;s.bsp_id=v[i].id;}
        if(v[i].flags&2u){++enabled;if(v[i].flags&4u)++s.healthy_enabled;}
    }
    if(bsp!=1||enabled!=s.enabled){rc=EFI_INVALID_PARAMETER;goto done;}
    cpu132_sort(v,(size_t)s.present,false);
    for(size_t i=1;i<s.present;++i)if(v[i].id==v[i-1].id){rc=EFI_INVALID_PARAMETER;goto done;}
    cpu132_sort(v,(size_t)s.present,true);
    /* Count enabled cores/packages only. Disabled entries are not schedulable.
     * Duplicate enabled coordinates are inconsistent, not additional threads. */
    const struct cpu132_info *last=0;
    for(size_t i=0;i<s.present;++i)if(v[i].flags&2u){
        if(!last||last->package!=v[i].package){++s.packages;++s.cores;}
        else if(last->core!=v[i].core)++s.cores;
        else if(last->thread==v[i].thread){rc=EFI_INVALID_PARAMETER;goto done;}
        last=&v[i];
    }
    rc=mp->number(mp,&again,&again_enabled);
    if(rc==EFI_SUCCESS&&(again!=s.present||again_enabled!=s.enabled))rc=EFI_ABORTED;
done:
    /* Do not retain boot-service pointers or the temporary allocation. */
    if(bs->free_pool(storage)!=EFI_SUCCESS)return EFI_ABORTED;
    if(rc==EFI_SUCCESS)*out=s;
    return rc;
}
#endif
