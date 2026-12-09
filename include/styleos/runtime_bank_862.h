#ifndef STYLEOS_RUNTIME_BANK_862_H
#define STYLEOS_RUNTIME_BANK_862_H
#include <styleos/runtime_select_862.h>
#include <styleos/runtime_tick_860.h>
/* Experimental, serialized supervisor-only bank. No lifecycle state, current
 * slot or scheduling cursor: the existing registry/dispatcher own these.
 * The architecture must authenticate the live CPU/IRQ/FP and audit mappings.
 * Inputs are trusted, distinct kernel objects; no user pointer ABI. */
enum rt865_wait_kind {RT865_WAIT_NONE,RT865_WAIT_INPUT,RT865_WAIT_FILE};
/* INPUT token 0 selects the unique authenticated caller port; FILE must
 * have a nonzero request ID. NONE denotes absence, not token == 0. */
struct rt865_wait {uint64_t kind,token;};
struct rt862_bank_slot { uint32_t pid; uint64_t handle, root; struct up_context context; struct s846_extent extent;
 struct rt865_wait wait; /* tied to this slot's exact PID/generation/root */
 uint64_t input_empty,input_delivered,input_other;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 uint64_t exec_stack_base;unsigned exec_stack_pages;
#endif
};
struct rt862_bank { uint64_t safe; uint16_t cs,ss; struct kr132_table dynamic_slots; struct rt862_bank_slot slots[PS_MAX_SLOTS];
#ifdef STYLEOS_OWNED_SHELL_865
 /* Zero triple means historical three-page context; expanded entries are
  * published atomically with admission and cleared at terminal release. */
 struct s846_extent extents[PS_MAX_SLOTS];
#endif
};
/* Dynamic context backing is active in the installed profile. Physical
 * image/root admission is selected by the architecture profile. */
static inline unsigned rt862_capacity(const struct rt862_bank *b){return kr132_enabled(&b->dynamic_slots)?b->dynamic_slots.capacity:PS_MAX_SLOTS;}
static inline struct rt862_bank_slot *rt862_records(struct rt862_bank *b){return kr132_enabled(&b->dynamic_slots)?b->dynamic_slots.data:b->slots;}
static inline const struct rt862_bank_slot *rt862_records_const(const struct rt862_bank *b){return kr132_enabled(&b->dynamic_slots)?b->dynamic_slots.data:b->slots;}
static inline const struct rt862_bank_slot *rt862_slot_const(const struct rt862_bank *b,unsigned i){
 static const struct rt862_bank_slot empty={0};return i<rt862_capacity(b)?&rt862_records_const(b)[i]:&empty;
}
bool rt862_bank_configure(struct rt862_bank *,const struct dpr_service *,struct kr132_allocator);
static inline struct s846_extent rt862_extent(const struct rt862_bank *b,unsigned slot){
#ifdef STYLEOS_OWNED_SHELL_865
 if(kr132_enabled(&b->dynamic_slots))return rt862_slot_const(b,slot)->extent;
 struct s846_extent e=b->extents[slot];
 if(e.code||e.data||e.stack)return e;
#else
 (void)b;(void)slot;
#endif
 return (struct s846_extent){.code=1,.data=1,.stack=1};
}
static inline struct s846_extent rt862_exec_extent(const struct rt862_bank *b,unsigned slot){
 struct s846_extent e=rt862_extent(b,slot);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const struct rt862_bank_slot *s=rt862_slot_const(b,slot);
 if(s->exec_stack_base||s->exec_stack_pages)return s846_thread_extent(e,s->exec_stack_base,s->exec_stack_pages);
#endif
 return e;
}
bool rt862_bank_init(struct rt862_bank *,struct dpr_service *,uint64_t,uint16_t,uint16_t);
bool rt862_bank_enter(const struct rt862_bank *,const struct dpr_service *,const struct rt862_selection *,uint64_t,struct up_context *);
/* Only after a real safe-root return, FP suspension and EOI. */
enum ps_status rt862_bank_tick(struct rt862_bank *,struct dpr_service *,const struct rt862_selection *,uint64_t,const struct rt860_tick *);
/* Narrow terminal adapter: exit INT80 or ordinary user #PF. No general ABI. */
enum ps_status rt862_bank_finish(struct rt862_bank *,struct dpr_service *,const struct rt862_selection *,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t);
/* Serialized safe-root admission into a vacant slot. Architecture must have
 * already established an independently audited mapping and FP context. */
