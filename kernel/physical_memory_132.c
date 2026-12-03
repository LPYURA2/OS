#include <styleos/physical_memory_132.h>
#define P BOOT_MEMORY_PAGE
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
bool pm132_init(struct pm132 *p,const struct pm132_region *r,size_t n){
 struct boot_range control,descs;
 if(!p||!r||!n||n>SIZE_MAX/sizeof(*r)||(uintptr_t)p%_Alignof(struct pm132)||(uintptr_t)r%_Alignof(struct pm132_region)||p->ready||
    !span((uintptr_t)p,sizeof *p,&control)||!span((uintptr_t)r,n*sizeof(*r),&descs)||overlap(control,descs))return false;
 uint64_t total=0;
 for(size_t i=0;i<n;i++){
  struct boot_range a,b,c;
  if(!region(r+i,&a,&b,&c)||overlap(control,b)||overlap(control,c)||overlap(descs,b)||overlap(descs,c)||r[i].pages>UINT64_MAX-total)return false;
  for(size_t j=0;j<i;j++){
   struct boot_range x,y,z;if(!region(r+j,&x,&y,&z)||overlap(a,x)||overlap(b,y)||overlap(b,z)||overlap(c,y)||overlap(c,z))return false;
  }
  total+=r[i].pages;
 }
 /* All validation precedes the first mutation. Free data pages are scrubbed
  * on admission of an allocation, not by walking all installed RAM at boot. */
 for(size_t i=0;i<n;i++)wipe(r[i].ledger,(size_t)r[i].pages*sizeof(*r[i].ledger));
 *p=(struct pm132){r,n,1,total,0,true};return true;
}
static bool ready(const struct pm132 *p){return p&&!((uintptr_t)p%_Alignof(struct pm132))&&p->ready&&p->regions&&p->count&&p->count<=SIZE_MAX/sizeof(*p->regions)&&p->next&&p->used<=p->total;}
static bool output_ok(const struct pm132 *p,const void *out,size_t bytes,size_t alignment){
 struct boot_range o,a,b;
 if((uintptr_t)out%alignment||!span((uintptr_t)out,bytes,&o)||!span((uintptr_t)p,sizeof *p,&a)||!span((uintptr_t)p->regions,p->count*sizeof(*p->regions),&b)||overlap(o,a)||overlap(o,b))return false;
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
  if(l.pages>v->pages-j)return false;
  for(uint32_t k=0;k<l.pages;k++){
   const struct pm132_page *m=v->ledger+j+k;
   if(m->owner!=l.owner||m->generation!=l.generation||m->pages!=(k?0:l.pages))return false;
  }
  *r=v;*at=j;return true;
 }
 return false;
}
bool pm132_live(const struct pm132 *p,struct pm132_lease l){const struct pm132_region *r;uint64_t at;return locate(p,l,&r,&at);}
/* Full inventory audit also rejects partial, malformed or orphan leases.
 * Cost is proportional to admitted pages, not an arbitrary slot count. */
