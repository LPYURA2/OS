#ifndef STYLEOS_STYLE_CAPSULE_133_H
#define STYLEOS_STYLE_CAPSULE_133_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Canonical signed envelope. Stable snapshot reader, external trusted key.
 * Verification is read-only and grants no install or restore authority. */
enum { SC133_SIGNED=96, SC133_HEADER=160, SC133_RECORD=24, SC133_PUBLIC_KEY=32,
       SC133_APP=1, SC133_DEPENDENCY=2, SC133_SETTINGS=3, SC133_DATA=4,
       SC133_DIRECTORY=1 };
enum sc133_status { SC133_OK, SC133_INVALID, SC133_AUTH, SC133_IO, SC133_CANCELLED };
struct sc133_manifest { uint64_t records,bytes; uint8_t digest[64]; uint64_t format; };
typedef bool (*sc133_read)(void *,uint64_t,uint8_t *,size_t);
enum sc133_status sc133_verify(sc133_read,void *,uint64_t,const uint8_t[32],struct sc133_manifest *);
/* Counts and allocation requirements derived only from a successfully
 * authenticated complete record stream. Counts are not installation consent.
 * No caller quota, no archive-sized allocation. */
struct sc133_shape {struct sc133_manifest manifest;uint64_t packages,package_max,settings,data,paths;};
enum sc133_status sc133_inspect(sc133_read,void *,uint64_t,const uint8_t[32],struct sc133_shape *);
/* Exact authenticated record inventory. The caller allocates from a prior
 * verified shape; all spans are private/disjoint. On refusal neither rows
 * nor names may be used. No payload data is retained. */
struct sc133_record_review {uint64_t name_offset,name_bytes,data_bytes;uint32_t kind,flags;};
enum sc133_status sc133_inventory(sc133_read,void *,uint64_t,const uint8_t[32],const struct sc133_shape *,
 struct sc133_record_review *,size_t,uint8_t *,size_t);
/* Portable v2 contains a public key footer. This returns an UNTRUSTED
 * candidate only: it is not publisher authentication or install consent.
 * Callers must verify the whole archive with the exact returned key. */
enum sc133_status sc133_candidate_key(sc133_read,void *,uint64_t,uint8_t[32]);
/* Supervisor-only export from explicitly admitted, immutable records. The
 * destination must be a fresh private staging object, never a published file.
 * Signer holds the key externally. Successful verification authorizes no
 * publication; caller owns durable commit, cancellation and staging cleanup. */
struct sc133_entry { uint32_t kind, flags; const uint8_t *name; size_t name_bytes; uint64_t data_bytes; };
struct sc133_export_ops {
    void *source, *stage, *authority;
    bool (*describe)(void *,uint64_t,struct sc133_entry *);
    bool (*data)(void *,uint64_t,uint64_t,uint8_t *,size_t);
    bool (*write)(void *,uint64_t,const uint8_t *,size_t);
    sc133_read readback;
    bool (*sign)(void *,const uint8_t[SC133_SIGNED],uint8_t[64]);
    bool (*cancelled)(void *);
};
enum sc133_status sc133_export(const struct sc133_export_ops *,uint64_t,const uint8_t[32],struct sc133_manifest *);
/* Streaming variant: source emits one record in exact increasing offsets.
 * Sink refusal must terminate the producer; no storage reentry. This allows
 * large selected StyleFS files to pass once, without a whole-file buffer. */
typedef bool (*sc133_sink)(void *,uint64_t,const uint8_t *,size_t);
typedef bool (*sc133_stream)(void *,uint64_t,sc133_sink,void *);
enum sc133_status sc133_export_stream(const struct sc133_export_ops *,sc133_stream,uint64_t,const uint8_t[32],struct sc133_manifest *);
/* Same record stream, self-contained public key footer. Existing v1 remains
 * readable with an externally supplied trusted key. */
enum sc133_status sc133_export_stream_portable(const struct sc133_export_ops *,sc133_stream,uint64_t,const uint8_t[32],struct sc133_manifest *);
/* State-only portable envelope (STYCAP03). It carries no executable or
 * dependency records and is deliberately rejected by the v1/v2 installer.
 * Identity is opaque and must be obtained from a trusted app provider, not
 * the displayed name. Native v1 providers may use an exact package digest;
 * built-in providers use a stable system-issued identity. A schema number
 * is nonzero and exact until a provider explicitly supports migration.
 * These functions authenticate a stream; they grant no permission to apply
 * it, install anything, or treat its self-contained key as publisher trust. */
enum { SC133_STATE_TARGET=5, SC133_STATE_CATALOG=1, SC133_STATE_BUILTIN=2,
 SC133_STATE_TARGET_BYTES=40 };
