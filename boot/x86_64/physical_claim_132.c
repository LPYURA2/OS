#include <styleos/uefi_memory_map.h>
#include "physical_claim_132.h"
#include <styleos/paging.h>
#define P BOOT_MEMORY_PAGE
#define WB UINT64_C(8)
#define ALLOWED (UINT64_C(0x1f)|UINT64_C(0x4000))
typedef EFI_STATUS (EFIAPI *alloc_fn)(uint32_t,uint32_t,UINTN,uint64_t *);
typedef EFI_STATUS (EFIAPI *free_fn)(uint64_t,UINTN);
static bool overlap(struct boot_range a,struct boot_range b){return a.start<b.end&&b.start<a.end;}
static bool range_ok(struct boot_range r){return r.start>=0x100000u&&r.start<r.end&&!((r.start|r.end)&(P-1));}
static bool obj(const void *p,size_t size,struct boot_range *r){uintptr_t a=(uintptr_t)p;if(!a||!size||size>UINTPTR_MAX-a)return false;*r=(struct boot_range){a,a+size};return true;}
static uint64_t le(const unsigned char *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static bool desc(const unsigned char *p,struct boot_range *r){uint64_t a=le(p+8,8),n=le(p+24,8);if((a&(P-1))||!n||n>(UINT64_MAX-a)/P)return false;*r=(struct boot_range){a,a+n*P};return true;}
static bool metadata_pages(uint64_t pages,uint64_t *meta){
 /* One ledger entry for every managed page, excluding its own storage.
  * ceil(total / (entries_per_page + 1)) minimizes reserved metadata. */
 const uint64_t per=P/sizeof(struct pm132_page);
 if(pages<2||P%sizeof(struct pm132_page))return false;
 *meta=pages/(per+1)+(pages%(per+1)!=0);
 return *meta<pages;
}
EFI_STATUS pm132_efi_unclaim(struct efi_boot_services *bs,struct pm132_claim *r,size_t n){
 if(!bs||!bs->free_pages||!r||!n||n>SIZE_MAX/sizeof(*r)||(uintptr_t)r%_Alignof(struct pm132_claim))return EFI_INVALID_PARAMETER;
 for(size_t i=0;i<n;i++)if(r[i].held){if(!range_ok(r[i].range))return EFI_INVALID_PARAMETER;for(size_t j=0;j<i;j++)if(r[j].held&&overlap(r[i].range,r[j].range))return EFI_INVALID_PARAMETER;}
 EFI_STATUS result=EFI_SUCCESS;
 for(size_t i=n;i>0;i--)if(r[i-1].held){struct boot_range v=r[i-1].range;EFI_STATUS st=((free_fn)bs->free_pages)(v.start,(v.end-v.start)/P);if(st==EFI_SUCCESS)r[i-1].held=false;else result=EFI_ABORTED;}
 return result;
}
static EFI_STATUS claim_indexed(struct efi_boot_services *bs,struct pm132_claim *r,size_t n,void *map,UINTN *map_bytes,
 struct bm_efi_index_entry *index,size_t index_count){
 struct boot_range claims,buffer,len,services,scratch={0};
 if(!bs||!bs->allocate_pages||!bs->free_pages||!bs->get_memory_map||!r||!n||n>SIZE_MAX/sizeof(*r)||
    !map_bytes||(uintptr_t)map_bytes%_Alignof(UINTN)||(uintptr_t)r%_Alignof(struct pm132_claim)||(uintptr_t)map%_Alignof(struct efi_memory_descriptor)||
    !obj(r,n*sizeof(*r),&claims)||!obj(map_bytes,sizeof(*map_bytes),&len)||!obj(map,*map_bytes,&buffer)||!obj(bs,sizeof(*bs),&services)||
    overlap(claims,buffer)||overlap(claims,len)||overlap(claims,services)||overlap(buffer,len)||overlap(buffer,services)||overlap(len,services))return EFI_INVALID_PARAMETER;
 if(index&&(!index_count||index_count>SIZE_MAX/sizeof(*index)||!obj(index,index_count*sizeof(*index),&scratch)||
    (uintptr_t)index%_Alignof(struct bm_efi_index_entry)||overlap(scratch,claims)||overlap(scratch,buffer)||overlap(scratch,len)||overlap(scratch,services)))return EFI_INVALID_PARAMETER;
 for(size_t i=0;i<n;i++){
  uint64_t meta;struct boot_range v=r[i].range;
  if(r[i].held||!range_ok(v)||!metadata_pages((v.end-v.start)/P,&meta)||overlap(v,claims)||overlap(v,buffer)||overlap(v,len)||overlap(v,services)||(index&&overlap(v,scratch)))return EFI_INVALID_PARAMETER;
  for(size_t j=0;j<i;j++)if(overlap(v,r[j].range))return EFI_INVALID_PARAMETER;
 }
 UINTN size=*map_bytes,key=0,stride=0;uint32_t version=0;
 EFI_STATUS status=bs->get_memory_map(&size,map,&key,&stride,&version);
 if(status==EFI_BUFFER_TOO_SMALL){*map_bytes=size;return status;}
 if(status!=EFI_SUCCESS)return status;
 if(!size||size>*map_bytes||version!=1||stride<40||stride>4096||(stride&7)||size%stride)return EFI_INVALID_PARAMETER;
 const unsigned char *raw=map;
 if((index?bm_efi_index_build(raw,size,stride,version,index,index_count):bm_efi_validate(raw,size,stride,version,0))!=BM_OK)return EFI_INVALID_PARAMETER;
 for(size_t i=0;i<n;i++){
  bool found=false;for(size_t j=0;j<size;j+=stride){struct boot_range v;if(!desc(raw+j,&v))return EFI_INVALID_PARAMETER;uint64_t attr=le(raw+j+32,8);
   if(v.start<=r[i].range.start&&r[i].range.end<=v.end&&le(raw+j,4)==7&&(attr&WB)&&!(attr&~ALLOWED))found=true;
  }
  if(!found)return EFI_INVALID_PARAMETER;
 }
 for(size_t i=0;i<n;i++){
  uint64_t address=r[i].range.start,pages=(r[i].range.end-address)/P;
  status=((alloc_fn)bs->allocate_pages)(2,EFI_LOADER_DATA,pages,&address); /* AllocateAddress */
  if(status==EFI_SUCCESS){
   if(address!=r[i].range.start){/* Broken firmware contract. Never publish a usable claim. */
    /* Unknown ownership: never free an unexpected address. Caller must
     * abort this boot; previously exact claims are still rolled back. */
    status=EFI_ABORTED;break;
   }
   r[i].held=true;
  }else break;
 }
 if(status!=EFI_SUCCESS){if(pm132_efi_unclaim(bs,r,n)!=EFI_SUCCESS)return EFI_ABORTED;return status;}
 return EFI_SUCCESS;
}
EFI_STATUS pm132_efi_claim(struct efi_boot_services *bs,struct pm132_claim *r,size_t n,void *map,UINTN *map_bytes){
 return claim_indexed(bs,r,n,map,map_bytes,0,0);
}
bool pm132_efi_regions(const struct boot_memory_evidence *e,const struct boot_info *b,const struct pm132_claim *c,const struct pm132_mapping *m,size_t n,const struct pm132_tables *t,struct pm132_region *out){
 struct boot_range output,claims,maps,table,control,ev,info,normalized,source;
 if(!e||!b||!e->map||!n||n>SIZE_MAX/sizeof(*out)||n>SIZE_MAX/sizeof(*c)||n>SIZE_MAX/sizeof(*m)||
    (uintptr_t)out%_Alignof(struct pm132_region)||(uintptr_t)c%_Alignof(struct pm132_claim)||
    !obj(out,n*sizeof(*out),&output)||!obj(c,n*sizeof(*c),&claims)||!obj(m,n*sizeof(*m),&maps)||
    !pm132_map_audit(t,m,n)||!obj(t,sizeof(*t),&control)||!obj(t->table,t->capacity*P,&table)||
    !obj(e,sizeof(*e),&ev)||!obj(b,sizeof(*b),&info)||!obj(e->map,sizeof(*e->map),&normalized)||
    !obj((const void*)(uintptr_t)b->memory_map,b->memory_map_size,&source)||
    overlap(output,claims)||overlap(output,maps)||overlap(output,table)||overlap(output,control)||
    overlap(output,ev)||overlap(output,info)||overlap(output,normalized)||overlap(output,source))return false;
 for(size_t i=0;i<n;i++){
  struct boot_range desc,virtual={m[i].va,m[i].va+m[i].bytes};uint64_t attr,meta;
  if(!c[i].held||!range_ok(c[i].range)||m[i].pa!=c[i].range.start||m[i].bytes!=c[i].range.end-c[i].range.start||
     !metadata_pages(m[i].bytes/P,&meta)||overlap(output,virtual)||overlap(claims,virtual)||overlap(maps,virtual)||overlap(table,virtual)||overlap(control,virtual)||
     !pm132_efi_reserved_proof(e,b,c[i].range,&desc,&attr)||(attr&~ALLOWED))return false;
 }
 for(size_t i=0;i<n;i++){
  uint64_t meta=0,pages=m[i].bytes/P;(void)metadata_pages(pages,&meta);
  out[i]=(struct pm132_region){m[i].pa+meta*P,pages-meta,(void*)(uintptr_t)(m[i].va+meta*P),(struct pm132_page*)(uintptr_t)m[i].va,(size_t)(meta*P)};
 }
 return true;
}
/* Select a fresh aligned conventional extent, then repeat validation through
 * the exact allocation path. No assumption that the largest physical address
 * is usable RAM. Caller owns the scratch map; no data pages touched here. */
static EFI_STATUS claim_aligned(struct efi_boot_services *bs,struct pm132_claim *claim,uint64_t bytes,uint64_t alignment,
 uint64_t keep,bool adaptive,bool global,void *map,UINTN *capacity,struct bm_efi_index_entry *index,size_t index_count){
 struct boot_range control,buffer,len,services,scratch={0};
 if(!bs||!bs->get_memory_map||!claim||!capacity||(uintptr_t)claim%_Alignof(struct pm132_claim)||
    (uintptr_t)capacity%_Alignof(UINTN)||(uintptr_t)map%_Alignof(struct efi_memory_descriptor)||
    !obj(claim,sizeof *claim,&control)||!obj(capacity,sizeof *capacity,&len)||!obj(map,*capacity,&buffer)||!obj(bs,sizeof *bs,&services)||
    overlap(control,buffer)||overlap(control,len)||overlap(control,services)||overlap(buffer,len)||overlap(buffer,services)||overlap(len,services)||
    claim->held||!bytes||alignment<P||(alignment&(alignment-1))||(bytes&(alignment-1))||
    (adaptive&&(!keep||(keep&(alignment-1)))))return EFI_INVALID_PARAMETER;
 if(index&&(!index_count||index_count>SIZE_MAX/sizeof(*index)||!obj(index,index_count*sizeof(*index),&scratch)||
    (uintptr_t)index%_Alignof(struct bm_efi_index_entry)||overlap(scratch,control)||overlap(scratch,buffer)||overlap(scratch,len)||overlap(scratch,services)))return EFI_INVALID_PARAMETER;
 UINTN n=*capacity,key=0,stride=0;uint32_t version=0;
 EFI_STATUS rc=bs->get_memory_map(&n,map,&key,&stride,&version);
 if(rc==EFI_BUFFER_TOO_SMALL){*capacity=n;return rc;}
 if(rc!=EFI_SUCCESS)return rc;
 if(!n||n>*capacity||version!=1||stride<40||stride>4096||(stride&7)||n%stride)return EFI_INVALID_PARAMETER;
 const unsigned char *raw=map;struct boot_range best={0};uint64_t best_span=0;
 if((index?bm_efi_index_build(raw,n,stride,version,index,index_count):bm_efi_validate(raw,n,stride,version,0))!=BM_OK)return EFI_INVALID_PARAMETER;
 /* One firmware reserve across all aligned conventional WB spans, not a
  * separate keep charge in each fragment. Prefer the lowest contiguous
  * reserve when possible; otherwise preserve aggregate headroom. */
 uint64_t available=0,keep_at=UINT64_MAX;
 if(global){
  for(size_t i=0;i<n;i+=stride){
   struct boot_range v;if(!desc(raw+i,&v))return EFI_INVALID_PARAMETER;
   uint64_t attr=le(raw+i+32,8);if(le(raw+i,4)!=7||!(attr&WB)||(attr&~ALLOWED))continue;
   uint64_t lo=v.start<0x100000u?0x100000u:v.start,hi=v.end>PG_ALIAS?PG_ALIAS:v.end;
   if(lo>=hi||lo>UINT64_MAX-(alignment-1))continue;
   lo=(lo+alignment-1)&~(alignment-1);hi&=~(alignment-1);
   if(hi<=lo)continue;
   uint64_t span=hi-lo;
   if(span>UINT64_MAX-available)return EFI_INVALID_PARAMETER;
   available+=span;
   if(span>=keep&&lo<keep_at)keep_at=lo;
  }
  if(available<=keep||bytes>available-keep)return EFI_OUT_OF_RESOURCES;
 }
 for(size_t i=0;i<n;i+=stride){
  struct boot_range v;if(!desc(raw+i,&v))return EFI_INVALID_PARAMETER;
  uint64_t attr=le(raw+i+32,8);if(le(raw+i,4)!=7||!(attr&WB)||(attr&~ALLOWED))continue;
  uint64_t lo=v.start<0x100000u?0x100000u:v.start,hi=v.end;
  /* Identity mapping needs the lower canonical half of the 4-level root. */
  if(hi>(UINT64_C(1)<<47))hi=UINT64_C(1)<<47;
  if(hi<=lo||bytes>hi-lo)continue;
  uint64_t wanted=bytes;
  if(adaptive){
   /* The detached identity mapper reserves its probe at PG_ALIAS. Leave
    * a separate firmware budget; never claim MMIO or RuntimeServices. */
   if(hi>PG_ALIAS)hi=PG_ALIAS;
   if(global){
    if(lo>=hi||lo>UINT64_MAX-(alignment-1))continue;
    lo=(lo+alignment-1)&~(alignment-1);hi&=~(alignment-1);
    if(hi<=lo)continue;
    wanted=hi-lo;
    if(lo==keep_at)wanted-=keep;
    if(wanted>available-keep)wanted=(available-keep)&~(alignment-1);
   }else{
    if(hi<=lo||keep>=hi-lo)continue;
    wanted=(hi-lo-keep)&~(alignment-1);
   }
   if(wanted<bytes)continue;
  }
  uint64_t base=(hi-wanted)&~(alignment-1);
  struct boot_range candidate={base,base+wanted};
  uint64_t score=adaptive?wanted:hi-lo;
  if(base<lo||score<best_span||overlap(candidate,control)||overlap(candidate,buffer)||overlap(candidate,len)||overlap(candidate,services)||(index&&overlap(candidate,scratch)))continue;
  best=candidate;best_span=score;
 }
 if(!best.start)return EFI_OUT_OF_RESOURCES;
 struct pm132_claim chosen={best,false};rc=claim_indexed(bs,&chosen,1,map,capacity,index,index_count);
 /* Even failed rollback must retain the exact receipt. */
 if(rc==EFI_SUCCESS||chosen.held)*claim=chosen;
 return rc;
}

EFI_STATUS pm132_efi_claim_aligned(struct efi_boot_services *bs,struct pm132_claim *claim,uint64_t bytes,uint64_t alignment,void *map,UINTN *capacity){
 return claim_aligned(bs,claim,bytes,alignment,0,false,false,map,capacity,0,0);
}
EFI_STATUS pm132_efi_claim_largest(struct efi_boot_services *bs,struct pm132_claim *claim,uint64_t minimum,uint64_t alignment,uint64_t keep,void *map,UINTN *capacity){
 return claim_aligned(bs,claim,minimum,alignment,keep,true,false,map,capacity,0,0);
}

EFI_STATUS pm132_efi_claim_with_index(struct efi_boot_services *bs,struct pm132_claim *claim,uint64_t minimum,uint64_t alignment,uint64_t keep,void *map,UINTN *capacity,struct bm_efi_index_entry *index,size_t index_count){
 if(!index||!index_count)return EFI_INVALID_PARAMETER;
 return claim_aligned(bs,claim,minimum,alignment,keep,keep!=0,false,map,capacity,index,index_count);
}

EFI_STATUS pm132_efi_claim_global_with_index(struct efi_boot_services *bs,struct pm132_claim *claim,uint64_t minimum,uint64_t alignment,uint64_t keep,void *map,UINTN *capacity,struct bm_efi_index_entry *index,size_t index_count){
 if(!index||!index_count||!keep)return EFI_INVALID_PARAMETER;
 return claim_aligned(bs,claim,minimum,alignment,keep,true,true,map,capacity,index,index_count);
}
