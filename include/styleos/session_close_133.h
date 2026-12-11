#ifndef STYLEOS_SESSION_CLOSE_133_H
#define STYLEOS_SESSION_CLOSE_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Supervisor-owned tickets. No process can publish its own retirement. */
struct lc133_owner { uint32_t pid; uint64_t generation,root; bool retired; };
struct lc133_pending { struct lc133_owner *owners; size_t count,remaining; uint32_t session,next_pid; uint64_t epoch; bool failed; };
enum lc133_result { LC133_NONE, LC133_WAIT, LC133_READY, LC133_CANCEL };
static inline void lc133_retired(struct lc133_pending *p,uint32_t pid,uint64_t gen,uint64_t root,bool normal){
 if(!p->owners)return;
 for(size_t i=0;i<p->count;i++){
  struct lc133_owner *o=&p->owners[i];if(o->pid!=pid)continue;
  if(o->retired||o->generation!=gen||o->root!=root||!normal||!p->remaining)p->failed=true;
  else{o->retired=true;--p->remaining;}
  return;
 }
}
static inline enum lc133_result lc133_poll(const struct lc133_pending *p,uint32_t session,uint64_t epoch,uint32_t next_pid){
 if(!p->owners)return LC133_NONE;
 if(p->failed||session!=p->session||epoch!=p->epoch||next_pid!=p->next_pid)return LC133_CANCEL;
 return p->remaining?LC133_WAIT:LC133_READY;
}
#endif