struct sc133_state_target {uint32_t kind,schema;uint8_t identity[32];};
struct sc133_state_manifest {struct sc133_manifest manifest;struct sc133_state_target target;uint64_t settings,data,paths;};
enum sc133_status sc133_state_candidate_key(sc133_read,void *,uint64_t,uint8_t[32]);
enum sc133_status sc133_state_verify(sc133_read,void *,uint64_t,const uint8_t[32],struct sc133_state_manifest *);
/* Match the complete target identity and schema before a provider can even
 * consider applying selected records. On any failure leave output unchanged. */
enum sc133_status sc133_state_verify_for(sc133_read,void *,uint64_t,const uint8_t[32],
 const struct sc133_state_target *,struct sc133_state_manifest *);
/* Exact authenticated state records only; the fixed target record is
 * returned in manifest, not in rows. Sizes derive from prior state verify.
 * Clear all provisional rows/names on any source or identity change. */
enum sc133_status sc133_state_inventory(sc133_read,void *,uint64_t,const uint8_t[32],
 const struct sc133_state_manifest *,struct sc133_record_review *,size_t,uint8_t *,size_t);
/* count is the number of selected SETTINGS/DATA records (at least one).
 * Codec writes the target record itself. Callback ordinals start at zero
 * and never include the target. Staging and key custody follow v2. */
enum sc133_status sc133_state_export_stream(const struct sc133_export_ops *,sc133_stream,uint64_t,
 const struct sc133_state_target *,const uint8_t[32],struct sc133_state_manifest *);
/* Supervisor-only replay of a reviewed v3 envelope into a provider's private
 * transaction. All arguments originate in trusted review/provider state, not
 * in an application syscall. No callback may expose staged bytes or mutate
 * live settings before publish. Treat bytes as unauthenticated raw staging
 * data until publish; callbacks must not parse, execute, or reenter the source.
 * publish must atomically recheck provider
 * identity, schema, session, conflicts and revision, or refuse. discard must
 * release the private stage on every path (even failed begin or successful
 * publish), never roll back a committed transaction. No automatic retry of
 * an uncertain publish. The codec does not implement a provider or storage. */
struct sc133_state_apply_ops {
 void *ctx;
 bool (*begin)(void *,const struct sc133_state_target *);
 bool (*record)(void *,uint64_t,const struct sc133_entry *);
 bool (*write)(void *,uint64_t,uint64_t,const uint8_t *,size_t);
 enum sc133_status (*publish)(void *);
 void (*discard)(void *);
 bool (*cancelled)(void *);
};
enum sc133_status sc133_state_apply_reviewed(sc133_read,void *,uint64_t,const uint8_t[32],
 const struct sc133_state_target *,const struct sc133_state_manifest *,
 const struct sc133_record_review *,size_t,const uint8_t *,size_t,bool,const struct sc133_state_apply_ops *);
/* Workspace capsule v4 (STYCAP04). Separate authenticated envelope; the
 * v1/v2 installer and v3 provider reject it. Header field at 16 is the
 * nonempty portable manifest byte length, at 24 the entire body length
 * (manifest followed by payload); SHA-512 covers both, Ed25519 signs
 * the header, public key footer is only a candidate, not publisher trust.
 * This layer does NOT decode or admit manifest records, check individual
 * payload identities, approve import or publish a file. Reader must remain
 * an immutable snapshot across verification and subsequent review. */
struct sc133_workspace_manifest {uint64_t manifest_bytes,body_bytes;uint8_t digest[64];};
enum sc133_status sc133_workspace_candidate_key(sc133_read,void *,uint64_t,uint8_t[32]);
enum sc133_status sc133_workspace_verify(sc133_read,void *,uint64_t,const uint8_t[32],struct sc133_workspace_manifest *);
struct sc133_workspace_ops {
 void *source,*stage,*authority;
 sc133_read body;
 bool (*write)(void *,uint64_t,const uint8_t *,size_t);
 sc133_read readback;
 bool (*sign)(void *,const uint8_t[SC133_SIGNED],uint8_t[64]);
 bool (*cancelled)(void *);
};
/* Fresh private staging object only. Source is a frozen complete body;
 * output assigned only after complete signed readback. Caller discards
 * stage on every failure, including cancellation after header write. */
enum sc133_status sc133_workspace_export(const struct sc133_workspace_ops *,uint64_t manifest_bytes,
 uint64_t body_bytes,const uint8_t[32],struct sc133_workspace_manifest *);
/* Push variant for a verified filesystem stream. Offsets are relative to
 * the complete body and must be contiguous. No full-file allocation or
 * repeated range scans. The stage must not reenter the source filesystem. */
typedef bool (*sc133_workspace_stream)(void *,sc133_sink,void *);
enum sc133_status sc133_workspace_export_stream(const struct sc133_workspace_ops *,sc133_workspace_stream,
 uint64_t,uint64_t,const uint8_t[32],struct sc133_workspace_manifest *);
#endif
