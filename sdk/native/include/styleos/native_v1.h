#ifndef STYLEOS_SDK_NATIVE_V1_H
#define STYLEOS_SDK_NATIVE_V1_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
/* Public user-side candidate SDK. No privileged types or kernel pointers.
 * Version is a compile-time wire contract, not runtime negotiation. */
#define STY_SDK_ABI_VERSION 1u
#define STY_INPUT_BYTES 64u
#define STY_FRAME_RECTS 32u
enum sty_window_status { STY_OK=0,STY_INVALID,STY_NOT_READY,STY_DENIED,
 STY_MISSING,STY_FULL,STY_EMPTY,STY_STALE,STY_OVERFLOW };
enum sty_modifiers { STY_MOD_SHIFT=1u, STY_MOD_CTRL=2u, STY_MOD_ALT=4u };
enum sty_event_kind { STY_KEY=1,STY_TEXT=2,STY_POINTER=3,STY_DROP=4 };
/* Pointer code: low three button bits plus primary edge flags. */
enum { STY_POINTER_PRESS=8u, STY_POINTER_RELEASE=16u };
enum sty_operation { STY_YIELD=1,STY_EXIT=2,STY_PIXEL=0x100,STY_TILE=0x101,
 STY_DROP_OFFER=0x110,STY_DROP_ACCEPT=0x111,STY_DROP_READ=0x112,STY_DROP_FINISH=0x113,STY_DROP_CANCEL=0x114,
 STY_DROP_STREAM_BEGIN=0x115,STY_DROP_STREAM_INFO=0x116,STY_DROP_STREAM_WRITE=0x117,STY_DROP_STREAM_CHUNK=0x118,
 STY_DROP_STREAM_BEGIN_TEXT=0x119,STY_DROP_STREAM_BEGIN_FILE=0x11a,STY_DROP_STREAM_BEGIN_IMAGE=0x11b,STY_DROP_STREAM_TYPE=0x11c,STY_DROP_STREAM_PROGRESS=0x11d,STY_DROP_DECLINE=0x11e,
 STY_DROP_COMMIT_PREPARE=0x11f,STY_DROP_COMMIT_OK=0x124,STY_DROP_COMMIT_FAIL=0x125,STY_DROP_RECEIPT=0x126,STY_DROP_STREAM_SEAL_EMPTY=0x127,STY_DROP_FILE_NAME=0x128,STY_DROP_REPLACE=0x129,STY_DROP_REPLACE_RESULT=0x12a,STY_DROP_CREATE=0x12b,
 STY_INPUT=0x102,STY_FRAME=0x103,STY_PATCH=0x120,STY_FRAME_GEN=0x121,STY_TEXT_LAYER=0x122,STY_INPUT_POLL=0x123,
 STY_FILE_READ=0x130,STY_FILE_WRITE=0x131,STY_FILE_TAKE=0x132,STY_FILE_CANCEL=0x133,STY_FILE_RECEIVE=0x134,
 STY_FILE_READ_WAIT=0x135,STY_FILE_WRITE_WAIT=0x136,
 STY_STREAM_ROPEN=0x137,STY_STREAM_WOPEN=0x138,STY_STREAM_RTAKE=0x139,STY_STREAM_WFEED=0x13a,
 STY_STREAM_WFINISH=0x13b,STY_STREAM_RCANCEL=0x13c,STY_STREAM_WCANCEL=0x13d,
 STY_STREAM_RRESULT=0x13e,STY_STREAM_WRESULT=0x13f };
struct sty_reply { uint64_t status,value; };
/* Installed PM132 thread ABI. A caller partitions its mapped ELF stack,
 * then supplies the descriptor in DATA, not on the stack. Entry follows
 * SysV x86-64 and MUST call sty_thread_exit (no return address is supplied).
 * Threads share the process's memory and handles. File/input wait operations
 * block the calling thread; the address space parks only if no sibling is
 * runnable. Threads may execute concurrently on distinct CPUs. Shared
 * data requires synchronization; join is nonblocking. */
enum sty_thread_status {STY_THREAD_OK,STY_THREAD_INVALID,STY_THREAD_NO_MEMORY,STY_THREAD_BUSY,STY_THREAD_MISSING};
struct sty_thread_request {uint64_t entry,arg,low,high,main_low;};
_Static_assert(sizeof(struct sty_thread_request)==40,"thread request ABI");
struct sty_rect { uint32_t x,y,w,h,rgb; };
_Static_assert(sizeof(struct sty_rect)==20,"rectangle ABI");
struct sty_event {
 uint32_t sequence,window,kind,code,modifiers,down,size;
 uint8_t bytes[32];
};
/* Only the x86_64 implementation traps. The kernel authenticates the
 * caller. Buffers may reside in the initial DATA or a committed private
 * VM allocation; output buffers require write access. Window 0 means unique port. */
