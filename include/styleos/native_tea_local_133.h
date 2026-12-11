#ifndef STYLEOS_NATIVE_TEA_LOCAL_133_H
#define STYLEOS_NATIVE_TEA_LOCAL_133_H
#include <styleos/native_tea_admission_133.h>
#include <styleos/native_app_image_75.h>
/* Canonical v1 inspection for local third-party installation, not trust.
 * Title uses existing registry byte extent. No ambient permissions. */
enum { NTA133_SIGNED_HEADER=104 };
struct nta133_review { uint8_t package_sha[32],elf_sha[32]; char title[NTR104_NAME]; struct nai75_layout layout;
 bool signed_package; size_t payload_offset; uint8_t payload_sha[32],signer_sha[32]; };
/* Review either a canonical unsigned ZIP or a STYTSG01 envelope. The key
 * carried by an envelope is NOT a trusted publisher identity. Never fall
 * back to unsigned after a failed signature. package_sha covers all bytes. */
enum nta133_status nta133_review_package(const uint8_t *,size_t,struct nta133_review *);
enum nta133_status nta133_review_local(const uint8_t *,size_t,struct nta133_review *);
/* Supervisor binds explicit local consent to exact reviewed SHA-256. Only
 * genuinely unsigned packages use this path. A bad/unknown signature must
 * not silently downgrade here. No privilege, publisher trust or persistence. */
enum nta133_status nta133_admit_local(struct ntr104_registry *,const uint8_t *,size_t,const uint8_t[32],bool,bool,unsigned *);
#endif
