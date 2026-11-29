#ifndef STYLEOS_INSTALLED_MANIFEST_H
#define STYLEOS_INSTALLED_MANIFEST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Signed installed-generation envelope, independent of the old fixed-size
 * update disk. Reader must provide a stable snapshot for the whole operation.
 * The staging/boot caller must verify the durable copy before publishing or
 * executing it; a source verification alone does not authorize either. */
enum { IM_HEADER=512, IM_SIGNED=104, IM_SIGNATURE=64,
       IM_ARCH_X64=0x8664, IM_FS_ABI=1, IM_BOOT_ABI=1 };
struct im_manifest { uint64_t build,bytes; uint8_t digest[64]; };
typedef bool (*im_read)(void *,uint64_t,uint8_t *,size_t);
enum im_result { IM_OK, IM_INVALID, IM_AUTH, IM_CAPACITY, IM_IO };
enum im_result im_verify(im_read,void *,uint64_t total,uint64_t capacity,
                         const uint8_t key[32],struct im_manifest *);
/* Sequential producer supplies exact contiguous offsets and returns true
 * only after its own integrity checks (including the filesystem CRC).
 * Sink is provisional; never retain it after the producer returns. */
typedef bool (*im_sink)(void *,uint64_t,const uint8_t *,size_t);
typedef bool (*im_pump)(void *,im_sink,void *);
enum im_result im_verify_stream(im_pump,void *,uint64_t total,uint64_t capacity,
                                const uint8_t key[32],struct im_manifest *);
#endif
