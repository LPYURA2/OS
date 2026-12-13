#ifndef STYLEOS_SPACE_MEMBERSHIP_133_H
#define STYLEOS_SPACE_MEMBERSHIP_133_H
#include <styleos/style_space_live_133.h>
#include <styleos/style_space_catalog_133.h>
/* Live ownership is deliberately not persisted. A catalog object and an
 * authenticated session identify a group; only exact window lifetimes may
 * belong to it. Lock preserves live membership, not selection authority. */
struct sp133_visibility {
 struct nwc_task *saved;
 size_t count,capacity;
 uint64_t object,account,profile;
 uint32_t session;
};
struct sp133_member_group {
 struct sp133_member_group *next;
 uint64_t object,account,profile;
 uint32_t session;
 struct nwc_task *items;
 size_t count,capacity;
 bool closing;
 struct sp133_visibility visibility;
};
static inline bool sp133_member_bound(const struct sp133_member_group *g,const struct sp133_catalog_binding *b,uint64_t object){
 return g&&b&&object&&g->object==object&&g->account==b->account&&g->profile==b->profile&&g->session==b->session;
}
static inline bool sp133_member_contains(const struct sp133_member_group *g,const struct nwc_task *t){
 if(!g||!t||g->count>g->capacity)return false;
 for(size_t i=0;i<g->count;i++)if(sp133_same_owner(&g->items[i],t))return true;
 return false;
}
/* Caller runs on supervisor safe root. Closed sessions and dead/reused
 * windows are discarded; inaccessible locked/other sessions are untouched. */
static inline void sp133_member_refresh(const struct nwc_service *n,struct sp133_member_group *g){
 if(!n||!n->ready||!n->sessions||!n->sessions->ready||!g||g->count>g->capacity)return;
 const struct usr_session *u=usr_find(n->sessions,g->session);
 if(!u||u->state==USR_CLOSED||u->account_id!=g->account){g->count=0;return;}
 if(u->state!=USR_ACTIVE||n->sessions->selected_session!=g->session)return;
 size_t used=0;
 for(size_t i=0;i<g->count;i++){struct nwc_task t;
  if(nwc_task_lookup(n,g->items[i].window_id,&t)&&sp133_same_owner(&g->items[i],&t))g->items[used++]=t;
 }g->count=used;
}
static inline enum po64_status sp133_member_activate(struct nwc_service *n,struct sp133_member_group *g,const struct sp133_catalog_binding *b,uint64_t object,uint32_t *focus){
 if(!focus||!sp133_member_bound(g,b,object))return PO64_DENIED;
 if(!n||!n->sessions||n->sessions->selected_session!=b->session||n->sessions->selection_epoch!=b->epoch)return PO64_STALE;
 const struct usr_session *u=usr_find(n->sessions,b->session);
 if(!u||u->state!=USR_ACTIVE||u->account_id!=b->account)return PO64_DENIED;
 sp133_member_refresh(n,g);if(!g->count)return PO64_END;
 if(g->closing)return PO64_BUSY;
 /* Prefer the topmost still-live member. If all are minimized, reveal only
  * one; unrelated windows and their process state are never modified. */
 size_t i=g->count;
 while(i&&g->items[i-1].minimized)--i;
 if(!i){i=g->count;if(nwc_task_set_minimized(n,&g->items[i-1],false)!=NWC_OK)return PO64_STALE;g->items[i-1].minimized=false;}
 *focus=g->items[i-1].window_id;return PO64_OK;
}
/* Provisional background transition. The caller owns separate, growable
 * snapshot storage; no process state, persisted snapshot or input is changed.
 * Restore only the same exact group and preserve each original minimized bit.
 * Caller serializes the action and must reconcile focus/taskbar separately. */
static inline enum po64_status sp133_member_visibility(struct nwc_service *n,const struct sp133_member_group *g,
 const struct sp133_catalog_binding *b,uint64_t object,struct sp133_visibility *v,bool hide){
 if(!sp133_member_bound(g,b,object))return PO64_DENIED;
 if(!n||!n->sessions||n->sessions->selected_session!=b->session||n->sessions->selection_epoch!=b->epoch)return PO64_STALE;
 const struct usr_session *u=usr_find(n->sessions,b->session);
 if(!u||u->state!=USR_ACTIVE||u->account_id!=b->account)return PO64_DENIED;
 if(!v||!v->saved||v->saved==g->items||!g->items||!g->count||g->count>g->capacity||g->count>v->capacity)return PO64_INVALID;
 if(g->closing||(hide&&v->count))return PO64_BUSY;
 if(!hide&&(v->count!=g->count||v->object!=object||v->account!=b->account||v->profile!=b->profile||v->session!=b->session))return PO64_STALE;
 /* Validate every member before changing any window. No stale or foreign
  * token, duplicate, or intervening manual reveal can authorize a change. */
 for(size_t i=0;i<g->count;i++){
  struct nwc_task live;
  if(!nwc_task_lookup(n,g->items[i].window_id,&live)||!sp133_same_owner(&g->items[i],&live))return PO64_STALE;
  for(size_t j=0;j<i;j++)if(g->items[j].window_id==live.window_id)return PO64_INVALID;
  if(hide)v->saved[i]=live;
  else if(!sp133_same_owner(&v->saved[i],&live)||!live.minimized)return PO64_STALE;
 }
 size_t done=0;
 for(;done<g->count;done++){
  struct nwc_task t=v->saved[done];if(!hide)t.minimized=true;
  bool target=hide||v->saved[done].minimized;
  if(t.minimized!=target&&nwc_task_set_minimized(n,&t,target)!=NWC_OK)break;
 }
 if(done!=g->count){
  bool restored=true;
  while(done){struct nwc_task t=v->saved[--done];
   if(t.minimized)continue;
   t.minimized=hide;
   if(nwc_task_set_minimized(n,&t,!hide)!=NWC_OK)restored=false;
  }
  if(!restored&&hide){v->count=g->count;v->object=object;v->account=b->account;v->profile=b->profile;v->session=b->session;}
  return restored?PO64_STALE:PO64_UNCERTAIN;
 }
 if(hide){v->count=g->count;v->object=object;v->account=b->account;v->profile=b->profile;v->session=b->session;}
 else{v->count=0;v->object=v->account=v->profile=0;v->session=0;}
 return PO64_OK;
}
/* Match surviving exact lifetimes in their original order. A manual reveal
 * activates the group and keeps that revealed window visible. Never hide a
 * window during resume. Retired members cannot be mistaken for replacements. */
