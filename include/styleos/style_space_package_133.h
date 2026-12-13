#ifndef STYLEOS_SPACE_PACKAGE_133_H
#define STYLEOS_SPACE_PACKAGE_133_H
#include <styleos/style_space_live_133.h>
#include <styleos/native_tea_session_133.h>
#include <styleos/native_extent_policy.h>
/* Canonical persistent identity of an exact installed package: digest and
 * length, not an executable path, a process address, a display name or a grant.
 * Schema is the separate workspace record field. No public client API here. */
enum { SP133_PACKAGE_ID_BYTES=85 };
struct sp133_package_id {uint8_t bytes[SP133_PACKAGE_ID_BYTES];};
static inline unsigned sp133_package_unhex(uint8_t c){return c>='0'&&c<='9'?(unsigned)(c-'0'):c>='a'&&c<='f'?(unsigned)(c-'a')+10u:16u;}
static inline bool sp133_package_encode(const struct nas133_entry *e,struct sp133_package_id *out){
 if(!e||!out||!styleos_package_size_valid(e->bytes))return false;
 const uint8_t hex[]="0123456789abcdef";struct sp133_package_id v={.bytes={'t','e','a','.'}};
 for(unsigned i=0;i<32;i++){v.bytes[4+2*i]=hex[e->sha[i]>>4];v.bytes[5+2*i]=hex[e->sha[i]&15];}
 v.bytes[68]='.';for(unsigned i=0;i<16;i++)v.bytes[69+i]=hex[(e->bytes>>(60-4*i))&15];
 *out=v;return true;
}
static inline bool sp133_package_decode(const uint8_t *p,size_t n,struct nas133_binding actor,struct nas133_entry *out){
 if(!p||!out||n!=SP133_PACKAGE_ID_BYTES||p[0]!='t'||p[1]!='e'||p[2]!='a'||p[3]!='.'||p[68]!='.')return false;
 struct nas133_entry e={.actor=actor};
 for(unsigned i=0;i<32;i++){unsigned a=sp133_package_unhex(p[4+2*i]),b=sp133_package_unhex(p[5+2*i]);if(a>15||b>15)return false;e.sha[i]=(uint8_t)(a*16+b);}
 for(unsigned i=69;i<85;i++){unsigned x=sp133_package_unhex(p[i]);if(x>15)return false;e.bytes=(e.bytes<<4)|x;}
 if(!styleos_package_size_valid(e.bytes))return false;
 *out=e;return true;
}
/* The supervisor has already copied/validated the app response into private
 * immutable memory. This adapter does NOT read any client pointer, request
 * state from an app or infer that a package supports checkpointing. Caller
 * supplies separate identity/state/output storage, valid until capture ends. */
static inline enum po64_status sp133_package_capture(const struct po64_service *fs,const struct usr_runtime *u,
 const struct nas133_live_call *call,uint64_t schema,const uint8_t *state,size_t bytes,
 struct sp133_package_id *id,struct sp133_live_state *out){
 if(!id||!out||!schema||(bytes&&!state))return PO64_INVALID;
 struct nas133_entry e;
 if(!nas133_live_entry(fs,u,call,&e))return PO64_DENIED;
 if(!sp133_package_encode(&e,id))return PO64_INVALID;
 *out=(struct sp133_live_state){.identity=id->bytes,.identity_bytes=sizeof id->bytes,.schema=schema,.state=state,.state_bytes=bytes};return PO64_OK;
}
/* Preflight at a serialized storage boundary, before building the immutable
 * restricted-mount restore plan. nas133_load can remount: the caller MUST
 * reconcile normal contexts even on refusal. The actor is fresh trusted
 * context, never serialized. Successful review is not admission or consent
 * to restore this schema. The separate provider must validate its state. */
static inline enum po64_status sp133_package_review(struct po64_service *fs,const struct usr_runtime *u,
 struct nas133_binding actor,const uint8_t *identity,size_t identity_bytes,uint8_t *scratch,size_t cap,
 struct nta133_review *out,size_t *bytes){
 struct nas133_entry e;
 if(!sp133_package_decode(identity,identity_bytes,actor,&e))return PO64_INVALID;
 return nas133_load(fs,u,&e,scratch,cap,out,bytes);
}
#endif
