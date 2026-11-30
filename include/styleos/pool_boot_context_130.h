#ifndef STYLEOS_POOL_BOOT_CONTEXT_130_H
#define STYLEOS_POOL_BOOT_CONTEXT_130_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Separate versioned pre-EBS receipt. Not Secure Boot, a secret, a
 * capability or proof of the physical disk. The consumer must re-admit
 * the exact device and canonical signed object before writable mounting.
 * No firmware callback or retained firmware pointer. */
#define PG130_BOOT_MAGIC UINT64_C(0x3130435059545353)
#define PG130_BOOT_VERSION 1u
struct pg130_boot_context {
    uint64_t magic;
    uint32_t version,size;
    uint64_t parent,journal_sequence,transaction,fs_sequence,object,revision;
    uint64_t build,bytes,disk_sectors,pool_first,pool_sectors;
    uint8_t disk_id[16],control_id[16],pool_id[16],public_key[32],digest[64];
};
_Static_assert(sizeof(struct pg130_boot_context)==248,"single-pool boot context ABI");
_Static_assert(offsetof(struct pg130_boot_context,parent)==16&&
               offsetof(struct pg130_boot_context,digest)==184,"single-pool boot context layout");
static inline bool pg130_nonzero(const uint8_t *p,size_t n){
    uint8_t any=0;for(size_t i=0;i<n;i++)any|=p[i];return any!=0;
}
static inline bool pg130_context_shape(const struct pg130_boot_context *c){
    return c&&c->magic==PG130_BOOT_MAGIC&&c->version==PG130_BOOT_VERSION&&
        c->size==sizeof *c&&c->parent&&c->journal_sequence&&c->fs_sequence&&
        c->object>3&&c->revision&&c->build&&c->bytes>=128&&
        c->pool_first&&c->pool_sectors&&c->pool_first<c->disk_sectors&&
        c->pool_sectors<=c->disk_sectors-c->pool_first&&
        c->disk_sectors-c->pool_first-c->pool_sectors==33&&
        pg130_nonzero(c->disk_id,16)&&pg130_nonzero(c->control_id,16)&&
        pg130_nonzero(c->pool_id,16)&&pg130_nonzero(c->public_key,32)&&pg130_nonzero(c->digest,64);
}
const struct pg130_boot_context *installed_pool_boot_context(void);
#endif