struct sty_reply sty_call(uint64_t op,uint64_t arg,uint64_t address,uint64_t length);
/* Dynamically committed anonymous RW/NX memory, exact base release,
 * and whole-region read-only/RW permission changes. A successful allocation
 * returns a zero-filled region, rounded up to a page. No executable mapping.
 * Broker buffers may use committed VM memory. */
enum sty_vm_status {STY_VM_OK,STY_VM_INVALID,STY_VM_NO_MEMORY};
static inline struct sty_reply sty_vm_alloc(uint64_t bytes){return sty_call(0x170,bytes,0,0);}
/* Reserve an unmapped range, then commit a total page-rounded prefix.
 * Commit may grow the prefix; smaller requests do not decommit it.
 * Release drops the entire range. Protect applies to present/future pages. */
static inline struct sty_reply sty_vm_reserve(uint64_t bytes){return sty_call(0x173,bytes,0,0);}
static inline struct sty_reply sty_vm_commit(void *base,uint64_t bytes){return sty_call(0x174,(uintptr_t)base,bytes,0);}
static inline struct sty_reply sty_vm_release(void *base){return sty_call(0x171,(uintptr_t)base,0,0);}
static inline struct sty_reply sty_vm_protect(void *base,bool writable){return sty_call(0x172,(uintptr_t)base,writable?1:0,0);}
static inline struct sty_reply sty_thread_create(const struct sty_thread_request *q){return sty_call(0x160,0,(uintptr_t)q,sizeof *q);}
/* Independent zero-filled guarded stack, allocated by the kernel to the
 * requested size. It is reclaimed after thread exit; join returns status.
 * Entry uses SysV and calls sty_thread_exit, as with the legacy ABI. */
static inline struct sty_reply sty_thread_create_stack(uint64_t entry,uint64_t arg,uint64_t bytes){return sty_call(0x163,entry,arg,bytes);}
static inline struct sty_reply sty_thread_join(uint64_t id){return sty_call(0x162,id,0,0);}
/* A worker terminates itself; main retains process ownership. On an older
 * kernel or invalid main-thread call this function returns an error. */
static inline uint64_t sty_thread_exit(uint64_t result){return sty_call(0x161,result,0,0).status;}
/* Cooperative session close (installed ABI extension 0x175). Query after
 * Alt+F4 to obtain the current request; success opts this process into
 * explicit acknowledgement. Stop edits/workers, commit pending saves,
 * then report SAVED and exit normally. DECLINE cancels automatic terminal
 * action. STALE means no current request; never reuse an old token.
 * This is the app's assertion, not an OS proof of arbitrary app data. */
