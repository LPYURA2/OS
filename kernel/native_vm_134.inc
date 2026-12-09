/* Included in user_root_846.c only for the installed PM132 profile. */
#include <styleos/native_vm_134.h>
#define VM_PAGE UINT64_C(4096)
#define VM_TOP (UINT64_C(1)<<39)
#define VM_END (UINT64_C(1)<<47)
#define VM_NX (UINT64_C(1)<<63)
#define VM_DATA 1u
#define VM_TABLE 2u
#define VM_RESERVE 3u
static bool vm_owner(const struct vm134_row *r,uint64_t root,uint64_t gen){return r->kind&&r->root==root&&r->gen==gen;}
static bool vm_zero(const void *p,size_t n){const unsigned char *v=p;while(n--)if(*v++)return false;return true;}
static bool vm_span(uint64_t a,uint64_t n,uint64_t b,uint64_t m){return a<b+m&&b<a+n;}
static void *vm_alias(const struct vm134_bank *b,struct pm132_lease l){
 if(!pm132_live(b->pool,l))return 0;
 for(size_t i=0;i<b->pool->count;i++){
  const struct pm132_region *r=&b->pool->regions[i];
  if(l.pa>=r->pa&&(l.pa-r->pa)/VM_PAGE<r->pages&&l.pages<=r->pages-(l.pa-r->pa)/VM_PAGE)return (unsigned char *)r->mapping+(size_t)(l.pa-r->pa);
 }
 return 0;
}
bool vm134_open(struct vm134_bank *b,struct pm132 *p,uint32_t owner,uint32_t metadata,uint32_t receipts,uint32_t scratch){
 if(!b||!p||!owner||!metadata||!receipts||!scratch||owner==metadata||owner==receipts||owner==scratch||metadata==receipts||metadata==scratch||receipts==scratch||!vm_zero(b,sizeof *b)||
    !pm132_owner_matches(p,owner,0,0)||!pm132_table_start_shared(&b->metadata,p,metadata)||!pm132_table_start_shared(&b->receipts,p,receipts)||!pm132_table_start_shared(&b->scratch,p,scratch))return false;
 b->pool=p;b->owner=owner;return true;
}
bool vm134_exclude(struct vm134_bank *b,struct boot_range r){
 if(!b||!b->pool||b->capacity||b->excluded.start||!r.start||r.start>=r.end||r.end>VM_END)return false;
 b->excluded=r;return true;
}
static bool vm_shape(const struct vm134_bank *b){
 if(!b||!b->pool||!b->owner||b->capacity>SIZE_MAX/sizeof *b->rows||b->capacity>SIZE_MAX/sizeof *b->leases||
    (!b->rows!=!b->capacity)||(!b->leases!=!b->capacity)||b->metadata.pool!=b->pool||b->receipts.pool!=b->pool||b->scratch.pool!=b->pool||
    b->owner==b->metadata.owner||b->owner==b->receipts.owner||b->owner==b->scratch.owner||
    (b->excluded.start&&(b->excluded.end<=b->excluded.start||b->excluded.end>VM_END)))return false;
 const struct pm132_table_binding bindings[]={{&b->metadata,b->rows,b->capacity*sizeof *b->rows},{&b->scratch,0,0}};
 return pm132_tables_match(b->pool,bindings,2)&&pm132_owner_matches_table(b->pool,b->owner,&b->receipts,b->leases,b->capacity);
}
static size_t vm_reservation(const struct vm134_bank *b,uint64_t root,uint64_t gen,uint64_t base){
 for(size_t i=0;i<b->capacity;i++)if(vm_owner(b->rows+i,root,gen)&&b->rows[i].kind==VM_RESERVE&&b->rows[i].base==base)return i;
 return SIZE_MAX;
}
static bool vm_region_shape(const struct vm134_row *r){
 return r->base>=VM_TOP+VM_PAGE&&r->base<VM_END-VM_PAGE&&r->bytes&&r->bytes<=VM_END-VM_PAGE-r->base&&
    !((r->base|r->bytes)&(VM_PAGE-1))&&(r->flags==0||r->flags==PG_WRITE);
}
bool vm134_audit(const struct vm134_bank *b){
 if(!vm_shape(b))return false;
 for(size_t i=0;i<b->capacity;i++){
  const struct vm134_row *r=b->rows+i;const struct pm132_lease l=b->leases[i];
  if(!r->kind){if(!vm_zero(r,sizeof *r)||l.generation)return false;continue;}
  if(!r->root||(r->root&(VM_PAGE-1))||!r->gen)return false;
  if(r->kind==VM_RESERVE){
   /* va is the committed prefix length for a reservation, not a pointer. */
   if(l.generation||!vm_region_shape(r)||r->va>r->bytes||(r->va&(VM_PAGE-1)))return false;
   uint64_t total=0;
   for(size_t j=0;j<b->capacity;j++){
    const struct vm134_row *q=b->rows+j;
    if(j==i||!vm_owner(q,r->root,r->gen)||q->kind==VM_TABLE)continue;
    if(!vm_region_shape(q))return false;
    if(q->base==r->base){
     uint64_t n=(uint64_t)b->leases[j].pages*VM_PAGE;
     if(q->kind!=VM_DATA||q->bytes!=r->bytes||q->flags!=r->flags||q->va<r->base||q->va-r->base>r->va||n>r->va-(q->va-r->base)||n>r->va-total)return false;
     total+=n;
    }else if(vm_span(r->base-VM_PAGE,r->bytes+2*VM_PAGE,q->base-VM_PAGE,q->bytes+2*VM_PAGE))return false;
   }
   if(total!=r->va)return false;
  }else if(!l.generation)return false;
  if(r->kind==VM_RESERVE){ /* verified above */ }
  else if(r->kind==VM_TABLE){
   if(r->base||r->bytes||r->va||r->flags)return false;
   bool any=false;for(size_t j=0;j<b->capacity;j++)if(j!=i&&vm_owner(b->rows+j,r->root,r->gen)){
    if(b->rows[j].kind==VM_TABLE)return false;
    if(b->rows[j].kind==VM_DATA)any=true;
   }
   if(!any)return false;
  }else if(r->kind==VM_DATA){
   uint64_t n=l.pages*VM_PAGE;
   if(!vm_region_shape(r)||(r->va&(VM_PAGE-1))||r->va<r->base||r->va-r->base>=r->bytes||n>r->bytes-(r->va-r->base))return false;
   size_t res=vm_reservation(b,r->root,r->gen,r->base);
   uint64_t committed=res==SIZE_MAX?r->bytes:b->rows[res].va;
   if(committed>r->bytes||r->va-r->base>committed||n>committed-(r->va-r->base))return false;
   uint64_t total=0;unsigned tables=0;
   for(size_t j=0;j<b->capacity;j++){
    const struct vm134_row *s=b->rows+j;if(!vm_owner(s,r->root,r->gen))continue;
    if(s->kind==VM_TABLE){++tables;continue;}
    if(!vm_region_shape(s))return false;
    if(s->kind==VM_RESERVE){if(s->base==r->base){if(j!=res||s->bytes!=r->bytes||s->flags!=r->flags)return false;}else if(vm_span(r->base-VM_PAGE,r->bytes+2*VM_PAGE,s->base-VM_PAGE,s->bytes+2*VM_PAGE))return false;continue;}
    if(s->kind!=VM_DATA)return false;
    if(s->base==r->base){
     if(s->bytes!=r->bytes||s->flags!=r->flags||b->leases[j].pages*VM_PAGE>r->bytes-total)return false;
     total+=b->leases[j].pages*VM_PAGE;
     if(i!=j&&vm_span(r->va,n,s->va,b->leases[j].pages*VM_PAGE))return false;
    }else if(vm_span(r->base-VM_PAGE,r->bytes+2*VM_PAGE,s->base-VM_PAGE,s->bytes+2*VM_PAGE))return false;
   }
   if(total!=committed||tables!=1)return false;
  }else return false;
  for(size_t j=0;j<i;j++)if(b->rows[j].kind&&b->rows[j].root==r->root&&b->rows[j].gen!=r->gen)return false;
 }
 return true;
}
bool vm134_present(const struct vm134_bank *b,uint64_t root,uint64_t gen){
 for(size_t i=0;b&&i<b->capacity;i++)if(vm_owner(b->rows+i,root,gen))return true;
 return false;
}
uint64_t vm134_resident(const struct vm134_bank *b,uint64_t root,uint64_t gen){
 uint64_t n=0;for(size_t i=0;b&&i<b->capacity;i++)if(vm_owner(b->rows+i,root,gen)&&b->rows[i].kind==VM_DATA)n+=b->leases[i].pages*VM_PAGE;
 return n;
}
static bool vm_busy(const struct vm134_bank *b,const struct pg_plan *p,unsigned slot){
 uint64_t a=(uint64_t)slot*VM_TOP;
 if(!slot||slot>=256||p->probe/VM_TOP==slot||(b->excluded.start&&vm_span(a,VM_TOP,b->excluded.start,b->excluded.end-b->excluded.start)))return true;
 for(size_t i=0;i<pg_plan_count(p);i++){
  const struct pg_mapping *m=pg_plan_map(p,i);if(vm_span(a,VM_TOP,m->va,m->bytes))return true;
 }
 return false;
}
static bool vm_data(const struct vm134_row *r,uint64_t root,uint64_t gen,uint64_t skip){return vm_owner(r,root,gen)&&r->kind==VM_DATA&&(!skip||r->base!=skip);}
static uint64_t vm_mask(const struct pg_plan *p){return ((UINT64_C(1)<<p->pa_bits)-1)&~(VM_PAGE-1);}
static bool vm_leaf(const struct vm134_bank *b,uint64_t root,uint64_t gen,uint64_t skip,uint64_t va,uint64_t *want){
 for(size_t i=0;i<b->capacity;i++){
  const struct vm134_row *r=b->rows+i;struct pm132_lease l=b->leases[i];
  if(vm_data(r,root,gen,skip)&&va>=r->va&&va-r->va<l.pages*VM_PAGE){*want=(l.pa+va-r->va)|5u|VM_NX|((r->flags&PG_WRITE)?2u:0u);return true;}
 }
 return false;
}
static bool vm_walk(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t skip,struct pm132_lease l,uint64_t (*t)[512],size_t index,unsigned level,uint64_t prefix,size_t *seen,uint64_t *leaves){
 if(index>=l.pages||*seen>=l.pages)return false;
 ++*seen;uint64_t prior=*leaves,mask=vm_mask(p);unsigned shift=12+9*(level-1);
 for(unsigned i=0;i<512;i++){
  uint64_t e=t[index][i],va=prefix|((uint64_t)i<<shift);if(!e)continue;
  if(level==1){uint64_t want;if(!vm_leaf(b,p->tables_pa,gen,skip,va,&want)||(e&~UINT64_C(0x60))!=want)return false;++*leaves;}
  else{
   uint64_t pa=e&mask;
   if((level==4&&vm_busy(b,p,i))||(e&~(mask|UINT64_C(0x20)))!=7||pa<=l.pa||pa-l.pa>=l.pages*VM_PAGE||
      !vm_walk(b,p,gen,skip,l,t,(size_t)((pa-l.pa)/VM_PAGE),level-1,va,seen,leaves))return false;
  }
 }
 return *leaves>prior;
}
static bool vm_detached(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t skip,struct pm132_lease l,uint64_t (*t)[512]){
 size_t seen=0;uint64_t leaves=0,want=0;
 for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,skip))want+=b->leases[i].pages;
 if(!want||!t||!vm_walk(b,p,gen,skip,l,t,0,4,0,&seen,&leaves)||leaves!=want)return false;
 /* Free may leave zeroed table pages inside the same lease. Every nonzero
  * table must still be reachable and every reachable table nonempty. */
 size_t nonzero=0;
 for(size_t i=0;i<l.pages;i++)if(!vm_zero(t[i],VM_PAGE))++nonzero;
 return nonzero==seen;
}
static size_t vm_table(const struct vm134_bank *b,uint64_t root,uint64_t gen){
 for(size_t i=0;i<b->capacity;i++)if(vm_owner(b->rows+i,root,gen)&&b->rows[i].kind==VM_TABLE)return i;
 return SIZE_MAX;
}
bool vm134_root_check(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t out[4]){
 if(!b||!p||!p->tables||!p->tables_pa||!gen||!out||p->pa_bits<32||p->pa_bits>52||!pg_plan_count(p))return false;
 for(unsigned i=0;i<4;i++)out[i]=0;
 for(size_t i=0;i<b->capacity;i++){
  const struct vm134_row *r=b->rows+i;
  if(!vm_owner(r,p->tables_pa,gen)||r->kind==VM_TABLE)continue;
  for(unsigned j=(unsigned)((r->base-VM_PAGE)/VM_TOP);j<=(r->base+r->bytes+VM_PAGE-1)/VM_TOP;j++)if(vm_busy(b,p,j))return false;
 }
 size_t pos=vm_table(b,p->tables_pa,gen);uint64_t (*t)[512]=0;
 if(pos!=SIZE_MAX){t=vm_alias(b,b->leases[pos]);if(!vm_detached(b,p,gen,0,b->leases[pos],t))return false;}
 else if(vm134_resident(b,p->tables_pa,gen))return false;
 for(unsigned i=0;i<512;i++){
  uint64_t e=t?t[0][i]:0;
  if(!e&&!p->tables[0][i])continue;
  if(vm_busy(b,p,i)){if(e)return false;continue;}
  if((p->tables[0][i]&~UINT64_C(0x20))!=(e&~UINT64_C(0x20)))return false;
  if(e)out[i/64]|=UINT64_C(1)<<(i%64);
 }
 return true;
}
static enum vm134_status vm_grow(struct vm134_bank *b){
 size_t old=b->capacity,max=SIZE_MAX/sizeof *b->rows;if(max>SIZE_MAX/sizeof *b->leases)max=SIZE_MAX/sizeof *b->leases;
 if(old>=max)return VM134_NO_MEMORY;
 size_t n=old?(old>max/2?max:old*2):(max<8?max:8);
 for(;;){
  struct vm134_row *r=pm132_table_allocate(&b->metadata,n*sizeof *r);
  if(r){
   struct pm132_lease *l=pm132_table_allocate(&b->receipts,n*sizeof *l);
   if(l){
    for(size_t i=0;i<old;i++){r[i]=b->rows[i];l[i]=b->leases[i];}
    if(old&&(!pm132_table_release(&b->metadata,b->rows,old*sizeof *r)||!pm132_table_release(&b->receipts,b->leases,old*sizeof *l)))return VM134_INTEGRITY;
    b->rows=r;b->leases=l;b->capacity=n;return VM134_OK;
   }
   if(!pm132_table_release(&b->metadata,r,n*sizeof *r))return VM134_INTEGRITY;
  }
  if(n==old+1)return VM134_NO_MEMORY;
  n=old+(n-old)/2;
 }
}
static enum vm134_status vm_slot(struct vm134_bank *b,size_t *out){
 for(size_t i=0;i<b->capacity;i++)if(!b->rows[i].kind){*out=i;return VM134_OK;}
 size_t n=b->capacity;enum vm134_status s=vm_grow(b);if(s==VM134_OK)*out=n;return s;
}
static bool vm_drop(struct vm134_bank *b,size_t i){
 if(b->rows[i].kind!=VM_RESERVE&&!pm132_release(b->pool,b->owner,b->leases[i]))return false;
 b->leases[i]=(struct pm132_lease){0};b->rows[i]=(struct vm134_row){0};return true;
}
static bool vm_trim(struct vm134_bank *b){
 for(size_t i=0;i<b->capacity;i++)if(b->rows[i].kind)return true;
 if(b->capacity){
  if(!pm132_table_release(&b->metadata,b->rows,b->capacity*sizeof *b->rows)||!pm132_table_release(&b->receipts,b->leases,b->capacity*sizeof *b->leases))return false;
  b->rows=0;b->leases=0;b->capacity=0;
 }
 return true;
}
static uint64_t vm_gap(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t bytes){
 uint64_t a=VM_TOP;
 while(a<VM_END&&bytes+2*VM_PAGE<=VM_END-a){
  uint64_t end=a+bytes+2*VM_PAGE,next=a;
  for(unsigned i=(unsigned)(a/VM_TOP);i<=(end-1)/VM_TOP;i++)if(vm_busy(b,p,i)){next=(i+1)*VM_TOP;break;}
  if(next==a)for(size_t i=0;i<b->capacity;i++){
   const struct vm134_row *r=b->rows+i;
   if(vm_owner(r,p->tables_pa,gen)&&r->kind!=VM_TABLE&&vm_span(a,end-a,r->base-VM_PAGE,r->bytes+2*VM_PAGE)){
    uint64_t x=r->base+r->bytes+VM_PAGE;if(x>next)next=x;
   }
  }
  if(next==a)return a+VM_PAGE;
  a=next;
 }
 return 0;
}
/* Prepare an entirely detached replacement before publishing any top-level
 * link. skip is an exact allocation base to omit; UINT64_MAX clears all.
 * Caller's prior audit proves original links, and all CPUs are quiescent. */
