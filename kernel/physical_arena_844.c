#include <styleos/uefi_memory_map.h>
#include <styleos/physical_arena_844.h>
#include <styleos/physical_memory_132.h>
#define P BOOT_MEMORY_PAGE
#define LOW (UINT64_C(1)<<47)
static bool overlap(struct boot_range a,struct boot_range b){return a.start<b.end&&b.start<a.end;}
static bool inside(struct boot_range a,struct boot_range b){return a.start<a.end&&b.start<=a.start&&a.end<=b.end;}
static bool valid(struct boot_range r){return r.start<r.end;}
static bool object(const void *v,size_t n,struct boot_range *r){
 uint64_t x=(uintptr_t)v;if(!x||n>UINT64_MAX-x)return false;
 *r=(struct boot_range){x,x+n};return true;
}
static bool base_ok(uint64_t x){return x>=P&&!(x&(P-1))&&x<=LOW-S844_BYTES;}
static bool separated(const struct s844_arena *a,uint64_t base){
 struct boot_range r;return object(a,sizeof *a,&r)&&!overlap(r,(struct boot_range){base,base+S844_BYTES});
}
#ifdef STYLEOS_KERNEL_CAPACITY_32
/* Fixed, bounded multiword bitmap; never shift by the allocation size
 * or by a page index >= word width. Range checks precede all calls. */
