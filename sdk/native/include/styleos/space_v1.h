#ifndef STYLEOS_SPACE_V1_H
#define STYLEOS_SPACE_V1_H
#include <styleos/native_v1.h>
#include <styleos/space_wire_v1.h>
#include <styleos/space_portable_v1.h>
/* Poll at an application-defined safe point. STALE means no current request.
 * The app serializes its own edits/workers and validates schema on APPLY.
 * A successful SUBMIT is a response, not a durable workspace save. */
static inline struct sty_reply sty_space_query(struct sty_space_info *out){
 if(!sty_space_span((uintptr_t)out,sizeof *out))return (struct sty_reply){STY_SPACE_INVALID,0};
 return sty_call(STY_SPACE_QUERY,0,(uintptr_t)out,sizeof *out);
}
static inline struct sty_reply sty_space_transfer(uint64_t op,uint64_t request,const struct sty_space_transfer *r){
 if(!request||!sty_space_transfer_valid(op,r))return (struct sty_reply){STY_SPACE_INVALID,0};
 return sty_call(op,request,(uintptr_t)r,sizeof *r);
}
/* Reply false to decline either request; true only after complete APPLY. */
static inline struct sty_reply sty_space_reply(uint64_t request,bool applied){
 if(!request)return (struct sty_reply){STY_SPACE_INVALID,0};
 return sty_call(STY_SPACE_REPLY,request,applied?1:0,0);
}
#endif
