#ifndef STYLEOS_EXPLORER_CONTEXTS_133_H
#define STYLEOS_EXPLORER_CONTEXTS_133_H
#include <styleos/explorer_queue_112.h>
#include <styleos/physical_memory_132.h>
/* Supervisor-owned, stable intrusive directory of queues. No relocation:
 * StyleFS holds exact cursor addresses. The caller owns node/queue storage,
 * and must drain Deep Drop and all filesystem references before unlinking.
 * No disk I/O or allocation in lookup; no count limit in this directory. */
struct ex133_context {struct ex112_queue *queue;struct ex133_context *next;};
struct ex133_contexts {struct ex133_context *head,*last;};
static inline bool ex133_context_attach(struct ex133_contexts *c,struct ex133_context *n,struct ex112_queue *q){
 if(!c||!n||!q||n->queue||n->next)return false;
 for(struct ex133_context *p=c->head;p;p=p->next){
  if(p==n||p->queue==q)return false;
  if(q->scope.active&&p->queue->scope.active&&p->queue->scope.owner.pid==q->scope.owner.pid)return false;
 }
 n->queue=q;n->next=c->head;c->head=n;return true;
}
static inline struct ex112_queue *ex133_context_find(const struct ex133_contexts *c,uint32_t pid,uint64_t handle,uint64_t root){
 struct ex112_queue *found=0;
 if(!c)return 0;
 for(struct ex133_context *p=c->head;p;p=p->next)if(ex111_authorized(&p->queue->scope,pid,handle,root)){
  if(found)return 0; /* ambiguous authority fails closed */
  found=p->queue;
 }
 return found;
}
static inline bool ex133_context_owns_cursor(const struct ex112_queue *q){
 return q->cross.active||q->preview_reader.active||q->file.writer.active||
  (q->scope.active&&q->scope.fs->copy==&q->file);
}
static inline bool ex133_context_has_cursor(const struct ex133_contexts *c){
 for(struct ex133_context *p=c->head;p;p=p->next)if(ex133_context_owns_cursor(p->queue))return true;
 return false;
}
/* One bounded successful step per call, rotating after progress. A busy
 * unrelated volume must not prevent a queue on an independent mount running.
 * Cursor owners are serviced first, even when their volume is busy. */
static inline bool ex133_context_pump(struct ex133_contexts *c,bool cursor_only){
 if(!c||!c->head)return false;
 struct ex133_context *start=c->last&&c->last->next?c->last->next:c->head,*p=start;
 do{
  struct ex112_queue *q=p->queue;
  bool cursor=ex133_context_owns_cursor(q);
  if(q->state==1&&(cursor_only?cursor:!cursor)&&
     (cursor||!q->scope.active||!q->scope.fs->busy)&&ex112_pump(q)){c->last=p;return true;}
  p=p->next?p->next:c->head;
 }while(p!=start);
 return false;
}
/* Only after external borrowers are drained and the existing queue has
 * finished its own trusted discard. Never free a live cursor or receipt. */
static inline bool ex133_context_detach(struct ex133_contexts *c,struct ex133_context *n){
 if(!c||!n||!n->queue)return false;
 struct ex112_queue *q=n->queue;
 if(q->scope.active||q->state||q->volume_count||q->volume_heap||q->preview_token||ex133_context_owns_cursor(q))return false;
 struct ex133_context **link=&c->head;
 while(*link&&*link!=n)link=&(*link)->next;
 if(!*link)return false;
 *link=n->next;if(c->last==n)c->last=0;*n=(struct ex133_context){0};return true;
}
/* Stable storage from an already admitted supervisor physical pool. The
 * caller keeps the exact receipt outside that pool, serializes access, and
 * retires all external borrowers before detaching/releasing. No resize. */
struct ex133_context_storage {struct ex133_context node;struct ex112_queue queue;};
enum { EX133_CONTEXT_PAGES=(sizeof(struct ex133_context_storage)+BOOT_MEMORY_PAGE-1)/BOOT_MEMORY_PAGE };
static inline struct ex133_context_storage *ex133_context_storage_at(const struct pm132 *pool,uint32_t owner,struct pm132_lease lease){
 if(!pool||!owner||lease.owner!=owner||lease.pages!=EX133_CONTEXT_PAGES||!pm132_live(pool,lease))return 0;
 for(size_t i=0;i<pool->count;i++){
  const struct pm132_region *r=&pool->regions[i];
  if(lease.pa>=r->pa&&(lease.pa-r->pa)/BOOT_MEMORY_PAGE<r->pages)
   return (struct ex133_context_storage *)((uint8_t*)r->mapping+(size_t)(lease.pa-r->pa));
 }
 return 0;
}
static inline struct ex133_context_storage *ex133_context_storage_acquire(struct pm132 *pool,uint32_t owner,struct pm132_lease *lease){
 if(!lease||lease->pa||lease->generation||lease->owner||lease->pages||!owner||!pm132_acquire(pool,owner,EX133_CONTEXT_PAGES,lease))return 0;
 struct ex133_context_storage *s=ex133_context_storage_at(pool,owner,*lease);
 if(!s&&pm132_release(pool,owner,*lease))*lease=(struct pm132_lease){0};
 return s;
}
/* An allocation never registered, or one already detached after discard.
 * The exact lease is the only release authority; stale receipts cannot free
 * reused memory. No public syscall or general application allocator. */
