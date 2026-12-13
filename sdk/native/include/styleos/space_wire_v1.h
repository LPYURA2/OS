#ifndef STYLEOS_SPACE_WIRE_V1_H
#define STYLEOS_SPACE_WIRE_V1_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
/* Versioned logical state, never a process image. The system initiates a
 * request. A client may supply its own state or explicitly decline. */
#define STY_SPACE_QUERY UINT64_C(0x17a)
#define STY_SPACE_SUBMIT UINT64_C(0x17b)
#define STY_SPACE_READ UINT64_C(0x17c)
#define STY_SPACE_REPLY UINT64_C(0x17d)
#define STY_SPACE_VERSION UINT64_C(1)
enum sty_space_mode {STY_SPACE_CAPTURE=1,STY_SPACE_APPLY=2};
enum sty_space_status {STY_SPACE_OK,STY_SPACE_INVALID,STY_SPACE_DENIED,STY_SPACE_STALE,
 STY_SPACE_BUSY,STY_SPACE_FULL,STY_SPACE_IO,STY_SPACE_CORRUPT,STY_SPACE_CANCELLED,STY_SPACE_UNCERTAIN,STY_SPACE_END,STY_SPACE_UNAVAILABLE};
struct sty_space_info {uint64_t version,request,mode,schema,bytes;};
/* position = schema for SUBMIT; offset for READ. Both spans must be in
 * private DATA/committed VM. Empty state uses address=bytes=0. */
struct sty_space_transfer {uint64_t version,position,address,bytes;};
_Static_assert(sizeof(struct sty_space_info)==40,"Space info ABI");
_Static_assert(sizeof(struct sty_space_transfer)==32,"Space transfer ABI");
static inline bool sty_space_span(uint64_t at,uint64_t n){return n?at&&n<=SIZE_MAX&&n<=UINT64_MAX-at:at==0;}
static inline bool sty_space_transfer_valid(uint64_t op,const struct sty_space_transfer *r){
 if(!r||r->version!=STY_SPACE_VERSION||!sty_space_span(r->address,r->bytes))return false;
 if(op==STY_SPACE_SUBMIT)return r->position!=0;
 return op==STY_SPACE_READ&&r->bytes&&r->bytes<=UINT64_MAX-r->position;
}
static inline bool sty_space_info_valid(const struct sty_space_info *r){
 if(!r||r->version!=STY_SPACE_VERSION||!r->request||r->bytes>SIZE_MAX)return false;
 return r->mode==STY_SPACE_CAPTURE?!r->schema&&!r->bytes:r->mode==STY_SPACE_APPLY&&r->schema;
}
#endif