static bool inventory(const struct pm132 *p,struct pm132_stats *out){
 if(!ready(p))return false;
 struct pm132_stats s={0};
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *r=p->regions+i;uint64_t run=0;
  if(r->pages>UINT64_MAX-s.total)return false;
  s.total+=r->pages;
  for(uint64_t j=0;j<r->pages;){
   const struct pm132_page *m=r->ledger+j;
   if(!m->generation){if(m->owner||m->pages)return false;++run;++s.free;++j;if(run>s.largest_run)s.largest_run=run;continue;}
   run=0;if(!m->owner||!m->pages||m->pages>r->pages-j||m->generation>=p->next)return false;
   for(uint32_t k=1;k<m->pages;k++){const struct pm132_page *c=m+k;if(c->generation!=m->generation||c->owner!=m->owner||c->pages)return false;}
   s.used+=m->pages;j+=m->pages;
  }
 }
 if(s.total!=p->total||s.used!=p->used||s.free!=s.total-s.used)return false;
 *out=s;return true;
}
bool pm132_stats(const struct pm132 *p,struct pm132_stats *out){return ready(p)&&output_ok(p,out,sizeof *out,_Alignof(struct pm132_stats))&&inventory(p,out);}
bool pm132_owner_matches(const struct pm132 *p,uint32_t owner,const struct pm132_lease *leases,size_t n){
 struct pm132_stats s;
 if(!owner||!ready(p)||n>SIZE_MAX/sizeof(*leases)||(!leases!=!n)||
    (n&&!output_ok(p,leases,n*sizeof(*leases),_Alignof(struct pm132_lease)))||!inventory(p,&s))return false;
 uint64_t expected=0,actual=0;
 for(size_t i=0;i<n;i++){
  struct pm132_lease l=leases[i];
  if(!l.generation){if(l.pa||l.owner||l.pages)return false;continue;}
  if(l.owner!=owner||!pm132_live(p,l)||l.pages>s.used-expected)return false;
  for(size_t j=0;j<i;j++)if(leases[j].generation==l.generation||leases[j].pa==l.pa)return false;
  expected+=l.pages;
 }
 for(size_t i=0;i<p->count;i++)for(uint64_t j=0;j<p->regions[i].pages;j++)
  if(p->regions[i].ledger[j].owner==owner)++actual;
 return expected==actual;
}
bool pm132_acquire(struct pm132 *p,uint32_t owner,uint32_t pages,struct pm132_lease *out){
 if(!ready(p)||!owner||!pages||p->next==UINT64_MAX||pages>p->total-p->used||!output_ok(p,out,sizeof *out,_Alignof(struct pm132_lease)))return false;
 struct pm132_stats s;if(!inventory(p,&s)||pages>s.largest_run)return false;
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *r=p->regions+i;uint64_t run=0;
  for(uint64_t j=0;j<r->pages;j++){
   if(r->ledger[j].generation){run=0;continue;}
   if(++run!=pages)continue;
   uint64_t at=j+1-pages;struct pm132_lease l={r->pa+at*P,p->next,owner,pages};
   wipe((unsigned char*)r->mapping+(size_t)(at*P),(size_t)pages*P);
   for(uint32_t k=0;k<pages;k++)r->ledger[at+k]=(struct pm132_page){l.generation,owner,k?0:pages};
   ++p->next;p->used+=pages;*out=l;return true;
  }
 }
 return false;
}
bool pm132_release(struct pm132 *p,uint32_t owner,struct pm132_lease l){
 const struct pm132_region *r;uint64_t at;struct pm132_stats s;
 if(owner!=l.owner||!locate(p,l,&r,&at)||!inventory(p,&s))return false;
 wipe((unsigned char*)r->mapping+(size_t)(at*P),(size_t)l.pages*P);
 for(uint32_t k=0;k<l.pages;k++)r->ledger[at+k]=(struct pm132_page){0};
 p->used-=l.pages;return true;
}

