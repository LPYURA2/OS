#ifndef STYLEOS_CAPSULE_REVIEW_133_H
#define STYLEOS_CAPSULE_REVIEW_133_H
#include <styleos/style_capsule_133.h>
#include <styleos/stylefs_directory64.h>
#include <styleos/native_tea_local_133.h>
/* Private supervisor workspace, not a user-facing permission or catalog entry.
 * Reader and cancellation callbacks must not alias/reenter this workspace.
 * A successful review covers the complete authenticated payload. The caller
 * still needs exact local consent, authenticated session, and durable commit.
 * All result rows are provisional until OK. On refusal, rows are cleared;
 * on RESOURCE, retry with workspace admitted from actual available memory. */
struct sc133_package_review {
 uint64_t ordinal,bytes;
 unsigned kind;
 char name[SD64_NAME+1];
 struct nta133_review tea;
};
enum sc133_review_status { SCR133_OK,SCR133_INVALID,SCR133_AUTH,SCR133_IO,
 SCR133_CANCELLED,SCR133_RESOURCE,SCR133_PACKAGE };
struct sc133_package_list { struct sc133_manifest manifest; size_t count; };
enum sc133_review_status sc133_review_packages(sc133_read,void *,uint64_t,
 const uint8_t[32],uint8_t *,size_t,struct sc133_package_review *,size_t,
 bool (*)(void *),void *,struct sc133_package_list *);
#endif
