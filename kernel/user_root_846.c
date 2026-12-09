#include <styleos/user_root_846.h>
#define P UINT64_C(4096)
#define LOW (UINT64_C(1)<<47)
#define NX (UINT64_C(1)<<63)
static const uint64_t user_va[3]={S846_CODE,S846_DATA,S846_STACK};
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m){return a<b+m&&b<a+n;}
static bool match(struct s844_lease a,struct s844_lease b){return a.pa==b.pa&&a.generation==b.generation&&a.owner==b.owner&&a.pages==b.pages;}
static bool range(uint64_t x,uint64_t n){return x&&x<LOW&&n<=LOW-x;}
static bool ptr_range(const void *x,size_t n){return x&&n<=UINTPTR_MAX-(uintptr_t)x;}
static bool separate(const void *a,size_t n,const void *b,size_t m){return ptr_range(a,n)&&ptr_range(b,m)&&!overlap((uintptr_t)a,n,(uintptr_t)b,m);}
/* Bounds match native_app_image_75.h; the old null-layout path retains
 * exactly three pages. All three user ranges stay within their respective
 * 2 MiB subtree, so existing ancestor U/S classification remains exact. */
static struct s846_extent extent(const struct s846_extent *e,unsigned i){
 return e?e[i]:(struct s846_extent){.code=1,.data=1,.stack=1};
}
static bool extent_ok(struct s846_extent e){
 return !s846_explicit(e)&&e.code&&e.code<=STYLEOS_NATIVE_CODE_PAGES&&e.data&&e.data<=STYLEOS_NATIVE_DATA_PAGES&&e.stack&&e.stack<=STYLEOS_NATIVE_STACK_PAGES;
}
static bool owner_ok(const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,bool sparse,const struct s846_extent *extents){
 unsigned count,total=0;
 if(!a||!l||id>=S846_ROOT_COUNT||
#ifdef STYLEOS_OWNED_SHELL_865
    !(extents?s844_native_count(a,&count):s844_count(a,&count))||
#else
    !s844_count(a,&count)||
#endif
    (extents&&(!ptr_range(extents,S846_ROOT_COUNT*sizeof *extents)||
      (uintptr_t)extents%_Alignof(struct s846_extent)||
      !separate(extents,S846_ROOT_COUNT*sizeof *extents,a,sizeof *a)||
      !separate(extents,S846_ROOT_COUNT*sizeof *extents,l,S846_ROOT_COUNT*sizeof *l)||
      !separate(extents,S846_ROOT_COUNT*sizeof *extents,(void *)(uintptr_t)a->base,S844_BYTES))))return false;
 for(unsigned i=0;i<S846_ROOT_COUNT;i++){
  struct s844_lease v=l[i];
  struct s846_extent e=extent(extents,i);
  if(!v.generation){
   if(!sparse||i==id||v.pa||v.owner||v.pages||(extents&&(e.code||e.data||e.stack)))return false;
   continue;
  }
  if(!extent_ok(e)||v.pages!=e.code+e.data+e.stack||v.pages>S844_PAGES||
     v.owner!=S846_OWNER_A+i||v.pa<a->base||
     v.pa>a->base+S844_BYTES-v.pages*P||(v.pa%P)||
     !match(v,a->slots[(v.pa-a->base)/P]))return false;
  total+=v.pages;
 }
 for(unsigned i=0;i<S846_ROOT_COUNT;i++)for(unsigned j=0;j<i;j++)
  if(l[i].generation&&l[j].generation&&overlap(l[i].pa,l[i].pages*P,l[j].pa,l[j].pages*P))return false;
 return count==total;
}
/* Reconstruct an exact expected plan: omit the ENTIRE arena identity extent,
 * retain all supervisor leaves, and map only the current lease at user VAs. */
