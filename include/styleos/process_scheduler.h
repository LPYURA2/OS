#ifndef STYLEOS_PROCESS_SCHEDULER_H
#define STYLEOS_PROCESS_SCHEDULER_H
#include <styleos/process_runtime.h>

/* Bounded cooperative dispatcher for the existing two-context user-mode
 * hardware demo. No timer IRQ, preemption or production desktop integration. */
/* Wide contract is currently host-only: the x86 hardware adapter still owns
 * exactly two roots, leases and FP contexts. Never enable this flag in an
 * existing guest image until the full architecture closure is generalized. */
#ifdef STYLEOS_KERNEL_CAPACITY_32
enum { PS_MAX_SLOTS = PR_MAX_PROCESSES };
#elif (defined(STYLEOS_TEST_FOUR_GUEST_864) || defined(STYLEOS_OWNED_SHELL_865))
enum { PS_MAX_SLOTS = 4 };
#elif defined(STYLEOS_TEST_WIDE_SCHEDULER_864)
enum { PS_MAX_SLOTS = PR_MAX_PROCESSES };
#else
enum { PS_MAX_SLOTS = 2 };
#endif
enum ps_status {
    PS_OK = 0, PS_ARGUMENT, PS_STATE, PS_FULL, PS_EMPTY, PS_EVIDENCE,
    PS_REGISTRY_ERROR, PS_EXHAUSTED
};
enum ps_event { PS_YIELD = 1, PS_EXIT = 2, PS_FAULT = 3 };
struct ps_slot { uint32_t pid; uint64_t handle, user_root;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
    /* Nonzero only after an authenticated SMP park. The dispatch serial
     * is the unique wait receipt, not a broker request ID. */
    uint64_t wait_serial;
    uint32_t wait_cpu;
#endif
};
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
/* Caller-owned CPU roster. Architecture supplies the live CPU identity and
 * validated trap/root evidence. A ticket is not a hardware attestation. */
struct ps_ticket { uint64_t serial,handle,user_root; uint32_t cpu_id,pid; unsigned slot; };
struct ps_lane { uint32_t cpu_id; struct ps_ticket active; };
struct ps_admitted { unsigned slot; uint32_t pid; };
#endif
struct ps_dispatcher {
    struct pr_table *registry;
    uint64_t safe_root;
    struct ps_slot slots[PS_MAX_SLOTS];
    struct kr132_table dynamic_slots;
    int current; /* -1 means kernel dispatcher */
    unsigned next, dispatches;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
    struct ps_lane *lanes;
    size_t lane_count;
    bool wave; /* temporary CPL3-only batch; no supervisor broker calls */
    uint64_t ticket_serial;
#endif
};
/* Opt-in backing for the serialized supervisor scheduler. The installed
 * runtime must not enable this until its context/root banks share the same
 * slot contract. Fixed-profile consumers keep their original backing. */
static inline unsigned ps_capacity(const struct ps_dispatcher *d){return kr132_enabled(&d->dynamic_slots)?d->dynamic_slots.capacity:PS_MAX_SLOTS;}
static inline struct ps_slot *ps_records(struct ps_dispatcher *d){return kr132_enabled(&d->dynamic_slots)?d->dynamic_slots.data:d->slots;}
static inline const struct ps_slot *ps_records_const(const struct ps_dispatcher *d){return kr132_enabled(&d->dynamic_slots)?d->dynamic_slots.data:d->slots;}
static inline const struct ps_slot *ps_slot_const(const struct ps_dispatcher *d,unsigned i){
 static const struct ps_slot empty={0};return i<ps_capacity(d)?&ps_records_const(d)[i]:&empty;
}
bool ps_configure(struct ps_dispatcher *,struct kr132_allocator);
/* All arguments come from the trusted kernel, never an app request. */
enum ps_status ps_init(struct ps_dispatcher *, struct pr_table *, uint64_t safe_root);
enum ps_status ps_register(struct ps_dispatcher *, unsigned slot,
                           uint64_t hardware_context_handle, uint64_t user_root,
                           uint32_t parent_pid, const char *name,
                           uint32_t *new_pid);
