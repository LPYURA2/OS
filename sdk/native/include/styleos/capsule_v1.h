#ifndef STYLEOS_CAPSULE_V1_H
#define STYLEOS_CAPSULE_V1_H
#include <styleos/native_v1.h>
#include <styleos/capsule_wire_v1.h>
/* The descriptor itself, its path and its input must be in private DATA
 * or committed VM, not the stack. Fill in the version and other fields
 * before submitting. Submit returns a request ID, not user approval.
 * TAKE may return BUSY; yield and collect later. A terminal UNCERTAIN
 * write must be reconciled by reading, never automatically repeated. */
static inline struct sty_reply sty_capsule_submit(uint64_t op,const struct sty_capsule_request *r){
 if(!sty_capsule_request_valid(op,r))return (struct sty_reply){STY_CAP_INVALID,0};
 return sty_call(op,0,(uintptr_t)r,sizeof *r);
}
static inline struct sty_reply sty_capsule_take(uint64_t request,void *receipt_and_data,size_t total){
 if(!sty_capsule_take_valid(request,(uintptr_t)receipt_and_data,total))return (struct sty_reply){STY_CAP_INVALID,0};
 return sty_call(STY_CAPSULE_TAKE,request,(uintptr_t)receipt_and_data,total);
}
static inline struct sty_reply sty_capsule_cancel(uint64_t request){
 if(!request)return (struct sty_reply){STY_CAP_INVALID,0};
 return sty_call(STY_CAPSULE_CANCEL,request,0,0);
}
#endif
