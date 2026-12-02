#include <styleos/rtc_acquire.h>
static bool snapshot(rtc_read_854 read, void *ctx, struct rtc_raw_854 *r)
{
    uint8_t after;
    if (!read(ctx, 0x0a, &r->status_a) || (r->status_a & 0x80)) return false;
    if (!read(ctx, 0x0b, &r->status_b) || !read(ctx, 0x0d, &r->status_d) ||
        !read(ctx, 0, &r->sec) || !read(ctx, 2, &r->min) ||
        !read(ctx, 4, &r->hour) || !read(ctx, 0x0a, &after) ||
        (after & 0x80)) return false;
    return true;
}
bool rtc_acquire_854(rtc_read_854 read, void *ctx, struct rtc_time_854 *out)
{
    if (!read || !out) return false;
    for (unsigned i=0; i<8; ++i) {
        struct rtc_raw_854 a,b;
        if (snapshot(read,ctx,&a) && snapshot(read,ctx,&b) && rtc_decode_854(&a,&b,out)) return true;
    }
    return false;
}

static bool calendar_snapshot(rtc_read_854 read,void *ctx,struct rtc_calendar_raw_132 *r){
    uint8_t after,mode;
    if(!read(ctx,10,&r->time.status_a)||(r->time.status_a&128u))return false;
    return read(ctx,11,&r->time.status_b)&&read(ctx,13,&r->time.status_d)&&
      read(ctx,0,&r->time.sec)&&read(ctx,2,&r->time.min)&&read(ctx,4,&r->time.hour)&&
      read(ctx,7,&r->day)&&read(ctx,8,&r->month)&&read(ctx,9,&r->year)&&read(ctx,0x32,&r->century)&&
      read(ctx,11,&mode)&&mode==r->time.status_b&&read(ctx,10,&after)&&!(after&128u);
}
bool rtc_calendar_acquire_132(rtc_read_854 read,void *ctx,struct rtc_calendar_132 *out){
    if(!read||!out)return false;
    for(unsigned i=0;i<8;i++){
        struct rtc_calendar_raw_132 a,b;
        if(calendar_snapshot(read,ctx,&a)&&calendar_snapshot(read,ctx,&b)&&rtc_calendar_decode_132(&a,&b,out))return true;
    }
    return false;
}
