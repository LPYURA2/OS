#ifndef STYLEOS_SESSION_CLOSE_133_H
#define STYLEOS_SESSION_CLOSE_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Supervisor-owned tickets. No process can publish its own retirement. */
struct lc133_owner { uint32_t pid; uint64_t generation,root; bool retired; };
enum lc133_action { LC133_LOGOUT=2, LC133_RESTART=3, LC133_SWITCH=4, LC133_POWEROFF=5 };
struct lc133_pending { struct lc133_owner *owners; size_t count,remaining; uint32_t session,next_pid; uint64_t epoch; bool failed; enum lc133_action action; };
static inline bool lc133_action_valid(unsigned action){return action>=LC133_LOGOUT&&action<=LC133_POWEROFF;}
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
 if(p->failed||!lc133_action_valid(p->action)||session!=p->session||epoch!=p->epoch||next_pid!=p->next_pid)return LC133_CANCEL;
 return p->remaining?LC133_WAIT:LC133_READY;
}
static inline unsigned lc133_resume_action(const struct lc133_pending *p,enum lc133_result result){
 return p->owners&&!p->failed&&!p->remaining&&result==LC133_READY&&lc133_action_valid(p->action)?p->action:0;
}
#endif
