#define _GNU_SOURCE
#include "efi.h"
#include <styleos/acpi_madt_806.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
void acpi806_capture_source(const struct efi_system_table *,const uint8_t **,size_t *);
void acpi806_capture(const struct efi_system_table *);
struct config {struct efi_guid guid;void *address;};
static uint8_t *area;
static unsigned scenario,allocs,frees,queries;
static EFI_STATUS EFIAPI map(UINTN *n,struct efi_memory_descriptor *d,UINTN *key,UINTN *stride,uint32_t *version){
    ++queries;*stride=40;*version=1;*key=1;
    if(!d){*n=40;return EFI_BUFFER_TOO_SMALL;}
    if(scenario==1&&queries==2){*n=800;return EFI_BUFFER_TOO_SMALL;}
    assert(*n>=40);*n=40;
    *d=(struct efi_memory_descriptor){.type=scenario==2?7:9,.physical_start=(uintptr_t)area,.number_of_pages=16};return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI alloc(uint32_t type,UINTN n,void **out){
    assert(type==EFI_LOADER_DATA);
    if(scenario==3&&allocs==frees&&queries>=2&&n==513*8)return EFI_OUT_OF_RESOURCES;
    *out=malloc(n);assert(*out);++allocs;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI release(void *p){free(p);++frees;return scenario==4&&frees==2?EFI_DEVICE_ERROR:EFI_SUCCESS;}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void put64(uint8_t *p,uint64_t v){put32(p,(uint32_t)v);put32(p+4,(uint32_t)(v>>32));}
static void sum(uint8_t *p,size_t n,size_t pos){p[pos]=0;unsigned v=0;for(size_t i=0;i<n;i++)v+=p[i];p[pos]=(uint8_t)(0-v);}
int main(void){
    area=mmap(0,16*4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);assert(area!=MAP_FAILED);
    uint8_t *xsdt=area,*madt=area+8192+512*64,rsdp[36]={0};
    memcpy(rsdp,"RSD PTR ",8);rsdp[15]=2;put32(rsdp+20,36);put64(rsdp+24,(uintptr_t)xsdt);sum(rsdp,20,8);sum(rsdp,36,32);
    memcpy(xsdt,"XSDT",4);put32(xsdt+4,36+513*8);
    for(size_t i=0;i<513;i++)put64(xsdt+36+8*i,(uintptr_t)(area+8192+(512-i)*64));
    sum(xsdt,36+513*8,9);
    memcpy(madt,"APIC",4);put32(madt+4,64);put32(madt+36,0xfee00000);madt[44]=0;madt[45]=8;put32(madt+48,1);madt[52]=1;madt[53]=12;madt[54]=2;put32(madt+56,0xfec00000);sum(madt,64,9);
    struct config cfg[300]={0};cfg[299]=(struct config){{0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}},rsdp};
    struct efi_boot_services bs={.get_memory_map=map,.allocate_pool=alloc,.free_pool=release};
    struct efi_system_table st={.boot_services=&bs,.configuration_table=cfg,.number_of_table_entries=300};
    struct acpi806_topology t={0};acpi806_capture(&st);assert(!acpi806_copy_capture(&t));
    for(scenario=0;scenario<5;scenario++){
        allocs=frees=queries=0;const uint8_t *source=(void*)1;size_t bytes=99;
        acpi806_capture_source(&st,&source,&bytes);
        if(scenario<2){assert(source==madt&&bytes==64&&acpi806_copy_capture(&t)&&t.root_entries==513&&t.enabled_lapics==1);}
        else assert(!source&&!bytes&&!acpi806_copy_capture(&t));
        assert(allocs==frees);
    }
    scenario=0;allocs=frees=queries=0;cfg[0]=cfg[299];
    const uint8_t *source=0;size_t bytes=0;acpi806_capture_source(&st,&source,&bytes);assert(!source&&!bytes&&!allocs&&!acpi806_copy_capture(&t));cfg[0]=(struct config){0};
    put64(xsdt+44,(uintptr_t)madt);sum(xsdt,36+513*8,9);acpi806_capture_source(&st,&source,&bytes);assert(!source&&!bytes&&allocs==frees&&!acpi806_copy_capture(&t));
    assert(!munmap(area,16*4096));puts("ACPI132 installed capture: 300 EFI config entries, 513 XSDT entries, growth/ownership/allocation/free/duplicate refusal PASS");
}
