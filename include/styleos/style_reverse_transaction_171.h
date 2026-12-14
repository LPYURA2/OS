#ifndef STYLEOS_STYLE_REVERSE_TRANSACTION_171_H
#define STYLEOS_STYLE_REVERSE_TRANSACTION_171_H
#include <styleos/style_reverse_store_170.h>
/* Serialized supervisor only, on exclusive unrestricted mount with ALL
 * application brokers parked. No automatic replay, no application entry,
 * no mount widening. Stable volume admission still belongs to caller.
 * Exact operation provider only, NOT global latest-history policy. */
static __attribute__((noinline,unused)) enum po64_status rev171_position(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,uint64_t hi,uint64_t lo,enum rev169_position *out){
 if(!out||!rev169_valid(r)||(r->phase==REV169_BARRIER||r->phase==REV169_CLEAR||r->phase==REV169_EXPIRE))return PO64_INVALID;
 if(hi!=r->volume_hi||lo!=r->volume_lo)return PO64_STALE;
 enum po64_status rc=rev170_authorize(fs,u,at,r);if(rc!=PO64_OK)return rc;
 struct po132_route route;
 rc=po132_directory_route(fs,at,r->profile,r->before.parent,0,&route);if(rc!=PO64_OK)return rc;
 rc=po132_directory_route(fs,at,r->profile,r->after.parent,0,&route);
 if(rc==PO64_DENIED){
  struct sd64_key retained;
  rc=reverse_retained_key(fs,&at,r->account,r->profile,r->id,false,&retained);
  if(rc==PO64_END)return PO64_DENIED;
  if(rc!=PO64_OK)return rc;
  if(sd64_compare(&retained,&r->after))return PO64_DENIED;
 }else if(rc!=PO64_OK)return rc;
 struct po64_row b,a;
 enum po64_status x=po159_lookup(fs,at,&r->before,&b);if(x!=PO64_OK&&x!=PO64_END)return x;
 enum po64_status y=po159_lookup(fs,at,&r->after,&a);if(y!=PO64_OK&&y!=PO64_END)return y;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 enum rev169_position p=REV169_CONFLICT;
 if(x==PO64_OK&&y==PO64_END&&rev169_exact(r,&b,&r->before))p=REV169_AT_BEFORE;
 if(y==PO64_OK&&x==PO64_END&&rev169_exact(r,&a,&r->after))p=REV169_AT_AFTER;
 *out=p;return PO64_OK;
}
/* Write intent only after proving current source and absent destination.
 * Undo additionally requires the exact durable COMMITTED record. */
static __attribute__((noinline,unused)) enum po64_status rev171_begin(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,uint64_t hi,uint64_t lo,bool undo){
 if(!rev169_valid(r)||r->phase!=(undo?REV169_COMMITTED:REV169_INTENT))return PO64_INVALID;
 enum rev169_position p;enum po64_status rc=rev171_position(fs,u,at,r,hi,lo,&p);
 if(rc!=PO64_OK)return rc;
 if(p!=(undo?REV169_AT_AFTER:REV169_AT_BEFORE))return PO64_STALE;
 struct rev169_record intent=*r;if(undo)intent.phase=REV169_UNDO_INTENT;
 return rev170_save(fs,u,at,&intent,undo?REV169_COMMITTED:0);
}
/* Internal continuation of THIS live transaction only. Never invoke for a
 * record discovered at startup; a pending record then requires review. */
static __attribute__((noinline,unused)) enum po64_status rev171_apply_live(struct po64_service *fs,const struct usr_runtime *u,
 const struct rev169_record *r,uint64_t hi,uint64_t lo,bool undo){
 struct po64_snapshot at;enum po64_status rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 struct rev169_record stored;rc=rev170_load(fs,u,at,r,&stored);
 if(rc!=PO64_OK||stored.phase!=(undo?REV169_UNDO_INTENT:REV169_INTENT))return PO64_UNCERTAIN;
 enum rev169_position p;rc=rev171_position(fs,u,at,r,hi,lo,&p);
 if(rc!=PO64_OK||p!=(undo?REV169_AT_AFTER:REV169_AT_BEFORE))return PO64_UNCERTAIN;
 const struct sd64_key *from=undo?&r->after:&r->before,*to=undo?&r->before:&r->after;
 struct po64_row row;rc=po159_lookup(fs,at,from,&row);
 if(rc!=PO64_OK||!rev169_exact(r,&row,from))return PO64_UNCERTAIN;
 rc=po64_change_file(fs,at,&row,to);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 rc=rev171_position(fs,u,at,r,hi,lo,&p);
 return rc==PO64_OK&&p==(undo?REV169_AT_BEFORE:REV169_AT_AFTER)?PO64_OK:PO64_UNCERTAIN;
}
static __attribute__((noinline,unused)) enum po64_status rev171_execute(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,uint64_t hi,uint64_t lo,bool undo){
 enum po64_status rc=rev171_begin(fs,u,at,r,hi,lo,undo);if(rc!=PO64_OK)return rc;
 rc=rev171_apply_live(fs,u,r,hi,lo,undo);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 struct rev169_record result=*r;result.phase=undo?REV169_UNDONE:REV169_COMMITTED;
 rc=rev170_save(fs,u,at,&result,undo?REV169_UNDO_INTENT:REV169_INTENT);
 return rc==PO64_OK?PO64_OK:PO64_UNCERTAIN;
}
/* Recovery inspection: exact durable phase and observed file location.
 * Never changes a phase or replays an action based on location alone. */
static inline enum po64_status rev171_inspect(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,uint64_t hi,uint64_t lo,
 enum rev169_phase *phase,enum rev169_position *position){
 if(!phase||!position)return PO64_INVALID;
 struct rev169_record stored;enum po64_status rc=rev170_load(fs,u,at,r,&stored);if(rc!=PO64_OK)return rc;
 enum rev169_position p;rc=rev171_position(fs,u,at,&stored,hi,lo,&p);if(rc!=PO64_OK)return rc;
 *phase=stored.phase;*position=p;return PO64_OK;
}
#endif