static enum vm134_status vm_replace(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t skip){
 size_t count=0,pos=SIZE_MAX,old=vm_table(b,p->tables_pa,gen);struct pm132_lease fresh={0};uint64_t (*t)[512]=0;
 if(skip!=UINT64_MAX)for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,skip))++count;
 if(count){
  enum vm134_status s=vm_slot(b,&pos);if(s!=VM134_OK)return s;
  if(count>SIZE_MAX/sizeof(struct pg_mapping))return VM134_NO_MEMORY;
  size_t bytes=count*sizeof(struct pg_mapping);struct pg_mapping *maps=pm132_table_allocate(&b->scratch,bytes);if(!maps)return VM134_NO_MEMORY;
  size_t k=0;for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,skip)){
   const struct vm134_row *r=b->rows+i;struct pm132_lease l=b->leases[i];maps[k++]=(struct pg_mapping){r->va,l.pa,l.pages*VM_PAGE,r->flags};
  }
  size_t demand=pg_x64_table_demand_vector(maps,count);enum vm134_status status=VM134_NO_MEMORY;
  if(demand&&demand<=UINT32_MAX&&pm132_acquire(b->pool,b->owner,(uint32_t)demand,&fresh)){
   t=vm_alias(b,fresh);struct pg_plan plan={.arch=PG_X86,.pa_bits=p->pa_bits,.tables=t,.tables_pa=fresh.pa,.capacity=demand,.probe=p->probe};
   if(t&&pg_build_sized_vector(&plan,maps,count).error==PG_OK){
    for(size_t i=0;i<demand;i++)for(unsigned j=0;j<512;j++)if(t[i][j])t[i][j]|=4u;
    status=vm_detached(b,p,gen,skip,fresh,t)?VM134_OK:VM134_INTEGRITY;
   }else status=VM134_INTEGRITY;
  }
  if(!pm132_table_release(&b->scratch,maps,bytes))return VM134_INTEGRITY;
  if(status!=VM134_OK){if(fresh.generation&&!pm132_release(b->pool,b->owner,fresh))return VM134_INTEGRITY;return status;}
 }
 /* No live child root on any processor. The caller preserves the stable
  * PML4 physical address and guarantees subsequent CR3 reloads. */
 for(unsigned i=1;i<256;i++)if(!vm_busy(b,p,i))p->tables[0][i]=t?t[0][i]:0;
 if(old!=SIZE_MAX&&!vm_drop(b,old))return VM134_INTEGRITY;
 if(t){b->rows[pos]=(struct vm134_row){.root=p->tables_pa,.gen=gen,.kind=VM_TABLE};b->leases[pos]=fresh;}
 return VM134_OK;
}
static bool vm_ready(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen){uint64_t mask[4];return vm134_audit(b)&&vm134_root_check(b,p,gen,mask);}
bool vm134_buffer(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t va,void *scratch,size_t bytes,bool write){
 if(!bytes||va>=VM_END||bytes>VM_END-va||!vm_ready(b,p,gen))return false;
 if(scratch&&bytes>UINTPTR_MAX-(uintptr_t)scratch)return false;
 uint64_t base=0;size_t pos=0;
 /* Preflight every run, including permissions, before copying any bytes.
  * A valid range never crosses a reservation or a guard. */
 for(unsigned pass=0;pass<(scratch?2u:1u);pass++){
  pos=0;
  while(pos<bytes){
   size_t i=0;uint64_t at=va+pos;
   for(;i<b->capacity;i++){
    const struct vm134_row *r=b->rows+i;
    if(vm_data(r,p->tables_pa,gen,0)&&at>=r->va&&at-r->va<b->leases[i].pages*VM_PAGE)break;
   }
   if(i==b->capacity)return false;
   const struct vm134_row *r=b->rows+i;
   if(!base)base=r->base;
   if(r->base!=base||(write&&!(r->flags&PG_WRITE)))return false;
   uint64_t off=at-r->va,available=b->leases[i].pages*VM_PAGE-off;
   size_t n=bytes-pos;if(available<n)n=(size_t)available;
   unsigned char *alias=vm_alias(b,b->leases[i]);if(!alias)return false;
   if(scratch){
    uintptr_t a=(uintptr_t)alias+off,c=(uintptr_t)scratch;
    if(a<c+bytes&&c<a+n)return false;
   }
   if(pass){unsigned char *v=scratch;for(size_t j=0;j<n;j++){if(write)alias[off+j]=v[pos+j];else v[pos+j]=alias[off+j];}}
   pos+=n;
  }
 }
 return true;
}
static bool vm_remove_data(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base){
 for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,0)&&(base==UINT64_MAX||b->rows[i].base==base))if(!vm_drop(b,i))return false;
 return vm_trim(b);
}
enum vm134_status vm134_allocate(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t bytes,uint64_t *out){
 if(!out||!bytes||bytes>VM_END-3*VM_PAGE)return VM134_INVALID;
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 bytes=(bytes+VM_PAGE-1)&~(VM_PAGE-1);uint64_t base=vm_gap(b,p,gen,bytes);if(!base)return VM134_NO_MEMORY;
 uint64_t remain=bytes/VM_PAGE,va=base;enum vm134_status status=VM134_OK;
 while(remain){
  size_t i;status=vm_slot(b,&i);if(status!=VM134_OK)break;
  struct pm132_stats stats;if(!pm132_stats(b->pool,&stats)){status=VM134_INTEGRITY;break;}
  if(remain>stats.free||!stats.largest_run){status=VM134_NO_MEMORY;break;}
  uint64_t pages=remain<stats.largest_run?remain:stats.largest_run;if(pages>UINT32_MAX)pages=UINT32_MAX;
  struct pm132_lease l={0};if(!pm132_acquire(b->pool,b->owner,(uint32_t)pages,&l)){status=VM134_NO_MEMORY;break;}
  b->leases[i]=l;b->rows[i]=(struct vm134_row){p->tables_pa,gen,base,bytes,va,VM_DATA,PG_WRITE};remain-=pages;va+=pages*VM_PAGE;
 }
 if(status==VM134_OK)status=vm_replace(b,p,gen,0);
 if(status!=VM134_OK){if(status==VM134_INTEGRITY||!vm_remove_data(b,p,gen,base)||!vm_ready(b,p,gen))return VM134_INTEGRITY;return status;}
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 *out=base;return VM134_OK;
}
/* Address-only reservation. No leaf exists until explicit commit. The
 * reservation and its guard pages participate in the exact collision audit. */
