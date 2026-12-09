#include <styleos/physical_memory_132.h>
#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
#include <styleos/native_backing_132.h>
#endif
#include <stdatomic.h>
#define P BOOT_MEMORY_PAGE
/* One transaction gate for the physical ledger, table stores and native
 * backing banks. A bank may touch two pools: one lock avoids lock-order
 * inversion and keeps its multi-lease rollback invisible to other callers.
 * No callbacks, sleeping, scheduling or firmware calls under the gate.
 * Bare x86 callers preserve IF; NMI handlers must never enter PM132.
 * This is a conservative synchronization boundary, not a scalable allocator
 * or a TLB/lease-lifetime protocol. Borrowed data still needs external pins. */
static atomic_flag pm132_gate=ATOMIC_FLAG_INIT;
static uintptr_t pm132_enter(void){
 uintptr_t flags=0;
#if defined(__x86_64__) && !__STDC_HOSTED__
 __asm__ volatile("pushfq; pop %0; cli":"=r"(flags)::"memory");
#endif
 while(atomic_flag_test_and_set_explicit(&pm132_gate,memory_order_acquire)){
#if defined(__x86_64__) || defined(__i386__)
  __asm__ volatile("pause":::"memory");
#endif
 }
 return flags;
}
static void pm132_leave(uintptr_t flags){
 atomic_flag_clear_explicit(&pm132_gate,memory_order_release);
#if defined(__x86_64__) && !__STDC_HOSTED__
 if(flags&0x200u)__asm__ volatile("sti":::"memory");
#else
 (void)flags;
#endif
}
static bool span(uintptr_t start,size_t n,struct boot_range *r){
 if(!start||!n||n>UINTPTR_MAX-start)return false;
 *r=(struct boot_range){start,start+n};return true;
}
static bool overlap(struct boot_range a,struct boot_range b){return a.start<b.end&&b.start<a.end;}
static bool region(const struct pm132_region *r,struct boot_range *pa,struct boot_range *va,struct boot_range *meta){
 if(!r->pa||r->pa%P||!r->pages||r->pages>UINT64_MAX/P||r->pages>SIZE_MAX/P||r->pages>SIZE_MAX/sizeof(*r->ledger)||r->pages*P>UINT64_MAX-r->pa||
    (uintptr_t)r->mapping%P||(uintptr_t)r->ledger%_Alignof(struct pm132_page)||r->ledger_bytes<r->pages*sizeof(*r->ledger))return false;
 *pa=(struct boot_range){r->pa,r->pa+r->pages*P};
 return span((uintptr_t)r->mapping,(size_t)(r->pages*P),va)&&span((uintptr_t)r->ledger,r->ledger_bytes,meta)&&!overlap(*va,*meta);
}
static void wipe(void *ptr,size_t bytes){volatile unsigned char *p=ptr;while(bytes--)*p++=0;}
static bool init_pool(struct pm132 *p,const struct pm132_region *r,size_t n,bool lazy,uint64_t *marks){
 struct boot_range control,descs,water={0};
 if(!p||!r||!n||(!lazy&&marks)||(lazy&&n!=1&&!marks)||n>SIZE_MAX/sizeof(*r)||(uintptr_t)p%_Alignof(struct pm132)||(uintptr_t)r%_Alignof(struct pm132_region)||p->ready||
    !span((uintptr_t)p,sizeof *p,&control)||!span((uintptr_t)r,n*sizeof(*r),&descs)||overlap(control,descs))return false;
 if(marks&&((uintptr_t)marks%_Alignof(uint64_t)||!span((uintptr_t)marks,n*sizeof(*marks),&water)||overlap(water,control)||overlap(water,descs)))return false;
 uint64_t total=0;
 for(size_t i=0;i<n;i++){
  struct boot_range a,b,c;
  if(!region(r+i,&a,&b,&c)||overlap(control,b)||overlap(control,c)||overlap(descs,b)||overlap(descs,c)||(marks&&(overlap(water,b)||overlap(water,c)))||r[i].pages>UINT64_MAX-total)return false;
  for(size_t j=0;j<i;j++){
   struct boot_range x,y,z;if(!region(r+j,&x,&y,&z)||overlap(a,x)||overlap(b,y)||overlap(b,z)||overlap(c,y)||overlap(c,z))return false;
  }
  total+=r[i].pages;
 }
 /* All validation precedes the first mutation. Free data pages are scrubbed
  * on admission of an allocation, not by walking all installed RAM at boot. */
 if(!lazy)for(size_t i=0;i<n;i++)wipe(r[i].ledger,(size_t)r[i].pages*sizeof(*r[i].ledger));
 if(marks)for(size_t i=0;i<n;i++)marks[i]=0;
 *p=(struct pm132){.regions=r,.count=n,.next=1,.total=total,.ready=true,.initialized=lazy?0:total,.lazy=lazy,.initialized_regions=marks};return true;
}
static bool pm132_init_locked(struct pm132 *p,const struct pm132_region *r,size_t n){return init_pool(p,r,n,false,0);}
static bool pm132_init_lazy_locked(struct pm132 *p,const struct pm132_region *r){return init_pool(p,r,1,true,0);}
static bool pm132_init_lazy_many_locked(struct pm132 *p,const struct pm132_region *r,size_t n,uint64_t *marks){return marks&&init_pool(p,r,n,true,marks);}
static bool ready(const struct pm132 *p){
 if(!p||((uintptr_t)p%_Alignof(struct pm132))||!p->ready||!p->regions||!p->count||p->count>SIZE_MAX/sizeof(*p->regions)||!p->next||p->used>p->initialized||p->initialized>p->total)return false;
 if(!p->lazy)return !p->initialized_regions&&p->initialized==p->total;
 if(!p->initialized_regions)return p->count==1&&p->total==p->regions[0].pages;
 uint64_t total=0,initialized=0;
 for(size_t i=0;i<p->count;i++){
  uint64_t pages=p->regions[i].pages,mark=p->initialized_regions[i];
  if(mark>pages||pages>UINT64_MAX-total||mark>UINT64_MAX-initialized)return false;
  total+=pages;initialized+=mark;
 }
 return total==p->total&&initialized==p->initialized;
}
static uint64_t initialized_pages(const struct pm132 *p,const struct pm132_region *r){return !p->lazy?r->pages:p->initialized_regions?p->initialized_regions[r-p->regions]:p->initialized;}
static void advance_initialized(struct pm132 *p,const struct pm132_region *r,uint64_t end){
 uint64_t old=initialized_pages(p,r);
 if(p->lazy&&end>old){p->initialized+=end-old;if(p->initialized_regions)p->initialized_regions[r-p->regions]=end;}
}
static bool output_ok(const struct pm132 *p,const void *out,size_t bytes,size_t alignment){
 struct boot_range o,a,b;
 if((uintptr_t)out%alignment||!span((uintptr_t)out,bytes,&o)||!span((uintptr_t)p,sizeof *p,&a)||!span((uintptr_t)p->regions,p->count*sizeof(*p->regions),&b)||overlap(o,a)||overlap(o,b))return false;
 if(p->initialized_regions){struct boot_range m;if(!span((uintptr_t)p->initialized_regions,p->count*sizeof(uint64_t),&m)||overlap(o,m))return false;}
 for(size_t i=0;i<p->count;i++){struct boot_range x,y,z;if(!region(p->regions+i,&x,&y,&z)||overlap(o,y)||overlap(o,z))return false;}
 return true;
}
/* A head records the complete run; continuation pages carry the same token
 * and owner, but pages==0. Never trust a copied or interior lease. */
