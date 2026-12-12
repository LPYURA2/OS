#ifndef STYLEOS_START_APPS_132_H
#define STYLEOS_START_APPS_132_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Supervisor-only copied menu entry; no pointer or filesystem authority
 * escapes to the application. The selected exact revision is revalidated. */
struct start132_app { unsigned slot; uint32_t session; uint64_t parent,id,revision; char title[64]; bool local; uint64_t account,profile,epoch,bytes; uint8_t digest[32]; };
/* Capsule target is a trusted supervisor selection, not an installation
 * origin or a removal grant. Built-in IDs are stable internal identities;
 * catalog identity is the exact admitted entry. No store/download flag. */
enum s133_capsule_target_kind { S133_CAPSULE_CATALOG=1, S133_CAPSULE_BUILTIN=2 };
enum s133_capsule_builtin { S133_CAPSULE_EXPLORER=1, S133_CAPSULE_EDITOR=2,
 S133_CAPSULE_NOTES=3, S133_CAPSULE_TASKS=4 };
struct s133_capsule_target {enum s133_capsule_target_kind kind;
 enum s133_capsule_builtin builtin;struct start132_app catalog;};
enum s133_capsule_begin_result {S133_CAPSULE_REJECTED=0,S133_CAPSULE_OPENED=1,S133_CAPSULE_UNSUPPORTED=2};
bool s132_start_apps_page(size_t offset,struct start132_app *,size_t capacity,size_t *count,bool *more);
bool s132_start_app_launch(const struct start132_app *);
/* Remove the exact local catalog entry only; never stop a process or erase user data. */
bool s132_start_app_remove(const struct start132_app *);
#endif
