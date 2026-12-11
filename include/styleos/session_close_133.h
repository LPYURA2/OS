#ifndef STYLEOS_SESSION_CLOSE_133_H
#define STYLEOS_SESSION_CLOSE_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Supervisor-owned tickets. No process can publish its own retirement. */
struct lc133_owner { uint32_t pid; uint64_t generation,root; bool retired,queried,saved; };
enum lc133_action { LC133_LOGOUT=2, LC133_RESTART=3, LC133_SWITCH=4, LC133_POWEROFF=5 };
struct lc133_pending { struct lc133_owner *owners; size_t count,remaining; uint32_t session,next_pid; uint64_t epoch; bool failed; enum lc133_action action; uint64_t request; };
static inline bool lc133_action_valid(unsigned action){return action>=LC133_LOGOUT&&action<=LC133_POWEROFF;}
enum lc133_result { LC133_NONE, LC133_WAIT, LC133_READY, LC133_CANCEL };
enum lc133_reply { LC133_OK, LC133_INVALID, LC133_STALE };
enum { LC133_SAVED=1, LC133_DECLINE=2 };
/* Called only at the serialized, authenticated trap boundary. No user
 * pointer or caller-supplied process identity. Query opts in to explicit
 * acknowledgement for this request; legacy clients retain ordinary exit. */
static inline enum lc133_reply lc133_reply_close(struct lc133_pending *p,uint32_t pid,uint64_t gen,uint64_t root,uint64_t request,uint64_t decision,uint64_t *value){
 if(!value)return LC133_INVALID;
 *value=0;
 if((!request&&decision)||(request&&decision!=LC133_SAVED&&decision!=LC133_DECLINE))return LC133_INVALID;
 if(!p->owners||!p->request||p->failed)return LC133_STALE;
 for(size_t i=0;i<p->count;i++){
  struct lc133_owner *o=&p->owners[i];if(o->pid!=pid)continue;
  if(o->retired||o->generation!=gen||o->root!=root)return LC133_STALE;
  if(!request){o->queried=true;*value=p->request;return LC133_OK;}
  if(request!=p->request||!o->queried||o->saved)return LC133_STALE;
  if(decision==LC133_DECLINE)p->failed=true;else o->saved=true;
  return LC133_OK;
 }
 return LC133_STALE;
}
static inline void lc133_retired(struct lc133_pending *p,uint32_t pid,uint64_t gen,uint64_t root,bool normal){
 if(!p->owners)return;
 for(size_t i=0;i<p->count;i++){
  struct lc133_owner *o=&p->owners[i];if(o->pid!=pid)continue;
  if(o->retired||o->generation!=gen||o->root!=root||!normal||(o->queried&&!o->saved)||!p->remaining)p->failed=true;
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
