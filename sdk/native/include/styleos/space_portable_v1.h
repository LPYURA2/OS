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
/* STYREF02 uses the same header and payload, with LE32 area before
 * each LE32 path length. Area 0 = profile, 1 = own settings, 2 = own
 * application data. Never declare credentials or host-specific state. */
enum sty_space_ref_area {STY_SPACE_PROFILE=0,STY_SPACE_SETTINGS=1,STY_SPACE_DATA=2};
struct sty_space_refs {const uint8_t *at;size_t bytes;uint32_t remaining;bool scoped;};
static inline uint32_t sty_space_refs_u32(const uint8_t *p){
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static inline bool sty_space_refs_begin(const uint8_t *state,size_t bytes,struct sty_space_refs *out){
 if(!state||!out||bytes<12)return false;
 for(unsigned i=0;i<7;i++)if(state[i]!=(uint8_t)"STYREF0"[i])return false;
 if(state[7]!='1'&&state[7]!='2')return false;
 bool scoped=state[7]=='2';uint32_t count=sty_space_refs_u32(state+8);
 if(count>(bytes-12)/(scoped?11u:7u))return false;
 *out=(struct sty_space_refs){state+12,bytes-12,count,scoped};return true;
}
static inline bool sty_space_refs_next_scoped(struct sty_space_refs *r,unsigned *area,const uint8_t **path,size_t *bytes){
 if(!r||!area||!path||!bytes||!r->remaining)return false;
 size_t head=r->scoped?8:4;if(r->bytes<head)return false;
 uint32_t scope=r->scoped?sty_space_refs_u32(r->at):0,n=sty_space_refs_u32(r->at+head-4);
 if(scope>STY_SPACE_DATA||n<3||n>r->bytes-head)return false;
 *area=scope;*path=r->at+head;*bytes=n;r->at+=head+(size_t)n;r->bytes-=head+(size_t)n;r->remaining--;return true;
}
static inline bool sty_space_refs_next(struct sty_space_refs *r,const uint8_t **path,size_t *bytes){
 unsigned area;return r&&!r->scoped&&sty_space_refs_next_scoped(r,&area,path,bytes);
}
static inline bool sty_space_refs_payload(const struct sty_space_refs *r,const uint8_t **payload,size_t *bytes){
 if(!r||!payload||!bytes||r->remaining)return false;
 *payload=r->at;*bytes=r->bytes;return true;
}
#endif
