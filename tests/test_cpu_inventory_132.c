#include "cpu_inventory_132.h"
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
int main(void){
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
    puts("CPU132 firmware inventory: 1/8/512/4096 logical processors, disabled CPUs, topology, malformed/refusal and allocation lifecycle PASS");
    return 0;
}
