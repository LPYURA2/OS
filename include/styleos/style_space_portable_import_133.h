#ifndef STYLEOS_SPACE_PORTABLE_IMPORT_133_H
#define STYLEOS_SPACE_PORTABLE_IMPORT_133_H
#include <styleos/style_capsule_session_133.h>
#include <styleos/style_space_portable_wire_133.h>
/* Private read-only review of an ordinary workspace capsule file.
 * No admission, installation or authority from its embedded signer.
 * Zero initialize; never copy a live ticket. All buffers are owned by the
 * serialized supervisor. Cancel on mount, sequence or session change. */
enum sp133_pi_target_kind {SP133_PI_NEW=1,SP133_PI_EXISTING,SP133_PI_BLOCKED,SP133_PI_PROTECTED_PENDING};
struct sp133_pi_target {enum sp133_pi_target_kind kind;struct po64_row existing;};
enum sp133_pi_package_kind {SP133_PI_PACKAGE_MISSING=1,SP133_PI_PACKAGE_EXACT};
struct sp133_pi_package {uint64_t offset;struct nta133_review tea;enum sp133_pi_package_kind installed;};
struct sp133_pi_review {
 struct sc133_disk_ticket disk;
 struct nas133_job_memory memory;
 struct nas133_binding actor;struct po64_snapshot snapshot;
 uint8_t key[32];struct sp133_pw_shape shape;
 struct sp133_pw_buffers buffers;struct sp133_pw_reviewed decoded;
 struct sp133_pi_package *packages;struct sp133_pi_target *targets;
 struct sp133_pi_target space;
 bool pending,destination_reviewed;
};
/* Existing profile entries require explicit conflict review even if the
 * type matches. Protected application state and installed package conflicts
 * are deliberately unresolved until the destination catalog review.
 * No file or catalog mutation occurs here. */
enum po64_status sp133_pi_prepare(struct po64_service *,const struct usr_runtime *,
 const struct po64_row *,struct pp96_reader *,struct nas133_job_memory,
 sp133_pm_provider,void *,bool (*)(void *),void *,struct sp133_pi_review *);
/* Resolves protected destinations in a serialized read-only excursion.
 * Caller quiesces/rebinds normal storage contexts even on refusal. On
 * failure the ticket is retired. No implicit reuse/overwrite consent;
 * even EXACT packages need a reviewed group publication policy. */
enum po64_status sp133_pi_review_destination(struct po64_service *,const struct usr_runtime *,
 struct sp133_pi_review *,bool (*)(void *),void *);
bool sp133_pi_live(struct po64_service *,const struct usr_runtime *,const struct sp133_pi_review *);
void sp133_pi_cancel(struct sp133_pi_review *);
#endif
