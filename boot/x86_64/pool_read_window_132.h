#ifndef STYLEOS_POOL_READ_WINDOW_132_H
#define STYLEOS_POOL_READ_WINDOW_132_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A single aligned read-ahead window, not a capacity limit. Caller proves
 * media identity before every access and invalidates on any write/phase change.
 * Speculative neighboring-sector failure falls back to the requested sector. */
enum { PRW132_SECTORS=8, PRW132_SECTOR_BYTES=512 };
struct prw132_window {
    _Alignas(4096) uint8_t bytes[PRW132_SECTORS*PRW132_SECTOR_BYTES];
    const void *device;
    uint64_t first;
    uint32_t media_id;
    size_t count;
};
typedef bool (*prw132_read)(void *,uint64_t,size_t,uint8_t *);
static inline void prw132_invalidate(struct prw132_window *w){w->count=0;}
static inline bool prw132_get(struct prw132_window *w,const void *device,uint32_t media_id,
    uint64_t sectors,uint64_t at,prw132_read read,void *ctx,uint8_t out[512]){
    if(!w||!device||!read||!out||at>=sectors)return false;
    if(!w->count||w->device!=device||w->media_id!=media_id||at<w->first||at-w->first>=w->count){
        prw132_invalidate(w);
        uint64_t first=at-at%PRW132_SECTORS;
        size_t count=sectors-first<PRW132_SECTORS?(size_t)(sectors-first):PRW132_SECTORS;
        if(!read(ctx,first,count,w->bytes)){
            /* Failed read-ahead may have partially modified the buffer. */
            first=at;count=1;
            if(!read(ctx,first,count,w->bytes))return false;
        }
        w->device=device;w->media_id=media_id;w->first=first;w->count=count;
    }
    size_t offset=(size_t)(at-w->first)*PRW132_SECTOR_BYTES;
    for(size_t i=0;i<PRW132_SECTOR_BYTES;i++)out[i]=w->bytes[offset+i];
    return true;
}
#endif