/* Empty bank may reopen after all slots are retired; never reset PID or dispatch counters. */
bool rt862_bank_open(struct rt862_bank *,struct dpr_service *,uint64_t,uint16_t,uint16_t);
enum ps_status rt862_bank_admit(struct rt862_bank *,struct dpr_service *,uint64_t,unsigned,uint64_t,uint64_t,const char *,uint32_t *);
#ifdef STYLEOS_OWNED_SHELL_865
/* Trusted supervisor only; architecture proves safe CR3, IF=0, live lease
 * and quiescence. No fabricated dispatch or trap. READY or WAITING. */
enum ps_status rt865_bank_stop_ready(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,uint32_t,uint64_t,uint64_t,bool);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
enum ps_status rt132_bank_thread_terminal_extent(struct rt862_bank *,struct dpr_service *,uint64_t,unsigned,uint32_t,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t,size_t,struct s846_extent);
enum ps_status rt132_bank_thread_terminal(struct rt862_bank *,struct dpr_service *,uint64_t,unsigned,uint32_t,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t,size_t);
#endif
/* Kernel-only saved context transition, exact slot/PID/generation/root.
 * Does not prove or consume a wake event. No user ABI. */
enum ps_status rt865_bank_wait_state(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,uint32_t,uint64_t,uint64_t,bool);
/* Atomically publish/consume a wait receipt with the registry transition.
 * Broker independently proves readiness; never accept an untrusted token. */
enum ps_status rt865_bank_wait_event(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,uint32_t,uint64_t,uint64_t,enum rt865_wait_kind,uint64_t,bool);
#endif
#if defined(STYLEOS_DYNAMIC_RUNTIME_132) && defined(STYLEOS_OWNED_SHELL_865) && defined(STYLEOS_INTEGRATED_RUNTIME_864)
/* SMP context bridge. All callers MUST hold the same supervisor gate for
 * the entire call, including broker/FP/root mutations. No direct scheduler
 * or legacy bank calls while bound. Never hold the gate during CPL3.
 * Architecture independently authenticates CPU, IST, safe CR3 and FP save.
 * A syscall broker supplies its result only after validating the exact
 * caller and event; a wait is published without an intermediate READY. */
enum ps_status rt132_smp_bind(struct rt862_bank *,struct dpr_service *,struct ps_lane *,size_t);
enum ps_status rt132_smp_wave_bind(struct rt862_bank *,struct dpr_service *,struct ps_lane *,size_t);
/* Trusted already audited detached mapping and FP context; caller owns
 * exact slot and the external supervisor gate. No raw user pointers. */
enum ps_status rt132_smp_admit_context(struct rt862_bank *,struct dpr_service *,uint64_t,
 unsigned,uint64_t,uint64_t,const char *,struct s846_extent,const struct up_context *,uint32_t *);
enum ps_status rt132_smp_next(struct rt862_bank *,struct dpr_service *,uint32_t,struct ps_ticket *,struct up_context *);
enum ps_status rt132_smp_return(struct rt862_bank *,struct dpr_service *,uint32_t,struct ps_ticket,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t,bool,enum rt865_wait_kind,uint64_t,uint64_t,uint64_t);
enum ps_status rt132_smp_wake(struct rt862_bank *,struct dpr_service *,struct ps_ticket,enum rt865_wait_kind,uint64_t,uint64_t,uint64_t,bool);
enum ps_status rt132_smp_release(struct rt862_bank *,struct dpr_service *,struct ps_ticket);
#endif
/* Architecture must first revoke/scrub mappings, lease and FP state. */
enum ps_status rt862_bank_release(struct rt862_bank *,struct dpr_service *,uint64_t,unsigned,uint32_t,uint64_t,uint64_t);
#if (defined(STYLEOS_TEST_RUNTIME_SYSCALL_863) || defined(STYLEOS_OWNED_SHELL_865))
/* Admission from a trusted loader's already audited initial context.
 * Fixed S846 address bounds; no user pointer, loader or mapping authority.
 * The scheduler is quiescent. Validate before publishing PID or context.
 * Failure preserves registry, bank and output. */
