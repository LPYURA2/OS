#ifndef STYLEOS_NATIVE_EXTENT_POLICY_H
#define STYLEOS_NATIVE_EXTENT_POLICY_H
/* Bounded native ABI v1. Fixed virtual segments remain in separate 2 MiB
 * subtrees. Total physical arena capacity is unchanged; allocation can fail.
 * Legacy single-page loader still uses its own stricter contract. */
#define STYLEOS_NATIVE_CODE_PAGES 12u
#define STYLEOS_NATIVE_DATA_PAGES 16u
#define STYLEOS_NATIVE_STACK_PAGES 4u
#endif
