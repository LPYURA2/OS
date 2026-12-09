#include <styleos/uefi_memory_map.h>
#include <styleos/apic_pe_842.h>
#define P UINT64_C(4096)
#ifdef STYLEOS_CLEAN_INSTALLED_130
bool s132_pool_admit(const struct boot_memory_evidence *,const struct boot_info *,struct boot_range *);
#endif
#if defined(STYLEOS_TEST_PHYSICAL_ARENA_844) || (defined(STYLEOS_TEST_RUNTIME_ARENA_858) || defined(STYLEOS_OWNED_SHELL_865))
bool s844_admit_efi(const struct boot_memory_evidence *,const struct boot_info *,struct boot_range *);
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/desktop_display.h>
#include <styleos/user_root_846.h>
#include <styleos/boot_root_storage_132.h>
#include <styleos/native_ap_132.h>
bool s132_pool_admit_more(const struct boot_memory_evidence *,const struct boot_info *,struct pg_experiment *,const struct boot_range **,size_t *);
struct pg_mapping *s132_pool_large_maps(void);
struct pg_mapping *s132_pool_ordinary_maps(size_t);
static bool root_demand(const struct pg_plan *base,uint64_t lapic,uint64_t io,size_t *apic,size_t *desktop){
 const struct desktop_surface *s=desktop_platform_surface();
 if(!desktop_surface_valid(s)||s->base&(P-1)||base->count>PG_MAX_MAPS-6)return false;
 struct pg_plan plan=*base;
 uint64_t bytes=(UINT64_C(4)*s->stride*s->height+P-1)&~(P-1);
 plan.maps[plan.count++]=(struct pg_mapping){lapic,lapic,P,PG_WRITE};
 plan.maps[plan.count++]=(struct pg_mapping){io,io,P,PG_WRITE};
 *apic=pg_x64_table_demand(&plan);
 plan.maps[plan.count++]=(struct pg_mapping){s->base,s->base,bytes,PG_WRITE};
 for(unsigned i=0;i<3;i++)plan.maps[plan.count++]=(struct pg_mapping){S846_IST+3*i*P,0,P,PG_WRITE};
 *desktop=pg_x64_table_demand(&plan);
 return *apic&&*desktop;
}
static bool runtime_root(const struct pg_plan *plan,const struct boot_memory_map *map,const struct s842_cache *cache,
 uint64_t lapic,uint64_t io,struct pg_experiment *p,struct s842_root *out,bool commit){
 size_t apic=0,desktop=0;struct pm132_boot_layout layout;
 if(!root_demand(plan,lapic,io,&apic,&desktop)||!s132_pool_boot_layout(p,apic,desktop,false,&layout))return false;
 struct pg_plan v=*plan;
 v.tables=(void *)(uintptr_t)layout.apic.start;v.tables_pa=layout.apic.start;v.capacity=apic;
 if(!s842_build_sized(&v,map,cache,lapic,io,out)||!out->pool_tables||out->built.used!=apic)return false;
 return !commit||s132_pool_boot_layout(p,apic,desktop,true,&layout);
}
#endif
static bool inside(struct boot_range a,struct boot_range b){return a.start<a.end&&b.start<=a.start&&a.end<=b.end;}
static bool overlap(struct boot_range a,struct boot_range b){return a.start<b.end&&b.start<a.end;}
static bool reserved_ram(const struct boot_memory_map *m,struct boot_range r,bool loader_proved){
 bool ram=false,reserved=false;
 if(!bm_map_shape(m)||r.start>=r.end)return false;
 for(size_t i=0;i<m->nr_ram;i++){if(BM_RAM(m)[i].start>=BM_RAM(m)[i].end)return false;ram|=inside(r,BM_RAM(m)[i]);}
 for(size_t i=0;i<m->nr_reserved;i++){if(BM_RESERVED(m)[i].start>=BM_RESERVED(m)[i].end)return false;reserved|=inside(r,BM_RESERVED(m)[i]);}
 for(size_t i=0;i<m->nr_candidates;i++){if(BM_CANDIDATES(m)[i].start>=BM_CANDIDATES(m)[i].end||overlap(r,BM_CANDIDATES(m)[i]))return false;}
 return (ram||loader_proved)&&reserved;
}
static bool build_pe(const struct s790_low_request *pe,
 const struct boot_memory_map *map,const struct s842_cache *cache,
 const struct acpi806_topology *t,uint64_t msr,struct s842_root *out,bool loader_proved,struct boot_range extra,struct boot_range large,const struct boot_range *more,size_t count,struct pg_experiment *experiment){
 if(!out)return false;
 *out=(struct s842_root){0};
 if(!pe||!cache||!t||cache->bits<36||cache->bits>52||t->ioapic_count!=1||t->iso_count>ACPI806_MAX_ISO)return false;
 if(t->enabled_lapics!=1
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    &&!(experiment&&s132_ap_reserved(t->enabled_lapics))
#endif
    )return false;
 /* xAPIC only. MSR base must match the validated MADT; no invented IOAPIC pin count. */
 uint64_t mask=((UINT64_C(1)<<cache->bits)-1)&~(P-1);
 if(!(msr&(1u<<11))||(msr&(1u<<10))||(msr&mask)!=t->lapic_physical||(msr&~(mask|UINT64_C(0x900))))return false;
 uint64_t lapic=t->lapic_physical,io=t->ioapic[0].physical;
 if(!lapic||!io||lapic==io||(lapic|io)&(P-1)||t->ioapic[0].id>15)return false;
 if(pe->boot_stack.end>UINT64_MAX-(P-1)||pe->boot_stack.start>=pe->boot_stack.end)return false;
 struct boot_range stack={pe->boot_stack.start&~(P-1),(pe->boot_stack.end+P-1)&~(P-1)};
 if(!reserved_ram(map,pe->image,loader_proved)||!reserved_ram(map,stack,loader_proved))return false;
 struct pg_plan plan;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(experiment){
  if(!s790_plan_owned_low(pe,&plan))return false;
 }else
#endif
 {
  if(pe->owned_tables_pa>UINT64_MAX-PG_TABLE_BYTES)return false;
  struct boot_range tables={pe->owned_tables_pa,pe->owned_tables_pa+PG_TABLE_BYTES};
  if(!inside(tables,pe->image)||overlap(tables,stack))return false;
  struct s790_low_result low;
  if(!s790_prepare_owned_low(pe,&low)||!s790_audit_owned_low(&low,pe->required_exec,pe->required_write,pe->required_rsp))return false;
  plan=low.plan;
 }
 plan.pa_bits=cache->bits;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(experiment){
  size_t ap_count=s132_ap_mapping_count();
  if(ap_count>SIZE_MAX-plan.count)return false;
  struct pg_mapping *v=s132_pool_ordinary_maps(plan.count+ap_count);
  if(!v||!s132_ap_stage(experiment,v+plan.count,ap_count))return false;
  for(size_t i=0;i<plan.count;i++){v[i]=plan.maps[i];plan.maps[i]=(struct pg_mapping){0};}
  plan.ordinary_prefix=v;plan.ordinary_count=plan.count+ap_count;plan.count=0;
 }
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(map->uefi_ranges.base){
  struct boot_range r=map->uefi_ranges.backing;
  if(!experiment||!loader_proved||!reserved_ram(map,r,true)||plan.count>=PG_MAX_MAPS-2)return false;
  plan.maps[plan.count++]=(struct pg_mapping){r.start,r.start,r.end-r.start,0};
 }
#endif
 if(extra.start||extra.end){
  if(!extra.start||extra.start>=extra.end||plan.count>=PG_MAX_MAPS-2)return false;
  plan.maps[plan.count++]=(struct pg_mapping){extra.start,extra.start,extra.end-extra.start,PG_WRITE};
 }
 if(large.start||large.end){
  if(!large.start||large.start>=large.end||plan.count>=PG_MAX_MAPS-2)return false;
  plan.maps[plan.count++]=(struct pg_mapping){large.start,large.start,large.end-large.start,PG_WRITE|PG_KERNEL_LARGE};
 }
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* Every preview is detached, inside an exclusive reservation and checked
  * before the first write. Optional rejected ranges never become allocatable.
  * The final build re-establishes the exact geometry and commits its slices. */
 if(experiment){
  if(!runtime_root(&plan,map,cache,lapic,io,experiment,out,false))return false;
  struct pg_mapping *v=s132_pool_large_maps();
  if(count&&!v)return false;
  for(size_t i=0;i<count;i++){
   struct boot_range r=more[i];
   if(!r.start||r.start>=r.end)return false;
   v[plan.large_count++]=(struct pg_mapping){r.start,r.start,r.end-r.start,PG_WRITE|PG_KERNEL_LARGE};
   plan.large_prefix=v;
   if(!runtime_root(&plan,map,cache,lapic,io,experiment,out,false)){
    if(!--plan.large_count)plan.large_prefix=0;
   }
  }
  return runtime_root(&plan,map,cache,lapic,io,experiment,out,true);
 }
#else
 (void)experiment;
#endif
 if(more||count)return false;
 return s842_build(&plan,map,cache,lapic,io,out);
}

