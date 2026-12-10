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
#endif
