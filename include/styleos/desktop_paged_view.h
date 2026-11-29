#ifndef STYLEOS_DESKTOP_PAGED_VIEW_H
#define STYLEOS_DESKTOP_PAGED_VIEW_H
#include <styleos/stylefs_paged_object64.h>
#include <styleos/desktop_v0.h>
/* Trusted desktop-only read-only cached view; no disk grants or user ABI.
 * Bounded first page, explicit truncation, no filesystem I/O in renderer. */
enum { DP41_ROWS=16 };
struct dp41_view {struct po64_row rows[DP41_ROWS];unsigned count,selected;bool more,valid;uint64_t parent,first;};
const struct dp41_view *s41_root_view(void);
/* Trusted shell dispatch: arrows select, Enter opens folder, Backspace
 * goes up; PageUp/PageDown fetch bounded pages. No disk I/O in draw. */
bool s42_navigate(unsigned key);
bool s42_select(unsigned row,bool open);
bool desk_fs_paged_click(const struct dp41_view *,struct desk_box,int x,int y);
void desk_fs_paged_root_draw(const struct dp41_view *,struct desk_box);
/* Trusted read-only text handoff. The receiver's buffer is provisional
 * until CRC, exact byte count and text validation have all succeeded. */
bool s43_text_supported(const struct po64_row *);
bool s43_read_text(const struct po64_row *,char *,size_t,size_t *);
#ifdef STYLEOS_LIVE_VOLUME_44
bool s44_writable(void);
/* Exact opened revision only. True means durable commit, not merely staging. */
bool s44_save_text(struct po64_row *,const char *,size_t);
#endif
#ifdef STYLEOS_LIVE_VOLUME_46
bool s46_input(unsigned key,unsigned mods,uint32_t cp,uint64_t protected_id);
bool s46_begin_create(void);
void s46_cancel(void);
const char *s46_footer(void);
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
uint64_t s129_text_mount(void);
bool s129_new_text(bool note,const char *text,size_t bytes,struct po64_row *,uint64_t *mount);
bool s129_text_protected(uint64_t object);
#endif
bool s43_open_editor(const struct po64_row *);
#endif