enum ps_status ps_next(struct ps_dispatcher *, unsigned *slot, uint32_t *pid);
/* Call only AFTER verifying the exception/trap frame and restoring SAFE root.
 * Does not inspect the hardware itself; the architecture layer owns that proof. */
enum ps_status ps_accept(struct ps_dispatcher *, unsigned slot,
                         uint64_t hardware_context_handle,
                         uint64_t observed_user_root, uint64_t observed_safe_root,
                         enum ps_event event);
enum ps_status ps_reap(struct ps_dispatcher *, unsigned slot,
                       uint64_t hardware_context_handle);
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
/* Bind/unbind only with external quiescence. Roster is pinned until unbind;
 * slot storage may relocate under the gate. No raw slot borrows, legacy or
 * direct registry transitions while bound. No lock held across execution.
 * Registry records do not pin hardware mappings or TLB entries. */
enum ps_status ps_smp_bind(struct ps_dispatcher *,struct ps_lane *,size_t);
enum ps_status ps_smp_unbind(struct ps_dispatcher *);
/* A quiescent legacy dispatcher may bind for a hardware execution wave.
 * Existing legacy waiters remain untouched; new waits are committed only
 * after all lanes and FP contexts have returned and the wave is unbound. */
enum ps_status ps_smp_wave_bind(struct ps_dispatcher *,struct ps_lane *,size_t);
/* Kernel-only online admission and metadata retirement. Caller owns valid,
 * unique hardware contexts and roots until safe architecture reclamation.
 * No global drain required; output remains unchanged on refusal. */
enum ps_status ps_smp_register(struct ps_dispatcher *,uint64_t handle,uint64_t user_root,
                               uint32_t parent,const char *name,struct ps_admitted *);
/* Exact slot already selected by the native mapping allocator. Same gate,
 * no global drain; reject aliases to the live CPU roster. */
enum ps_status ps_smp_register_at(struct ps_dispatcher *,unsigned slot,uint64_t handle,
                                  uint64_t root,uint32_t parent,const char *,uint32_t *);
/* Exact terminal root retirement. In bare x86 the dispatcher requires live
 * safe CR3 and PCID/PGE disabled for every SMP transaction. Caller still
 * owns all page mappings and must exclude shared mutable user roots. */
enum ps_status ps_smp_reap_root(struct ps_dispatcher *,struct ps_admitted,uint64_t handle,uint64_t root);
static inline bool ps_smp_root_state_ok(uint64_t safe,uint64_t live,uint64_t cr4){
    return safe&&!(safe&4095u)&&live==safe&&!(cr4&((1u<<7)|(1u<<17)));
}
enum ps_status ps_smp_reap(struct ps_dispatcher *,struct ps_admitted,uint64_t handle);
enum ps_status ps_smp_next(struct ps_dispatcher *,uint32_t cpu_id,struct ps_ticket *);
/* Safe-root read-only validation of the exact outstanding RUNNING ticket. */
bool ps_smp_ticket_live(struct ps_dispatcher *,struct ps_ticket);
enum ps_status ps_smp_accept(struct ps_dispatcher *,uint32_t cpu_id,struct ps_ticket,
                             uint64_t observed_user_root,uint64_t observed_safe_root,enum ps_event);
/* After authenticating a trap, saving the complete user context and
 * arming an independently validated broker wait, park without exposing
 * READY to another CPU. The caller must retain the exact dispatch ticket
 * as its wait receipt. No broker token or context pointer is trusted here.
 * Wake/stop may be delivered by a different supervisor CPU; callers must
 * publish syscall results and validate the event before completing a wait.
 * No simultaneous mutation of saved contexts or mappings is authorized. */
#ifdef STYLEOS_OWNED_SHELL_865
/* Account one authenticated timer quantum while returning to READY. */
enum ps_status ps_smp_tick(struct ps_dispatcher *,uint32_t,struct ps_ticket,uint64_t,uint64_t);
#endif
enum ps_status ps_smp_park(struct ps_dispatcher *,uint32_t cpu_id,struct ps_ticket,
                           uint64_t observed_user_root,uint64_t observed_safe_root);
enum ps_status ps_smp_wake(struct ps_dispatcher *,struct ps_ticket);
enum ps_status ps_smp_stop_waiting(struct ps_dispatcher *,struct ps_ticket);
#endif
#endif
