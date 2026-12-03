#include "../boot/x86_64/physical_claim_132.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define P 4096u
static _Alignas(4096) unsigned char memory[771*P];
static _Alignas(4096) uint64_t tables[16][512];
static struct efi_memory_descriptor fw[3];
static unsigned allocations,frees,fail_at;
static bool fail_free,wrong_address;
static EFI_STATUS EFIAPI getmap(UINTN *n,struct efi_memory_descriptor *out,UINTN *key,UINTN *stride,uint32_t *version){
 if(*n<sizeof fw){*n=sizeof fw;return EFI_BUFFER_TOO_SMALL;}
 memcpy(out,fw,sizeof fw);*n=sizeof fw;*key=42;*stride=sizeof fw[0];*version=1;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI alloc(uint32_t type,uint32_t memory_type,UINTN pages,uint64_t *address){
 assert(type==2&&memory_type==EFI_LOADER_DATA);++allocations;if(allocations==fail_at)return EFI_OUT_OF_RESOURCES;
 if(wrong_address){*address+=P;return EFI_SUCCESS;}
 for(unsigned i=0;i<3;i++)if(fw[i].type==7&&fw[i].physical_start==*address&&fw[i].number_of_pages==pages){fw[i].type=2;return EFI_SUCCESS;}
 return EFI_OUT_OF_RESOURCES;
}
static EFI_STATUS EFIAPI release(uint64_t a,UINTN pages){++frees;if(fail_free)return EFI_DEVICE_ERROR;for(unsigned i=0;i<3;i++)if(fw[i].type==2&&fw[i].physical_start==a&&fw[i].number_of_pages==pages){fw[i].type=7;return EFI_SUCCESS;}return EFI_INVALID_PARAMETER;}
static void reset(void){fw[0]=(struct efi_memory_descriptor){.type=7,.physical_start=0x200000,.number_of_pages=258,.attribute=8};fw[1]=(struct efi_memory_descriptor){.type=7,.physical_start=UINT64_C(0x100000000),.number_of_pages=513,.attribute=8};fw[2]=(struct efi_memory_descriptor){.type=7,.physical_start=0x800000,.number_of_pages=5,.attribute=8};allocations=frees=fail_at=0;fail_free=wrong_address=false;}
int main(void){
 reset();struct efi_boot_services bs={.allocate_pages=(void*)alloc,.free_pages=(void*)release,.get_memory_map=getmap};
 struct pm132_claim aligned={0};struct efi_memory_descriptor alignmap[3];UINTN ac=sizeof alignmap;
 fw[1].number_of_pages=512;
 assert(pm132_efi_claim_aligned(&bs,&aligned,2u*1024u*1024u,2u*1024u*1024u,alignmap,&ac)==EFI_SUCCESS&&aligned.held&&aligned.range.start==UINT64_C(0x100000000));
 assert(pm132_efi_unclaim(&bs,&aligned,1)==EFI_SUCCESS&&!aligned.held);
 reset();fw[1].type=6;assert(pm132_efi_claim_aligned(&bs,&aligned,2u*1024u*1024u,2u*1024u*1024u,alignmap,&ac)==EFI_OUT_OF_RESOURCES&&!aligned.held&&!allocations);
 reset();assert(pm132_efi_claim_aligned(&bs,&aligned,4096,2u*1024u*1024u,alignmap,&ac)==EFI_INVALID_PARAMETER&&!allocations);
 assert(pm132_efi_claim_aligned(&bs,(struct pm132_claim*)alignmap,2u*1024u*1024u,2u*1024u*1024u,alignmap,&ac)==EFI_INVALID_PARAMETER);
 reset();fw[1].number_of_pages=512;fail_at=1;assert(pm132_efi_claim_aligned(&bs,&aligned,2u*1024u*1024u,2u*1024u*1024u,alignmap,&ac)==EFI_OUT_OF_RESOURCES&&!aligned.held&&allocations==1);
 reset();puts("PM132 aligned firmware selection, unavailable range, invalid size, alias, failed reservation PASS");
 struct pm132_claim claims[]={{{0x200000,0x200000+258*P},false},{{UINT64_C(0x100000000),UINT64_C(0x100000000)+513*P},false}};
 struct efi_memory_descriptor snapshot[3];UINTN n=sizeof snapshot-1;
 assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_BUFFER_TOO_SMALL&&n==sizeof snapshot&&!allocations);
 fw[1].type=6;assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_INVALID_PARAMETER&&!allocations);fw[1].type=7;
 fw[1].attribute=UINT64_C(0x8000000000000008);assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_INVALID_PARAMETER&&!allocations);fw[1].attribute=8;
 fw[2].physical_start=fw[0].physical_start;assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_INVALID_PARAMETER&&!allocations);reset();
 fail_at=2;assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_OUT_OF_RESOURCES&&!claims[0].held&&!claims[1].held&&allocations==2&&frees==1&&fw[0].type==7);reset();
 fail_at=2;fail_free=true;assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_ABORTED&&claims[0].held&&!claims[1].held);fail_free=false;assert(pm132_efi_unclaim(&bs,claims,2)==EFI_SUCCESS&&!claims[0].held);reset();
 wrong_address=true;assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_ABORTED&&!claims[0].held&&!frees);reset();
 assert(pm132_efi_claim(&bs,claims,2,snapshot,&n)==EFI_SUCCESS&&claims[0].held&&claims[1].held&&fw[0].type==2&&fw[1].type==2);
 /* Simulated final post-EBS map, not the pre-allocation snapshot. */
 struct boot_memory_map map={.reserved={claims[0].range,claims[1].range},.nr_reserved=2,.ram={{0x800000,0x805000}},.nr_ram=1};
 struct boot_info boot={.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof boot,.arch=STYLEOS_ARCH_X86_64,.platform=STYLEOS_PLATFORM_UEFI,.flags=STYLEOS_BOOT_EXITED_SERVICES,.memory_map=(uintptr_t)fw,.memory_map_size=sizeof fw,.descriptor_size=sizeof fw[0],.descriptor_version=1};
 struct boot_memory_evidence ev={.live={{0x100000,0x110000},{0x102000,0x104000},{0x104000,0x104100},{(uintptr_t)fw,(uintptr_t)fw+sizeof fw}},.workspace={0x105000,0x106000},.map=&map};
 struct pm132_mapping m[]={{(uintptr_t)memory,claims[0].range.start,258*P},{(uintptr_t)memory+258*P,claims[1].range.start,513*P}};
 struct pm132_tables t={tables,0x600000,16,0,48,false};assert(pm132_map_build(&t,m,2));
 struct pm132_region regions[2];memset(regions,0xa5,sizeof regions);struct pm132_region saved[2];memcpy(saved,regions,sizeof saved);
 claims[1].held=false;assert(!pm132_efi_regions(&ev,&boot,claims,m,2,&t,regions)&&!memcmp(saved,regions,sizeof saved));claims[1].held=true;
 fw[1].type=7;assert(!pm132_efi_regions(&ev,&boot,claims,m,2,&t,regions)&&!memcmp(saved,regions,sizeof saved));fw[1].type=2;
 uint64_t old=tables[0][0];tables[0][0]|=4;assert(!pm132_efi_regions(&ev,&boot,claims,m,2,&t,regions));tables[0][0]=old;
 assert(pm132_efi_regions(&ev,&boot,claims,m,2,&t,regions));
 assert(regions[0].pages==256&&regions[1].pages==511&&regions[0].ledger_bytes==2*P&&regions[1].ledger_bytes==2*P);
 /* Use real host memory as independently provided mappings. No CR3 switch. */
 struct pm132 pool={0};assert(pm132_init(&pool,regions,2));struct pm132_stats stats;assert(pm132_stats(&pool,&stats)&&stats.total==767&&stats.free==767);
 struct pm132_lease a,b;assert(pm132_acquire(&pool,1,256,&a)&&pm132_acquire(&pool,2,511,&b)&&a.pa==regions[0].pa&&b.pa==regions[1].pa);
 assert(pm132_stats(&pool,&stats)&&stats.used==767&&stats.free==0);assert(pm132_release(&pool,1,a)&&pm132_release(&pool,2,b));
 assert(pm132_stats(&pool,&stats)&&stats.free==767);
 puts("PM132 CLAIM: exact firmware reservation calls, rollback, final-map and mapping proof, 767 usable pages after metadata PASS");return 0;
}
