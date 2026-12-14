#ifndef STYLEOS_EXPLORER_V1_H
#define STYLEOS_EXPLORER_V1_H
#include <styleos/native_v1.h>
/* Candidate public data contract, no syscall advertised until live binding.
 * LE version, kind, name length, reserved; id, size, revision; UTF-8 name
 * and zero padding. File IDs are metadata, not capabilities. */
enum { STY_EXPLORER_ROW_BYTES=296, STY_EXPLORER_NAME=255 };
enum { STY_EX_PAGE_ROWS=7, STY_EX_PAGE_HEADER=32,
       STY_EX_PAGE_BYTES=STY_EX_PAGE_HEADER+STY_EX_PAGE_ROWS*STY_EXPLORER_ROW_BYTES };
enum sty_explorer_op { STY_EX_ROW=1, STY_EX_ENTER=2, STY_EX_UP=3, STY_EX_VOLUME=4, STY_EX_PAGE=7, STY_EX_VOLUME_SELECT=8 };
struct sty_explorer_row { uint64_t id,bytes,revision; uint32_t kind,name_bytes; uint8_t name[256]; };
static inline uint64_t sty_ex_le64(const uint8_t *p){
 return (uint64_t)sty_le32(p)|((uint64_t)sty_le32(p+4)<<32);
}
static inline bool sty_ex_name(const uint8_t *p,unsigned n){
 if(!n||n>255||(p[0]=='.'&&(n==1||(n==2&&p[1]=='.'))))return false;
 for(unsigned i=0;i<n;){
  uint8_t a=p[i++];if(a<128){if(a<32||a==127||a=='/'||a=='\\')return false;continue;}
  unsigned k;uint32_t cp,min;
  if(a>=0xc2&&a<=0xdf){k=1;cp=a&31;min=128;}
  else if(a>=0xe0&&a<=0xef){k=2;cp=a&15;min=2048;}
  else if(a>=0xf0&&a<=0xf4){k=3;cp=a&7;min=65536;}else return false;
  if(k>n-i)return false;
  while(k--){uint8_t c=p[i++];if((c&0xc0)!=0x80)return false;cp=(cp<<6)|(c&63);}
  if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||(cp>=128&&cp<=159))return false;
 }
 return true;
}
static inline bool sty_explorer_decode(const uint8_t *p,size_t n,struct sty_explorer_row *out){
 if(!p||!out||n!=STY_EXPLORER_ROW_BYTES||sty_le32(p)!=1||sty_le32(p+12))return false;
 struct sty_explorer_row r={.kind=sty_le32(p+4),.name_bytes=sty_le32(p+8),
  .id=sty_ex_le64(p+16),.bytes=sty_ex_le64(p+24),.revision=sty_ex_le64(p+32)};
 if(r.id<2||(r.kind!=1&&r.kind!=2)||!sty_ex_name(p+40,r.name_bytes)||
    (r.kind==1?!r.revision:(r.bytes||r.revision)))return false;
 for(unsigned i=0;i<256;++i){if(i>=r.name_bytes&&p[40+i])return false;r.name[i]=p[40+i];}
 *out=r;return true;
}
enum { STY_EXPLORER_VOLUME_BYTES=64 };
/* Query the current session's admitted catalog count. The sentinel uses the
 * existing 64-byte request channel; v1/v2 per-volume receipts are unchanged. */
#define STY_EXPLORER_VOLUME_COUNT UINT64_MAX
static inline bool sty_explorer_volume_count(const uint8_t *p,size_t n,unsigned *out){
 if(!p||!out||n!=STY_EXPLORER_VOLUME_BYTES||sty_le32(p)!=3||!sty_le32(p+56))return false;
 for(unsigned i=4;i<64;i++)if((i<56||i>=60)&&p[i])return false;
 *out=sty_le32(p+56);return true;
}
struct sty_explorer_volume {uint64_t mount,sequence,volume_bytes,visible_block_bytes,free_bytes,largest_run_bytes;bool writable;unsigned slots,slot;};
static inline bool sty_explorer_volume_decode(const uint8_t *p,size_t n,struct sty_explorer_volume *out){
 if(!p||!out||n!=STY_EXPLORER_VOLUME_BYTES||sty_le32(p+4)>1)return false;
 unsigned version=sty_le32(p),slots=sty_le32(p+56),slot=sty_le32(p+60);
 if(version==1){if(slots||slot)return false;slots=1;}
 else if(version!=2||slots<2||slot>=slots)return false;
 struct sty_explorer_volume v={.mount=sty_ex_le64(p+8),.sequence=sty_ex_le64(p+16),
 .volume_bytes=sty_ex_le64(p+24),.visible_block_bytes=sty_ex_le64(p+32),
 .free_bytes=sty_ex_le64(p+40),.largest_run_bytes=sty_ex_le64(p+48),.writable=sty_le32(p+4)==1,.slots=slots,.slot=slot};
 if(!v.mount||!v.sequence||!v.volume_bytes||v.volume_bytes>v.visible_block_bytes||v.free_bytes>v.volume_bytes||
    v.largest_run_bytes>v.free_bytes||((v.volume_bytes|v.visible_block_bytes|v.free_bytes|v.largest_run_bytes)&511u))return false;
 *out=v;return true;
}
/* Live candidate 113. Submit returns request ID in value; take consumes
 * exactly once when ready. A directory grant must be provided by supervisor. */