static bool plan(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,uint64_t (*tables)[512],uint64_t pa,struct pg_plan *p,bool sparse,const struct s846_extent *extents,size_t table_pages){
 const bool measure=!table_pages&&!tables&&!pa&&sparse&&extents;
 const size_t table_bytes=table_pages*P;
 if(id>=S846_ROOT_COUNT||!safe||!c||!owner_ok(a,l,id,sparse,extents)||!s842_audit(safe,c)||table_pages>PG_TABLE_PAGES)return false;
 if(!measure){
  if(!table_pages||!tables||((uintptr_t)tables%P)||pa%P||!range(pa,table_bytes)||!separate(tables,table_bytes,safe->plan.tables,safe->plan.capacity*P)||overlap(pa,table_bytes,safe->plan.tables_pa,safe->plan.capacity*P)||overlap(pa,table_bytes,a->base,S844_BYTES))return false;
  if(!separate(tables,table_bytes,safe,sizeof *safe)||!separate(tables,table_bytes,c,sizeof *c)||!separate(tables,table_bytes,a,sizeof *a)||!separate(tables,table_bytes,l,S846_ROOT_COUNT*sizeof *l)||!separate(tables,table_bytes,(void *)(uintptr_t)a->base,S844_BYTES))return false;
  if(extents&&!separate(extents,S846_ROOT_COUNT*sizeof *extents,tables,table_bytes))return false;
 }
 *p=(struct pg_plan){.arch=PG_X86,.pa_bits=c->bits,.tables=tables,.tables_pa=pa,.capacity=table_pages,.probe=safe->plan.probe};
 unsigned removed=0;bool covered=false;
 for(size_t i=0;i<pg_plan_count(&safe->plan);i++){
  struct pg_mapping m=*pg_plan_map(&safe->plan,i);
  if(overlap(m.pa,m.bytes,a->base,S844_BYTES)){
   if(m.pa!=a->base||m.va!=a->base||m.bytes!=S844_BYTES||m.flags!=PG_WRITE)return false;
   removed++;continue;
  }
  /* Supervisor-only large ranges contain allocator metadata and private
   * kernel workspace. Do not copy their identity map into child roots. */
  if(m.flags&PG_KERNEL_LARGE){
   if(!measure&&overlap(m.pa,m.bytes,pa,table_bytes)){
#ifdef STYLEOS_CLEAN_INSTALLED_130
    /* The installed supervisor owns an exact PM132 table lease, checked
     * by native_table_binding before every runtime tree audit. Hardware
     * walks physical tables; no identity alias is needed in a child CR3. */
    if(!sparse||!extents||m.flags!=(PG_WRITE|PG_KERNEL_LARGE)||m.va!=m.pa||
       m.pa>pa||pa+table_bytes>m.pa+m.bytes)return false;
    covered=true;
#else
    return false;
#endif
   }
   continue;
  }
  if(p->count>=PG_MAX_MAPS-3)return false;
  if(!measure&&m.flags==PG_WRITE&&m.pa<=pa&&pa+table_bytes<=m.pa+m.bytes&&m.pa!=safe->lapic&&m.pa!=safe->ioapic)covered=true;
  p->maps[p->count++]=m;
 }
 if(removed!=1||(!measure&&!covered))return false;
 if(g){
  if(p->count>PG_MAX_MAPS-6||(!measure&&!separate(g,sizeof *g,tables,table_bytes)))return false;
  for(unsigned i=0;i<3;i++){
   uint64_t x=g->pa[i],va=S846_IST+i*3*P;bool rw=false;
   if(!range(x,P)||x%P||(!measure&&overlap(x,P,pa,table_bytes))||overlap(x,P,safe->plan.tables_pa,safe->plan.capacity*P)||overlap(x,P,a->base,S844_BYTES))return false;
   for(unsigned j=0;j<i;j++)if(x==g->pa[j])return false;
   for(size_t j=0;j<p->count;j++){
    struct pg_mapping m=p->maps[j];
    if(m.va==m.pa&&m.flags==PG_WRITE&&m.pa<=x&&x-m.pa<m.bytes&&x!=safe->lapic&&x!=safe->ioapic)rw=true;
    if(overlap(va-P,3*P,m.va,m.bytes))return false;
   }
   if(!rw)return false;
   p->maps[p->count++]=(struct pg_mapping){va,x,P,PG_WRITE};
  }
 }
 struct s846_extent e=extent(extents,id);
 const unsigned pages[3]={e.code,e.data,e.stack};
 for(size_t j=0;j<p->count;j++)if(overlap(S846_STACK-P,(e.stack+2u)*P,p->maps[j].va,p->maps[j].bytes))return false;
 uint64_t physical=l[id].pa;
 for(unsigned i=0;i<3;i++){
  uint64_t bytes=pages[i]*P;
  for(size_t j=0;j<p->count;j++)if(overlap(user_va[i],bytes,p->maps[j].va,p->maps[j].bytes))return false;
  p->maps[p->count++]=(struct pg_mapping){user_va[i],physical,bytes,i?PG_WRITE:PG_EXEC};
  physical+=bytes;
 }
 return true;
}
static uint64_t mask(const struct pg_plan *p){return ((UINT64_C(1)<<p->pa_bits)-1)&~(P-1);}
static uint64_t cache_bits(unsigned i){return ((i&1)?8u:0u)|((i&2)?16u:0u)|((i&4)?128u:0u);}
static uint64_t *leaf(const struct pg_plan *p,size_t used,uint64_t va,bool user){
 size_t t=0;uint64_t m=mask(p);
 for(unsigned level=4;level>1;level--){uint64_t *e=&p->tables[t][(va>>(12+9*(level-1)))&511u];uint64_t pa=*e&m;
  if((*e&~(m|4u))!=3||pa<p->tables_pa||pa-p->tables_pa>=used*P)return 0;
  if(user)*e|=4;
  t=(size_t)((pa-p->tables_pa)/P);
 }
 return &p->tables[t][(va>>12)&511u];
}
static bool user_subtree(const struct pg_plan *p,uint64_t prefix,unsigned shift){
 size_t n=pg_plan_count(p);if(n<3)return false;
 for(size_t i=n-3;i<n;i++){
  const struct pg_mapping *m=pg_plan_map(p,i);
  if((m->va>>shift)<=(prefix>>shift)&&(prefix>>shift)<=((m->va+m->bytes-1)>>shift))return true;
 }
 return false;
}
static bool expected(const struct pg_plan *p,const struct s842_root *safe,uint64_t va,uint64_t *want){
 size_t total=pg_plan_count(p);
 for(size_t i=0;i<total;i++){
  struct pg_mapping m=*pg_plan_map(p,i);
  if(va<m.va||va-m.va>=m.bytes)continue;
  uint64_t pa=m.pa+va-m.va;
  *want=pa|1u|((m.flags&PG_WRITE)?2u:0u)|((m.flags&PG_EXEC)?0:NX);
  if(i>=total-3)*want|=4;
  if(pa==safe->lapic||pa==safe->ioapic)*want|=cache_bits(safe->uc_index);
  return true;
 }
 return false;
}
static bool walk(const struct pg_plan *p,const struct s842_root *safe,size_t used,size_t t,unsigned level,uint64_t prefix,size_t *seen,uint64_t *leaves,const uint64_t *extra){
 if(t>=used||*seen>=used)return false;
 ++*seen;
 uint64_t m=mask(p);unsigned shift=12+9*(level-1);
 for(unsigned i=0;i<512;i++){
  if(level==4&&i<256&&extra&&(extra[i/64]&(UINT64_C(1)<<(i%64))))continue;
  uint64_t e=p->tables[t][i],va=prefix|((uint64_t)i<<shift);
  if(!e)continue;
  if(level==1){uint64_t want;if(!expected(p,safe,va,&want)||(e&~UINT64_C(0x60))!=want)return false;(*leaves)++;}
  else {uint64_t pa=e&m,bits=3u|(user_subtree(p,va,shift)?4u:0u);
   if((e&~(m|UINT64_C(0x20)))!=bits||pa<p->tables_pa||pa-p->tables_pa>=used*P||!walk(p,safe,used,(size_t)((pa-p->tables_pa)/P),level-1,va,seen,leaves,extra))return false;
  }
 }
 return true;
}
static bool same_plan(const struct pg_plan *a,const struct pg_plan *b){
 if(!pg_plan_count(a)||pg_plan_count(a)!=pg_plan_count(b)||a->arch!=b->arch||a->pa_bits!=b->pa_bits||a->tables!=b->tables||a->tables_pa!=b->tables_pa||a->capacity!=b->capacity||a->count!=b->count||a->probe!=b->probe)return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(a->large_count||b->large_count||a->large_prefix||b->large_prefix||
    a->ordinary_prefix!=b->ordinary_prefix||a->ordinary_count!=b->ordinary_count)return false;
#endif
 for(size_t i=0;i<a->count;i++)if(a->maps[i].va!=b->maps[i].va||a->maps[i].pa!=b->maps[i].pa||a->maps[i].bytes!=b->maps[i].bytes||a->maps[i].flags!=b->maps[i].flags)return false;
 return true;
}
static bool audit_root(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,const struct s846_root *r,bool sparse,const struct s846_extent *extents){
 struct pg_plan p;
 if(!r||!r->ready||r->built.error!=PG_OK||!r->built.used||r->built.used>r->plan.capacity||r->plan.capacity>PG_TABLE_PAGES||
    (r->plan.capacity!=PG_TABLE_PAGES&&(!sparse||!extents||r->built.used!=r->plan.capacity))||
    r->built.root!=r->plan.tables_pa||!plan(safe,c,a,l,id,g,r->plan.tables,r->plan.tables_pa,&p,sparse,extents,r->plan.capacity)||!same_plan(&p,&r->plan))return false;
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
 if(!match(r->lease,l[id]))return false;
#endif
 size_t seen=0;uint64_t leaves=0,n=0;for(size_t i=0;i<pg_plan_count(&p);i++)n+=pg_plan_map(&p,i)->bytes/P;
 return pg_x64_table_order(&p,r->built.used)&&walk(&p,safe,r->built.used,0,4,0,&seen,&leaves,0)&&seen==r->built.used&&leaves==n;
}
static bool build_root(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,uint64_t (*tables)[512],uint64_t pa,struct s846_root *out,bool sparse,const struct s846_extent *extents,size_t table_pages){
 if(!table_pages||table_pages>PG_TABLE_PAGES)return false;
 if(!out||!safe||!c||!a||!l||!separate(out,sizeof *out,safe,sizeof *safe)||!separate(out,sizeof *out,c,sizeof *c)||!separate(out,sizeof *out,a,sizeof *a)||!separate(out,sizeof *out,l,S846_ROOT_COUNT*sizeof *l)||!separate(out,sizeof *out,tables,table_pages*P)||!separate(out,sizeof *out,safe->plan.tables,safe->plan.capacity*P)||!separate(out,sizeof *out,(void *)(uintptr_t)a->base,S844_BYTES)||(g&&!separate(out,sizeof *out,g,sizeof *g))||out->ready)return false;
 if(extents&&!separate(out,sizeof *out,extents,S846_ROOT_COUNT*sizeof *extents))return false;
 struct s846_root r={0};
 if(!plan(safe,c,a,l,id,g,tables,pa,&r.plan,sparse,extents,table_pages))return false;
 r.built=pg_build(&r.plan);if(r.built.error!=PG_OK||(table_pages!=PG_TABLE_PAGES&&r.built.used!=table_pages))return false;
 for(size_t i=r.plan.count-3;i<r.plan.count;++i)
  for(uint64_t off=0;off<r.plan.maps[i].bytes;off+=P){
   uint64_t *e=leaf(&r.plan,r.built.used,r.plan.maps[i].va+off,true);
   if(!e)return false;
   *e|=4;
  }
 uint64_t dev[2]={safe->lapic,safe->ioapic};
 for(unsigned i=0;i<2;i++){uint64_t *e=leaf(&r.plan,r.built.used,dev[i],false);if(!e)return false;*e|=cache_bits(safe->uc_index);}
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
 r.lease=l[id];
#endif
 r.ready=true;if(!audit_root(safe,c,a,l,id,g,&r,sparse,extents))return false;
 *out=r;return true;
}

