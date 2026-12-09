#ifndef STYLEOS_NATIVE_CPU_ENTRY_132_H
#define STYLEOS_NATIVE_CPU_ENTRY_132_H
#include <styleos/process_entry_847.h>
#include <styleos/fx_context_849.h>
/* Hardware bridge record, owned and pinned by one logical CPU. Supervisor
 * mappings for this record, the saved kernel stack, code and the selected
 * IST pages must have identical physical identities under safe/child CR3.
 * Do not map the record as user accessible. GS on the kernel side addresses
 * this record; user GS base is zero and FSGSBASE/PCID/PGE are disabled.
 * The caller owns GDT/TSS/IDT, local APIC timer, IRQ retirement, and the
 * complete scheduler/FP transaction. No C runs under child CR3 here. */
struct s132_cpu_entry {
 uint64_t self,saved_sp,safe_root,child_root,kernel_ss,observed_root,cr2,frame_va;
 uint64_t receipt,ist_base;
 struct up_context context;
 struct s847_raw frame;
 struct s849_image kernel_fp,user_fp;
 uint64_t drain_lapic,drain_seen,enter_tsc,return_tsc;
};
_Static_assert(offsetof(struct s132_cpu_entry,self)==0,"cpu entry self");
_Static_assert(offsetof(struct s132_cpu_entry,saved_sp)==8,"cpu entry stack");
_Static_assert(offsetof(struct s132_cpu_entry,safe_root)==16,"cpu entry safe root");
_Static_assert(offsetof(struct s132_cpu_entry,child_root)==24,"cpu entry child root");
_Static_assert(offsetof(struct s132_cpu_entry,kernel_ss)==32,"cpu entry ss");
_Static_assert(offsetof(struct s132_cpu_entry,observed_root)==40,"cpu entry observed root");
_Static_assert(offsetof(struct s132_cpu_entry,cr2)==48,"cpu entry cr2");
_Static_assert(offsetof(struct s132_cpu_entry,frame_va)==56,"cpu entry frame va");
_Static_assert(offsetof(struct s132_cpu_entry,receipt)==64,"cpu entry receipt");
_Static_assert(offsetof(struct s132_cpu_entry,ist_base)==72,"cpu entry ist");
_Static_assert(offsetof(struct s132_cpu_entry,context)==80,"cpu entry context");
_Static_assert(offsetof(struct s132_cpu_entry,frame)==368,"cpu entry frame");
_Static_assert(offsetof(struct s132_cpu_entry,kernel_fp)==544,"cpu entry kernel FP");
_Static_assert(offsetof(struct s132_cpu_entry,user_fp)==1056,"cpu entry user FP");
_Static_assert(offsetof(struct s132_cpu_entry,drain_lapic)==1568,"cpu drain lapic");
_Static_assert(offsetof(struct s132_cpu_entry,drain_seen)==1576,"cpu drain receipt");
_Static_assert(offsetof(struct s132_cpu_entry,enter_tsc)==1584,"cpu entry tsc");
_Static_assert(offsetof(struct s132_cpu_entry,return_tsc)==1592,"cpu return tsc");
_Static_assert(sizeof(struct s132_cpu_entry)==1600,"cpu entry size");
/* MS x64 calling convention in the installed EFI kernel. The bridge
 * returns with IF clear, original safe root/stack, and a complete receipt.
 * Caller MUST authenticate receipt and retire timer before scheduler commit.
 * A failed hardware invariant is fail-stop, not an ordinary syscall error. */
void s132_cpu_enter(struct s132_cpu_entry *);
void s132_cpu_drain_wait(void),s132_cpu_drain_cli(void),s132_cpu_drain_entry(void);
void s132_cpu_call(void),s132_cpu_timer(void),s132_cpu_pf(void),s132_cpu_gp(void),s132_cpu_ud(void),s132_cpu_de(void),s132_cpu_db(void);
#endif
