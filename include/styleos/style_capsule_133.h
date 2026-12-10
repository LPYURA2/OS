#ifndef STYLEOS_STYLE_CAPSULE_133_H
#define STYLEOS_STYLE_CAPSULE_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Canonical signed envelope. Stable snapshot reader, external trusted key.
 * Verification is read-only and grants no install or restore authority. */
enum { SC133_SIGNED=96, SC133_HEADER=160, SC133_RECORD=24,
       SC133_APP=1, SC133_DEPENDENCY=2, SC133_SETTINGS=3, SC133_DATA=4,
       SC133_DIRECTORY=1 };
enum sc133_status { SC133_OK, SC133_INVALID, SC133_AUTH, SC133_IO };
struct sc133_manifest { uint64_t records,bytes; uint8_t digest[64]; };
typedef bool (*sc133_read)(void *,uint64_t,uint8_t *,size_t);
enum sc133_status sc133_verify(sc133_read,void *,uint64_t,const uint8_t[32],struct sc133_manifest *);
#endif
