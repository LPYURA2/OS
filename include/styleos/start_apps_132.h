#ifndef STYLEOS_START_APPS_132_H
#define STYLEOS_START_APPS_132_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Supervisor-only copied menu entry; no pointer or filesystem authority
 * escapes to the application. The selected exact revision is revalidated. */
struct start132_app { unsigned slot; uint32_t session; uint64_t parent,id,revision; char title[64]; bool local; uint64_t account,profile,epoch,bytes; uint8_t digest[32]; };
bool s132_start_apps_page(size_t offset,struct start132_app *,size_t capacity,size_t *count,bool *more);
bool s132_start_app_launch(const struct start132_app *);
/* Remove the exact local catalog entry only; never stop a process or erase user data. */
bool s132_start_app_remove(const struct start132_app *);
#endif