static bool locate(const struct pm132 *p,struct pm132_lease l,const struct pm132_region **r,uint64_t *at){
 if(!ready(p)||!l.generation||l.generation>=p->next||!l.owner||!l.pages||l.pa%P)return false;
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *v=p->regions+i;
  if(l.pa<v->pa||(l.pa-v->pa)/P>=v->pages)continue;
  uint64_t j=(l.pa-v->pa)/P;
  uint64_t initialized=initialized_pages(p,v);
  if(j>=initialized||l.pages>initialized-j)return false;
  for(uint32_t k=0;k<l.pages;k++){
   const struct pm132_page *m=v->ledger+j+k;
   if(m->owner!=l.owner||m->generation!=l.generation||m->pages!=(k?0:l.pages))return false;
  }
  *r=v;*at=j;return true;
 }
 return false;
}
static bool pm132_live_locked(const struct pm132 *p,struct pm132_lease l){const struct pm132_region *r;uint64_t at;return locate(p,l,&r,&at);}
/* Full inventory audit also rejects partial, malformed or orphan leases.
 * Cost is proportional to admitted pages, not an arbitrary slot count. */
typedef bool (*pm132_visit)(void *,struct pm132_lease);
struct allocation_search {uint32_t need;const struct pm132_region *region,*only;uint64_t at;};
static bool inventory_scan(const struct pm132 *p,struct pm132_stats *out,pm132_visit visit,void *context,struct allocation_search *search){
 if(!ready(p))return false;
 struct pm132_stats s={0};
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *r=p->regions+i;uint64_t run=0;
  if(r->pages>UINT64_MAX-s.total)return false;
  s.total+=r->pages;
  const uint64_t initialized=initialized_pages(p,r);
  for(uint64_t j=0;j<initialized;){
   const struct pm132_page *m=r->ledger+j;
   if(!m->generation){
    if(m->owner||m->pages)return false;
    ++run;++s.free;++j;if(run>s.largest_run)s.largest_run=run;
    if(search&&!search->region&&(!search->only||search->only==r)&&run==search->need){search->region=r;search->at=j-run;}
    continue;
   }
   run=0;if(!m->owner||!m->pages||m->pages>initialized-j||m->generation>=p->next)return false;
   for(uint32_t k=1;k<m->pages;k++){const struct pm132_page *c=m+k;if(c->generation!=m->generation||c->owner!=m->owner||c->pages)return false;}
   if(visit&&!visit(context,(struct pm132_lease){r->pa+j*P,m->generation,m->owner,m->pages}))return false;
   s.used+=m->pages;j+=m->pages;
  }
  /* The untouched tail has never contained an admitted lease. Combine
   * it with the audited free suffix without reading firmware residue. */
  uint64_t tail=r->pages-initialized;
  if(tail){
   if(search&&!search->region&&(!search->only||search->only==r)&&run+tail>=search->need){search->region=r;search->at=initialized-run;}
   run+=tail;s.free+=tail;if(run>s.largest_run)s.largest_run=run;
  }
 }
 if(s.total!=p->total||s.used!=p->used||s.free!=s.total-s.used)return false;
 *out=s;return true;
}
static bool inventory_visit(const struct pm132 *p,struct pm132_stats *out,pm132_visit visit,void *context){return inventory_scan(p,out,visit,context,0);}
static bool inventory(const struct pm132 *p,struct pm132_stats *out){return inventory_scan(p,out,0,0,0);}
struct owner_inventory {uint32_t owner;uint64_t pages;};
static bool count_owner(void *context,struct pm132_lease l){
 struct owner_inventory *o=context;
 if(l.owner==o->owner){if(l.pages>UINT64_MAX-o->pages)return false;o->pages+=l.pages;}
 return true;
}
static bool pm132_stats_locked(const struct pm132 *p,struct pm132_stats *out){return ready(p)&&output_ok(p,out,sizeof *out,_Alignof(struct pm132_stats))&&inventory(p,out);}
/* Internal helper consumes an already authenticated receipt span. The
 * public external and owned-table paths establish distinct provenance. */