bool s846_audit(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,const struct s846_root *r){
 return audit_root(safe,c,a,l,id,g,r,false,0);
}
bool s846_build(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,uint64_t (*tables)[512],uint64_t pa,struct s846_root *out){
 return build_root(safe,c,a,l,id,g,tables,pa,out,false,0,PG_TABLE_PAGES);
}
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s865_root_audit(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,const struct s846_root *r){
 return audit_root(safe,c,a,l,id,g,r,true,0);
}
bool s865_root_build(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,uint64_t (*tables)[512],uint64_t pa,struct s846_root *out){
 return build_root(safe,c,a,l,id,g,tables,pa,out,true,0,PG_TABLE_PAGES);
}
bool s875_root_audit(const struct s842_root *safe,const struct s842_cache *c,
 const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],
 const struct s846_extent extents[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,const struct s846_root *r){
 return extents&&audit_root(safe,c,a,l,id,g,r,true,extents);
}
bool s875_root_build(const struct s842_root *safe,const struct s842_cache *c,
 const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],
 const struct s846_extent extents[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,
 uint64_t (*tables)[512],uint64_t pa,struct s846_root *out){
 return extents&&build_root(safe,c,a,l,id,g,tables,pa,out,true,extents,PG_TABLE_PAGES);
}
 #ifdef STYLEOS_CLEAN_INSTALLED_130
