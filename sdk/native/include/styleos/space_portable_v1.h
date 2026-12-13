#ifndef STYLEOS_SPACE_PORTABLE_V1_H
#define STYLEOS_SPACE_PORTABLE_V1_H
#include <stdint.h>
#include <stdbool.h>
/* Opt-in schema namespace for self-contained, machine-independent logical
 * state. The application is responsible for excluding secrets, local object
 * IDs, process addresses, handles, grants, paths tied to a host, and external
 * required resources. No implicit permission or proof of portability.
 * Use the same full schema on CAPTURE and APPLY; validate all restored bytes.
 * Additional dependencies and referenced files need explicit inventory.
 * This is not a raw process image or a guarantee of hardware compatibility. */
#define STY_SPACE_PORTABLE_FLAG (UINT64_C(1)<<63)
static inline bool sty_space_portable_schema_valid(uint64_t schema){
 return (schema&STY_SPACE_PORTABLE_FLAG)!=0&&(schema&~STY_SPACE_PORTABLE_FLAG)!=0;
}
static inline uint64_t sty_space_portable_schema(uint64_t version){
 return version&&!(version&STY_SPACE_PORTABLE_FLAG)?version|STY_SPACE_PORTABLE_FLAG:0;
}
#endif