static inline struct sty_reply sty_explorer_submit(unsigned op,uint64_t ordinal){
 if(op<STY_EX_ROW||(op>STY_EX_VOLUME&&op!=STY_EX_PAGE&&op!=STY_EX_VOLUME_SELECT)||(op==STY_EX_UP&&ordinal))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(op==STY_EX_VOLUME_SELECT?0x14bu:op==STY_EX_PAGE?0x147u:op==STY_EX_VOLUME?0x144u:0x140u+op-1,ordinal,0,0);
}
/* Mount-bound selection; use a private DATA span, not a stack pointer. */
static inline struct sty_reply sty_ex_select_mount(unsigned slot,const uint8_t *mount){
 if(!mount||!sty_ex_le64(mount))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14bu,slot,(uintptr_t)mount,8);
}
enum { STY_EX_STATE_BYTES=4096 };
/* Read-only list of actual profile folders; IDs are not capabilities. */
struct sty_ex_places {uint64_t mount,sequence,root,container,profile,ids[7];};
static inline struct sty_reply sty_ex_places_submit(void){return sty_call(0x14eu,2,0,0);}
static inline bool sty_ex_places_decode(const uint8_t *p,size_t n,struct sty_ex_places *out){
 if(!p||!out||n!=STY_EXPLORER_ROW_BYTES||sty_le32(p+4))return false;
 uint32_t version=sty_le32(p);
 if(version!=1&&version!=2)return false;
 struct sty_ex_places a={.mount=sty_ex_le64(p+8),.sequence=sty_ex_le64(p+16),.root=sty_ex_le64(p+24),.container=sty_ex_le64(p+32),.profile=sty_ex_le64(p+40)};
 if(!a.mount||!a.sequence||!a.root||a.profile<2)return false;
 if(version==1){if(a.container<2||a.root==a.container||a.root==a.profile||a.container==a.profile)return false;}
 else if(a.container||a.root!=a.profile||sty_ex_le64(p+96))return false;
 for(unsigned i=0;i<7;++i){uint64_t id=sty_ex_le64(p+48+8*i);if(id&&(id<2||id==a.root||id==a.container||id==a.profile))return false;for(unsigned j=0;j<i;++j)if(id&&id==a.ids[j])return false;a.ids[i]=id;}
 for(size_t i=104;i<n;++i)if(p[i])return false;
 *out=a;return true;
}
static inline struct sty_reply sty_ex_state_load(void){return sty_call(0x14eu,0,0,0);}
static inline struct sty_reply sty_ex_state_save(const uint8_t *p,size_t n){
 if(!p||n!=STY_EX_STATE_BYTES)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14eu,1,(uintptr_t)p,n);
}
/* Compact current directory locator; no file/volume capability is conveyed.
 * Input contains only the observed root, ID, depth, chain proof; output
 * also contains the actual UTF-8 leaf name. Depth includes the root. */
