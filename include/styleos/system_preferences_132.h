#ifndef STYLEOS_SYSTEM_PREFERENCES_132_H
#define STYLEOS_SYSTEM_PREFERENCES_132_H
#include <styleos/stylefs_paged_object64.h>
/* Trusted supervisor only, serialized with other pool users. Never expose
 * the unrestricted mount or a caller-selected principal to applications.
 * Missing record means unconfigured, not a fabricated locale or user. */
enum sp132_language { SP132_EN=1, SP132_RU=2 };
struct sp132_preferences {
 uint8_t language, keyboard, region[2]; /* ASCII uppercase region code */
 int16_t utc_offset_minutes; /* fixed offset, not a DST zone database */
};
struct sp132_receipt { uint64_t mount, object, revision; };
bool sp132_valid(const struct sp132_preferences *);
/* PO64_END returns an absent receipt (mount,0,0), leaves settings unchanged.
 * Other failures publish neither settings nor receipt. */
enum po64_status sp132_read(struct po64_service *,struct sp132_preferences *,struct sp132_receipt *);
/* Read system preferences in an existing trusted unrestricted view.
 * PO64_END leaves settings unchanged. Publish only after outer audit. */
enum po64_status sp132_read_view(struct po132_view *,struct sp132_preferences *);
/* Exact compare-and-swap. No retry after uncertain durability. Successful
 * writes are visible to the next read, without any restart or cached copy. */
enum po64_status sp132_commit(struct po64_service *,struct sp132_receipt,const struct sp132_preferences *);
/* Personal preferences use a distinct record inside an already authenticated
 * profile mount. Never accept an account ID or path supplied by a native app.
 * Absent personal preferences inherit the supervisor's system defaults.
 * Same receipt/CAS contract as the system record. */
enum po64_status sp132_profile_read(struct po64_service *,struct sp132_preferences *,struct sp132_receipt *);
enum po64_status sp132_profile_commit(struct po64_service *,struct sp132_receipt,const struct sp132_preferences *);
/* Gregorian civil time helpers, UTC epoch seconds, years 1970..9999.
 * Not a hardware clock, does not claim RTC writes or DST support. */
struct sp132_date { uint16_t year; uint8_t month,day,hour,minute,second; };
bool sp132_utc(const struct sp132_date *,int16_t offset,int64_t *seconds);
bool sp132_local(int64_t seconds,int16_t offset,struct sp132_date *);
#endif
