#include "cpu_inventory_132.h"
#include <styleos/native_ap_132.h>
#include "acpi_madt_span_132.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static UINTN count,enabled,queries;
static unsigned scenario,allocated,freed;
static EFI_STATUS EFIAPI number(struct cpu132_mp *mp,UINTN *n,UINTN *e){
    (void)mp;*n=count;*e=enabled;
    if(++queries==2&&scenario==7)++*e;
    return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI info(struct cpu132_mp *mp,UINTN i,struct cpu132_info *v){
    (void)mp;assert(i<count);
    if(scenario==5&&i==count-1)return EFI_DEVICE_ERROR;
    UINTN j=count-1-i;
    *v=(struct cpu132_info){.id=j*7+1,.flags=(j==0?1u:0u)|(j<enabled?6u:4u),.package=j/16,.core=(j/2)%8,.thread=j%2};
    if(scenario==1&&i==0)v->id=1;
    if(scenario==2&&i==count-1)v->flags=1;
    if(scenario==3&&i==0)v->flags|=1;
    if(scenario==4&&i==count-1)v->flags|=8;
    if(scenario==8&&i==count-2)v->thread=0;
    return EFI_SUCCESS;
}
static struct cpu132_mp mp={number,info};
static EFI_STATUS EFIAPI locate(struct efi_guid *g,void *registration,void **out){
    assert(g->a==0x3fdda605&&!registration);if(scenario==9)return EFI_UNSUPPORTED;
    *out=&mp;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI alloc(uint32_t type,UINTN bytes,void **out){
    assert(type==EFI_LOADER_DATA&&bytes==count*sizeof(struct cpu132_info));
    if(scenario==6)return EFI_OUT_OF_RESOURCES;
    *out=malloc(bytes);assert(*out);++allocated;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI release(void *p){++freed;free(p);return scenario==10?EFI_DEVICE_ERROR:EFI_SUCCESS;}
static void le32_put(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void madt_checksum(uint8_t *p,size_t n){p[9]=0;unsigned sum=0;for(size_t i=0;i<n;i++)sum+=p[i];p[9]=(uint8_t)(0u-sum);}
static void matching_tests(struct cpu132_services *s){
    const size_t ncpu=4096,n=44+12+8+16*(ncpu-1);
    uint8_t *m=calloc(n,1);assert(m);
    memcpy(m,"APIC",4);le32_put(m+4,(uint32_t)n);le32_put(m+36,0xfee00000);
    m[44]=1;m[45]=12;m[46]=2;le32_put(m+48,0xfec00000);
    /* Sparse, reversed x2APIC IDs with one legacy xAPIC BSP. */
    for(size_t i=0;i<ncpu-1;i++){
        uint8_t *e=m+56+i*16;e[0]=9;e[1]=16;
        le32_put(e+4,(uint32_t)((ncpu-1-i)*7+1));le32_put(e+8,i?1:2);
        le32_put(e+12,(uint32_t)(ncpu-1-i));
    }
    uint8_t *bsp=m+n-8;bsp[0]=0;bsp[1]=8;bsp[3]=1;le32_put(bsp+4,1);
    madt_checksum(m,n);count=ncpu;enabled=ncpu-1;queries=0;scenario=0;
    struct acpi806_topology t={0};
    assert(!acpi806_madt(m,n,&t)&&acpi806_madt_full(m,n,&t)&&t.enabled_lapics==enabled);
    struct cpu132_summary out={0};enum cpu132_match match=CPU132_UNKNOWN;
    assert(cpu132_read_checked(&s->prefix,&out,m,n,&match)==EFI_SUCCESS&&match==CPU132_EXACT&&out.enabled==enabled);
    struct cpu132_info *roster=0;queries=0;
    assert(cpu132_read_retained(&s->prefix,&out,m,n,&match,&roster)==EFI_SUCCESS&&match==CPU132_EXACT&&roster);
    assert(allocated==freed+1);
    for(size_t i=0;i<ncpu;i++)assert(roster[i].id==i*7+1&&!!(roster[i].flags&2u)==(i<enabled));
    assert(s->prefix.free_pool(roster)==EFI_SUCCESS);roster=0;
    queries=0;assert(cpu132_read_retained(&s->prefix,&out,0,0,&match,&roster)==EFI_SUCCESS&&match==CPU132_UNKNOWN&&!roster);
    /* Equal count, wrong ID; duplicated ID; disabled CPU substituted for an
     * enabled one; invalid checksum and malformed entry all fail closed. */
    uint8_t *first=m+72;uint32_t original=(uint32_t)((ncpu-2)*7+1);
    const uint32_t bad[]={0xf1234567u,1,(uint32_t)((ncpu-1)*7+1)};
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++){
        le32_put(first+4,bad[i]);madt_checksum(m,n);queries=0;
        assert(cpu132_read_retained(&s->prefix,&out,m,n,&match,&roster)==EFI_SUCCESS&&match==CPU132_CONFLICT&&!roster);
    }
    le32_put(first+4,original);madt_checksum(m,n);m[9]^=1;queries=0;
    assert(cpu132_read_checked(&s->prefix,&out,m,n,&match)==EFI_SUCCESS&&match==CPU132_CONFLICT);
    first[1]=15;madt_checksum(m,n);queries=0;
    assert(cpu132_read_checked(&s->prefix,&out,m,n,&match)==EFI_SUCCESS&&match==CPU132_CONFLICT);
    free(m);assert(allocated==freed);
    puts("CPU132 exact MADT/MP enabled identity reconciliation: 4096 sparse logical CPUs, >4 KiB MADT, disabled and conflicting IDs PASS");
}
static unsigned span_case,span_allocs,span_frees,span_gets;
static EFI_STATUS EFIAPI span_map(UINTN *n,struct efi_memory_descriptor *d,UINTN *key,UINTN *stride,uint32_t *version){
    ++span_gets;*stride=40;*version=1;*key=1;
    if(!d){*n=80;return EFI_BUFFER_TOO_SMALL;}
    if(span_case==5&&span_gets==2){*n=800;return EFI_BUFFER_TOO_SMALL;}
    assert(*n>=80);*n=80;
    d[0]=(struct efi_memory_descriptor){.type=10,.physical_start=0x3000,.number_of_pages=2};
    d[1]=(struct efi_memory_descriptor){.type=9,.physical_start=0x1000,.number_of_pages=2};
    if(span_case==1)d[0].type=7;
    if(span_case==2)d[0].physical_start=0x4000;
    if(span_case==3)d[0].physical_start=0x2000;
    if(span_case==4)*version=2;
    return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI span_alloc(uint32_t type,UINTN n,void **out){
    assert(type==EFI_LOADER_DATA);*out=malloc(n);assert(*out);++span_allocs;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI span_free(void *p){free(p);++span_frees;return span_case==6?EFI_DEVICE_ERROR:EFI_SUCCESS;}
static void span_tests(void){
    struct efi_boot_services s={.get_memory_map=span_map,.allocate_pool=span_alloc,.free_pool=span_free};
    for(span_case=0;span_case<=6;span_case++){
        span_gets=0;
        assert(acpi132_madt_span(&s,(const uint8_t*)(uintptr_t)0x1800,0x3000)==(span_case==0||span_case==5));
        assert(span_allocs==span_frees);
    }
    assert(!acpi132_madt_span(&s,(const uint8_t*)(uintptr_t)(UINTPTR_MAX-10),20));
    puts("CPU132 MADT large-span firmware proof: unordered adjacent ACPI regions, growth, holes/overlap/type/version/free refusal PASS");
}
static void exclusive_supervisor_tests(void){
 const size_t counts[]={1,2,8,64,254};
 for(size_t i=0;i<sizeof counts/sizeof *counts;i++){
  const size_t n=counts[i];
  assert(s132_ap_exclusive_evidence(n,n,7,7,0x1000,0x1000,true));
  assert(!s132_ap_exclusive_evidence(n,n-1,7,7,0x1000,0x1000,true));
  assert(!s132_ap_exclusive_evidence(n,n,7,9,0x1000,0x1000,true));
  assert(!s132_ap_exclusive_evidence(n,n,7,7,0x2000,0x1000,true));
  assert(!s132_ap_exclusive_evidence(n,n,7,7,0x1000,0x1000,false));
 }
 assert(!s132_ap_exclusive_evidence(0,0,0,0,0x1000,0x1000,true));
 assert(!s132_ap_exclusive_evidence(1,1,0,0,0,0,true));
 puts("PM132 exclusive supervisor: parked roster, BSP identity, safe root and IF evidence PASS");
}
int main(void){
    exclusive_supervisor_tests();
    struct cpu132_services s={0};s.prefix.hdr.header_size=sizeof s;s.prefix.allocate_pool=alloc;s.prefix.free_pool=release;s.locate=locate;
    const UINTN sizes[]={1,8,512,4096};
    for(size_t i=0;i<sizeof sizes/sizeof *sizes;++i){
        count=sizes[i];enabled=count==1?1:count-1;queries=0;
        struct cpu132_summary out={0};assert(cpu132_read(&s.prefix,&out)==EFI_SUCCESS);
        assert(out.present==count&&out.enabled==enabled&&out.healthy_enabled==enabled&&out.bsp_id==1);
        assert(out.cores==(enabled+1)/2&&out.packages==(enabled+15)/16);
    }
    count=8;enabled=8;
    for(scenario=1;scenario<=10;++scenario){
        queries=0;struct cpu132_summary out={.present=123};
        assert(cpu132_read(&s.prefix,&out)!=EFI_SUCCESS&&out.present==123&&allocated==freed);
    }
    scenario=0;queries=0;enabled=count+1;
    struct cpu132_summary out={0};assert(cpu132_read(&s.prefix,&out)==EFI_INVALID_PARAMETER);
    enabled=1;count=(UINT64_C(1)<<24)+1;assert(cpu132_read(&s.prefix,&out)==EFI_INVALID_PARAMETER);
    s.prefix.hdr.header_size=sizeof s.prefix;assert(cpu132_read(&s.prefix,&out)==EFI_UNSUPPORTED);
    assert(allocated==freed);
    s.prefix.hdr.header_size=sizeof s;matching_tests(&s);span_tests();
    puts("CPU132 firmware inventory: 1/8/512/4096 logical processors, disabled CPUs, topology, malformed/refusal and allocation lifecycle PASS");
    return 0;
}