enum ps_status rt863_bank_admit_initial(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,uint64_t,uint64_t,const char *,const struct up_context *,uint32_t *);
#if defined(STYLEOS_DYNAMIC_BACKING_CANDIDATE_132) && defined(STYLEOS_OWNED_SHELL_865)
#include <styleos/native_root_132.h>
#include <styleos/native_app_image_75.h>
/* Exact detached PM132 root and already staged ELF. Trusted serialized
 * caller independently proves safe CR3, IF=0, FP ownership, and package
 * authorization. Installed PM132 executor additionally audits the live
 * composed S850 supervisor root against the detached S842 base before
 * invoking this API; the base is a template, not the running CR3.
 * No CR3 activation or physical release in this API. */
enum ps_status rt132_bank_admit_image(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,const struct s842_root *,const struct s842_cache *,
 const struct nb132_bank *,const struct s846_guard *,const struct nr132_root *,
 const uint8_t *,size_t,const uint8_t[32],const char *,const struct up_context *,uint32_t *);
#endif
#if defined(STYLEOS_INTEGRATED_RUNTIME_864) || defined(STYLEOS_TEST_RUNTIME_IMAGE_ADMISSION_865)
#include <styleos/native_image_slot_865.h>
/* Trusted loader admission for the existing bounded three-page layout.
 * The architecture MUST independently audit the actual tables, current
 * arena lease and code provenance immediately before this call. Metadata
 * alone is not a hardware proof or authorization of a .tea package.
 * No write or process publication on refusal. */
enum ps_status rt865_bank_admit_image(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,const struct s846_root *,const struct s844_lease *,
 const struct nte_loaded *,const char *,const struct up_context *,uint32_t *);
#ifdef STYLEOS_OWNED_SHELL_865
#include <styleos/native_app_image_75.h>
/* Expanded staged image admission. Trusted architecture must first verify
 * actual PTEs, lease, staged image provenance and FP ownership. */
enum ps_status rt875_bank_admit_image(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,const struct s846_root *,const struct s844_lease *,
 const struct nai75_layout *,const char *,const struct up_context *,uint32_t *);
#endif
/* Kernel-owned request. The default zero GPR array is a native entry context;
 * no workload identity or expected instruction sites are required.
 * The reader and audit are trusted, serialized, non-mutating capabilities.
 * Caller owns the detached root, live lease, FP admission and all table
 * mappings; it must retire them on any refusal. A post-load refusal can
 * leave validated bytes in the unpublished lease, never a published PID.
 * Scratch is cleared after the read; outputs are committed only on success. */
struct rt865_launch_request {
 struct s865_image_source source;
 char name[PR_LABEL_BYTES];
 uint64_t gpr[15];
};
enum ps_status rt865_launch_prepared(struct rt862_bank *,struct dpr_service *,
 uint64_t,unsigned,const struct s846_root *,const struct s844_arena *,
 const struct s844_lease *,const struct rt865_launch_request *,
 uint8_t *,size_t,bool (*)(void *),void *,struct nte_loaded *,uint32_t *);
#endif
/* Supervisor-only, after authenticated safe-root return and FP suspension.
 * Nonterminal INT80 range/yield/unknown; no user-memory copy or I/O. */
enum ps_status rt863_bank_syscall(struct rt862_bank *,struct dpr_service *,
 const struct rt862_selection *,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t);
/* Common timer/syscall/terminal receipt; hardware proof belongs to caller. */
enum ps_status rt863_bank_event(struct rt862_bank *,struct dpr_service *,const struct rt862_selection *,uint64_t,const struct rt860_tick *,uint64_t);
#endif
#ifdef STYLEOS_TEST_RUNTIME_COOP_863
bool rt863_coop_enter(const struct rt862_bank *,const struct dpr_service *,
 const struct rt862_selection *,uint64_t,struct up_context *);
enum ps_status rt863_coop_commit(struct rt862_bank *,struct dpr_service *,
 const struct rt862_selection *,uint64_t,uint64_t,const struct s847_raw *,uint64_t,uint64_t);
#endif
#endif
