#ifndef STYLEOS_CAPSULE_POOL_133_H
#define STYLEOS_CAPSULE_POOL_133_H
#include <styleos/explorer_contexts_133.h>
/* Supervisor-only stable byte allocations, backed by an independently
 * owned receipt bank. The prefix is not exposed to the client of the
 * allocator; no application pointer is accepted. Callers serialize all
 * operations and retain the exact pointer and size until release. */
struct cap133_prefix {size_t bytes;uint64_t generation;};
static inline bool cap133_pool_audit(const struct ex133_context_bank *b){
 if(!b||b->fixed_pages||!ex133_context_bank_audit(b))return false;
 for(size_t i=0;i<b->capacity;i++)if(b->leases[i].generation){
  struct pm132_lease l=b->leases[i];const struct cap133_prefix *h=ex133_catalog_pointer(b,l);
  if(!h||!h->bytes||h->bytes>SIZE_MAX-sizeof *h||h->generation!=l.generation||
     (h->bytes+sizeof *h-1)/BOOT_MEMORY_PAGE+1!=l.pages)return false;
 }
 return true;
}
static inline void *cap133_pool_allocate(struct ex133_context_bank *b,size_t n){
 if(!n||n>SIZE_MAX-sizeof(struct cap133_prefix)||!cap133_pool_audit(b))return 0;
 size_t pages=(n+sizeof(struct cap133_prefix)-1)/BOOT_MEMORY_PAGE+1;
 if(pages>UINT32_MAX)return 0;
 size_t i=0;while(i<b->capacity&&b->leases[i].generation)i++;
 if(i==b->capacity&&!ex133_context_bank_grow(b))return 0;
 struct pm132_lease l={0};
 if(!pm132_acquire(b->records.pool,b->owner,(uint32_t)pages,&l)){(void)ex133_context_bank_reclaim(b);return 0;}
 struct cap133_prefix *h=ex133_catalog_pointer(b,l);
 if(!h){(void)pm132_release(b->records.pool,b->owner,l);(void)ex133_context_bank_reclaim(b);return 0;}
 *h=(struct cap133_prefix){n,l.generation};b->leases[i]=l;return h+1;
}
static inline bool cap133_pool_release(struct ex133_context_bank *b,void *p,size_t n){
 if(!p||!n||!cap133_pool_audit(b))return false;
 for(size_t i=0;i<b->capacity;i++)if(b->leases[i].generation){
  struct pm132_lease l=b->leases[i];struct cap133_prefix *h=ex133_catalog_pointer(b,l);
  if(h+1!=p)continue;
  if(h->bytes!=n||!pm132_release(b->records.pool,b->owner,l))return false;
  b->leases[i]=(struct pm132_lease){0};return ex133_context_bank_reclaim(b)&&cap133_pool_audit(b);
 }
 return false;
}
#endif