enum sty_close_status {STY_CLOSE_OK,STY_CLOSE_INVALID,STY_CLOSE_STALE};
enum sty_close_decision {STY_CLOSE_SAVED=1,STY_CLOSE_DECLINE=2};
static inline struct sty_reply sty_close_query(void){return sty_call(0x175,0,0,0);}
static inline struct sty_reply sty_close_reply(uint64_t request,enum sty_close_decision decision){
 if(!request||(decision!=STY_CLOSE_SAVED&&decision!=STY_CLOSE_DECLINE))return (struct sty_reply){STY_CLOSE_INVALID,0};
 return sty_call(0x175,request,decision,0);
}
static inline uint32_t sty_le32(const uint8_t *p){
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
/* Does not alter the destination on malformed or unknown input. */
static inline bool sty_decode_event(const uint8_t *wire,size_t bytes,struct sty_event *out){
 if(!wire||!out||bytes!=STY_INPUT_BYTES||sty_le32(wire)!=STY_SDK_ABI_VERSION)return false;
 struct sty_event e={.sequence=sty_le32(wire+4),.window=sty_le32(wire+8),
 .kind=sty_le32(wire+12),.code=sty_le32(wire+16),.modifiers=sty_le32(wire+20),
 .down=sty_le32(wire+24),.size=sty_le32(wire+28)};
 if(!e.sequence||!e.window||e.kind<STY_KEY||e.kind>STY_DROP||e.down>1||e.size>32)return false;
 if((e.kind==STY_KEY&&e.size)||(e.kind==STY_TEXT&&!e.size)||
    (e.kind==STY_POINTER&&e.size!=8)||(e.kind==STY_DROP&&e.size!=8))return false;
 for(unsigned i=0;i<32;++i){
  if(i>=e.size&&wire[32+i])return false;
  e.bytes[i]=wire[32+i];
 }
 *out=e;return true;
}
/* Deep Drop; authenticated gesture/transfer ID from STY_DROP.
 * No filesystem authority or target identity is passed by the application. */
enum { STY_DROP_REQUEST_TEXT=1,STY_DROP_TEXT_OFFER=2,STY_DROP_STREAM_OFFER=3,STY_DROP_CANCEL_NOTICE=4,STY_DROP_TEXT_MAX=1024 };
static inline struct sty_reply sty_drop_offer(uint64_t id,const uint8_t *p,size_t n){
 if(!id||!p||!n||n>STY_DROP_TEXT_MAX)return (struct sty_reply){1,0};
 return sty_call(STY_DROP_OFFER,id,(uintptr_t)p,n);
}
static inline struct sty_reply sty_drop_read(uint64_t id,uint8_t *p,size_t n){
 if(!id||!p||!n||n>STY_DROP_TEXT_MAX)return (struct sty_reply){1,0};
 return sty_call(STY_DROP_READ,id,(uintptr_t)p,n);
}
/* Stream receiver checks INFO, accepts explicitly, stages chunks and commits
 * only after FINISH succeeds. BUSY means yield and retry; other failures abort.
 * Source begins using gesture ID, then writes using returned transfer ID. */
enum sty_drop_status {STY_DD_OK,STY_DD_INVALID,STY_DD_DENIED,STY_DD_BUSY,STY_DD_STALE,STY_DD_CAPACITY,STY_DD_EXHAUSTED};
static inline struct sty_reply sty_drop_stream_begin(uint64_t gesture,uint64_t total){
 if(!gesture||!total)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_BEGIN,gesture,0,total);
}
enum sty_drop_type {STY_DROP_BYTES,STY_DROP_UTF8,STY_DROP_FILE,STY_DROP_IMAGE};
/* Type is a hint; receiver must validate actual content and file authority. */
static inline struct sty_reply sty_drop_stream_begin_typed(uint64_t gesture,uint64_t total,enum sty_drop_type type){
 if(!gesture||(!total&&type!=STY_DROP_FILE)||(unsigned)type>STY_DROP_IMAGE)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(type==STY_DROP_BYTES?STY_DROP_STREAM_BEGIN:STY_DROP_STREAM_BEGIN_TEXT+type-1,gesture,0,total);
}
static inline struct sty_reply sty_drop_stream_type(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_TYPE,id,0,0);
}
static inline struct sty_reply sty_drop_stream_progress(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_PROGRESS,id,0,0);
}
static inline struct sty_reply sty_drop_stream_info(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_INFO,id,0,0);
}
static inline struct sty_reply sty_drop_stream_write(uint64_t id,const uint8_t *p,size_t n){
 if(!id||!p||!n||n>STY_DROP_TEXT_MAX)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_WRITE,id,(uintptr_t)p,n);
}
static inline struct sty_reply sty_drop_stream_chunk(uint64_t id,uint8_t *p,size_t n){
 if(!id||!p||!n||n>STY_DROP_TEXT_MAX)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_CHUNK,id,(uintptr_t)p,n);
}
/* File name is optional, a basename only, not a path or write grant. */
static inline struct sty_reply sty_drop_file_name(uint64_t id,uint8_t *p,size_t n){
 if(!id||!p||!n||n>255)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_FILE_NAME,id,(uintptr_t)p,n);
}
static inline struct sty_reply sty_drop_seal_empty(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_STREAM_SEAL_EMPTY,id,0,0);
}
static inline struct sty_reply sty_drop_decline(uint64_t gesture){
 if(!gesture)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_DECLINE,gesture,0,0);
}
static inline struct sty_reply sty_drop_control(unsigned op,uint64_t id){
 if(!id||(op!=STY_DROP_ACCEPT&&op!=STY_DROP_FINISH&&op!=STY_DROP_CANCEL))return (struct sty_reply){1,0};
 return sty_call(op,id,0,0);
}
static inline struct sty_reply sty_drop_prepare_commit(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_COMMIT_PREPARE,id,0,0);
}
static inline struct sty_reply sty_drop_report_commit(uint64_t id,bool success){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(success?STY_DROP_COMMIT_OK:STY_DROP_COMMIT_FAIL,id,0,0);
}
/* BUSY is pending. OK/value=1 is receiver-reported commit, OK/value=0
 * is rejection. STALE means no receipt available, not proven failure. */
