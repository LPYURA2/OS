#include <styleos/rtc_runtime_863.h>
#include <assert.h>
#include <stdio.h>
struct fixture {struct rtc_runtime_863 r;struct rtc_runtime_observation_863 o;uint8_t index,regs[128];unsigned ports,fail,observes,lose;bool rollover;unsigned dates;};
static bool observe(void *ctx,struct rtc_runtime_observation_863 *out){struct fixture *f=ctx;if(++f->observes==f->lose)f->o.root=0x2000;*out=f->o;return true;}
static bool index_write(void *ctx,uint8_t v){struct fixture *f=ctx;assert(f->r.busy&&f->r.owner.held&&!( (v^f->index)&128));if(++f->ports==f->fail)return false;f->index=v;return true;}
static bool read_data(void *ctx,uint8_t *v){struct fixture *f=ctx;assert(f->r.busy&&f->r.owner.held);if(++f->ports==f->fail)return false;unsigned i=f->index&127;assert(i==0||i==2||i==4||i==7||i==8||i==9||i==10||i==11||i==13||i==0x32);*v=f->regs[i];if(i==7&&f->rollover&&++f->dates==1)*v=28;return true;}
static const struct rtc_runtime_ops_863 ops={observe,index_write,read_data};
static void init(struct fixture *f,unsigned nmi){*f=(struct fixture){.o={.root=0x1000,.epoch=1,.rflags=2,.cs=0x38,.q35_tcg=true,.single_cpu=true,.post_ebs=true,.exclusive_cmos=true,.known_shadow=true},.index=(uint8_t)(nmi|0x22)};f->regs[0]=59;f->regs[2]=58;f->regs[4]=23;f->regs[7]=29;f->regs[8]=2;f->regs[9]=24;f->regs[0x32]=20;f->regs[11]=6;f->regs[13]=128;assert(rtc_runtime_bind_863(&f->r,&ops,f,0x1000,1,f->index));}
static const struct rtc_calendar_132 sentinel={9999,12,31,23,59,59};
static void unchanged(struct rtc_calendar_132 t){assert(t.year==9999&&t.month==12&&t.day==31&&t.hour==23&&t.min==59&&t.sec==59);}
int main(void){unsigned faults=0,losses=0;for(unsigned nmi=0;nmi<=128;nmi+=128){struct fixture f;struct rtc_calendar_132 t;
 init(&f,nmi);assert(rtc_runtime_calendar_132(&f.r,&t)&&t.year==2024&&t.month==2&&t.day==29&&t.hour==23&&t.min==58&&t.sec==59);unsigned ports=f.ports,observes=f.observes;assert(ports==49&&f.index==(nmi|0x22));
 init(&f,nmi);f.regs[11]=0;f.regs[0]=0x59;f.regs[2]=0x58;f.regs[4]=0x92;f.regs[7]=0x29;f.regs[8]=0x02;f.regs[9]=0x00;f.regs[0x32]=0x20;assert(rtc_runtime_calendar_132(&f.r,&t)&&t.year==2000&&t.day==29&&t.hour==12&&t.min==58);
 f.regs[0x32]=0x21;t=sentinel;assert(!rtc_runtime_calendar_132(&f.r,&t));unchanged(t);assert(!f.r.quarantined);
 f.regs[0x32]=0;t=sentinel;assert(!rtc_runtime_calendar_132(&f.r,&t));unchanged(t);struct rtc_time_854 time;assert(rtc_runtime_read_863(&f.r,&time)&&time.hour==12);
 init(&f,nmi);f.rollover=true;assert(rtc_runtime_calendar_132(&f.r,&t)&&t.day==29&&f.dates==4);
 init(&f,nmi);f.regs[10]=128;t=sentinel;assert(!rtc_runtime_calendar_132(&f.r,&t));unchanged(t);
 for(unsigned i=1;i<=ports;i++){init(&f,nmi);f.fail=i;t=sentinel;assert(!rtc_runtime_calendar_132(&f.r,&t));unchanged(t);assert(!f.r.busy&&!f.r.owner.held&&f.r.quarantined==(i==ports));if(!f.r.quarantined){assert(f.index==(nmi|0x22));f.fail=0;assert(rtc_runtime_calendar_132(&f.r,&t));}faults++;}
 for(unsigned i=2;i<=observes;i++){init(&f,nmi);f.lose=i;t=sentinel;assert(!rtc_runtime_calendar_132(&f.r,&t));unchanged(t);assert(f.r.quarantined&&!f.r.busy&&!f.r.owner.held);losses++;}
 }
 printf("RTC calendar: BCD/binary, leap century, rollover, absent century, %u port faults, %u ownership losses PASS\n",faults,losses);return 0;}
