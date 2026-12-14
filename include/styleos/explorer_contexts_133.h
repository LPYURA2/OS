#ifndef STYLEOS_EXPLORER_CONTEXTS_133_H
#define STYLEOS_EXPLORER_CONTEXTS_133_H
#include <styleos/explorer_queue_112.h>
#include <styleos/physical_memory_132.h>
/* Supervisor-owned, stable intrusive directory of queues. No relocation:
 * StyleFS holds exact cursor addresses. The caller owns node/queue storage,
 * and must drain Deep Drop and all filesystem references before unlinking.
 * No disk I/O or allocation in lookup; no count limit in this directory. */
struct ex133_context {
    struct ex112_queue *queue;
    struct ex133_context *next;
    /* Nonzero only during a synchronous protected move dispatch. */
    uint64_t parked_request;
    unsigned parked_clip_operation;
    bool parked_cross_clip;
};
struct ex133_contexts {struct ex133_context *head,*last;};
static inline bool ex133_context_attach(struct ex133_contexts *c,struct ex133_context *n,struct ex112_queue *q){
 if(!c||!n||!q||n->queue||n->next||n->parked_request||
    n->parked_clip_operation||n->parked_cross_clip)return false;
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
struct explorer_move_handoff {
    struct ex133_contexts *contexts;
    explorer_tracked_move_handler handler;
    void *context;
};

/* A pending move may park its matching CUT ticket. An idle window may
 * also park a COPY ticket for the exact file about to be moved. Unrelated
 * clipboard state remains visible to the storage gate. */
static inline bool explorer_peer_clip_matches(
    const struct ex112_queue *queue, const struct ex178_move_plan *pending,
    bool allow_copy)
{
    const struct ex111_scope *scope = &queue->scope;
    if (!scope->clip_op) {
        return !queue->cross_clip.active;
    }
    if ((scope->clip_op != EX131_MARK_MOVE &&
         !(allow_copy && scope->clip_op == EX131_MARK_COPY)) ||
        scope->clip.entry.kind != pending->source.entry.kind ||
        scope->clip_at.mount != pending->at.mount ||
        scope->clip_at.sequence != pending->at.sequence ||
        sd64_compare(&scope->clip.entry.key, &pending->source.entry.key) ||
        scope->clip.entry.target != pending->source.entry.target ||
        scope->clip.revision != pending->source.revision ||
        scope->clip.bytes != pending->source.bytes) {
        return false;
    }
    if (!queue->cross_clip.active) {
        return true;
    }
    return queue->cross_clip.slot == 0 &&
           queue->cross_clip.op == scope->clip_op &&
           queue->cross_clip.row.entry.kind == scope->clip.entry.kind &&
           queue->cross_clip.at.mount == pending->at.mount &&
           queue->cross_clip.at.sequence == pending->at.sequence &&
           queue->cross_clip.ordinal == scope->clip_ordinal &&
           !sd64_compare(&queue->cross_clip.row.entry.key,
                         &scope->clip.entry.key) &&
           queue->cross_clip.row.entry.target == scope->clip.entry.target &&
           queue->cross_clip.row.revision == scope->clip.revision &&
           queue->cross_clip.row.bytes == scope->clip.bytes;
}

/* Park only validated, unstarted requests in the same profile. The copied
 * command keeps its original snapshot: a remount invalidates that command,
 * even if the directory itself can be rebound. Live cursors never park. */
static inline bool explorer_parkable_peer(struct ex112_queue *queue,
                                          struct ex112_queue *owner,
                                          const struct ex178_move_plan *plan)
{
    if (queue == owner || !queue->scope.active || queue->state != 1 ||
        queue->scope.fs != owner->scope.fs ||
        queue->scope.owner.session != plan->owner.session ||
        ex133_context_owns_cursor(queue)) {
        return false;
    }

    struct ex178_move_plan pending;
    return ex178_queue_plan(queue, queue->id, &pending) == PO64_OK &&
           pending.at.mount == plan->at.mount &&
           pending.at.sequence == plan->at.sequence &&
           explorer_peer_clip_matches(queue, &pending, false);
}

/* An idle clipboard mark owns no running transaction. It can be suspended
 * for the exact source of this move, but never for a different file or
 * volume. Keep the original ticket bytes until the outcome is known. */
static inline bool explorer_parkable_idle_clip(
    const struct ex112_queue *queue, const struct ex112_queue *owner,
    const struct ex178_move_plan *plan)
{
    const struct ex111_scope *scope = &queue->scope;
    return queue != owner && scope->active && !queue->state &&
           !queue->id && !queue->op && !queue->volume_selected &&
           !queue->search_poll && !queue->preview_token &&
           !queue->tree.active && !ex133_context_owns_cursor(queue) &&
           scope->fs == owner->scope.fs &&
           scope->owner.session == plan->owner.session &&
           ex111_authorized(scope, scope->owner.pid, scope->owner.handle,
                            scope->owner.root) &&
           scope->snapshot.mount == plan->at.mount &&
           scope->snapshot.sequence == plan->at.sequence &&
           scope->clip_op && explorer_peer_clip_matches(queue, plan, true);
}

static inline bool explorer_context_parked(const struct ex133_context *entry)
{
    return entry->parked_request || entry->parked_clip_operation ||
           entry->parked_cross_clip;
}

/* The supervisor serializes this whole call. No queue pumping, application
 * execution or context-list changes may occur inside the handler. */
static inline enum po64_status explorer_dispatch_context_move(
    void *opaque, const struct ex178_move_plan *plan)
{
    struct explorer_move_handoff *handoff = opaque;
    if (!handoff || !handoff->handler || !handoff->context || !plan) {
        return PO64_INVALID;
    }

    struct ex133_contexts *contexts = handoff->contexts;
    struct ex112_queue *owner = ex133_context_find(
        contexts, plan->owner.pid, plan->owner.handle, plan->owner.root);
    if (!owner || owner->state || !owner->id ||
        owner->scope.owner.session != plan->owner.session) {
        return PO64_DENIED;
    }

    for (struct ex133_context *entry = contexts->head; entry;
         entry = entry->next) {
        if (explorer_context_parked(entry)) {
            return PO64_BUSY;
        }
    }

    for (struct ex133_context *entry = contexts->head; entry;
         entry = entry->next) {
        struct ex112_queue *queue = entry->queue;
        if (explorer_parkable_peer(queue, owner, plan) ||
            explorer_parkable_idle_clip(queue, owner, plan)) {
            entry->parked_request = queue->id;
            entry->parked_clip_operation = queue->scope.clip_op;
            entry->parked_cross_clip = queue->cross_clip.active;
            queue->scope.clip_op = 0;
            queue->cross_clip.active = false;
            queue->state = 0;
        }
    }

    enum po64_status status = handoff->handler(handoff->context, plan);

    for (struct ex133_context *entry = contexts->head; entry;
         entry = entry->next) {
        if (!explorer_context_parked(entry)) {
            continue;
        }
        struct ex112_queue *queue = entry->queue;
        const bool pending = entry->parked_request != 0;
        if (queue->id == entry->parked_request && !queue->state &&
            queue->op == (pending ? 5u : 0u)) {
            /* Restore the exact ticket only if the protected operation
             * left its original snapshot available. Otherwise the pending
             * packet must fail stale, not acquire fresh authority. */
            if (status != PO64_UNCERTAIN &&
                po64_snapshot_available(queue->scope.fs, plan->at)) {
                queue->scope.clip_op = entry->parked_clip_operation;
                queue->cross_clip.active = entry->parked_cross_clip;
            } else {
                queue->scope.clip = (struct po64_row){0};
                queue->scope.clip_at = (struct po64_snapshot){0};
                queue->scope.clip_ordinal = 0;
                queue->scope.clip_op = 0;
                queue->cross_clip.active = false;
            }
            if (pending) {
                queue->state = 1;
            }
        } else {
            /* Never resurrect a replaced request or overwrite a receipt. */
            status = PO64_UNCERTAIN;
        }
        entry->parked_request = 0;
        entry->parked_clip_operation = 0;
        entry->parked_cross_clip = false;
    }
    return status;
}

/* One bounded successful step per call, rotating after progress. A busy
 * unrelated volume must not prevent a queue on an independent mount running.
 * Cursor owners are serviced first, even when their volume is busy. */
static inline bool explorer_context_pump_history_mode(
    struct ex133_contexts *contexts, bool cursor_only,
    explorer_tracked_move_handler handler,
    explorer_history_barrier_handler barrier, void *context, bool retain_files)
{
    if (!contexts || !contexts->head) {
        return false;
    }
    struct ex133_context *start =
        contexts->last && contexts->last->next ?
        contexts->last->next : contexts->head;
    struct explorer_move_handoff handoff = {contexts, handler, context};
    struct ex133_context *entry = start;
    do {
        struct ex112_queue *queue = entry->queue;
        const bool cursor = ex133_context_owns_cursor(queue);
        if (queue->state == 1 && (cursor_only ? cursor : !cursor) &&
            (cursor || !queue->scope.active || !queue->scope.fs->busy) &&
            (retain_files ? explorer_pump_with_reverse : explorer_pump_with_history)(
                queue, cursor || !handler ? 0 : explorer_dispatch_context_move,
                &handoff, cursor ? 0 : barrier, context)) {
            contexts->last = entry;
            return true;
        }
        entry = entry->next ? entry->next : contexts->head;
    } while (entry != start);
    return false;
}

static inline bool explorer_context_pump_with_history(
    struct ex133_contexts *contexts, bool cursor_only,
    explorer_tracked_move_handler handler,
    explorer_history_barrier_handler barrier, void *context)
{
    return explorer_context_pump_history_mode(contexts, cursor_only, handler,
                                               barrier, context, false);
}

static inline bool explorer_context_pump_with_reverse(
    struct ex133_contexts *contexts, bool cursor_only,
    explorer_tracked_move_handler handler,
    explorer_history_barrier_handler barrier, void *context)
{
    return explorer_context_pump_history_mode(contexts, cursor_only, handler,
                                               barrier, context, true);
}

static inline bool explorer_context_pump(
    struct ex133_contexts *contexts, bool cursor_only,
    explorer_tracked_move_handler handler, void *context)
{
    return explorer_context_pump_with_history(
        contexts, cursor_only, handler, 0, context);
}

/* Existing installed callers keep their original worker until the
 * complete history policy and competing-request admission are ready. */
static inline bool ex133_context_pump(struct ex133_contexts *contexts,
                                      bool cursor_only)
{
    return explorer_context_pump(contexts, cursor_only, 0, 0);
}
/* Reconcile every registered queue, not merely the primary window. A live
 * inactive session is not equivalent to a terminated process. This only
 * discards queue state; storage stays pinned until external users drain. */
static inline bool ex133_context_any_scope(const struct ex133_contexts *c){
 if(c)for(struct ex133_context *p=c->head;p;p=p->next)if(p->queue->scope.active)return true;
 return false;
}
static inline void ex133_context_reconcile(struct ex133_contexts *c,const struct usr_runtime *u){
 if(!c)return;
 for(struct ex133_context *n=c->head;n;n=n->next){
  struct ex112_queue *q=n->queue;if(!q->scope.active)continue;
  struct nf85_owner o=q->scope.owner;struct pr_entry p;
  const struct usr_session *session=u?usr_find(u,o.session):0;
  if(!u||!u->processes||q->scope.users!=u||!pr_copy(u->processes,o.pid,&p)||!pr_is_live(u->processes,o.pid)||
     p.scheduler_handle!=o.handle||p.page_root!=o.root||!session||session->state==USR_CLOSED||
     (q->volume_count<=1&&!q->state&&(!q->scope.fs->active||q->scope.fs->mount_id!=q->scope.snapshot.mount)))ex112_discard(q);
 }
}
static inline size_t ex133_context_active_count(const struct ex133_contexts *c){
 size_t n=0;if(c)for(struct ex133_context *p=c->head;p;p=p->next)if(p->queue->scope.active)++n;return n;
}
static inline bool ex133_context_busy(const struct ex133_contexts *c){
 if(c)for(struct ex133_context *p=c->head;p;p=p->next){
  const struct ex112_queue *q=p->queue;
  if(q->state||q->preview_token||ex133_context_owns_cursor(q)||q->search_poll)return true;
 }
 return false;
}
/* Capture the current directory identity after a sibling commits. Never
 * change the client's observed snapshot or refresh its file capabilities.
 * ex132_capture re-proves root membership and the complete route. */
static inline enum po64_status ex133_context_capture(struct ex112_queue *q,struct ex132_park *p){
 enum po64_status rc=ex132_capture(q,p);if(rc!=PO64_STALE||!q||!q->scope.active)return rc;
 struct po64_snapshot old=q->scope.snapshot,now;
 rc=po64_snapshot(q->scope.fs,&now);if(rc!=PO64_OK)return rc;
 if(now.mount!=old.mount||now.sequence<old.sequence)return PO64_STALE;
 q->scope.snapshot=now;rc=ex132_capture(q,p);q->scope.snapshot=old;return rc;
}
/* A sibling may have saved the shared preference file. Resume the exact
 * directory, but invalidate the old preference writer if its revision is
 * stale; the application must reload preferences before another save. */
static inline enum po64_status ex133_context_restore(struct ex112_queue *q,const struct ex132_park *p){
 enum po64_status rc=ex132_restore(q,p);
 if(rc!=PO64_STALE||!p||!p->state_loaded)return rc;
 struct ex132_park clean=*p;clean.state_loaded=false;clean.state_id=clean.state_revision=0;
 return ex132_restore(q,&clean);
}
/* Only after external borrowers are drained and the existing queue has
 * finished its own trusted discard. Never free a live cursor or receipt. */
static inline bool ex133_context_detach(struct ex133_contexts *c,struct ex133_context *n){
 if(!c||!n||!n->queue||n->parked_request||
    n->parked_clip_operation||n->parked_cross_clip)return false;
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
struct ex133_context_bank;
struct ex133_catalog {
 struct ex133_context_bank *bank;
 struct pm132_lease leases[2]; /* old/new during a catalog move only */
 size_t bytes[2];
};
struct ex133_context_storage {
 struct ex133_context node;struct ex112_queue queue;struct ex133_catalog catalog;
 /* A supervisor copy of the exact lease; release copies it to the stack
  * before the allocation is scrubbed. The bank holds the authority. */
 struct pm132_lease allocation;
};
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
 if(!s||s->catalog.leases[0].generation||s->catalog.leases[1].generation||s->node.queue||s->node.next||explorer_context_parked(&s->node)||s->queue.scope.active||s->queue.state||s->queue.volume_count||s->queue.volume_heap||s->queue.preview_token||ex133_context_owns_cursor(&s->queue))return false;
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
 uint32_t owner,fixed_pages;
};
static inline bool ex133_context_bank_audit(const struct ex133_context_bank *b){
 if(!b||!b->owner||b->capacity>SIZE_MAX/sizeof *b->leases||
    !pm132_owner_matches_table(b->records.pool,b->owner,&b->records,b->leases,b->capacity))return false;
 for(size_t i=0;i<b->capacity;i++)if(b->leases[i].generation&&b->fixed_pages&&b->leases[i].pages!=b->fixed_pages)return false;
 return true;
}
static inline bool ex133_bank_start(struct ex133_context_bank *b,struct pm132 *pool,uint32_t owner,uint32_t metadata,uint32_t fixed_pages){
 if(!b||b->owner||b->leases||b->capacity||!owner||!metadata||owner==metadata||!pm132_owner_matches(pool,owner,0,0)||
    !pm132_table_start_shared(&b->records,pool,metadata))return false;
 b->owner=owner;b->fixed_pages=fixed_pages;return ex133_context_bank_audit(b);
}
static inline bool ex133_context_bank_start(struct ex133_context_bank *b,struct pm132 *pool,uint32_t owner,uint32_t metadata){
 return ex133_bank_start(b,pool,owner,metadata,EX133_CONTEXT_PAGES);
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
 if(!b||b->fixed_pages!=EX133_CONTEXT_PAGES||!out||out->generation||out->pa||out->owner||out->pages||!ex133_context_bank_audit(b))return 0;
 size_t i=0;while(i<b->capacity&&b->leases[i].generation)++i;
 if(i==b->capacity&&!ex133_context_bank_grow(b))return 0;
 struct ex133_context_storage *s=ex133_context_storage_acquire(b->records.pool,b->owner,out);
 if(!s){(void)ex133_context_bank_reclaim(b);return 0;}
 b->leases[i]=*out;return s;
}
static inline bool ex133_context_bank_release(struct ex133_context_bank *b,struct pm132_lease *lease){
 if(!b||b->fixed_pages!=EX133_CONTEXT_PAGES||!lease||!lease->generation||!ex133_context_bank_audit(b))return false;
 size_t i=0;for(;i<b->capacity;i++){
  struct pm132_lease l=b->leases[i];
  if(l.pa==lease->pa&&l.generation==lease->generation&&l.owner==lease->owner&&l.pages==lease->pages)break;
 }
 if(i==b->capacity||!ex133_context_storage_release(b->records.pool,b->owner,lease))return false;
 b->leases[i]=(struct pm132_lease){0};return ex133_context_bank_reclaim(b)&&ex133_context_bank_audit(b);
}
/* Each queue owns one catalog; old and new allocations coexist only while
 * the existing Explorer catalog growth code copies the entries. Exact
 * receipts are also registered under a separate shared pool owner. */
static inline void *ex133_catalog_pointer(const struct ex133_context_bank *b,struct pm132_lease l){
 if(!b||l.owner!=b->owner||!pm132_live(b->records.pool,l))return 0;
 const struct pm132 *p=b->records.pool;
 for(size_t i=0;i<p->count;i++){
  const struct pm132_region *r=&p->regions[i];
  if(l.pa>=r->pa&&(l.pa-r->pa)/BOOT_MEMORY_PAGE<r->pages)return (uint8_t*)r->mapping+(size_t)(l.pa-r->pa);
 }
 return 0;
}
static inline void *ex133_catalog_allocate(void *ctx,size_t n){
 struct ex133_catalog *c=ctx;struct ex133_context_bank *b=c?c->bank:0;
 if(!b||b->fixed_pages||!n||!ex133_context_bank_audit(b))return 0;
 uint64_t pages=(n-1)/BOOT_MEMORY_PAGE+1;if(pages>UINT32_MAX)return 0;
 unsigned slot=0;while(slot<2&&c->leases[slot].generation)++slot;if(slot==2)return 0;
 size_t i=0;while(i<b->capacity&&b->leases[i].generation)++i;
 if(i==b->capacity&&!ex133_context_bank_grow(b))return 0;
 struct pm132_lease l={0};
 if(!pm132_acquire(b->records.pool,b->owner,(uint32_t)pages,&l)){(void)ex133_context_bank_reclaim(b);return 0;}
 void *p=ex133_catalog_pointer(b,l);
 if(!p){(void)pm132_release(b->records.pool,b->owner,l);(void)ex133_context_bank_reclaim(b);return 0;}
 b->leases[i]=c->leases[slot]=l;c->bytes[slot]=n;return p;
}
static inline bool ex133_catalog_release_exact(struct ex133_catalog *c,void *p,size_t n){
 struct ex133_context_bank *b=c?c->bank:0;
 if(!b||b->fixed_pages||!p||!n||!ex133_context_bank_audit(b))return false;
 for(unsigned slot=0;slot<2;slot++)if(c->bytes[slot]==n&&ex133_catalog_pointer(b,c->leases[slot])==p){
  struct pm132_lease l=c->leases[slot];size_t i=0;
  for(;i<b->capacity;i++)if(b->leases[i].pa==l.pa&&b->leases[i].generation==l.generation&&b->leases[i].owner==l.owner&&b->leases[i].pages==l.pages)break;
  if(i==b->capacity||!pm132_release(b->records.pool,b->owner,l))return false;
  b->leases[i]=c->leases[slot]=(struct pm132_lease){0};c->bytes[slot]=0;
  return ex133_context_bank_reclaim(b)&&ex133_context_bank_audit(b);
 }
 return false;
}
/* Preserve in-place growth when adjacent physical pages are available;
 * otherwise the existing caller may allocate/copy/release. */
static inline bool ex133_catalog_resize(void *ctx,void *p,size_t old,size_t n){
 struct ex133_catalog *c=ctx;struct ex133_context_bank *b=c?c->bank:0;
 if(!b||b->fixed_pages||!p||!old||!n||!ex133_context_bank_audit(b))return false;
 size_t pages=(n-1)/BOOT_MEMORY_PAGE+1;if(pages>UINT32_MAX||pages>SIZE_MAX/BOOT_MEMORY_PAGE)return false;
 for(unsigned slot=0;slot<2;slot++)if(c->bytes[slot]==old&&ex133_catalog_pointer(b,c->leases[slot])==p){
  struct pm132_lease l=c->leases[slot];size_t i=0;
  for(;i<b->capacity;i++)if(b->leases[i].pa==l.pa&&b->leases[i].generation==l.generation&&b->leases[i].owner==l.owner&&b->leases[i].pages==l.pages)break;
  if(i==b->capacity||!pm132_resize(b->records.pool,b->owner,&l,(uint32_t)pages))return false;
  size_t lo=n<old?n:old,hi=n<old?pages*BOOT_MEMORY_PAGE:n;
  volatile uint8_t *bytes=p;for(size_t k=lo;k<hi;k++)bytes[k]=0;
  b->leases[i]=c->leases[slot]=l;c->bytes[slot]=n;return true;
 }
 return false;
}
/* Caller provides the trusted failure policy for the void release callback. */
static inline bool ex133_catalog_bind(struct ex133_context_storage *s,struct ex133_context_bank *b,void *(*allocate)(void *,size_t),void (*release)(void *,void *,size_t),bool (*resize)(void *,void *,size_t,size_t)){
 if(!s||!b||b->fixed_pages||s->catalog.bank||!allocate||!release||!ex133_context_bank_audit(b))return false;
 if(ex132_set_volume_allocator(&s->queue,(struct bs_allocator){&s->catalog,allocate,release,resize})!=PO64_OK)return false;
 s->catalog.bank=b;return true;
}
#endif