/* Count the union of occupied prefixes at each of the three intermediate
 * levels. No page-table scratch or physical lease is needed to size it.
 * The full build and walk still prove every mapping, permission and owner. */
static size_t table_demand(const struct pg_plan *p){
 size_t n=pg_x64_table_demand(p);return n<=PG_TABLE_PAGES?n:0;
}
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
size_t s875_root_table_pages(const struct s842_root *safe,const struct s842_cache *c,
 const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],
 const struct s846_extent extents[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g){
 struct pg_plan p;
 if(!extents||!plan(safe,c,a,l,id,g,0,0,&p,true,extents,0))return 0;
 return table_demand(&p);
}
bool s875_root_build_sized(const struct s842_root *safe,const struct s842_cache *c,
 const struct s844_arena *a,const struct s844_lease l[S846_ROOT_COUNT],
 const struct s846_extent extents[S846_ROOT_COUNT],unsigned id,const struct s846_guard *g,
 uint64_t (*tables)[512],uint64_t pa,size_t pages,struct s846_root *out){
 return pages&&pages==s875_root_table_pages(safe,c,a,l,extents,id,g)&&
  build_root(safe,c,a,l,id,g,tables,pa,out,true,extents,pages);
}
#endif
uint64_t s875_data_pa(const struct s844_arena *a,struct s844_lease lease,
 struct s846_extent e,uint64_t va,size_t bytes){
 if(!extent_ok(e)||lease.pages!=e.code+e.data+e.stack||
    !s844_lease_live(a,lease)||!bytes||va<S846_DATA)return 0;
 uint64_t length=e.data*P,offset=va-S846_DATA;
 if(bytes>length||offset>length-bytes)return 0;
 return lease.pa+e.code*P+offset;
}
#endif

#if !(defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s846_audit_pair(const struct s842_root *safe,const struct s842_cache *c,const struct s844_arena *arena,const struct s844_lease l[S846_ROOT_COUNT],const struct s846_guard *g,const struct s846_root *a,const struct s846_root *b){
 if(!separate(a,sizeof *a,b,sizeof *b)||!s846_audit(safe,c,arena,l,0,g,a)||!s846_audit(safe,c,arena,l,1,g,b))return false;
 return separate(a->plan.tables,PG_TABLE_BYTES,b->plan.tables,PG_TABLE_BYTES)&&
 !overlap(a->plan.tables_pa,PG_TABLE_BYTES,b->plan.tables_pa,PG_TABLE_BYTES)&&
 separate(a,sizeof *a,b->plan.tables,PG_TABLE_BYTES)&&separate(b,sizeof *b,a->plan.tables,PG_TABLE_BYTES);
}
#else
bool s846_audit_set(const struct s842_root *safe,const struct s842_cache *c,
 const struct s844_arena *arena,const struct s844_lease l[S846_ROOT_COUNT],
 const struct s846_guard *g,const struct s846_root roots[S846_ROOT_COUNT])
{
 if(!roots||!ptr_range(roots,S846_ROOT_COUNT*sizeof *roots))return false;
 for(unsigned i=0;i<S846_ROOT_COUNT;i++){
  if(!s846_audit(safe,c,arena,l,i,g,&roots[i])||
     !separate(roots,S846_ROOT_COUNT*sizeof *roots,roots[i].plan.tables,PG_TABLE_BYTES))return false;
  for(unsigned j=0;j<i;j++)
   if(!separate(roots[i].plan.tables,PG_TABLE_BYTES,roots[j].plan.tables,PG_TABLE_BYTES)||
      overlap(roots[i].plan.tables_pa,PG_TABLE_BYTES,roots[j].plan.tables_pa,PG_TABLE_BYTES))return false;
 }
 return true;
}
#endif

