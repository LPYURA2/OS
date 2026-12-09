/* Exact installed reservation and post-EBS proof. Host stub maps only
 * primary metadata storage; other physical addresses are never dereferenced. */
#define _GNU_SOURCE
#include "../boot/x86_64/physical_pool_132.h"
#include "../boot/x86_64/cpu_inventory_132.h"
#include <styleos/boot_root_storage_132.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
struct pm132 *s132_pool_start_model(const struct pg_plan *,uint64_t);
void arch_puts(const char *s){(void)s;}
void arch_putc(char c){(void)c;}
void paging_hex(uint64_t n){(void)n;}
#define MIB UINT64_C(1048576)
#define P UINT64_C(4096)
static struct efi_memory_descriptor fw[550];
static size_t nr;
static unsigned allocations,alloc_buffers,free_buffers;
static bool inherited_allowed,grow_map,exhaust_map,large_map,fragmented;
#define PRIMARY UINT64_C(0x200000000000)
#define EXTRA_FRAGMENTS 128u
static unsigned growths;
static unsigned inherited_checks;
/* This test only exercises ownership/commit logic; no host CR3 or physical
 * address access. Actual inherited translations are checked in QEMU. */
enum pg_error arch_paging_attest_reserved_writable(struct pg_experiment *p,struct boot_range range){
 assert(p&&p->evidence&&range.start>=fw[0].physical_start&&range.end<=fw[0].physical_start+fw[0].number_of_pages*P);
 ++inherited_checks;return inherited_allowed?PG_OK:PG_PLATFORM;
}
static EFI_STATUS EFIAPI getmap(UINTN *n,struct efi_memory_descriptor *out,UINTN *key,UINTN *stride,uint32_t *version){
 *stride=large_map?4096:sizeof fw[0];*version=1;*key=1;
 /* Firmware map growth after the first real reservation, beyond the
  * initial headroom. New query must not reserve the primary twice. */
 if(out&&allocations==1&&(exhaust_map||(grow_map&&!growths))){
  ++growths;*n+=sizeof fw[0]*64;return EFI_BUFFER_TOO_SMALL;
 }
 const size_t count=large_map?2051:nr;
 const UINTN bytes=count * (*stride);
 if(!out||*n<bytes){*n=bytes;return EFI_BUFFER_TOO_SMALL;}
 *n=bytes;
 if(!large_map)memcpy(out,fw,*n);
 else {
  memset(out,0,*n);
  for(size_t i=0;i<count;i++){
   struct efi_memory_descriptor d=i<nr?fw[i]:(struct efi_memory_descriptor){.type=6,.physical_start=UINT64_C(0x600000000)+(count-i)*P,.number_of_pages=1,.attribute=UINT64_C(0x8000000000000008)};
   memcpy((unsigned char*)out+i * (*stride),&d,sizeof d);
  }
 }
 return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI alloc_pool(uint32_t type,UINTN n,void **out){assert(type==2);++alloc_buffers;*out=malloc(n);return *out?EFI_SUCCESS:EFI_OUT_OF_RESOURCES;}
static EFI_STATUS EFIAPI free_pool(void *p){++free_buffers;free(p);return EFI_SUCCESS;}
static EFI_STATUS EFIAPI alloc(uint32_t type,uint32_t mem,UINTN pages,uint64_t *a){
 assert(type==2&&mem==2&&pages&&(*a&(PG_LARGE_PAGE-1))==0);
 uint64_t end=*a+pages*P;
 for(size_t i=0;i<nr;i++){
  struct efi_memory_descriptor old=fw[i];uint64_t hi=old.physical_start+old.number_of_pages*P;
  if(old.type!=7||old.attribute!=8||*a<old.physical_start||end>hi)continue;
  if(!allocations||fragmented){size_t bytes=fragmented?pages*P:2*MIB;void *v=mmap((void*)(uintptr_t)*a,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE|MAP_NORESERVE,-1,0);assert(v==(void*)(uintptr_t)*a);}
  ++allocations;assert(nr+2<=sizeof fw/sizeof fw[0]);
  fw[i]=(struct efi_memory_descriptor){.type=2,.physical_start=*a,.number_of_pages=pages,.attribute=8};
  if(old.physical_start<*a)fw[nr++]=(struct efi_memory_descriptor){.type=7,.physical_start=old.physical_start,.number_of_pages=(*a-old.physical_start)/P,.attribute=8};
  if(end<hi)fw[nr++]=(struct efi_memory_descriptor){.type=7,.physical_start=end,.number_of_pages=(hi-end)/P,.attribute=8};
  return EFI_SUCCESS;
 }
 return EFI_OUT_OF_RESOURCES;
}
static EFI_STATUS EFIAPI release(uint64_t a,UINTN n){(void)a;(void)n;return EFI_ABORTED;}
static void sipi_proof(void){
 struct efi_memory_descriptor d={.type=2,.physical_start=0x80000,.number_of_pages=3,.attribute=8};
 struct boot_range a={0x80000,0x83000},desc={0};uint64_t attr=0;
 struct boot_memory_map map={.reserved={a},.nr_reserved=1};
 struct boot_info boot={.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof boot,.arch=STYLEOS_ARCH_X86_64,.platform=STYLEOS_PLATFORM_UEFI,.flags=STYLEOS_BOOT_EXITED_SERVICES,.memory_map=(uintptr_t)&d,.memory_map_size=sizeof d,.descriptor_size=sizeof d,.descriptor_version=1};
 struct boot_memory_evidence e={.live={{0x100000,0x110000},{0x102000,0x104000},{0x104000,0x104100},{(uintptr_t)&d,(uintptr_t)&d+sizeof d}},.workspace={0x105000,0x106000},.map=&map};
 assert(pm132_efi_sipi_proof(&e,&boot,a,&desc,&attr)&&desc.start==a.start&&desc.end==a.end&&attr==8);
 assert(!pm132_efi_reserved_proof(&e,&boot,a,&desc,&attr));
 assert(!pm132_efi_sipi_proof(&e,&boot,(struct boot_range){0x80000,0x82000},&desc,&attr));
 assert(!pm132_efi_sipi_proof(&e,&boot,(struct boot_range){0x9f000,0xa2000},&desc,&attr));
 d.type=7;assert(!pm132_efi_sipi_proof(&e,&boot,a,&desc,&attr));d.type=2;
 d.attribute=1;assert(!pm132_efi_sipi_proof(&e,&boot,a,&desc,&attr));d.attribute=8;
 map.candidates[0]=a;map.nr_candidates=1;assert(!pm132_efi_sipi_proof(&e,&boot,a,&desc,&attr));map.nr_candidates=0;
 e.workspace=a;assert(!pm132_efi_sipi_proof(&e,&boot,a,&desc,&attr));
 puts("PM132 SIPI exact low-page proof and ordinary-allocator exclusion PASS (host model)");
}
int main(int argc,char **argv){
 if(argc>1&&!strcmp(argv[1],"sipi")){sipi_proof();return 0;}
 large_map=argc>1&&!strcmp(argv[1],"large-map");
 fragmented=argc>1&&!strcmp(argv[1],"fragmented");
 grow_map=argc>1&&!strcmp(argv[1],"grow");exhaust_map=argc>1&&!strcmp(argv[1],"exhaust");
 fw[0]=(struct efi_memory_descriptor){.type=7,.physical_start=PRIMARY,.number_of_pages=(fragmented?320:256)*MIB/P,.attribute=8};
 fw[1]=(struct efi_memory_descriptor){.type=7,.physical_start=fragmented?PRIMARY+UINT64_C(0x40000000):UINT64_C(0x02000000),.number_of_pages=192*MIB/P,.attribute=8};
 fw[2]=(struct efi_memory_descriptor){.type=7,.physical_start=fragmented?PRIMARY+UINT64_C(0x80000000):UINT64_C(0x200000000),.number_of_pages=80*MIB/P,.attribute=8};
 fw[3]=(struct efi_memory_descriptor){.type=6,.physical_start=UINT64_C(0x300000000),.number_of_pages=512*MIB/P,.attribute=UINT64_C(0x8000000000000008)};
 fw[4]=(struct efi_memory_descriptor){.type=7,.physical_start=UINT64_C(0x400000000),.number_of_pages=512*MIB/P,.attribute=1};
 nr=5;
 if(fragmented)for(size_t i=0;i<EXTRA_FRAGMENTS;i++)fw[nr++]=(struct efi_memory_descriptor){.type=7,.physical_start=PRIMARY+UINT64_C(0xc0000000)+i*128*MIB,.number_of_pages=(2+2*(i%3))*MIB/P,.attribute=8};
 if(argc>1&&!strcmp(argv[1],"many"))for(size_t i=0;i<512;i++)
  fw[nr++]=(struct efi_memory_descriptor){.type=6,.physical_start=UINT64_C(0x500000000)+i*P,.number_of_pages=1,.attribute=UINT64_C(0x8000000000000008)};
 struct efi_boot_services bs={.allocate_pages=(void*)alloc,.free_pages=(void*)release,.get_memory_map=getmap,.allocate_pool=alloc_pool,.free_pool=free_pool};
 if(exhaust_map){assert(s132_pool_reserve(&bs)==EFI_ABORTED&&allocations==1&&growths>1&&alloc_buffers==free_buffers);puts("PM132 map growth exhaustion: fatal partial reservation, no duplicate primary PASS");return 0;}
 bool roster_case=argc>1&&!strcmp(argv[1],"roster");
 const size_t cpu_n=4096;
 uint32_t id=999;
 assert(!s132_pool_cpu_count()&&!s132_pool_cpu_id(0,&id)&&id==999);
 if(roster_case){
  struct cpu132_info *v=calloc(cpu_n+1,sizeof *v);assert(v);
  struct cpu132_summary sum={.present=cpu_n+1,.enabled=cpu_n,.healthy_enabled=cpu_n,.bsp_id=17*17+2};
  for(size_t i=0;i<=cpu_n;i++)v[i]=(struct cpu132_info){.id=17*i+2,.flags=i==cpu_n?4:i==17?7:6};
  v[1].id=v[0].id;assert(s132_pool_reserve_roster(&bs,v,&sum)==EFI_INVALID_PARAMETER&&!allocations);v[1].id=19;
  v[1].flags=2;assert(s132_pool_reserve_roster(&bs,v,&sum)==EFI_INVALID_PARAMETER&&!allocations);v[1].flags=6;
  assert(s132_pool_reserve_roster(&bs,v,&sum)==EFI_SUCCESS);memset(v,0,(cpu_n+1)*sizeof *v);free(v);
 }else assert(s132_pool_reserve(&bs)==EFI_SUCCESS);
 assert(allocations==3+(fragmented?EXTRA_FRAGMENTS:0)&&alloc_buffers==free_buffers);
 assert(!s132_pool_cpu_count()&&!s132_pool_cpu_id(0,&id)&&id==999);
 assert(grow_map?(growths==1&&alloc_buffers==2):growths==0);
 assert(fw[0].number_of_pages==256*MIB/P&&fw[1].number_of_pages==(fragmented?192:128)*MIB/P&&fw[2].number_of_pages==80*MIB/P);
 if(large_map)puts("PM132 >8 MiB firmware scratch allocation and exact claims PASS");
 struct boot_memory_map map={0};
 for(size_t i=0;i<nr;i++)if(fw[i].type==2)map.reserved[map.nr_reserved++]=(struct boot_range){fw[i].physical_start,fw[i].physical_start+fw[i].number_of_pages*P};
 struct boot_info boot={.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof boot,.arch=STYLEOS_ARCH_X86_64,.platform=STYLEOS_PLATFORM_UEFI,.flags=STYLEOS_BOOT_EXITED_SERVICES,.memory_map=(uintptr_t)fw,.memory_map_size=nr*sizeof fw[0],.descriptor_size=sizeof fw[0],.descriptor_version=1};
 struct boot_memory_evidence e={.live={{0x100000,0x110000},{0x102000,0x104000},{0x104000,0x104100},{(uintptr_t)fw,(uintptr_t)fw+nr*sizeof fw[0]}},.workspace={0x105000,0x106000},.map=&map};
 struct boot_range main={0};const struct boot_range *more=0;size_t n=99;
 struct pg_experiment experiment={.evidence=&e};struct pm132_boot_layout layout={0},saved={0};
 assert(s132_pool_admit(&e,&boot,&main)&&main.start==fw[0].physical_start&&main.end-main.start==256*MIB);
 assert(!s132_pool_admit_more(&e,&boot,&experiment,&more,&n)&&!more&&n==99);
 inherited_allowed=true;
 fw[2].type=7;assert(!s132_pool_admit_more(&e,&boot,&experiment,&more,&n)&&!more&&n==99);fw[2].type=2;
 map.candidates[0]=map.reserved[1];map.nr_candidates=1;assert(!s132_pool_admit_more(&e,&boot,&experiment,&more,&n)&&!more&&n==99);map.nr_candidates=0;
 assert(s132_pool_admit_more(&e,&boot,&experiment,&more,&n)&&n==2+(fragmented?EXTRA_FRAGMENTS:0)&&more[0].start==fw[1].physical_start&&more[1].start==fw[2].physical_start);
 assert(more[0].end-more[0].start==(fragmented?192:128)*MIB&&more[1].end-more[1].start==80*MIB);
 assert(!s132_pool_admit_more(&e,&boot,&experiment,&more,&n));
 if(roster_case){
  assert(s132_pool_cpu_count()==cpu_n&&s132_pool_cpu_id(0,&id)&&id==17*17+2);
  for(size_t i=1;i<cpu_n;i++)assert(s132_pool_cpu_id(i,&id)&&id==17*(i<=17?i-1:i)+2);
  assert(!s132_pool_cpu_id(cpu_n,&id)&&!s132_pool_cpu_id(0,0));
  puts("PM132 CPU roster: 4096 enabled sparse IDs, BSP first, disabled/duplicate/unhealthy refusal, copied before EBS and admitted afterwards PASS (host model)");
 }else assert(!s132_pool_cpu_count());
 unsigned before=inherited_checks;inherited_allowed=false;
 assert(!s132_pool_boot_layout_get(&layout));
 assert(!s132_pool_boot_layout(&experiment,48,54,false,&layout)&&inherited_checks==before+1);
 inherited_allowed=true;
 assert(!s132_pool_boot_layout(&experiment,256*MIB/P,54,false,&layout)&&inherited_checks==before+1);
 assert(s132_pool_boot_layout(&experiment,48,54,false,&layout)&&!s132_pool_boot_layout_get(&saved));
 assert(layout.apic.end-layout.apic.start==48*P&&layout.desktop.end-layout.desktop.start==54*P&&layout.desktop.end==main.end&&layout.usable.start==main.start);
 assert(s132_pool_boot_layout(&experiment,48,54,true,&layout)&&s132_pool_boot_layout_get(&saved)&&!memcmp(&layout,&saved,sizeof layout));
 assert(!s132_pool_boot_layout(&experiment,49,55,true,&layout)&&inherited_checks==before+3);
 puts("PM132 exact boot layout: refused inherited proof and exhausted reservation, preview/commit once, 48+54 disjoint pages PASS (host model)");
 if(fragmented){
  struct pg_mapping *v=s132_pool_large_maps();assert(v&&n==EXTRA_FRAGMENTS+2);
  for(size_t i=0;i<n;i++)v[i]=(struct pg_mapping){more[i].start,more[i].start,more[i].end-more[i].start,PG_WRITE|PG_KERNEL_LARGE};
  struct pg_mapping *ordinary=s132_pool_ordinary_maps(2);assert(ordinary&&!s132_pool_ordinary_maps(2));
  ordinary[0]=(struct pg_mapping){0x400000,0x400000,P,PG_EXEC};
  ordinary[1]=(struct pg_mapping){0x401000,0x401000,P,PG_WRITE};
  struct pg_plan plan={.arch=PG_X86,.pa_bits=48,.count=1,.probe=PG_PROBE,.large_prefix=v,.large_count=n,
   .ordinary_prefix=ordinary,.ordinary_count=2,
   .maps={{main.start,main.start,main.end-main.start,PG_WRITE|PG_KERNEL_LARGE}}};
  plan.capacity=54;plan.tables_pa=layout.desktop.start;plan.tables=(void*)(uintptr_t)plan.tables_pa;
  struct pg_result built=pg_build_sized(&plan);assert(built.error==PG_OK&&pg_x64_table_order(&plan,built.used));
  struct pm132 *pool=s132_pool_start_model(&plan,built.root);assert(pool&&pool->count==n+1);
  struct pm132_stats st;assert(pm132_stats(pool,&st)&&!st.used&&st.total==st.free);
  uint64_t expected=0;
  for(size_t i=0;i<pool->count;i++){
   const struct pm132_region *r=&pool->regions[i];struct pm132_lease l={0};
   assert(r->pa>=main.start+P||i);expected+=r->pages;
   assert(pm132_acquire_region(pool,i,42,1,&l)&&l.pa==r->pa);
   assert(pm132_release(pool,42,l));
  }
  assert(pm132_stats(pool,&st)&&!st.used&&st.free==expected);
  printf("PM132 fragmented: %zu exact firmware claims, %zu supervisor mappings, all regions allocated and reclaimed PASS (host model)\n",n+1,pg_plan_count(&plan));
  /* Preserve the retained receipt vector until all regions have been unmapped. */
  for(size_t i=0;i<n;i++)assert(!munmap((void*)(uintptr_t)more[i].start,more[i].end-more[i].start));
  assert(!munmap((void*)(uintptr_t)main.start,main.end-main.start));
 }else assert(!munmap((void*)(uintptr_t)main.start,2*MIB));
 puts("PM132 installed firmware: global 64 MiB reserve, exact WB claims; runtime/UC exclusion, changed descriptor/candidate refusal, exact final-map proof PASS");
 return 0;
}