static bool owner_matches_receipts(const struct pm132 *p,uint32_t owner,const struct pm132_lease *leases,size_t n){
 struct pm132_stats s;struct owner_inventory owned={owner,0};
 if(!inventory_visit(p,&s,count_owner,&owned))return false;
 uint64_t expected=0;
 for(size_t i=0;i<n;i++){
  struct pm132_lease l=leases[i];
  if(!l.generation){if(l.pa||l.owner||l.pages)return false;continue;}
  if(l.owner!=owner||!pm132_live_locked(p,l)||l.pages>s.used-expected)return false;
  for(size_t j=0;j<i;j++)if(leases[j].generation==l.generation||leases[j].pa==l.pa)return false;
  expected+=l.pages;
 }
 return expected==owned.pages;
}
static bool pm132_owner_matches_locked(const struct pm132 *p,uint32_t owner,const struct pm132_lease *leases,size_t n){
 if(!owner||!ready(p)||n>SIZE_MAX/sizeof(*leases)||(!leases!=!n)||
    (n&&!output_ok(p,leases,n*sizeof(*leases),_Alignof(struct pm132_lease))))return false;
 return owner_matches_receipts(p,owner,leases,n);
}
static bool acquire(struct pm132 *p,const struct pm132_region *only,uint32_t owner,uint32_t pages,struct pm132_lease *out){
 if(!ready(p)||!owner||!pages||p->next==UINT64_MAX||pages>p->total-p->used||!output_ok(p,out,sizeof *out,_Alignof(struct pm132_lease)))return false;
 /* Select first fit during the full read-only validation pass. Even if
  * a fit is found early, refuse corruption in any later region before
  * scrubbing bytes or publishing a lease. No second free-page scan. */
 struct pm132_stats s;struct allocation_search search={.need=pages,.only=only};
 if(!inventory_scan(p,&s,0,0,&search)||!search.region)return false;
 const struct pm132_region *r=search.region;uint64_t at=search.at;
 struct pm132_lease l={r->pa+at*P,p->next,owner,pages};
 wipe((unsigned char*)r->mapping+(size_t)(at*P),(size_t)pages*P);
 for(uint32_t k=0;k<pages;k++)r->ledger[at+k]=(struct pm132_page){l.generation,owner,k?0:pages};
 advance_initialized(p,r,at+pages);
 ++p->next;p->used+=pages;*out=l;return true;
}
static bool pm132_acquire_locked(struct pm132 *p,uint32_t owner,uint32_t pages,struct pm132_lease *out){return acquire(p,0,owner,pages,out);}
static bool pm132_acquire_region_locked(struct pm132 *p,size_t index,uint32_t owner,uint32_t pages,struct pm132_lease *out){
 return ready(p)&&index<p->count&&acquire(p,p->regions+index,owner,pages,out);
}
static void release_located(struct pm132 *p,const struct pm132_region *r,uint64_t at,struct pm132_lease l){
 wipe((unsigned char*)r->mapping+(size_t)(at*P),(size_t)l.pages*P);
 for(uint32_t k=0;k<l.pages;k++)r->ledger[at+k]=(struct pm132_page){0};
 p->used-=l.pages;
}
static bool pm132_release_locked(struct pm132 *p,uint32_t owner,struct pm132_lease l){
 const struct pm132_region *r;uint64_t at;struct pm132_stats s;
 if(owner!=l.owner||!locate(p,l,&r,&at)||!inventory(p,&s))return false;
 release_located(p,r,at,l);return true;
}
static bool pm132_release_many_locked(struct pm132 *p,uint32_t owner,const struct pm132_lease *v,size_t n){
 struct pm132_stats s;
 if(!ready(p)||!owner||!n||n>SIZE_MAX/sizeof *v||!output_ok(p,v,n*sizeof *v,_Alignof(struct pm132_lease))||!inventory(p,&s))return false;
 uint64_t pages=0;
 for(size_t i=0;i<n;i++){
  const struct pm132_region *r;uint64_t at;
  if(v[i].owner!=owner||!locate(p,v[i],&r,&at)||v[i].pages>s.used-pages)return false;
  for(size_t j=0;j<i;j++)if(v[i].generation==v[j].generation||v[i].pa==v[j].pa)return false;
  pages+=v[i].pages;
 }
 /* All receipts and the complete ledger were validated under the gate.
  * Distinct live runs cannot overlap; no callback or relocation intervenes. */
 for(size_t i=0;i<n;i++){
  for(size_t j=0;j<p->count;j++){
   const struct pm132_region *r=&p->regions[j];
   if(v[i].pa>=r->pa&&(v[i].pa-r->pa)/P<r->pages){release_located(p,r,(v[i].pa-r->pa)/P,v[i]);break;}
  }
 }
 return true;
}

