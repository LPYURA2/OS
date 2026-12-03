#ifndef STYLEOS_POINTER_CLOCK_863_H
#define STYLEOS_POINTER_CLOCK_863_H
#include <styleos/monotonic_855.h>
/* Single-CPU trusted counter arithmetic. Each bracket must cover an
 * independently observed consecutive RTC second edge. No device I/O. */
struct pc863_edge {uint64_t lo,hi;unsigned second;};
struct pc863_clock {struct monotonic_855 mono;uint64_t min_hz,max_hz;};
/* Incremental calibration: one independently bracketed observation per
 * call. Gaps or overly wide edges restart the sequence; counter reversal
 * faults it. No fabricated time is returned while collecting. */
struct pc863_calibration {
 struct pc863_edge edges[3];
 uint64_t before,after;
 unsigned previous,count;
 bool observed,faulted;
};
enum pc863_calibration_result { PC863_COLLECTING, PC863_READY, PC863_FAULT };
enum pc863_calibration_result pc863_observe(struct pc863_calibration *,struct pc863_clock *,uint64_t before,uint64_t after,bool valid,unsigned second);
bool pc863_init(struct pc863_clock *,const struct pc863_edge [3]);
uint64_t pc863_sample(struct pc863_clock *,uint64_t);
bool pc863_near(const struct pc863_clock *,uint64_t,uint64_t);
#endif
