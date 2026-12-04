/* Exercise the exact installed UEFI reservation/admission functions with
 * firmware stubs. Never read or write the synthetic physical addresses,
 * and never execute s132_pool_start (requires privileged live CR3). */
#include "../boot/x86_64/physical_pool_132.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define P UINT64_C(4096)
#define BASE UINT64_C(0x100001000)
#define MIN_SIZE (UINT64_C(70)*1024*1024)
#define KEEP (UINT64_C(64)*1024*1024)
static uint64_t size;
static struct efi_memory_descriptor fw[5];
static size_t nr;
static unsigned allocations,alloc_buffers,free_buffers;
static uint64_t claimed;
static EFI_STATUS EFIAPI getmap(UINTN *n,struct efi_memory_descriptor *out,UINTN *key,UINTN *stride,uint32_t *version){
 *stride=sizeof fw[0];*version=1;*key=1;
 if(!out||*n<nr*sizeof fw[0]){*n=nr*sizeof fw[0];return EFI_BUFFER_TOO_SMALL;}
 *n=nr*sizeof fw[0];memcpy(out,fw,*n);return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI allocate_pool(uint32_t type,UINTN n,void **out){assert(type==2);++alloc_buffers;*out=malloc(n);return *out?EFI_SUCCESS:EFI_OUT_OF_RESOURCES;}
static EFI_STATUS EFIAPI free_pool(void *p){++free_buffers;free(p);return EFI_SUCCESS;}
static EFI_STATUS EFIAPI allocate_pages(uint32_t type,uint32_t mem,UINTN pages,uint64_t *a){
 assert(type==2&&mem==2&&pages==size/P&&(*a&(PG_LARGE_PAGE-1))==0);
 ++allocations;uint64_t end=BASE+fw[0].number_of_pages*P;
 assert(*a>=BASE&&*a+size<=end&&*a>BASE&&*a+size<end);
 claimed=*a;fw[0].number_of_pages=(claimed-BASE)/P;
 fw[nr++]=(struct efi_memory_descriptor){.type=2,.physical_start=claimed,.number_of_pages=pages,.attribute=8};
 fw[nr++]=(struct efi_memory_descriptor){.type=7,.physical_start=claimed+size,.number_of_pages=(end-claimed-size)/P,.attribute=8};
 return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI free_pages(uint64_t a,UINTN n){(void)a;(void)n;return EFI_ABORTED;}
void arch_puts(const char *s){(void)s;}
int main(int argc,char **argv){
 nr=3;uint64_t pages=65536;
 if(argc>1&&!strcmp(argv[1],"large"))pages=UINT64_C(16)*1024*1024*1024/P;
 if(argc>1&&!strcmp(argv[1],"fallback"))pages=80u*1024u*1024u/P;
 fw[0]=(struct efi_memory_descriptor){.type=7,.physical_start=BASE,.number_of_pages=pages,.attribute=8};
 size=pages*P>=MIN_SIZE+KEEP?(pages*P-KEEP)&~(PG_LARGE_PAGE-1):MIN_SIZE;
 fw[1]=(struct efi_memory_descriptor){.type=7,.physical_start=0x200000,.number_of_pages=1024,.attribute=8};
 fw[2]=(struct efi_memory_descriptor){.type=6,.physical_start=UINT64_C(0x800000000),.number_of_pages=131072,.attribute=UINT64_C(0x8000000000000008)};
 struct efi_boot_services bs={.allocate_pages=(void*)allocate_pages,.free_pages=(void*)free_pages,.get_memory_map=getmap,.allocate_pool=allocate_pool,.free_pool=free_pool};
 struct boot_range result={0};
 if(argc>1&&!strcmp(argv[1],"insufficient")){fw[0].number_of_pages=1024;assert(s132_pool_reserve(&bs)==EFI_OUT_OF_RESOURCES&&!allocations&&alloc_buffers==free_buffers);assert(s132_pool_admit(0,0,&result)&&!result.start&&!result.end);puts("PM132 installed reserve: insufficient RAM leaves no admitted pool PASS");return 0;}
 assert(s132_pool_reserve(&bs)==EFI_SUCCESS&&allocations==1&&alloc_buffers==1&&free_buffers==1);
 assert(claimed==((BASE+pages*P-size)&~(PG_LARGE_PAGE-1)));
 struct boot_memory_map map={.reserved={{claimed,claimed+size}},.nr_reserved=1};
 struct boot_info boot={.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof boot,.arch=STYLEOS_ARCH_X86_64,.platform=STYLEOS_PLATFORM_UEFI,.flags=STYLEOS_BOOT_EXITED_SERVICES,.memory_map=(uintptr_t)fw,.memory_map_size=nr*sizeof fw[0],.descriptor_size=sizeof fw[0],.descriptor_version=1};
 struct boot_memory_evidence e={.live={{0x100000,0x110000},{0x102000,0x104000},{0x104000,0x104100},{(uintptr_t)fw,(uintptr_t)fw+nr*sizeof fw[0]}},.workspace={0x105000,0x106000},.map=&map};
 fw[3].type=7;assert(!s132_pool_admit(&e,&boot,&result)&&!result.start);fw[3].type=2;
 fw[3].attribute|=UINT64_C(0x8000000000000000);assert(!s132_pool_admit(&e,&boot,&result));fw[3].attribute=8;
 map.candidates[0]=map.reserved[0];map.nr_candidates=1;assert(!s132_pool_admit(&e,&boot,&result));map.nr_candidates=0;
 assert(s132_pool_admit(&e,&boot,&result)&&result.start==claimed&&result.end==claimed+size);
 assert(!s132_pool_admit(&e,&boot,&result));
 printf("PM132 installed reserve: %llu MiB aligned firmware allocation, above-4-GiB, final-map ownership and refusals PASS\n",(unsigned long long)(size/1048576));return 0;
}
