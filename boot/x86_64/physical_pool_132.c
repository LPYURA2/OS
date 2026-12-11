#include "physical_pool_132.h"
#include "exit_boot.h"
#include <styleos/accounts_132.h>
#include <styleos/native_window_channel.h>
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#include <styleos/explorer_contexts_133.h>
#include <styleos/capsule_pool_133.h>
#include <styleos/fx_context_849.h>
#include <styleos/runtime_bank_862.h>
#include <styleos/native_runtime_865.h>
#include <styleos/deep_drop.h>
#endif
#include <styleos/arch.h>
#include <styleos/native_pool_owners_132.h>
#include <styleos/boot_root_storage_132.h>
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include "cpu_inventory_132.h"
#include <styleos/native_threads_132.h>
#include <styleos/native_vm_134.h>
#endif
#define P BOOT_MEMORY_PAGE
static struct pm132_claim receipt;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Exact-count control storage at the start of the already held primary
 * claim. It is never allocator payload or child-root mapped memory. */
static struct boot_range *extra_ranges;
static struct pg_mapping *extra_maps,*ordinary_maps;
static size_t ordinary_capacity,ordinary_used;
static uint32_t *cpu_ids;
static size_t cpu_count;
static struct pm132_region *session_regions;
static uint64_t *session_marks;
static bool *selected;
static size_t extra_count,control_pages;
static bool more_admitted;
static struct pm132_boot_layout boot_layout;
static bool boot_layout_committed;
#endif
static bool admitted,started;
static uint64_t active_root;
static struct pm132_lease auth_lease;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Exact package workspace from the ordinary private supervisor pool.
 * Its sole live receipt is included in runtime accounting and ELF input
 * admission. It is never mapped into a child or accepted as output. */
static struct pm132_table_store package_store;
static void *package_data;static size_t package_bytes;
#endif
static struct pm132 allocator;
static struct pm132_region region;
/* The KDF retains its full exclusive contiguous capacity. The unused tail
 * of the same firmware reservation backs dynamic kernel session metadata. */
static struct pm132 session_pool;
static struct pm132_region session_region;
static struct pm132_table_store session_store,device_store,grant_store,volume_store;
static struct pm132_table_store file_store[PM132_FILE_OWNER_COUNT];
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
static struct pm132_table_store runtime_store[17];
static void *close_storage;static size_t close_bytes;
static const struct kr132_table *drop_table;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static struct ex133_context_bank explorer_context_bank,explorer_catalog_bank,capsule_job_bank;
#endif
static void *wave_storage;static size_t wave_bytes;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static const struct kr132_table *thread_table;
#endif
static struct kr132_table root_receipts;
static const struct ntr104_registry *approval_registry;
static struct kr132_table approval_live_table;
static const struct kr132_table *fx_table,*scheduler_table,*cpu_table;
static unsigned scheduler_last[2];
static struct kr132_table park_table,explorer_live_table;
static unsigned runtime_last_capacity[4];
#endif
#define SESSION_OWNER UINT32_C(0x13270002)
#define ROOT_TABLE_OWNER UINT32_C(0x13270006)
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static struct nb132_bank native_backing132;
static struct vm134_bank native_vm134;
static struct nr132_bank native_roots132;
/* Three independently owned arrays for each of the two devices of the
 * attested legacy ATA channel. No per-volume byte quota. */
static struct pm132_table_store stylefs_store[PM132_STYLEFS_OWNER_COUNT];
#endif
/* Round the required data+ledger capacity to one large-page boundary.
 * No fixed image allocation and no speculative writes to firmware RAM. */
static uint64_t minimum_reserve_bytes(void){
 uint64_t pages=AC132_WORK_BYTES/P;
 uint64_t meta=(pages*sizeof(struct pm132_page)+P-1)/P;
 /* Replace the previous 32 * 128 KiB image-resident child table bank
  * with equivalent physical backing in the shared supervisor pool.
  * This is a RAM budget, not a per-root or per-process quota. */
 uint64_t data=pages+meta+(UINT64_C(4)*1024*1024)/P;
 return (data*P+PG_LARGE_PAGE-1)&~(PG_LARGE_PAGE-1);
}
/* Keep RAM for firmware's final map and EBS. This is not a session pool
 * quota. Fragmented small machines may use the exact minimum fallback. */
#define FIRMWARE_KEEP (UINT64_C(64)*1024*1024)
static uint64_t reserved_bytes(void){return receipt.range.end-receipt.range.start;}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Firmware identity contract before EBS: AllocateAddress owns this primary
 * LoaderData range. Pack exact-count metadata, then independently re-attest
 * its final descriptor and inherited writable identity before post-EBS use. */
