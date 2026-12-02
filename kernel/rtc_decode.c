#include <styleos/rtc_decode.h>
static bool number(uint8_t raw, bool binary, unsigned *out)
{
    if (binary) { *out=raw; return true; }
    if ((raw & 15u)>9u || (raw >> 4)>9u) return false;
    *out=(raw >> 4)*10u+(raw & 15u);
    return true;
}
bool rtc_decode_854(const struct rtc_raw_854 *a, const struct rtc_raw_854 *b, struct rtc_time_854 *out)
{
    if (!a || !b || !out) return false;
    /* UIP clear, SET clear, valid RAM/time flag, stable data and data mode. */
    if ((a->status_a|b->status_a)&0x80u || (a->status_b|b->status_b)&0x80u ||
        !(a->status_d&b->status_d&0x80u) || a->status_b!=b->status_b ||
        a->sec!=b->sec || a->min!=b->min || a->hour!=b->hour) return false;
    bool binary=(a->status_b&4u)!=0, mode24=(a->status_b&2u)!=0;
    bool pm=(a->hour&0x80u)!=0;
    unsigned h,m,s;
    if ((mode24 && pm) || !number(a->hour&0x7fu,binary,&h) ||
        !number(a->min,binary,&m) || !number(a->sec,binary,&s) || m>59 || s>59) return false;
    if (mode24) { if (h>23) return false; }
    else { if (h<1 || h>12) return false; h=h%12+(pm?12:0); }
    *out=(struct rtc_time_854){(uint8_t)h,(uint8_t)m,(uint8_t)s};
    return true;
}

bool rtc_calendar_decode_132(const struct rtc_calendar_raw_132 *a,const struct rtc_calendar_raw_132 *b,struct rtc_calendar_132 *out){
    struct rtc_time_854 t;
    if(!a||!b||!out||!rtc_decode_854(&a->time,&b->time,&t)||a->day!=b->day||a->month!=b->month||a->year!=b->year||a->century!=b->century)return false;
    bool binary=(a->time.status_b&4u)!=0;unsigned d,m,y,c;
    if(!number(a->day,binary,&d)||!number(a->month,binary,&m)||!number(a->year,binary,&y)||!number(a->century,binary,&c)||y>99||c<19||c>99||m<1||m>12)return false;
    y+=100*c;
    static const uint8_t days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    bool leap=y%4==0&&(y%100!=0||y%400==0);
    if(y<1970||!d||d>days[m-1]+(unsigned)(m==2&&leap))return false;
    *out=(struct rtc_calendar_132){(uint16_t)y,(uint8_t)m,(uint8_t)d,t.hour,t.min,t.sec};return true;
}