static inline enum po64_status sp133_background_resume(struct nwc_service *n,struct sp133_member_group *g,
 const struct sp133_catalog_binding *b,bool force,uint32_t *focus){
 if(!g||!focus||!sp133_member_bound(g,b,g->object))return PO64_DENIED;
 if(!n||!n->sessions||n->sessions->selected_session!=b->session||n->sessions->selection_epoch!=b->epoch)return PO64_STALE;
 const struct usr_session *u=usr_find(n->sessions,b->session);
 if(!u||u->state!=USR_ACTIVE||u->account_id!=b->account)return PO64_DENIED;
 struct sp133_visibility *v=&g->visibility;
 if(g->closing||!g->count||!v->count||!v->saved||v->saved==g->items||g->count>g->capacity||v->count>v->capacity||
    v->object!=g->object||v->account!=b->account||v->profile!=b->profile||v->session!=b->session)return PO64_STALE;
 size_t j=0;bool reveal=force;
 for(size_t i=0;i<g->count;i++){
  struct nwc_task live;
  if(!nwc_task_lookup(n,g->items[i].window_id,&live)||!sp133_same_owner(&g->items[i],&live))return PO64_STALE;
  while(j<v->count&&!sp133_same_owner(&v->saved[j],&live))++j;
  if(j==v->count)return PO64_STALE;
  ++j;if(!live.minimized)reveal=true;
 }
 if(!reveal){*focus=0;return PO64_OK;}
 j=0;uint32_t target=0;
 for(size_t i=0;i<g->count;i++){
  struct nwc_task live;
  if(!nwc_task_lookup(n,g->items[i].window_id,&live)||!sp133_same_owner(&g->items[i],&live))return PO64_UNCERTAIN;
  while(j<v->count&&!sp133_same_owner(&v->saved[j],&live))++j;
  if(j==v->count)return PO64_UNCERTAIN;
  if(live.minimized&&!v->saved[j].minimized){if(nwc_task_set_minimized(n,&live,false)!=NWC_OK)return PO64_UNCERTAIN;live.minimized=false;}
  if(!live.minimized)target=live.window_id;
  ++j;g->items[i]=live;
 }
 v->count=0;v->object=v->account=v->profile=0;v->session=0;*focus=target;return PO64_OK;
}
/* The durable snapshot describes the workspace before visibility hiding,
 * not a set of windows which merely happen to be minimized by the shell. */
static inline bool sp133_background_capture_flags(const struct sp133_member_group *g,const uint32_t *order,
 struct sp133_capture_window *windows,size_t count){
 const struct sp133_visibility *v=&g->visibility;
 if(!v->count)return true;
 if(!order||!windows||count!=g->count||v->count>v->capacity||!v->saved)return false;
 for(size_t i=0;i<count;i++){
  const struct nwc_task *member=0,*prior=0;
  for(size_t j=0;j<g->count;j++)if(g->items[j].window_id==order[i]){member=&g->items[j];break;}
  if(!member)return false;
  for(size_t j=0;j<v->count;j++)if(sp133_same_owner(member,&v->saved[j])){prior=&v->saved[j];break;}
  if(!prior)return false;
  windows[i].flags&=~(SP133_MINIMIZED|SP133_FOCUSED);
  if(prior->minimized)windows[i].flags|=SP133_MINIMIZED;
 }
 return true;
}
/* Only exact, still-live members may receive a cooperative close request.
 * This function MUST be called after durable save and scope restoration.
 * A partial submission is reported as uncertain, never as completed. */
static inline enum po64_status sp133_member_request_close(struct nwc_service *n,struct sp133_member_group *g,const struct sp133_catalog_binding *b,uint64_t object){
 if(!sp133_member_bound(g,b,object))return PO64_DENIED;
 if(!n||!n->sessions||n->sessions->selected_session!=b->session||n->sessions->selection_epoch!=b->epoch)return PO64_STALE;
 const struct usr_session *u=usr_find(n->sessions,b->session);
 if(!u||u->state!=USR_ACTIVE||u->account_id!=b->account)return PO64_DENIED;
 if(g->closing||!g->count||g->count>g->capacity)return PO64_BUSY;
 for(size_t i=0;i<g->count;i++){struct nwc_task live;
  if(!nwc_task_lookup(n,g->items[i].window_id,&live)||!sp133_same_owner(&g->items[i],&live))return PO64_STALE;
  for(size_t j=0;j<i;j++)if(g->items[j].pid==live.pid)return PO64_DENIED;
 }
 size_t accepted=0;
 for(size_t i=0;i<g->count;i++){const struct nwc_task *t=&g->items[i];
  if(nwc_request_close_owner(n,b->session,t->pid,t->generation,t->root)==NWC_OK)accepted++;
 }
 g->closing=accepted!=0;
 return accepted==g->count?PO64_OK:accepted?PO64_UNCERTAIN:PO64_BUSY;
}
#endif
