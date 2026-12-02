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
static bool output_ok(const struct pm132 *p,void *out,size_t bytes,size_t alignment){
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