enum { STY_EX_PATH_BYTES=336 };
struct sty_ex_path {uint64_t root,current,depth,parent,ordinal;uint8_t proof[32];unsigned len;uint8_t name[256];};
static inline bool sty_ex_path_decode(const uint8_t *p,size_t n,struct sty_ex_path *out){
 if(!p||!out||n!=STY_EX_PATH_BYTES||sty_le32(p)!=1)return false;
 struct sty_ex_path a={.root=sty_ex_le64(p+8),.current=sty_ex_le64(p+16),.depth=sty_ex_le64(p+24),.len=sty_le32(p+4),.parent=sty_ex_le64(p+320),.ordinal=sty_ex_le64(p+328)};
 if(!a.root||!a.current||!a.depth||(a.depth==1?(a.root!=a.current||a.len||a.parent||a.ordinal):(a.root==a.current||!a.parent||a.parent==a.current||a.ordinal==UINT64_MAX||!sty_ex_name(p+64,a.len))))return false;
 for(unsigned i=0;i<32;++i)a.proof[i]=p[32+i];
 for(unsigned i=0;i<256;++i){if(i>=a.len&&p[64+i])return false;a.name[i]=p[64+i];}
 *out=a;return true;
}
static inline bool sty_ex_path_encode(uint8_t *p,size_t n,const struct sty_ex_path *a,uint64_t mount,uint64_t sequence){
 if(!p||!a||n!=STY_EX_PATH_BYTES||!a->root||!a->current||!a->depth||!mount||!sequence)return false;
 for(size_t i=0;i<n;++i)p[i]=0;
 sty_put32(p,1);sty_put32(p+8,(uint32_t)a->root);sty_put32(p+12,(uint32_t)(a->root>>32));
 sty_put32(p+16,(uint32_t)a->current);sty_put32(p+20,(uint32_t)(a->current>>32));
 sty_put32(p+24,(uint32_t)a->depth);sty_put32(p+28,(uint32_t)(a->depth>>32));
 for(unsigned i=0;i<32;++i)p[32+i]=a->proof[i];
 sty_put32(p+64,(uint32_t)mount);sty_put32(p+68,(uint32_t)(mount>>32));
 sty_put32(p+72,(uint32_t)sequence);sty_put32(p+76,(uint32_t)(sequence>>32));
 return true;
}
static inline struct sty_reply sty_ex_path_submit(unsigned mode,const uint8_t *p){
 if(mode<4||mode>6||(mode==4?(p!=0):(p==0)))return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14eu,mode,(uintptr_t)p,p?STY_EX_PATH_BYTES:0);
}
enum { STY_EX_SNAPSHOT_PREFIX=4096, STY_EX_SNAPSHOT_VERIFY_MAX=65536, STY_EX_SNAPSHOT_BYTES=40+STY_EX_SNAPSHOT_PREFIX };
static inline struct sty_reply sty_explorer_take(uint64_t id,uint8_t *packet,size_t size){
 if(!id||(!packet)!=(!size)||(size&&size!=STY_EXPLORER_ROW_BYTES&&size!=STY_EXPLORER_VOLUME_BYTES&&size!=24&&size!=STY_EX_PAGE_BYTES&&size!=STY_EX_SNAPSHOT_BYTES&&size!=STY_EX_STATE_BYTES&&size!=STY_EX_PATH_BYTES))
  return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x143u,id,(uintptr_t)packet,size);
}
enum { STY_EX_EDIT_BYTES=320, STY_EX_RECEIPT_BYTES=24 };
enum sty_ex_edit_op { STY_EX_NEW_FILE=1, STY_EX_NEW_DIR, STY_EX_RENAME, STY_EX_DELETE, STY_EX_MOVE_UP, STY_EX_COPY_FILE, STY_EX_MARK_COPY, STY_EX_MARK_MOVE, STY_EX_PASTE, STY_EX_CROSS_PASTE, STY_EX_DELETE_PERMANENT };
struct sty_ex_receipt {uint64_t mount,sequence,directory;};
static inline void sty_ex_put64(uint8_t *p,uint64_t v){
 sty_put32(p,(uint32_t)v);sty_put32(p+4,(uint32_t)(v>>32));
}
/* Exact current-scope name query, private DATA buffer, metadata only. */
/* Selected-file source: trusted worker authenticates gesture and exact row.
 * Private DATA packet 64 bytes request / 32 bytes one-shot result. */