enum vm134_status vm134_reserve(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t bytes,uint64_t *out){
 if(!out||!bytes||bytes>VM_END-3*VM_PAGE)return VM134_INVALID;
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 bytes=(bytes+VM_PAGE-1)&~(VM_PAGE-1);uint64_t base=vm_gap(b,p,gen,bytes);if(!base)return VM134_NO_MEMORY;
 size_t pos;enum vm134_status st=vm_slot(b,&pos);if(st!=VM134_OK)return st;
 b->rows[pos]=(struct vm134_row){.root=p->tables_pa,.gen=gen,.base=base,.bytes=bytes,.kind=VM_RESERVE,.flags=PG_WRITE};
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 *out=base;return VM134_OK;
}
/* Commit a total prefix length. Already committed pages never move and
 * retain their contents; repeated/smaller commit is idempotent. On OOM,
 * remove only the new leases, preserving the original tree and reservation. */
enum vm134_status vm134_commit(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base,uint64_t bytes){
 if(!base||!bytes||bytes>VM_END-3*VM_PAGE)return VM134_INVALID;
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 size_t pos=vm_reservation(b,p->tables_pa,gen,base);if(pos==SIZE_MAX)return VM134_INVALID;
 struct vm134_row r=b->rows[pos];bytes=(bytes+VM_PAGE-1)&~(VM_PAGE-1);
 if(bytes>r.bytes)return VM134_INVALID;
 if(bytes<=r.va)return VM134_OK;
 uint64_t remain=(bytes-r.va)/VM_PAGE,va=base+r.va;enum vm134_status st=VM134_OK;
 while(remain){
  size_t i;st=vm_slot(b,&i);if(st!=VM134_OK)break;
  struct pm132_stats stats;if(!pm132_stats(b->pool,&stats)){st=VM134_INTEGRITY;break;}
  if(remain>stats.free||!stats.largest_run){st=VM134_NO_MEMORY;break;}
  uint64_t pages=remain<stats.largest_run?remain:stats.largest_run;if(pages>UINT32_MAX)pages=UINT32_MAX;
  struct pm132_lease l={0};if(!pm132_acquire(b->pool,b->owner,(uint32_t)pages,&l)){st=VM134_NO_MEMORY;break;}
  b->leases[i]=l;b->rows[i]=(struct vm134_row){p->tables_pa,gen,base,r.bytes,va,VM_DATA,r.flags};remain-=pages;va+=pages*VM_PAGE;
 }
 if(st==VM134_OK)st=vm_replace(b,p,gen,0);
 if(st!=VM134_OK){
  if(st==VM134_INTEGRITY)return st;
  for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,0)&&b->rows[i].base==base&&b->rows[i].va>=base+r.va)if(!vm_drop(b,i))return VM134_INTEGRITY;
  return vm_ready(b,p,gen)?st:VM134_INTEGRITY;
 }
 b->rows[pos].va=bytes;
 return vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
}
static bool vm_has(const struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base){
 for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,0)&&b->rows[i].base==base)return true;
 return false;
}
/* Free and permission changes must not depend on allocating another page
 * table when RAM is exhausted. The verified tree is private to this process.
 * After pruning, its now-unused pages contain zeros and remain accounted
 * until the next rebuild or final release. */