bool pm132_resize(struct pm132 *p,uint32_t owner,struct pm132_lease *l,uint32_t pages){
 if(!ready(p)||!pages||!output_ok(p,l,sizeof *l,_Alignof(struct pm132_lease)))return false;
 const struct pm132_region *r;uint64_t at;struct pm132_stats s;
 if(owner!=l->owner||!locate(p,*l,&r,&at)||!inventory(p,&s))return false;
 uint32_t old=l->pages;
 if(pages==old)return true;
 if(p->next==UINT64_MAX||pages>r->pages-at)return false;
 if(pages>old){
  for(uint32_t k=old;k<pages;k++)if(r->ledger[at+k].generation)return false;
  wipe((unsigned char*)r->mapping+(size_t)((at+old)*P),(size_t)(pages-old)*P);
 }else{
  wipe((unsigned char*)r->mapping+(size_t)((at+pages)*P),(size_t)(old-pages)*P);
  for(uint32_t k=pages;k<old;k++)r->ledger[at+k]=(struct pm132_page){0};
 }
 for(uint32_t k=0;k<pages;k++)r->ledger[at+k]=(struct pm132_page){p->next,owner,k?0:pages};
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
 struct pm132_stats s;
 if(!t||!t->owner||!ready(t->pool)||
    !output_ok(t->pool,(void*)t,sizeof *t,_Alignof(struct pm132_table_store))||
    !inventory(t->pool,&s))return false;
 uint64_t used=0;
 for(unsigned i=0;i<2;i++){
  struct pm132_lease l=t->leases[i];
  if(!l.generation){if(l.pa||l.owner||l.pages||t->bytes[i])return false;continue;}
  if(l.owner!=t->owner||l.pages!=table_pages(t->bytes[i])||!table_pointer(t->pool,l))return false;
  if(i&&t->leases[0].generation==l.generation)return false;
  used+=l.pages;
 }
 if(!t->shared)return used==s.used;
 uint64_t owned=0;
 for(size_t i=0;i<t->pool->count;i++){
  const struct pm132_region *r=&t->pool->regions[i];
  for(uint64_t j=0;j<r->pages;j++)if(r->ledger[j].owner==t->owner)++owned;
 }
 return used==owned;
}
static bool table_start(struct pm132_table_store *t,struct pm132 *p,uint32_t owner,bool shared){
 struct pm132_stats s;
 if(!owner||!ready(p)||!output_ok(p,t,sizeof *t,_Alignof(struct pm132_table_store))||
    t->pool||t->owner||t->shared||!inventory(p,&s)||(!shared&&s.used))return false;
 for(unsigned i=0;i<2;i++)if(t->leases[i].generation||t->leases[i].pa||t->leases[i].owner||t->leases[i].pages||t->bytes[i])return false;
 if(shared)for(size_t i=0;i<p->count;i++)for(uint64_t j=0;j<p->regions[i].pages;j++)
  if(p->regions[i].ledger[j].owner==owner)return false;
 t->pool=p;t->owner=owner;t->shared=shared;return true;
}
bool pm132_table_start(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){return table_start(t,p,owner,false);}
bool pm132_table_start_shared(struct pm132_table_store *t,struct pm132 *p,uint32_t owner){return table_start(t,p,owner,true);}
void *pm132_table_allocate(struct pm132_table_store *t,size_t n){
 uint32_t pages=table_pages(n);if(!pages||!table_audit(t))return 0;
 for(unsigned i=0;i<2;i++)if(!t->leases[i].generation){
  if(!pm132_acquire(t->pool,t->owner,pages,&t->leases[i]))return 0;
  t->bytes[i]=n;return table_pointer(t->pool,t->leases[i]);
 }
 return 0;
}
bool pm132_table_release(struct pm132_table_store *t,void *p,size_t n){
 if(!p||!n||!table_audit(t))return false;
 for(unsigned i=0;i<2;i++)if(t->bytes[i]==n&&table_pointer(t->pool,t->leases[i])==p){
  if(!pm132_release(t->pool,t->owner,t->leases[i]))return false;
  t->leases[i]=(struct pm132_lease){0};t->bytes[i]=0;return true;
 }
 return false;
}
bool pm132_table_resize(struct pm132_table_store *t,void *p,size_t old,size_t n){
 uint32_t pages=table_pages(n);if(!p||!old||!pages||!table_audit(t))return false;
 for(unsigned i=0;i<2;i++)if(t->bytes[i]==old&&table_pointer(t->pool,t->leases[i])==p){
  if(!pm132_resize(t->pool,t->owner,&t->leases[i],pages))return false;
  /* Scrub the retained partial page too, not just whole page changes. */
  size_t lo=n<old?n:old,hi=n<old?(size_t)pages*P:n;
  wipe((unsigned char*)p+lo,hi-lo);t->bytes[i]=n;return true;
 }
 return false;
}
bool pm132_table_matches(const struct pm132_table_store *t,const void *p,size_t n){
 if(!table_audit(t)||(!p!=!n))return false;
 unsigned live=0,matches=0;
 for(unsigned i=0;i<2;i++)if(t->leases[i].generation){
  ++live;if(table_pointer(t->pool,t->leases[i])==p&&t->bytes[i]==n)++matches;
 }
 return p?live==1&&matches==1:live==0;
}

/* Exact shared owner and sole-live-receipt proof. One validated ledger pass;
 * no extra per-table quota or stack allocation sized by process count. */
bool pm132_tables_match(const struct pm132 *p,const struct pm132_table_binding *b,size_t n){
 struct pm132_stats stats;
 if(!ready(p)||!b||!n||n>SIZE_MAX/sizeof(*b)||!output_ok(p,b,n*sizeof(*b),_Alignof(struct pm132_table_binding))||!inventory(p,&stats))return false;
 for(size_t i=0;i<n;i++){
  const struct pm132_table_store *t=b[i].store;
  if(!t||!output_ok(p,t,sizeof *t,_Alignof(struct pm132_table_store))||t->pool!=p||!t->shared||!t->owner||(!b[i].data!=!b[i].bytes))return false;
  for(size_t j=0;j<i;j++)if(b[j].store->owner==t->owner)return false;
  unsigned live=0;uint64_t pages=0;
  for(unsigned j=0;j<2;j++){
   struct pm132_lease l=t->leases[j];
   if(!l.generation){if(l.pa||l.owner||l.pages||t->bytes[j])return false;continue;}
   if(++live!=1||l.owner!=t->owner||l.pages!=table_pages(t->bytes[j])||t->bytes[j]!=b[i].bytes||table_pointer(p,l)!=b[i].data)return false;
   pages=l.pages;
  }
  if(live!=(b[i].data?1u:0u))return false;
  uint64_t owned=0;
  for(size_t r=0;r<p->count;r++)for(uint64_t j=0;j<p->regions[r].pages;j++)if(p->regions[r].ledger[j].owner==t->owner)++owned;
  if(owned!=pages)return false;
 }
 return true;
}
