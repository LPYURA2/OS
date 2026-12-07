#ifndef STYLEOS_BOOT_MEMORY_H
#define STYLEOS_BOOT_MEMORY_H

#include <stddef.h>
#include <stdint.h>
#include "styleos/boot_info.h"

/* Diagnostic only. No address in this map has been granted to an allocator. */
#define BOOT_MEMORY_PAGE UINT64_C(4096)
#define BOOT_MEMORY_INPUT_MAX 256u
#define BOOT_MEMORY_RANGE_MAX 256u
#define BOOT_DTB_MAX (16u * 1024u * 1024u)

struct boot_range { uint64_t start, end; };
struct bm_efi_index_entry;
struct bm_efi_table_span;
struct bm_efi_table_storage {
    struct bm_efi_table_span *spans;
    size_t capacity;
    uint8_t *bits;
    size_t bytes;
};
/* Dedicated, page-aligned storage for three normalized range vectors.
 * Firmware allocation owns every byte of backing. The vectors remain mapped
 * read-only in the installed roots; historical profiles use inline arrays. */
struct bm_range_storage {
    struct boot_range *base;
    size_t capacity;
    struct boot_range backing;
};
static inline size_t bm_range_bytes(size_t capacity){
    if(!capacity||capacity>(SIZE_MAX-(BOOT_MEMORY_PAGE-1))/(3*sizeof(struct boot_range)))return 0;
    return (3*capacity*sizeof(struct boot_range)+BOOT_MEMORY_PAGE-1)&~(size_t)(BOOT_MEMORY_PAGE-1);
}
struct boot_memory_map {
    struct boot_range ram[BOOT_MEMORY_INPUT_MAX];
    struct boot_range reserved[BOOT_MEMORY_INPUT_MAX];
    struct boot_range candidates[BOOT_MEMORY_RANGE_MAX];
    size_t nr_ram, nr_reserved, nr_candidates;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    /* Private, inherited-root-only firmware allocation. Keep the historical
     * diagnostic layout unchanged for independent binary and UART verifiers. */
    struct bm_efi_index_entry *uefi_index;
    size_t uefi_index_capacity;
    struct bm_efi_table_storage uefi_tables;
    struct bm_range_storage uefi_ranges;
#endif
};

#ifdef STYLEOS_CLEAN_INSTALLED_130
#define BM_RAM(m) ((m)->uefi_ranges.base?(m)->uefi_ranges.base:(m)->ram)
#define BM_RESERVED(m) ((m)->uefi_ranges.base?(m)->uefi_ranges.base+(m)->uefi_ranges.capacity:(m)->reserved)
#define BM_CANDIDATES(m) ((m)->uefi_ranges.base?(m)->uefi_ranges.base+2*(m)->uefi_ranges.capacity:(m)->candidates)
static inline size_t bm_input_capacity(const struct boot_memory_map *m){return m->uefi_ranges.base?m->uefi_ranges.capacity:BOOT_MEMORY_INPUT_MAX;}
static inline size_t bm_candidate_capacity(const struct boot_memory_map *m){return m->uefi_ranges.base?m->uefi_ranges.capacity:BOOT_MEMORY_RANGE_MAX;}
static inline int bm_storage_shape(struct bm_range_storage s){
    if(!s.base)return !s.capacity&&!s.backing.start&&!s.backing.end;
    size_t bytes=bm_range_bytes(s.capacity);uintptr_t a=(uintptr_t)s.base;
    return bytes&&!(a&(BOOT_MEMORY_PAGE-1))&&bytes<=UINTPTR_MAX-a&&s.backing.start==a&&s.backing.end==a+bytes;
}
#else
#define BM_RAM(m) ((m)->ram)
#define BM_RESERVED(m) ((m)->reserved)
#define BM_CANDIDATES(m) ((m)->candidates)
static inline size_t bm_input_capacity(const struct boot_memory_map *m){(void)m;return BOOT_MEMORY_INPUT_MAX;}
static inline size_t bm_candidate_capacity(const struct boot_memory_map *m){(void)m;return BOOT_MEMORY_RANGE_MAX;}
#endif
static inline int bm_map_shape(const struct boot_memory_map *m){
    if(!m)return 0;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(!bm_storage_shape(m->uefi_ranges))return 0;
#endif
    return m->nr_ram<=bm_input_capacity(m)&&m->nr_reserved<=bm_input_capacity(m)&&m->nr_candidates<=bm_candidate_capacity(m);
}

enum boot_memory_error {
    BM_OK, BM_RANGE, BM_OVERFLOW, BM_LIMIT, BM_CONFLICT, BM_EMPTY,
    BM_UEFI_FORMAT, BM_FDT_FORMAT, BM_FDT_UNSUPPORTED, BM_METADATA
};

struct boot_memory_live {
    struct boot_range image, stack, handoff, source;
};

/* Internal read-only evidence after successful diagnostic normalization. The
 * workspace covers the map and this snapshot, both reserved in the image.
 * This does not transfer ownership of any candidate range. */
struct boot_memory_evidence {
    struct boot_memory_live live;
    struct boot_range workspace;
    const struct boot_memory_map *map;
};

enum boot_memory_error bm_extent(uint64_t base, uint64_t size,
                                 struct boot_range *out);
enum boot_memory_error bm_add(struct boot_memory_map *, uint64_t base,
                              uint64_t size, int reserved);
enum boot_memory_error bm_normalize(struct boot_memory_map *);
enum boot_memory_error bm_uefi_parse_indexed(struct boot_memory_map *, const void *,
                                    size_t size, size_t stride, uint32_t version,
                                    struct bm_efi_index_entry *, size_t capacity);
enum boot_memory_error bm_uefi_parse(struct boot_memory_map *, const void *,
                                     size_t size, size_t stride, uint32_t version);
enum boot_memory_error bm_fdt_parse(struct boot_memory_map *, const void *,
                                    size_t available, uint32_t *total_size);
int bm_ram_contains(const struct boot_memory_map *, struct boot_range);

/* The platform collector supplies validated ranges and the exact live extents.
 * The common kernel adds all live extents before normalizing. */
enum boot_memory_error boot_memory_collect(const struct boot_info *,
                                            struct boot_memory_map *,
                                            struct boot_memory_live *);
const struct boot_memory_evidence *boot_memory_diagnose(const struct boot_info *);

#endif
