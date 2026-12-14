#ifndef STYLEOS_STYLE_REVERSE_HISTORY_173_H
#define STYLEOS_STYLE_REVERSE_HISTORY_173_H
#include <styleos/style_reverse_transaction_171.h>
/* Trusted serialized supervisor. Entire history is verified at the same
 * snapshot; explicit clear retires a prefix, no hard count quota or redo policy.
 * All unfinished/uncertain operations are barriers, even older ones.
 * Records for other admitted volumes participate in the ordering. */
/* Keep scan and record validation in separate bounded stack frames in
 * the freestanding COFF build. Do not elide compiler stack probes or
 * introduce a process-global scratch buffer. */
struct rev173_summary {
 uint64_t count,last_id,barrier_id;
 uint64_t clear_id,physical_count,first_id;
 bool clear_inclusive; /* expiry retires its target; manual clear retains its marker */
 struct rev169_record latest,pending;
};
static __attribute__((noinline,unused)) enum po64_status rev173_checked_row(struct po64_service *fs,struct po64_snapshot at,
 const struct po64_row *row,uint64_t account,uint64_t profile,struct rev169_record *out){
 struct rev169_record r;
 enum po64_status rc=rev170_read_row(fs,at,row,&r);if(rc!=PO64_OK)return rc;
 struct sd64_key expected={.parent=row->entry.key.parent,.length=16};rev170_hex(expected.name,r.id);
 if(r.account!=account||r.profile!=profile||sd64_compare(&expected,&row->entry.key))return PO64_CORRUPT;
 *out=r;return PO64_OK;
}
static __attribute__((noinline,unused)) enum po64_status rev173_scan(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,uint64_t account,uint64_t profile,struct rev173_summary *out){
 if(!out)return PO64_INVALID;
 enum po64_status rc=rev170_authorize_profile(fs,u,at,account,profile);if(rc!=PO64_OK)return rc;
 uint64_t dir;struct rev173_summary result={0};
 rc=rev170_profile_dir(fs,&at,account,profile,false,&dir);
 if(rc==PO64_END){*out=result;return PO64_OK;}
 if(rc!=PO64_OK)return rc;
 for(;;){
  struct po64_row row;rc=po64_child_at(fs,at,dir,result.physical_count,&row);
  if(rc==PO64_END)break;
  if(rc!=PO64_OK)return rc;
  struct rev169_record r;rc=rev173_checked_row(fs,at,&row,account,profile,&r);if(rc!=PO64_OK)return rc;
  if(result.physical_count==UINT64_MAX)return PO64_FULL;
  if(!result.physical_count)result.first_id=r.id;
  else if(result.last_id==UINT64_MAX||r.id!=result.last_id+1)return PO64_CORRUPT;
  ++result.physical_count;result.last_id=r.id;
  if(r.phase==REV169_COMMITTED&&r.id>result.latest.id)result.latest=r;
  if(r.phase==REV169_BARRIER||r.phase==REV169_CLEAR)result.barrier_id=r.id;
  if(r.phase==REV169_CLEAR){result.clear_id=r.id;result.clear_inclusive=false;}
  if(r.phase==REV169_EXPIRE){
   if(r.object<=result.clear_id)return PO64_CORRUPT;
   result.clear_id=r.object;result.clear_inclusive=true;
   if(result.barrier_id<r.object)result.barrier_id=r.object;
  }
  if((r.phase==REV169_INTENT||r.phase==REV169_UNDO_INTENT||r.phase==REV169_UNCERTAIN)&&r.id>result.pending.id)result.pending=r;
 }
 /* A durable boundary permits a missing prefix, never a missing entry
  * inside the suffix. The expiry marker stays in the suffix itself. */
 if(result.physical_count&&result.first_id!=1&&
    (!result.clear_id||result.first_id>result.clear_id+(uint64_t)result.clear_inclusive))return PO64_CORRUPT;
 if(result.pending.id&&result.pending.id<=result.clear_id)return PO64_CORRUPT;
 result.count=result.last_id-result.clear_id;
 /* Keep older records visible in history, but never offer an undo across
  * the latest unsupported-action boundary. Pending records still block. */
 if(result.latest.id<=result.barrier_id)result.latest=(struct rev169_record){0};
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 *out=result;return PO64_OK;
}
/* Read one record for eventual paged history UI. No dispatch or write.
 * Snapshot receipt required across calls; output unchanged on error. */
static inline enum po64_status rev173_at(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,uint64_t account,uint64_t profile,uint64_t ordinal,struct rev169_record *out){
 if(!out)return PO64_INVALID;
 struct rev173_summary history;
 enum po64_status rc=rev173_scan(fs,u,at,account,profile,&history);if(rc!=PO64_OK)return rc;
 if(ordinal>=history.count)return PO64_END;
 uint64_t dir;rc=rev170_profile_dir(fs,&at,account,profile,false,&dir);if(rc!=PO64_OK)return rc;
 struct sd64_key key={.parent=dir,.length=16};rev170_hex(key.name,history.clear_id+ordinal+1);
 struct po64_row row;rc=po159_lookup(fs,at,&key,&row);if(rc!=PO64_OK)return rc;
 return rev173_checked_row(fs,at,&row,account,profile,out);
}
/* Production candidate entry: no lower-ID undo and no skipping a missing
 * volume/conflict/pending operation. Trusted caller still owns stable
 * volume admission and the exclusive mount lifecycle. */
static inline enum po64_status rev173_undo_latest(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,uint64_t account,uint64_t profile,uint64_t expected,uint64_t hi,uint64_t lo){
 if(!expected)return PO64_INVALID;
 struct rev173_summary s;enum po64_status rc=rev173_scan(fs,u,at,account,profile,&s);if(rc!=PO64_OK)return rc;
 if(s.pending.id)return PO64_UNCERTAIN;
 if(!s.latest.id)return s.barrier_id?PO64_DENIED:PO64_END;
 if(s.latest.id!=expected)return PO64_STALE;
 return rev171_execute(fs,u,at,&s.latest,hi,lo,true);
}
/* Require next durable operation ID, no reuse after reboot. Refuse all
 * new tracked mutations until the unfinished history is reviewed. */
static inline enum po64_status rev173_move_next(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,uint64_t hi,uint64_t lo){
 if(!rev169_valid(r)||r->phase!=REV169_INTENT)return PO64_INVALID;
 struct rev173_summary s;enum po64_status rc=rev173_scan(fs,u,at,r->account,r->profile,&s);if(rc!=PO64_OK)return rc;
 if(s.pending.id)return PO64_UNCERTAIN;
 if(s.last_id==UINT64_MAX)return PO64_FULL;
 if(r->id!=s.last_id+1)return PO64_STALE;
 return rev171_execute(fs,u,at,r,hi,lo,false);
}
#endif