typedef struct { uint32_t word[(S844_PAGES+31u)/32u]; } arena_mask;
static bool occupied(const arena_mask *m,unsigned page){return (m->word[page/32u]>>(page%32u))&1u;}
static bool free_span(const arena_mask *m,unsigned first,unsigned pages){
 for(unsigned j=0;j<pages;j++)if(occupied(m,first+j))return false;
 return true;
}
static void mark_span(arena_mask *m,unsigned first,unsigned pages){
 for(unsigned j=0;j<pages;j++){unsigned i=first+j;m->word[i/32u]|=UINT32_C(1)<<(i%32u);}
}
#endif
#ifdef STYLEOS_KERNEL_CAPACITY_32
static bool shape(const struct s844_arena *a,arena_mask *mask){
#else
static bool shape(const struct s844_arena *a,uint32_t *mask){
#endif
 if(!a||((uintptr_t)a%_Alignof(struct s844_arena))||!a->ready||!base_ok(a->base)||!a->next||!separated(a,a->base))return false;
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used={0};
#else
 uint32_t used=0;
#endif
 for(unsigned i=0;i<S844_PAGES;i++){
  const struct s844_lease *s=&a->slots[i];
  if(!s->generation){if(s->pa||s->owner||s->pages)return false;continue;}
  if(s->pa!=a->base+i*P||!s->owner||!s->pages||s->pages>S844_PAGES-i||s->generation>=a->next)return false;
  for(unsigned j=0;j<i;j++)if(a->slots[j].generation==s->generation)return false;
#ifdef STYLEOS_KERNEL_CAPACITY_32
  if(!free_span(&used,i,s->pages))return false;
  mark_span(&used,i,s->pages);
#else
  uint32_t m=((UINT32_C(1)<<s->pages)-1)<<i;
  if(used&m)return false;
  used|=m;
#endif
 }
 *mask=used;return true;
}
static void zero(uint64_t pa,unsigned pages){
 volatile unsigned char *v=(volatile unsigned char *)(uintptr_t)pa;
 for(size_t i=0;i<(size_t)pages*P;i++)v[i]=0;
}
bool s844_init(struct s844_arena *a,uint64_t base){
 if(!a||((uintptr_t)a%_Alignof(struct s844_arena))||a->ready||!base_ok(base)||!separated(a,base))return false;
 /* Do not materialize a whole arena-sized aggregate on a kernel stack. */
 for(unsigned i=0;i<S844_PAGES;++i)a->slots[i]=(struct s844_lease){0};
#ifdef STYLEOS_OWNED_SHELL_865
 for(unsigned i=0;i<2;i++){a->session_storage[i]=(struct s844_lease){0};a->session_bytes[i]=0;}
#endif
 a->base=base;a->next=1;a->ready=true;return true;
}
bool s844_count(const struct s844_arena *a,unsigned *out){
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used;
#else
 uint32_t used;
#endif
 struct boot_range r,m;
 if(!shape(a,&used)||!object(out,sizeof *out,&r)||((uintptr_t)out%_Alignof(unsigned))||!object(a,sizeof *a,&m)||
 overlap(r,m)||overlap(r,(struct boot_range){a->base,a->base+S844_BYTES}))return false;
#ifdef STYLEOS_KERNEL_CAPACITY_32
 unsigned n=0;for(unsigned i=0;i<S844_PAGES;i++)n+=occupied(&used,i);*out=n;return true;
#else
 unsigned n=0;for(unsigned i=0;i<S844_PAGES;i++)n+=(used>>i)&1u;*out=n;return true;
#endif
}
bool s844_stats(const struct s844_arena *a,struct s844_stats *out){
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used;
#else
 uint32_t used;
#endif
 struct boot_range r,m;
 if(!shape(a,&used)||!object(out,sizeof *out,&r)||((uintptr_t)out%_Alignof(struct s844_stats))||
 !object(a,sizeof *a,&m)||overlap(r,m)||overlap(r,(struct boot_range){a->base,a->base+S844_BYTES}))return false;
 struct s844_stats s={.total=S844_PAGES};
 unsigned run=0;
 for(unsigned i=0;i<S844_PAGES;++i){
#ifdef STYLEOS_KERNEL_CAPACITY_32
  bool taken=occupied(&used,i);
#else
  bool taken=((used>>i)&1u)!=0;
#endif
  if(taken){++s.used;run=0;}
  else{++s.free;if(++run>s.largest_run)s.largest_run=run;}
 }
 *out=s;return true;
}
static bool acquire(struct s844_arena *a,uint32_t owner,uint32_t pages,struct s844_lease *out){
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used;
#else
 uint32_t used;
#endif
 struct boot_range r,m;
 if(!shape(a,&used)||!owner||!pages||pages>S844_PAGES||a->next==UINT64_MAX||
 !object(out,sizeof *out,&r)||!object(a,sizeof *a,&m)||((uintptr_t)out%_Alignof(struct s844_lease))||
 overlap(r,m)||overlap(r,(struct boot_range){a->base,a->base+S844_BYTES}))return false;
 /* Linear first-fit: do not re-scan an entire candidate run at every
  * starting page. The chosen span and refusal semantics are unchanged. */
 unsigned run=0;
 for(unsigned i=0;i<S844_PAGES;++i){
#ifdef STYLEOS_KERNEL_CAPACITY_32
  bool taken=occupied(&used,i);
#else
  bool taken=((used>>i)&1u)!=0;
#endif
  if(taken){run=0;continue;}
  if(++run!=pages)continue;
  unsigned first=i+1-pages;
  struct s844_lease s={a->base+first*P,a->next,owner,pages};
  zero(s.pa,pages);a->slots[first]=s;a->next++;*out=s;return true;
 }
 return false;
}
#define S844_SESSION_OWNER UINT32_C(0x13270001)
bool s844_acquire(struct s844_arena *a,uint32_t owner,uint32_t pages,struct s844_lease *out){
#ifdef STYLEOS_OWNED_SHELL_865
 if(owner==S844_SESSION_OWNER)return false;
#endif
 return acquire(a,owner,pages,out);
}
bool s844_lease_live(const struct s844_arena *a,struct s844_lease v){
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used;
#else
 uint32_t used;
#endif
 if(!shape(a,&used)||!v.owner||!v.generation||v.pa<a->base||
    v.pa>=a->base+S844_BYTES||(v.pa&(P-1)))return false;
 const struct s844_lease *s=&a->slots[(v.pa-a->base)/P];
 return s->pa==v.pa&&s->generation==v.generation&&s->owner==v.owner&&s->pages==v.pages;
}
static bool release(struct s844_arena *a,uint32_t owner,struct s844_lease v){
#ifdef STYLEOS_KERNEL_CAPACITY_32
 arena_mask used;
#else
 uint32_t used;
#endif
 if(!shape(a,&used)||!owner||owner!=v.owner||!v.generation||
 v.pa<a->base||v.pa>=a->base+S844_BYTES||(v.pa&(P-1)))return false;
 const unsigned i=(unsigned)((v.pa-a->base)/P);
 const struct s844_lease *s=&a->slots[i];
 if(s->pa!=v.pa||s->generation!=v.generation||s->owner!=owner||s->pages!=v.pages)return false;
 zero(v.pa,v.pages);a->slots[i]=(struct s844_lease){0};return true;
}
bool s844_release(struct s844_arena *a,uint32_t owner,struct s844_lease v){
#ifdef STYLEOS_OWNED_SHELL_865
 if(owner==S844_SESSION_OWNER)return false;
#endif
 return release(a,owner,v);
}
#ifdef STYLEOS_OWNED_SHELL_865
static bool same_lease(struct s844_lease a,struct s844_lease b){
 return a.pa==b.pa&&a.generation==b.generation&&a.owner==b.owner&&a.pages==b.pages;
}
static unsigned rounded(size_t bytes){
 if(!bytes||bytes>S844_BYTES)return 0;
 return (unsigned)((bytes-1)/P+1);
}
static bool session_pages(const struct s844_arena *a,unsigned *out){
 unsigned total=0;
 if(!s844_count(a,&total))return false;
 unsigned pages=0,records=0;
 for(unsigned i=0;i<2;i++){
  struct s844_lease l=a->session_storage[i];
  if(!l.generation){if(l.pa||l.owner||l.pages||a->session_bytes[i])return false;continue;}
  if(l.owner!=S844_SESSION_OWNER||!s844_lease_live(a,l)||rounded(a->session_bytes[i])!=l.pages||
     (i&&a->session_storage[0].generation==l.generation))return false;
  pages+=l.pages;++records;
 }
 unsigned found=0;
 for(unsigned i=0;i<S844_PAGES;i++)if(a->slots[i].owner==S844_SESSION_OWNER){
  if(!same_lease(a->slots[i],a->session_storage[0])&&!same_lease(a->slots[i],a->session_storage[1]))return false;
  ++found;
 }
 if(found!=records||pages>total)return false;
 *out=pages;return true;
}
void *s844_session_allocate(struct s844_arena *a,size_t bytes){
 unsigned used,pages=rounded(bytes);
 if(!pages||!session_pages(a,&used))return 0;
 unsigned i=0;while(i<2&&a->session_storage[i].generation)++i;
 if(i==2)return 0;
 struct s844_lease l;
 if(!acquire(a,S844_SESSION_OWNER,pages,&l))return 0;
 a->session_storage[i]=l;a->session_bytes[i]=bytes;return (void *)(uintptr_t)l.pa;
}
bool s844_session_release(struct s844_arena *a,void *p,size_t bytes){
 unsigned used,pages=rounded(bytes);
 if(!p||!pages||!session_pages(a,&used))return false;
 for(unsigned i=0;i<2;i++){
  struct s844_lease l=a->session_storage[i];
  if(l.pa!=(uintptr_t)p||l.pages!=pages||a->session_bytes[i]!=bytes)continue;
  if(!release(a,S844_SESSION_OWNER,l))return false;
  a->session_storage[i]=(struct s844_lease){0};a->session_bytes[i]=0;return true;
 }
 return false;
}
bool s844_session_resize(struct s844_arena *a,void *p,size_t old_bytes,size_t new_bytes){
 unsigned used,old_pages=rounded(old_bytes),new_pages=rounded(new_bytes);
 if(!p||!old_pages||!new_pages||!session_pages(a,&used))return false;
 for(unsigned i=0;i<2;i++){
  struct s844_lease l=a->session_storage[i];
  if(l.pa!=(uintptr_t)p||l.pages!=old_pages||a->session_bytes[i]!=old_bytes)continue;
  unsigned first=(unsigned)((l.pa-a->base)/P);
  if(new_pages>S844_PAGES-first)return false;
  /* Existing shape proves disjoint leases. Any extent entering the tail
   * must start in that tail; never consume it, even for an in-place grow. */
  for(unsigned j=old_pages;j<new_pages;j++)if(a->slots[first+j].generation)return false;
  if(old_bytes==new_bytes)return true;
  size_t from=old_bytes<new_bytes?old_bytes:new_bytes;
  size_t to=(size_t)(old_pages>new_pages?old_pages:new_pages)*P;
  volatile unsigned char *v=p;
  for(size_t j=from;j<to;j++)v[j]=0;
  l.pages=new_pages;a->slots[first]=l;a->session_storage[i]=l;a->session_bytes[i]=new_bytes;
  return true;
 }
 return false;
}
bool s844_session_matches(const struct s844_arena *a,const void *p,size_t bytes){
 unsigned used;
 if(!session_pages(a,&used))return false;
 if(!p)return !bytes&&!used;
 unsigned pages=rounded(bytes);
 if(!pages||used!=pages)return false;
 unsigned matches=0;
 for(unsigned i=0;i<2;i++)if(a->session_storage[i].pa==(uintptr_t)p&&a->session_storage[i].pages==pages&&a->session_bytes[i]==bytes)++matches;
 return matches==1;
}
bool s844_native_count(const struct s844_arena *a,unsigned *out){
 unsigned session,total;struct boot_range r,m;
 if(!session_pages(a,&session)||!s844_count(a,&total)||!object(out,sizeof *out,&r)||
    (uintptr_t)out%_Alignof(unsigned)||!object(a,sizeof *a,&m)||overlap(r,m)||
    overlap(r,(struct boot_range){a->base,a->base+S844_BYTES}))return false;
 *out=total-session;return true;
}
#endif
static uint64_t le(const unsigned char *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8u*i);return v;
}
static bool descriptor(const unsigned char *p,struct boot_range *r){
 uint64_t x=le(p+8,8),n=le(p+24,8);
 if((x&(P-1))||!n||n>(UINT64_MAX-x)/P)return false;
 *r=(struct boot_range){x,x+n*P};return true;
}
/* The input is the trusted, post-EBS source buffer already admitted by
 * S842, not an arbitrary pointer supplied by a process. Numeric evidence
 * does not substitute for the boot adapter's actual AllocatePages receipt. */