static bool pm132_resize_locked(struct pm132 *p,uint32_t owner,struct pm132_lease *l,uint32_t pages){
 if(!ready(p)||!pages||!output_ok(p,l,sizeof *l,_Alignof(struct pm132_lease)))return false;
 const struct pm132_region *r;uint64_t at;struct pm132_stats s;
 if(owner!=l->owner||!locate(p,*l,&r,&at)||!inventory(p,&s))return false;
 uint32_t old=l->pages;
 if(pages==old)return true;
 if(p->next==UINT64_MAX||pages>r->pages-at)return false;
 if(pages>old){
  const uint64_t initialized=initialized_pages(p,r);
  for(uint32_t k=old;k<pages&&at+k<initialized;k++)if(r->ledger[at+k].generation)return false;
  wipe((unsigned char*)r->mapping+(size_t)((at+old)*P),(size_t)(pages-old)*P);
 }else{
  wipe((unsigned char*)r->mapping+(size_t)((at+pages)*P),(size_t)(old-pages)*P);
  for(uint32_t k=pages;k<old;k++)r->ledger[at+k]=(struct pm132_page){0};
 }
 for(uint32_t k=0;k<pages;k++)r->ledger[at+k]=(struct pm132_page){p->next,owner,k?0:pages};
 advance_initialized(p,r,at+pages);
 p->used=p->used-old+pages;l->pages=pages;l->generation=p->next++;return true;
}

static uint32_t table_pages(size_t n){
 if(!n||n>SIZE_MAX-(P-1))return 0;
 size_t pages=(n+P-1)/P;return pages<=UINT32_MAX?(uint32_t)pages:0;
}
static void *table_pointer(const struct pm132 *p,struct pm132_lease l){
 const struct pm132_region *r;uint64_t at;
 return locate(p,l,&r,&at)?(unsigned char*)r->mapping+(size_t)(at*P):0;
}
static bool table_audit(const struct pm132_table_store *t){
 struct pm132_stats s;struct owner_inventory owned={t?t->owner:0,0};
 if(!t||!t->owner||!ready(t->pool)||
    !output_ok(t->pool,(void*)t,sizeof *t,_Alignof(struct pm132_table_store))||
    !inventory_visit(t->pool,&s,count_owner,&owned))return false;
 uint64_t used=0;
 for(unsigned i=0;i<2;i++){
  struct pm132_lease l=t->leases[i];
  if(!l.generation){if(l.pa||l.owner||l.pages||t->bytes[i])return false;continue;}
  if(l.owner!=t->owner||l.pages!=table_pages(t->bytes[i])||!table_pointer(t->pool,l))return false;
  if(i&&t->leases[0].generation==l.generation)return false;
  used+=l.pages;
 }
 if(!t->shared)return used==s.used;
 return used==owned.pages;
}
static bool table_start(struct pm132_table_store *t,struct pm132 *p,uint32_t owner,bool shared){
 struct pm132_stats s;struct owner_inventory owned={owner,0};
 if(!owner||!ready(p)||!output_ok(p,t,sizeof *t,_Alignof(struct pm132_table_store))||
    t->pool||t->owner||t->shared||!inventory_visit(p,&s,count_owner,&owned)||(!shared&&s.used)||(shared&&owned.pages))return false;
 for(unsigned i=0;i<2;i++)if(t->leases[i].generation||t->leases[i].pa||t->leases[i].owner||t->leases[i].pages||t->bytes[i])return false;
 t->pool=p;t->owner=owner;t->shared=shared;return true;
}
static bool pm132_table_start_locked(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){return table_start(t,p,owner,false);}
static bool pm132_table_start_shared_locked(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){return table_start(t,p,owner,true);}
static void * pm132_table_allocate_locked(struct pm132_table_store *t,size_t n){
 uint32_t pages=table_pages(n);if(!pages||!table_audit(t))return 0;
 for(unsigned i=0;i<2;i++)if(!t->leases[i].generation){
  if(!pm132_acquire_locked(t->pool,t->owner,pages,&t->leases[i]))return 0;
  t->bytes[i]=n;return table_pointer(t->pool,t->leases[i]);
 }
 return 0;
}
static bool pm132_table_release_locked(struct pm132_table_store *t,void *p,size_t n){
 if(!p||!n||!table_audit(t))return false;
 for(unsigned i=0;i<2;i++)if(t->bytes[i]==n&&table_pointer(t->pool,t->leases[i])==p){
  if(!pm132_release_locked(t->pool,t->owner,t->leases[i]))return false;
  t->leases[i]=(struct pm132_lease){0};t->bytes[i]=0;return true;
 }
 return false;
}
static bool pm132_table_resize_locked(struct pm132_table_store *t,void *p,size_t old,size_t n){
 uint32_t pages=table_pages(n);if(!p||!old||!pages||!table_audit(t))return false;
 for(unsigned i=0;i<2;i++)if(t->bytes[i]==old&&table_pointer(t->pool,t->leases[i])==p){
  if(!pm132_resize_locked(t->pool,t->owner,&t->leases[i],pages))return false;
  /* Scrub the retained partial page too, not just whole page changes. */
  size_t lo=n<old?n:old,hi=n<old?(size_t)pages*P:n;
  wipe((unsigned char*)p+lo,hi-lo);t->bytes[i]=n;return true;
 }
 return false;
}
static bool pm132_table_matches_locked(const struct pm132_table_store *t,const void *p,size_t n){
 if(!table_audit(t)||(!p!=!n))return false;
 unsigned live=0,matches=0;
 for(unsigned i=0;i<2;i++)if(t->leases[i].generation){
  ++live;if(table_pointer(t->pool,t->leases[i])==p&&t->bytes[i]==n)++matches;
 }
 return p?live==1&&matches==1:live==0;
}

