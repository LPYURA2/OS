#ifndef STYLEOS_EXPLORER_SCOPE_111_H
#define STYLEOS_EXPLORER_SCOPE_111_H
#include <styleos/native_file_85.h>
/* Trusted serialized adapter; supervisor authorizes directory and identity.
 * No raw user pointers, public syscall, or authority from supplied IDs.
 * Any mutation/remount invalidates the snapshot. */
/* Stable ID cursor, bounded by the validated hierarchy, not a path array. */
struct ex111_path {uint64_t root,current,depth;uint8_t proof[32];};
/* Optional supervisor-owned provider; no application-supplied callback or context.
 * Caller binds one shared service to admitted private-profile scopes only.
 * Lifetime must outlive the scope. No automatic transfer to another mount. */
typedef enum po64_status (*ex168_move_provider)(void *,struct po64_service *,
 const struct usr_runtime *,const struct po64_row *,const struct sd64_key *);
struct ex111_scope {
 struct po64_service *fs;
 const struct usr_runtime *users;
 struct nf85_owner owner;
 struct po64_snapshot snapshot;
 uint64_t directory_root,current,depth;
 bool active,edit_allowed;
 ex168_move_provider move_provider;
 void *move_context;
 /* Private source ticket; no raw path or capability from the client. */
 struct po64_row clip;
 struct po64_snapshot clip_at;
 uint64_t clip_ordinal;
 unsigned clip_op;
};
enum po64_status ex111_open(struct ex111_scope *,struct po64_service *,const struct usr_runtime *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status ex111_row(struct ex111_scope *,uint32_t,uint64_t,uint64_t,uint64_t,struct po64_row *);
enum po64_status ex111_enter(struct ex111_scope *,uint32_t,uint64_t,uint64_t,uint64_t);
enum po64_status ex111_up(struct ex111_scope *,uint32_t,uint64_t,uint64_t);
bool ex111_authorized(const struct ex111_scope *,uint32_t,uint64_t,uint64_t);
/* Supervisor-only explicit namespace permission on ID-managed RW volume.
 * Edit takes exact observed object identity, current ordinal and name.
 * Move destination is an already admitted ancestor index, not a raw ID.
 * Copy/move tickets bind a file or directory to this exact scope/snapshot;
 * directory copy is bounded and uses a distinct staging name; paste
 * targets only the current admitted directory. Single-use, no overwrite.
 * Explicit deletion of a selected directory removes its subtree in one
 * paired commit. No raw block or file-data grant. */
enum ex119_op { EX119_FILE=1, EX119_DIRECTORY, EX119_RENAME, EX119_DELETE, EX119_MOVE_UP, EX131_COPY_FILE, EX131_MARK_COPY, EX131_MARK_MOVE, EX131_PASTE, EX131_CROSS_PASTE, EX212_DELETE_PERMANENT };
enum po64_status ex168_bind_move_provider(struct ex111_scope *,ex168_move_provider,void *);
enum po64_status ex119_allow_edit(struct ex111_scope *,uint32_t,uint64_t,uint64_t);
enum po64_status ex119_edit(struct ex111_scope *,uint32_t,uint64_t,uint64_t,
 unsigned op,uint64_t ordinal,uint64_t expected_id,uint64_t expected_revision,
 unsigned ancestor,const uint8_t *name,size_t name_bytes);
/* Read-only exact move receipt for the external serialized supervisor.
 * No filesystem mutation, callback, grant or clipboard consumption.
 * END means the operation is not a supported regular-file move.
 * No application-supplied receipt is accepted. */
struct ex178_move_plan {
 struct po64_snapshot at;struct nf85_owner owner;
 struct po64_row source;struct sd64_key destination;
 bool retain_file; /* trusted planner only; destination is system-derived */
};
enum po64_status ex178_plan_move(struct ex111_scope *,uint32_t,uint64_t,uint64_t,
 unsigned,uint64_t,uint64_t,uint64_t,unsigned,const uint8_t *,size_t,struct ex178_move_plan *);
enum po64_status ex131_edit_start(struct ex111_scope *,uint32_t,uint64_t,uint64_t,
 unsigned,uint64_t,uint64_t,uint64_t,unsigned,const uint8_t *,size_t,struct po131_tree *,struct pp131_copy *,bool);
/* Revalidate same mount and explicit root; discard old path and ordinals.
 * Only ID-managed volumes allow refresh after external namespace change. */
enum po64_status ex119_refresh(struct ex111_scope *,uint32_t,uint64_t,uint64_t);
/* Supervisor-only park/rebind: actual ancestry and digest are rechecked
 * after new mount admission. Not a user-supplied locator or grant. */
enum po64_status ex111_capture_path(struct ex111_scope *,struct ex111_path *);
enum po64_status ex111_restore_path(struct ex111_scope *,const struct ex111_path *);
/* Scoped live history: advance exactly one edge toward a previously
 * observed descendant, only if its full chain and current ancestor match. */
enum po64_status ex161_follow_path(struct ex111_scope *,const struct ex111_path *);
/* Query the actual visible directory entry at the current cursor. */
enum po64_status ex161_path_label(struct ex111_scope *,struct po64_row *,uint64_t *ordinal);
/* Trusted worker only: exact visible file in the admitted directory, with
 * the caller's observed snapshot and identity. No arbitrary path, WRITE
 * permission, cross-volume delegation or gesture authorization here.
 * Supervisor must authenticate the drag and retire the returned grant. */
enum po64_status ex133_grant_read(struct ex111_scope *,struct nf85_service *,
 uint32_t,uint64_t,uint64_t,struct po64_snapshot,uint64_t directory,
 uint64_t ordinal,uint64_t id,uint64_t revision,uint64_t bytes,uint64_t *token);
enum po64_status ex133_grant_read_named(struct ex111_scope *,struct nf85_service *,
 uint32_t,uint64_t,uint64_t,struct po64_snapshot,uint64_t directory,
 uint64_t ordinal,uint64_t id,uint64_t revision,uint64_t bytes,uint64_t *token,struct sd64_key *name);
void ex111_close(struct ex111_scope *);
#endif