#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
#include <styleos/native_root_132.h>
/* Prove every admitted backing region is fully covered by a private WB
 * RW/NX identity mapping. s842_audit rejects overlapping physical maps.
 * Child construction drops ALL such large mappings, not merely the lease
 * belonging to the selected process. No new firmware ownership is implied. */
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include "native_vm_134.inc"
#endif
static bool nr132_hidden(const struct s842_root *safe,const struct pm132 *pool){
 for(size_t i=0;i<pool->count;i++){
  const struct pm132_region *r=&pool->regions[i];bool covered=false;
  for(size_t j=0;j<pg_plan_count(&safe->plan);j++){
   const struct pg_mapping *m=pg_plan_map(&safe->plan,j);
   if(m->flags==(PG_WRITE|PG_KERNEL_LARGE)&&m->va==m->pa&&r->pa>=m->pa&&
      r->pa-m->pa<m->bytes&&r->pages*P<=m->bytes-(r->pa-m->pa))covered=true;
  }
  if(!covered)return false;
 }
 return true;
}
static void *nr132_alias(const struct pm132 *p,struct pm132_lease l){
 if(!pm132_live(p,l))return 0;
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *r=&p->regions[i];
  if(l.pa>=r->pa&&l.pa-r->pa<r->pages*P)return (unsigned char*)r->mapping+(size_t)(l.pa-r->pa);
 }
 return 0;
}
static bool nr132_same(struct pm132_lease a,struct pm132_lease b){
 return a.pa==b.pa&&a.generation==b.generation&&a.owner==b.owner&&a.pages==b.pages;
}
static bool nr132_extent_ok(struct s846_extent e){
 return s846_extent_valid(e);
}
static bool nr132_plan(const struct s842_root *safe,const struct s842_cache *c,const struct nb132_bank *b,size_t slot,struct s846_extent e,const struct s846_guard *g,struct pg_plan *p,struct nb132_pair *v){
 if(!safe||!c||!b||!nr132_extent_ok(e)||!s842_audit(safe,c)||!nr132_hidden(safe,b->backing)||!nr132_hidden(safe,b->metadata.pool))return false;
 uint64_t (*tables)[512]=0;uint64_t pa=0;size_t pages=0;
 if(v){
  if(!nb132_get(b,slot,v)||v->image.pages!=e.code+e.data+e.stack||!v->tables.pages)return false;
  pages=v->tables.pages;pa=v->tables.pa;tables=nr132_alias(b->backing,v->tables);
  if(!tables||!separate(tables,pages*P,safe->plan.tables,safe->plan.capacity*P)||
     !separate(tables,pages*P,safe,sizeof *safe)||!separate(tables,pages*P,c,sizeof *c)||
     (g&&!separate(tables,pages*P,g,sizeof *g)))return false;
 }
 *p=(struct pg_plan){.arch=PG_X86,.pa_bits=c->bits,.tables=tables,.tables_pa=pa,.capacity=pages,.probe=safe->plan.probe};
 unsigned removed=0;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* Safe root owns this immutable vector for the lifetime of every child.
  * It contains only ordinary supervisor mappings; private RAM must never
  * enter it. Borrow the exact admitted vector rather than copy into a
  * fixed-size per-process mapping array. */
 p->ordinary_prefix=safe->plan.ordinary_prefix;p->ordinary_count=safe->plan.ordinary_count;
 if(p->ordinary_count){
  if(!nb132_external(b,p->ordinary_prefix,p->ordinary_count*sizeof *p->ordinary_prefix,_Alignof(struct pg_mapping)))return false;
  for(size_t i=0;i<p->ordinary_count;i++){
   const struct pg_mapping *m=&p->ordinary_prefix[i];
   if(m->flags&PG_KERNEL_LARGE||
      (b->excluded.start&&overlap(m->pa,m->bytes,b->excluded.start,b->excluded.end-b->excluded.start)))return false;
  }
 }
#endif
 for(size_t i=0;i<pg_plan_count(&safe->plan);i++){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(i>=safe->plan.large_count&&i-safe->plan.large_count<safe->plan.ordinary_count)continue;
#endif
  struct pg_mapping m=*pg_plan_map(&safe->plan,i);
  if(m.flags&PG_KERNEL_LARGE)continue;
  if(b->excluded.start&&overlap(m.pa,m.bytes,b->excluded.start,b->excluded.end-b->excluded.start)){
   if(m.pa!=b->excluded.start||m.va!=m.pa||m.bytes!=b->excluded.end-b->excluded.start||m.flags!=PG_WRITE)return false;
   ++removed;continue;
  }
  if(p->count>=PG_MAX_MAPS-3)return false;
  p->maps[p->count++]=m;
 }
 if(removed!=(b->excluded.start?1u:0u))return false;
 if(g){
  if(p->count>PG_MAX_MAPS-6)return false;
  for(unsigned i=0;i<3;i++){
   uint64_t x=g->pa[i],va=S846_IST+i*3*P;bool rw=false;
   if(!range(x,P)||x%P||overlap(x,P,safe->plan.tables_pa,safe->plan.capacity*P))return false;
   for(unsigned j=0;j<i;j++)if(x==g->pa[j])return false;
   for(size_t j=0;j<pg_plan_count(p);j++){
    struct pg_mapping m=*pg_plan_map(p,j);
    if(m.va==m.pa&&m.flags==PG_WRITE&&m.pa<=x&&x-m.pa<m.bytes&&x!=safe->lapic&&x!=safe->ioapic)rw=true;
    if(overlap(va-P,3*P,m.va,m.bytes))return false;
   }
   if(!rw)return false;
   p->maps[p->count++]=(struct pg_mapping){va,x,P,PG_WRITE};
  }
 }
 const unsigned lengths[]={e.code,e.data,e.stack};uint64_t image_pa=v?v->image.pa:0;
 const uint64_t va[]={s846_code(e),s846_data(e),s846_stack(e)};
 for(size_t j=0;j<pg_plan_count(p);j++){
  const struct pg_mapping *m=pg_plan_map(p,j);
  if(overlap(va[2]-P,((uint64_t)e.stack+2)*P,m->va,m->bytes))return false;
  if(s846_explicit(e))for(unsigned k=0;k<2;k++)if(overlap(va[k]-P,((uint64_t)lengths[k]+2)*P,m->va,m->bytes))return false;
 }
 for(unsigned i=0;i<3;i++){
  uint64_t bytes=lengths[i]*P;
  for(size_t j=0;j<pg_plan_count(p);j++){const struct pg_mapping *m=pg_plan_map(p,j);if(overlap(va[i],bytes,m->va,m->bytes))return false;}
  p->maps[p->count++]=(struct pg_mapping){va[i],image_pa,bytes,i?PG_WRITE:PG_EXEC};image_pa+=bytes;
 }
 return true;
}
static bool nr132_record(const struct s842_root *safe,const struct s842_cache *c,const struct nb132_bank *b,const struct s846_guard *g,const struct nr132_root *r){
 return safe&&c&&safe->plan.capacity&&safe->plan.capacity<=SIZE_MAX/P&&pg_plan_count(&safe->plan)&&
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  (!safe->plan.ordinary_count||separate(r,sizeof *r,safe->plan.ordinary_prefix,safe->plan.ordinary_count*sizeof *safe->plan.ordinary_prefix))&&
#endif
  nb132_external(b,r,sizeof *r,_Alignof(struct nr132_root))&&
  separate(r,sizeof *r,safe,sizeof *safe)&&separate(r,sizeof *r,c,sizeof *c)&&
  separate(r,sizeof *r,safe->plan.tables,safe->plan.capacity*P)&&(!g||separate(r,sizeof *r,g,sizeof *g));
}
bool nr132_audit(const struct s842_root *safe,const struct s842_cache *c,const struct nb132_bank *b,size_t slot,const struct s846_guard *g,const struct nr132_root *r){
 struct pg_plan p;struct nb132_pair v;
 if(!nr132_record(safe,c,b,g,r)||!r->root.ready||r->root.built.error!=PG_OK||!r->root.built.used||
    !nr132_plan(safe,c,b,slot,r->extent,g,&p,&v)||!nr132_same(v.image,r->backing.image)||!nr132_same(v.tables,r->backing.tables)||
    r->root.built.root!=p.tables_pa||!same_plan(&p,&r->root.plan)||r->root.built.used>p.capacity||
    (p.capacity!=PG_TABLE_PAGES&&r->root.built.used!=p.capacity))return false;
#if defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865)
 if(!match(r->root.lease,(struct s844_lease){v.image.pa,v.image.generation,v.image.owner,v.image.pages}))return false;
#endif
 size_t seen=0;uint64_t leaves=0,n=0;for(size_t i=0;i<pg_plan_count(&p);i++)n+=pg_plan_map(&p,i)->bytes/P;
 size_t used=r->root.built.used;uint64_t extra[4]={0};
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b->vm&&!vm134_root_check(b->vm,&p,v.image.generation,extra))return false;
#endif
 return pg_x64_table_order(&p,used)&&walk(&p,safe,used,0,4,0,&seen,&leaves,extra)&&seen==used&&leaves==n;
}
bool nr132_build(const struct s842_root *safe,const struct s842_cache *c,const struct nb132_bank *b,size_t slot,struct s846_extent e,const struct s846_guard *g,struct nr132_root *out){
 struct nr132_root r={.extent=e};
 if(!nr132_record(safe,c,b,g,out)||out->root.ready||!nr132_plan(safe,c,b,slot,e,g,&r.root.plan,&r.backing))return false;
 r.root.built=pg_build_sized(&r.root.plan);if(r.root.built.error!=PG_OK)return false;
 for(size_t i=r.root.plan.count-3;i<r.root.plan.count;i++)
  for(uint64_t off=0;off<r.root.plan.maps[i].bytes;off+=P){
   uint64_t *entry=leaf(&r.root.plan,r.root.built.used,r.root.plan.maps[i].va+off,true);
   if(!entry)return false;
   *entry|=4;
  }
 uint64_t devices[]={safe->lapic,safe->ioapic};
 for(unsigned i=0;i<2;i++){uint64_t *entry=leaf(&r.root.plan,r.root.built.used,devices[i],false);if(!entry)return false;*entry|=cache_bits(safe->uc_index);}
#if defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865)
 struct pm132_lease l=r.backing.image;r.root.lease=(struct s844_lease){l.pa,l.generation,l.owner,l.pages};
#endif
 r.root.ready=true;if(!nr132_audit(safe,c,b,slot,g,&r))return false;
 *out=r;return true;
}