static inline bool ex133_context_storage_release(struct pm132 *pool,uint32_t owner,struct pm132_lease *lease){
 if(!lease)return false;
 struct ex133_context_storage *s=ex133_context_storage_at(pool,owner,*lease);
 if(!s||s->node.queue||s->node.next||s->queue.scope.active||s->queue.state||s->queue.volume_count||s->queue.volume_heap||s->queue.preview_token||ex133_context_owns_cursor(&s->queue))return false;
 if(!pm132_release(pool,owner,*lease))return false;
 *lease=(struct pm132_lease){0};return true;
}
/* Exact receipt registry for independently pinned queues. The metadata
 * table can move; the queue allocations never do. All operations are
 * serialized by the supervisor. No borrowed receipt pointer crosses resize. */
struct ex133_context_bank {
 struct pm132_table_store records;
 struct pm132_lease *leases;
 size_t capacity;
 uint32_t owner;
};
static inline bool ex133_context_bank_audit(const struct ex133_context_bank *b){
 if(!b||!b->owner||b->capacity>SIZE_MAX/sizeof *b->leases||
    !pm132_owner_matches_table(b->records.pool,b->owner,&b->records,b->leases,b->capacity))return false;
 for(size_t i=0;i<b->capacity;i++)if(b->leases[i].generation&&b->leases[i].pages!=EX133_CONTEXT_PAGES)return false;
 return true;
}
static inline bool ex133_context_bank_start(struct ex133_context_bank *b,struct pm132 *pool,uint32_t owner,uint32_t metadata){
 if(!b||b->owner||b->leases||b->capacity||!owner||!metadata||owner==metadata||!pm132_owner_matches(pool,owner,0,0)||
    !pm132_table_start_shared(&b->records,pool,metadata))return false;
 b->owner=owner;return ex133_context_bank_audit(b);
}
static inline bool ex133_context_bank_reclaim(struct ex133_context_bank *b){
 if(!b->capacity)return true;
 for(size_t i=0;i<b->capacity;i++)if(b->leases[i].generation)return true;
 if(!pm132_table_release(&b->records,b->leases,b->capacity*sizeof *b->leases))return false;
 b->leases=0;b->capacity=0;return true;
}
static inline bool ex133_context_bank_grow(struct ex133_context_bank *b){
 size_t old=b->capacity,max=SIZE_MAX/sizeof *b->leases;
 if(old==max)return false;
 size_t next=old?(old>max/2?max:old*2):(max<4?max:4);
 for(;;){
  size_t before=old*sizeof *b->leases,after=next*sizeof *b->leases;
  if(old&&pm132_table_resize(&b->records,b->leases,before,after)){b->capacity=next;return true;}
  struct pm132_lease *p=pm132_table_allocate(&b->records,after);
  if(p){
   for(size_t i=0;i<old;i++)p[i]=b->leases[i];
   if(old&&!pm132_table_release(&b->records,b->leases,before)){
    (void)pm132_table_release(&b->records,p,after);return false;
   }
   b->leases=p;b->capacity=next;return true;
  }
  if(next==old+1)return false;
  next=old+(next-old)/2;
 }
}
static inline struct ex133_context_storage *ex133_context_bank_acquire(struct ex133_context_bank *b,struct pm132_lease *out){
 if(!out||out->generation||out->pa||out->owner||out->pages||!ex133_context_bank_audit(b))return 0;
 size_t i=0;while(i<b->capacity&&b->leases[i].generation)++i;
 if(i==b->capacity&&!ex133_context_bank_grow(b))return 0;
 struct ex133_context_storage *s=ex133_context_storage_acquire(b->records.pool,b->owner,out);
 if(!s){(void)ex133_context_bank_reclaim(b);return 0;}
 b->leases[i]=*out;return s;
}
static inline bool ex133_context_bank_release(struct ex133_context_bank *b,struct pm132_lease *lease){
 if(!lease||!lease->generation||!ex133_context_bank_audit(b))return false;
 size_t i=0;for(;i<b->capacity;i++){
  struct pm132_lease l=b->leases[i];
  if(l.pa==lease->pa&&l.generation==lease->generation&&l.owner==lease->owner&&l.pages==lease->pages)break;
 }
 if(i==b->capacity||!ex133_context_storage_release(b->records.pool,b->owner,lease))return false;
 b->leases[i]=(struct pm132_lease){0};return ex133_context_bank_reclaim(b)&&ex133_context_bank_audit(b);
}
#endif