bool s842_build_pe(const struct s790_low_request *pe,
 const struct boot_memory_map *map,const struct s842_cache *cache,
 const struct acpi806_topology *t,uint64_t msr,struct s842_root *out){
 return build_pe(pe,map,cache,t,msr,out,false,(struct boot_range){0},(struct boot_range){0},0,0,0);
}
static uint64_t le(const unsigned char *p,unsigned count){
 uint64_t v=0;for(unsigned i=0;i<count;i++)v|=(uint64_t)p[i]<<(8u*i);return v;
}
static bool descriptor(const unsigned char *p,struct boot_range *r){
 uint64_t base=le(p+8,8),pages=le(p+24,8);
 if((base&(P-1))||!pages||pages>(UINT64_MAX-base)/P)return false;
 *r=(struct boot_range){base,base+pages*P};return true;
}
static bool build_pe_efi(const struct s790_low_request *pe,
 const struct boot_memory_evidence *e,const struct boot_info *b,
 const struct s842_cache *cache,const struct acpi806_topology *t,
 uint64_t msr,struct s842_root *out,struct pg_experiment *experiment){
 if(!out)return false;
 *out=(struct s842_root){0};
 if(!pe||!e||!b||!t||!e->map||b->magic!=STYLEOS_BOOT_MAGIC||b->version!=1||
 b->arch!=STYLEOS_ARCH_X86_64||b->platform!=STYLEOS_PLATFORM_UEFI||b->flags!=STYLEOS_BOOT_EXITED_SERVICES||
 b->size!=sizeof(*b)||e->live.handoff.start!=(uintptr_t)b||e->live.handoff.end-e->live.handoff.start!=sizeof(*b)||
 e->live.image.start!=pe->image.start||e->live.image.end!=pe->image.end||
 e->live.stack.start!=pe->boot_stack.start||e->live.stack.end!=pe->boot_stack.end||
 !inside(pe->boot_stack,pe->image)||!inside(e->live.handoff,pe->image)||
 b->descriptor_version!=1||b->descriptor_size<40||b->descriptor_size>4096||(b->descriptor_size&7)||
 !b->memory_map||!b->memory_map_size||b->memory_map_size%b->descriptor_size||
 b->memory_map_size>SIZE_MAX||
 b->memory_map_size>UINT64_MAX-b->memory_map||e->live.source.start!=b->memory_map||
 e->live.source.end!=b->memory_map+b->memory_map_size||
 !reserved_ram(e->map,e->live.source,true)||
 t->ioapic_count!=1)return false;
 const unsigned char *map=(const unsigned char *)(uintptr_t)b->memory_map;
 const size_t stride=b->descriptor_size,size=(size_t)b->memory_map_size;
 if(bm_efi_validate_evidence(e,map,size,stride,b->descriptor_version)!=BM_OK||
    (pe->image.start|pe->image.end)&(P-1)||pe->image.start>=pe->image.end)return false;
 uint64_t covered=0,source_covered=0;
 struct boot_range dev[2]={{t->lapic_physical,(uint64_t)t->lapic_physical+P},
 {t->ioapic[0].physical,(uint64_t)t->ioapic[0].physical+P}};
 for(size_t i=0;i<size;i+=stride){
  struct boot_range a;if(!descriptor(map+i,&a))return false;
  unsigned type=(unsigned)le(map+i,4);uint64_t attr=le(map+i+32,8);
  if(overlap(a,pe->image)){
   if((type!=1&&type!=2)||!(attr&8u)||(attr>>63))return false;
   uint64_t lo=a.start>pe->image.start?a.start:pe->image.start,hi=a.end<pe->image.end?a.end:pe->image.end;
   covered+=hi-lo;
  }
  if(overlap(a,e->live.source)){
   if(type!=2||!(attr&8u)||(attr>>63))return false;
   uint64_t lo=a.start>e->live.source.start?a.start:e->live.source.start,hi=a.end<e->live.source.end?a.end:e->live.source.end;
   source_covered+=hi-lo;
  }
  for(unsigned j=0;j<2;j++)if(overlap(a,dev[j])&&(type!=11||!inside(dev[j],a)))return false;
 }
 if(covered!=pe->image.end-pe->image.start||source_covered!=e->live.source.end-e->live.source.start)return false;
 struct boot_range extra={0},large={0};
#if !defined(STYLEOS_PM132_NATIVE_EXECUTOR) && (defined(STYLEOS_TEST_PHYSICAL_ARENA_844) || defined(STYLEOS_TEST_RUNTIME_ARENA_858) || defined(STYLEOS_OWNED_SHELL_865))
 if(!s844_admit_efi(e,b,&extra))return false;
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(!s132_pool_admit(e,b,&large))return false;
#endif
 const struct boot_range *more=0;size_t count=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!s132_pool_admit_more(e,b,experiment,&more,&count))return false;
#endif
 return build_pe(pe,e->map,cache,t,msr,out,true,extra,large,more,count,experiment);
}
bool s842_build_pe_efi(const struct s790_low_request *pe,const struct boot_memory_evidence *e,const struct boot_info *b,
 const struct s842_cache *c,const struct acpi806_topology *t,uint64_t msr,struct s842_root *out){
 return build_pe_efi(pe,e,b,c,t,msr,out,0);
}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
bool s842_build_pe_efi_runtime(const struct s790_low_request *pe,const struct boot_memory_evidence *e,const struct boot_info *b,
 const struct s842_cache *c,const struct acpi806_topology *t,uint64_t msr,struct pg_experiment *p,struct s842_root *out){
 if(!p||p->evidence!=e)return false;
 return build_pe_efi(pe,e,b,c,t,msr,out,p);
}
#endif
