#ifndef STYLEOS_USER_ROOT_846_H
#define STYLEOS_USER_ROOT_846_H
#include <styleos/apic_root_842.h>
#include <styleos/physical_arena_844.h>
#include <styleos/native_extent_policy.h>
#define S846_IST UINT64_C(0x400000003000)
struct s846_guard { uint64_t pa[3]; };
#define S846_CODE UINT64_C(0x10000000)
#define S846_DATA UINT64_C(0x12000000)
#define S846_STACK UINT64_C(0x11000000)
#define S846_OWNER_A UINT32_C(0x8461)
#define S846_OWNER_B UINT32_C(0x8462)
#ifdef STYLEOS_KERNEL_CAPACITY_32
#if !(defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
#error expanded capacity requires generation-bound root metadata
#endif
#define S846_ROOT_COUNT 32u
#elif (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
#define S846_ROOT_COUNT 4u
#else
#define S846_ROOT_COUNT 2u
#endif
/* Trusted detached layout. A zero triple denotes a vacant slot in the
 * expanded sparse API. Fixed VAs and physical order code/data/stack. */
/* The three zero bases encode the original native ABI. A marked VM2 ELF
 * carries an independently validated code/data layout and a guarded stack
 * at the top of the supported lower canonical address space. The geometry
 * is copied by value through scheduler, FP and CPU-return transactions. */
struct s846_extent { unsigned code,data,stack; uint64_t code_va,data_va,stack_va; };
#define S846_USER_END (UINT64_C(1)<<47)
#define S846_PAGE UINT64_C(4096)
static inline bool s846_explicit(struct s846_extent e){return e.code_va||e.data_va||e.stack_va;}
static inline uint64_t s846_code(struct s846_extent e){return s846_explicit(e)?e.code_va:S846_CODE;}
static inline uint64_t s846_data(struct s846_extent e){return s846_explicit(e)?e.data_va:S846_DATA;}
static inline uint64_t s846_stack(struct s846_extent e){return s846_explicit(e)?e.stack_va:S846_STACK;}
static inline bool s846_same_extent(struct s846_extent a,struct s846_extent b){
 return a.code==b.code&&a.data==b.data&&a.stack==b.stack&&a.code_va==b.code_va&&a.data_va==b.data_va&&a.stack_va==b.stack_va;
}
static inline bool s846_extent_valid(struct s846_extent e){
 if(!e.code||!e.data||!e.stack||(uint64_t)e.code+e.data+e.stack>UINT32_MAX)return false;
 if(!s846_explicit(e))return e.code<=STYLEOS_RUNTIME_CODE_PAGES&&e.data<=STYLEOS_RUNTIME_DATA_PAGES&&e.stack<=STYLEOS_RUNTIME_STACK_PAGES;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 const uint64_t va[]={e.code_va,e.data_va,e.stack_va};
 const uint64_t bytes[]={e.code*S846_PAGE,e.data*S846_PAGE,e.stack*S846_PAGE};
 for(unsigned i=0;i<3;i++){
  if(va[i]<2*S846_PAGE||(va[i]& (S846_PAGE-1))||va[i]>=S846_USER_END-S846_PAGE||bytes[i]>S846_USER_END-S846_PAGE-va[i])return false;
  for(unsigned j=0;j<i;j++)if(va[i]-S846_PAGE<va[j]+bytes[j]+S846_PAGE&&va[j]-S846_PAGE<va[i]+bytes[i]+S846_PAGE)return false;
 }
 return true;
#else
 return false;
#endif
}
/* Execution-only geometry for a kernel-admitted independent thread stack.
 * Never use it to construct or release the initial image mapping. */
static inline struct s846_extent s846_thread_extent(struct s846_extent e,uint64_t base,unsigned pages){
 struct s846_extent v={.code=e.code,.data=e.data,.stack=pages,.code_va=s846_code(e),.data_va=s846_data(e),.stack_va=base};
 return s846_extent_valid(e)&&s846_extent_valid(v)?v:(struct s846_extent){0};
}
/* Three contiguous pages per process: code, data, stack. Both leases must
 * be live, distinct, and owned by their respective process. Caller has
 * admitted the scratch table storage and serialized against allocation.
 * This module never activates a root or executes user instructions. */
struct s846_root { struct pg_plan plan; struct pg_result built; bool ready;
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
 struct s844_lease lease;
#endif
};
bool s846_build(const struct s842_root *,const struct s842_cache *,
 const struct s844_arena *,const struct s844_lease [S846_ROOT_COUNT],unsigned id,const struct s846_guard *,
 uint64_t (*tables)[512],uint64_t tables_pa,struct s846_root *);
bool s846_audit(const struct s842_root *,const struct s842_cache *,
 const struct s844_arena *,const struct s844_lease [S846_ROOT_COUNT],unsigned id,const struct s846_guard *,const struct s846_root *);
/* Sparse admission: a zero lease denotes a vacant slot. All allocated
 * arena pages must be represented by live leases. The caller serializes
 * safe-root operations and separately proves nonoverlap of root tables.
 * Historical full-set APIs below retain their original contract. */
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s865_root_build(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],unsigned,const struct s846_guard *,uint64_t (*)[512],uint64_t,struct s846_root *);
bool s865_root_audit(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],unsigned,const struct s846_guard *,const struct s846_root *);
/* Expanded detached roots only. Every live lease has its exact extent;
 * all arena pages must be accounted for. Existing APIs remain three-page.
 * Caller proves table ownership and disjointness across all child roots. */
bool s875_root_build(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],const struct s846_extent [S846_ROOT_COUNT],
 unsigned,const struct s846_guard *,uint64_t (*)[512],uint64_t,struct s846_root *);
bool s875_root_audit(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],const struct s846_extent [S846_ROOT_COUNT],
 unsigned,const struct s846_guard *,const struct s846_root *);
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Exact detached table demand and exact-size build. Zero on invalid plan;
 * no table memory touched by demand. Caller proves allocated lease size. */
size_t s875_root_table_pages(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],const struct s846_extent [S846_ROOT_COUNT],unsigned,const struct s846_guard *);
bool s875_root_build_sized(const struct s842_root *,const struct s842_cache *,const struct s844_arena *,
 const struct s844_lease [S846_ROOT_COUNT],const struct s846_extent [S846_ROOT_COUNT],unsigned,const struct s846_guard *,
 uint64_t (*)[512],uint64_t,size_t,struct s846_root *);
#endif
/* Internal safe-root alias calculation. Caller must separately prove live
 * process identity, serialized safe CR3, and full page-table audit.
 * The output is not a user pointer or an authority to copy. */
uint64_t s875_data_pa(const struct s844_arena *,struct s844_lease,
                     struct s846_extent,uint64_t va,size_t bytes);
#endif
/* Verify all four detached roots in the wide host profile. */
#if (defined(STYLEOS_TEST_WIDE_ROOTS_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s846_audit_set(const struct s842_root *,const struct s842_cache *,
 const struct s844_arena *,const struct s844_lease [S846_ROOT_COUNT],
 const struct s846_guard *,const struct s846_root [S846_ROOT_COUNT]);
#else
/* Verify both detached roots together before an eventual transition. */
bool s846_audit_pair(const struct s842_root *,const struct s842_cache *,
 const struct s844_arena *,const struct s844_lease [S846_ROOT_COUNT],const struct s846_guard *,const struct s846_root *,const struct s846_root *);
#endif
#endif