/* Explicit replacement of an independently authorized existing file.
 * OK means queued, not saved. Only the scoped primary-volume route supports it. */
static inline struct sty_reply sty_drop_replace(uint64_t offer,uint64_t write_grant){
 if(!offer||!write_grant)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_REPLACE,offer,0,write_grant);
}
/* Request system Save picker or consent to an already approved directory.
 * OK means queued; observe sty_drop_replace_result, not a saved file.
 * BUSY includes time in the picker before any transaction begins. */
static inline struct sty_reply sty_drop_create(uint64_t offer){
 if(!offer)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_CREATE,offer,0,0);
}
static inline struct sty_reply sty_drop_replace_result(uint64_t offer){
 if(!offer)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_REPLACE_RESULT,offer,0,0);
}
static inline struct sty_reply sty_drop_receipt(uint64_t id){
 if(!id)return (struct sty_reply){STY_DD_INVALID,0};
 return sty_call(STY_DROP_RECEIPT,id,0,0);
}
static inline uint64_t sty_window_input(uint32_t window,uint8_t *data,size_t bytes){
 if(!data||bytes!=STY_INPUT_BYTES)return STY_INVALID;
 return sty_call(STY_INPUT,window,(uintptr_t)data,bytes).status;
}
static inline uint64_t sty_window_poll(uint32_t window,uint8_t *data,size_t bytes){
 if(!data||bytes!=STY_INPUT_BYTES)return STY_INVALID;
 return sty_call(STY_INPUT_POLL,window,(uintptr_t)data,bytes).status;
}
static inline uint64_t sty_window_frame(uint32_t window,const struct sty_rect *data,size_t count){
 if(!data||!count||count>STY_FRAME_RECTS)return STY_INVALID;
 return sty_call(STY_FRAME,window,(uintptr_t)data,count).status;
}
static inline uint64_t sty_window_pixel(uint32_t window,uint32_t rgb){
 if(rgb>0xffffffu)return STY_INVALID;
 return sty_call(STY_PIXEL,window,rgb,0).status;
}
static inline uint64_t sty_window_tile(uint32_t window,const uint32_t *data,unsigned w,unsigned h){
 if(!data||!w||!h||w>16||h>16)return STY_INVALID;
 return sty_call(STY_TILE,window,(uintptr_t)data,((uint64_t)h<<16)|w).status;
}
/* Candidate wire v1: fixed-size LE packet in caller private DATA.
 * Generation obtained from frame query or previous successful patch.
 * No-op patch returns the unchanged generation; failure returns zero. */
#define STY_PATCH_BYTES 1048u
static inline void sty_put32(uint8_t *p,uint32_t v){
 for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));
}
static inline bool sty_patch_encode(uint8_t *wire,size_t bytes,uint32_t generation,
 uint32_t x,uint32_t y,unsigned w,unsigned h,const uint32_t *pixels){
 if(!wire||bytes!=STY_PATCH_BYTES||!generation||!pixels||!w||!h||w>16||h>16||x%16||y%16)return false;
 uintptr_t a=(uintptr_t)wire,b=(uintptr_t)pixels;
 size_t n=(size_t)w*h*sizeof *pixels;
 if(bytes>UINTPTR_MAX-a||n>UINTPTR_MAX-b||
    !(a+bytes<=b||b+n<=a))return false;
 for(unsigned i=0;i<w*h;++i)if(pixels[i]>0xffffffu)return false;
 sty_put32(wire,1);sty_put32(wire+4,generation);sty_put32(wire+8,x);
 sty_put32(wire+12,y);sty_put32(wire+16,w);sty_put32(wire+20,h);
 for(unsigned i=0;i<256;++i)sty_put32(wire+24+4*i,i<w*h?pixels[i]:0);
 return true;
}
static inline struct sty_reply sty_window_generation(uint32_t window){
 return sty_call(STY_FRAME_GEN,window,0,0);
}
static inline struct sty_reply sty_window_patch(uint32_t window,const uint8_t *wire,size_t bytes){
 if(!wire||bytes!=STY_PATCH_BYTES)return (struct sty_reply){STY_INVALID,0};
 return sty_call(STY_PATCH,window,(uintptr_t)wire,bytes);
}
#define STY_TEXT_RUNS 32u
#define STY_TEXT_GLYPHS 64u
#define STY_TEXT_HEADER 12u
#define STY_TEXT_RUN_BYTES 280u
#define STY_TEXT_WIRE_MAX (STY_TEXT_HEADER+STY_TEXT_RUNS*STY_TEXT_RUN_BYTES)
struct sty_text_run {
 uint32_t x,y,width,foreground,background,count;
 uint32_t cp[STY_TEXT_GLYPHS];
};
static inline size_t sty_text_wire_size(unsigned count){
 return count<=STY_TEXT_RUNS?STY_TEXT_HEADER+(size_t)count*STY_TEXT_RUN_BYTES:0;
}
/* Validate all runs before encoding. Coordinates also checked against
 * actual window by kernel. Does not change wire on refusal. */