/* Root metadata is authenticated by its own shared-pool owner, not trusted
 * merely because it has an address inside PM132. Audit a stack snapshot
 * through the existing external-record checks; table pages never relocate. */
static bool nr132_bank_shape(const struct nr132_bank *b){
 if(!b||!b->backing||!nb132_external(b->backing,b,sizeof *b,_Alignof(struct nr132_bank))||
    !b->store.owner||b->store.owner==b->backing->metadata.owner||
    (b->store.pool==b->backing->backing&&b->store.owner==b->backing->owner)||
    b->store.pool!=b->backing->metadata.pool||!b->store.shared||
    b->capacity>SIZE_MAX/sizeof(*b->records)||(!b->capacity!=!b->records)||
    !pm132_table_matches(&b->store,b->records,b->capacity*sizeof(*b->records)))return false;
 size_t n=b->capacity>b->backing->capacity?b->capacity:b->backing->capacity;
 for(size_t i=0;i<n;i++){
  const struct nr132_root *r=i<b->capacity?b->records+i:0;
  const struct pm132_lease *l=i<b->backing->capacity?b->backing->leases+2*i:0;
  bool live=l&&l[0].generation;
  if(live){
   if(!r||!r->root.ready||!nr132_same(r->backing.image,l[0])||!nr132_same(r->backing.tables,l[1]))return false;
  }else if(r){
   const unsigned char *p=(const unsigned char*)r;
   for(size_t j=0;j<sizeof *r;j++)if(p[j])return false;
  }
 }
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b->backing->vm){
  const struct vm134_bank *v=b->backing->vm;
  if(v->pool!=b->backing->backing||!vm134_audit(v))return false;
  for(size_t j=0;j<v->capacity;j++)if(v->rows[j].kind){
   bool found=false;for(size_t i=0;i<b->capacity;i++)if(b->records[i].root.ready&&b->records[i].root.built.root==v->rows[j].root&&b->records[i].backing.image.generation==v->rows[j].gen){found=true;break;}
   if(!found)return false;
  }
 }