static bool vm_edit(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base,uint64_t (*t)[512],size_t index,unsigned level,uint64_t prefix,bool remove,bool writable){
 bool any=false;unsigned shift=12+9*(level-1);uint64_t mask=vm_mask(p);
 size_t pos=vm_table(b,p->tables_pa,gen);uint64_t pa=b->leases[pos].pa;
 for(unsigned i=0;i<512;i++){
  uint64_t *e=&t[index][i];if(!*e)continue;
  uint64_t va=prefix|((uint64_t)i<<shift);
  if(level>1){
   size_t child=(size_t)(((*e&mask)-pa)/VM_PAGE);
   if(!vm_edit(b,p,gen,base,t,child,level-1,va,remove,writable))*e=0;
  }else{
   bool match=false;
   for(size_t j=0;j<b->capacity;j++){
    const struct vm134_row *r=b->rows+j;
    if(vm_data(r,p->tables_pa,gen,0)&&r->base==base&&va>=r->va&&va-r->va<b->leases[j].pages*VM_PAGE){match=true;break;}
   }
   if(match){if(remove)*e=0;else if(writable)*e|=2u;else *e&=~UINT64_C(2);}
  }
  if(*e)any=true;
 }
 return any;
}
enum vm134_status vm134_release(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base){
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 if(!base)return VM134_INVALID;
 size_t reservation=vm_reservation(b,p->tables_pa,gen,base);
 if(!vm_has(b,p,gen,base)){
  if(reservation==SIZE_MAX)return VM134_INVALID;
  return vm_drop(b,reservation)&&vm_trim(b)&&vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
 }
 size_t pos=vm_table(b,p->tables_pa,gen);if(pos==SIZE_MAX)return VM134_INTEGRITY;
 uint64_t (*t)[512]=vm_alias(b,b->leases[pos]);if(!t)return VM134_INTEGRITY;
 bool any=vm_edit(b,p,gen,base,t,0,4,0,true,false);
 for(unsigned i=1;i<256;i++)if(!vm_busy(b,p,i))p->tables[0][i]=t[0][i];
 if(!any&&!vm_drop(b,pos))return VM134_INTEGRITY;
 if(any){
  size_t used=b->leases[pos].pages;
  while(used>1&&vm_zero(t[used-1],VM_PAGE))--used;
  /* Shrink the verified trailing zero pages if possible. No relocation. */
  if(used<b->leases[pos].pages){struct pm132_lease l=b->leases[pos];if(pm132_resize(b->pool,b->owner,&l,(uint32_t)used))b->leases[pos]=l;}
 }
 if(reservation!=SIZE_MAX&&!vm_drop(b,reservation))return VM134_INTEGRITY;
 return vm_remove_data(b,p,gen,base)&&vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
}
enum vm134_status vm134_protect(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen,uint64_t base,bool writable){
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 if(!base)return VM134_INVALID;
 size_t reservation=vm_reservation(b,p->tables_pa,gen,base);
 if(!vm_has(b,p,gen,base)){
  if(reservation==SIZE_MAX)return VM134_INVALID;
  b->rows[reservation].flags=writable?PG_WRITE:0;
  return vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
 }
 size_t pos=vm_table(b,p->tables_pa,gen);if(pos==SIZE_MAX)return VM134_INTEGRITY;
 uint64_t (*t)[512]=vm_alias(b,b->leases[pos]);if(!t||!vm_edit(b,p,gen,base,t,0,4,0,false,writable))return VM134_INTEGRITY;
 for(size_t i=0;i<b->capacity;i++)if(vm_data(b->rows+i,p->tables_pa,gen,0)&&b->rows[i].base==base)b->rows[i].flags=writable?PG_WRITE:0;
 if(reservation!=SIZE_MAX)b->rows[reservation].flags=writable?PG_WRITE:0;
 return vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
}
enum vm134_status vm134_clear(struct vm134_bank *b,const struct pg_plan *p,uint64_t gen){
 if(!vm_ready(b,p,gen))return VM134_INTEGRITY;
 if(!vm134_present(b,p->tables_pa,gen))return VM134_OK;
 enum vm134_status s=vm_replace(b,p,gen,UINT64_MAX);if(s!=VM134_OK)return s;
 for(size_t i=0;i<b->capacity;i++)if(vm_owner(b->rows+i,p->tables_pa,gen)&&b->rows[i].kind==VM_RESERVE)if(!vm_drop(b,i))return VM134_INTEGRITY;
 return vm_remove_data(b,p,gen,UINT64_MAX)&&vm_ready(b,p,gen)?VM134_OK:VM134_INTEGRITY;
}
