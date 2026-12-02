#ifndef STYLEOS_PHYSICAL_MAPPING_132_H
#define STYLEOS_PHYSICAL_MAPPING_132_H
#include <styleos/boot_memory.h>
#include <stdbool.h>
/* Detached supervisor direct-map tree, x86-64 4-level, PAT slot 0 WB.
 * Caller MUST prove ownership and WB cache type of every range and of the
 * table storage, and retain all existing execution/MMIO/interrupt mappings
 * before activation. This does not activate CR3 or map arbitrary RAM. */
struct pm132_mapping { uint64_t va,pa,bytes; };
struct pm132_tables {
 uint64_t (*table)[512]; uint64_t pa; size_t capacity,used;
 unsigned pa_bits; bool ready;
};
/* Lower canonical half; 2 MiB leaves when both addresses are aligned.
 * 4 KiB edges. No user/exec/global permissions. Exact audit rejects extra
 * leaves, invalid links, shared subtrees, missing ranges and cache bits.
 * Scratch tables on failure are unpublished; input ranges must be immutable
 * and sorted by VA, physically disjoint. No fixed map or table count. */
bool pm132_map_build(struct pm132_tables *,const struct pm132_mapping *,size_t);
bool pm132_map_audit(const struct pm132_tables *,const struct pm132_mapping *,size_t);
#endif
