#ifndef STYLEOS_CAPSULE_WIRE_V1_H
#define STYLEOS_CAPSULE_WIRE_V1_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
/* x86-64 little endian. No caller-supplied identity, authority or approval.
 * Request descriptor and all referenced spans must be private DATA/VM.
 * A read reserves bytes for its result; a write copies its input now.
 * All operations are nonblocking with respect to disk IO. */
#define STY_CAPSULE_READ UINT64_C(0x176)
#define STY_CAPSULE_WRITE UINT64_C(0x177)
#define STY_CAPSULE_TAKE UINT64_C(0x178)
#define STY_CAPSULE_CANCEL UINT64_C(0x179)
#define STY_CAPSULE_VERSION UINT64_C(1)
enum sty_capsule_area { STY_CAPSULE_SETTINGS=1, STY_CAPSULE_DATA=2 };
enum sty_capsule_status { STY_CAP_OK,STY_CAP_INVALID,STY_CAP_DENIED,STY_CAP_STALE,
 STY_CAP_BUSY,STY_CAP_FULL,STY_CAP_IO,STY_CAP_CORRUPT,STY_CAP_CANCELLED,STY_CAP_UNCERTAIN,STY_CAP_END,STY_CAP_UNAVAILABLE };
struct sty_capsule_request {
 uint64_t version,area,path,path_bytes,data,bytes,offset,id,revision;
};
/* TAKE writes exactly the receipt followed by copied bytes. No result or
 * output changes on transport refusal. The terminal status is separate. */
struct sty_capsule_receipt {uint64_t status,id,revision,bytes,copied;};
_Static_assert(sizeof(struct sty_capsule_request)==72,"Capsule request ABI");
_Static_assert(sizeof(struct sty_capsule_receipt)==40,"Capsule receipt ABI");
static inline bool sty_capsule_span(uint64_t at,uint64_t n){
 return n?at&&n<=UINT64_MAX-at:at==0;
}
static inline bool sty_capsule_request_valid(uint64_t op,const struct sty_capsule_request *r){
 if(!r||r->version!=STY_CAPSULE_VERSION||
    (r->area!=STY_CAPSULE_SETTINGS&&r->area!=STY_CAPSULE_DATA)||!r->path_bytes||
    !sty_capsule_span(r->path,r->path_bytes)||r->path_bytes>SIZE_MAX||r->bytes>SIZE_MAX)return false;
 if(op==STY_CAPSULE_READ)return !r->data&&!r->id&&!r->revision&&r->bytes<=UINT64_MAX-r->offset;
 if(op==STY_CAPSULE_WRITE)return !r->offset&&(!r->id==!r->revision)&&sty_capsule_span(r->data,r->bytes)&&r->bytes<=SIZE_MAX-(size_t)r->path_bytes;
 return false;
}
static inline bool sty_capsule_take_valid(uint64_t request,uint64_t address,uint64_t size){
 return request&&size>=sizeof(struct sty_capsule_receipt)&&size<=SIZE_MAX&&sty_capsule_span(address,size);
}
#endif
