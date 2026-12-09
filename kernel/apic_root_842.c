#include <styleos/apic_root_842.h>
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/user_root_846.h>
#endif
#define PAGE UINT64_C(4096)
#define NX (UINT64_C(1)<<63)
static bool overlap(uint64_t a,uint64_t b,uint64_t c,uint64_t d){return a<d&&c<b;}
static bool valid_cache(const struct s842_cache *c){
    if(!c||c->bits<36||c->bits>52||c->count>CACHE800_MAX_VAR||c->count!=(c->cap&255u)||(c->pat&255u)!=6)return false;
    for(unsigned i=0;i<8;i++){unsigned t=(c->pat>>(8*i))&255u;if(t!=0&&t!=1&&t!=4&&t!=5&&t!=6&&t!=7)return false;}
    return true;
}
static bool physical_type(const struct s842_cache *c,uint64_t p,unsigned type){
    struct cache800_result a,b;
    return cache800_physical_type(p,c->bits,c->cap,c->def,c->pairs,c->count,&a)&&
        cache800_physical_type(p+PAGE-1,c->bits,c->cap,c->def,c->pairs,c->count,&b)&&a.mtrr_enabled&&b.mtrr_enabled&&a.type==type&&b.type==type;
}
/* A contiguous variable MTRR mask changes membership only at the two
 * boundaries of its power-of-two extent. Audit each constant-membership
 * interval, not millions of repeated page samples. Non-contiguous masks
 * retain the old exhaustive 4KiB proof. */
static bool large_wb(const struct s842_cache *c,uint64_t start,uint64_t bytes){
 const uint64_t width=(UINT64_C(1)<<c->bits)-1,end=start+bytes;
 for(unsigned j=0;j<c->count;j++)if(c->pairs[j].mask&2048u){
  uint64_t mask=c->pairs[j].mask&width&~(PAGE-1),low=width^mask;
  if(low&(low+1)){for(uint64_t a=start;a<end;a+=PAGE)if(!physical_type(c,a,6))return false;return true;}
 }
 for(uint64_t a=start;a<end;){
  uint64_t next=end;
  for(unsigned j=0;j<c->count;j++)if(c->pairs[j].mask&2048u){
   uint64_t mask=c->pairs[j].mask&width&~(PAGE-1),lo=c->pairs[j].base&mask,hi=lo+(width^mask)+1;
   if(a<lo&&lo<next)next=lo;
   if(a<hi&&hi<next)next=hi;
  }
  if(!physical_type(c,a,6))return false;
  a=next;
 }
 return true;
}
static uint64_t cache_flags(unsigned i){return ((i&1)?8u:0u)|((i&2)?16u:0u)|((i&4)?128u:0u);}
static bool device(const struct s842_root *r,uint64_t p){return p==r->lapic||p==r->ioapic;}
static bool expected(const struct s842_root *r,uint64_t va,uint64_t *value,bool large){
    const struct pg_plan *p=&r->plan;
    for(size_t i=0;i<pg_plan_count(p);i++){
        const struct pg_mapping *m=pg_plan_map(p,i);
        if(va>=m->va&&va-m->va<m->bytes){
            if(large!=((m->flags&PG_KERNEL_LARGE)!=0))return false;
            uint64_t pa=m->pa+(va-m->va);
            *value=pa|1u|((m->flags&PG_WRITE)?2u:0u)|((m->flags&PG_EXEC)?0:NX);
            if(large)*value|=128u;
            if(device(r,pa))*value|=cache_flags(r->uc_index);
            return true;
        }
    }
    return false;
}
/* Walk the entire bounded detached tree; reject extra leaves, repeated table
 * links, inherited table pages and permission/cache changes. A/D may mutate. */
