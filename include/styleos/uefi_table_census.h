#ifndef STYLEOS_UEFI_TABLE_CENSUS_H
#define STYLEOS_UEFI_TABLE_CENSUS_H
#include <styleos/uefi_memory_map.h>

/* The inherited four-level walker accepts only low canonical physical
 * identity addresses. Size the bitmap by actual described WB memory, not
 * the largest physical address. Device apertures and holes cost no bits.
 * This is a census of observed tables, never an allocator or reclaim proof. */
#define BM_TABLE_BLOCK_BYTES 64u
static inline bool bm_efi_table_span(const uint8_t *p,struct boot_range *r){
 const uint64_t limit=UINT64_C(1)<<47;
 uint64_t type=bm_efi_le(p,4),attr=bm_efi_le(p+32,8);
 if(type==11||type==12||!(attr&8u)||r->start>=limit)return false;
 if(r->end>limit)r->end=limit;
 return r->start<r->end;
}
static inline size_t bm_table_bitmap_bytes(size_t pages){return pages/8+(pages%8!=0);}
static inline size_t bm_table_blocks(size_t bytes){return bytes/BM_TABLE_BLOCK_BYTES+(bytes%BM_TABLE_BLOCK_BYTES!=0);}
static inline size_t bm_table_storage_bytes(size_t pages){
 size_t n=bm_table_bitmap_bytes(pages),summary=bm_table_bitmap_bytes(bm_table_blocks(n));
 return n>SIZE_MAX-summary?0:n+summary;
}
/* Called on a successfully validated/sorted index. Build an independent
 * ordered span index, or just measure the exact backing bytes if spans=NULL. */
static inline bool bm_efi_table_layout(const uint8_t *raw,const struct bm_efi_index_entry *index,size_t n,
 struct bm_efi_table_span *spans,size_t capacity,size_t *count,size_t *pages){
 if(!raw||!index||!n||!count||!pages)return false;
 size_t total=0,used=0;
 for(size_t i=0;i<n;++i){
  struct boot_range r=index[i].range;
  if(!bm_efi_table_span(raw+index[i].offset,&r))continue;
  uint64_t length=(r.end-r.start)/BOOT_MEMORY_PAGE;
  if(!length||length>SIZE_MAX-total)return false;
  if(spans){if(used>=capacity)return false;spans[used]=(struct bm_efi_table_span){r,total};}
  ++used;total+=(size_t)length;
 }
 *count=used;*pages=total;return true;
}
struct bm_efi_table_census {
 const struct bm_efi_table_span *spans;
 uint8_t *bits,*summary;
 size_t count,pages,bitmap_bytes,blocks,seen;
};
static inline bool bm_efi_table_init(struct bm_efi_table_census *c,const uint8_t *raw,
 const struct bm_efi_index_entry *index,size_t n,struct bm_efi_table_storage t){
 size_t count=0,pages=0;
 if(!c||!t.spans||!t.bits||!bm_efi_table_layout(raw,index,n,t.spans,t.capacity,&count,&pages)||!pages)return false;
 size_t needed=bm_table_storage_bytes(pages),bytes=bm_table_bitmap_bytes(pages);
 if(!needed||needed>t.bytes)return false;
 for(size_t i=0;i<needed;++i)t.bits[i]=0;
 *c=(struct bm_efi_table_census){t.spans,t.bits,t.bits+bytes,count,pages,bytes,bm_table_blocks(bytes),0};
 return true;
}
static inline bool bm_efi_table_bit(const struct bm_efi_table_census *c,uint64_t pa,size_t *bit){
 if(!c||!c->bits||!bit||!pa||(pa&(BOOT_MEMORY_PAGE-1)))return false;
 size_t lo=0,hi=c->count;
 while(lo<hi){size_t mid=lo+(hi-lo)/2;if(c->spans[mid].range.end<=pa)lo=mid+1;else hi=mid;}
 if(lo==c->count||pa<c->spans[lo].range.start)return false;
 *bit=c->spans[lo].first+(size_t)((pa-c->spans[lo].range.start)/BOOT_MEMORY_PAGE);
 return *bit<c->pages;
}
static inline bool bm_efi_table_remember(struct bm_efi_table_census *c,uint64_t pa){
 size_t bit;if(!bm_efi_table_bit(c,pa,&bit))return false;
 size_t byte=bit/8,block=byte/BM_TABLE_BLOCK_BYTES;unsigned mask=1u<<(bit%8);
 if(!(c->bits[byte]&mask)){
  c->bits[byte]|=(uint8_t)mask;
  c->summary[block/8]|=(uint8_t)(1u<<(block%8));++c->seen;
 }
 return true;
}
/* Iterate only nonempty bitmap blocks. The cursor is an ordinal rather than
 * an address; holes and high sparse ranges do not cost scan time per page. */
static inline bool bm_efi_table_next(const struct bm_efi_table_census *c,size_t *cursor,uint64_t *pa){
 if(!c||!c->bits||!cursor||!pa||*cursor>=c->pages)return false;
 size_t byte=*cursor/8,block=byte/BM_TABLE_BLOCK_BYTES;
 for(;block<c->blocks;++block){
  if(!(c->summary[block/8]&(1u<<(block%8)))){
   if(!(c->summary[block/8]))block|=7u;
   continue;
  }
  size_t first=block*BM_TABLE_BLOCK_BYTES,end=first+BM_TABLE_BLOCK_BYTES;
  if(end>c->bitmap_bytes)end=c->bitmap_bytes;
  if(first<byte)first=byte;
  for(size_t at=first;at<end;++at){
   unsigned value=c->bits[at];
   if(at==byte)value&=255u<<(*cursor%8);
   if(!value)continue;
   unsigned j=0;while(!(value&(1u<<j)))++j;
   size_t bit=at*8+j;if(bit>=c->pages)return false;
   size_t lo=0,hi=c->count;
   while(lo+1<hi){size_t mid=lo+(hi-lo)/2;if(c->spans[mid].first<=bit)lo=mid;else hi=mid;}
   *pa=c->spans[lo].range.start+(uint64_t)(bit-c->spans[lo].first)*BOOT_MEMORY_PAGE;
   *cursor=bit+1;return true;
  }
 }
 *cursor=c->pages;return false;
}
#endif