/* A receipt table can itself reside in the same allocator. Authenticate
 * its exact dedicated owner and sole live allocation before reading it;
 * neither an arbitrary interior pointer nor a table owned by the target
 * owner is accepted. The external API retains its strict alias rejection. */
static bool pm132_owner_matches_table_locked(const struct pm132 *p,uint32_t owner,const struct pm132_table_store *store,const struct pm132_lease *leases,size_t n){
 if(!owner||!ready(p)||!store||!output_ok(p,store,sizeof *store,_Alignof(struct pm132_table_store))||
    store->pool!=p||!store->shared||!store->owner||store->owner==owner||
    n>SIZE_MAX/sizeof(*leases)||(!leases!=!n)||
    (n&&((uintptr_t)leases%_Alignof(struct pm132_lease)))||
    !pm132_table_matches_locked(store,leases,n*sizeof(*leases)))return false;
 return owner_matches_receipts(p,owner,leases,n);
}

/* Exact shared owner and sole-live-receipt proof. Validate the external
 * bindings first, then inspect each live ledger head once. Free pages need
 * no per-store lookup, and unrelated owners still undergo full inventory
 * validation. No per-page allocation or store-count-sized stack scratch. */
struct binding_inventory {const struct pm132_table_binding *b;size_t count;uint64_t pages;};
static bool match_binding_head(void *context,struct pm132_lease l){
 struct binding_inventory *v=context;
 for(size_t i=0;i<v->count;i++){
  const struct pm132_table_store *t=v->b[i].store;
  if(t->owner!=l.owner)continue;
  for(unsigned j=0;j<2;j++){
   const struct pm132_lease e=t->leases[j];
   if(e.pa==l.pa&&e.generation==l.generation&&e.pages==l.pages&&e.owner==l.owner){
    if(l.pages>UINT64_MAX-v->pages)return false;
    v->pages+=l.pages;return true;
   }
  }
  return false; /* an extra lease for a represented owner */
 }
 return true; /* other legitimate clients may share the pool */
}
static bool pm132_tables_match_locked(const struct pm132 *p,const struct pm132_table_binding *b,size_t n){
 struct pm132_stats stats;uint64_t expected=0;
 if(!ready(p)||!b||!n||n>SIZE_MAX/sizeof(*b)||!output_ok(p,b,n*sizeof(*b),_Alignof(struct pm132_table_binding)))return false;
 for(size_t i=0;i<n;i++){
  const struct pm132_table_store *t=b[i].store;
  if(!t||!output_ok(p,t,sizeof *t,_Alignof(struct pm132_table_store))||t->pool!=p||!t->shared||!t->owner||(!b[i].data!=!b[i].bytes))return false;
  for(size_t j=0;j<i;j++)if(b[j].store->owner==t->owner)return false;
  unsigned live=0;
  for(unsigned j=0;j<2;j++){
   struct pm132_lease l=t->leases[j];
   if(!l.generation){if(l.pa||l.owner||l.pages||t->bytes[j])return false;continue;}
   if(++live!=1||l.owner!=t->owner||l.pages!=table_pages(t->bytes[j])||t->bytes[j]!=b[i].bytes||table_pointer(p,l)!=b[i].data||l.pages>UINT64_MAX-expected)return false;
   expected+=l.pages;
  }
  if(live!=(b[i].data?1u:0u))return false;
 }
 struct binding_inventory v={b,n,0};
 return inventory_visit(p,&stats,match_binding_head,&v)&&v.pages==expected;
}

#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
/* Separate pools remain supported. An explicitly shared pool uses a
 * separately owned, exact receipt table; all external outputs still must
 * be outside the allocator, its ledgers, and control metadata. */