static bool reserved_proof(const struct boot_memory_evidence *e,const struct boot_info *b,
 struct boot_range a,struct boot_range *desc,uint64_t *attr,bool sipi){
 if(!e||!b||!desc||!attr||!e->map||!valid(a)||
    (sipi?(a.start<P||a.end>0xa0000u||a.end-a.start!=3*P):a.start<0x100000u)||a.start%P||a.end%P||
 b->magic!=STYLEOS_BOOT_MAGIC||b->version!=1||b->size!=sizeof *b||
 b->arch!=STYLEOS_ARCH_X86_64||b->platform!=STYLEOS_PLATFORM_UEFI||
 b->flags!=STYLEOS_BOOT_EXITED_SERVICES||b->descriptor_version!=1||
 b->descriptor_size<40||b->descriptor_size>4096||(b->descriptor_size&7)||
 !b->memory_map||!b->memory_map_size||b->memory_map_size%b->descriptor_size||
 b->memory_map_size>SIZE_MAX||
 b->memory_map_size>UINT64_MAX-b->memory_map||
 e->live.source.start!=b->memory_map||e->live.source.end!=b->memory_map+b->memory_map_size)return false;
 const struct boot_range protect[]={e->live.image,e->live.stack,e->live.handoff,e->live.source,e->workspace};
 for(unsigned i=0;i<sizeof protect/sizeof protect[0];i++)if(!valid(protect[i])||overlap(a,protect[i]))return false;
 const struct boot_memory_map *m=e->map;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(m->uefi_index){struct boot_range allocation;
  if(!bm_efi_evidence_envelope(e->live.source,m,&allocation)||overlap(a,allocation))return false;
 }
#endif
 if(!bm_map_shape(m))return false;
 bool reserved=false;
 for(size_t i=0;i<m->nr_reserved;i++){if(!valid(BM_RESERVED(m)[i]))return false;reserved|=inside(a,BM_RESERVED(m)[i]);}
 for(size_t i=0;i<m->nr_ram;i++)if(!valid(BM_RAM(m)[i])||overlap(a,BM_RAM(m)[i]))return false;
 for(size_t i=0;i<m->nr_candidates;i++)if(!valid(BM_CANDIDATES(m)[i])||overlap(a,BM_CANDIDATES(m)[i]))return false;
 if(!reserved)return false;
 const unsigned char *raw=(const void *)(uintptr_t)b->memory_map;
 size_t stride=b->descriptor_size,size=(size_t)b->memory_map_size;
 if(bm_efi_validate_evidence(e,raw,size,stride,b->descriptor_version)!=BM_OK)return false;
 struct boot_range got={0};uint64_t flags=0;unsigned count=0;
 for(size_t i=0;i<size;i+=stride){
  struct boot_range r;if(!descriptor(raw+i,&r))return false;
  if(!overlap(a,r))continue;
  flags=le(raw+i+32,8);
  if(le(raw+i,4)!=2||!(flags&8u)||(flags>>63)||!inside(a,r))return false;
  got=r;count++;
 }
 if(count!=1)return false;
 *desc=got;*attr=flags;return true;
}

bool pm132_efi_reserved_proof(const struct boot_memory_evidence *e,const struct boot_info *b,
 struct boot_range a,struct boot_range *desc,uint64_t *attr){return reserved_proof(e,b,a,desc,attr,false);}
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
bool pm132_efi_sipi_proof(const struct boot_memory_evidence *e,const struct boot_info *b,
 struct boot_range a,struct boot_range *desc,uint64_t *attr){return reserved_proof(e,b,a,desc,attr,true);}
#endif
/* Preserve the original narrow profile contract for the existing guest. */
bool s844_efi_proof(const struct boot_memory_evidence *e,const struct boot_info *b,
 struct boot_range a,struct boot_range *desc,uint64_t *attr){
 return base_ok(a.start)&&a.end==a.start+S844_BYTES&&a.end<=0x08000000u&&
  pm132_efi_reserved_proof(e,b,a,desc,attr);
}
