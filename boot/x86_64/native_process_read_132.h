#ifndef STYLEOS_X64_NATIVE_PROCESS_READ_132_H
#define STYLEOS_X64_NATIVE_PROCESS_READ_132_H
#include <styleos/process_runtime.h>
/* Dynamic registry storage can relocate. Copy under the registry gate, then
 * keep the local value only; this does not pin the process, its context or
 * its mappings. Existing supervisor serialization remains mandatory. */
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#define S865_PROCESS_READ(name,registry,pid) \
 struct pr_entry name##_snapshot; \
 const struct pr_entry *name=pr_copy((registry),(pid),&name##_snapshot)?&name##_snapshot:0
static inline bool s865_process_exists(const struct pr_table *registry,uint32_t pid){
 struct pr_entry snapshot;
 return pr_copy(registry,pid,&snapshot);
}
#else
#define S865_PROCESS_READ(name,registry,pid) const struct pr_entry *name=pr_find((registry),(pid))
#define s865_process_exists(registry,pid) (pr_find((registry),(pid))!=0)
#endif
#endif
