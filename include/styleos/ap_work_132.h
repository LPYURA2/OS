#ifndef STYLEOS_AP_WORK_132_H
#define STYLEOS_AP_WORK_132_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
/* Single BSP publisher, one exact AP consumer per pinned supervisor mailbox.
 * Payload is immutable from release-publish through acquire-collect. The
 * caller owns argument lifetime; this API does not serialize shared brokers. */
enum ap132_work_state { AP132_IDLE=0, AP132_READY, AP132_RUNNING, AP132_DONE };
struct ap132_work_ticket { size_t lane; uint64_t serial,root; };
struct ap132_work { _Atomic unsigned state; uint64_t serial,root; size_t lane;
 void (*work)(size_t,void *); void *arg; };
static inline bool ap132_idle(const struct ap132_work *m){return m&&atomic_load_explicit(&m->state,memory_order_acquire)==AP132_IDLE;}
static inline bool ap132_same(const struct ap132_work *m,struct ap132_work_ticket t){return t.serial&&t.lane&&t.root&&m->serial==t.serial&&m->lane==t.lane&&m->root==t.root;}
static inline bool ap132_publish(struct ap132_work *m,size_t lane,uint64_t root,void (*work)(size_t,void *),void *arg,struct ap132_work_ticket *out){
 if(!m||!lane||!root||(root&4095)||!work||!arg||!out||!ap132_idle(m)||m->serial==UINT64_MAX)return false;
 m->lane=lane;m->root=root;m->work=work;m->arg=arg;++m->serial;
 *out=(struct ap132_work_ticket){lane,m->serial,root};
 atomic_store_explicit(&m->state,AP132_READY,memory_order_release);return true;
}
static inline bool ap132_claim(struct ap132_work *m,size_t lane,uint64_t root,struct ap132_work_ticket *out){
 if(!m||!out||atomic_load_explicit(&m->state,memory_order_acquire)!=AP132_READY||m->lane!=lane||m->root!=root||!m->serial||!m->work||!m->arg)return false;
 unsigned ready=AP132_READY;
 if(!atomic_compare_exchange_strong_explicit(&m->state,&ready,AP132_RUNNING,memory_order_acq_rel,memory_order_acquire))return false;
 *out=(struct ap132_work_ticket){lane,m->serial,root};return true;
}
static inline bool ap132_complete(struct ap132_work *m,struct ap132_work_ticket t){
 if(!m||atomic_load_explicit(&m->state,memory_order_acquire)!=AP132_RUNNING||!ap132_same(m,t))return false;
 atomic_store_explicit(&m->state,AP132_DONE,memory_order_release);return true;
}
static inline bool ap132_collect(struct ap132_work *m,struct ap132_work_ticket t){
 if(!m||atomic_load_explicit(&m->state,memory_order_acquire)!=AP132_DONE||!ap132_same(m,t))return false;
 m->lane=0;m->root=0;m->work=0;m->arg=0;
 atomic_store_explicit(&m->state,AP132_IDLE,memory_order_release);return true;
}
#endif
