#ifndef STYLEOS_NATIVE_TEA_ADMISSION_133_H
#define STYLEOS_NATIVE_TEA_ADMISSION_133_H
#include <styleos/native_tea_registry_104.h>
/* Supervisor-only admission of a new publisher-signed .tea. The key must
 * come from an independent current trust decision, never the package.
 * Caller validates manifest semantics, owns immutable buffers, serializes
 * registry access and enforces local profile policy and explicit consent.
 * This is not installation, persisted trust, execution or permission grant. */
enum { NTA133_MESSAGE_BYTES=48 };
enum nta133_status { NTA133_OK,NTA133_INVALID,NTA133_DENIED,NTA133_SIGNATURE,
 NTA133_PACKAGE,NTA133_DUPLICATE,NTA133_RESOURCE };
/* Signature message: 16-byte domain STYLEOS-TEA-SIG1, then SHA-256 of
 * the entire canonical .tea. The digest covers manifest and executable. */
void nta133_message(const uint8_t digest[32],uint8_t message[NTA133_MESSAGE_BYTES]);
enum nta133_status nta133_admit(struct ntr104_registry *,const uint8_t *,size_t,
 const struct nts_pin *,const char *,bool,const uint8_t[32],const uint8_t[64],bool,unsigned *);
#endif