static bool roster_valid(const struct cpu132_info *v,const struct cpu132_summary *s){
 if(!v||!s||!s->present||s->present>SIZE_MAX/sizeof *v||!s->enabled||s->enabled>s->present||
    s->healthy_enabled!=s->enabled||s->bsp_id>UINT32_MAX)return false;
 size_t n=0,bsp=0;
 for(size_t i=0;i<s->present;i++){
  if(v[i].flags&~7u||(i&&v[i-1].id>=v[i].id))return false;
  if(v[i].flags&1u){if(v[i].id!=s->bsp_id||(v[i].flags&6u)!=6u)return false;++bsp;}
  if(v[i].flags&2u){if(!(v[i].flags&4u)||v[i].id>UINT32_MAX)return false;++n;}
 }
 return n==s->enabled&&bsp==1;
}
static bool pack_claims(const struct pm132_claim *v,size_t n,const struct cpu132_info *cpus,const struct cpu132_summary *summary){
 _Static_assert(sizeof(struct boot_range)==16&&sizeof(struct pg_mapping)==32&&sizeof(struct pm132_region)==40&&sizeof(uint64_t)==8&&sizeof(bool)==1,"PM132 control receipt ABI");
 size_t each=sizeof(struct boot_range)+sizeof(struct pg_mapping)+sizeof(struct pm132_region)+sizeof(uint64_t)+sizeof(bool);
 size_t fixed=sizeof(struct pm132_region)+sizeof(uint64_t)+PG_MAX_MAPS*sizeof(struct pg_mapping)+_Alignof(struct pg_mapping)-1;
 size_t count=summary?(size_t)summary->enabled:0;
 if(count>(SIZE_MAX-fixed-_Alignof(struct pg_mapping))/sizeof(uint32_t))return false;
 fixed+=count*sizeof(uint32_t)+_Alignof(struct pg_mapping)-1;
 size_t ap_maps=count>1?2+5*(count-1):0; /* low bridge, stack/GDT/TSS and three IST maps per AP */
 if(ap_maps>(SIZE_MAX-fixed)/sizeof(struct pg_mapping))return false;
 fixed+=ap_maps*sizeof(struct pg_mapping);
 if(n>(SIZE_MAX-fixed-(P-1))/each)return false;
 size_t bytes=(fixed+n*each+P-1)&~(size_t)(P-1);
 if(!receipt.held||reserved_bytes()<minimum_reserve_bytes()||bytes>reserved_bytes()-minimum_reserve_bytes())return false;
 /* The primary reservation includes explicit control headroom. */
 control_pages=bytes/P;
 uint8_t *at=(void*)(uintptr_t)receipt.range.start;
 for(size_t i=0;i<bytes;i++)at[i]=0;
 extra_ranges=(void*)at;at+=n*sizeof *extra_ranges;
 extra_maps=(void*)at;at+=n*sizeof *extra_maps;
 session_regions=(void*)at;at+=(n+1)*sizeof *session_regions;
 session_marks=(void*)at;at+=(n+1)*sizeof *session_marks;
 selected=(void*)at;at+=n*sizeof *selected;
 at=(void*)(((uintptr_t)at+_Alignof(struct pg_mapping)-1)&~(uintptr_t)(_Alignof(struct pg_mapping)-1));
 cpu_ids=count?(void*)at:0;cpu_count=count;
 if(count){
  cpu_ids[0]=(uint32_t)summary->bsp_id;size_t j=1;
  for(size_t i=0;i<summary->present;i++)if((cpus[i].flags&2u)&&!(cpus[i].flags&1u))cpu_ids[j++]=(uint32_t)cpus[i].id;
  if(j!=count)return false;
 }
 at+=count*sizeof(uint32_t);
 at=(void*)(((uintptr_t)at+_Alignof(struct pg_mapping)-1)&~(uintptr_t)(_Alignof(struct pg_mapping)-1));
 ordinary_maps=(void*)at;ordinary_capacity=(bytes-(size_t)(at-(uint8_t*)(uintptr_t)receipt.range.start))/sizeof *ordinary_maps;
 for(size_t i=0;i<n;i++){
  if(!v[i].held)return false;
  extra_ranges[i]=v[i].range;
 }
 return true;
}
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
EFI_STATUS s132_pool_reserve_roster(struct efi_boot_services *bs,const struct cpu132_info *cpus,const struct cpu132_summary *summary){
 if((cpus||summary)&&!roster_valid(cpus,summary))return EFI_INVALID_PARAMETER;
#else
EFI_STATUS s132_pool_reserve(struct efi_boot_services *bs){
#endif
 if(!bs||!bs->allocate_pool||!bs->free_pool||!bs->get_memory_map||receipt.held)return EFI_INVALID_PARAMETER;
 UINTN size=0,key=0,stride=0;uint32_t version=0;
 EFI_STATUS rc=bs->get_memory_map(&size,0,&key,&stride,&version);
 if(rc!=EFI_BUFFER_TOO_SMALL)return rc==EFI_SUCCESS?EFI_INVALID_PARAMETER:rc;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 void *previous=0;struct pm132_claim *held=0;
#endif
 for(unsigned attempt=0;attempt<STYLEOS_EBS_MAX_ATTEMPTS;attempt++){
  UINTN capacity=0,extra=8;void *map=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(stride<40||stride>4096||size/stride>(SIZE_MAX-8)/2){rc=EFI_INVALID_PARAMETER;break;}
  extra+=2*(size/stride);
#endif
  rc=styleos_map_capacity(size,stride,extra,&capacity);
  if(rc!=EFI_SUCCESS)break;
  UINTN offset=0,total=0;
  rc=styleos_map_allocation(capacity,&offset,&total);
  if(rc!=EFI_SUCCESS)break;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  size_t claim_capacity=capacity/stride;
  if(claim_capacity<=extra_count||claim_capacity>(SIZE_MAX-total)/sizeof(struct pm132_claim)){rc=EFI_OUT_OF_RESOURCES;break;}
  size_t claim_offset=total;
  total+=claim_capacity*sizeof(struct pm132_claim);
#endif
  rc=bs->allocate_pool(EFI_LOADER_DATA,total,&map);
  if(rc!=EFI_SUCCESS||!map){if(rc==EFI_SUCCESS)rc=EFI_OUT_OF_RESOURCES;break;}
  if((uintptr_t)map%8u||total>UINTPTR_MAX-(uintptr_t)map){
   EFI_STATUS freed=bs->free_pool(map);rc=freed==EFI_SUCCESS?EFI_INVALID_PARAMETER:EFI_ABORTED;break;
  }
  struct bm_efi_index_entry *index=(struct bm_efi_index_entry*)((uint8_t*)map+offset);
  size_t index_count=capacity/40u;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  struct pm132_claim *v=(void*)((uint8_t*)map+claim_offset);
  for(size_t i=0;i<extra_count;i++)v[i]=held[i];
  if(previous&&bs->free_pool(previous)!=EFI_SUCCESS){(void)bs->free_pool(map);return EFI_ABORTED;}
  previous=map;held=v;
#endif
  size=capacity;
  rc=EFI_SUCCESS;
  if(!receipt.held){
   uint64_t minimum=minimum_reserve_bytes();
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   /* Keep at least one control page in the minimum fallback, rounded to
    * the actual large-page allocation granularity. */
   uint64_t roster_bytes=summary?summary->enabled*sizeof(uint32_t):0;
   if(summary&&summary->enabled>1){
    if(summary->enabled>(UINT64_MAX-roster_bytes)/sizeof(struct pg_mapping)/5){rc=EFI_OUT_OF_RESOURCES;break;}
    roster_bytes+=(2+5*(summary->enabled-1))*sizeof(struct pg_mapping);
   }
   if(roster_bytes>UINT64_MAX-minimum-2*PG_LARGE_PAGE){rc=EFI_OUT_OF_RESOURCES;break;}
   minimum+=PG_LARGE_PAGE+(roster_bytes>P?((roster_bytes+PG_LARGE_PAGE-1)&~(PG_LARGE_PAGE-1)):0);
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   rc=pm132_efi_claim_global_with_index(bs,&receipt,minimum,PG_LARGE_PAGE,FIRMWARE_KEEP,map,&size,index,index_count);
#else
   rc=pm132_efi_claim_with_index(bs,&receipt,minimum,PG_LARGE_PAGE,FIRMWARE_KEEP,map,&size,index,index_count);
#endif
   if(rc==EFI_OUT_OF_RESOURCES&&!receipt.held){size=capacity;
    rc=pm132_efi_claim_with_index(bs,&receipt,minimum,PG_LARGE_PAGE,0,map,&size,index,index_count);
   }
  }
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(rc==EFI_SUCCESS){
   for(;;){
    if(extra_count==claim_capacity){
     if(capacity>SIZE_MAX/2){rc=EFI_OUT_OF_RESOURCES;break;}
     size=capacity*2;rc=EFI_BUFFER_TOO_SMALL;break;
    }
    size=capacity;held[extra_count]=(struct pm132_claim){0};
    EFI_STATUS more=pm132_efi_claim_global_with_index(bs,&held[extra_count],PG_LARGE_PAGE,PG_LARGE_PAGE,FIRMWARE_KEEP,map,&size,index,index_count);
    if(more==EFI_SUCCESS){++extra_count;continue;}
    if(held[extra_count].held||more==EFI_ABORTED){rc=EFI_ABORTED;break;}
    if(more==EFI_BUFFER_TOO_SMALL){rc=more;break;}
    if(more!=EFI_OUT_OF_RESOURCES){rc=more;break;}
    break;
   }
  }
  if(rc==EFI_SUCCESS&&!pack_claims(held,extra_count,cpus,summary))rc=EFI_ABORTED;
  if(rc!=EFI_BUFFER_TOO_SMALL)break;
#else
  EFI_STATUS freed=bs->free_pool(map);
  if(freed!=EFI_SUCCESS)return EFI_ABORTED;
  if(rc!=EFI_BUFFER_TOO_SMALL)return rc;
#endif
  if(size<=capacity){rc=EFI_INVALID_PARAMETER;break;}
 }
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(previous&&bs->free_pool(previous)!=EFI_SUCCESS)return EFI_ABORTED;
 if(rc==EFI_SUCCESS)return EFI_SUCCESS;
#endif
 return receipt.held?EFI_ABORTED:rc==EFI_BUFFER_TOO_SMALL?EFI_OUT_OF_RESOURCES:rc;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
EFI_STATUS s132_pool_reserve(struct efi_boot_services *bs){return s132_pool_reserve_roster(bs,0,0);}
#endif
bool s132_pool_admit(const struct boot_memory_evidence *e,const struct boot_info *b,struct boot_range *out){
 if(!out||admitted||started)return false;
 if(!receipt.held){*out=(struct boot_range){0};return true;}
 struct boot_range d;uint64_t attr;
 if((receipt.range.start|receipt.range.end)&(PG_LARGE_PAGE-1)||receipt.range.end<=receipt.range.start||reserved_bytes()<minimum_reserve_bytes()||
    !pm132_efi_reserved_proof(e,b,receipt.range,&d,&attr)||(attr&~UINT64_C(0x401f)))return false;
 admitted=true;*out=receipt.range;return true;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
bool s132_pool_admit_more(const struct boot_memory_evidence *e,const struct boot_info *b,struct pg_experiment *p,const struct boot_range **ranges,size_t *count){
 if(!ranges||!count||!p||p->evidence!=e||more_admitted||started||!admitted||!control_pages||
    arch_paging_attest_reserved_writable(p,(struct boot_range){receipt.range.start,receipt.range.start+control_pages*P})!=PG_OK)return false;
 for(size_t i=0;i<extra_count;i++){
  struct boot_range v=extra_ranges[i],d;uint64_t attr;
  if(v.start>=v.end||((v.start|v.end)&(PG_LARGE_PAGE-1))||
     !pm132_efi_reserved_proof(e,b,v,&d,&attr)||(attr&~UINT64_C(0x401f)))return false;
  if(v.start<receipt.range.end&&receipt.range.start<v.end)return false;
  for(size_t j=0;j<i;j++)if(v.start<extra_ranges[j].end&&extra_ranges[j].start<v.end)return false;
 }
 more_admitted=true;*ranges=extra_ranges;*count=extra_count;return true;
}
size_t s132_pool_cpu_count(void){return more_admitted?cpu_count:0;}
bool s132_pool_cpu_id(size_t i,uint32_t *out){
 if(!out||i>=s132_pool_cpu_count()||!cpu_ids)return false;
 *out=cpu_ids[i];return true;
}
struct pg_mapping *s132_pool_large_maps(void){return more_admitted&&!started?extra_maps:0;}
struct pg_mapping *s132_pool_ordinary_maps(size_t n){
 if(!more_admitted||started||ordinary_used||!n||n>ordinary_capacity)return 0;
 ordinary_used=n;return ordinary_maps;
}
bool s132_pool_boot_layout(struct pg_experiment *p,size_t apic,size_t desktop,bool commit,struct pm132_boot_layout *out){
 struct pm132_boot_layout v;
 /* At least the exclusive KDF and its ledger, plus room for a session page.
  * The exact table slices consume RAM from the existing firmware receipt. */
 uint64_t auth=AC132_WORK_BYTES/P,per=P/sizeof(struct pm132_page);
 uint64_t minimum=control_pages+auth+1+(auth+1+per-1)/per;
 if(!out||!p||!admitted||!more_admitted||started||boot_layout_committed||
    !pm132_boot_layout(receipt.range,apic,desktop,minimum,&v)||
    arch_paging_attest_reserved_writable(p,(struct boot_range){v.apic.start,v.desktop.end})!=PG_OK)return false;
 if(commit){boot_layout=v;boot_layout_committed=true;}
 *out=v;return true;
}
bool s132_pool_boot_layout_get(struct pm132_boot_layout *out){
 if(!out||!boot_layout_committed||started)return false;
 *out=boot_layout;return true;
}
static bool mapped_claim(const struct pg_plan *plan,struct boot_range r){
 for(uint64_t a=r.start;a<r.end;a+=PG_LARGE_PAGE){
  struct pg_lookup p,q;
  if(pg_lookup_sized(plan,a,&p)!=PG_OK||pg_lookup_sized(plan,a+PG_LARGE_PAGE-1,&q)!=PG_OK||
     p.pa!=a||q.pa!=a+PG_LARGE_PAGE-1||p.flags!=(PG_WRITE|PG_KERNEL_LARGE)||q.flags!=p.flags)return false;
 }
 return true;
}
static bool same_range(struct boot_range r,const struct pg_mapping *m){return m->va==r.start&&m->pa==m->va&&m->bytes==r.end-r.start;}
/* Every held claim is accounted for, including inaccessible optional claims.
 * These are physical page counts, not a claim that the entire firmware RAM
 * map has been reclaimed. The ledger/KDF/table pages never enter PM132. */
static void claim_receipt(struct boot_range r,uint64_t control,uint64_t ledger,uint64_t auth,uint64_t tables,uint64_t managed,uint64_t unmapped){
 arch_puts("STYLEOS PM132 CLAIM pa=");paging_hex(r.start);
 arch_puts(" pages=");paging_hex((r.end-r.start)/P);
 arch_puts(" control=");paging_hex(control);arch_puts(" ledger=");paging_hex(ledger);arch_puts(" auth=");paging_hex(auth);
 arch_puts(" tables=");paging_hex(tables);arch_puts(" managed=");paging_hex(managed);
 arch_puts(" unmapped=");paging_hex(unmapped);arch_putc('\n');
}
#endif
/* Caller has just activated the exact audited S850 supervisor root with WB
 * MTRR/PAT and IRQs disabled; children omit PG_KERNEL_LARGE mappings. */
static bool start_owned(const struct pg_plan *plan,uint64_t root){
 if(!plan||!root||plan->tables_pa!=root||started)return false;
 if(!receipt.held)return !admitted;
 if(!admitted)return false;
 unsigned found=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!more_admitted||!boot_layout_committed||boot_layout.usable.start!=receipt.range.start||
    boot_layout.usable.end!=boot_layout.apic.start||boot_layout.apic.end!=boot_layout.desktop.start||
    boot_layout.desktop.end!=receipt.range.end||root!=boot_layout.desktop.start||
    (boot_layout.desktop.end-boot_layout.desktop.start)/P!=plan->capacity||
    plan->tables!=(uint64_t(*)[512])(uintptr_t)root)return false;
 size_t nregions=1;
 if(!pg_plan_count(plan)||plan->large_count>extra_count||(plan->large_count&&plan->large_prefix!=extra_maps)||
    !ordinary_used||plan->ordinary_count!=ordinary_used||plan->ordinary_prefix!=ordinary_maps)return false;
 for(size_t i=0;i<extra_count;i++)selected[i]=false;
 for(size_t i=0;i<pg_plan_count(plan);i++){
  const struct pg_mapping *m=pg_plan_map(plan,i);
  if(m->flags!=(PG_WRITE|PG_KERNEL_LARGE))continue;
  if(same_range(receipt.range,m)){++found;continue;}
  size_t j=0;while(j<extra_count&&!same_range(extra_ranges[j],m))++j;
  if(j==extra_count||selected[j]||!mapped_claim(plan,extra_ranges[j]))return false;
  selected[j]=true;++nregions;
 }
 if(found!=1||!mapped_claim(plan,receipt.range))return false;
#else
 for(size_t i=0;i<plan->count;i++){
  const struct pg_mapping *m=&plan->maps[i];
  if(m->flags!= (PG_WRITE|PG_KERNEL_LARGE))continue;
  if(m->va!=receipt.range.start||m->pa!=m->va||m->bytes!=reserved_bytes())return false;
  ++found;
 }
 if(found!=1)return false;
 for(uint64_t a=receipt.range.start;a<receipt.range.end;a+=PG_LARGE_PAGE){
  struct pg_lookup p,q;
  if(pg_lookup(plan,a,&p)!=PG_OK||pg_lookup(plan,a+PG_LARGE_PAGE-1,&q)!=PG_OK||
     p.pa!=a||q.pa!=a+PG_LARGE_PAGE-1||p.flags!=(PG_WRITE|PG_KERNEL_LARGE)||q.flags!=p.flags)return false;
 }
#endif
 const uint64_t pages=
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  (boot_layout.usable.end-boot_layout.usable.start)/P-control_pages,
#else
  reserved_bytes()/P,
#endif
  per=P/sizeof(struct pm132_page);
 const uint64_t meta=pages/(per+1)+(pages%(per+1)!=0);
 uint64_t ledger_base=receipt.range.start;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 ledger_base+=control_pages*P;
#endif
 uint64_t base=ledger_base+meta*P;
 const uint64_t auth_pages=AC132_WORK_BYTES/P;
 if(pages-meta<=auth_pages||pages-meta>SIZE_MAX/sizeof(struct pm132_page))return false;
 struct pm132_page *ledger=(void*)(uintptr_t)ledger_base;
 region=(struct pm132_region){base,auth_pages,(void*)(uintptr_t)base,ledger,(size_t)auth_pages*sizeof *ledger};
 const uint64_t tail=base+auth_pages*P,tail_pages=pages-meta-auth_pages;
 session_region=(struct pm132_region){tail,tail_pages,(void*)(uintptr_t)tail,ledger+auth_pages,(size_t)tail_pages*sizeof *ledger};
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(tail+tail_pages*P!=boot_layout.usable.end)return false;
 session_regions[0]=session_region;size_t next=1;uint64_t total=tail_pages,unmapped=0;
 for(size_t i=0;i<extra_count;i++){
  struct boot_range r=extra_ranges[i];uint64_t count=(r.end-r.start)/P;
  if(!selected[i]){unmapped+=count;continue;}
  uint64_t ledger_pages=count/(per+1)+(count%(per+1)!=0),data=count-ledger_pages;
  if(!data||data>SIZE_MAX/sizeof(struct pm132_page)||data>UINT64_MAX-total)return false;
  uint64_t at=r.start+ledger_pages*P;
  session_regions[next++]=(struct pm132_region){at,data,(void*)(uintptr_t)at,(void*)(uintptr_t)r.start,(size_t)data*sizeof(struct pm132_page)};
  total+=data;
 }
 if(next!=nregions)return false;
#endif
 if(!pm132_init(&allocator,&region,1)||
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    !pm132_init_lazy_many(&session_pool,session_regions,nregions,session_marks)||
    !pm132_table_start_shared(&package_store,&session_pool,0x132a0002u)||
    !ex133_context_bank_start(&explorer_context_bank,&session_pool,PM132_EXPLORER_CONTEXT_OWNER,PM132_EXPLORER_RECEIPT_OWNER)||
    !ex133_bank_start(&explorer_catalog_bank,&session_pool,PM132_EXPLORER_CATALOG_OWNER,PM132_EXPLORER_CATALOG_META_OWNER,0)||
    !ex133_bank_start(&capsule_job_bank,&session_pool,PM132_CAPSULE_JOB_OWNER,PM132_CAPSULE_JOB_META_OWNER,0)||
#else
    !pm132_init(&session_pool,&session_region,1)||
#endif
    !pm132_table_start_shared(&session_store,&session_pool,SESSION_OWNER)||
    !pm132_table_start_shared(&device_store,&session_pool,0x13270003u)||
    !pm132_table_start_shared(&grant_store,&session_pool,0x13270004u)||
    !pm132_table_start_shared(&volume_store,&session_pool,0x13270005u))return false;
 for(unsigned i=0;i<sizeof file_store/sizeof *file_store;i++)if(!pm132_table_start_shared(&file_store[i],&session_pool,PM132_FILE_OWNER_BASE+i))return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 for(unsigned i=0;i<sizeof stylefs_store/sizeof *stylefs_store;i++)if(!pm132_table_start_shared(&stylefs_store[i],&session_pool,PM132_STYLEFS_OWNER_BASE+i))return false;
#endif
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 for(unsigned i=0;i<sizeof runtime_store/sizeof *runtime_store;i++)if(!pm132_table_start_shared(&runtime_store[i],&session_pool,0x13270007u+i))return false;
#endif
 struct pm132_stats stats;
 if(!pm132_stats(&allocator,&stats)||stats.used||stats.free!=region.pages||
    !pm132_stats(&session_pool,&stats)||stats.used||
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    stats.free!=total
#else
    stats.free!=session_region.pages
#endif
    )return false;
 active_root=root;started=true;arch_puts("STYLEOS PM132 SUPERVISOR POOL READY\n");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 arch_puts("STYLEOS PM132 CPU ROSTER count=");paging_hex(s132_pool_cpu_count());
 if(cpu_count){arch_puts(" bsp=");paging_hex(cpu_ids[0]);}
 arch_putc('\n');
 arch_puts("STYLEOS PM132 BOOT TABLES apic=");paging_hex(boot_layout.apic.start);
 arch_puts(" apic-pages=");paging_hex((boot_layout.apic.end-boot_layout.apic.start)/P);
 arch_puts(" desktop=");paging_hex(boot_layout.desktop.start);
 arch_puts(" desktop-pages=");paging_hex((boot_layout.desktop.end-boot_layout.desktop.start)/P);
 arch_puts(" pool-end=");paging_hex(boot_layout.usable.end);arch_putc('\n');
 claim_receipt(receipt.range,control_pages,meta,auth_pages,(receipt.range.end-boot_layout.usable.end)/P,tail_pages,0);
 for(size_t i=0;i<extra_count;i++){
  struct boot_range r=extra_ranges[i];uint64_t count=(r.end-r.start)/P;
  uint64_t ledger_pages=count/(per+1)+(count%(per+1)!=0);
  claim_receipt(r,0,selected[i]?ledger_pages:0,0,0,selected[i]?count-ledger_pages:0,selected[i]?0:count);
 }
 arch_puts("STYLEOS PM132 LAZY LEDGER READY\n");
 arch_puts("STYLEOS PM132 REGIONS count=");paging_hex(nregions);arch_puts(" unmapped-pages=");paging_hex(unmapped);arch_putc('\n');
 for(size_t i=0;i<nregions;i++){
  arch_puts("STYLEOS PM132 REGION pa=");paging_hex(session_regions[i].pa);arch_puts(" pages=");paging_hex(session_regions[i].pages);arch_putc('\n');
 }
#endif
 return true;
}

bool s132_pool_start(const struct pg_plan *plan,uint64_t root){
 uint64_t live,flags;__asm__ volatile("mov %%cr3,%0;pushfq;popq %1":"=r"(live),"=r"(flags));
 return live==root&&!(flags&0x200)&&start_owned(plan,root);
}
#if defined(STYLEOS_TEST_SUPERVISOR_REGIONS_132) && __STDC_HOSTED__
/* Hosted model only: exercise the exact owned-layout/allocator path without
 * executing privileged CR3 instructions. Never linked into an EFI image. */
struct pm132 *s132_pool_start_model(const struct pg_plan *plan,uint64_t root){
 return start_owned(plan,root)?&session_pool:0;
}
#endif
static bool auth_context(void){
 uint64_t live,flags;__asm__ volatile("mov %%cr3,%0;pushfq;popq %1":"=r"(live),"=r"(flags));
 return started&&active_root&&live==active_root&&!(flags&0x200);
}
bool s132_pool_crypto_begin(struct ac132_crypto *out){
 if(!out||!auth_context()||auth_lease.generation)return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!pm132_table_matches(&package_store,0,0))return false;
#endif
 if(!pm132_acquire(&allocator,0x132a0001u,AC132_WORK_BYTES/P,&auth_lease))return false;
 *out=(struct ac132_crypto){(void*)(uintptr_t)auth_lease.pa,AC132_WORK_BYTES,0,0};return true;
}
bool s132_pool_crypto_end(void){
 if(!auth_context()||!auth_lease.generation||!pm132_release(&allocator,0x132a0001u,auth_lease))return false;
 auth_lease=(struct pm132_lease){0};return true;
}

#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
void *s132_pool_package_allocate(size_t n){
 if(!auth_context()||auth_lease.generation||!styleos_package_size_valid(n)||!pm132_table_matches(&package_store,0,0))return 0;
 if(package_data||package_bytes)return 0;
 void *p=pm132_table_allocate(&package_store,n);
 if(p){package_data=p;package_bytes=n;}return p;
}
bool s132_pool_package_release(void *p,size_t n){
 if(!auth_context()||auth_lease.generation||p!=package_data||n!=package_bytes||
    !pm132_table_matches(&package_store,p,n)||!pm132_table_release(&package_store,p,n))return false;
 package_data=0;package_bytes=0;return true;
}
#endif
void *s132_pool_session_allocate(size_t n){
 return auth_context()?pm132_table_allocate(&session_store,n):0;
}
bool s132_pool_session_release(void *p,size_t n){
 return auth_context()&&pm132_table_release(&session_store,p,n);
}
bool s132_pool_session_resize(void *p,size_t old,size_t n){
 return auth_context()&&pm132_table_resize(&session_store,p,old,n);
}
bool s132_pool_session_matches(const void *p,size_t n){
 return auth_context()&&pm132_table_matches(&session_store,p,n);
}

static struct pm132_table_store *storage(unsigned kind){
 switch(kind){case 1:return &device_store;case 2:return &grant_store;case 3:return &volume_store;case 4:return &file_store[0];case 5:return &file_store[1];case 6:return &file_store[2];case 7:return &file_store[3];default:return 0;}
}
void *s132_pool_table_allocate(unsigned kind,size_t n){return auth_context()?pm132_table_allocate(storage(kind),n):0;}
bool s132_pool_table_release(unsigned kind,void *p,size_t n){return auth_context()&&pm132_table_release(storage(kind),p,n);}
bool s132_pool_table_resize(unsigned kind,void *p,size_t old,size_t n){return auth_context()&&pm132_table_resize(storage(kind),p,old,n);}

#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
void *s132_pool_stylefs_allocate(unsigned kind,size_t n){return kind<sizeof stylefs_store/sizeof *stylefs_store&&auth_context()&&pm132_table_matches(&stylefs_store[kind],0,0)?pm132_table_allocate(&stylefs_store[kind],n):0;}
bool s132_pool_stylefs_matches(unsigned kind,const void *p,size_t n){return kind<sizeof stylefs_store/sizeof *stylefs_store&&auth_context()&&pm132_table_matches(&stylefs_store[kind],p,n); }
bool s132_pool_stylefs_release(unsigned kind,void *p,size_t n){return kind<sizeof stylefs_store/sizeof *stylefs_store&&auth_context()&&pm132_table_release(&stylefs_store[kind],p,n); }
#endif
/* Historical non-dynamic adapter. Installed profile uses the owned
 * relocatable receipt ledger below. */
#ifndef STYLEOS_DYNAMIC_RUNTIME_132
bool s132_pool_root_acquire(uint32_t pages,struct pm132_lease *out){
 return auth_context()&&pages&&pages<=PG_TABLE_PAGES&&out&&!out->pa&&!out->generation&&!out->owner&&!out->pages&&
  pm132_acquire(&session_pool,ROOT_TABLE_OWNER,pages,out);
}
bool s132_pool_root_release(struct pm132_lease *l){
 if(!auth_context()||!l||l->owner!=ROOT_TABLE_OWNER||!l->pages||l->pages>PG_TABLE_PAGES||
    !pm132_release(&session_pool,ROOT_TABLE_OWNER,*l))return false;
 *l=(struct pm132_lease){0};return true;
}
bool s132_pool_roots_match(const struct pm132_lease *ls,size_t n){
 if(!auth_context()||!pm132_owner_matches(&session_pool,ROOT_TABLE_OWNER,ls,n))return false;
 for(size_t i=0;i<n;i++)if(ls[i].generation&&(!ls[i].pages||ls[i].pages>PG_TABLE_PAGES))return false;
 return true;
}
#endif

#ifdef STYLEOS_DYNAMIC_RUNTIME_132
/* One allocator policy for independently owned tables. No per-table
 * quotas. Growth/reclaim happens exclusively on the audited safe root. */
static void *runtime_allocate(void *ctx,size_t n){return auth_context()?pm132_table_allocate(ctx,n):0;}
static bool runtime_resize(void *ctx,void *p,size_t old,size_t n){return auth_context()&&pm132_table_resize(ctx,p,old,n);}
static void runtime_release(void *ctx,void *p,size_t n){
 if(!auth_context()||!pm132_table_release(ctx,p,n))arch_halt();
}
/* Independent exact-size receipt for pending session close. */
void *s132_pool_close_allocate(size_t n){
 if(!auth_context()||!n||close_storage||close_bytes||!pm132_table_matches(&runtime_store[16],0,0))return 0;
 void *p=pm132_table_allocate(&runtime_store[16],n);if(p){close_storage=p;close_bytes=n;}return p;
}
bool s132_pool_close_release(void *p,size_t n){
 if(!auth_context()||!p||p!=close_storage||n!=close_bytes||!pm132_table_release(&runtime_store[16],p,n))return false;
 close_storage=0;close_bytes=0;return true;
}
static struct kr132_allocator runtime_allocator(unsigned i){
 return (struct kr132_allocator){&runtime_store[i],runtime_allocate,runtime_release,runtime_resize};
}
/* Receipt records and allocated page tables share the same real PM132
 * pool, but have distinct owners. Only copied receipts leave this module.
 * Allocation writes a temporary receipt outside the pool before publish. */
static bool root_receipts_shape(void){
 const struct kr132_table *t=&root_receipts;
 return auth_context()&&kr132_enabled(t)&&kr132_shape(t,sizeof(struct pm132_lease))&&
    t->allocator.context==&runtime_store[11]&&t->allocator.allocate==runtime_allocate&&
    t->allocator.release==runtime_release&&t->allocator.resize==runtime_resize;
}
bool s132_pool_roots_match(void){
 if(!root_receipts_shape()||!pm132_owner_matches_table(&session_pool,ROOT_TABLE_OWNER,&runtime_store[11],
    root_receipts.data,(size_t)root_receipts.capacity))return false;
 const struct pm132_lease *ls=root_receipts.data;
 for(unsigned i=0;i<root_receipts.capacity;i++)if(ls[i].generation&&(!ls[i].pages||ls[i].pages>PG_TABLE_PAGES))return false;
 return true;
}
/* Caller has just proved s132_pool_roots_match, or succeeded in a mutation.
 * Serialized supervisor, no mutation or borrowed reference. */
struct pm132_lease s132_pool_root_get(unsigned id){
 if(!root_receipts_shape()||id>=root_receipts.capacity)return (struct pm132_lease){0};
 return ((const struct pm132_lease*)root_receipts.data)[id];
}
unsigned s132_pool_root_capacity(void){return root_receipts_shape()?root_receipts.capacity:0;}
bool s132_pool_root_acquire(unsigned id,uint32_t pages){
 if(!pages||pages>PG_TABLE_PAGES||!s132_pool_roots_match()||id>root_receipts.capacity||s132_pool_root_get(id).generation)return false;
 if(id==root_receipts.capacity&&!kr132_grow(&root_receipts,sizeof(struct pm132_lease)))return false;
 struct pm132_lease l={0};
 if(!pm132_acquire(&session_pool,ROOT_TABLE_OWNER,pages,&l)){
  kr132_reclaim(&root_receipts,sizeof l);return false;
 }
 ((struct pm132_lease*)root_receipts.data)[id]=l;
 if(!s132_pool_roots_match())arch_halt();
 return true;
}
bool s132_pool_root_release(unsigned id){
 if(!s132_pool_roots_match())return false;
 struct pm132_lease l=s132_pool_root_get(id);
 if(!l.generation||!pm132_release(&session_pool,ROOT_TABLE_OWNER,l))return false;
 kr132_zero((struct pm132_lease*)root_receipts.data+id,sizeof l);
 kr132_reclaim(&root_receipts,sizeof l);
 if(!s132_pool_roots_match())arch_halt();
 return true;
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Actual admitted supervisor pool; independent exact owners. */
struct nr132_bank *s132_pool_native_open(void){
 if(!auth_context()||native_roots132.backing||!s132_pool_roots_match()||root_receipts.capacity||
    !nb132_init_shared(&native_backing132,&session_pool,PM132_NATIVE_IMAGE_OWNER,PM132_NATIVE_METADATA_OWNER)||
    !nr132_bank_open(&native_roots132,&native_backing132,PM132_NATIVE_ROOT_OWNER)||
    !vm134_open(&native_vm134,&session_pool,PM132_VM_OWNER,PM132_VM_METADATA_OWNER,PM132_VM_RECEIPTS_OWNER,PM132_VM_SCRATCH_OWNER))return 0;
 native_backing132.image_source=&package_store;native_backing132.vm=&native_vm134;
 return &native_roots132;
}
bool s132_pool_native_matches(const struct nr132_bank *b){
 return auth_context()&&b==&native_roots132&&b->backing==&native_backing132&&
    native_backing132.backing==&session_pool&&native_backing132.metadata.pool==&session_pool&&
    native_backing132.image_source==&package_store&&native_backing132.vm==&native_vm134&&
    native_vm134.pool==&session_pool&&native_vm134.owner==PM132_VM_OWNER&&native_vm134.metadata.owner==PM132_VM_METADATA_OWNER&&
    native_vm134.receipts.owner==PM132_VM_RECEIPTS_OWNER&&native_vm134.scratch.owner==PM132_VM_SCRATCH_OWNER&&
    !native_backing132.excluded.start&&!native_backing132.excluded.end&&
    native_backing132.owner==PM132_NATIVE_IMAGE_OWNER&&native_backing132.metadata.owner==PM132_NATIVE_METADATA_OWNER&&
    b->store.owner==PM132_NATIVE_ROOT_OWNER&&b->store.pool==&session_pool&&
    !root_receipts.capacity&&s132_pool_roots_match();
}
#ifdef STYLEOS_PM132_NATIVE_ACCEPTANCE
bool s132_pool_accept_regions(void){
 if(!auth_context()||session_pool.count<2)return false;
 struct pm132_stats before,after;
 if(!pm132_stats(&session_pool,&before))return false;
 for(size_t i=0;i<session_pool.count;i++){
  struct pm132_lease l;
  if(!pm132_acquire_region(&session_pool,i,0x1327fff0u,1,&l))return false;
  const struct pm132_region *r=session_pool.regions+i;
  if(l.pa<r->pa||(l.pa-r->pa)/P>=r->pages)return false;
  volatile uint8_t *p=(void*)(uintptr_t)l.pa;
  if(p[0]||p[P-1])return false;
  p[0]=0x52;p[P-1]=0x76;
  if(p[0]!=0x52||p[P-1]!=0x76||!pm132_release(&session_pool,l.owner,l)||p[0]||p[P-1])return false;
  arch_puts("STYLEOS PM132 REGION LEASE index=");paging_hex(i);
  arch_puts(" pa=");paging_hex(l.pa);arch_putc('\n');
 }
 return pm132_stats(&session_pool,&after)&&before.used==after.used&&before.total==after.total;
}
#endif
struct ex133_context_storage *s132_pool_context_acquire(struct pm132_lease *lease){
 return auth_context()?ex133_context_bank_acquire(&explorer_context_bank,lease):0;
}
static void *explorer_catalog_allocate(void *ctx,size_t n){
 return auth_context()?ex133_catalog_allocate(ctx,n):0;
}
static void explorer_catalog_release(void *ctx,void *p,size_t n){
 if(!auth_context()||!ex133_catalog_release_exact(ctx,p,n))arch_halt();
}
static bool explorer_catalog_resize(void *ctx,void *p,size_t old,size_t n){
 return auth_context()&&ex133_catalog_resize(ctx,p,old,n);
}
bool s132_pool_context_catalog_bind(struct ex133_context_storage *s){
 return auth_context()&&ex133_catalog_bind(s,&explorer_catalog_bank,explorer_catalog_allocate,explorer_catalog_release,explorer_catalog_resize);
}
bool s132_pool_context_release(struct pm132_lease *lease){
 return auth_context()&&ex133_context_bank_release(&explorer_context_bank,lease);
}
void *s132_pool_capsule_allocate(void *ctx,size_t n){
 (void)ctx;return auth_context()?cap133_pool_allocate(&capsule_job_bank,n):0;
}
void s132_pool_capsule_release(void *ctx,void *p,size_t n){
 (void)ctx;if(!auth_context()||!cap133_pool_release(&capsule_job_bank,p,n))arch_halt();
}
bool s132_pool_native_stats(struct pm132_stats *s){return auth_context()&&pm132_stats(&session_pool,s);}
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
bool s132_pool_thread_bind(struct kr132_table *t){
 if(!auth_context()||!t||thread_table||!pm132_table_matches(&runtime_store[14],0,0)||!kr132_configure(t,runtime_allocator(14)))return false;
 thread_table=t;return true;
}
bool s132_pool_thread_empty(void){
 return auth_context()&&thread_table&&!thread_table->capacity&&!thread_table->data&&pm132_table_matches(&runtime_store[14],0,0);
}
void *s132_pool_wave_allocate(size_t bytes){
 if(!auth_context()||!bytes||wave_storage||wave_bytes||!pm132_table_matches(&runtime_store[13],0,0))return 0;
 void *p=pm132_table_allocate(&runtime_store[13],bytes);if(!p)return 0;
 wave_storage=p;wave_bytes=bytes;return p;
}
#endif
bool s132_pool_scheduler_bind(struct ps_dispatcher *d,struct rt862_bank *b){
 const struct dpr_service *service=dpr_global_state();
 if(!auth_context()||!d||!b||!service||scheduler_table||cpu_table||d!=&service->dispatcher||
    !pm132_table_matches(&runtime_store[6],0,0)||!pm132_table_matches(&runtime_store[7],0,0)||
    !ps_configure(d,runtime_allocator(6))||!rt862_bank_configure(b,service,runtime_allocator(7)))return false;
 scheduler_table=&d->dynamic_slots;cpu_table=&b->dynamic_slots;return true;
}
bool s132_pool_fx_configure(struct s849_bank *b){
 if(!auth_context()||!b||fx_table||!pm132_table_matches(&runtime_store[5],0,0)||
    !s849_configure(b,runtime_allocator(5)))return false;
 fx_table=&b->dynamic;return true;
}
bool s132_pool_fx_matches(const struct s849_bank *b){
 if(!auth_context()||!b||fx_table!=&b->dynamic||!kr132_shape(fx_table,sizeof(struct s849_slot))||
    fx_table->allocator.context!=&runtime_store[5]||fx_table->allocator.allocate!=runtime_allocate||
    fx_table->allocator.release!=runtime_release||fx_table->allocator.resize!=runtime_resize)return false;
 return pm132_table_matches(&runtime_store[5],fx_table->data,(size_t)fx_table->capacity*sizeof(struct s849_slot));
}
bool s132_pool_drop_bind(struct dd_service *s){
 if(!auth_context()||!s||drop_table||!pm132_table_matches(&runtime_store[15],0,0)||!dd_configure(s,runtime_allocator(15)))return false;
 drop_table=&s->transfers;return true;
}
bool s132_pool_runtime_bind(void){
 struct pr_table *p=pr_global();struct ws_service *w=ws_global();
 struct usr_runtime *u=(struct usr_runtime*)usr_global();struct nwc_service *n=(struct nwc_service*)nwc_global();
 if(!auth_context()||!u||!n||pr_snapshot(p,0,0,true)||ws_snapshot(w,0,0)||nwc_port_count(n)||u->next_session!=1)return false;
 for(unsigned i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid)return false;
 return kr132_configure(&p->dynamic_processes,runtime_allocator(0))&&
  kr132_configure(&w->dynamic_windows,runtime_allocator(1))&&
  kr132_configure(&u->dynamic_owners,runtime_allocator(2))&&
  kr132_configure(&n->dynamic_ports,runtime_allocator(3))&&
  kr132_configure(&n->dynamic_input,runtime_allocator(12))&&
  kr132_configure(&park_table,runtime_allocator(4))&&
  kr132_configure(&explorer_live_table,runtime_allocator(8))&&
  kr132_configure(&approval_live_table,runtime_allocator(10))&&
  kr132_configure(&root_receipts,runtime_allocator(11));
}
/* Parked Explorer records are supervisor metadata only; no old mount or
 * capability survives. Validate exact allocator/lease before returning it. */
struct kr132_table *s132_pool_park_table(void){
 if(!auth_context()||!kr132_shape(&park_table,sizeof(struct ex132_park))||
    park_table.allocator.context!=&runtime_store[4]||
    park_table.allocator.allocate!=runtime_allocate||park_table.allocator.release!=runtime_release||
    park_table.allocator.resize!=runtime_resize||
    !pm132_table_matches(&runtime_store[4],park_table.data,(size_t)park_table.capacity*sizeof(struct ex132_park)))return 0;
 return &park_table;
}
/* Exact independently owned live system Explorer records. The record
 * indices are not process slots, and no borrowed pointer crosses growth. */
struct kr132_table *s132_pool_explorer_live_table(void){
 const struct kr132_table *t=&explorer_live_table;
 if(!auth_context()||!kr132_shape(t,sizeof(struct s865_window_launch))||
    t->allocator.context!=&runtime_store[8]||t->allocator.allocate!=runtime_allocate||
    t->allocator.release!=runtime_release||t->allocator.resize!=runtime_resize||
    !pm132_table_matches(&runtime_store[8],t->data,(size_t)t->capacity*sizeof(struct s865_window_launch)))return 0;
 return &explorer_live_table;
}
bool s132_pool_approval_bind(struct ntr104_registry *r){
 if(!auth_context()||!r||approval_registry||!pm132_table_matches(&runtime_store[9],0,0)||
    !ntr104_configure(r,runtime_allocator(9)))return false;
 approval_registry=r;return true;
}
struct kr132_table *s132_pool_approval_live_table(void){
 const struct kr132_table *t=&approval_live_table;
 if(!auth_context()||!kr132_shape(t,sizeof(struct s865_window_launch))||
    t->allocator.context!=&runtime_store[10]||t->allocator.allocate!=runtime_allocate||
    t->allocator.release!=runtime_release||t->allocator.resize!=runtime_resize||
    !pm132_table_matches(&runtime_store[10],t->data,(size_t)t->capacity*sizeof(struct s865_window_launch)))return 0;
 return &approval_live_table;
}
bool s132_pool_runtime_matches(void){
 const struct usr_runtime *u=usr_global();const struct nwc_service *n=nwc_global();
 if(!auth_context()||!u||!n)return false;
 const struct kr132_table *tables[]={&pr_global()->dynamic_processes,&ws_global()->dynamic_windows,&u->dynamic_owners,&n->dynamic_ports,&park_table};
 const size_t widths[]={sizeof(struct pr_entry),sizeof(struct ws_window),sizeof(struct usr_owner),sizeof(struct nwc_port),sizeof(struct ex132_park)};
 struct pm132_table_binding bindings[17];
 for(unsigned i=0;i<5;i++){
  const struct kr132_table *t=tables[i];
  if(!kr132_shape(t,widths[i])||t->allocator.context!=&runtime_store[i]||
     t->allocator.allocate!=runtime_allocate||t->allocator.release!=runtime_release||t->allocator.resize!=runtime_resize)return false;
  bindings[i]=(struct pm132_table_binding){&runtime_store[i],t->data,(size_t)t->capacity*widths[i]};
 }
 if(fx_table&&(!kr132_shape(fx_table,sizeof(struct s849_slot))||
    fx_table->allocator.context!=&runtime_store[5]||fx_table->allocator.allocate!=runtime_allocate||
    fx_table->allocator.release!=runtime_release||fx_table->allocator.resize!=runtime_resize))return false;
 bindings[5]=(struct pm132_table_binding){&runtime_store[5],fx_table?fx_table->data:0,
  fx_table?(size_t)fx_table->capacity*sizeof(struct s849_slot):0};
 const struct kr132_table *sched[]={scheduler_table,cpu_table};
 const size_t widths2[]={sizeof(struct ps_slot),sizeof(struct rt862_bank_slot)};
 if(!scheduler_table!=!cpu_table)return false;
 for(unsigned i=0;i<2;i++){
  const struct kr132_table *t=sched[i];
  if(t&&(!kr132_shape(t,widths2[i])||t->allocator.context!=&runtime_store[6+i]||
    t->allocator.allocate!=runtime_allocate||t->allocator.release!=runtime_release||t->allocator.resize!=runtime_resize))return false;
  bindings[6+i]=(struct pm132_table_binding){&runtime_store[6+i],t?t->data:0,t?(size_t)t->capacity*widths2[i]:0};
 }
 const struct kr132_table *live=&explorer_live_table;
 if(!kr132_shape(live,sizeof(struct s865_window_launch))||
    live->allocator.context!=&runtime_store[8]||live->allocator.allocate!=runtime_allocate||
    live->allocator.release!=runtime_release||live->allocator.resize!=runtime_resize)return false;
 bindings[8]=(struct pm132_table_binding){&runtime_store[8],live->data,(size_t)live->capacity*sizeof(struct s865_window_launch)};
 const struct kr132_table *approval=approval_registry?&approval_registry->dynamic:0;
 if(approval&&(!kr132_shape(approval,sizeof(struct ntr104_record))||
    approval->allocator.context!=&runtime_store[9]||approval->allocator.allocate!=runtime_allocate||
    approval->allocator.release!=runtime_release||approval->allocator.resize!=runtime_resize))return false;
 bindings[9]=(struct pm132_table_binding){&runtime_store[9],approval?approval->data:0,
  approval?(size_t)approval->capacity*sizeof(struct ntr104_record):0};
 const struct kr132_table *al=&approval_live_table;
 if(!kr132_shape(al,sizeof(struct s865_window_launch))||
    al->allocator.context!=&runtime_store[10]||al->allocator.allocate!=runtime_allocate||
    al->allocator.release!=runtime_release||al->allocator.resize!=runtime_resize)return false;
 bindings[10]=(struct pm132_table_binding){&runtime_store[10],al->data,(size_t)al->capacity*sizeof(struct s865_window_launch)};
 if(!root_receipts_shape())return false;
 bindings[11]=(struct pm132_table_binding){&runtime_store[11],root_receipts.data,(size_t)root_receipts.capacity*sizeof(struct pm132_lease)};
 const struct kr132_table *input=&n->dynamic_input;
 if(!kr132_shape(input,sizeof(struct nwc_pending))||input->allocator.context!=&runtime_store[12]||
    input->allocator.allocate!=runtime_allocate||input->allocator.release!=runtime_release||input->allocator.resize!=runtime_resize)return false;
 bindings[12]=(struct pm132_table_binding){&runtime_store[12],input->data,(size_t)input->capacity*sizeof(struct nwc_pending)};
 bindings[13]=(struct pm132_table_binding){&runtime_store[13],wave_storage,wave_bytes};
 #ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(thread_table&&(!kr132_shape(thread_table,sizeof(struct th132_record))||thread_table->allocator.context!=&runtime_store[14]||
    thread_table->allocator.allocate!=runtime_allocate||thread_table->allocator.release!=runtime_release||thread_table->allocator.resize!=runtime_resize))return false;
 bindings[14]=(struct pm132_table_binding){&runtime_store[14],thread_table?thread_table->data:0,thread_table?(size_t)thread_table->capacity*sizeof(struct th132_record):0};
#else
 bindings[14]=(struct pm132_table_binding){&runtime_store[14],0,0};
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!pm132_table_matches(&package_store,package_data,package_bytes)||!ex133_context_bank_audit(&explorer_context_bank)||!ex133_context_bank_audit(&explorer_catalog_bank)||!cap133_pool_audit(&capsule_job_bank))return false;
#endif
 if(drop_table&&(!kr132_shape(drop_table,sizeof(struct dd_transfer))||drop_table->allocator.context!=&runtime_store[15]||
    drop_table->allocator.allocate!=runtime_allocate||drop_table->allocator.release!=runtime_release||drop_table->allocator.resize!=runtime_resize))return false;
 bindings[15]=(struct pm132_table_binding){&runtime_store[15],drop_table?drop_table->data:0,drop_table?(size_t)drop_table->capacity*sizeof(struct dd_transfer):0};
 bindings[16]=(struct pm132_table_binding){&runtime_store[16],close_storage,close_bytes};
 if(!pm132_tables_match(&session_pool,bindings,sizeof bindings/sizeof *bindings))return false;
 if(scheduler_table&&(scheduler_last[0]!=scheduler_table->capacity||scheduler_last[1]!=cpu_table->capacity)){
  arch_puts("STYLEOS PM132 SCHEDULER CAP");
  for(unsigned i=0;i<2;i++){
   scheduler_last[i]=sched[i]->capacity;arch_putc(' ');
   for(int sh=28;sh>=0;sh-=4)arch_putc("0123456789abcdef"[(sched[i]->capacity>>sh)&15]);
  }
  arch_putc('\n');
 }
 bool changed=false;for(unsigned i=0;i<4;i++)if(runtime_last_capacity[i]!=tables[i]->capacity)changed=true;
 if(changed){
  arch_puts("STYLEOS PM132 DYNAMIC CAP");
  for(unsigned i=0;i<4;i++){
   runtime_last_capacity[i]=tables[i]->capacity;arch_putc(' ');
   for(int sh=28;sh>=0;sh-=4)arch_putc("0123456789abcdef"[(tables[i]->capacity>>sh)&15]);
  }
  arch_putc('\n');
 }
 return true;
}

#endif
