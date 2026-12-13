#ifndef STYLEOS_SPACE_PORTABLE_V1_H
#define STYLEOS_SPACE_PORTABLE_V1_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
/* Opt-in schema namespace for self-contained, machine-independent logical
 * state. The application is responsible for excluding secrets, local object
 * IDs, process addresses, handles, grants, paths tied to a host, and external
 * required resources. No implicit permission or proof of portability.
 * Use the same full schema on CAPTURE and APPLY; validate all restored bytes.
 * Additional dependencies and referenced files need explicit inventory.
 * This is not a raw process image or a guarantee of hardware compatibility. */
#define STY_SPACE_PORTABLE_FLAG (UINT64_C(1)<<63)
#define STY_SPACE_REFS_FLAG (UINT64_C(1)<<62)
#define STY_SPACE_SCHEMA_MASK (~(STY_SPACE_PORTABLE_FLAG|STY_SPACE_REFS_FLAG))
static inline bool sty_space_portable_schema_valid(uint64_t schema){
 return (schema&STY_SPACE_PORTABLE_FLAG)!=0&&(schema&STY_SPACE_SCHEMA_MASK)!=0;
}
static inline uint64_t sty_space_portable_schema(uint64_t version){
 return version&&!(version&~STY_SPACE_SCHEMA_MASK)?version|STY_SPACE_PORTABLE_FLAG:0;
}
/* Optional required ordinary profile file inventory. Wire format:
 * "STYREF01", LE32 count, then count records (LE32 path length followed
 * by root-relative path: repeated LE16 name length + UTF-8 component).
 * All remaining bytes are the application-defined logical state.
 * No absolute paths, permissions, handles or machine-local IDs. Entries
 * request inclusion, not authority: the user reviews every resulting row.
 * Use the full schema and complete envelope on both CAPTURE and APPLY.
 * A missing required file rejects the entire portable group. */
static inline uint64_t sty_space_portable_refs_schema(uint64_t version){
 uint64_t schema=sty_space_portable_schema(version);
 return schema?schema|STY_SPACE_REFS_FLAG:0;
}
struct sty_space_refs {const uint8_t *at;size_t bytes;uint32_t remaining;};
static inline uint32_t sty_space_refs_u32(const uint8_t *p){
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static inline bool sty_space_refs_begin(const uint8_t *state,size_t bytes,struct sty_space_refs *out){
 if(!state||!out||bytes<12)return false;
 for(unsigned i=0;i<8;i++)if(state[i]!=(uint8_t)"STYREF01"[i])return false;
 uint32_t count=sty_space_refs_u32(state+8);
 if(count>(bytes-12)/7)return false;
 *out=(struct sty_space_refs){state+12,bytes-12,count};return true;
}
static inline bool sty_space_refs_next(struct sty_space_refs *r,const uint8_t **path,size_t *bytes){
 if(!r||!path||!bytes||!r->remaining||r->bytes<4)return false;
 uint32_t n=sty_space_refs_u32(r->at);
 if(n<3||n>r->bytes-4)return false;
 *path=r->at+4;*bytes=n;r->at+=4+(size_t)n;r->bytes-=4+(size_t)n;r->remaining--;return true;
}
static inline bool sty_space_refs_payload(const struct sty_space_refs *r,const uint8_t **payload,size_t *bytes){
 if(!r||!payload||!bytes||r->remaining)return false;
 *payload=r->at;*bytes=r->bytes;return true;
}
#endif