static inline bool sty_text_encode(uint8_t *wire,size_t bytes,uint32_t generation,
 const struct sty_text_run *runs,unsigned count){
 if(!wire||!generation||!bytes||bytes!=sty_text_wire_size(count)||(count&&!runs))return false;
 uintptr_t a=(uintptr_t)wire,b=(uintptr_t)runs;
 size_t n=(size_t)count*sizeof *runs;
 if(bytes>UINTPTR_MAX-a||(count&&(n>UINTPTR_MAX-b||!(a+bytes<=b||b+n<=a))))return false;
 for(unsigned i=0;i<count;++i){
  const struct sty_text_run *q=&runs[i];
  if(!q->width||!q->count||q->count>STY_TEXT_GLYPHS||q->foreground>0xffffffu||q->background>0xffffffu)return false;
  for(unsigned j=0;j<STY_TEXT_GLYPHS;++j){
   uint32_t cp=q->cp[j];
   if(j>=q->count?cp!=0:(cp<32u||(cp>=127u&&cp<=159u)||cp>0x10ffffu||(cp>=0xd800u&&cp<=0xdfffu)))return false;
  }
 }
 sty_put32(wire,1);sty_put32(wire+4,generation);sty_put32(wire+8,count);
 for(unsigned i=0;i<count;++i){
  uint8_t *p=wire+STY_TEXT_HEADER+i*STY_TEXT_RUN_BYTES;
  const struct sty_text_run *q=&runs[i];
  sty_put32(p,q->x);sty_put32(p+4,q->y);sty_put32(p+8,q->width);
  sty_put32(p+12,q->foreground);sty_put32(p+16,q->background);sty_put32(p+20,q->count);
  for(unsigned j=0;j<STY_TEXT_GLYPHS;++j)sty_put32(p+24+4*j,q->cp[j]);
 }
 return true;
}
static inline struct sty_reply sty_window_text(uint32_t window,const uint8_t *wire,size_t bytes){
 if(!wire||bytes<STY_TEXT_HEADER||bytes>STY_TEXT_WIRE_MAX||
    (bytes-STY_TEXT_HEADER)%STY_TEXT_RUN_BYTES)return (struct sty_reply){STY_INVALID,0};
 return sty_call(STY_TEXT_LAYER,window,(uintptr_t)wire,bytes);
}
/* v1 file status namespace is distinct from window status. Grants come
 * from trusted file selection, not filenames or application-supplied IDs.
 * Submission does not mean a durable save. Poll take; BUSY is pending.
 * A successful take returns actual transaction status and byte count. */
enum sty_file_status { STY_F_OK=0,STY_F_INVALID,STY_F_DENIED,STY_F_STALE,
 STY_F_BUSY,STY_F_FULL,STY_F_IO,STY_F_CORRUPT,STY_F_CANCELLED,STY_F_UNCERTAIN,
 STY_F_END,STY_F_UNAVAILABLE };
#define STY_FILE_MAX 4096u
/* Obtain one already-approved grant; this does not open a picker or
 * authorize any file. END means nothing is pending. */
static inline struct sty_reply sty_file_receive(void){
 return sty_call(STY_FILE_RECEIVE,0,0,0);
}
static inline struct sty_reply sty_file_read(uint64_t grant,size_t capacity){
 if(!grant||!capacity||capacity>STY_FILE_MAX)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_READ,grant,0,capacity);
}
static inline struct sty_reply sty_file_write(uint64_t grant,const uint8_t *data,size_t bytes){
 if(!grant||bytes>STY_FILE_MAX||(!data)!=(!bytes))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_WRITE,grant,(uintptr_t)data,bytes);
}
/* Park the calling process until completion is available. TAKE is still
 * required to observe the actual transaction result. The bounded worker
 * itself is synchronous; this is not a fully preemptible disk service. */