static inline struct sty_reply sty_ex_drop_file_request(uint8_t *p,uint64_t gesture,struct sty_ex_receipt at,uint64_t ordinal,const struct sty_explorer_row *row){
 if(!p||!gesture||!at.mount||!at.sequence||!at.directory||!row||row->kind!=1||row->id<2||!row->revision)return (struct sty_reply){STY_F_INVALID,0};
 sty_ex_put64(p,gesture);sty_ex_put64(p+8,at.mount);sty_ex_put64(p+16,at.sequence);sty_ex_put64(p+24,at.directory);
 sty_ex_put64(p+32,ordinal);sty_ex_put64(p+40,row->id);sty_ex_put64(p+48,row->revision);sty_ex_put64(p+56,row->bytes);
 return sty_call(0x14eu,7,(uintptr_t)p,64);
}
static inline struct sty_reply sty_ex_drop_file_take(uint8_t *p){
 if(!p)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14eu,8,(uintptr_t)p,32);
}
static inline struct sty_reply sty_ex_drop_file_cancel(uint64_t gesture){
 if(!gesture)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14eu,9,0,gesture);
}
static inline bool sty_ex_lookup_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,const uint8_t *name,unsigned len){
 if(!p||n!=STY_EX_EDIT_BYTES||!at.mount||!at.sequence||!at.directory||!name||!sty_ex_name(name,len))return false;
 uint8_t copy[255];for(unsigned i=0;i<len;++i)copy[i]=name[i];
 for(size_t i=0;i<n;++i)p[i]=0;
 sty_put32(p,1);sty_put32(p+4,len);
 sty_ex_put64(p+8,at.mount);sty_ex_put64(p+16,at.sequence);sty_ex_put64(p+24,at.directory);
 for(unsigned i=0;i<len;++i)p[32+i]=copy[i];
 return true;
}
static inline struct sty_reply sty_ex_lookup_submit(const uint8_t *p,size_t n){
 if(!p||n!=STY_EX_EDIT_BYTES)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14eu,3,(uintptr_t)p,n);
}
static inline bool sty_ex_edit_encode(uint8_t *p,size_t n,unsigned op,unsigned ancestor,
 struct sty_ex_receipt at,uint64_t ordinal,uint64_t object,uint64_t revision,const uint8_t *name,unsigned len){
 if(!p||n!=STY_EX_EDIT_BYTES||!at.mount||!at.sequence||!at.directory||op<1||op>STY_EX_DELETE_PERMANENT||
    (op<=2?(ordinal||object||revision):object<2)||(op!=5&&ancestor)||
    ((op==STY_EX_DELETE||op==STY_EX_DELETE_PERMANENT)?(name||len):(!name||!sty_ex_name(name,len))))return false;
 /* Copy name before clearing packet to support a source inside output. */
 uint8_t copy[255];for(unsigned i=0;i<len;++i)copy[i]=name[i];
 for(unsigned i=0;i<STY_EX_EDIT_BYTES;++i)p[i]=0;
 sty_put32(p,1);sty_put32(p+4,op);sty_put32(p+8,ancestor);sty_put32(p+12,len);
 sty_ex_put64(p+16,at.mount);sty_ex_put64(p+24,at.sequence);sty_ex_put64(p+32,at.directory);
 sty_ex_put64(p+40,ordinal);sty_ex_put64(p+48,object);sty_ex_put64(p+56,revision);
 for(unsigned i=0;i<len;++i)p[64+i]=copy[i];
 return true;
}
/* Version 2 means start paused atomically with admission. For PASTE the
 * broker additionally checks that the current ticket is COPY, not CUT. */
static inline bool sty_ex_edit_encode_paused(uint8_t *p,size_t n,unsigned op,unsigned ancestor,
 struct sty_ex_receipt at,uint64_t ordinal,uint64_t object,uint64_t revision,const uint8_t *name,unsigned len){
 if(op!=STY_EX_COPY_FILE&&op!=STY_EX_PASTE&&op!=STY_EX_CROSS_PASTE)return false;
 if(!sty_ex_edit_encode(p,n,op,ancestor,at,ordinal,object,revision,name,len))return false;
 sty_put32(p,2);return true;
}
/* Explicit regular-file replacement, optionally initially paused. The
 * destination name is bound to the exact selected directory receipt. */
static inline bool sty_ex_edit_encode_replace(uint8_t *p,size_t n,unsigned op,unsigned ancestor,
 struct sty_ex_receipt at,uint64_t ordinal,uint64_t object,uint64_t revision,const uint8_t *name,unsigned len,bool paused){
 if(!revision||!sty_ex_edit_encode_paused(p,n,op,ancestor,at,ordinal,object,revision,name,len))return false;
 sty_put32(p,paused?4:3);return true;
}
static inline bool sty_ex_receipt_decode(const uint8_t *p,size_t n,struct sty_ex_receipt *out){
 if(!p||!out||n!=STY_EX_RECEIPT_BYTES)return false;
 struct sty_ex_receipt v={sty_ex_le64(p),sty_ex_le64(p+8),sty_ex_le64(p+16)};
 if(!v.mount||!v.sequence||!v.directory)return false;
 *out=v;return true;
}
/* Input is immutable, and all outputs are disjoint from it and each other.
 * Validate the entire packet before publishing rows or the receipt. */