static bool nb_separate(const struct pm132 *a,const struct pm132 *b){
 if(a==b||!ready(a)||!ready(b)||!output_ok(a,b,sizeof *b,_Alignof(struct pm132))||
    !output_ok(b,a,sizeof *a,_Alignof(struct pm132))||
    !output_ok(a,b->regions,b->count*sizeof(*b->regions),_Alignof(struct pm132_region))||
    !output_ok(b,a->regions,a->count*sizeof(*a->regions),_Alignof(struct pm132_region))||
    (a->initialized_regions&&!output_ok(b,a->initialized_regions,a->count*sizeof(uint64_t),_Alignof(uint64_t)))||
    (b->initialized_regions&&!output_ok(a,b->initialized_regions,b->count*sizeof(uint64_t),_Alignof(uint64_t))))return false;
 for(size_t i=0;i<a->count;i++){
  struct boot_range pa,va,meta;
  if(!region(a->regions+i,&pa,&va,&meta)||
     !output_ok(b,(void*)(uintptr_t)va.start,va.end-va.start,P)||
     !output_ok(b,(void*)(uintptr_t)meta.start,meta.end-meta.start,_Alignof(struct pm132_page)))return false;
  for(size_t j=0;j<b->count;j++){
   struct boot_range x,y,z;if(!region(b->regions+j,&x,&y,&z)||overlap(pa,x))return false;
  }
 }
 return true;
}
static bool nb_pages(uint32_t n){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* Exact layout validation happens in the installed root/ELF admission.
  * PM132's receipt width and available physical runs bound this allocator. */
 return n>=3;
#else
 return n>=3&&n<=STYLEOS_RUNTIME_CODE_PAGES+STYLEOS_RUNTIME_DATA_PAGES+STYLEOS_RUNTIME_STACK_PAGES;
#endif
}
static bool nb_same(struct pm132_lease a,struct pm132_lease b){return a.pa==b.pa&&a.generation==b.generation&&a.owner==b.owner&&a.pages==b.pages;}
static bool nb_output(const struct nb132_bank *b,const void *out,size_t bytes,size_t align){
 struct boot_range x,y;
 return output_ok(b->backing,out,bytes,align)&&output_ok(b->metadata.pool,out,bytes,align)&&
  span((uintptr_t)b,sizeof *b,&x)&&span((uintptr_t)out,bytes,&y)&&!overlap(x,y);
}
static bool nb132_audit_locked(const struct nb132_bank *b){
 if(!b||!b->owner||!b->metadata.owner||b->owner==b->metadata.owner||
    ((b->excluded.start||b->excluded.end)&&(!b->excluded.start||b->excluded.end<=b->excluded.start||((b->excluded.start|b->excluded.end)&(P-1))))||
    !(b->backing==b->metadata.pool?ready(b->backing):nb_separate(b->backing,b->metadata.pool))||
    !output_ok(b->backing,b,sizeof *b,_Alignof(struct nb132_bank))||
    !output_ok(b->metadata.pool,b,sizeof *b,_Alignof(struct nb132_bank))||
    b->capacity>SIZE_MAX/(2*sizeof(*b->leases))||(!b->capacity!=!b->leases)||
    !b->metadata.shared||!pm132_table_matches_locked(&b->metadata,b->leases,b->capacity*2*sizeof(*b->leases))||
    !(b->backing==b->metadata.pool?
      pm132_owner_matches_table_locked(b->backing,b->owner,&b->metadata,b->leases,b->capacity*2):
      pm132_owner_matches_locked(b->backing,b->owner,b->leases,b->capacity*2)))return false;
 for(size_t i=0;i<b->capacity;i++){
  const struct pm132_lease *l=b->leases+2*i;
  if(!l[0].generation!=!l[1].generation)return false;
  if(l[0].generation&&(!nb_pages(l[0].pages)||!l[1].pages))return false;
 }
 return true;
}
static bool nb132_external_locked(const struct nb132_bank *b,const void *p,size_t n,size_t alignment){
 return alignment&&!(alignment&(alignment-1))&&nb132_audit_locked(b)&&nb_output(b,p,n,alignment);
}
static bool nb_init(struct nb132_bank *b,struct pm132 *p,struct pm132 *meta,uint32_t owner,uint32_t metadata_owner,bool shared){
 if(!b||!owner||!metadata_owner||owner==metadata_owner||
    !(shared?(p==meta&&ready(p)):nb_separate(p,meta))||
    !output_ok(p,b,sizeof *b,_Alignof(struct nb132_bank))||!output_ok(meta,b,sizeof *b,_Alignof(struct nb132_bank))||
    b->backing||b->owner||b->leases||b->capacity||!pm132_owner_matches_locked(p,owner,0,0)||
    !pm132_table_start_shared_locked(&b->metadata,meta,metadata_owner))return false;
 b->backing=p;b->owner=owner;return nb132_audit_locked(b);
}
static bool nb132_init_locked(struct nb132_bank *b,struct pm132 *p,struct pm132 *meta,uint32_t owner,uint32_t metadata_owner){
 return nb_init(b,p,meta,owner,metadata_owner,false);
}
static bool nb132_init_shared_locked(struct nb132_bank *b,struct pm132 *p,uint32_t owner,uint32_t metadata_owner){
 return nb_init(b,p,p,owner,metadata_owner,true);
}
static bool nb132_exclude_locked(struct nb132_bank *b,struct boot_range x){
 if(!nb132_audit_locked(b)||b->capacity||b->excluded.start||b->excluded.end||!x.start||x.end<=x.start||((x.start|x.end)&(P-1)))return false;
 const struct pm132 *p[]={b->backing,b->metadata.pool};
 for(unsigned k=0;k<2;k++)for(size_t i=0;i<p[k]->count;i++){
  const struct pm132_region *r=&p[k]->regions[i];
  if(overlap(x,(struct boot_range){r->pa,r->pa+r->pages*P}))return false;
 }
 b->excluded=x;return true;
}
static bool nb_grow(struct nb132_bank *b){
 const size_t width=2*sizeof(*b->leases),max=SIZE_MAX/width;
 size_t old=b->capacity;if(old==max)return false;
 size_t n=old?(old>max/2?max:old*2):(max<4?max:4);
 for(;;){
  if(b->leases&&pm132_table_resize_locked(&b->metadata,b->leases,old*width,n*width)){
   b->capacity=n;return true;
  }
  struct pm132_lease *v=pm132_table_allocate_locked(&b->metadata,n*width);
  if(v){
   for(size_t i=0;i<2*old;i++)v[i]=b->leases[i];
   if(b->leases&&!pm132_table_release_locked(&b->metadata,b->leases,old*width)){
    (void)pm132_table_release_locked(&b->metadata,v,n*width);return false;
   }
   b->leases=v;b->capacity=n;return true;
  }
  if(n==old+1)return false;
  n=old+(n-old)/2;
 }
}
static bool nb132_reserve_sized_locked(struct nb132_bank *b,size_t slot,uint32_t pages,uint32_t tables,struct nb132_pair *out){
 if(!nb132_audit_locked(b)||!nb_output(b,out,sizeof *out,_Alignof(struct nb132_pair))||!nb_pages(pages)||!tables||
    slot>b->capacity||(slot<b->capacity&&b->leases[2*slot].generation))return false;
 struct nb132_pair v={0};
 if(!pm132_acquire_locked(b->backing,b->owner,pages,&v.image))return false;
 if(!pm132_acquire_locked(b->backing,b->owner,tables,&v.tables)){
  (void)pm132_release_locked(b->backing,b->owner,v.image);return false;
 }
 if(slot==b->capacity&&!nb_grow(b)){
  (void)pm132_release_locked(b->backing,b->owner,v.tables);
  (void)pm132_release_locked(b->backing,b->owner,v.image);return false;
 }
 b->leases[2*slot]=v.image;b->leases[2*slot+1]=v.tables;*out=v;return true;
}
static bool nb132_reserve_locked(struct nb132_bank *b,size_t slot,uint32_t pages,struct nb132_pair *out){
 return nb132_reserve_sized_locked(b,slot,pages,PG_TABLE_PAGES,out);
}
static bool nb132_get_locked(const struct nb132_bank *b,size_t slot,struct nb132_pair *out){
 if(!nb132_audit_locked(b)||!nb_output(b,out,sizeof *out,_Alignof(struct nb132_pair))||slot>=b->capacity||!b->leases[2*slot].generation)return false;
 *out=(struct nb132_pair){b->leases[2*slot],b->leases[2*slot+1]};return true;
}
static void * nb132_image_alias_locked(const struct nb132_bank *b,size_t slot,struct nb132_pair v){
 struct nb132_pair live;
 if(!nb132_get_locked(b,slot,&live)||!nb_same(live.image,v.image)||!nb_same(live.tables,v.tables))return 0;
 return table_pointer(b->backing,live.image);
}
static bool nb132_retire_locked(struct nb132_bank *b,size_t slot,struct nb132_pair v){
 if(!nb132_audit_locked(b)||slot>=b->capacity||!v.image.generation||
    !nb_same(v.image,b->leases[2*slot])||!nb_same(v.tables,b->leases[2*slot+1]))return false;
 const struct pm132_lease release[]={v.tables,v.image};
 if(!pm132_release_many_locked(b->backing,b->owner,release,2))return false;
 b->leases[2*slot]=(struct pm132_lease){0};b->leases[2*slot+1]=(struct pm132_lease){0};
 size_t n=b->capacity;while(n&&!b->leases[2*(n-1)].generation)--n;
 const size_t width=2*sizeof(*b->leases);
 if(!n){if(!pm132_table_release_locked(&b->metadata,b->leases,b->capacity*width))return false;b->leases=0;b->capacity=0;}
 else if(n<=b->capacity/2&&pm132_table_resize_locked(&b->metadata,b->leases,b->capacity*width,n*width))b->capacity=n;
 return nb132_audit_locked(b);
}
#endif