static bool audit_table(const struct s842_root *r,size_t table,unsigned level,uint64_t prefix,size_t *seen,uint64_t *leaves){
    if(table>=r->built.used||*seen>=r->built.used)return false;
    ++*seen;
    uint64_t mask=((UINT64_C(1)<<r->plan.pa_bits)-1)&~(PAGE-1);
    for(unsigned i=0;i<512;i++){
        uint64_t e=r->plan.tables[table][i],va=prefix|((uint64_t)i<<(12+9*(level-1)));
        if(!e)continue;
        if(level==1||(level==2&&(e&128u))){bool large=level==2;uint64_t want;if(!expected(r,va,&want,large)||(e&~UINT64_C(0x60))!=want)return false;*leaves+=large?512u:1u;}
        else{uint64_t pa=e&mask;if((e&~(mask|UINT64_C(0x20)))!=3u||pa<r->plan.tables_pa||pa-r->plan.tables_pa>=r->built.used*PAGE)return false;
            if(!audit_table(r,(size_t)((pa-r->plan.tables_pa)/PAGE),level-1,va,seen,leaves))return false;}
    }
    return true;
}
static bool ap_ist_mapping(const struct pg_plan *p,size_t i,const struct pg_mapping *m){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* AP ISTs are the only nonidentity supervisor mappings in the admitted
  * ordinary prefix. Physical ownership/guards were proved before staging. */
 if(i>=p->large_count&&i-p->large_count<p->ordinary_count&&m->va>=S846_IST+9*PAGE&&
    m->bytes==PAGE&&m->flags==PG_WRITE&&(m->va-S846_IST)%(3*PAGE)==0&&
    m->va< (UINT64_C(1)<<47)-PAGE){
  for(size_t j=0;j<pg_plan_count(p);j++)if(i!=j){const struct pg_mapping *q=pg_plan_map(p,j);
   if(q->bytes>UINT64_MAX-q->va||overlap(m->va-PAGE,m->va+2*PAGE,q->va,q->va+q->bytes))return false;
  }
  return true;
 }
#else
 (void)p;(void)i;(void)m;
#endif
 return false;
}
static bool shape(const struct s842_root *r,const struct s842_cache *c){
    if(!r||!valid_cache(c)||r->plan.arch!=PG_X86||r->plan.pa_bits!=c->bits||!r->plan.tables||!r->plan.tables_pa||!r->plan.capacity||r->plan.capacity>SIZE_MAX/PAGE||r->plan.count<3||!pg_plan_count(&r->plan)||r->uc_index>7||((c->pat>>(8*r->uc_index))&255u)!=0)return false;
    if(!r->lapic||!r->ioapic||r->lapic==r->ioapic||(r->lapic|r->ioapic)&(PAGE-1)||r->lapic>=UINT64_C(1)<<32||r->ioapic>=UINT64_C(1)<<32||!physical_type(c,r->lapic,0)||!physical_type(c,r->ioapic,0))return false;
    const uint64_t limit=UINT64_C(1)<<c->bits,table_bytes=r->plan.capacity*PAGE;
    if(((uintptr_t)r->plan.tables|r->plan.tables_pa)&(PAGE-1)||r->plan.tables_pa>=limit||table_bytes>limit-r->plan.tables_pa||table_bytes>UINTPTR_MAX-(uintptr_t)r->plan.tables)return false;
    if(overlap(r->plan.tables_pa,r->plan.tables_pa+table_bytes,r->lapic,r->lapic+PAGE)||overlap(r->plan.tables_pa,r->plan.tables_pa+table_bytes,r->ioapic,r->ioapic+PAGE))return false;
    uint64_t pages=0;bool tables_covered=false,covered_large=false;
    for(size_t i=0;i<pg_plan_count(&r->plan);i++){
        const struct pg_mapping *m=pg_plan_map(&r->plan,i);
        if(!m->bytes||(m->va|m->pa|m->bytes)&(PAGE-1)||(m->va!=m->pa&&!ap_ist_mapping(&r->plan,i,m))||m->pa>=limit||m->bytes>limit-m->pa||m->va>=(UINT64_C(1)<<47)||m->bytes>(UINT64_C(1)<<47)-m->va||(m->flags!=0&&m->flags!=PG_WRITE&&m->flags!=PG_EXEC&&m->flags!=(PG_WRITE|PG_KERNEL_LARGE)))return false;
        bool large=(m->flags&PG_KERNEL_LARGE)!=0;
        if(large&&(m->pa<PG_LARGE_PAGE||((m->pa|m->bytes)&(PG_LARGE_PAGE-1))))return false;
        if(!large){if(m->bytes/PAGE>r->plan.capacity*UINT64_C(512)-pages)return false;pages+=m->bytes/PAGE;}
        if(i<pg_plan_count(&r->plan)-2){
            if(overlap(m->pa,m->pa+m->bytes,r->lapic,r->lapic+PAGE)||overlap(m->pa,m->pa+m->bytes,r->ioapic,r->ioapic+PAGE))return false;
            if(large){if(!large_wb(c,m->pa,m->bytes))return false;}
            else for(uint64_t off=0;off<m->bytes;off+=PAGE)if(!physical_type(c,m->pa+off,6))return false;
            if((m->flags==PG_WRITE||m->flags==(PG_WRITE|PG_KERNEL_LARGE))&&m->pa<=r->plan.tables_pa&&r->plan.tables_pa+table_bytes<=m->pa+m->bytes){
                tables_covered=true;covered_large=large;
            }
        }
        else if(m->pa!=(i==pg_plan_count(&r->plan)-2?r->lapic:r->ioapic)||m->bytes!=PAGE||m->flags!=PG_WRITE)return false;
        for(size_t j=0;j<i;j++){const struct pg_mapping *n=pg_plan_map(&r->plan,j);if(overlap(m->pa,m->pa+m->bytes,n->pa,n->pa+n->bytes))return false;}
    }
    return tables_covered&&covered_large==r->pool_tables;
}
bool s842_audit(const struct s842_root *r,const struct s842_cache *c){
    if(!shape(r,c)||!r->ready||r->built.error!=PG_OK||r->built.root!=r->plan.tables_pa||!r->built.used||r->built.used>r->plan.capacity)return false;
    size_t seen=0;uint64_t leaves=0,want=0;
    for(size_t i=0;i<pg_plan_count(&r->plan);i++)want+=pg_plan_map(&r->plan,i)->bytes/PAGE;
    return pg_x64_table_order(&r->plan,r->built.used)&&audit_table(r,0,4,0,&seen,&leaves)&&seen==r->built.used&&leaves==want;
}
static bool safe_device(const struct boot_memory_map *m,uint64_t pa){
    if(!bm_map_shape(m))return false;
    for(size_t i=0;i<m->nr_ram;i++)if(BM_RAM(m)[i].start>=BM_RAM(m)[i].end||overlap(pa,pa+PAGE,BM_RAM(m)[i].start,BM_RAM(m)[i].end))return false;
    for(size_t i=0;i<m->nr_candidates;i++)if(BM_CANDIDATES(m)[i].start>=BM_CANDIDATES(m)[i].end||overlap(pa,pa+PAGE,BM_CANDIDATES(m)[i].start,BM_CANDIDATES(m)[i].end))return false;
    return true;
}
static bool patch(struct s842_root *r,uint64_t va){
    size_t table=0;uint64_t mask=((UINT64_C(1)<<r->plan.pa_bits)-1)&~(PAGE-1);
    for(unsigned level=4;level>1;level--){uint64_t e=r->plan.tables[table][(va>>(12+9*(level-1)))&511u],pa=e&mask;
        if((e&~mask)!=3u||pa<r->plan.tables_pa||pa-r->plan.tables_pa>=r->built.used*PAGE)return false;
        table=(size_t)((pa-r->plan.tables_pa)/PAGE);}
    uint64_t *entry=&r->plan.tables[table][(va>>12)&511u];if(*entry!=(va|NX|3u))return false;
    *entry|=cache_flags(r->uc_index);return true;
}
static bool build(const struct pg_plan *ram,const struct boot_memory_map *memory,const struct s842_cache *cache,uint64_t lapic,uint64_t ioapic,struct s842_root *out,bool sized){
    if(!out)return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    if(ram&&ram->ordinary_count){
        if(!pg_plan_count(ram)||sizeof *out>UINTPTR_MAX-(uintptr_t)out)return false;
        uintptr_t a=(uintptr_t)ram->ordinary_prefix,b=(uintptr_t)out;
        if(overlap(a,a+ram->ordinary_count*sizeof *ram->ordinary_prefix,b,b+sizeof *out))return false;
    }
    if(ram&&ram->large_count){
        if(!pg_plan_count(ram)||sizeof *out>UINTPTR_MAX-(uintptr_t)out)return false;
        uintptr_t a=(uintptr_t)ram->large_prefix,b=(uintptr_t)out;
        if(overlap(a,a+ram->large_count*sizeof *ram->large_prefix,b,b+sizeof *out))return false;
    }
#endif
    *out=(struct s842_root){0};
    if(!ram||(!sized&&ram->capacity>PG_TABLE_PAGES)||!valid_cache(cache)||!ram->count||!pg_plan_count(ram)||ram->count>PG_MAX_MAPS-2)return false;
    struct s842_root r={.plan=*ram,.lapic=lapic,.ioapic=ioapic,.uc_index=8};
    if(sized&&ram->capacity&&ram->capacity<=SIZE_MAX/PAGE){
        uint64_t bytes=ram->capacity*PAGE;
        for(size_t i=0;i<pg_plan_count(ram);i++){
            const struct pg_mapping *m=pg_plan_map(ram,i);
            if(m->flags==(PG_WRITE|PG_KERNEL_LARGE)&&ram->tables_pa>=m->pa&&ram->tables_pa-m->pa<m->bytes&&bytes<=m->bytes-(ram->tables_pa-m->pa))r.pool_tables=true;
        }
    }
    for(unsigned i=0;i<8;i++)if(((cache->pat>>(8*i))&255u)==0){r.uc_index=(uint8_t)i;break;}
    r.plan.maps[r.plan.count++]=(struct pg_mapping){lapic,lapic,PAGE,PG_WRITE};
    r.plan.maps[r.plan.count++]=(struct pg_mapping){ioapic,ioapic,PAGE,PG_WRITE};
    if(!shape(&r,cache)||!safe_device(memory,lapic)||!safe_device(memory,ioapic))return false;
    /* Storage is detached and not published: patch exact UC leaves only after
     * the common builder succeeds. No access through temporary WB entries. */
    r.built=sized?pg_build_sized(&r.plan):pg_build(&r.plan);
    if(r.built.error!=PG_OK||!patch(&r,lapic)||!patch(&r,ioapic))return false;
    r.ready=true;if(!s842_audit(&r,cache))return false;*out=r;return true;
}

bool s842_build(const struct pg_plan *ram,const struct boot_memory_map *memory,const struct s842_cache *cache,uint64_t lapic,uint64_t ioapic,struct s842_root *out){
    return build(ram,memory,cache,lapic,ioapic,out,false);
}
bool s842_build_sized(const struct pg_plan *ram,const struct boot_memory_map *memory,const struct s842_cache *cache,uint64_t lapic,uint64_t ioapic,struct s842_root *out){
    return build(ram,memory,cache,lapic,ioapic,out,true);
}