static inline struct sty_reply sty_file_read_wait(uint64_t grant,size_t capacity){
 if(!grant||!capacity||capacity>STY_FILE_MAX)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_READ_WAIT,grant,0,capacity);
}
static inline struct sty_reply sty_file_write_wait(uint64_t grant,const uint8_t *data,size_t bytes){
 if(!grant||bytes>STY_FILE_MAX||(!data)!=(!bytes))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_WRITE_WAIT,grant,(uintptr_t)data,bytes);
}
static inline struct sty_reply sty_file_take(uint64_t request,uint8_t *out,size_t capacity){
 if(!request||capacity>STY_FILE_MAX||(!out)!=(!capacity))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_TAKE,request,(uintptr_t)out,capacity);
}
static inline struct sty_reply sty_file_cancel(uint64_t request){
 if(!request)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_FILE_CANCEL,request,0,0);
}
static inline bool sty_file_completion(struct sty_reply reply,enum sty_file_status *status,size_t *bytes){
 uint32_t result=(uint32_t)reply.value;uint64_t n=reply.value>>32;
 if(!status||!bytes||reply.status!=STY_F_OK||result>STY_F_END||n>STY_FILE_MAX||
    (result!=STY_F_OK&&n))return false;
 uintptr_t a=(uintptr_t)status,b=(uintptr_t)bytes;
 if(sizeof *status>UINTPTR_MAX-a||sizeof *bytes>UINTPTR_MAX-b||
    !(a+sizeof *status<=b||b+sizeof *bytes<=a))return false;
 *status=(enum sty_file_status)result;*bytes=(size_t)n;return true;
}
/* Stream packets live in private DATA: LE64 offset, then payload.
 * RTAKE success count is in value; all read chunks remain provisional
 * until RRESULT transport and operation status both equal STY_F_OK. */
enum { STY_STREAM_HEADER=8,STY_STREAM_PACKET_MAX=8+STY_FILE_MAX };
static inline bool sty_stream_offset(uint8_t *packet,size_t bytes,uint64_t offset){
 if(!packet||bytes<=STY_STREAM_HEADER||bytes>STY_STREAM_PACKET_MAX)return false;
 for(unsigned i=0;i<STY_STREAM_HEADER;++i)packet[i]=(uint8_t)(offset>>(i*8));
 return true;
}
static inline struct sty_reply sty_stream_read_open(uint64_t grant){
 if(!grant)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_STREAM_ROPEN,grant,0,0);
}
static inline struct sty_reply sty_stream_write_open(uint64_t grant,uint64_t total){
 if(!grant)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_STREAM_WOPEN,grant,0,total);
}
static inline struct sty_reply sty_stream_read_take(uint64_t id,uint8_t *packet,size_t bytes){
 if(!id||!packet||bytes<=STY_STREAM_HEADER||bytes>STY_STREAM_PACKET_MAX)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_STREAM_RTAKE,id,(uintptr_t)packet,bytes);
}
static inline struct sty_reply sty_stream_write_feed(uint64_t id,const uint8_t *packet,size_t bytes){
 if(!id||!packet||bytes<=STY_STREAM_HEADER||bytes>STY_STREAM_PACKET_MAX)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(STY_STREAM_WFEED,id,(uintptr_t)packet,bytes);
}
static inline struct sty_reply sty_stream_control(uint64_t op,uint64_t id){
 if(!id||op<STY_STREAM_WFINISH||op>STY_STREAM_WRESULT)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(op,id,0,0);
}
static inline struct sty_reply sty_stream_finish(uint64_t id){return sty_stream_control(STY_STREAM_WFINISH,id);}
static inline struct sty_reply sty_stream_cancel(uint64_t id,bool write){return sty_stream_control(write?STY_STREAM_WCANCEL:STY_STREAM_RCANCEL,id);}
static inline struct sty_reply sty_stream_result(uint64_t id,bool write){return sty_stream_control(write?STY_STREAM_WRESULT:STY_STREAM_RRESULT,id);}
static inline uint64_t sty_yield(void){return sty_call(STY_YIELD,0,0,0).status;}
#endif