static inline bool sty_ex_page_decode(const uint8_t *p,size_t n,struct sty_ex_receipt *where,
                                     struct sty_explorer_row *rows,size_t capacity,unsigned *count){
 if(!p||n!=STY_EX_PAGE_BYTES||!where||!rows||!count||capacity<STY_EX_PAGE_ROWS||sty_le32(p)!=1)return false;
 unsigned used=sty_le32(p+4);
 struct sty_ex_receipt at;
 if(used>STY_EX_PAGE_ROWS||!sty_ex_receipt_decode(p+8,STY_EX_RECEIPT_BYTES,&at))return false;
 struct sty_explorer_row item;
 for(unsigned i=0;i<used;++i){
  if(!sty_explorer_decode(p+STY_EX_PAGE_HEADER+i*STY_EXPLORER_ROW_BYTES,STY_EXPLORER_ROW_BYTES,&item))return false;
 }
 for(size_t i=STY_EX_PAGE_HEADER+used*STY_EXPLORER_ROW_BYTES;i<n;++i)if(p[i])return false;
 for(unsigned i=0;i<used;++i)
  (void)sty_explorer_decode(p+STY_EX_PAGE_HEADER+i*STY_EXPLORER_ROW_BYTES,STY_EXPLORER_ROW_BYTES,&rows[i]);
 *count=used;*where=at;return true;
}
enum { STY_EX_PREVIEW_REQUEST=56,STY_EX_PREVIEW_BYTES=296,STY_EX_PREVIEW_MAX=256,STY_EX_VERIFY_MAX=4096 };
struct sty_ex_preview {uint64_t id,revision,total;unsigned count,offset;uint8_t data[STY_EX_PREVIEW_MAX];};
static inline bool sty_ex_preview_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,uint64_t ordinal,uint64_t id,uint64_t revision){
 if(!p||n!=STY_EX_PREVIEW_REQUEST||!at.mount||!at.sequence||!at.directory||id<2||!revision)return false;
 for(unsigned i=0;i<n;++i)p[i]=0;
 sty_put32(p,1);sty_ex_put64(p+8,at.mount);sty_ex_put64(p+16,at.sequence);sty_ex_put64(p+24,at.directory);
 sty_ex_put64(p+32,ordinal);sty_ex_put64(p+40,id);sty_ex_put64(p+48,revision);return true;
}
static inline bool sty_ex_preview_slice_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,uint64_t ordinal,uint64_t id,uint64_t revision,unsigned offset){
 if(offset>=STY_EX_VERIFY_MAX||offset%STY_EX_PREVIEW_MAX||!sty_ex_preview_encode(p,n,at,ordinal,id,revision))return false;
 sty_put32(p,2);sty_put32(p+4,offset);return true;
}
static inline bool sty_ex_snapshot_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,uint64_t ordinal,uint64_t id,uint64_t revision){
 if(!sty_ex_preview_encode(p,n,at,ordinal,id,revision))return false;
 sty_put32(p,3);return true;
}
static inline bool sty_ex_verify_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,uint64_t ordinal,uint64_t id,uint64_t revision){
 if(!sty_ex_snapshot_encode(p,n,at,ordinal,id,revision))return false;
 sty_put32(p,4);return true;
}
static inline bool sty_ex_image_encode(uint8_t *p,size_t n,struct sty_ex_receipt at,uint64_t ordinal,uint64_t id,uint64_t revision){
 if(!sty_ex_snapshot_encode(p,n,at,ordinal,id,revision))return false;
 sty_put32(p,5);return true;
}
struct sty_ex_snapshot {uint64_t id,revision,total;unsigned count;};
struct sty_ex_image {struct sty_ex_snapshot file;uint32_t width,height;};
static inline bool sty_ex_image_decode(const uint8_t *p,size_t n,struct sty_ex_image *out){
 if(!p||!out||n!=STY_EX_SNAPSHOT_BYTES||sty_le32(p)!=5)return false;
 struct sty_ex_image a={{sty_ex_le64(p+8),sty_ex_le64(p+16),sty_ex_le64(p+24),sty_le32(p+4)},sty_le32(p+32),sty_le32(p+36)};
 if(a.file.id<2||!a.file.revision||a.file.count!=(a.file.total<1024?a.file.total:1024)||
    (!a.width)!=(!a.height)||a.width>INT32_MAX||a.height>INT32_MAX)return false;
 if(a.width&&(a.file.total<54||a.file.total>UINT32_MAX))return false;
 for(unsigned i=a.file.count;i<1024;++i)if(p[40+i])return false;
 unsigned cols=a.width<32?a.width:32,rows=a.height<32?a.height:32;
 for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)if(y>=rows||x>=cols){
  const uint8_t *q=p+40+1024+(y*32+x)*3;if(q[0]||q[1]||q[2])return false;
 }
 *out=a;return true;
}
static inline bool sty_ex_snapshot_decode(const uint8_t *p,size_t n,struct sty_ex_snapshot *out){
 if(!p||!out||n!=STY_EX_SNAPSHOT_BYTES||sty_ex_le64(p+32))return false;
 unsigned version=sty_le32(p);
 if(version!=3&&version!=4)return false;
 struct sty_ex_snapshot v={sty_ex_le64(p+8),sty_ex_le64(p+16),sty_ex_le64(p+24),sty_le32(p+4)};
 if(v.id<2||!v.revision||(version==3&&v.total>STY_EX_SNAPSHOT_VERIFY_MAX)||
    v.count!=(v.total<STY_EX_SNAPSHOT_PREFIX?v.total:STY_EX_SNAPSHOT_PREFIX))return false;
 for(unsigned i=v.count;i<STY_EX_SNAPSHOT_PREFIX;++i)if(p[40+i])return false;
 *out=v;return true;
}
static inline struct sty_reply sty_ex_preview_submit(const uint8_t *p,size_t n){
 if(!p||n!=STY_EX_PREVIEW_REQUEST)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14du,0,(uintptr_t)p,n);
}
static inline bool sty_ex_preview_decode(const uint8_t *p,size_t n,struct sty_ex_preview *out){
 if(!p||!out||n!=STY_EX_PREVIEW_BYTES)return false;
 unsigned version=sty_le32(p);uint64_t offset=sty_ex_le64(p+32);
 if((version!=1&&version!=2)||(version==1&&offset)||offset>=STY_EX_VERIFY_MAX||offset%STY_EX_PREVIEW_MAX)return false;
 struct sty_ex_preview v={.id=sty_ex_le64(p+8),.revision=sty_ex_le64(p+16),.total=sty_ex_le64(p+24),.count=sty_le32(p+4),.offset=(unsigned)offset};
 if(v.id<2||!v.revision||v.total>STY_EX_VERIFY_MAX||(offset&&offset>=v.total))return false;
 uint64_t left=v.total-offset;
 if(v.count!=(left<STY_EX_PREVIEW_MAX?left:STY_EX_PREVIEW_MAX))return false;
 for(unsigned i=0;i<STY_EX_PREVIEW_MAX;++i){if(i>=v.count&&p[40+i])return false;v.data[i]=p[40+i];}
 *out=v;return true;
}
static inline struct sty_reply sty_ex_edit_submit(const uint8_t *p,size_t n){
 if(!p||n!=STY_EX_EDIT_BYTES)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x145u,0,(uintptr_t)p,n);
}
/* Keep a scoped read-only search worker runnable on empty input. */
static inline struct sty_reply sty_ex_search_poll(bool on){return sty_call(0x14cu,0,0,on?1:0);}
static inline struct sty_reply sty_ex_refresh(void){return sty_call(0x146u,0,0,0);}
enum { STY_EX_PROGRESS_BYTES=40 };
struct sty_ex_progress {uint32_t done,total;uint64_t bytes_done,bytes_total,sequence;};
static inline struct sty_reply sty_ex_progress(uint64_t id,uint8_t *p,size_t n){
 if(!id||!p||n!=STY_EX_PROGRESS_BYTES)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x148u,id,(uintptr_t)p,n);
}
static inline struct sty_reply sty_ex_cancel(uint64_t id){
 if(!id)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x149u,id,0,0);
}
static inline struct sty_reply sty_ex_pause(uint64_t id,bool pause){
 if(!id)return (struct sty_reply){STY_F_INVALID,0};
 return sty_call(0x14au,id,0,pause?1:0);
}
static inline bool sty_ex_progress_decode(const uint8_t *p,size_t n,struct sty_ex_progress *out){
 if(!p||!out||n!=STY_EX_PROGRESS_BYTES||sty_le32(p)!=1||sty_le32(p+12))return false;
 struct sty_ex_progress v={sty_le32(p+4),sty_le32(p+8),sty_ex_le64(p+16),sty_ex_le64(p+24),sty_ex_le64(p+32)};
 if(!v.total||v.done>v.total||v.bytes_done>v.bytes_total||!v.sequence)return false;
 *out=v;return true;
}
#endif