/* Public transactions acquire the gate exactly once. Nested helpers are
 * private, so compound operations cannot self-deadlock or expose partial
 * ledger/store updates. */
bool pm132_init(struct pm132 *p,const struct pm132_region *r,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_init_locked(p,r,n);
 pm132_leave(flags);return result;
}
bool pm132_init_lazy(struct pm132 *p,const struct pm132_region *r){
 uintptr_t flags=pm132_enter();
 bool result=pm132_init_lazy_locked(p,r);
 pm132_leave(flags);return result;
}
bool pm132_init_lazy_many(struct pm132 *p,const struct pm132_region *r,size_t n,uint64_t *marks){
 uintptr_t flags=pm132_enter();
 bool result=pm132_init_lazy_many_locked(p,r,n,marks);
 pm132_leave(flags);return result;
}
bool pm132_live(const struct pm132 *p,struct pm132_lease l){
 uintptr_t flags=pm132_enter();
 bool result=pm132_live_locked(p,l);
 pm132_leave(flags);return result;
}
bool pm132_stats(const struct pm132 *p,struct pm132_stats *out){
 uintptr_t flags=pm132_enter();
 bool result=pm132_stats_locked(p,out);
 pm132_leave(flags);return result;
}
bool pm132_owner_matches(const struct pm132 *p,uint32_t owner,const struct pm132_lease *leases,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_owner_matches_locked(p,owner,leases,n);
 pm132_leave(flags);return result;
}
bool pm132_acquire(struct pm132 *p,uint32_t owner,uint32_t pages,struct pm132_lease *out){
 uintptr_t flags=pm132_enter();
 bool result=pm132_acquire_locked(p,owner,pages,out);
 pm132_leave(flags);return result;
}
bool pm132_acquire_region(struct pm132 *p,size_t index,uint32_t owner,uint32_t pages,struct pm132_lease *out){
 uintptr_t flags=pm132_enter();
 bool result=pm132_acquire_region_locked(p,index,owner,pages,out);
 pm132_leave(flags);return result;
}
bool pm132_release(struct pm132 *p,uint32_t owner,struct pm132_lease l){
 uintptr_t flags=pm132_enter();
 bool result=pm132_release_locked(p,owner,l);
 pm132_leave(flags);return result;
}
bool pm132_release_many(struct pm132 *p,uint32_t owner,const struct pm132_lease *v,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_release_many_locked(p,owner,v,n);
 pm132_leave(flags);return result;
}
bool pm132_resize(struct pm132 *p,uint32_t owner,struct pm132_lease *l,uint32_t pages){
 uintptr_t flags=pm132_enter();
 bool result=pm132_resize_locked(p,owner,l,pages);
 pm132_leave(flags);return result;
}
bool pm132_table_start(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){
 uintptr_t flags=pm132_enter();
 bool result=pm132_table_start_locked(t,p,owner);
 pm132_leave(flags);return result;
}
bool pm132_table_start_shared(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){
 uintptr_t flags=pm132_enter();
 bool result=pm132_table_start_shared_locked(t,p,owner);
 pm132_leave(flags);return result;
}
void * pm132_table_allocate(struct pm132_table_store *t,size_t n){
 uintptr_t flags=pm132_enter();
 void * result=pm132_table_allocate_locked(t,n);
 pm132_leave(flags);return result;
}
bool pm132_table_release(struct pm132_table_store *t,void *p,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_table_release_locked(t,p,n);
 pm132_leave(flags);return result;
}
bool pm132_table_resize(struct pm132_table_store *t,void *p,size_t old,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_table_resize_locked(t,p,old,n);
 pm132_leave(flags);return result;
}
bool pm132_table_matches(const struct pm132_table_store *t,const void *p,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_table_matches_locked(t,p,n);
 pm132_leave(flags);return result;
}
bool pm132_owner_matches_table(const struct pm132 *p,uint32_t owner,const struct pm132_table_store *store,const struct pm132_lease *leases,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_owner_matches_table_locked(p,owner,store,leases,n);
 pm132_leave(flags);return result;
}
bool pm132_tables_match(const struct pm132 *p,const struct pm132_table_binding *b,size_t n){
 uintptr_t flags=pm132_enter();
 bool result=pm132_tables_match_locked(p,b,n);
 pm132_leave(flags);return result;
}
#ifdef STYLEOS_DYNAMIC_BACKING_CANDIDATE_132
bool nb132_audit(const struct nb132_bank *b){
 uintptr_t flags=pm132_enter();
 bool result=nb132_audit_locked(b);
 pm132_leave(flags);return result;
}
bool nb132_external(const struct nb132_bank *b,const void *p,size_t n,size_t alignment){
 uintptr_t flags=pm132_enter();
 bool result=nb132_external_locked(b,p,n,alignment);
 pm132_leave(flags);return result;
}
bool nb132_image_source(const struct nb132_bank *b,const void *p,size_t n){
 uintptr_t flags=pm132_enter();
 bool ok=n&&nb132_external_locked(b,p,n,1);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(!ok&&n&&p&&nb132_audit_locked(b)&&b->image_source){
  const struct pm132_table_store *s=b->image_source;
  if(output_ok(b->backing,s,sizeof *s,_Alignof(struct pm132_table_store))&&
     output_ok(b->metadata.pool,s,sizeof *s,_Alignof(struct pm132_table_store))&&
     s->pool==b->backing&&s->shared&&s->owner&&s->owner!=b->owner&&s->owner!=b->metadata.owner&&table_audit(s)){
   unsigned live=0;bool contains=false;
   for(unsigned i=0;i<2;i++)if(s->leases[i].generation){
    ++live;uintptr_t start=(uintptr_t)table_pointer(s->pool,s->leases[i]),at=(uintptr_t)p;
    if(at>=start&&at-start<s->bytes[i]&&n<=s->bytes[i]-(at-start))contains=true;
   }
   ok=live==1&&contains;
  }
 }
#endif
 pm132_leave(flags);return ok;
}
bool nb132_init(struct nb132_bank *b,struct pm132 *p,struct pm132 *meta,uint32_t owner,uint32_t metadata_owner){
 uintptr_t flags=pm132_enter();
 bool result=nb132_init_locked(b,p,meta,owner,metadata_owner);
 pm132_leave(flags);return result;
}
bool nb132_init_shared(struct nb132_bank *b,struct pm132 *p,uint32_t owner,uint32_t metadata_owner){
 uintptr_t flags=pm132_enter();
 bool result=nb132_init_shared_locked(b,p,owner,metadata_owner);
 pm132_leave(flags);return result;
}
bool nb132_exclude(struct nb132_bank *b,struct boot_range x){
 uintptr_t flags=pm132_enter();
 bool result=nb132_exclude_locked(b,x);
 pm132_leave(flags);return result;
}
bool nb132_reserve_sized(struct nb132_bank *b,size_t slot,uint32_t pages,uint32_t tables,struct nb132_pair *out){
 uintptr_t flags=pm132_enter();
 bool result=nb132_reserve_sized_locked(b,slot,pages,tables,out);
 pm132_leave(flags);return result;
}
bool nb132_reserve(struct nb132_bank *b,size_t slot,uint32_t pages,struct nb132_pair *out){
 uintptr_t flags=pm132_enter();
 bool result=nb132_reserve_locked(b,slot,pages,out);
 pm132_leave(flags);return result;
}
bool nb132_get(const struct nb132_bank *b,size_t slot,struct nb132_pair *out){
 uintptr_t flags=pm132_enter();
 bool result=nb132_get_locked(b,slot,out);
 pm132_leave(flags);return result;
}
void * nb132_image_alias(const struct nb132_bank *b,size_t slot,struct nb132_pair v){
 uintptr_t flags=pm132_enter();
 void * result=nb132_image_alias_locked(b,slot,v);
 pm132_leave(flags);return result;
}
bool nb132_retire(struct nb132_bank *b,size_t slot,struct nb132_pair v){
 uintptr_t flags=pm132_enter();
 bool result=nb132_retire_locked(b,slot,v);
 pm132_leave(flags);return result;
}
#endif
