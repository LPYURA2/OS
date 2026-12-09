#ifndef STYLEOS_FX_CONTEXT_849_H
#define STYLEOS_FX_CONTEXT_849_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <styleos/runtime_table_132.h>
#define S849_BYTES 512u
#define S849_MXCSR_FALLBACK UINT32_C(0xffbf)
/* Bounded legacy x87/MMX/SSE context, not XSAVE or AVX. Only trusted kernel
 * storage may be supplied to FXRSTOR, after mode and image validation. */
struct s849_image { _Alignas(16) uint8_t bytes[S849_BYTES]; };
struct s849_caps { uint32_t leaf1_ecx,leaf1_edx,mxcsr_mask; uint64_t cr0,cr4; };
struct s849_slot { struct s849_image image; uint64_t root,generation; bool live;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 uint64_t active_serial,last_serial;uint32_t active_cpu;
#endif
};
#ifdef STYLEOS_KERNEL_CAPACITY_32
#if !(defined(STYLEOS_TEST_WIDE_FX_864) || defined(STYLEOS_OWNED_SHELL_865))
#error expanded capacity requires generation-bound FP metadata
#endif
#define S849_SLOT_COUNT 32u
#elif (defined(STYLEOS_TEST_WIDE_FX_864) || defined(STYLEOS_OWNED_SHELL_865))
#define S849_SLOT_COUNT 4u
#else
#define S849_SLOT_COUNT 2u
#endif
/* Saved contexts are supervisor-owned; installed runtime binds a shared
 * allocator. The fixed arrays remain only for legacy diagnostic profiles. */
struct s849_bank {
 struct kr132_table dynamic;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 struct s849_slot slot[1];
#else
 struct s849_slot slot[S849_SLOT_COUNT];
#endif
 uint32_t mxcsr_mask; int active; bool admitted; uint64_t last_generation;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 struct ps_dispatcher *smp;
#endif
};
static inline unsigned s849_capacity(const struct s849_bank *b){return kr132_enabled(&b->dynamic)?b->dynamic.capacity:(unsigned)(sizeof b->slot/sizeof b->slot[0]);}
static inline struct s849_slot *s849_slots(struct s849_bank *b){return kr132_enabled(&b->dynamic)?b->dynamic.data:b->slot;}
static inline const struct s849_slot *s849_slots_const(const struct s849_bank *b){return kr132_enabled(&b->dynamic)?b->dynamic.data:b->slot;}
bool s849_configure(struct s849_bank *,struct kr132_allocator);
_Static_assert(sizeof(struct s849_image)==512,"FXSAVE extent");
_Static_assert(_Alignof(struct s849_image)==16,"FXSAVE alignment");
bool s849_admit(const struct s849_caps *,uint32_t *);
/* Initialize caller-owned aligned legacy state; refuse invalid mask/extent. */
bool s849_image_reset(struct s849_image *,uint32_t);
bool s849_image_valid(const struct s849_image *,uint32_t);
/* Compare defined architectural state, not reserved bytes or inactive x87 payloads. */
bool s849_arch_equal(const struct s849_image *,const struct s849_image *,uint32_t);
#if (defined(STYLEOS_TEST_WIDE_FX_864) || defined(STYLEOS_OWNED_SHELL_865))
/* Open an empty bank and admit one audited root at a time. Generations
 * must strictly increase across slot reuse within this bank lifetime. */
bool s865_fx_open(struct s849_bank *,const struct s849_caps *);
bool s865_fx_bind(struct s849_bank *,unsigned,uint64_t,uint64_t);
/* Trusted caller binds each entry to a distinct, already audited root and
 * its current physical lease generation. No actual CPU mode transition. */
bool s849_init_set(struct s849_bank *,const struct s849_caps *,
 const uint64_t roots[S849_SLOT_COUNT],const uint64_t generations[S849_SLOT_COUNT]);
#else
bool s849_init(struct s849_bank *,const struct s849_caps *,uint64_t,uint64_t);
#endif
/* Dispatch/suspend metadata only. Caller must serialize and perform actual
 * restore/save before changing execution domain, without using FP in kernel. */
bool s849_dispatch(struct s849_bank *,unsigned,uint64_t,uint64_t,struct s849_image *);
bool s849_suspend(struct s849_bank *,unsigned,uint64_t,uint64_t,const struct s849_image *);
bool s849_retire(struct s849_bank *,unsigned,uint64_t,uint64_t);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/process_scheduler.h>
/* All calls share the common supervisor gate with the scheduler and context
 * bank. Dispatch uses the exact outstanding ticket, suspend MUST precede
 * publishing READY/WAITING/terminal. The architecture owns the actual
 * CPU-local FXSAVE/FXRSTOR and quiescence. Never borrow a table pointer. */
bool s849_smp_bind(struct s849_bank *,struct ps_dispatcher *);
bool s849_smp_dispatch(struct s849_bank *,struct ps_ticket,struct s849_image *);
bool s849_smp_suspend(struct s849_bank *,struct ps_ticket,const struct s849_image *);
bool s849_smp_retire(struct s849_bank *,unsigned,uint64_t,uint64_t);
bool s849_smp_unbind(struct s849_bank *);
bool s849_smp_wave_unbind(struct s849_bank *);
#endif
#endif