#endif
 return true;
}
bool nr132_bank_open(struct nr132_bank *b,struct nb132_bank *backing,uint32_t owner){
 if(!b||!backing||!owner||!nb132_external(backing,b,sizeof *b,_Alignof(struct nr132_bank))||
    b->backing||b->records||b->capacity||backing->capacity||owner==backing->metadata.owner||
    (backing->metadata.pool==backing->backing&&owner==backing->owner)||
    !pm132_table_start_shared(&b->store,backing->metadata.pool,owner))return false;
 b->backing=backing;return nr132_bank_shape(b);
}
static bool nr132_bank_inputs(const struct nr132_bank *b,const struct s842_root *safe,const struct s842_cache *c,const struct s846_guard *g){
 return nr132_bank_shape(b)&&safe&&c&&safe->plan.capacity&&safe->plan.capacity<=SIZE_MAX/P&&
  nb132_external(b->backing,safe,sizeof *safe,_Alignof(struct s842_root))&&
  nb132_external(b->backing,c,sizeof *c,_Alignof(struct s842_cache))&&
  nb132_external(b->backing,safe->plan.tables,safe->plan.capacity*P,P)&&
  (!g||nb132_external(b->backing,g,sizeof *g,_Alignof(struct s846_guard)))&&
  separate(b,sizeof *b,safe,sizeof *safe)&&separate(b,sizeof *b,c,sizeof *c)&&
  separate(b,sizeof *b,safe->plan.tables,safe->plan.capacity*P)&&
  (!g||separate(b,sizeof *b,g,sizeof *g))&&s842_audit(safe,c)&&
  nr132_hidden(safe,b->backing->backing)&&nr132_hidden(safe,b->store.pool);
}
static bool nr132_bank_grow(struct nr132_bank *b){
 size_t old=b->capacity,max=SIZE_MAX/sizeof(*b->records);
 if(old>=max)return false;
 size_t n=old?(old>max/2?max:old*2):(max<4?max:4);
 size_t prior=old*sizeof(*b->records);
 for(;;){
  size_t bytes=n*sizeof(*b->records);
  if(b->records&&pm132_table_resize(&b->store,b->records,prior,bytes)){b->capacity=n;return true;}
  struct nr132_root *p=pm132_table_allocate(&b->store,bytes);
  if(p){
   for(size_t i=0;i<old;i++)p[i]=b->records[i];
   if(b->records&&!pm132_table_release(&b->store,b->records,prior)){
    (void)pm132_table_release(&b->store,p,bytes);return false;
   }
   b->records=p;b->capacity=n;return true;
  }
  if(n==old+1)return false;
  n=old+(n-old)/2;
 }
}
static bool nr132_bank_trim(struct nr132_bank *b){
 size_t n=b->capacity;
 while(n&&!b->records[n-1].root.ready)--n;
 size_t old=b->capacity*sizeof(*b->records);
 if(!n&&b->records){
  if(!pm132_table_release(&b->store,b->records,old))return false;
  b->records=0;b->capacity=0;
 }else if(n&&n<=b->capacity/2&&pm132_table_resize(&b->store,b->records,old,n*sizeof(*b->records)))b->capacity=n;
 return true;
}
bool nr132_bank_create(struct nr132_bank *b,const struct s842_root *safe,const struct s842_cache *c,size_t slot,struct s846_extent e,const struct s846_guard *g){
 if(!nr132_bank_inputs(b,safe,c,g)||!nr132_extent_ok(e)||slot>b->capacity||slot>b->backing->capacity||
    (slot<b->capacity&&b->records[slot].root.ready))return false;
 if(slot==b->capacity&&!nr132_bank_grow(b))return false;
 struct nb132_pair pair;struct pg_plan shape;
 size_t tables=nr132_plan(safe,c,b->backing,slot,e,g,&shape,0)?pg_x64_table_demand(&shape):0;
 if(!tables||tables>UINT32_MAX||!nb132_reserve_sized(b->backing,slot,e.code+e.data+e.stack,(uint32_t)tables,&pair)){
  (void)nr132_bank_trim(b);return false;
 }
 struct nr132_root r={0};
 if(!nr132_build(safe,c,b->backing,slot,e,g,&r)){
  if(nb132_retire(b->backing,slot,pair))(void)nr132_bank_trim(b);
  return false;
 }
 b->records[slot]=r;return nr132_bank_shape(b);
}
bool nr132_bank_read(const struct nr132_bank *b,const struct s842_root *safe,const struct s842_cache *c,size_t slot,const struct s846_guard *g,struct nr132_root *out){
 if(!nr132_bank_inputs(b,safe,c,g)||slot>=b->capacity||!b->records[slot].root.ready||
    !nr132_record(safe,c,b->backing,g,out)||!separate(b,sizeof *b,out,sizeof *out))return false;
 struct nr132_root r=b->records[slot];
 if(!nr132_audit(safe,c,b->backing,slot,g,&r))return false;
 *out=r;return true;
}
bool nr132_bank_copy_audited(const struct nr132_bank *b,size_t slot,struct nr132_root *out){
 if(!b||!b->backing||!out||slot>=b->capacity||!b->records[slot].root.ready||
    !nb132_external(b->backing,out,sizeof *out,_Alignof(struct nr132_root))||!separate(b,sizeof *b,out,sizeof *out))return false;
 *out=b->records[slot];return true;
}
bool nr132_bank_audit(const struct nr132_bank *b,const struct s842_root *safe,const struct s842_cache *c,const struct s846_guard *g){
 if(!nr132_bank_inputs(b,safe,c,g))return false;
 for(size_t i=0;i<b->capacity;i++)if(b->records[i].root.ready){
  struct nr132_root r=b->records[i];
  if(!nr132_audit(safe,c,b->backing,i,g,&r))return false;
 }
 return true;
}
bool nr132_bank_retire(struct nr132_bank *b,const struct s842_root *safe,const struct s842_cache *c,size_t slot,const struct s846_guard *g,struct nb132_pair pair,uint64_t root){
 struct nr132_root r={0};
 if(!nr132_bank_read(b,safe,c,slot,g,&r)||root!=r.root.built.root||
    !nr132_same(pair.image,r.backing.image)||!nr132_same(pair.tables,r.backing.tables)||
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    (b->backing->vm&&vm134_present(b->backing->vm,root,pair.image.generation))||
#endif
    !nb132_retire(b->backing,slot,pair))return false;
 volatile unsigned char *p=(volatile unsigned char*)(b->records+slot);
 for(size_t i=0;i<sizeof r;i++)p[i]=0;
 return nr132_bank_trim(b)&&nr132_bank_shape(b);
}

#endif
