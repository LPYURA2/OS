#ifndef STYLEOS_FX_GUEST_849_H
#define STYLEOS_FX_GUEST_849_H
#include <styleos/user_root_846.h>
#include <styleos/fx_context_849.h>
#ifdef STYLEOS_INTEGRATED_RUNTIME_864
bool s865_fx_guest_open(uint64_t);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
bool s132_fx_wave_bind(struct ps_dispatcher *);
bool s132_fx_wave_dispatch(struct ps_ticket,struct s849_image *);
bool s132_fx_wave_suspend(struct ps_ticket,const struct s849_image *);
bool s132_fx_wave_unbind(void);
uint32_t s132_fx_wave_mask(void);
struct th132_bank;struct th132_owner;struct up_context;
bool s132_fx_thread_rotate(struct th132_bank *,struct th132_owner,unsigned,struct up_context *);
bool s132_fx_thread_select(struct th132_bank *,struct th132_owner,unsigned,uint64_t,struct up_context *,const struct s849_image *);
#endif
bool s865_fx_guest_bind(unsigned,const struct s846_root *,const struct s844_lease *,uint64_t);
#ifdef STYLEOS_NATIVE_EXECUTOR_OBSERVERS
bool s865_fx_guest_test_stale(unsigned,uint64_t,uint64_t);
#endif
#elif (defined(STYLEOS_TEST_FOUR_GUEST_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s849_guest_init(const struct s846_root child[S846_ROOT_COUNT],const struct s844_lease leases[S846_ROOT_COUNT],uint64_t safe);
#else
bool s849_guest_init(const struct s846_root child[2],uint64_t safe);
#endif
#ifdef STYLEOS_TEST_RUNTIME_RECYCLE_862
bool s849_guest_bind_leases(const struct s844_lease [2],bool reused);
#endif
bool s849_guest_dispatch(unsigned id,uint64_t root);
bool s849_guest_suspend(unsigned id,uint64_t root,bool terminal);
#ifdef STYLEOS_INTEGRATED_RUNTIME_864
bool s865_fx_retire(unsigned,uint64_t,uint64_t,uint64_t);
#endif
bool s849_guest_finish(uint64_t safe);
#endif
