#ifndef STYLEOS_STYLE_SPACE_LIVE_133_H
#define STYLEOS_STYLE_SPACE_LIVE_133_H
#include <styleos/style_space_133.h>
#include <styleos/native_window_channel.h>
/* Trusted shell only. Both creation routes share one selection bound to the
 * active selection epoch. Caller owns disjoint, growable storage (no quota).
 * Tokens are transient and must never be serialized or exposed to apps. */
struct sp133_selection {
 uint32_t session;
 uint64_t epoch;
 struct nwc_task *items;
 size_t count,capacity;
};
static inline bool sp133_same_owner(const struct nwc_task *a,const struct nwc_task *b){
 return a->window_id==b->window_id&&a->pid==b->pid&&a->session_id==b->session_id&&
  a->generation==b->generation&&a->root==b->root;
}
static inline bool sp133_selection_current(const struct nwc_service *n,const struct sp133_selection *s){
 if(!n||!n->ready||!n->sessions||!s||!s->session||!s->epoch||s->count>s->capacity||
    (s->capacity&&!s->items)||s->session!=n->sessions->selected_session||s->epoch!=n->sessions->selection_epoch)return false;
 const struct usr_session *u=usr_find(n->sessions,s->session);
 return u&&u->state==USR_ACTIVE;
}
static inline enum po64_status sp133_selection_begin(const struct nwc_service *n,struct sp133_selection *s,struct nwc_task *items,size_t capacity){
 if(!n||!n->sessions||!s||(capacity&&!items)||capacity>SIZE_MAX/sizeof *items)return PO64_INVALID;
 struct sp133_selection v={.session=n->sessions->selected_session,.epoch=n->sessions->selection_epoch,.items=items,.capacity=capacity};
 if(!sp133_selection_current(n,&v))return PO64_DENIED;
 *s=v;return PO64_OK;
}
/* Caller can grow storage outside this operation. Old selection remains intact
 * on exhaustion. A minimized window is still eligible. */
static inline enum po64_status sp133_selection_toggle(const struct nwc_service *n,struct sp133_selection *s,const struct nwc_task *t){
 if(!t)return PO64_INVALID;
 if(!sp133_selection_current(n,s))return PO64_STALE;
 struct nwc_task live;
 if(!nwc_task_lookup(n,t->window_id,&live))return PO64_DENIED;
 if(!sp133_same_owner(t,&live))return PO64_STALE;
 for(size_t i=0;i<s->count;i++)if(s->items[i].window_id==live.window_id){
  if(!sp133_same_owner(&s->items[i],&live))return PO64_STALE;
  for(size_t j=i+1;j<s->count;j++)s->items[j-1]=s->items[j];
  --s->count;return PO64_OK;
 }
 if(s->count==s->capacity)return PO64_FULL;
 s->items[s->count++]=live;return PO64_OK;
}
/* Provider supplies canonical identity and immutable, versioned state only.
 * No fake state fallback: unsupported providers must refuse. The supervisor
 * supplies selected windows in actual back-to-front order, and actual focus.
 * Scratch output is provisional; publish only on OK. Neither UI route may
 * use click order as z-order. Caller serializes runtime/window changes and
 * owns all state buffers until sp133_capture_save completes. The provider
 * is read-only with respect to sessions, windows, selection and processes. */
struct sp133_live_state {const uint8_t *identity;size_t identity_bytes;uint64_t schema;const uint8_t *state;size_t state_bytes;};
typedef enum po64_status (*sp133_live_provider)(void *,const struct nwc_task *,struct sp133_live_state *);
static inline enum po64_status sp133_live_collect(const struct nwc_service *n,const struct sp133_selection *s,
 const uint32_t *order,size_t count,uint32_t focus,sp133_live_provider provider,void *context,struct sp133_capture_window *out,size_t capacity){
 if(!s||!provider||!count||count!=s->count||capacity<count||!order||!out||count>SIZE_MAX/sizeof *out)return PO64_INVALID;
 if(!sp133_selection_current(n,s))return PO64_STALE;
 /* Validate the whole selection before invoking any provider. */
 for(size_t i=0;i<count;i++){
  for(size_t j=0;j<i;j++)if(order[i]==order[j])return PO64_INVALID;
  const struct nwc_task *t=0;
  for(size_t j=0;j<count;j++)if(s->items[j].window_id==order[i]){t=&s->items[j];break;}
  if(!t)return PO64_INVALID;
  struct nwc_task live;if(!nwc_task_lookup(n,order[i],&live)||!sp133_same_owner(t,&live))return PO64_STALE;
  const struct ws_window *w=ws_find(n->windows,order[i]);
  if(!w||w->bounds.width<=0||w->bounds.height<=0||(focus==order[i]&&live.minimized))return PO64_INVALID;
 }
 for(size_t i=0;i<count;i++){
  const struct nwc_task *t=0;for(size_t j=0;j<count;j++)if(s->items[j].window_id==order[i]){t=&s->items[j];break;}
  struct nwc_task live;if(!sp133_selection_current(n,s)||!nwc_task_lookup(n,order[i],&live)||!sp133_same_owner(t,&live))return PO64_STALE;
  const struct ws_window *w=ws_find(n->windows,order[i]);if(!w)return PO64_STALE;
  struct ws_bounds b=w->bounds;struct sp133_live_state v={0};
  enum po64_status rc=provider(context,&live,&v);if(rc!=PO64_OK)return rc;
  if(!v.identity||!v.identity_bytes||(!v.schema&&v.state_bytes)||(v.state_bytes&&!v.state))return PO64_INVALID;
  if(!sp133_selection_current(n,s)||!nwc_task_lookup(n,order[i],&live)||!sp133_same_owner(t,&live))return PO64_STALE;
  w=ws_find(n->windows,order[i]);if(!w||w->bounds.x!=b.x||w->bounds.y!=b.y||w->bounds.width!=b.width||w->bounds.height!=b.height||(focus==order[i]&&live.minimized))return PO64_STALE;
  out[i]=(struct sp133_capture_window){.runtime=SP133_NATIVE,.flags=(live.minimized?SP133_MINIMIZED:0)|(focus==order[i]?SP133_FOCUSED:0),
   .x=b.x,.y=b.y,.width=b.width,.height=b.height,.identity=v.identity,.identity_bytes=v.identity_bytes,.schema=v.schema,.state=v.state,.state_bytes=v.state_bytes};
 }
 return PO64_OK;
}
#endif
