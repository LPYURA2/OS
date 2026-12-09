#include <styleos/native_app_image_75.h>
static uint16_t u16(const uint8_t *p){return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
static uint32_t u32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|
 (uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t u64(const uint8_t *p){return (uint64_t)u32(p)|((uint64_t)u32(p+4)<<32);}
static bool span(const void *p,size_t n){return p&&n&&n<=UINTPTR_MAX-(uintptr_t)p;}
static bool apart(const void *a,size_t n,const void *b,size_t m){
 return span(a,n)&&span(b,m)&&((uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a);
}
struct segment {uint32_t offset,file,pages;uint64_t mem;};
static enum nte_status segment(const uint8_t *ph,size_t bytes,uint64_t floor,
 uint64_t va,unsigned flags,unsigned max,struct segment *out){
 const uint64_t off=u64(ph+8),file=u64(ph+32),mem=u64(ph+40);
 if(u32(ph)!=1||u32(ph+4)!=flags||u64(ph+16)!=va||u64(ph+48)!=NTE_PAGE||
    !mem||mem>(uint64_t)max*NTE_PAGE||file>mem||(flags==5&&!file))return NTE_RIGHTS;
 if(off<floor||off>bytes||file>bytes-off||(off&(NTE_PAGE-1u)))return NTE_BOUNDS;
 *out=(struct segment){.offset=(uint32_t)off,.file=(uint32_t)file,.mem=mem,
                        .pages=(uint32_t)((mem+NTE_PAGE-1u)/NTE_PAGE)};
 return NTE_OK;
}
enum nte_status nai75_inspect(const uint8_t *elf,size_t bytes,const uint8_t hash[32],
 unsigned stack,struct nai75_layout *out){
 if(bytes<176||!styleos_elf_size_valid(bytes)||
#ifndef STYLEOS_PM132_NATIVE_EXECUTOR
    !stack||stack>STYLEOS_RUNTIME_STACK_PAGES||
#endif
    !span(elf,bytes)||!span(hash,32)||!out||
    (uintptr_t)out%_Alignof(struct nai75_layout)||
    !apart(out,sizeof *out,elf,bytes)||!apart(out,sizeof *out,hash,32))return NTE_ARGUMENT;
 if(elf[0]!=127||elf[1]!='E'||elf[2]!='L'||elf[3]!='F'||elf[4]!=2||elf[5]!=1||
    elf[6]!=1||u16(elf+16)!=2||u16(elf+18)!=62||u32(elf+20)!=1||
    u16(elf+52)!=64||u16(elf+54)!=56)return NTE_FORMAT;
 const bool vm2=elf[7]==NAI75_VM2_OSABI&&elf[8]==NAI75_VM2_ABIVERSION;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(elf[7]==NAI75_VM2_OSABI&&!vm2)return NTE_FORMAT;
#else
 if(elf[7]==NAI75_VM2_OSABI)return NTE_FORMAT;
#endif
 const unsigned stack_max=vm2?UINT32_MAX:STYLEOS_RUNTIME_STACK_PAGES;
 if(stack>stack_max)return NTE_ARGUMENT;
 unsigned headers=u16(elf+56);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(headers!=2&&headers!=3)return NTE_FORMAT;
#else
 if(headers!=2)return NTE_FORMAT;
#endif
 uint64_t phoff=u64(elf+32),entry=u64(elf+24),header_bytes=(uint64_t)headers*56;
 if(phoff<64||phoff>bytes||bytes-phoff<header_bytes)return NTE_BOUNDS;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(headers==3){
  const uint8_t *ph=elf+(size_t)phoff+112;
  uint64_t requested=u64(ph+40);
  /* Optional final non-executable PT_GNU_STACK, no file payload. */
  if(u32(ph)!=0x6474e551u||u32(ph+4)!=6||u64(ph+8)||u64(ph+16)||u64(ph+24)||u64(ph+32)||
     !requested||requested>(uint64_t)stack_max*NTE_PAGE||u64(ph+48)!=NTE_PAGE)return NTE_RIGHTS;
  unsigned pages=(unsigned)((requested+NTE_PAGE-1)/NTE_PAGE);
  if(stack&&stack!=pages)return NTE_RIGHTS;
  stack=pages;
 }
 if(!stack)stack=STYLEOS_RUNTIME_DEFAULT_STACK_PAGES;
#endif
 const uint64_t cv=vm2?u64(elf+(size_t)phoff+16):NTE_USER_CODE_VA;
 const uint64_t dv=vm2?u64(elf+(size_t)phoff+56+16):NAI75_DATA_VA;
 struct segment code,data;
 enum nte_status st=segment(elf+(size_t)phoff,bytes,phoff+header_bytes,
  cv,5,vm2?UINT32_MAX:STYLEOS_RUNTIME_CODE_PAGES,&code);
 if(st!=NTE_OK)return st;
 st=segment(elf+(size_t)phoff+56,bytes,phoff+header_bytes,
  dv,6,vm2?UINT32_MAX:STYLEOS_RUNTIME_DATA_PAGES,&data);
 if(st!=NTE_OK)return st;
 if(entry<cv||entry-cv>=code.file)return NTE_RIGHTS;
 const uint64_t sv=vm2?S846_USER_END-S846_PAGE-(uint64_t)stack*NTE_PAGE:0;
 struct s846_extent e={.code=code.pages,.data=data.pages,.stack=stack,.code_va=vm2?cv:0,.data_va=vm2?dv:0,.stack_va=sv};
 if(!s846_extent_valid(e))return NTE_RIGHTS;
 /* Canonical ordered file extents; no header alias, shared payload, or
  * overlapping segment bytes, including the empty BSS-only data case. */
 if(data.offset<(uint64_t)code.offset+code.file)return NTE_BOUNDS;
 uint8_t actual[32];nte_sha256(elf,bytes,actual);
 unsigned diff=0;for(unsigned i=0;i<32;++i)diff|=actual[i]^hash[i];
 if(diff)return NTE_HASH;
 *out=(struct nai75_layout){.entry=entry,.code_pages=code.pages,.data_pages=data.pages,.stack_pages=stack,
  .total_pages=code.pages+data.pages+stack,.code_offset=code.offset,.code_file=code.file,.code_mem=code.mem,
  .data_offset=data.offset,.data_file=data.file,.data_mem=data.mem,.code_va=e.code_va,.data_va=e.data_va,.stack_va=e.stack_va};
 return NTE_OK;
}
static void stage_bytes(volatile uint8_t *dst,const uint8_t *elf,struct nai75_layout plan){
 for(size_t i=0;i<(size_t)plan.total_pages*NTE_PAGE;++i)dst[i]=0;
 for(size_t i=0;i<plan.code_file;++i)dst[i]=elf[plan.code_offset+i];
 size_t data_start=(size_t)plan.code_pages*NTE_PAGE;
 for(size_t i=0;i<plan.data_file;++i)dst[data_start+i]=elf[plan.data_offset+i];
}
enum nte_status nai75_stage(const struct s844_arena *arena,struct s844_lease lease,
 const uint8_t *elf,size_t bytes,const uint8_t hash[32],unsigned stack,struct nai75_layout *out){
 if(!arena||!out||(uintptr_t)out%_Alignof(struct nai75_layout)||
    !s844_lease_live(arena,lease))return NTE_ARGUMENT;
 const void *memory=(const void *)(uintptr_t)arena->base;
 const void *ptr[]={arena,memory,elf,hash,out};
 const size_t size[]={sizeof *arena,S844_BYTES,bytes,32,sizeof *out};
 for(unsigned i=0;i<5;++i)for(unsigned j=0;j<i;++j)
  if(!apart(ptr[i],size[i],ptr[j],size[j]))return NTE_ARGUMENT;
 struct nai75_layout plan;
 enum nte_status st=nai75_inspect(elf,bytes,hash,stack,&plan);
 if(st!=NTE_OK)return st;
 if(s846_explicit(nai75_extent(&plan))||lease.pages!=plan.total_pages)return NTE_BOUNDS;
 /* All refusal points precede any detached lease writes. Exact live lease
  * is independently established; publishing a PID/CR3 is out of scope. */
 stage_bytes((void *)(uintptr_t)lease.pa,elf,plan);
 *out=plan;return NTE_OK;
}
#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
enum nte_status nai75_stage_pm132(const struct nb132_bank *b,size_t slot,struct nb132_pair v,
 const uint8_t *elf,size_t bytes,const uint8_t hash[32],unsigned stack,struct nai75_layout *out){
 if(!nb132_image_source(b,elf,bytes)||!nb132_external(b,hash,32,1)||
    !nb132_external(b,out,sizeof *out,_Alignof(struct nai75_layout))||
    !apart(elf,bytes,hash,32)||!apart(out,sizeof *out,elf,bytes)||!apart(out,sizeof *out,hash,32))return NTE_ARGUMENT;
 volatile uint8_t *dst=nb132_image_alias(b,slot,v);if(!dst)return NTE_ARGUMENT;
 struct nai75_layout plan;enum nte_status st=nai75_inspect(elf,bytes,hash,stack,&plan);
 if(st!=NTE_OK)return st;
 if(v.image.pages!=plan.total_pages)return NTE_BOUNDS;
 stage_bytes(dst,elf,plan);*out=plan;return NTE_OK;
}
#endif
