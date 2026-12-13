#ifndef STYLEOS_SPACE_MEMBERSHIP_133_H
#define STYLEOS_SPACE_MEMBERSHIP_133_H
#include <styleos/style_space_live_133.h>
#include <styleos/style_space_catalog_133.h>
/* Live ownership is deliberately not persisted. A catalog object and an
 * authenticated session identify a group; only exact window lifetimes may
 * belong to it. Lock preserves live membership, not selection authority. */
struct sp133_member_group {
 struct sp133_member_group *next;
 uint64_t object,account,profile;
 uint32_t session;
 struct nwc_task *items;
 size_t count,capacity;
 bool closing;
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
