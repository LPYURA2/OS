#include "../sdk/native/include/styleos/theme_v1.h"
#ifdef STYLEOS_DESKTOP_UPDATE
#include <styleos/system_update.h>
#include <styleos/desktop_import.h>
#endif
#include <styleos/arch.h>
#include <styleos/desktop_v0.h>
#ifdef STYLEOS_INSTALLED_STYLEFS
#include <styleos/update_wizard_130.h>
#endif
#include <styleos/desktop_stylefs.h>
#ifdef STYLEOS_LIVE_VOLUME_39
#include <styleos/desktop_paged_view.h>
#endif
#include <styleos/desktop_sessions.h>
#include <styleos/desktop_text_app.h>
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include <styleos/style_reverse_volume_175.h>
#include <styleos/desktop_reverse_shortcut.h>
#endif
#include <styleos/native_desktop_bridge.h>
#ifdef STYLEOS_OWNED_SHELL_865
#include <styleos/native_runtime_865.h>
#endif
#if defined(STYLEOS_DESKTOP_V0) || (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/desktop_process_runtime.h>
#include <styleos/runtime_entry_858.h>
static void desktop_kernel_boundary864(void){
 if(!rt864_arch_shell_boundary()){
  arch_puts("STYLEOS DESKTOP RUNTIME BOUNDARY ERROR\n");arch_halt();
 }
}
#endif
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
#include <styleos/desktop_interactive_863.h>
#endif

enum { FILES, NOTES, TASKS, ABOUT, NOTE_WINDOW,
#ifdef STYLEOS_CLEAN_INSTALLED_130
       MANAGEMENT,
#endif
       WINDOWS };
enum { LIGHT = STY_THEME_TEXT, MUTED = STY_THEME_MUTED, GOLD = STY_THEME_ACCENT, FOLDER = 0xe7be80,
       WINDOW = STY_THEME_WINDOW, STROKE = 0x586272, PANEL = STY_THEME_PANEL, CELL = 11,
       LINE = 24, TITLE = 42, ROW = 45, CURSOR_W = 10, CURSOR_H = 17 };

#ifdef STYLEOS_CLEAN_INSTALLED_130
static const char processes_name[] = "Панель процессов";
#else
static const char processes_name[] = "Процессы";
#endif
static const char *const names[WINDOWS] = {"Файлы", "Текстовый редактор", processes_name, "О системе", "Заметки"
#ifdef STYLEOS_CLEAN_INSTALLED_130
    , "Управление"
#endif
};
static const char *const folders[] = {"Файлы", "Документы", "Проекты"};
static const char *const files[] = {"Заметки.txt", "Заметки 2.txt", "Заметки 3.txt", "Заметки 4.txt"};
static const uint8_t icons[] = {DESK_FILE_MANAGER, DESK_PAPER, DESK_TASK, DESK_INFO, DESK_APP_NOTES
#ifdef STYLEOS_CLEAN_INSTALLED_130
    , DESK_APP_SETTINGS
#endif
};

static struct window {
    struct desk_box box, previous;
    bool open, minimized, maximized;
} win[WINDOWS];
static struct desk_store store;
static struct desk_fs filesystem;
static int width, height, mx, my, order[WINDOWS] = {ABOUT, TASKS, NOTE_WINDOW, NOTES, FILES
#ifdef STYLEOS_CLEAN_INSTALLED_130
    , MANAGEMENT
#endif
};
static int drag = -1, drag_x, drag_y;
static bool mouse_down, menu, drag_moved;
static struct file_click {
    int id, x, y;
    unsigned revision;
    uint64_t at;
} last_file_click, current_file_click = {.id = -1};
static bool second_file_click;
static unsigned current_folder, input_flags;
#ifndef STYLEOS_INSTALLED_STYLEFS
static uint32_t data_sectors;
#endif
static char incoming[DESK_STYLEFS_TEXT_LIMIT];
#ifdef STYLEOS_LIVE_VOLUME_39
static bool paged_editor_open;
static char paged_editor_name[SD64_NAME+1];
#ifdef STYLEOS_LIVE_VOLUME_44
static struct po64_row paged_editor_row;
#ifdef STYLEOS_INSTALLED_STYLEFS
static struct po64_row paged_note_row;
static bool paged_note_open;
static uint64_t paged_editor_mount,paged_note_mount;
static char paged_note_name[SD64_NAME+1];
#endif
#endif
#endif
static bool russian, shell_refreshed;
#ifdef STYLEOS_CLEAN_INSTALLED_130
static unsigned session_action132;
#ifndef STYLEOS_REVERSE_ACCEPTANCE
static bool reverse_global_requested;
static const char *reverse_global_notice;
#endif
#ifdef STYLEOS_REVERSE_ACCEPTANCE
static bool reverse_acceptance_requested;
extern void reverse_acceptance_undo(void);
#endif
static const char *session_notice132;
/* Owner layout: single primary list and one contextual flyout. */
static bool start132_key(unsigned key,unsigned mods);
extern bool s132_session_transition(bool,bool,bool,bool *);
extern bool s133_session_close_requested(void);
#include <styleos/session_close_133.h>
extern unsigned s133_session_close_poll(unsigned *);
extern bool s133_prepare_power_close(unsigned);
extern void s133_session_close_cancel(void);
static bool close133_waiting,close133_capture;
extern const char *s132_profile_name(void);
extern bool s132_request_restart(void);
extern bool s132_request_poweroff(void);
extern bool s132_power_available(void);
extern bool s132_rebind_text(const struct po64_row *,uint64_t *);
#endif
/* No synthetic windows are created: the port registry is empty at boot. */
static struct ndb_tracker native_view;
#ifdef STYLEOS_OWNED_SHELL_865
static struct ndb_input native_input;
static bool native_drag_armed;
static int native_press_x,native_press_y;
static struct ndb_task_panel native_panel;
static bool native_panel_press,native_secondary_down;
static struct nwc_task native_drag_source,native_drag_hover;
static struct desk_box native_hover_drawn;
static void native_drag_cancel(void)
{
    native_drag_armed=false;
    native_drag_source=(struct nwc_task){0};
    native_drag_hover=(struct nwc_task){0};
}
#endif
static void native_plot(void *unused,int x,int y,uint32_t rgb)
{ (void)unused;desk_fill(x,y,1,1,rgb); }
static void native_fill(void *unused,int x,int y,int w,int h,uint32_t rgb)
{ (void)unused;desk_fill(x,y,w,h,rgb); }

/* Editor and Notes are separate app sessions. Their buffers live outside the
 * compositor; rendering either window never switches the other app's draft. */
static int active(void);
static struct desk_editor_draft *rendering_draft;
static struct desk_editor_draft *current_draft(void)
{
    if (rendering_draft) return rendering_draft;
    return active() == NOTE_WINDOW ? &desk_sessions_global()->notes :
                                     &desk_sessions_global()->editor;
}
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
static size_t note_length863(void){return desk_sessions_global()->notes.length;}
static uint64_t note_hash863(void){
    const struct desk_editor_draft *n=&desk_sessions_global()->notes;
    if(n->length>sizeof n->content)arch_halt();
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n->length;i++){hash^=(unsigned char)n->content[i];hash*=UINT64_C(1099511628211);}
    return hash;
}
static bool note_dirty863(void){return desk_sessions_global()->notes.dirty;}
static unsigned note_session863(void){return desk_sessions_pid(desk_sessions_global(),DESK_SESSION_NOTES);}
#endif
#if (defined(STYLEOS_TEST_DESKTOP_STORAGE_SERVICE_863) || defined(STYLEOS_OWNED_SHELL_865))
extern void s863_storage_document(bool,unsigned,const char *,size_t);
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
/* Access actual member names before the legacy editor alias macros. */
static bool s43_editor_dirty(void){return desk_sessions_global()->editor.dirty;}
static unsigned s43_name_length(const struct po64_row *row){return row->entry.key.length;}
#ifdef STYLEOS_INSTALLED_STYLEFS
bool s129_text_protected(uint64_t object){
 uint64_t mount=s129_text_mount();
 return mount&&((paged_editor_open&&paged_editor_mount==mount&&paged_editor_row.entry.target==object)||
                (paged_note_open&&paged_note_mount==mount&&paged_note_row.entry.target==object));
}
static bool s129_is_note(const struct po64_row *row){
 static const char prefix[]="Заметка-";
 if(row->entry.key.length<sizeof prefix-1)return false;
 for(unsigned i=0;i<sizeof prefix-1;i++)if(row->entry.key.name[i]!=(uint8_t)prefix[i])return false;
 return true;
}
static void s129_name(char *out,const struct po64_row *row){
 unsigned n=s43_name_length(row);
 for(unsigned i=0;i<n;i++)out[i]=(char)row->entry.key.name[i];
 out[n]=0;
}
#endif
#endif
#define document (current_draft()->document)
#define doc_folder (current_draft()->doc_folder)
#define content (current_draft()->content)
#define length (current_draft()->length)
#define caret (current_draft()->caret)
#define scroll (current_draft()->scroll)
#define dirty (current_draft()->dirty)
#define notice (current_draft()->notice)
static char clock_text[] = "--:--";
static struct {
    int id, x, y;
    uint32_t generation;
    bool lifted;
} transfer = {.id = -1};

static bool data_writable(void) {
#ifdef STYLEOS_INSTALLED_STYLEFS
    return s44_writable();
#else
    return filesystem.mode ? filesystem.disk.mounted && filesystem.disk.io.write && filesystem.disk.io.flush : store.writable;
#endif
}
static bool data_available(void) {
#ifdef STYLEOS_LIVE_VOLUME_39
    return s41_root_view()!=0;
#else
    return filesystem.mode ? filesystem.disk.mounted : store.writable;
#endif
}

/* The updatable desktop has one visual identity. Media detection selects a
 * storage backend, never an older skin. Keep old standalone profiles intact. */
static bool modern_shell(void)
{
#if defined(STYLEOS_DESKTOP_UPDATE) || defined(STYLEOS_LIVE_VOLUME_39)
    return true;
#else
    return filesystem.mode;
#endif
}

static const char *data_description(void)
{
#ifdef STYLEOS_LIVE_VOLUME_39
#ifdef STYLEOS_LIVE_VOLUME_44
    if(s44_writable())return "StyleFS — чтение и запись";
#endif
    return s41_root_view()?"StyleFS — только чтение":"Диск данных не подключён";
#elif defined(STYLEOS_DESKTOP_UPDATE)
    if (!data_sectors) return "Диск данных не обнаружен";
    if (filesystem.disk.mounted) return filesystem.disk.format == 2 ? "Диск данных StyleFS v2" : "Диск данных StyleFS v1";
    if (store.writable) return "Диск заметок старого формата";
    return "Диск данных не распознан";
#else
    return data_writable() ? "Диск данных подключён" : "Нет диска данных для записи";
#endif
}

static const char *app_name(int id)
{
    if (modern_shell() && id == FILES) return "Проводник";
    if (modern_shell() && id == NOTES) return "Текстовый редактор";
    return names[id];
}
static unsigned app_icon(int id)
{
    static const uint8_t new_icons[] = {DESK_APP_EXPLORER, DESK_APP_EDITOR, DESK_APP_PROCESSES, DESK_INFO, DESK_APP_NOTES
#ifdef STYLEOS_CLEAN_INSTALLED_130
        , DESK_APP_SETTINGS
#endif
    };
    return modern_shell() ? new_icons[id] : icons[id];
}

static int max(int a, int b) { return a > b ? a : b; }
static int min(int a, int b) { return a < b ? a : b; }
static int clamp(int a, int l, int h) { return min(max(a, l), max(l, h)); }
static bool contains(struct desk_box b, int x, int y)
{ return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h; }

/* The panel and work area meet at one layout boundary. The initial edge is
 * bottom, but windows use work_area(), not their own panel coordinates. */
static struct desk_box panel_box(void) { return (struct desk_box){0, height - 54, width, 54}; }
static struct desk_box work_area(void) { return (struct desk_box){0, 0, width, panel_box().y}; }
static struct desk_box language_box(void)
{ return (struct desk_box){width - 102, panel_box().y + 8, 42, 37}; }
static struct desk_box start_box(void) { return (struct desk_box){9, panel_box().y + 1, 153, 51}; }
static struct desk_box menu_box(void) {
#ifdef STYLEOS_CLEAN_INSTALLED_130
    return (struct desk_box){9,panel_box().y-380,284,372};
#else
    return (struct desk_box){9,panel_box().y-273,313,260};
#endif
}
#ifdef STYLEOS_OWNED_SHELL_865
static unsigned legacy_task_count(void)
{
    unsigned count=0;
    for(int i=0;i<WINDOWS;++i)if(win[i].open)++count;
    return count;
}
#endif
static struct desk_box task_button(int number)
{
#ifdef STYLEOS_OWNED_SHELL_865
    unsigned slots=legacy_task_count()+native_panel.count;
    if(slots<NDB_LEGACY_TASKS)slots=NDB_LEGACY_TASKS;
    return ndb_task_box(width,height,slots,(unsigned)number);
#else
    return (struct desk_box){164 + number * min(160, (width - 252) / WINDOWS), panel_box().y + 2,
                           min(156, (width - 252) / WINDOWS - 4), 48};
#endif
}

static int active(void)
{
    for (int i = WINDOWS - 1; i >= 0; --i)
        if (win[order[i]].open && !win[order[i]].minimized) return order[i];
    return -1;
}

static bool visible(int id) { return win[id].open && !win[id].minimized; }
#ifdef STYLEOS_OWNED_SHELL_865
/* Kernel-owned cache, never supplied by a user process. Read only between
 * native slices; drawing consumes the cached snapshot, not the scheduler. */
static struct pa_row process_rows[PA_MAX_ROWS], process_next[PA_MAX_ROWS];
static struct pa_reply process_reply;
static bool process_valid, process_refresh, process_was_visible;
enum { PROCESS_LIST, PROCESS_PERFORMANCE, PROCESS_DETAILS, PROCESS_TAB_COUNT };
static unsigned process_tab,process_offset,process_snapshot_offset,process_snapshot_limit;
static uint64_t process_snapshot_bytes;
static bool process_tab_report;
static unsigned process_poll;
static uint32_t process_selected,process_pending;
static bool process_confirm_drawn,process_dirty;
static const char *process_notice;
static bool process_has_pid(uint32_t pid)
{
    if(!process_valid||!pid||process_offset!=process_snapshot_offset)return false;
    for(unsigned i=0;i<process_reply.returned;++i)
        if(process_rows[i].pid==pid&&process_rows[i].type==PR_NATIVE_USER&&
           (process_rows[i].state==PR_READY||process_rows[i].state==PR_WAITING))return true;
    return false;
}
static void process_cancel(void)
{
    if(process_pending){process_pending=0;process_confirm_drawn=false;
        process_notice="Отменено";process_dirty=true;}
}
static void process_select(uint32_t pid)
{
    process_cancel();
    process_selected=process_has_pid(pid)?pid:0;
    process_notice=0;process_dirty=true;
}
static void process_switch_tab(unsigned tab)
{
    if(tab>=PROCESS_TAB_COUNT||tab==process_tab)return;
    process_cancel();process_selected=0;process_notice=0;
    process_tab=tab;process_offset=0;process_dirty=true;process_tab_report=true;
}
static uint64_t process_live_bytes(void)
{
    return process_valid?process_snapshot_bytes:0;
}
static void process_decimal(char out[24], uint64_t value)
{
    char rev[24]; unsigned n=0;
    do { rev[n++]=(char)('0'+value%10u); value/=10u; } while(value);
    for(unsigned i=0;i<n;++i)out[i]=rev[n-i-1];
    out[n]=0;
}
static void process_field(const char *key,uint64_t value)
{
    char buf[24];process_decimal(buf,value);arch_puts(key);arch_puts(buf);
}
static unsigned process_page_size(void)
{
    int n=(win[TASKS].box.h-180)/24;
    return (unsigned)(n>PA_MAX_ROWS?PA_MAX_ROWS:n>0?n:1);
}
static void process_scroll(unsigned offset){
    if(offset==process_offset)return;
    process_cancel();process_selected=0;process_offset=offset;process_refresh=true;
}
/* UI actions are consumed in the trusted single-CPU shell, outside CPL3.
 * Confirmation binds to a PID, not a recycled row index, and must have been
 * rendered in a previous input batch. Enter/second click cannot auto-arm. */
static void process_arm(void)
{
    if(process_tab!=PROCESS_LIST||process_pending||!process_has_pid(process_selected))return;
    process_pending=process_selected;process_confirm_drawn=false;
    process_notice=0;process_dirty=true;
    arch_puts("STYLEOS PROCESSES ARM");process_field(" pid=",process_pending);arch_puts("\n");
}
static void process_confirm(void)
{
    if(process_tab!=PROCESS_LIST||!process_pending||!process_confirm_drawn)return;
    const uint32_t pid=process_pending;
    process_pending=0;process_confirm_drawn=false;process_selected=0;
    enum ps_status status=s865_native_stop_selected(pid);
    process_notice=status==PS_OK?"Процесс завершён":"Завершение отклонено";
    process_dirty=true;
    arch_puts("STYLEOS PROCESSES STOP");process_field(" pid=",pid);
    process_field(" status=",status);
    process_field(" remaining=",pr_snapshot(pr_global(),0,0,false));arch_puts("\n");
}
static bool process_sample(bool report)
{
    const struct pa_request q={.version=PA_VERSION,.order=PI_BY_PID};
    struct pa_reply next={0};
    unsigned step=process_page_size();uint64_t bytes=0;
    enum pa_status st=s865_native_snapshot_page(&q,process_offset,process_next,step,&next,&bytes);
    if((st==PA_OK||st==PA_TRUNCATED)&&process_offset>=next.total&&process_offset){
        process_offset=next.total?(next.total-1)/step*step:0;
        st=s865_native_snapshot_page(&q,process_offset,process_next,step,&next,&bytes);
    }
    bool valid=(st==PA_OK||st==PA_TRUNCATED)&&next.returned<=step&&next.total==next.matched&&
        process_offset<=next.total&&next.returned<=next.total-process_offset&&
        next.measurement_flags==(PA_MEASURE_CPU_TICKS|PA_MEASURE_MEMORY_BYTES);
    bool changed=valid!=process_valid;
    if(valid){
        if(next.process_serial!=process_reply.process_serial||
           next.window_generation!=process_reply.window_generation||
           next.returned!=process_reply.returned||next.total!=process_reply.total||
           process_snapshot_offset!=process_offset||process_snapshot_limit!=step||process_snapshot_bytes!=bytes)changed=true;
        for(unsigned i=0;i<next.returned;++i){
            if(process_next[i].open_windows!=process_rows[i].open_windows||
               process_next[i].group!=process_rows[i].group)changed=true;
            process_rows[i]=process_next[i];
        }
        process_reply=next;process_snapshot_offset=process_offset;process_snapshot_limit=step;process_snapshot_bytes=bytes;
    }else{
        process_reply=(struct pa_reply){0};process_offset=process_snapshot_offset=process_snapshot_limit=0;process_snapshot_bytes=0;
    }
    process_valid=valid;
    if(process_selected&&!process_has_pid(process_selected)){
        process_cancel();process_selected=0;changed=true;
    }
    if(process_tab_report){
        arch_puts("STYLEOS PROCESSES TAB");
        process_field(" tab=",process_tab);process_field(" valid=",process_valid);
        process_field(" total=",process_reply.total);
        process_field(" bytes=",process_live_bytes());
        process_field(" flags=",process_reply.measurement_flags);arch_puts("\n");
        process_tab_report=false;
    }
    if(report){
        if(process_snapshot_offset||process_reply.total>process_reply.returned){
            arch_puts("STYLEOS PROCESSES PAGE");process_field(" offset=",process_snapshot_offset);
            process_field(" rows=",process_reply.returned);arch_puts("\n");
        }
        arch_puts("STYLEOS PROCESSES SNAPSHOT");
        process_field(" valid=",valid);process_field(" total=",process_reply.total);
        process_field(" flags=",process_reply.measurement_flags);arch_puts("\n");
        if(valid)for(unsigned i=0;i<process_reply.returned;++i){
            const struct pa_row *p=&process_rows[i];
            arch_puts("STYLEOS PROCESSES ROW");
            process_field(" pid=",p->pid);process_field(" group=",p->group);
            process_field(" state=",p->state);process_field(" ticks=",p->cpu_ticks);
            process_field(" bytes=",p->resident_bytes);arch_puts("\n");
        }
        arch_puts("STYLEOS PROCESSES END\n");
    }
    return changed;
}
#endif
static int window_at(int x, int y)
{
    for (int i = WINDOWS - 1; i >= 0; --i) {
        int id = order[i];
        if (visible(id) && contains(win[id].box, x, y)) return id;
    }
    return -1;
}

static struct desk_box drop_target(int x, int y)
{
    if (!transfer.lifted || menu || !win[NOTES].open) return (struct desk_box){0};
    int n = 0;
    for (int i = 0; i < WINDOWS; ++i) if (win[i].open) {
        struct desk_box button = task_button(n++);
        if (i == NOTES && contains(button, x, y)) return button;
    }
    struct desk_box b = win[NOTES].box;
    struct desk_box body = {b.x + 12, b.y + 119, b.w - 24, b.h - 151};
    return window_at(x, y) == NOTES && contains(body, x, y) ? body : (struct desk_box){0};
}
static void front(int id)
{
    unsigned i = 0;
    while (order[i] != id) ++i;
    for (; i + 1 < WINDOWS; ++i) order[i] = order[i + 1];
    order[WINDOWS - 1] = id;
}
static enum desk_session_kind session_kind_for(int id)
{
    if (id == FILES) return DESK_SESSION_EXPLORER;
    if (id == NOTES) return DESK_SESSION_EDITOR;
    if (id == TASKS) return DESK_SESSION_PROCESSES;
    if (id == NOTE_WINDOW) return DESK_SESSION_NOTES;
    return DESK_SESSION_COUNT; /* ABOUT is a shell-owned system window */
}

static void print_pid(const char *prefix, uint32_t pid)
{
    char digits[12];
    unsigned n = 0;
    do { digits[n++] = (char)('0' + pid % 10); pid /= 10; } while (pid);
    char readable[12];
    for (unsigned i = 0; i < n; ++i) readable[i] = digits[n - 1 - i];
    readable[n] = 0;
    arch_puts(prefix);
    arch_puts(readable);
    arch_puts("\n");
}

#ifdef STYLEOS_CLEAN_INSTALLED_130
static bool management_foreground(void);
#include "desktop_management.inc"
#endif
static void open_window(int id)
{
    bool restore = win[id].minimized, opening = !win[id].open;
    if (opening && session_kind_for(id) != DESK_SESSION_COUNT) {
        uint32_t pid = desk_sessions_start(desk_sessions_global(), session_kind_for(id));
        if (!pid) { arch_puts("STYLEOS PROCESS REFUSED\n"); return; }
        print_pid("STYLEOS PROCESS START pid=", pid);
    }
    win[id].open = true;
    win[id].minimized = false;
    front(id);
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if (id == MANAGEMENT) {
#ifdef STYLEOS_OWNED_SHELL_865
        native_input.focus = 0;
#endif
        management_opened();
    }
#endif
#ifdef STYLEOS_OWNED_SHELL_865
    if(id==TASKS)process_refresh=true;
#endif
    if (restore) arch_puts("STYLEOS DESKTOP WINDOW RESTORE\n");
    else if (opening) arch_puts("STYLEOS DESKTOP WINDOW OPEN\n");
}

static void new_draft(int target)
{
    open_window(target);
    if (dirty) { notice = "Сначала сохраните текущий текст"; return; }
#ifdef STYLEOS_LIVE_VOLUME_39
    if(target==NOTES)paged_editor_open=false;
#ifdef STYLEOS_INSTALLED_STYLEFS
    if(target==NOTE_WINDOW)paged_note_open=false;
#endif
#endif
    document = -1;
    doc_folder = filesystem.mode ? filesystem.folder : current_folder;
    length = caret = 0;
    scroll = 0;
#ifdef STYLEOS_INSTALLED_STYLEFS
    notice = target == NOTE_WINDOW ? "Новая заметка" : "Новый текстовый файл";
#else
    notice = target == NOTE_WINDOW ? "Новая заметка" :
             (filesystem.mode ? "Новый текстовый файл" : "Новая заметка");
#endif
}
static void new_document(void) { new_draft(NOTES); }
static void new_note(void) { new_draft(NOTE_WINDOW); }

static bool note_filename(const char *name)
{
    static const char prefix[] = "Заметка";
    if (!name) return false;
    for (size_t i = 0; i < sizeof(prefix) - 1; ++i)
        if (name[i] != prefix[i]) return false;
    return true;
}

static void open_document(unsigned slot)
{
    const struct sfs_entry *entry = filesystem.mode ?
        sfs_entry_at(&filesystem.disk, slot) : 0;
    int target = entry && note_filename(entry->name) ? NOTE_WINDOW : NOTES;
    open_window(target);
    if ((int)slot == document) return;
    if (dirty) { notice = "Сначала сохраните текущий текст"; return; }
    size_t bytes;
    bool loaded = filesystem.mode ? desk_fs_read_text(&filesystem, slot, incoming, &bytes) :
                                     desk_store_load(&store, slot, incoming, &bytes);
    if (!loaded) { notice = "Не удалось открыть текстовый файл"; return; }
    for (size_t i = 0; i < bytes; ++i) content[i] = incoming[i];
    document = (int)slot;
    doc_folder = filesystem.mode ? filesystem.disk.entries[slot].parent : store.file[slot].folder;
    length = bytes;
    caret = 0;
    scroll = 0;
    notice = "Открыто с диска";
    arch_puts("STYLEOS DESKTOP DOCUMENT OPEN\n");
#if (defined(STYLEOS_TEST_DESKTOP_STORAGE_SERVICE_863) || defined(STYLEOS_OWNED_SHELL_865))
    s863_storage_document(false,(unsigned)document,content,length);
#endif
}

#ifdef STYLEOS_LIVE_VOLUME_39
bool s43_open_editor(const struct po64_row *row)
{
    if(!s43_text_supported(row))return false;
#ifdef STYLEOS_INSTALLED_STYLEFS
    bool note=s129_is_note(row);
    int target=note?NOTE_WINDOW:NOTES;
    if(note?desk_sessions_notes_unsaved(desk_sessions_global()):s43_editor_dirty()){
        open_window(target);
        if(active()==target)notice="Сначала сохраните текущий текст";
        return false;
    }
#else
    int target=NOTES;
    if(s43_editor_dirty()){
        open_window(NOTES);
        if(active()==NOTES)notice="Сначала сохраните текущий текст";
        return false;
    }
#endif
    size_t bytes=0;
    if(!s43_read_text(row,incoming,sizeof incoming,&bytes))return false;
    for(size_t off=0;off<bytes;){
        size_t used=0;uint32_t cp=desk_utf8(incoming+off,bytes-off,&used);
        if(!used||used>bytes-off||(cp<32&&cp!='\r'&&cp!='\n'&&cp!='\t')||
           (cp==0xfffd&&used==1))return false;
        off+=used;
    }
    open_window(target);
    if(active()!=target)return false;
    for(size_t i=0;i<bytes;i++)content[i]=incoming[i];
#ifdef STYLEOS_INSTALLED_STYLEFS
    if(note){
        s129_name(paged_note_name,row);paged_note_open=true;
        paged_note_row=*row;paged_note_mount=s129_text_mount();
    }else{
        s129_name(paged_editor_name,row);paged_editor_open=true;
        paged_editor_row=*row;paged_editor_mount=s129_text_mount();
    }
#else
    unsigned n=s43_name_length(row);
    for(unsigned i=0;i<n;i++)paged_editor_name[i]=(char)row->entry.key.name[i];
    paged_editor_name[n]=0;
    paged_editor_open=true;
#ifdef STYLEOS_LIVE_VOLUME_44
    paged_editor_row=*row;
#endif
#endif
    document=-1;doc_folder=0;length=bytes;caret=0;scroll=0;dirty=false;
#ifdef STYLEOS_LIVE_VOLUME_44
    notice=s44_writable()?"Открыто с диска":"Открыто с диска — только чтение";
#else
    notice="Открыто с диска — только чтение";
#endif
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<bytes;i++){hash^=(uint8_t)content[i];hash*=UINT64_C(1099511628211);}
    static const char hex[]="0123456789abcdef";
    arch_puts("SFS43 TEXT OPEN ");
    for(unsigned i=0;i<16;i++)arch_putc(hex[(hash>>(60-4*i))&15u]);
    arch_putc('\n');
    return true;
}
#endif
static void save(void)
{
#ifdef STYLEOS_INSTALLED_STYLEFS
    bool note=active()==NOTE_WINDOW;
    if(active()!=NOTES&&!note)return;
    bool *opened=note?&paged_note_open:&paged_editor_open;
    struct po64_row *row=note?&paged_note_row:&paged_editor_row;
    uint64_t *mount=note?&paged_note_mount:&paged_editor_mount;
    char *name=note?paged_note_name:paged_editor_name;
    if(*opened&&!dirty)return;
    bool installed_saved=*opened?(*mount&&*mount==s129_text_mount()&&s44_save_text(row,content,length)):
                         s129_new_text(note,content,length,row,mount);
    if(!installed_saved){
        notice="Не удалось сохранить — текст сохранён в редакторе";
        arch_puts("SFS44 SAVE REFUSED\n");return;
    }
    if(!*opened){s129_name(name,row);*opened=true;}
    dirty=false;notice="Сохранено на диске";
    arch_puts(note?"SFS129 NOTE SAVE PASS\n":"SFS129 DOCUMENT SAVE PASS\n");
    arch_puts("SFS44 SAVE PASS\n");return;
#elif defined(STYLEOS_LIVE_VOLUME_44)
    /* Never fall through to the legacy slot backend in this profile. */
    if(active()!=NOTES||!paged_editor_open){notice="Сначала откройте текстовый файл";return;}
    if(!dirty)return;
    if(!s44_save_text(&paged_editor_row,content,length)){
        notice="Не удалось сохранить — текст сохранён в редакторе";
        arch_puts("SFS44 SAVE REFUSED\n");return;
    }
    dirty=false;notice="Сохранено на диске";
    arch_puts("SFS44 SAVE PASS\n");return;
#endif
    if (!data_writable()) { notice = "Диск данных недоступен для записи"; return; }
    int slot = document;
    bool saved;
    if (filesystem.mode)
        saved = active() == NOTE_WINDOW ?
            desk_fs_save_note(&filesystem, doc_folder, &slot, content, length) :
            desk_fs_save_text(&filesystem, doc_folder, &slot, content, length);
    else {
        if (slot < 0) for (int i = 0; i < DESK_DOCS; ++i)
            if (!store.file[i].generation && !store.file[i].blocked) { slot = i; break; }
        if (slot < 0) { notice = "Нет свободных слотов для заметок"; return; }
        saved = desk_store_save(&store, (unsigned)slot, doc_folder, content, length);
    }
    if (!saved) {
        notice = "Не удалось сохранить";
        arch_puts("STYLEOS DESKTOP DOCUMENT SAVE ERROR\n");
        return;
    }
    document = slot;
    dirty = false;
    notice = "Сохранено на диске";
    arch_puts("STYLEOS DESKTOP DOCUMENT SAVE\n");
#if (defined(STYLEOS_TEST_DESKTOP_STORAGE_SERVICE_863) || defined(STYLEOS_OWNED_SHELL_865))
    s863_storage_document(true,(unsigned)document,content,length);
#endif
}

static int text_top(void) { return modern_shell() ? 128 : 96; }
static int text_columns(struct desk_box b) { return max(1, (b.w - 42) / CELL); }
static int text_rows(struct desk_box b) { return max(1, (b.h - text_top() - 28) / LINE); }
static void advance(uint32_t cp, int cols, int *row, int *col)
{
    if (cp == '\n') { ++*row; *col = 0; }
    else if (++*col == cols) { ++*row; *col = 0; }
}

static void position(size_t offset, int cols, int *row, int *col)
{
    *row = *col = 0;
    for (size_t n, off = 0; off < offset; off += n)
        advance(desk_utf8(content + off, offset - off, &n), cols, row, col);
}

static size_t offset_at(int row, int col, int cols)
{
    int r = 0, c = 0;
    size_t off = 0;
    while (off < length) {
        if (r > row || (r == row && c >= col)) break;
        size_t n;
        uint32_t cp = desk_utf8(content + off, length - off, &n);
        if (r == row && (cp == '\n' || c + 1 == cols)) break;
        advance(cp, cols, &r, &c);
        off += n;
    }
    return off;
}

static void edit_scroll(void)
{
    int row, col, visible = text_rows(win[NOTES].box);
    position(caret, text_columns(win[NOTES].box), &row, &col);
    if (row < scroll) scroll = row;
    if (row >= scroll + visible) scroll = row - visible + 1;
}

static bool insert_drop(void)
{
    if (!filesystem.disk.mounted || transfer.generation != filesystem.disk.generation ||
        !drop_target(mx, my).w) return false;
    if (transfer.id == document) {
        open_window(NOTES);
        notice = "Этот файл уже открыт";
        return true;
    }
    size_t count;
    if (!desk_fs_read_text(&filesystem, (unsigned)transfer.id, incoming, &count) || !count) return false;
    open_window(NOTES);
    if (count > sizeof(content) - length) { notice = "Недостаточно места для вставки"; return true; }
    for (size_t i = length; i > caret; --i) content[i - 1 + count] = content[i - 1];
    for (size_t i = 0; i < count; ++i) content[caret + i] = incoming[i];
    caret += count;
    length += count;
    dirty = true;
    notice = "Deep Drop: текст вставлен и ещё не сохранён";
    edit_scroll();
    arch_puts("STYLEOS DESKTOP DEEP DROP TEXT INSERT\n");
    return true;
}

static void replace(size_t lo, size_t hi, uint32_t cp)
{
#ifdef STYLEOS_INSTALLED_STYLEFS
    bool note=active()==NOTE_WINDOW;
    bool opened=note?paged_note_open:paged_editor_open;
    uint64_t mount=note?paged_note_mount:paged_editor_mount;
    if(opened&&(!s44_writable()||mount!=s129_text_mount())){
        notice="Файл доступен только для чтения";
        arch_puts("SFS43 EDIT REFUSED\n");return;
    }
    desk_text_app_replace(current_draft(),lo,hi,cp,DESK_STYLEFS_TEXT_LIMIT);return;
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
    if(active()==NOTES&&paged_editor_open
#ifdef STYLEOS_LIVE_VOLUME_44
       &&!s44_writable()
#endif
       ){
        notice="Файл доступен только для чтения";
        arch_puts("SFS43 EDIT REFUSED\n");return;
    }
#endif
#ifdef STYLEOS_LIVE_VOLUME_44
    if(active()==NOTES&&paged_editor_open){
        desk_text_app_replace(current_draft(),lo,hi,cp,DESK_STYLEFS_TEXT_LIMIT);return;
    }
#endif
    desk_text_app_replace(current_draft(), lo, hi, cp,
                          filesystem.mode ? DESK_STYLEFS_TEXT_LIMIT : DESK_TEXT_LIMIT);
}

static size_t before(size_t p)
{
    if (p) while (--p && ((uint8_t)content[p] & 0xc0) == 0x80) {}
    return p;
}
static size_t after(size_t p)
{
    size_t n;
    (void)desk_utf8(content + p, length - p, &n);
    return p + n;
}

static uint32_t character(unsigned key, bool shift)
{
    static const char normal[] = "\0\0" "1234567890-=\0\0" "qwertyuiop[]\0\0" "asdfghjkl;'`\0\\" "zxcvbnm,./\0\0\0 ";
    static const char upper[] = "\0\0" "!@#$%^&*()_+\0\0" "QWERTYUIOP{}\0\0" "ASDFGHJKL:\"~\0|" "ZXCVBNM<>?\0\0\0 ";
    static const uint16_t ru[0x3a] = {
        [0x10]=0x439,0x446,0x443,0x43a,0x435,0x43d,0x433,0x448,0x449,0x437,0x445,0x44a,
        [0x1e]=0x444,0x44b,0x432,0x430,0x43f,0x440,0x43e,0x43b,0x434,0x436,0x44d,0x451,
        [0x2c]=0x44f,0x447,0x441,0x43c,0x438,0x442,0x44c,0x431,0x44e,
    };
    if (russian && key < sizeof(ru) / sizeof(*ru) && ru[key])
        return shift ? (ru[key] == 0x451 ? 0x401 : ru[key] - 32u) : ru[key];
    if (russian && key == 0x35) return shift ? ',' : '.';
    return key < sizeof(normal) - 1 ? (uint8_t)(shift ? upper[key] : normal[key]) : 0;
}

static int protected_file_entry(void)
{
    return win[NOTES].open ? (document >= 0 ? document : (int)doc_folder) : -1;
}

#ifdef STYLEOS_CLEAN_INSTALLED_130
extern bool s132_profile_keyboard(bool *);
extern bool s132_profile_save_keyboard(bool);
#endif
static void toggle_language(void)
{
    russian = !russian;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(!s132_profile_save_keyboard(russian))arch_puts("STYLEOS PERSONAL KEYBOARD NOT SAVED\n");
#endif
    arch_puts(russian ? "STYLEOS DESKTOP INPUT RU\n" : "STYLEOS DESKTOP INPUT EN\n");
}

static void restart_shell(void);
#ifdef STYLEOS_OWNED_SHELL_865
static bool queue_window_action(unsigned key,int id,int dx,int dy);
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
static uint32_t shell_native_target;
#endif
#endif

#ifdef STYLEOS_INSTALLED_STYLEFS
/* Modal controller is shell-owned. No SDK or raw disk capability. The
 * current root is single-CPU/IF=0: preparation remains synchronous here. */
static struct uw_state update_state;
static struct sd64_key update_source;
static uint64_t update_current;
static bool update_visible,update_dirty,update_drawn,update_capture;
static void shell_reboot_request(void);
static struct desk_box update_box(void){
    return (struct desk_box){(width-UW_WIDTH)/2,(work_area().h-UW_HEIGHT)/2,UW_WIDTH,UW_HEIGHT};
}
static void update_fill(void *ctx,int x,int y,int w,int h,uint32_t rgb){
    const struct desk_box *b=ctx;desk_fill(b->x+x,b->y+y,w,h,rgb);
}
static void update_text(void *ctx,int x,int y,int w,const char *s,uint32_t rgb,unsigned size,bool bold,bool right){
    const struct desk_box *b=ctx;
    /* The bitmap font's 20-pixel cell includes leading/descent; match the
     * approved visible glyph size without changing the window geometry. */
    unsigned readable=size<16?size+3:size+2;
    desk_text_scaled(b->x+x,b->y+y,w,s,rgb,readable,bold,right);
}
static void update_draw(void){
    struct desk_box b=update_box();
    if(update_visible&&desk_clip_visible(b)){
        const struct uw_painter p={&b,update_fill,update_text};
        (void)uw_paint(&update_state,update_current,&update_source,&p);
    }
}
static void update_progress_draw(void){
    update_draw();
    for(int i=0;i<14;i++)desk_fill(mx,my+i,i/2+2,1,0x0b1018);
    for(int i=1;i<12;i++)desk_fill(mx+1,my+i,i/2+1,1,0xf3f0e9);
    desk_line(mx+4,my+10,mx+8,my+16,LIGHT);
}
static void update_present_progress(void){
    struct desk_damage damage={0};desk_damage_add(&damage,update_box());
    (void)desk_present(&damage,update_progress_draw);
}
static void update_observe(void *ctx,enum ig_progress phase){
    (void)ctx;
    /* Only paint the already clipped private window during scoped I/O.
     * No input dispatch, scheduler, other window or filesystem access. */
    if(update_state.screen==UW_PROGRESS&&update_state.completed==phase)
        update_present_progress();
}
bool desk_update_open(const struct sd64_key *name,uint64_t current_build){
    if(update_visible||width<UW_WIDTH||work_area().h<UW_HEIGHT||
       !name||name->parent!=1||!sd64_key_valid(name))return false;
    uw_reset(&update_state);update_state.single_pool=s130_wizard_pool_mode();
    update_source=*name;update_current=current_build;
    update_visible=update_dirty=true;update_drawn=false;
    menu=false;drag=-1;transfer.id=-1;transfer.lifted=false;native_drag_cancel();
    arch_puts("STYLEOS AB WIZARD SOURCE\n");
    return true;
}
static void update_close(void){
    update_visible=false;update_dirty=true;update_drawn=false;
    uw_reset(&update_state);update_source=(struct sd64_key){0};
}
static void update_action(enum uw_action action){
    if(!update_visible||!update_drawn||action==UW_ACT_NONE)return;
    update_drawn=false;update_dirty=true;
    switch(action){
    case UW_ACT_CHECK:
        if(update_state.screen!=UW_SOURCE)break;
        if(s130_private_verify(&update_state,&update_source)){
            arch_puts("STYLEOS AB PREVIEW VERIFIED");
            process_field(" active-dec=",update_state.active_build);
            process_field(" candidate-dec=",update_state.selected.build);
            process_field(" bytes-dec=",update_state.selected.bytes);arch_putc('\n');
        }else{
            update_state.failure=UW_VERIFY_FAILED;update_state.screen=UW_FAILED;
            update_state.recovery_required=update_state.single_pool&&s130_wizard_pool_recovery();
            arch_puts("STYLEOS AB PREVIEW REFUSED\n");
        }
        break;
    case UW_ACT_NEXT:
        if(uw_next(&update_state))arch_puts("STYLEOS AB WIZARD CHANGES\n");
        break;
    case UW_ACT_BACK:
        (void)uw_back(&update_state);break;
    case UW_ACT_PREPARE:
        if(update_state.screen!=UW_CHANGES)break;
        /* Display zero completed steps before doing any storage work.
         * Restore the verified state for the real controller transition. */
        update_state.screen=UW_PROGRESS;update_present_progress();update_state.screen=UW_CHANGES;
        if(s130_private_prepare(&update_state,update_observe,0))
            arch_puts("STYLEOS AB WIZARD STAGED\n");
        else{
            update_state.failure=UW_PREPARE_FAILED;update_state.screen=UW_FAILED;
            update_state.recovery_required=update_state.single_pool&&s130_wizard_pool_recovery();
            arch_puts("STYLEOS AB WIZARD PREPARE REFUSED\n");
        }
        break;
    case UW_ACT_REBOOT:{
        struct iu_view v;
        if(update_state.screen==UW_FAILED&&update_state.single_pool&&update_state.recovery_required){
            if(s130_wizard_pool_recovery()){
                /* Leave failure UI visible if the guarded reset refuses. */
                shell_reboot_request();
            }
            break;
        }
        if(update_state.screen!=UW_READY)break;
        if(update_state.single_pool){
            if(!s130_wizard_pool_ready(update_state.selected.build))break;
        }else if(!s130_read_update_view(&v)||!v.writable||
           v.state.phase!=IU_STAGED||v.state.active_build!=update_state.active_build||
           v.state.candidate_build!=update_state.selected.build)break;
        /* Do not force native clients or unsaved documents to exit. The
         * ordinary reboot path still performs its own unsaved-text check. */
        if(nwc_port_count(nwc_global())||desk_sessions_has_unsaved(desk_sessions_global())){
            update_close();arch_puts("STYLEOS AB REBOOT DEFERRED\n");break;
        }
        update_close();shell_reboot_request();break;
    }
    case UW_ACT_LATER:
        if(update_state.screen==UW_READY){arch_puts("STYLEOS AB WIZARD LATER\n");update_close();}
        break;
    case UW_ACT_CANCEL:case UW_ACT_CLOSE:case UW_ACT_OTHER:
        if(update_state.screen!=UW_PROGRESS&&update_state.screen!=UW_READY)update_close();
        break;
    default:break;
    }
}
static bool update_keyboard(unsigned key,unsigned mods){
    if(!update_visible)return false;
    if(!update_drawn)return true;
    if(key==0x01&&!mods){
        if(update_state.screen==UW_READY)update_action(UW_ACT_LATER);
        else if(update_state.screen==UW_CHANGES||update_state.screen==UW_VERIFY)update_action(UW_ACT_BACK);
        else if(update_state.screen==UW_SOURCE||update_state.screen==UW_FAILED)update_action(UW_ACT_CLOSE);
    }else if((key==0x1c||key==0x11c)&&!mods){
        if(update_state.screen==UW_SOURCE)update_action(UW_ACT_CHECK);
        else if(update_state.screen==UW_VERIFY)update_action(UW_ACT_NEXT);
    }else if((key==0x1c||key==0x11c)&&mods==DESK_CTRL&&update_state.screen==UW_CHANGES)
        update_action(UW_ACT_PREPARE);
    return true;
}
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
/* Trusted modal browser. A six-row viewport can traverse all admitted
 * directories; only the selected directory is approved for the exact offer. */
static uint64_t drop_picker_id;
static unsigned drop_picker_choice,drop_picker_root;
static bool drop_picker_failed,drop_picker_capture;
static char drop_picker_name[256];
static struct dd133_picker_page drop_picker_page;
static struct desk_box drop_picker_box(void){int w=min(width-24,500),h=360;return (struct desk_box){(width-w)/2,(work_area().h-h)/2,w,h};}
static struct desk_box drop_picker_row(unsigned i){struct desk_box b=drop_picker_box();return (struct desk_box){b.x+12,b.y+119+(int)i*28,b.w-24,26};}
static struct desk_box drop_picker_button(bool save){struct desk_box b=drop_picker_box();return (struct desk_box){b.x+(save?b.w-146:12),b.y+b.h-40,134,30};}
static struct desk_box drop_picker_root_button(unsigned i){struct desk_box b=drop_picker_box();int w=(b.w-36)/2;return (struct desk_box){b.x+12+(int)i*(w+12),b.y+65,w,28};}
static struct desk_box drop_picker_nav(unsigned i){struct desk_box b=drop_picker_box();int w=(b.w-40)/3;return (struct desk_box){b.x+12+(int)i*(w+8),b.y+289,w,25};}
static void drop_picker_browse(unsigned root){
 if(native_drop_picker_browse(drop_picker_id,root,&drop_picker_page)){drop_picker_root=root;drop_picker_choice=0;drop_picker_failed=false;}
 else drop_picker_failed=true;
 shell_refreshed=true;
}
static void drop_picker_move(unsigned action){
 if(native_drop_picker_move(drop_picker_id,action,&drop_picker_page)){drop_picker_choice=0;drop_picker_failed=false;}
 else drop_picker_failed=true;
 shell_refreshed=true;
}
static void drop_picker_sync(void){
 uint64_t id=native_drop_picker_view(drop_picker_name,sizeof drop_picker_name);
 if(id==drop_picker_id)return;
 drop_picker_id=id;drop_picker_failed=false;drop_picker_choice=drop_picker_root=0;drop_picker_page=(struct dd133_picker_page){0};shell_refreshed=true;
 if(id){menu=false;native_drag_cancel();native_input.capture=0;drop_picker_browse(0);if(!drop_picker_failed)arch_puts("STYLEOS DD133 PICKER READY\n");}
}
static void drop_picker_finish(bool save){
 if(save&&(drop_picker_failed||!native_drop_picker_choose(drop_picker_id))){drop_picker_failed=true;shell_refreshed=true;return;}
 if(!save)native_drop_picker_cancel(drop_picker_id);
 drop_picker_sync();
}
static void drop_picker_draw(void){
 if(!drop_picker_id)return;
 struct desk_box b=drop_picker_box();desk_round(b,WINDOW);desk_outline(b,GOLD);
 desk_text(b.x+14,b.y+10,b.x+b.w-14,"Deep Drop — сохранить файл",LIGHT);
 desk_text(b.x+14,b.y+37,b.x+b.w-14,drop_picker_name,MUTED);
 for(unsigned i=0;i<2;i++){struct desk_box r=drop_picker_root_button(i);desk_round(r,i==drop_picker_root?0x76572f:0x202c3e);desk_text(r.x+8,r.y+6,r.x+r.w-5,i?"Общий диск":"Личная папка",LIGHT);}
 desk_text(b.x+14,b.y+99,b.x+b.w-14,drop_picker_failed?"Недоступно. Выберите папку или диск.":drop_picker_page.directory[0]?drop_picker_page.directory:drop_picker_root?"Общий диск":"Личная папка",drop_picker_failed?GOLD:LIGHT);
 for(unsigned i=0;i<drop_picker_page.count;i++){struct desk_box r=drop_picker_row(i);desk_round(r,i==drop_picker_choice?0x34455e:0x202c3e);desk_text(r.x+8,r.y+5,r.x+38,drop_picker_page.folder[i]?"[+]":"·",drop_picker_page.folder[i]?GOLD:MUTED);desk_text(r.x+42,r.y+5,r.x+r.w-5,drop_picker_page.names[i],drop_picker_page.folder[i]?LIGHT:MUTED);}
 if(!drop_picker_page.count&&!drop_picker_failed)desk_text(b.x+14,b.y+132,b.x+b.w-14,"Папка пуста",MUTED);
 const char *const labels[]={"Вверх","Назад","Далее"};bool active[]={drop_picker_page.up,drop_picker_page.previous,drop_picker_page.next};
 for(unsigned i=0;i<3;i++){struct desk_box r=drop_picker_nav(i);desk_round(r,0x202c3e);desk_text(r.x+8,r.y+4,r.x+r.w-4,labels[i],active[i]?LIGHT:MUTED);}
 struct desk_box a=drop_picker_button(false),z=drop_picker_button(true);desk_round(a,0x34455e);desk_round(z,0x76572f);
 desk_text(a.x+14,a.y+7,a.x+a.w-4,"Отмена (Esc)",LIGHT);desk_text(z.x+14,z.y+7,z.x+z.w-4,"Сохранить",LIGHT);
}
extern unsigned s133_tea_view(char *,size_t);
extern void s133_tea_decide(bool);
extern bool s133_tea_signed(void);
static unsigned tea133_modal;static bool tea133_capture,tea133_waiting;static char tea133_title[128];
static struct s133_import_page tea133_import_info;
static struct desk_box tea133_box(void){int w=min(width-24,tea133_modal==5?620:480),h=tea133_modal==5?(tea133_import_info.state_only?430:376):176;return (struct desk_box){(width-w)/2,(work_area().h-h)/2,w,h};}
static struct desk_box tea133_button(bool yes){struct desk_box b=tea133_box();return (struct desk_box){b.x+(yes?b.w-146:12),b.y+b.h-40,134,30};}
static struct desk_box tea133_mode_button(unsigned mode){struct desk_box b=tea133_box();int w=(b.w-36)/3;return (struct desk_box){b.x+12+(int)mode*(w+6),b.y+314,w,30};}
static void tea133_sync(void){
 unsigned state=(drop_picker_id||update_visible||close133_waiting||session_action132)?0:s133_tea_view(tea133_title,sizeof tea133_title);
 bool waiting=state==6;if(waiting)state=0;if(waiting!=tea133_waiting){tea133_waiting=waiting;shell_refreshed=true;}
 if(state==5){struct s133_import_page p;
  if(!s133_capsule_import_page(&p))state=0;
  else{if(p.token!=tea133_import_info.token||p.index!=tea133_import_info.index||p.offset!=tea133_import_info.offset||p.choice_revision!=tea133_import_info.choice_revision)shell_refreshed=true;tea133_import_info=p;}
 }
 if(state!=5)tea133_import_info=(struct s133_import_page){0};
 if(state!=tea133_modal){tea133_modal=state;shell_refreshed=true;if(state){menu=false;native_drag_cancel();native_input.capture=0;}}
}
static void tea133_finish(bool yes){s133_tea_decide(yes);tea133_sync();}
static void tea133_next(void){s133_capsule_import_next();tea133_sync();}
static void tea133_choose(enum sc133_state_policy policy){s133_capsule_import_choose(tea133_import_info.token,tea133_import_info.choice_revision,policy);tea133_sync();}
static void tea133_import_draw(struct desk_box b){
 const struct s133_import_page *p=&tea133_import_info;const char hex[]="0123456789abcdef";
 int x=b.x+14,r=b.x+b.w-14;char num[24],line[33];
 desk_text_scaled(x,b.y+10,r-x,p->workspace?"Style Capsule — импорт пространства":p->state_only?"Style Capsule — импорт настроек":"Style Capsule — импорт",LIGHT,18,true,false);
 desk_text_scaled(x,b.y+35,r-x,"Целостность проверена. Происхождение неизвестно.",GOLD,14,false,false);
 const char *kind=p->workspace&&p->kind==0?(p->workspace_window?"Состояние окна":"Имя пространства"):p->kind==SC133_APP?"Приложение":p->kind==SC133_DEPENDENCY?"Зависимость":p->kind==SC133_SETTINGS?(p->flags?"Настройки: папка":"Настройки: файл"):(p->flags?"Данные: папка":"Данные: файл");
 desk_text_scaled(x,b.y+58,r-x,kind,LIGHT,16,false,false);
 process_decimal(num,p->index+1);int end=desk_text(x,b.y+82,r,"Запись: ",MUTED);end=desk_text(end,b.y+82,r,num,LIGHT);end=desk_text(end,b.y+82,r," / ",MUTED);process_decimal(num,p->count);desk_text(end,b.y+82,r,num,LIGHT);
 process_decimal(num,p->bytes);end=desk_text(x,b.y+104,r,"Байт: ",MUTED);desk_text(end,b.y+104,r,num,LIGHT);
 if(!p->explorer_preview&&(p->workspace_owner||p->state_only||(p->kind&&p->kind<=SC133_DEPENDENCY))){desk_text_scaled(x,b.y+128,r-x,p->workspace_owner?"Владелец данных · SHA-256":p->builtin_explorer?"Штатный Проводник · схема 1":p->state_only?"Цель SHA-256, схема 1":p->signed_package?"Подпись пакета верна; издатель неизвестен":"Пакет без подписи; издатель неизвестен",MUTED,14,false,false);
  for(unsigned k=0;k<2;k++){for(unsigned i=0;i<16;i++){line[2*i]=hex[p->sha[k*16+i]>>4];line[2*i+1]=hex[p->sha[k*16+i]&15];}line[32]=0;desk_text_scaled(x,b.y+148+17*k,r-x,line,MUTED,14,false,false);}
 }
 if(p->workspace&&!p->workspace_owner&&(p->kind==SC133_SETTINGS||p->kind==SC133_DATA))
  desk_text_scaled(x,b.y+128,r-x,"Личные файлы профиля",MUTED,14,false,false);
 if(p->workspace){
  const char *review=p->workspace_target==3?"Конфликт: импорт будет отклонён":p->workspace_target==2?(p->kind==0?"Имя занято: импорт будет отклонён":"Существующие данные: только точное совпадение"):p->workspace_target==1?"Новая запись":p->workspace_package==1?"Пакет будет установлен":p->workspace_package==2?"Точный пакет уже установлен":"Восстановление логического состояния";
  desk_text_scaled(x,b.y+181,r-x,review,GOLD,13,false,false);
 }
 process_decimal(num,p->offset+1);end=desk_text(x,b.y+190,r,"Путь, байт: ",MUTED);desk_text(end,b.y+190,r,num,LIGHT);
 unsigned at=0;for(unsigned row=0;row<4;row++){unsigned j=0;for(unsigned i=0;i<8&&at<p->copied;i++,at++){unsigned c=p->path[at];if(c>=33&&c<=126&&c!='\\')line[j++]=(char)c;else{line[j++]='\\';line[j++]='x';line[j++]=hex[c>>4];line[j++]=hex[c&15];}}line[j]=0;desk_text_scaled(x,b.y+212+row*17,r-x,line,LIGHT,14,false,false);}
 if(p->explorer_preview){
  static const char *const appearance[]={"Холодное · список","Тёплое · список","Холодное · плитки","Тёплое · плитки"};
  if(p->explorer_current<4&&p->explorer_incoming<4){
   end=desk_text(x,b.y+128,r,p->explorer_present?"Сейчас: ":"По умолчанию: ",MUTED);desk_text(end,b.y+128,r,appearance[p->explorer_current],LIGHT);
   end=desk_text(x,b.y+148,r,"В капсуле: ",MUTED);desk_text(end,b.y+148,r,appearance[p->explorer_incoming],LIGHT);
   desk_text_scaled(x,b.y+165,r-x,"Проводник · схема 1",MUTED,14,false,false);
  }
 }
 desk_text_scaled(x,b.y+288,r-x,p->last?(p->needs_close?"Ctrl+Enter — подготовить; Esc — отменить":p->workspace?"Ctrl+Enter — импортировать; Esc — отменить":p->state_only?"Ctrl+Enter — применить; Esc — отменить":"Ctrl+Enter — установить; Esc — отменить"):"Стрелка вправо — следующая страница",MUTED,14,false,false);
 if(p->needs_close&&p->last){
  desk_text_scaled(x,b.y+319,r-x,"Закройте все окна Проводника обычным способом.",LIGHT,14,false,false);
  desk_text_scaled(x,b.y+349,r-x,"После закрытия появится новое подтверждение.",GOLD,14,false,false);
 }else if(p->state_only&&p->last){
  const char *labels[]={"Без замены","Объединить","Заменить"};
  for(unsigned i=0;i<3;i++){struct desk_box m=tea133_mode_button(i);desk_round(m,i==(unsigned)p->policy?0x76572f:0x34455e);desk_text_scaled(m.x+6,m.y+6,m.w-12,labels[i],LIGHT,14,false,false);}
  const char *warning=p->explorer_preview&&p->explorer_present&&p->explorer_current!=p->explorer_incoming&&p->policy!=SC133_STATE_REPLACE_SELECTED?"Есть различия: выбранный режим отклонит импорт.":p->policy==SC133_STATE_REPLACE_SELECTED?(p->explorer_preview?"Оформление изменится; закрепления и история сохранятся.":"Выбранные файлы будут заменены; остальные сохранятся."):p->policy==SC133_STATE_MERGE?"Добавить недостающее; при различиях — отказ.":"Без перезаписи; при различиях — отказ.";
  desk_text_scaled(x,b.y+349,r-x,warning,GOLD,14,false,false);
  desk_text_scaled(x,b.y+367,r-x,"Закройте целевое приложение перед применением.",MUTED,14,false,false);
 }
 struct desk_box a=tea133_button(false),z=tea133_button(true);desk_round(a,0x34455e);desk_round(z,p->last?0x76572f:0x34455e);
 desk_text(a.x+8,a.y+6,a.x+a.w-4,"Отмена",LIGHT);desk_text(z.x+8,z.y+6,z.x+z.w-4,p->last?(p->needs_close?"Продолжить":p->workspace?"Импорт":p->state_only?"Применить":"Установить"):"Далее",LIGHT);
}
static void tea133_presented(size_t writes,bool full){
 if(tea133_modal!=5||!tea133_import_info.token||!full||writes!=(size_t)width*(size_t)height)return;
 struct desk_box b=tea133_box();if(b.x<0||b.y<0||b.w<520||b.y+b.h>work_area().h)return;
 s133_capsule_import_presented(tea133_import_info.token,tea133_import_info.index,tea133_import_info.offset,tea133_import_info.choice_revision);
}
static struct desk_box tea133_wait_box(void){int w=min(width-24,440);return (struct desk_box){12,12,w,68};}
static struct desk_box tea133_wait_cancel(void){struct desk_box b=tea133_wait_box();return (struct desk_box){b.x+b.w-112,b.y+35,104,26};}
static void tea133_draw(void){
 if(tea133_waiting){struct desk_box b=tea133_wait_box(),c=tea133_wait_cancel();desk_round(b,WINDOW);desk_outline(b,GOLD);
  desk_text_scaled(b.x+8,b.y+6,b.w-16,"Capsule: закройте все окна Проводника",LIGHT,14,false,false);
  desk_round(c,0x34455e);desk_text(c.x+6,c.y+3,c.x+c.w-4,"Отмена",LIGHT);return;}
 if(!tea133_modal)return;struct desk_box b=tea133_box();desk_round(b,WINDOW);desk_outline(b,GOLD);
 if(tea133_modal==5){tea133_import_draw(b);return;}
 desk_text(b.x+14,b.y+12,b.x+b.w-14,s133_tea_workspace()?"Импорт пространства":s133_tea_state_only()?"Импорт настроек":"Установка приложения",LIGHT);
 desk_text(b.x+14,b.y+43,b.x+b.w-14,tea133_title,LIGHT);
 desk_text(b.x+14,b.y+76,b.x+b.w-14,tea133_modal==2?(s133_tea_signed()?"Подпись верна. Издатель неизвестен":"Без подписи. Издатель неизвестен"):tea133_modal==3?(s133_tea_workspace()?"Пространство сохранено":s133_tea_state_only()?"Настройки сохранены":"Пакет сохранён в каталоге"):(s133_tea_workspace()?"Импорт не завершён; проверьте файлы и каталог":s133_tea_state_only()?"Импорт недоступен или есть конфликт":"Установка недоступна"),GOLD);
 if(tea133_modal==2)desk_text(b.x+14,b.y+102,b.x+b.w-14,"Ctrl+Enter или кнопка установки",MUTED);
 if(tea133_modal==2){struct desk_box a=tea133_button(false);desk_round(a,0x34455e);desk_text(a.x+8,a.y+6,a.x+a.w-4,"Отмена",LIGHT);}
 struct desk_box z=tea133_button(true);desk_round(z,0x76572f);desk_text(z.x+8,z.y+6,z.x+z.w-4,tea133_modal==2?"Установить":"Закрыть",LIGHT);
}
static bool tea133_key(unsigned key,unsigned mods){
 if(!tea133_modal)return false;
 if(tea133_modal==5){
  if(mods==(DESK_CTRL|DESK_ALT)&&(key==0x26||key==0x10||key==0x1f)){tea133_finish(false);return false;}
  if(!mods&&key==1)tea133_finish(false);else if(!mods&&key==0x14d)tea133_next();else if(!mods&&key>=2&&key<=4&&tea133_import_info.state_only&&tea133_import_info.last)tea133_choose((enum sc133_state_policy)(key-2));else if(mods==DESK_CTRL&&key==0x1c)tea133_finish(true);
  return true;
 }
 /* Opening by Enter and keyboard auto-repeat must not approve installation. */
 if(!mods&&key==0x01)tea133_finish(false);
 else if(key==0x1c&&((tea133_modal==2&&mods==DESK_CTRL)||(tea133_modal!=2&&!mods)))tea133_finish(true);
 return true;
}
/* Native implementation of the existing Figma Capsule export layout
 * (2:125), using the updated graphite/amber dialog palette (16:411).
 * All checkmarks and counts describe actual private selection state. */
static struct s133_export_view ce133_ui,ce133_ui_next;
static bool ce133_capture,ce133_exporting;
static void draw(void);
static unsigned ce133_focus;
enum { CE133_SURFACE=0x242321,CE133_ROW=0x33312f,CE133_LINE=0x4c4944,CE133_ACCENT=0xdcad72,CE133_TEXT=0xefece6,CE133_MUTED=0xb9b5ad,CE133_ON_ACCENT=0x171716 };
static struct desk_box ce133_box(void){int w=min(width-24,780),h=min(work_area().h-16,620);return (struct desk_box){(width-w)/2,(work_area().h-h)/2,w,h};}
static bool ce133_fits(void){struct desk_box b=ce133_box();return b.w>=520&&b.h>=500&&b.x>=0&&b.y>=0&&b.y+b.h<=work_area().h;}
static struct desk_box ce133_button(bool yes){struct desk_box b=ce133_box();return(struct desk_box){b.x+b.w-(yes?188:374),b.y+b.h-58,166,40};}
static struct desk_box ce133_row_box(unsigned i){struct desk_box b=ce133_box();int rh=(b.h-252)/5;return(struct desk_box){b.x+28,b.y+111+(int)i*rh,b.w-56,rh-5};}
static struct desk_box ce133_nav_box(unsigned i){struct desk_box b=ce133_box();int w=(b.w-72)/3;return(struct desk_box){b.x+28+(int)i*(w+8),b.y+b.h-99,w,30};}
static void ce133_sync(void){if(ce133_ui.token&&(drop_picker_id||tea133_modal||update_visible||close133_waiting||session_action132)){s133_export_ui_cancel();ce133_ui.token=0;shell_refreshed=true;return;}if(!s133_export_ui_view(&ce133_ui_next)){if(ce133_ui.token){ce133_ui.token=0;shell_refreshed=true;}return;}
 if(ce133_ui.token!=ce133_ui_next.token||ce133_ui.revision!=ce133_ui_next.revision){ce133_ui=ce133_ui_next;ce133_focus=0;shell_refreshed=true;if(ce133_ui.token){menu=false;native_drag_cancel();native_input.capture=0;}}}
/* While the synchronous storage transaction is active, consume input only.
 * Never dispatch commands, draw other windows, or reenter the filesystem. */
static bool ce133_export_poll(void *opaque){
 bool *cancel=opaque;struct desk_event e;
 if(*cancel)return true;
 for(unsigned i=0;i<32&&desk_input_next(&e);i++){
  if(e.mouse){mx=clamp(mx+e.dx,0,width-1);my=clamp(my+e.dy,0,height-1);mouse_down=(e.buttons&1)!=0;ce133_capture=mouse_down;}
  else if(e.key==1&&!e.modifiers)*cancel=true;
 }
 return *cancel;
}
static void ce133_cmd(unsigned action,unsigned i){
 if(!ce133_ui.token||ce133_exporting)return;if(!ce133_fits()&&action!=CE133_CANCEL)return;
 bool export=action==CE133_ADVANCE&&ce133_ui.screen==CE133_REVIEW&&ce133_ui.last&&ce133_ui.status==PO64_OK;
 bool cancelled=false;
 if(export){ce133_exporting=true;(void)desk_present(&(struct desk_damage){.all=true},draw);}
 s133_export_ui_action(ce133_ui.token,ce133_ui.revision,action,i,export?ce133_export_poll:0,export?&cancelled:0);
 if(export){ce133_exporting=false;shell_refreshed=true;}
 ce133_sync();
}
static enum s133_capsule_begin_result ce133_open(const struct s133_capsule_target *target){
 if(!ce133_fits()||drop_picker_id||tea133_modal||tea133_waiting||update_visible||close133_waiting||session_action132)return S133_CAPSULE_REJECTED;
 enum s133_capsule_begin_result rc=s133_export_ui_begin_target(target);
 if(rc!=S133_CAPSULE_OPENED)return rc;
 ce133_sync();return ce133_ui.token?S133_CAPSULE_OPENED:S133_CAPSULE_REJECTED;
}
static void ce133_close(void){s133_export_ui_cancel();ce133_ui.token=0;ce133_capture=false;shell_refreshed=true;}
static void ce133_button_draw(struct desk_box b,const char *label,bool primary){desk_round(b,primary?CE133_ACCENT:CE133_ROW);desk_text_scaled(b.x+12,b.y+11,b.w-24,label,primary?CE133_ON_ACCENT:CE133_TEXT,15,false,false);}
static void ce133_draw(void){if(!ce133_ui.token)return;struct desk_box b=ce133_box();desk_round(b,CE133_SURFACE);desk_outline(b,CE133_ACCENT);
 int x=b.x+28,r=b.x+b.w-28;const struct s133_export_view *v=&ce133_ui;char num[24],line[33];
 desk_text_scaled(x,b.y+18,r-x,"Style Capsule",CE133_ACCENT,14,false,false);
 if(!ce133_fits()){desk_text_scaled(x,b.y+44,r-x,"Недостаточно места для проверки. Esc — закрыть.",CE133_TEXT,16,false,false);return;}
 if(ce133_exporting){desk_text_scaled(x,b.y+40,r-x,"Экспорт капсулы",CE133_TEXT,24,true,false);
  desk_text_scaled(x,b.y+110,r-x,"Подготовка и проверка файла…",CE133_TEXT,20,false,false);
  desk_text_scaled(x,b.y+150,r-x,v->filename,CE133_MUTED,16,false,false);
  desk_text_scaled(x,b.y+196,r-x,"Esc — отменить до фиксации",CE133_ACCENT,16,false,false);return;}
 const char *heading=v->screen==CE133_NAME?"Имя капсулы":v->screen==CE133_SETTINGS?"Переносимые настройки":v->screen==CE133_DATA?"Файлы проекта":v->screen==CE133_DEPS?"Зависимости":v->screen==CE133_DEST?"Место сохранения":v->screen==CE133_REVIEW?"Проверка состава":v->screen==CE133_RESULT?"Результат экспорта":v->workspace?"Экспорт пространства":v->state_only?"Экспорт настроек":"Экспорт приложения";
 desk_text_scaled(x,b.y+40,r-x,heading,CE133_TEXT,24,true,false);
 desk_text_scaled(x,b.y+76,r-x,v->screen==CE133_NAME?"Расширение .capsule добавляется автоматически.":v->screen==CE133_SUMMARY?(v->workspace?"Сохранённая версия · выберите нужные файлы и папку назначения.":v->builtin_explorer?"F2 — имя файла; только сохранённое оформление.":"F2 — имя файла; смена режима сбрасывает выбор."):v->screen==CE133_DEPS?"Выберите разрешённые компоненты каталога.":v->screen==CE133_DEST?"Выберите папку; существующие файлы не заменяются.":v->screen==CE133_REVIEW?(v->workspace?"Проверьте окна, файлы и точное место назначения.":v->record_title[0]?(v->kind==SC133_STATE_TARGET?(v->builtin_explorer?"Штатное приложение, схема 1":"Цель / SHA-256, схема 1"):v->kind==SC133_APP?"Приложение / SHA-256":"Зависимость / SHA-256"):"Проверьте каждую запись и точное место назначения."):v->screen==CE133_RESULT?v->title:v->location[0]?v->location:"Личная папка",CE133_MUTED,14,false,false);
 desk_fill(x,b.y+100,r-x,1,CE133_LINE);
 if(v->screen==CE133_SUMMARY){const char *labels[]={v->title,v->workspace?"Окна пространства":"Настройки приложения","Файлы проекта","Зависимости","Место сохранения"};const char *descriptions[]={v->workspace?"Сохранённое рабочее пространство":v->builtin_explorer?"Штатное приложение · только настройки":v->state_only?"Только настройки и данные · сменить режим":"Полный перенос · сменить режим",v->workspace?"Поддерживаемые окна и каталоги":v->builtin_explorer?"Цвет и список/плитки (сохранённые)":v->state_only?"Защищённые переносимые настройки":"Только явно выбранные переносимые файлы",v->workspace?"Выберите необходимые файлы профиля":v->builtin_explorer?"Не включаются":v->state_only?"Защищённые переносимые данные":"Выбранные документы и каталоги",v->workspace?"Установочные пакеты приложений":v->state_only?"Не включаются в капсулу состояния":"Совместимость и право переноса требуют проверки",v->destination[0]?v->destination:"Личная папка"};
  for(unsigned i=0;i<5;i++){struct desk_box row=ce133_row_box(i);desk_round(row,CE133_ROW);if(i==ce133_focus)desk_outline(row,CE133_ACCENT);bool selected=i==0||(i==1&&(v->workspace?v->apps:v->settings))||(i==2&&v->data)||(i==3&&(v->workspace?v->workspace_packages:v->apps>1))||i==4;desk_text_scaled(row.x+12,row.y+7,24,selected?"+":"·",CE133_ACCENT,18,true,false);desk_text_scaled(row.x+44,row.y+5,row.w-78,labels[i],CE133_TEXT,16,false,false);desk_text_scaled(row.x+44,row.y+26,row.w-108,descriptions[i],CE133_MUTED,13,false,false);if(i>=1&&i<=3){process_decimal(num,i==1?(v->workspace?v->apps:v->settings):i==2?v->data:v->workspace?v->workspace_packages:v->apps-1);desk_text_scaled(row.x+row.w-60,row.y+7,48,num,CE133_ACCENT,14,false,true);}}
  desk_text_scaled(x,b.y+b.h-112,r-x,"Пароли, токены и разрешения не включаются автоматически.",CE133_MUTED,13,false,false);desk_text_scaled(x,b.y+b.h-88,r-x,v->filename,CE133_ACCENT,14,false,false);
 }else if(v->screen==CE133_NAME){
  /* Wrap by code point, never cut UTF-8 at a byte boundary. Exact bytes are
   * also reviewed by the existing paged consent before publication. */
  const unsigned char *p=(const unsigned char*)v->name_edit;int yy=b.y+116;
  do{char part[97];unsigned at=0,chars=0;while(*p&&chars<24){part[at++]=(char)*p++;while((*p&0xc0)==0x80)part[at++]=(char)*p++;chars++;}part[at]=0;
   desk_text_scaled(x,yy,r-x,part,CE133_TEXT,16,false,false);yy+=18;}while(*p);
  desk_text_scaled(x,b.y+b.h-112,r-x,"Ctrl+A — очистить; Backspace — удалить знак.",CE133_MUTED,13,false,false);
 }else if(v->screen==CE133_REVIEW){const char *kind=v->kind==0?(v->review_index?"Папка назначения":"Имя файла"):v->kind==SC133_APP?"Приложение / SHA-256":v->kind==SC133_DEPENDENCY?"Зависимость / SHA-256":v->kind==SC133_SETTINGS?(v->directory?"Настройки: каталог":"Настройки: файл"):(v->directory?"Данные: каталог":"Данные: файл");
  desk_text_scaled(x,b.y+116,r-x,v->record_title[0]?v->record_title:kind,CE133_TEXT,18,true,false);process_decimal(num,v->review_index+1);int end=desk_text(x,b.y+145,r,"Запись: ",CE133_MUTED);end=desk_text(end,b.y+145,r,num,CE133_TEXT);end=desk_text(end,b.y+145,r," / ",CE133_MUTED);process_decimal(num,v->review_count);desk_text(end,b.y+145,r,num,CE133_TEXT);
  process_decimal(num,v->bytes);end=desk_text(x,b.y+171,r,"Байт: ",CE133_MUTED);desk_text(end,b.y+171,r,num,CE133_TEXT);process_decimal(num,v->offset+1);end=desk_text(x,b.y+197,r,"Путь, байт: ",CE133_MUTED);desk_text(end,b.y+197,r,num,CE133_TEXT);
  const char hex[]="0123456789abcdef";unsigned at=0;for(unsigned row=0;row<4;row++){unsigned j=0;for(unsigned i=0;i<8&&at<v->copied;i++,at++){unsigned c=v->path[at];if(c>=33&&c<=126&&c!='\\')line[j++]=(char)c;else{line[j++]='\\';line[j++]='x';line[j++]=hex[c>>4];line[j++]=hex[c&15];}}line[j]=0;desk_text_scaled(x,b.y+224+row*20,r-x,line,CE133_TEXT,15,false,false);}
  desk_text_scaled(x,b.y+b.h-114,r-x,"Переносимость лицензии не подтверждена автоматически.",CE133_MUTED,13,false,false);desk_text_scaled(x,b.y+b.h-88,r-x,v->last?"Ctrl+Enter — экспортировать; Esc — отменить":"Стрелка вправо — следующая страница",CE133_MUTED,14,false,false);
 }else if(v->screen==CE133_RESULT){desk_text_scaled(x,b.y+128,r-x,v->status==PO64_OK?"Капсула сохранена":v->status==PO64_CANCELLED?"Экспорт отменён":"Экспорт не завершён",CE133_TEXT,20,true,false);desk_text_scaled(x,b.y+162,r-x,v->filename,CE133_MUTED,16,false,false);desk_text_scaled(x,b.y+198,r-x,v->status==PO64_UNCERTAIN?"Состояние записи неопределённо. Не повторяйте вслепую.":v->status==PO64_OK?"Файл можно скопировать через Проводник.":v->status==PO64_CANCELLED?"Капсула не опубликована.":"Проверьте свободное место, выбор и доступность диска.",CE133_MUTED,14,false,false);
 }else{for(unsigned i=0;i<v->count;i++){struct desk_box row=ce133_row_box(i);desk_round(row,CE133_ROW);if(i==ce133_focus)desk_outline(row,CE133_ACCENT);desk_text_scaled(row.x+12,row.y+7,30,v->rows[i].primary?"+":v->rows[i].selected?"+":v->rows[i].folder?"[+]":"·",CE133_ACCENT,15,true,false);desk_text_scaled(row.x+48,row.y+8,row.w-74,v->rows[i].name,CE133_TEXT,16,false,false);if(v->rows[i].folder)desk_text_scaled(row.x+48,row.y+27,row.w-74,"Папка",CE133_MUTED,13,false,false);}
  if(v->screen==CE133_SETTINGS||v->screen==CE133_DATA)desk_text_scaled(x,b.y+b.h-124,r-x,"Отметка — выбрать; имя папки — открыть; вложения отдельно.",CE133_MUTED,13,false,false);const char *nav[]={"Вверх","Назад","Далее"};bool active[]={v->up,v->previous,v->more};for(unsigned i=0;i<3;i++){struct desk_box n=ce133_nav_box(i);desk_round(n,CE133_ROW);desk_text_scaled(n.x+10,n.y+7,n.w-20,nav[i],active[i]?CE133_TEXT:CE133_MUTED,14,false,false);}}
 if(v->status!=PO64_OK&&v->screen!=CE133_RESULT)desk_text_scaled(x,b.y+b.h-132,r-x,v->status==PO64_DENIED&&(v->screen==CE133_NAME||v->screen==CE133_SUMMARY)?"Имя занято или недоступно. Выберите другое.":v->screen==CE133_NAME?"Недопустимое имя файла.":"Выбор недоступен. Вернитесь назад или отмените.",CE133_ACCENT,13,false,false);
 desk_fill(x,b.y+b.h-68,r-x,1,CE133_LINE);
 if(v->screen!=CE133_RESULT)ce133_button_draw(ce133_button(false),v->screen==CE133_SUMMARY?"Отмена":"Назад",false);
 ce133_button_draw(ce133_button(true),v->screen==CE133_SUMMARY?"Проверить":v->screen==CE133_REVIEW?(v->last?"Экспортировать":"Далее"):v->screen==CE133_DEST?"Выбрать папку":v->screen==CE133_NAME?"Применить имя":v->screen==CE133_RESULT?"Закрыть":"Готово",true);
}
static void ce133_presented(size_t writes,bool full){if(ce133_ui.token&&ce133_ui.screen==CE133_REVIEW&&ce133_fits()&&full&&writes==(size_t)width*(size_t)height)s133_export_ui_presented(ce133_ui.token,ce133_ui.revision);}
static void ce133_primary(void){unsigned s=ce133_ui.screen;ce133_cmd(s==CE133_RESULT?CE133_CANCEL:s==CE133_SUMMARY||s==CE133_REVIEW||s==CE133_DEST||s==CE133_NAME?CE133_ADVANCE:CE133_BACK,0);}
static void ce133_choose_row(unsigned i,bool toggle){unsigned s=ce133_ui.screen;if(s==CE133_SUMMARY){if(!i&&!ce133_ui.builtin_explorer&&!ce133_ui.workspace)ce133_cmd(CE133_TOGGLE,0);else if(i&&i<5&&(!ce133_ui.state_only||i!=3)&&(!ce133_ui.builtin_explorer||i==4)&&(!ce133_ui.workspace||i==2||i==4))ce133_cmd(CE133_OPEN,CE133_SETTINGS+i-1);return;}if(s<CE133_SETTINGS||s>CE133_DEST||i>=ce133_ui.count)return;if(s==CE133_DEPS)ce133_cmd(CE133_TOGGLE,i);else if(ce133_ui.rows[i].folder&&!toggle)ce133_cmd(CE133_OPEN,i);else if(s!=CE133_DEST)ce133_cmd(CE133_TOGGLE,i);}
static bool ce133_key(unsigned key,unsigned mods){if(!ce133_ui.token)return false;if(mods==(DESK_CTRL|DESK_ALT)&&(key==0x26||key==0x10||key==0x1f)){ce133_close();return false;}if(!mods&&key==1){ce133_cmd(ce133_ui.screen==CE133_NAME?CE133_BACK:CE133_CANCEL,0);return true;}if(!ce133_fits())return true;unsigned s=ce133_ui.screen,n=s==CE133_SUMMARY?5:ce133_ui.count;
 if(s==CE133_NAME){if(!mods&&(key==0x1c||key==0x11c))ce133_primary();else if(!mods&&key==0x0e)ce133_cmd(CE133_NAME_ERASE,0);else if(mods==DESK_CTRL&&key==0x1e)ce133_cmd(CE133_NAME_CLEAR,0);else if(!mods||mods==DESK_SHIFT){uint32_t cp=character(key,(mods&DESK_SHIFT)!=0);if(cp)ce133_cmd(CE133_NAME_INPUT,cp);}return true;}
 if(s==CE133_SUMMARY&&!mods&&key==0x3c){ce133_cmd(CE133_OPEN,CE133_NAME);return true;}
 if(!mods&&(key==0x148||key==0x150)&&n){ce133_focus=(ce133_focus+n+(key==0x148?n-1:1))%n;shell_refreshed=true;}
 else if(!mods&&key==0x39)ce133_choose_row(ce133_focus,true);
 else if(!mods&&key==0x1c&&s!=CE133_REVIEW)ce133_choose_row(ce133_focus,false);
 else if(!mods&&key==0x14b)ce133_cmd(s==CE133_REVIEW?CE133_BACK:CE133_UP,0);
 else if(!mods&&key==0x149)ce133_cmd(CE133_PREVIOUS,0);
 else if(!mods&&key==0x151)ce133_cmd(CE133_NEXT,0);
 else if(!mods&&key==0x14d){if(s==CE133_REVIEW&&!ce133_ui.last)ce133_primary();else if(s!=CE133_REVIEW)ce133_choose_row(ce133_focus,false);}
 else if(mods==DESK_CTRL&&key==0x1c){if(s!=CE133_REVIEW||ce133_ui.last)ce133_primary();}
 return true;}
static void ce133_mouse(int x,int y){if(!ce133_fits())return;unsigned s=ce133_ui.screen;if(contains(ce133_button(true),x,y)){ce133_primary();return;}if(s!=CE133_RESULT&&contains(ce133_button(false),x,y)){ce133_cmd(s==CE133_SUMMARY?CE133_CANCEL:CE133_BACK,0);return;}
 if(s==CE133_SUMMARY){struct desk_box b=ce133_box(),name={b.x+28,b.y+b.h-98,b.w-56,28};if(contains(name,x,y)){ce133_cmd(CE133_OPEN,CE133_NAME);return;}}
 if(s>=CE133_SETTINGS&&s<=CE133_DEST){const unsigned a[]={CE133_UP,CE133_PREVIOUS,CE133_NEXT};for(unsigned i=0;i<3;i++)if(contains(ce133_nav_box(i),x,y)){ce133_cmd(a[i],0);return;}}
 unsigned n=s==CE133_SUMMARY?5:s>=CE133_SETTINGS&&s<=CE133_DEST?ce133_ui.count:0;for(unsigned i=0;i<n;i++){struct desk_box row=ce133_row_box(i);if(contains(row,x,y)){ce133_choose_row(i,x<row.x+42);return;}}}

#include "desktop_space_133.inc"

/* The editor shorthand `length` must not rewrite a queue member name. */
#pragma push_macro("length")
#undef length
/* Exact request consent; only a rendered page can be acknowledged. Paths
 * are displayed losslessly (non-ASCII bytes and backslash escaped), never
 * silently truncated. Long paths use successive pages, not an IO quota. */
static uint64_t capsule133_id,capsule133_drawn_id;
static size_t capsule133_page,capsule133_length,capsule133_drawn_page;
static bool capsule133_capture,capsule133_drawn_last;
static struct nas133_job_info capsule133_info;
static char capsule133_path[4][33],capsule133_sha[2][33];
static char capsule133_label[PR_LABEL_BYTES];
static bool capsule133_page_copy(void);
static struct desk_box capsule133_box(void){int w=min(width-24,620),h=376;return (struct desk_box){(width-w)/2,(work_area().h-h)/2,w,h};}
static struct desk_box capsule133_button(bool yes){struct desk_box b=capsule133_box();return (struct desk_box){b.x+(yes?b.w-164:12),b.y+b.h-40,152,30};}
static void capsule133_forget(void){
 if(capsule133_id)shell_refreshed=true;
 capsule133_id=capsule133_drawn_id=0;capsule133_page=capsule133_length=0;capsule133_drawn_last=false;
 capsule133_info=(struct nas133_job_info){0};
 for(size_t i=0;i<sizeof capsule133_label;i++)capsule133_label[i]=0;
 for(size_t i=0;i<sizeof capsule133_path;i++)((char *)capsule133_path)[i]=0;
 for(size_t i=0;i<sizeof capsule133_sha;i++)((char *)capsule133_sha)[i]=0;
}
static const char capsule133_hex[]="0123456789abcdef";
static void capsule133_sync(void){
 if(ce133_ui.token||drop_picker_id||tea133_modal||update_visible||close133_waiting||session_action132){capsule133_forget();return;}
 uint64_t id=0;struct nas133_job_info info;
 if(s133_capsule_review(&id,&info)!=PO64_OK){capsule133_forget();return;}
 if(id==capsule133_id)return;
 capsule133_forget();capsule133_id=id;capsule133_length=info.length;
 capsule133_info=info;capsule133_info.path=0;capsule133_info.input=0;
 struct pr_entry p;
 if(pr_copy(pr_global(),info.caller.pid,&p)&&p.scheduler_handle==info.caller.handle&&p.page_root==info.caller.root){
  for(size_t i=0;i<sizeof capsule133_label;i++)capsule133_label[i]=p.label[i];
  capsule133_label[sizeof capsule133_label-1]=0;
 }else capsule133_label[0]=0;
 for(unsigned i=0;i<32;i++){unsigned l=i/16,j=(i%16)*2;capsule133_sha[l][j]=capsule133_hex[info.app.sha[i]>>4];capsule133_sha[l][j+1]=capsule133_hex[info.app.sha[i]&15];}
 capsule133_sha[0][32]=capsule133_sha[1][32]=0;
 if(!capsule133_page_copy()){capsule133_forget();return;}
 menu=false;native_drag_cancel();native_input.capture=0;shell_refreshed=true;
}
static bool capsule133_page_copy(void){
 uint64_t id=0;struct nas133_job_info info;
 if(!capsule133_id||s133_capsule_review(&id,&info)!=PO64_OK||id!=capsule133_id||info.length!=capsule133_length)return false;
 size_t at=capsule133_page;
 for(unsigned row=0;row<4;row++){
  unsigned j=0;
  for(unsigned n=0;n<8&&at<info.length;n++,at++){
   unsigned c=info.path[at];
   if(c>=33&&c<=126&&c!='\\')capsule133_path[row][j++]=(char)c;
   else{capsule133_path[row][j++]='\\';capsule133_path[row][j++]='x';capsule133_path[row][j++]=capsule133_hex[c>>4];capsule133_path[row][j++]=capsule133_hex[c&15];}
  }
  capsule133_path[row][j]=0;
 }
 return true;
}
static void capsule133_finish(bool yes){
 uint64_t id=capsule133_id;
 if(!id||(yes&&(capsule133_drawn_id!=id||capsule133_drawn_page!=capsule133_page||!capsule133_drawn_last)))return;
 enum po64_status rc=s133_capsule_decide(id,yes);
 arch_puts("STYLEOS CAPSULE133 DECISION");process_field(" id=",id);process_field(" approve=",yes);process_field(" status=",rc);arch_putc('\n');
 capsule133_forget();shell_refreshed=true;
}
static void capsule133_draw(void){
 if(!capsule133_id)return;
 /* The display owns a copy of the exact reviewed page; drawing is pure. */
 struct desk_box b=capsule133_box();desk_round(b,WINDOW);desk_outline(b,GOLD);
 int x=b.x+14,r=b.x+b.w-14;char number[24];
 desk_text_scaled(x,b.y+10,r-x,"Style Capsule — доступ к данным",LIGHT,18,true,false);
 desk_text_scaled(x,b.y+35,r-x,capsule133_info.op==NAS133_JOB_READ?"Чтение файла":"Запись файла",GOLD,16,false,false);
 desk_text_scaled(x,b.y+56,r-x,capsule133_info.area==NAC133_SETTINGS?"Область: настройки":"Область: данные",LIGHT,16,false,false);
 desk_text_scaled(x,b.y+77,r-x,capsule133_label,LIGHT,16,false,false);
 process_decimal(number,capsule133_info.caller.pid);int a=desk_text(x,b.y+97,r,"PID: ",MUTED);desk_text(a,b.y+97,r,number,LIGHT);
 desk_text_scaled(x,b.y+118,r-x,capsule133_sha[0],MUTED,14,false,false);
 desk_text_scaled(x,b.y+135,r-x,capsule133_sha[1],MUTED,14,false,false);
 process_decimal(number,capsule133_info.bytes);a=desk_text(x,b.y+154,r,"Байт: ",MUTED);desk_text(a,b.y+154,r,number,LIGHT);
 process_decimal(number,capsule133_info.op==NAS133_JOB_READ?capsule133_info.offset:capsule133_info.id);a=desk_text(x,b.y+176,r,capsule133_info.op==NAS133_JOB_READ?"Смещение: ":"ID файла: ",MUTED);desk_text(a,b.y+176,r,number,LIGHT);
 if(capsule133_info.op==NAS133_JOB_WRITE){process_decimal(number,capsule133_info.revision);a=desk_text(x,b.y+198,r,"Версия: ",MUTED);desk_text(a,b.y+198,r,number,LIGHT);}
 process_decimal(number,capsule133_page+1);a=desk_text(x,b.y+220,r,"Путь, байт: ",MUTED);desk_text(a,b.y+220,r,number,LIGHT);
 for(unsigned i=0;i<4;i++)desk_text_scaled(x,b.y+242+i*17,r-x,capsule133_path[i],LIGHT,14,false,false);
 bool last=capsule133_length-capsule133_page<=32;
 desk_text_scaled(x,b.y+312,r-x,last?"Ctrl+Enter — разрешить, Esc — отказ":"Стрелка вправо — следующая часть пути",MUTED,14,false,false);
 struct desk_box no=capsule133_button(false),yes=capsule133_button(true);desk_round(no,0x34455e);desk_round(yes,last?0x76572f:0x34455e);
 desk_text(no.x+8,no.y+6,no.x+no.w-4,"Отказать",LIGHT);desk_text(yes.x+8,yes.y+6,yes.x+yes.w-4,last?"Разрешить":"Далее",LIGHT);
}
static void capsule133_presented(size_t writes,bool full){
 if(!capsule133_id||!full||writes!=(size_t)width*(size_t)height)return;
 struct desk_box b=capsule133_box();
 if(b.x<0||b.y<0||b.w<440||b.y+b.h>work_area().h)return;
 if(capsule133_drawn_id==capsule133_id&&capsule133_drawn_page==capsule133_page)return;
 capsule133_drawn_id=capsule133_id;capsule133_drawn_page=capsule133_page;
 capsule133_drawn_last=capsule133_length-capsule133_page<=32;
 arch_puts("STYLEOS CAPSULE133 REVIEW SHOWN");process_field(" id=",capsule133_id);process_field(" page=",capsule133_page);process_field(" last=",capsule133_drawn_last);arch_putc('\n');
}
static void capsule133_next(void){
 if(capsule133_id&&capsule133_drawn_id==capsule133_id&&capsule133_drawn_page==capsule133_page&&capsule133_length-capsule133_page>32){
  capsule133_page+=32;capsule133_drawn_id=0;if(!capsule133_page_copy())capsule133_forget();shell_refreshed=true;
 }
}
static bool capsule133_key(unsigned key,unsigned mods){
 if(!capsule133_id)return false;
 if(mods==(DESK_CTRL|DESK_ALT)&&(key==0x26||key==0x10||key==0x1f)){capsule133_forget();return false;}
 if(!mods&&key==1)capsule133_finish(false);
 else if(!mods&&key==0x14d)capsule133_next();
 else if(mods==DESK_CTRL&&key==0x1c)capsule133_finish(true);
 return true;
}
#pragma pop_macro("length")
static bool drop_picker_key(unsigned key,unsigned mods){
 if(!drop_picker_id)return false;
 if(!mods){if(key==0x01)drop_picker_finish(false);else if(key==0x1c)drop_picker_finish(true);
  else if(key==0x147)drop_picker_browse(0);else if(key==0x14f)drop_picker_browse(1);
  else if(key==0x14b&&drop_picker_page.up)drop_picker_move(DD133_PICK_UP);
  else if(key==0x14d&&drop_picker_choice<drop_picker_page.count&&drop_picker_page.folder[drop_picker_choice])drop_picker_move(drop_picker_choice);
  else if(key==0x149&&drop_picker_page.previous)drop_picker_move(DD133_PICK_PREV);
  else if(key==0x151&&drop_picker_page.next)drop_picker_move(DD133_PICK_NEXT);
  else if(key==0x148&&drop_picker_choice){drop_picker_choice--;shell_refreshed=true;}
  else if(key==0x150&&drop_picker_choice+1<drop_picker_page.count){drop_picker_choice++;shell_refreshed=true;}}
 return true;
}
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865) && !defined(STYLEOS_NATIVE_PINNED_CATALOG)
static bool new_explorer_requested;
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
static struct desk_box close133_box(void){int w=width>440?420:width-20;return (struct desk_box){(width-w)/2,6,w,32};}
static struct desk_box close133_cancel_box(void){struct desk_box b=close133_box();return (struct desk_box){b.x+b.w-100,b.y+3,96,26};}
static void close133_cancel_ui(void){s133_session_close_cancel();close133_waiting=false;shell_refreshed=true;}
/* Consent must be presented by the actual foreground panel, not by a
 * complete framebuffer refresh while a different modal owns the input. */
static bool management_foreground(void)
{
    return active() == MANAGEMENT && !menu && !close133_waiting &&
        !session_action132
#ifdef STYLEOS_INSTALLED_STYLEFS
        && !update_visible && !update_capture
#endif
#ifdef STYLEOS_OWNED_SHELL_865
        && !native_input.focus && !native_input.capture &&
        !space133_visible && !space133_mouse_capture && !space133_context &&
        !ce133_ui.token && !ce133_capture &&
        !drop_picker_id && !drop_picker_capture &&
        !tea133_modal && !tea133_waiting && !tea133_capture &&
        !capsule133_id && !capsule133_capture
#endif
        ;
}
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && !defined(STYLEOS_REVERSE_ACCEPTANCE)
static bool reverse_global_allowed(void)
{
    /* Ordinary native focus is allowed. Active modal reviews, mouse
     * gestures, dirty legacy drafts and session transitions are not. */
    return !menu && !close133_waiting && !session_action132 &&
        !mouse_down && drag < 0 && !desk_sessions_has_unsaved(desk_sessions_global()) &&
        !management.confirm && !management.policy_confirm && !management.recovery_confirm &&
        !management.cleaning && management.request == MANAGEMENT_IDLE
#ifdef STYLEOS_INSTALLED_STYLEFS
        && !update_visible && !update_capture
#endif
#ifdef STYLEOS_OWNED_SHELL_865
        && !native_input.capture && !native_drag_armed && !process_pending &&
        !space133_visible && !space133_mouse_capture && !space133_context && !space133_quick &&
        !ce133_ui.token && !ce133_capture && !drop_picker_id && !drop_picker_capture &&
        !tea133_modal && !tea133_waiting && !tea133_capture && !capsule133_id && !capsule133_capture
#endif
        ;
}

static void reverse_global_finish(enum po64_status status)
{
    reverse_global_notice = status == PO64_OK ? "Style Reverse: действие отменено" :
        status == PO64_BUSY ? "Style Reverse: завершите текущую операцию" :
        status == PO64_STALE ? "Style Reverse: данные изменились" :
        status == PO64_UNCERTAIN || status == PO64_CORRUPT ? "Style Reverse: требуется проверка" :
        "Style Reverse: отмена недоступна";
    arch_puts("STYLEOS REVERSE258 GLOBAL");
    management_field(" status=", status);
    arch_puts("\n");
    if (status != PO64_BUSY && win[MANAGEMENT].open) management_opened();
    shell_refreshed = true;
}
#endif
static bool keyboard(unsigned key, unsigned mods)
{
    last_file_click.at = 0;
    current_file_click.id = -1;
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
    if(space133_key(key,mods)||ce133_key(key,mods)||drop_picker_key(key,mods)||tea133_key(key,mods)||capsule133_key(key,mods))return true;
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
    if(key==0x41u&&mods==DESK_SHIFT){new_explorer_requested=true;return true;}
#endif
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
    if(update_keyboard(key,mods))return true;
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(close133_waiting&&mods==(DESK_CTRL|DESK_ALT)&&key==1){close133_cancel_ui();return true;}
    if(mods==(DESK_CTRL|DESK_ALT)&&(key==0x26||key==0x10||key==0x1f)){
        session_action132=key==0x26?1:key==0x10?2:4;return true;
    }
    if(menu&&start132_key(key,mods))return true;
#ifndef STYLEOS_REVERSE_ACCEPTANCE
    /* Reserve the chord before native keyboard dispatch. A modal may
     * consume it above, but must never trigger an underlying undo. */
    if (desk_reverse_shortcut(key, mods)) {
        if (reverse_global_allowed()) reverse_global_requested = true;
        else reverse_global_finish(PO64_BUSY);
        return true;
    }
#endif
#ifdef STYLEOS_REVERSE_ACCEPTANCE
    /* Temporary acceptance chord, not the shipping global shortcut.
     * Only request from the idle desktop; execute after input dispatch. */
    if(key==0x2cu&&mods==(DESK_CTRL|DESK_ALT)&&!menu&&
       !native_input.focus&&active()<0&&!close133_waiting) {
        reverse_acceptance_requested=true;
        return true;
    }
#endif
#endif
#ifdef STYLEOS_OWNED_SHELL_865
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
    /* Until native close/activation IPC exists, do not close or switch
     * a legacy window behind a focused native one. Keep native focus on
     * the global language chord, which belongs to the input service. */
    if(key==DESK_KEY_LANGUAGE||key==0x40){toggle_language();return true;}
    if(native_input.focus&&key==0x3eu&&mods==DESK_ALT){
        if(s865_shell_submit_command(0x30a))shell_native_target=native_input.focus;
        return false;
    }
    if(native_input.focus&&key==0x0fu&&mods==DESK_ALT){
        (void)s865_shell_submit_command(0x30b);return false;
    }
#endif
    /* Cancel only the not-yet-published mouse gesture; Esc can still reach
     * a client and cancel its already published 72 transfer. */
    if(key==0x01u&&!mods&&native_drag_armed){native_drag_cancel();return true;}
    if(key==0x01u&&!mods&&!menu&&native_drop_escape(native_input.focus))return true;
    if(key==0x01u||key==0x44u)native_drag_cancel();
    /* Global shell shortcuts retain precedence; selecting a legacy window
     * clears native keyboard focus. The driver currently emits key presses. */
    /* Unmodified F5 refreshes the focused native window. With desktop
     * focus the existing Notes shortcut still reaches the shell. */
    const bool app_refresh=key==0x3fu&&!mods&&native_input.focus;
    const bool app_rename=key==0x3cu&&!mods&&nwc_keyboard_text(nwc_global(),native_input.focus);
    const bool system_key=((key>=0x3bu&&key<=0x44u)&&!app_refresh&&!app_rename)||key==0x57u||key==0x58u||
                          key==DESK_KEY_LANGUAGE||key==0x15bu||
                          (key==0x01u&&mods==(DESK_CTRL|DESK_SHIFT))||
                          (key==0x0fu&&mods==DESK_ALT);
    if(ndb_route_keyboard((struct nwc_service *)nwc_global(),&native_input,
                     width,work_area().h,key,mods,menu||system_key,character(key,(mods&DESK_SHIFT)!=0)))return false;
#endif
#ifdef STYLEOS_LIVE_VOLUME_46
    if(active()!=FILES||menu)s46_cancel();
    else if(s46_input(key,mods,character(key,(mods&DESK_SHIFT)!=0),
                      paged_editor_open?paged_editor_row.entry.target:0)){
        ++filesystem.revision;return true;
    }
#endif
#ifdef STYLEOS_OWNED_SHELL_865
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if (management_foreground() && management_key(key, mods)) return true;
#endif
    if(active()==TASKS&&!menu&&!mods){
        if(key==0x14b||key==0x14d){
            process_switch_tab((process_tab+PROCESS_TAB_COUNT+(key==0x14b?PROCESS_TAB_COUNT-1:1))%PROCESS_TAB_COUNT);
            return true;
        }
        if(process_tab!=PROCESS_LIST&&(key==0x153||key==0x1c||key==0x148||key==0x150))return true;
        if(key==0x01&&process_pending){process_cancel();return true;}
        if(key==0x153){process_arm();return true;}
        if(key==0x1c&&process_pending){process_confirm();return true;}
        if(key==0x148||key==0x150){
            if(!process_valid||process_offset!=process_snapshot_offset)return true;
            unsigned idx=0;
            for(unsigned i=0;i<process_reply.returned;++i)
                if(process_rows[i].pid==process_selected){
                    if(key==0x148&&!i&&process_offset){process_scroll(process_offset-1);return true;}
                    idx=key==0x148?(i?i-1:0):i+1;break;
                }
            if(idx<process_reply.returned)process_select(process_rows[idx].pid);
            else if(process_offset+process_reply.returned<process_reply.total)process_scroll(process_offset+1);
            return true;
        }
    }
    process_cancel();
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
    /* Common accelerators reserve the system path before app input.
     * Escape in the Ctrl+Shift chord is not a plain Escape. */
    if(key==0x01u&&mods==(DESK_CTRL|DESK_SHIFT)){
        if(s865_shell_submit_command(0x42))return false;
    }
    if(key==0x41u&&!mods){
        (void)s865_shell_submit_command(0x30c);return false;
    }
    if(key==0x0fu&&mods==DESK_ALT){
        if(s865_shell_submit_command(0x309))return false;
    }
    if(key==0x3eu&&mods==DESK_ALT){
        int id=active();
        if(id>=0)(void)queue_window_action(0x101u,id,0,0);
        return false;
    }
#endif
#endif
#if defined(STYLEOS_OWNED_SHELL_865) && defined(STYLEOS_NATIVE_PINNED_CATALOG)
    if (key == 0x43 && !mods) { (void)s865_native_catalog_request(); return false; }
#elif defined(STYLEOS_TEST_DESKTOP_COLD_TASKS_863) && !defined(STYLEOS_OWNED_SHELL_865)
    if (key == 0x43 && !mods) { (void)s863_request_tasks(); return false; }
#endif
    if (key == 0x44) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_refresh())return false;
#endif
        restart_shell();
#if defined(STYLEOS_OWNED_SHELL_865) && defined(STYLEOS_NATIVE_PINNED_CATALOG)
        s865_native_request_shell_gap();
#endif
        return true;
    } /* F10, preserve app state and PIDs */
    if (key == 0x42) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x42))return false;
#endif
        open_window(TASKS); return true;
    } /* F8 processes */
    if (key == 0x3f) { open_window(NOTE_WINDOW); return true; } /* F5 Notes */
    if (key == 0x01 && transfer.id >= 0) { transfer.id = -1; transfer.lifted = false; return true; }
    if (key == 0x40 || key == DESK_KEY_LANGUAGE) { toggle_language(); return true; } /* F6 or Alt+Shift */
    if (key == 0x01 && menu) { menu = false; return true; }
    if (key == 0x15b || key == 0x3e) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x3e))return false;
#endif
        menu = !menu; return true;
    } /* Super or F4 */
#ifdef STYLEOS_OWNED_SHELL_865
    if(active()==TASKS&&!menu&&!mods&&(key==0x149||key==0x151)){
        unsigned step=process_page_size();
        if(key==0x149)process_scroll(process_offset>=step?process_offset-step:0);
        else if(process_offset<process_reply.total&&step<process_reply.total-process_offset)process_scroll(process_offset+step);
        process_refresh=true;
        return true;
    }
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
    if (active()==FILES&&!menu&&!mods&&s41_root_view()&&s42_navigate(key)){
        ++filesystem.revision;return true;
    }
#endif
    if (filesystem.mode && active() == FILES && key != 0x3d && !menu) {
        int item = desk_fs_key(&filesystem, win[FILES].box, key, mods,
                               character(key, (mods & DESK_SHIFT) != 0), protected_file_entry());
        if (item >= 0) open_document((unsigned)item);
        return true;
    }
    if (key == 0x3c) { open_window(FILES); return true; }
    if (key == 0x3d) { open_window(NOTES); return true; }
    if (active() != NOTES && active() != NOTE_WINDOW) return false;
    if (mods & DESK_CTRL) {
        if (key == 0x1f) save();
        else if (key == 0x31) {
            if (active() == NOTE_WINDOW) new_note();
            else new_document();
        }
        else if (key == 0x18 && modern_shell()) open_window(FILES);
        else return false;
    } else if (mods & DESK_ALT) return false;
    else if (key == 0x0e) replace(before(caret), caret, 0);
    else if (key == 0x153) replace(caret, after(caret), 0);
    else if (key == 0x14b) caret = before(caret);
    else if (key == 0x14d) caret = after(caret);
    else if (key == 0x148 || key == 0x150 || key == 0x147 || key == 0x14f) {
        int r, c, cols = text_columns(win[NOTES].box);
        position(caret, cols, &r, &c);
        if (key == 0x148) { if (r) caret = offset_at(r - 1, c, cols); }
        else if (key == 0x150) caret = offset_at(r + 1, c, cols);
        else caret = offset_at(r, key == 0x147 ? 0 : cols, cols);
    } else {
        uint32_t cp = key == 0x1c || key == 0x11c ? '\n' : character(key, (mods & DESK_SHIFT) != 0);
        if (!cp) return false;
        replace(caret, caret, cp);
    }
    edit_scroll();
    return true;
}

/* Directories are real locations in the bounded data format. Document rows
 * come from the mounted store, not a screenshot or a fixed item list. */
enum { BACK = -3, DIR_DOCUMENTS = -2, DIR_PROJECTS = -1 };
static unsigned file_rows(int *items)
{
    unsigned count = 0;
    if (current_folder == DESK_ROOT) { items[count++] = DIR_DOCUMENTS; items[count++] = DIR_PROJECTS; }
    else items[count++] = BACK;
    for (unsigned n = 0; n < DESK_DOCS; ++n)
        if (store.file[n].generation && store.file[n].folder == current_folder) items[count++] = (int)n;
    return count;
}
static void show_folder(unsigned where)
{
    if (filesystem.mode) desk_fs_shortcut(&filesystem, where);
    else current_folder = where;
    open_window(FILES);
}
static void pick_file(int item)
{
    if (item == BACK) show_folder(DESK_ROOT);
    else if (item == DIR_DOCUMENTS) show_folder(DESK_DOCUMENTS);
    else if (item == DIR_PROJECTS) show_folder(DESK_PROJECTS);
    else open_document((unsigned)item);
}

static const struct desk_box desktop_shortcuts[] = {{28,38,80,84}, {28,142,80,84}
#ifndef STYLEOS_CLEAN_INSTALLED_130
    ,{28,246,80,84}
#endif
};
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include "desktop_start_132.inc"
#else
static const int menu_rows[] = {18,62,103,163,209};
#endif

static struct desk_box shortcut_box(unsigned index)
{
    struct desk_box a = desktop_shortcuts[index];
    if (modern_shell()) { a.x = 18; a.w = 112; }
    return a;
}

static struct desk_box file_highlight(struct desk_box b, unsigned row)
{
    return (struct desk_box){b.x + 12, b.y + TITLE + 12 + (int)row * ROW, b.w - 24, ROW};
}

#ifndef STYLEOS_CLEAN_INSTALLED_130
static struct desk_box menu_highlight(struct desk_box menu, unsigned row)
{
    return (struct desk_box){menu.x + 10, menu.y + menu_rows[row] - 1, menu.w - 20, 38};
}
#endif

struct visual {
    struct desk_box boxes[WINDOWS], hot[6];
    bool shown[WINDOWS], open[WINDOWS];
    int z[WINDOWS], top, x, y;
    bool menu, russian, writable;
    unsigned folder, filesystem_revision;
    uint32_t generations[DESK_DOCS], stylefs_generation;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    bool management_front;
#endif
};

static void take_visual(struct visual *v)
{
    *v = (struct visual){.top = active(), .x = mx, .y = my, .menu = menu,
                        .russian = russian, .folder = current_folder, .writable = data_writable(),
                        .filesystem_revision = filesystem.revision,
                        .stylefs_generation = filesystem.disk.generation};
    for (int id = 0; id < WINDOWS; ++id) {
        v->boxes[id] = win[id].box;
        v->shown[id] = visible(id);
        v->open[id] = win[id].open;
        v->z[order[id]] = id;
    }
    for (unsigned i = 0; i < DESK_DOCS; ++i) v->generations[i] = store.file[i].generation;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    v->management_front = management_foreground();
#endif

    for (unsigned i = 0; i < sizeof(desktop_shortcuts) / sizeof(*desktop_shortcuts); ++i)
        if (contains(shortcut_box(i), mx, my)) v->hot[0] = shortcut_box(i);
    if (!menu && contains(start_box(), mx, my)) v->hot[1] = start_box();
    if (!filesystem.mode && (!modern_shell() || store.writable) && v->top == FILES) {
        const struct desk_box b = win[FILES].box;
        int items[DESK_DOCS + 2];
        unsigned n = file_rows(items);
        for (unsigned i = 0; i < n; ++i) {
            const struct desk_box row = file_highlight(b, i);
            if (row.y + 42 > b.y + b.h - 20) break;
            if (contains(row, mx, my)) { v->hot[2] = row; break; }
        }
    }
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(menu){
        unsigned n;const char *heading;(void)start132_items(start132_page,&n,&heading);
        for(unsigned i=0;i<sizeof start132_main/sizeof *start132_main;++i){struct desk_box row=start132_row(i);if(contains(row,mx,my))v->hot[3]=row;}
        for(unsigned i=0;i<n;++i){struct desk_box row=start132_side_row(start132_page,i);if(contains(row,mx,my))v->hot[3]=row;}
    }
#else
    if (menu) for (unsigned i = 1; i < 4; ++i) {
        struct desk_box row = menu_highlight(menu_box(), i);
        if (contains(row, mx, my)) v->hot[3] = row;
    }
#endif
    v->hot[4] = drop_target(mx, my);
    if (contains(language_box(), mx, my)) v->hot[5] = language_box();
}

static void invalidate(struct desk_damage *d, const struct visual *old,
                       const struct visual *next, bool editor, bool clock)
{
    bool task_state = false, panel = old->top != next->top;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if (old->management_front != next->management_front) {
        if (old->shown[MANAGEMENT]) desk_damage_add(d, old->boxes[MANAGEMENT]);
        if (next->shown[MANAGEMENT]) desk_damage_add(d, next->boxes[MANAGEMENT]);
    }
#endif
    for (int id = 0; id < WINDOWS; ++id) {
        bool visibility = old->shown[id] != next->shown[id];
        if (visibility || old->open[id] != next->open[id]) task_state = true;
        if (old->open[id] != next->open[id]) panel = true;
        bool focus = old->top != next->top && (old->top == id || next->top == id);
        if (visibility || focus || old->z[id] != next->z[id] ||
            !desk_box_equal(old->boxes[id], next->boxes[id])) {
            if (old->shown[id]) desk_damage_add(d, old->boxes[id]);
            if (next->shown[id]) desk_damage_add(d, next->boxes[id]);
        }
    }
    bool files = old->folder != next->folder || old->writable != next->writable ||
                 old->filesystem_revision != next->filesystem_revision;
    for (unsigned i = 0; i < DESK_DOCS; ++i)
        if (old->generations[i] != next->generations[i]) files = true;
    if (files && next->shown[FILES]) desk_damage_add(d, next->boxes[FILES]);
    if ((editor || old->stylefs_generation != next->stylefs_generation ||
         old->writable != next->writable) && next->shown[NOTES]) desk_damage_add(d, next->boxes[NOTES]);
    if ((editor || old->stylefs_generation != next->stylefs_generation ||
         old->writable != next->writable) && next->shown[NOTE_WINDOW])
        desk_damage_add(d, next->boxes[NOTE_WINDOW]);
    if (task_state && next->shown[TASKS]) desk_damage_add(d, next->boxes[TASKS]);
    if (old->writable != next->writable && next->shown[ABOUT]) desk_damage_add(d, next->boxes[ABOUT]);

    if (panel) desk_damage_add(d, panel_box());
    else if (clock || old->russian != next->russian)
        desk_damage_add(d, (struct desk_box){width - 102, panel_box().y + 8, 102, 37});
    if (old->menu != next->menu) {
        desk_damage_add(d, start_box());
        desk_damage_add(d, menu_box());
#ifdef STYLEOS_CLEAN_INSTALLED_130
        d->all=true; /* include old flyout even when its state is cleared */
#endif
    }
    for (unsigned i = 0; i < sizeof(old->hot) / sizeof(*old->hot); ++i) {
        if (!desk_box_equal(old->hot[i], next->hot[i])) {
            desk_damage_add(d, old->hot[i]);
            desk_damage_add(d, next->hot[i]);
        }
    }
}
static void maximize(int id)
{
    struct window *w = &win[id];
    if (w->maximized) w->box = w->previous;
    else { w->previous = w->box; w->box = work_area(); }
    w->maximized = !w->maximized;
    if (id == NOTES || id == NOTE_WINDOW) edit_scroll();
}

/* Title commands preserve the existing dirty-document guard and the
 * independent application sessions. A controller never receives a pointer. */
static void close_legacy_window(int id)
{
    struct window *w=&win[id];
    if ((id == NOTES || id == NOTE_WINDOW) && dirty)
        notice = "Перед закрытием сохраните текст";
    else {
        if ((id == NOTES || id == NOTE_WINDOW) && modern_shell()) {
#ifdef STYLEOS_LIVE_VOLUME_39
            if(id==NOTES)paged_editor_open=false;
#ifdef STYLEOS_INSTALLED_STYLEFS
            if(id==NOTE_WINDOW)paged_note_open=false;
#endif
#endif
            document = -1; length = caret = 0; scroll = 0; notice = "";
        }
        w->open=false;
#ifdef STYLEOS_CLEAN_INSTALLED_130
        if (id == MANAGEMENT) management_reset();
#endif
        if(session_kind_for(id)!=DESK_SESSION_COUNT)
            (void)desk_sessions_stop(desk_sessions_global(),session_kind_for(id));
        arch_puts("STYLEOS DESKTOP WINDOW CLOSE\n");
    }
}
#ifdef STYLEOS_OWNED_SHELL_865
static struct {int id,dx,dy;} shell_target={-1,0,0};
static bool queue_window_action(unsigned key,int id,int dx,int dy)
{
    if(id<0||id>=WINDOWS||!s865_shell_submit_command(key))return false;
    shell_target.id=id;shell_target.dx=dx;shell_target.dy=dy;return true;
}
static void apply_window_action(unsigned action)
{
    int id=shell_target.id;
    int dx=shell_target.dx,dy=shell_target.dy;
    shell_target.id=-1;
    if(id<0||id>=WINDOWS||!win[id].open)return;
    struct window *w=&win[id];
    if(action==8){open_window(id);return;}
    if(!visible(id))return;
    front(id);
    if(action==4)close_legacy_window(id);
    else if(action==5)maximize(id);
    else if(action==6){w->minimized=true;arch_puts("STYLEOS DESKTOP WINDOW MINIMIZE\n");}
    else if(action==7&&!w->maximized&&mouse_down){
        drag=id;drag_x=dx;drag_y=dy;drag_moved=false;
    }
}
#endif
static void shell_reboot_request(void)
{
#ifdef STYLEOS_CLEAN_INSTALLED_130
    /* Preserve the explicit update-recovery reset path: no login mount
     * exists there, and a refused reset must leave the failure UI visible. */
    if(update_visible&&s130_wizard_pool_recovery()){desk_reboot();return;}
    session_action132=3;
#else
    if(desk_sessions_has_unsaved(desk_sessions_global())){
        open_window(desk_sessions_notes_unsaved(desk_sessions_global())?NOTE_WINDOW:NOTES);
        notice="Перед перезагрузкой сохраните текст";
    }else{arch_puts("STYLEOS DESKTOP REBOOT\n");desk_reboot();}
#endif
}
static void click(int x, int y)
{
#ifdef STYLEOS_LIVE_VOLUME_46
    s46_cancel();
#endif
#ifdef STYLEOS_OWNED_SHELL_865
    if(!menu&&window_at(x,y)==TASKS){
        struct desk_box b=win[TASKS].box;
        if(y>=b.y+48&&y<b.y+76&&x>=b.x+10&&x<b.x+b.w-10){
            int dx=x-b.x;
            front(TASKS);
            process_switch_tab(dx<b.w*25/100?PROCESS_LIST:
                               dx<b.w*70/100?PROCESS_PERFORMANCE:PROCESS_DETAILS);
            return;
        }
        if(process_tab==PROCESS_LIST&&y>=b.y+b.h-28&&y<b.y+b.h-4&&x>=b.x+b.w-160&&x<b.x+b.w-10){
            front(TASKS);
            if(process_pending)process_confirm();else process_arm();
            return;
        }
        if(process_tab==PROCESS_LIST&&y>=b.y+137&&y<b.y+b.h-48){
            unsigned i=(unsigned)(y-b.y-137)/24;
            front(TASKS);
            process_select(process_offset==process_snapshot_offset&&i<process_reply.returned&&i<process_page_size()?process_rows[i].pid:0);
            return;
        }
    }
    process_cancel();
#endif
    if (contains(start_box(), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x3e))return;
#endif
        menu = !menu;
#ifdef STYLEOS_CLEAN_INSTALLED_130
        start132_reset();
#endif
        return;
    }
    if (contains(language_box(), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x306))return;
#endif
        menu = false; toggle_language(); return;
    }
    if (menu) {
#ifdef STYLEOS_CLEAN_INSTALLED_130
        if(start132_click(x,y))return;
#else
        struct desk_box m = menu_box();
        if (contains(m, x, y)) {
            int d = y - m.y;
#ifdef STYLEOS_OWNED_SHELL_865
            unsigned command=d>=13&&d<58?0x301:d>=58&&d<98?0x302:
                d>=98&&d<140?0x303:d>=156&&d<201?0x304:0x307;
            if(s865_shell_submit_command(command))return;
#endif
            menu = false;
            if (d >= 13 && d < 58) show_folder(DESK_ROOT);
            else if (d < 98 && d >= 58) open_window(ABOUT);
            else if (d < 140 && d >= 98) open_window(TASKS);
            else if (d >= 156 && d < 201) shell_reboot_request();
            return;
        }
        menu = false;
#endif
    }
    if (contains(panel_box(), x, y)) {
        int n = 0;
        for (int i = 0; i < WINDOWS; ++i) if (win[i].open) {
            if (contains(task_button(n++), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
                if(queue_window_action(active()==i?0x200u:0x201u,i,0,0))return;
#endif
                if (active() == i) { win[i].minimized = true; arch_puts("STYLEOS DESKTOP WINDOW MINIMIZE\n"); }
                else open_window(i);
                break;
            }
        }
        return;
    }
    for (int n = WINDOWS - 1; n >= 0; --n) {
        int id = order[n];
        struct window *w = &win[id];
        struct desk_box b = w->box;
        if (!w->open || w->minimized || !contains(b, x, y)) continue;
        int dx = x - b.x, dy = y - b.y, right = b.w - dx;
#ifdef STYLEOS_OWNED_SHELL_865
        if(dy<TITLE&&queue_window_action(0x100u+(unsigned)min(right,126),id,dx,dy))return;
#endif
        front(id);
        if (dy < TITLE) {
            if (right < 42) {
                close_legacy_window(id);
            } else if (right < 84) maximize(id);
            else if (right < 126) {
                w->minimized = true;
                arch_puts("STYLEOS DESKTOP WINDOW MINIMIZE\n");
            } else if (!w->maximized) { drag = id; drag_x = dx; drag_y = dy; drag_moved = false; }
#ifdef STYLEOS_LIVE_VOLUME_39
        } else if(id==FILES&&s41_root_view()){
            if(desk_fs_paged_click(s41_root_view(),b,x,y))++filesystem.revision;
#endif
        } else if (id == FILES && filesystem.mode) {
            int item = desk_fs_click(&filesystem, b, x, y, protected_file_entry());
            if (item == DESK_FS_NEW_TEXT) new_document();
            else if (item >= 0) open_document((unsigned)item);
        } else if (id == FILES && (!modern_shell() || store.writable) && dy >= TITLE + 12 && dy < b.h - 25) {
            int items[DESK_DOCS + 2];
            unsigned count = file_rows(items), at = (unsigned)(dy - TITLE - 12) / ROW;
            if (at < count) pick_file(items[at]);
#ifdef STYLEOS_CLEAN_INSTALLED_130
        } else if (id == MANAGEMENT) {
            management_click(x, y);
#endif
        } else if (id == NOTES || id == NOTE_WINDOW) {
            if (dy >= 52 && dy < 83 && dx >= 12 && dx < 88) {
                if(id==NOTE_WINDOW)new_note();else new_document();
            }
            else if (dy >= 52 && dy < 83 && modern_shell() && dx >= 94 && dx < 192) open_window(FILES);
            else if (dy >= 52 && dy < 83 && ((!modern_shell() && dx >= 94 && dx < 195) ||
                                                (modern_shell() && dx >= 198 && dx < 304))) save();
            else if (dy >= text_top() && dy < b.h - 29 && dx >= 18) {
                caret = offset_at(scroll + (dy - text_top()) / LINE, (dx - 18) / CELL, text_columns(b));
                edit_scroll();
            }
        }
        return;
    }
    if (contains(shortcut_box(0), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x301))return;
#endif
        show_folder(DESK_ROOT);
    } else if (contains(shortcut_box(1), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x305))return;
#endif
        open_window(NOTES);
#ifndef STYLEOS_CLEAN_INSTALLED_130
    } else if (contains(shortcut_box(2), x, y)) {
#ifdef STYLEOS_OWNED_SHELL_865
        if(s865_shell_submit_command(0x308))return;
#endif
        show_folder(DESK_PROJECTS);
#endif
    }
}

static void accent(struct desk_box b)
{
    desk_fill(b.x + 5, b.y, b.w - 10, 2, GOLD);
    desk_fill(b.x + 2, b.y + 2, b.w - 4, 1, GOLD);
}

static void draw_without_data(struct desk_box b)
{
    int right = b.x + b.w - 16, side = min(b.w / 3, 222), left = b.x + side;
    desk_text(b.x + 16, b.y + 53, right, "Мой компьютер", LIGHT);
    desk_fill(b.x + 1, b.y + 83, b.w - 2, 1, STROKE);
    desk_fill(left, b.y + 84, 1, b.h - 85, STROKE);
    desk_text(b.x + 16, b.y + 95, left - 6, "Быстрый доступ", MUTED);
    desk_text(b.x + 16, b.y + 129, left - 6, "Документы", 0x748297);
    desk_text(b.x + 16, b.y + 160, left - 6, "Обновления", 0x748297);
    desk_text(left + 15, b.y + 94, right, "Диски", LIGHT);
    desk_icon(left + 15, b.y + 135, 29, DESK_DRIVE, GOLD);
    desk_text(left + 56, b.y + 135, right, data_description(), LIGHT);
    desk_text(left + 15, b.y + 172, right, "Проверьте диск StyleFS на вторичном IDE 0.", MUTED);
    desk_text(left + 15, b.y + 200, right, "Носитель не форматировался.", MUTED);
}

static void draw_window(int id, int top)
{
    struct desk_editor_draft *previous_draft = rendering_draft;
    if (id == NOTES) rendering_draft = &desk_sessions_global()->editor;
    else if (id == NOTE_WINDOW) rendering_draft = &desk_sessions_global()->notes;
    else rendering_draft = 0;
    struct desk_box b = win[id].box;
    desk_round(b, WINDOW);
    desk_outline(b, STROKE);
    if (id == top) accent(b);
    if (modern_shell()) desk_icon(b.x + 15, b.y + 9, 24, app_icon(id), LIGHT);
    desk_text(b.x + (modern_shell() ? 47 : 16), b.y + 11, b.x + b.w - 128, app_name(id), LIGHT);
    int r = b.x + b.w, y = b.y + 19;
    desk_fill(b.x + 8, b.y + TITLE, b.w - 16, 1, STROKE);
    desk_fill(r - 115, y + 4, 13, 2, LIGHT);
    desk_fill(r - 73, y - 4, 13, 2, LIGHT);
    desk_fill(r - 73, y + 7, 13, 2, LIGHT);
    desk_fill(r - 73, y - 4, 2, 12, LIGHT);
    desk_fill(r - 62, y - 4, 2, 12, LIGHT);
    desk_line(r - 31, y - 3, r - 20, y + 8, LIGHT);
    desk_line(r - 20, y - 3, r - 31, y + 8, LIGHT);

#ifdef STYLEOS_LIVE_VOLUME_39
    if (id == FILES && s41_root_view()) desk_fs_paged_root_draw(s41_root_view(),b);
    else
#endif
    if (id == FILES && modern_shell() && !data_available()) draw_without_data(b);
    else if (id == FILES && filesystem.mode) desk_fs_draw(&filesystem, b);
    else if (id == FILES) {
        int items[DESK_DOCS + 2];
        unsigned count = file_rows(items);
        for (unsigned i = 0; i < count; ++i) {
            int at = items[i], row = b.y + TITLE + 12 + (int)i * ROW;
            if (row + 42 > b.y + b.h - 20) break;
            bool hover = id == top && contains(file_highlight(b, i), mx, my);
            if (hover) desk_round((struct desk_box){b.x + 12, row + 1, b.w - 24, ROW - 2}, 0x253143);
            desk_icon(b.x + 26, row + 1, 38, at < 0 ? DESK_FOLDER : DESK_PAPER, at < 0 ? FOLDER : LIGHT);
            const char *label = at == BACK ? "Назад" : at == DIR_DOCUMENTS ? folders[DESK_DOCUMENTS] :
                                at == DIR_PROJECTS ? folders[DESK_PROJECTS] : files[at];
            desk_text(b.x + 84, row + 11, r - 16, label, LIGHT);
        }
        int foot = b.y + b.h - 24;
        if (!store.writable) desk_text(b.x + 18, foot, r - 10, "Диск данных не доступен для записи", MUTED);
        else if (modern_shell()) desk_text(b.x + 18, foot, r - 10, "Старый диск заметок. Обновления недоступны.", MUTED);
        else if (current_folder != DESK_ROOT) desk_text(b.x + 18, foot, r - 10, folders[current_folder], MUTED);
    } else if (id == NOTES || id == NOTE_WINDOW) {
        desk_round((struct desk_box){b.x + 12, b.y + 52, 76, 31}, 0x253143);
        desk_text(b.x + 22, b.y + 58, b.x + 84, "Новый", LIGHT);
        if (modern_shell()) {
            desk_round((struct desk_box){b.x + 94, b.y + 52, 98, 31}, 0x253143);
            desk_text(b.x + 103, b.y + 58, b.x + 191, "Открыть", LIGHT);
            desk_round((struct desk_box){b.x + 198, b.y + 52, 106, 31}, 0x4e3c2a);
            desk_text(b.x + 207, b.y + 58, b.x + 303, "Сохранить", LIGHT);
        } else {
            desk_round((struct desk_box){b.x + 94, b.y + 52, 101, 31}, 0x4e3c2a);
            desk_text(b.x + 102, b.y + 58, b.x + 194, "Сохранить", LIGHT);
        }
        const struct sfs_entry *entry = filesystem.mode && document >= 0 ?
            sfs_entry_at(&filesystem.disk, (unsigned)document) : 0;
        const char *label = filesystem.mode ? (entry ? entry->name : "Без имени") :
                                              (document < 0 ? "Без имени" : files[document]);
#ifdef STYLEOS_LIVE_VOLUME_39
        if(id==NOTES&&paged_editor_open)label=paged_editor_name;
#ifdef STYLEOS_INSTALLED_STYLEFS
        if(id==NOTE_WINDOW&&paged_note_open)label=paged_note_name;
#endif
#endif
        if (modern_shell()) {
            desk_fill(b.x + 10, b.y + 89, b.w - 20, 1, STROKE);
            desk_round((struct desk_box){b.x + 12, b.y + 94, 236, 29}, 0x4e3c2a);
            int end = desk_text(b.x + 22, b.y + 98, b.x + 229, label, LIGHT);
            if (dirty) desk_text(end + 6, b.y + 98, b.x + 244, "*", GOLD);
            desk_fill(b.x + 12, b.y + 121, 236, 2, GOLD);
        } else {
            desk_text(b.x + 210, b.y + 58, r - 15, label, MUTED);
            desk_round((struct desk_box){b.x + 12, b.y + 90, b.w - 24, b.h - 120}, 0x111a25);
        }
        int tr = 0, tc = 0, ncols = text_columns(b), nrows = text_rows(b);
        for (size_t off = 0; off < length;) {
            size_t n;
            uint32_t cp = desk_utf8(content + off, length - off, &n);
            if (tr >= scroll + nrows) break;
            if (tr >= scroll && cp >= 32)
                (void)desk_glyph(b.x + 18 + tc * CELL, b.y + text_top() + (tr - scroll) * LINE, r - 15, cp, LIGHT);
            advance(cp, ncols, &tr, &tc);
            off += n;
        }
        if (id == top) {
            position(caret, ncols, &tr, &tc);
            if (tr >= scroll && tr < scroll + nrows)
                desk_fill(b.x + 18 + tc * CELL, b.y + text_top() + 2 + (tr - scroll) * LINE, 1, 17, GOLD);
        }
        if (modern_shell()) {
            desk_fill(b.x + 10, b.y + b.h - 27, b.w - 20, 1, STROKE);
            desk_text(r - 65, b.y + b.h - 23, r - 9, "UTF-8", MUTED);
        }
        desk_text(b.x + 14, b.y + b.h - 24, r - (modern_shell() ? 77 : 12), notice, MUTED);
    } else if (id == TASKS) {
#ifdef STYLEOS_OWNED_SHELL_865
        const int t1=b.x+b.w*25/100,t2=b.x+b.w*70/100;
        const int tx[4]={b.x+10,t1,t2,r-10};
        const char *const tabs[PROCESS_TAB_COUNT]={"Процессы","Производительность","Подробности"};
        for(unsigned i=0;i<PROCESS_TAB_COUNT;++i){
            if(i==process_tab)desk_fill(tx[i],b.y+48,tx[i+1]-tx[i],27,0x344154);
            desk_text(tx[i]+4,b.y+53,tx[i+1]-3,tabs[i],i==process_tab?GOLD:LIGHT);
        }
        desk_fill(b.x+10,b.y+76,b.w-20,1,STROKE);
        if(!process_valid){
            desk_text(b.x+12,b.y+88,r-10,"Снимок недоступен",MUTED);
        }else if(process_tab==PROCESS_PERFORMANCE){
            char buf[24];
            desk_text(b.x+12,b.y+88,r-12,"Пользовательские процессы",GOLD);
            process_decimal(buf,process_reply.total);
            desk_text(b.x+12,b.y+114,b.x+b.w*70/100,"Зарегистрировано",LIGHT);
            desk_text(b.x+b.w*70/100,b.y+114,r-12,buf,LIGHT);
            process_decimal(buf,process_live_bytes()/1024u);
            desk_text(b.x+12,b.y+138,b.x+b.w*70/100,"Страницы процессов, КиБ",LIGHT);
            desk_text(b.x+b.w*70/100,b.y+138,r-12,buf,LIGHT);
            desk_text(b.x+12,b.y+162,r-12,"CPU %: нет измерения времени",MUTED);
            desk_text(b.x+12,b.y+186,r-12,"RAM системы: нет измерения",MUTED);
            desk_text(b.x+12,b.y+210,r-12,"Диск / сеть: нет измерения",MUTED);
        }else{
            const int a=b.x+b.w*32/100,c=b.x+b.w*47/100,d=b.x+b.w*65/100,e=b.x+b.w*82/100;
            char nbuf[24];
            int pos=desk_text(b.x+12,b.y+84,r-12,"Прил. ",MUTED);
            process_decimal(nbuf,process_reply.applications);pos=desk_text(pos,b.y+84,r-12,nbuf,LIGHT);
            pos=desk_text(pos,b.y+84,r-12,"  Фон. ",MUTED);
            process_decimal(nbuf,process_reply.background);pos=desk_text(pos,b.y+84,r-12,nbuf,LIGHT);
            pos=desk_text(pos,b.y+84,r-12,"  Сист. ",MUTED);
            process_decimal(nbuf,process_reply.system);desk_text(pos,b.y+84,r-12,nbuf,LIGHT);
            if(!process_reply.returned){
                desk_text(b.x+12,b.y+113,r-12,"Нет зарегистрированных процессов",LIGHT);
            }else{
                desk_text(b.x+12,b.y+111,a-3,"Имя",MUTED);
                desk_text(a,b.y+111,c-3,"PID",MUTED);
                desk_text(c,b.y+111,d-3,process_tab==PROCESS_LIST?"Группа":"PPID",MUTED);
                desk_text(d,b.y+111,e-3,process_tab==PROCESS_LIST?"Статус":"Окна",MUTED);
                desk_text(e,b.y+111,r-8,process_tab==PROCESS_LIST?"КиБ":"Тики",MUTED);
                unsigned end=process_page_size();
                if(end>process_reply.returned)end=process_reply.returned;
                for(unsigned i=0;i<end;++i){
                    const struct pa_row *p=&process_rows[i];
                    int y=b.y+137+(int)i*24;
                    char buf[24];
                    if(process_tab==PROCESS_LIST&&p->pid==process_selected)
                        desk_fill(b.x+9,y-2,b.w-18,23,0x344154);
                    desk_text(b.x+12,y,a-3,p->name,LIGHT);
                    process_decimal(buf,p->pid);desk_text(a,y,c-3,buf,LIGHT);
                    if(process_tab==PROCESS_LIST){
                        desk_text(c,y,d-3,p->group==PI_APPLICATIONS?"Прил.":p->group==PI_BACKGROUND?"Фон":"Сист.",LIGHT);
                        desk_text(d,y,e-3,p->state==PR_READY?"Готов":p->state==PR_WAITING?"Ждёт":"Вып.",LIGHT);
                        process_decimal(buf,p->resident_bytes/1024u);
                    }else{
                        process_decimal(buf,p->parent_pid);desk_text(c,y,d-3,buf,LIGHT);
                        process_decimal(buf,p->open_windows);desk_text(d,y,e-3,buf,LIGHT);
                        process_decimal(buf,p->cpu_ticks);
                    }
                    desk_text(e,y,r-8,buf,MUTED);
                }
            }
        }
        desk_text(b.x+12,b.y+b.h-48,r-10,process_tab==PROCESS_DETAILS?"Тики: принятые IRQ, не время CPU":"CPU %: нет данных; память: страницы",MUTED);
        if(process_pending){
            char buf[24];process_decimal(buf,process_pending);
            int after=desk_text(b.x+12,b.y+b.h-25,r-165,"Завершить PID ",GOLD);
            desk_text(after,b.y+b.h-25,r-165,buf,GOLD);
        }else desk_text(b.x+12,b.y+b.h-25,r-165,process_notice?process_notice:"F8 / PgUp / PgDn",MUTED);
        if(process_tab==PROCESS_LIST&&(process_pending||process_has_pid(process_selected))){
            desk_round((struct desk_box){r-160,b.y+b.h-28,150,24},0x76572f);
            desk_text(r-154,b.y+b.h-25,r-12,process_pending?"Подтвердить":"Завершить",LIGHT);
        }
#else
        const struct desk_sessions *sessions = desk_sessions_global();
        desk_text(b.x + 18, b.y + 55, r - 15, "Процессы StyleOS", GOLD);
        desk_text(b.x + 18, b.y + 87, b.x + 251, "Оболочка", LIGHT);
        char pid_text[32];
        unsigned row = 1;
        const uint32_t shell_pid = sessions->shell_pid;
        unsigned number = shell_pid, n = 0;
        char rev[12];
        do { rev[n++] = (char)('0' + number % 10); number /= 10; } while (number);
        pid_text[0] = 'P'; pid_text[1] = 'I'; pid_text[2] = 'D'; pid_text[3] = ' ';
        for (unsigned j = 0; j < n; ++j) pid_text[4 + j] = rev[n - j - 1];
        pid_text[4 + n] = 0;
        desk_text(b.x + 257, b.y + 87, r - 15, pid_text, MUTED);
        for (int kind = 0; kind < DESK_SESSION_COUNT; ++kind) {
            uint32_t pid = desk_sessions_pid(sessions, (enum desk_session_kind)kind);
            if (!pid) continue;
            int y = b.y + 87 + (int)(row++) * 28;
            desk_text(b.x + 18, y, b.x + 251, desk_sessions_name((enum desk_session_kind)kind), LIGHT);
            n = 0; number = pid;
            do { rev[n++] = (char)('0' + number % 10); number /= 10; } while (number);
            for (unsigned j = 0; j < n; ++j) pid_text[4 + j] = rev[n - j - 1];
            pid_text[4 + n] = 0;
            desk_text(b.x + 257, y, r - 15, pid_text, MUTED);
        }
        desk_text(b.x + 18, b.y + b.h - 27, r - 15, "F10: обновить оболочку, сохранить приложения", MUTED);
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
    } else if (id == MANAGEMENT) {
        management_draw(b);
#endif
    } else {
#ifdef STYLEOS_DESKTOP_UPDATE
        desk_text(b.x + 18, b.y + 60, r - 15, "StyleOS Desktop v0.7", LIGHT);
#else
        desk_text(b.x + 18, b.y + 60, r - 15, "StyleOS Desktop v0.6", LIGHT);
#endif
        desk_text(b.x + 18, b.y + 90, r - 15, "x86-64 UEFI", MUTED);
        desk_text(b.x + 18, b.y + 120, r - 15, (input_flags & 1) ? "Клавиатура PS/2 готова" : "Нет клавиатуры PS/2", MUTED);
        desk_text(b.x + 18, b.y + 149, r - 15, (input_flags & 2) ? "Мышь PS/2 готова" : "Нет мыши PS/2", MUTED);
        desk_text(b.x + 18, b.y + 178, r - 15, data_description(), MUTED);
#ifdef STYLEOS_DESKTOP_UPDATE
        desk_text(b.x + 18, b.y + 207, r - 15, desk_update_status(), LIGHT);
#endif
    }
    rendering_draft = previous_draft;
}

static void draw(void)
{
    desk_wallpaper();
    for (unsigned i = 0; i < sizeof(desktop_shortcuts)/sizeof(*desktop_shortcuts); ++i) {
        struct desk_box b = shortcut_box(i);
        if (!desk_clip_visible(b)) continue;
        if (contains(b, mx, my)) desk_round(b, 0x2b374b);
        desk_icon(b.x + (modern_shell() ? 27 : 15), b.y + 3, 50,
                  i == 2 ? DESK_FOLDER : app_icon((int)i), i == 2 ? FOLDER : LIGHT);
        const char *label = i == 2 ? folders[DESK_PROJECTS] :
                            i == 1 && modern_shell() ? "Редактор" : app_name((int)i);
        desk_text(b.x + 9, b.y + 57, b.x + b.w, label, LIGHT);
    }
    int top = active();
    for (unsigned i = 0; i < WINDOWS; ++i) {
#ifdef STYLEOS_CLEAN_INSTALLED_130
        if (order[i] == MANAGEMENT && management_foreground()) continue;
#endif
        if (visible(order[i]) && desk_clip_visible(win[order[i]].box)) draw_window(order[i], top);
    }

    /* Only authenticated kernel-owned tiles, never direct user pointers. */
#ifdef STYLEOS_OWNED_SHELL_865
    (void)ndb_paint_top(nwc_global(),width,work_area().h,native_input.raised,native_plot,native_fill,0);
#else
    (void)ndb_paint_rects(nwc_global(),width,work_area().h,native_plot,native_fill,0);
#endif

#ifdef STYLEOS_CLEAN_INSTALLED_130
    if (management_foreground() && desk_clip_visible(win[MANAGEMENT].box))
        draw_window(MANAGEMENT, top);
#endif
    struct desk_box panel = panel_box(), start = start_box();
    desk_fill(panel.x, panel.y, panel.w, panel.h, PANEL);
    desk_fill(panel.x, panel.y, panel.w, 1, 0x2c394d);
    if (menu || contains(start, mx, my)) { desk_round(start, 0x1a2638); desk_outline(start, 0x414e61); }
#ifdef STYLEOS_CLEAN_INSTALLED_130
    desk_icon(start.x+(start.w-32)/2,panel.y+8,32,DESK_LOGO,LIGHT);
#else
    desk_icon(24, panel.y + 8, 32, DESK_LOGO, LIGHT);
    desk_text(66, panel.y + 16, 163, "StyleOS", LIGHT);
#endif
    int n = 0;
    for (int i = 0; i < WINDOWS; ++i) if (win[i].open) {
        struct desk_box b = task_button(n++);
        desk_round(b, i == top ? 0x202c3e : 0x172231);
        if (i == top) accent(b);
        int glyph=b.w<25?b.w-2:23;
        if(glyph>0)desk_icon(b.x + (b.w<70?(b.w-glyph)/2:12), b.y+(b.h-glyph)/2, glyph, app_icon(i), LIGHT);
        if(b.w>=70)desk_text(b.x + 45, b.y + 14, b.x + b.w - 3,
                  modern_shell() && i == NOTES ? "Редактор" : app_name(i), LIGHT);
    }
#ifdef STYLEOS_OWNED_SHELL_865
    for(unsigned i=0;i<native_panel.count;++i){
        const struct nwc_task *task=&native_panel.tasks[i];
        struct desk_box b=ndb_task_box(width,height,native_panel.slots,native_panel.legacy+i);
        if(!b.w)continue;
        bool focused=native_panel.focus==task->window_id;
        desk_round(b,focused?0x202c3e:0x172231);
        if(focused)accent(b);
        uint32_t color=task->minimized?MUTED:LIGHT;
        int glyph=b.w<25?b.w-2:23;
        if(glyph>0)desk_icon(b.x+(b.w<70?(b.w-glyph)/2:12),b.y+(b.h-glyph)/2,glyph,DESK_TASK,color);
        const struct ws_window *w=ws_find(ws_global(),task->window_id);
        if(w&&w->owner_pid==task->pid&&b.w>=70)
            desk_text(b.x+45,b.y+14,b.x+b.w-3,w->title,color);
#if defined(STYLEOS_CLEAN_INSTALLED_130)
        if(space133_quick&&s133_space_task_selected(task))desk_outline(b,CE133_ACCENT);
#endif
        if(native_drag_armed&&ndb_task_equal(task,&native_drag_hover))
            desk_outline(b,GOLD);
    }
#endif
    struct desk_box lang = language_box();
    desk_round(lang, contains(lang, mx, my) ? 0x34455e : 0x202c40);
    desk_text(lang.x + 9, panel.y + 16, width - 61, russian ? "RU" : "EN", LIGHT);
    desk_text(width - 59, panel.y + 16, width - 4, clock_text, LIGHT);
#ifdef STYLEOS_CLEAN_INSTALLED_130
    start132_draw();
#ifndef STYLEOS_REVERSE_ACCEPTANCE
    /* Same existing system notice rectangle and theme; no new window or
     * change of application focus. Dismiss on the next ordinary input. */
    if (reverse_global_notice && !close133_waiting && !menu) {
        const struct desk_box b = close133_box();
        desk_round(b, PANEL); desk_outline(b, GOLD);
        desk_text(b.x + 10, b.y + 8, b.x + b.w - 8, reverse_global_notice, LIGHT);
    }
#endif
    if(close133_waiting){struct desk_box b=close133_box(),a=close133_cancel_box();desk_round(b,PANEL);desk_outline(b,GOLD);
        desk_text(b.x+10,b.y+8,a.x-4,"Сохраните данные",LIGHT);desk_round(a,0x34455e);desk_text(a.x+8,a.y+5,a.x+a.w-4,"Отмена",LIGHT);}
#else
    if (menu && desk_clip_visible(menu_box())) {
        struct desk_box m = menu_box();
        desk_round(m, 0x1d2838);
        desk_outline(m, STROKE);
        static const uint8_t symbols[] = {DESK_FILE_MANAGER, DESK_INFO, DESK_TASK, DESK_RESTART, DESK_POWER};
        static const char *const labels[] = {"Файлы", "О системе", processes_name, "Перезагрузить", "Выключить"};
        desk_fill(m.x + 17, m.y + 147, m.w - 34, 1, STROKE);
        for (unsigned i = 0; i < sizeof menu_rows/sizeof *menu_rows; ++i) {
            int y = m.y + menu_rows[i];
            struct desk_box b = menu_highlight(m, (unsigned)i);
            bool enabled=i!=4;
            if (enabled && contains(b, mx, my)) desk_round(b, 0x76572f);
            unsigned glyph = i == 0 ? app_icon(FILES) : i == 2 ? app_icon(TASKS) : symbols[i];
            desk_icon(m.x + 27, y + 6, 24, glyph, enabled ? LIGHT : 0x7b8595);
            desk_text(m.x + 76, y + 8, m.x + m.w - 10,
                      i == 0 ? app_name(FILES) : labels[i], enabled ? LIGHT : 0x7b8595);
        }
    }
#endif
    struct desk_box target = drop_target(mx, my);
    if (target.w) desk_outline(target, GOLD);
#ifdef STYLEOS_INSTALLED_STYLEFS
    update_draw();
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
    drop_picker_draw();tea133_draw();capsule133_draw();ce133_draw();space133_quick_draw();space133_draw();
#endif
    /* Draw a visible cursor last without using any firmware callbacks. */
    for (int i = 0; i < 14; ++i) desk_fill(mx, my + i, i / 2 + 2, 1, 0x0b1018);
    for (int i = 1; i < 12; ++i) desk_fill(mx + 1, my + i, i / 2 + 1, 1, 0xf3f0e9);
    desk_line(mx + 4, my + 10, mx + 8, my + 16, LIGHT);
}

static bool mouse(const struct desk_event *event)
{
    mx = clamp(mx + event->dx, 0, width - 1);
    my = clamp(my + event->dy, 0, height - 1);
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(menu&&start132_keyboard_focus&&(event->dx||event->dy)){start132_keyboard_focus=false;shell_refreshed=true;}
#endif
    bool down = (event->buttons & 1) != 0;
    bool pressed = down && !mouse_down;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(close133_capture||(close133_waiting&&pressed&&contains(close133_box(),mx,my))){
        if(close133_waiting&&pressed){close133_capture=true;if(contains(close133_cancel_box(),mx,my))close133_cancel_ui();}
        if(!down)close133_capture=false;
        mouse_down=down;return false;
    }
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
    if(space133_visible||space133_mouse_capture){mouse_down=down;bool secondary=(event->buttons&2)!=0;bool right=secondary&&!native_secondary_down;native_secondary_down=secondary;if(right&&space133_visible){space133_secondary(mx,my);}else if(pressed&&space133_visible){space133_mouse_capture=true;space133_mouse(mx,my);}else if(!down)space133_mouse_capture=false;return false;}
    if(ce133_ui.token||ce133_capture){mouse_down=down;if(pressed&&ce133_ui.token){ce133_capture=true;ce133_mouse(mx,my);}else if(!down)ce133_capture=false;return false;}
    if(capsule133_id||capsule133_capture){
        if(pressed&&capsule133_id){capsule133_capture=true;
            if(contains(capsule133_button(false),mx,my))capsule133_finish(false);
            else if(contains(capsule133_button(true),mx,my)){if(capsule133_drawn_last)capsule133_finish(true);else capsule133_next();}}
        if(!down)capsule133_capture=false;mouse_down=down;return false;
    }
    if(tea133_waiting&&pressed&&contains(tea133_wait_box(),mx,my)){
        tea133_capture=true;if(contains(tea133_wait_cancel(),mx,my))tea133_finish(false);mouse_down=down;return false;
    }
    if(tea133_modal||tea133_capture){
        if(pressed&&tea133_modal){tea133_capture=true;
            if(contains(tea133_button(true),mx,my)){if(tea133_modal==5&&!tea133_import_info.last)tea133_next();else tea133_finish(true);}
            else if((tea133_modal==2||tea133_modal==5)&&contains(tea133_button(false),mx,my))tea133_finish(false);
            else if(tea133_modal==5&&tea133_import_info.state_only&&tea133_import_info.last)for(unsigned i=0;i<3;i++)if(contains(tea133_mode_button(i),mx,my)){tea133_choose((enum sc133_state_policy)i);break;}}
        if(!down)tea133_capture=false;mouse_down=down;return false;
    }
    if(drop_picker_id||drop_picker_capture){
        if(pressed&&drop_picker_id){drop_picker_capture=true;
            if(contains(drop_picker_button(false),mx,my))drop_picker_finish(false);
            else if(contains(drop_picker_button(true),mx,my))drop_picker_finish(true);
            else if(contains(drop_picker_root_button(0),mx,my))drop_picker_browse(0);
            else if(contains(drop_picker_root_button(1),mx,my))drop_picker_browse(1);
            else if(drop_picker_page.up&&contains(drop_picker_nav(0),mx,my))drop_picker_move(DD133_PICK_UP);
            else if(drop_picker_page.previous&&contains(drop_picker_nav(1),mx,my))drop_picker_move(DD133_PICK_PREV);
            else if(drop_picker_page.next&&contains(drop_picker_nav(2),mx,my))drop_picker_move(DD133_PICK_NEXT);
            else for(unsigned i=0;i<drop_picker_page.count;i++)if(drop_picker_page.folder[i]&&contains(drop_picker_row(i),mx,my)){drop_picker_move(i);break;}}
        if(!down)drop_picker_capture=false;
        mouse_down=down;return false;
    }
#endif
#ifdef STYLEOS_OWNED_SHELL_865
    const bool secondary=(event->buttons&2u)!=0;
    const bool secondary_press=secondary&&!native_secondary_down;
    native_secondary_down=secondary;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(menu&&secondary_press&&!down&&!mouse_down){(void)start132_secondary(mx,my);return false;}
    if(menu&&start132_context_index>=0&&(event->dx||event->dy))shell_refreshed=true;
#endif
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
    if(update_visible||update_capture){
        if(pressed&&update_visible){
            update_capture=true;
            struct desk_box b=update_box();
            enum uw_action a=uw_hit(&update_state,&update_source,mx-b.x,my-b.y);
            if(mx>=b.x+824&&mx<b.x+872&&my>=b.y&&my<b.y+36)
                a=update_state.screen==UW_READY?UW_ACT_LATER:UW_ACT_CLOSE;
            update_action(a);
        }
        if(!down)update_capture=false;
        mouse_down=down;return true;
    }
#endif
#ifdef STYLEOS_OWNED_SHELL_865
    const bool blocked=menu||drag>=0||transfer.id>=0
#ifdef STYLEOS_CLEAN_INSTALLED_130
        || (!native_input.capture && management_foreground() &&
            contains(win[MANAGEMENT].box,mx,my))
#endif
        ;
    const bool released=!down&&mouse_down;
    const uint32_t source=native_input.capture;
    /* A panel click uses the exact last displayed token, never a recomputed
     * index. Consume the entire press/release sequence even on refusal. */
    if(native_panel_press){
        if(!down)native_panel_press=false;
        mouse_down=down;
        return false;
    }
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(space133_context&&pressed){(void)space133_quick_click(mx,my);if(space133_visible)space133_mouse_capture=true;else native_panel_press=true;mouse_down=down;return false;}
    if(secondary_press&&!down&&!mouse_down&&!source&&!blocked&&space133_quick){
        const struct nwc_task *task=ndb_task_hit(&native_panel,width,height,legacy_task_count(),mx,my);
        if(task&&space133_quick_context(task,mx)){native_drag_cancel();return false;}
        space133_quick_reset();
    }
    if(pressed&&space133_quick&&(blocked||source||event->modifiers!=DESK_CTRL))space133_quick_reset();
#endif
    if(pressed&&!blocked&&!source){
        const struct nwc_task *task=ndb_task_hit(&native_panel,width,height,legacy_task_count(),mx,my);
        if(task){
#ifdef STYLEOS_CLEAN_INSTALLED_130
            if(event->modifiers==DESK_CTRL){(void)space133_quick_toggle(task);native_panel_press=true;native_drag_cancel();mouse_down=down;current_file_click.id=-1;last_file_click.at=0;return false;}
#endif
            bool minimize=!task->minimized&&native_input.focus==task->window_id;
            if(nwc_task_set_minimized((struct nwc_service *)nwc_global(),task,minimize)==NWC_OK){
                native_input.focus=minimize?0:task->window_id;
                native_input.raised=minimize?0:task->window_id;
                arch_puts(minimize?"STYLEOS DD73 TASK MINIMIZE\n":"STYLEOS DD73 TASK ACTIVATE\n");
            }
            native_panel_press=true;native_drag_cancel();
            mouse_down=down;current_file_click.id=-1;last_file_click.at=0;
            return false;
        }
    }
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(pressed&&space133_quick)space133_quick_reset();
#endif
    if(secondary_press&&!down&&!mouse_down&&!source&&ndb_route_secondary((struct nwc_service *)nwc_global(),&native_input,width,work_area().h,mx,my,event->modifiers,blocked)){
        native_drag_cancel();current_file_click.id=-1;last_file_click.at=0;return false;
    }
    if(pressed){native_drag_cancel();native_press_x=mx;native_press_y=my;}
    if(blocked)native_drag_cancel();
    if(ndb_route_pointer((struct nwc_service *)nwc_global(),&native_input,
                         width,work_area().h,mx,my,event->buttons&~2u,event->modifiers,
                         pressed,released,blocked)){
        if(!native_input.pointer_delivered)native_drag_cancel();
        if(pressed&&native_input.pointer_delivered&&!blocked&&native_input.capture&&
           ndb_task_get(nwc_global(),native_input.capture,&native_drag_source)&&
           !native_drag_source.minimized)
            native_drag_armed=true;
        if(native_drag_armed&&(!ndb_task_current(nwc_global(),&native_drag_source)||
           native_input.focus!=native_drag_source.window_id))native_drag_cancel();
        const bool moved=mx-native_press_x>5||native_press_x-mx>5||
                         my-native_press_y>5||native_press_y-my>5;
        if(native_drag_armed&&moved&&source==native_drag_source.window_id){
            const struct nwc_task *target=ndb_task_hit(&native_panel,width,height,
                                                       legacy_task_count(),mx,my);
            if(down&&!pressed){
                /* Retain exact last observed hover; no activation on hover. */
                native_drag_hover=(struct nwc_task){0};
                if(target&&target->pid!=native_drag_source.pid&&
                   ndb_task_current(nwc_global(),target))native_drag_hover=*target;
            }else if(released){
                if(target){
                    if(ndb_task_equal(target,&native_drag_hover)&&
                       ndb_task_current(nwc_global(),target)&&
                       native_drop_task_gesture(source,target)){
                        native_input.focus=target->window_id;
                        native_input.raised=target->window_id;
                    }
                }else if(!contains(panel_box(),mx,my)){
                    uint32_t win_id=ndb_hit_top(nwc_global(),width,work_area().h,native_input.raised,mx,my);
                    if(win_id&&win_id!=source)native_drop_gesture(source,win_id);
                }
            }
        }
        if(released)native_drag_cancel();
        mouse_down=down;
        current_file_click.id=-1;last_file_click.at=0;
        return false;
    }
#endif
    bool inserted = false;
    if (current_file_click.id >= 0 &&
        (mx - current_file_click.x > 5 || current_file_click.x - mx > 5 ||
         my - current_file_click.y > 5 || current_file_click.y - my > 5))
        current_file_click.id = -1;
    if (pressed) {
        bool in_files = filesystem.mode && !menu && !contains(panel_box(), mx, my) && window_at(mx, my) == FILES;
        int item = in_files ? desk_fs_hit_item(&filesystem, win[FILES].box, mx, my) : -1;
        uint64_t now = item >= 0 ? desk_pointer_clock() : 0;
        second_file_click = item >= 0 && last_file_click.id == item &&
            last_file_click.revision == filesystem.revision && desk_pointer_near(last_file_click.at, now) &&
            last_file_click.x >= mx - 5 && last_file_click.x <= mx + 5 &&
            last_file_click.y >= my - 5 && last_file_click.y <= my + 5;
        last_file_click.at = 0;
        current_file_click = (struct file_click){.id = item, .x = mx, .y = my, .at = now};
        int source = item >= 0 ? desk_fs_drag_source(&filesystem, win[FILES].box, mx, my) : -1;
        transfer.id = source;
        transfer.generation = filesystem.disk.generation;
        transfer.x = mx;
        transfer.y = my;
        transfer.lifted = false;
        click(mx, my);
        current_file_click.revision = filesystem.revision;
    }
    else if (down && drag >= 0) {
        struct desk_box *b = &win[drag].box;
        struct desk_box a = work_area();
        int x = clamp(mx - drag_x, a.x, a.x + a.w - b->w);
        int y = clamp(my - drag_y, a.y, a.y + a.h - b->h);
        if (x != b->x || y != b->y) drag_moved = true;
        b->x = x;
        b->y = y;
    } else if (!down && drag >= 0) {
        if (drag_moved) arch_puts("STYLEOS DESKTOP WINDOW DRAG\n");
        drag = -1;
    } else if (transfer.id >= 0) {
        if (down && (mx - transfer.x > 5 || transfer.x - mx > 5 ||
                     my - transfer.y > 5 || transfer.y - my > 5)) transfer.lifted = true;
        if (!down) {
            if (transfer.lifted) inserted = insert_drop();
            transfer.id = -1;
            transfer.lifted = false;
        }
    }
    if (!down && mouse_down) {
        if (!inserted && current_file_click.id >= 0 && !menu && window_at(mx, my) == FILES &&
            current_file_click.revision == filesystem.revision &&
            desk_fs_hit_item(&filesystem, win[FILES].box, mx, my) == current_file_click.id) {
            uint64_t now = desk_pointer_clock();
            if (second_file_click && desk_pointer_near(current_file_click.at, now)) {
                int opened = desk_fs_open_item(&filesystem, current_file_click.id);
                if (opened >= 0) open_document((unsigned)opened);
                arch_puts("STYLEOS DESKTOP FILE DOUBLE CLICK\n");
                inserted = true;
            } else {
                last_file_click = current_file_click;
                last_file_click.at = now;
            }
        }
        current_file_click.id = -1;
    }
    mouse_down = down;
    return pressed || inserted;
}

static void initial_windows(void)
{
    int h = work_area().h;
    win[FILES].box = (struct desk_box){width * 688 / 1536, h * 128 / 804, width * 756 / 1536, max(350, h * 419 / 804)};
    win[NOTES].box = (struct desk_box){width * 405 / 1536, h * 175 / 804, width * 900 / 1536, h * 488 / 804};
    win[NOTE_WINDOW].box = (struct desk_box){width * 435 / 1536, h * 200 / 804,
                                             width * 830 / 1536, h * 445 / 804};
    win[TASKS].box = (struct desk_box){width / 3, h / 6, min(width / 2, 510), min(h * 4 / 5, 316)};
    win[ABOUT].box = (struct desk_box){width / 3, h / 5, min(width / 2, 490), min(h * 4 / 5, 238)};
#ifdef STYLEOS_CLEAN_INSTALLED_130
    const int mw = min(width - 24, 620), mh = min(h - 24, 430);
    win[MANAGEMENT].box = (struct desk_box){(width - mw) / 2, (h - mh) / 2, mw, mh};
#endif
    if (modern_shell()) {
        int x = width * 182 / 1536, y = h * 54 / 804;
        win[FILES].box = (struct desk_box){x, y, width - x - 46, h - y - 49};
        win[NOTES].box = (struct desk_box){x + 24, y + 27, width - x - 76, h - y - 75};
        win[NOTE_WINDOW].box = (struct desk_box){x + 48, y + 43, width - x - 125, h - y - 116};
    }
    win[FILES].open = true;
}

/* Recreate only compositor-owned view state. App PIDs, unsaved document text,
 * file-system and open app sessions are never reinitialized on F10. */
static void restart_shell(void)
{
#if defined(STYLEOS_DESKTOP_V0) || (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    desktop_kernel_boundary864();
#endif
    struct desk_sessions *sessions = desk_sessions_global();
    uint32_t new_pid = desk_sessions_restart_shell(sessions);
    if (!new_pid) { arch_puts("STYLEOS SHELL RESTART REFUSED\n"); return; }
    bool opened[WINDOWS];
    for (int i = 0; i < WINDOWS; ++i) {
        opened[i] = win[i].open;
        win[i] = (struct window){0};
    }
    order[0] = ABOUT; order[1] = TASKS; order[2] = NOTE_WINDOW;
    order[3] = NOTES; order[4] = FILES;
#ifdef STYLEOS_CLEAN_INSTALLED_130
    order[5] = MANAGEMENT;
    management_reset();
    if (opened[MANAGEMENT]) management_opened();
#endif
    menu = false;
    drag = -1;
#ifdef STYLEOS_OWNED_SHELL_865
    /* F10 must not reinterpret a still-held physical button as a fresh
     * press after losing native capture. Consume motion until release. */
    const bool held_native=mouse_down&&(native_input.capture||native_panel_press);
#endif
    mouse_down = false;
    second_file_click = false;
    last_file_click.at = 0;
    current_file_click.id = -1;
    transfer.id = -1;
    transfer.lifted = false;
    initial_windows();
    for (int i = 0; i < WINDOWS; ++i) win[i].open = opened[i];
#ifdef STYLEOS_OWNED_SHELL_865
    process_cancel();process_selected=0;process_notice=0;process_tab=PROCESS_LIST;
    process_offset=0;process_tab_report=false;process_dirty=true;
#endif
    shell_refreshed = true;
#ifdef STYLEOS_OWNED_SHELL_865
    native_input=(struct ndb_input){0};
    native_drag_cancel();
    native_panel_press=held_native;
    mouse_down=held_native;
#endif
    print_pid("STYLEOS SHELL RESTART pid=", new_pid);
#if defined(STYLEOS_DESKTOP_V0) || (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    desktop_kernel_boundary864();
#endif
    arch_puts("STYLEOS DESKTOP SHELL RESTART\n");
}

static bool update_clock(void)
{
    unsigned h, m;
    if (!desk_clock(&h, &m)) return false;
    char values[5] = {(char)('0' + h / 10), (char)('0' + h % 10), ':', (char)('0' + m / 10), (char)('0' + m % 10)};
    bool change = false;
    for (unsigned i = 0; i < sizeof(values); ++i) {
        if (clock_text[i] != values[i]) change = true;
        clock_text[i] = values[i];
    }
    return change;
}

#if (defined(STYLEOS_TEST_DESKTOP_FRAME_852) || defined(STYLEOS_OWNED_SHELL_865))
/* Reuse the real shell renderer and initial window geometry. This diagnostic
 * does not enter the event loop, probe devices, mount storage or create PIDs. */
size_t desk_first_frame_852(const struct desktop_surface *surface)
{
    if (!desktop_surface_valid(surface) || surface->width < 800 || surface->height < 600)
        return 0;
    width = (int)surface->width;
    height = (int)surface->height;
    mx = width / 2;
    my = height * 3 / 4;
    initial_windows();
    desk_draw_init(surface);
    return desk_present(&(struct desk_damage){.all = true}, draw);
}
#endif

#ifdef STYLEOS_TEST_DESKTOP_INPUT_853
/* Fixed diagnostic motion away from hover/drag targets. No UI actions. */
size_t desk_cursor_853(const struct desk_event *event)
{
    if (!event || !event->mouse || event->buttons || event->modifiers ||
        width != 1280 || height != 800 || mx != 640 || my != 600 ||
        event->dx != 20 || event->dy != 0) return 0;
    struct desk_damage damage = {0};
    desk_damage_add(&damage, (struct desk_box){mx, my, CURSOR_W, CURSOR_H});
    mx = clamp(mx + event->dx, 0, width - 1);
    desk_damage_add(&damage, (struct desk_box){mx, my, CURSOR_W, CURSOR_H});
    return desk_present(&damage, draw);
}
#endif

/* One bounded desktop iteration. Native process dispatch belongs to
 * the kernel supervisor; no scheduler pump inside the view callback. */
struct shell_cycle { unsigned tick; bool cursor_proven; };
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865) && !defined(STYLEOS_NATIVE_PINNED_CATALOG)
static void open_system_explorer(bool another){
    const uint32_t id=another?s865_launch_system_explorer_new():s865_launch_system_explorer();
    struct nwc_task task;
    if(!id||!ndb_task_get(nwc_global(),id,&task)||
       (task.minimized&&nwc_task_set_minimized((struct nwc_service *)nwc_global(),&task,false)!=NWC_OK)){
        arch_puts("STYLEOS SYSTEM EXPLORER LAUNCH REFUSED\n");return;
    }
    native_drag_cancel();native_input.capture=0;
    native_input.focus=native_input.raised=id;
    arch_puts("STYLEOS SYSTEM EXPLORER FOCUSED\n");
}
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* This executes synchronously at the supervisor boundary; neither a parked
 * application nor the old compositor receives login keystrokes. */
/* The old profile is scrubbed after mount retirement and BEFORE the chooser.
 * Do not start new desktop windows until the next admission succeeds. */
/* Update preview/commit retires and restores the same authenticated mount.
 * Saved editor rows must be revalidated before the new mount is used. */
bool desk132_storage_rebound(void){
    if(desk_sessions_has_unsaved(desk_sessions_global()))return false;
    if(paged_editor_open&&!s132_rebind_text(&paged_editor_row,&paged_editor_mount))return false;
    if(paged_note_open&&!s132_rebind_text(&paged_note_row,&paged_note_mount))return false;
    return true;
}
/* Both open documents must retain their exact identities. Validate both
 * before changing either mount reference; dirty buffers remain untouched. */
bool desk133_text_save_rebind(uint64_t expected_mount,bool update)
{
    uint64_t editor_mount=0, note_mount=0;
    if (!expected_mount ||
        (paged_editor_open &&
         (paged_editor_mount!=expected_mount ||
          !s132_rebind_text(&paged_editor_row,&editor_mount))) ||
        (paged_note_open &&
         (paged_note_mount!=expected_mount ||
          !s132_rebind_text(&paged_note_row,&note_mount)))) {
        return false;
    }
    if (!update) {
        return (!paged_editor_open || editor_mount==expected_mount) &&
               (!paged_note_open || note_mount==expected_mount);
    }
    if (paged_editor_open) paged_editor_mount=editor_mount;
    if (paged_note_open) paged_note_mount=note_mount;
    return true;
}
void desk132_end_profile(void){
        start132_reset();menu=false;session_notice132=0;
        if(!desk_sessions_end_profile(desk_sessions_global()))arch_halt();
        for(unsigned i=0;i<WINDOWS;i++)win[i]=(struct window){0};
        order[0]=ABOUT;order[1]=TASKS;order[2]=NOTE_WINDOW;order[3]=NOTES;order[4]=FILES;
        order[5]=MANAGEMENT;management_reset();
        paged_editor_open=paged_note_open=false;paged_editor_mount=paged_note_mount=0;
        paged_editor_row=(struct po64_row){0};paged_note_row=(struct po64_row){0};
        for(size_t i=0;i<sizeof incoming;i++)incoming[i]=0;
        for(size_t i=0;i<sizeof paged_editor_name;i++)paged_editor_name[i]=0;
        for(size_t i=0;i<sizeof paged_note_name;i++)paged_note_name[i]=0;
        current_folder=0;process_offset=process_snapshot_offset=process_snapshot_limit=process_tab=0;process_snapshot_bytes=0;process_valid=false;process_reply=(struct pa_reply){0};
        for(size_t i=0;i<PA_MAX_ROWS;i++)process_rows[i]=process_next[i]=(struct pa_row){0};
}
static void session_transition132(void){
#if defined(STYLEOS_OWNED_SHELL_865)
    space133_close();space133_mouse_capture=false;ce133_close();capsule133_forget();capsule133_capture=false;
#endif
    if(close133_waiting)close133_cancel_ui();
    management_reset();
#ifndef STYLEOS_REVERSE_ACCEPTANCE
    reverse_global_requested = false;
    reverse_global_notice = 0;
#endif
    if (win[MANAGEMENT].open) win[MANAGEMENT].open=false;
    unsigned action=session_action132;session_action132=0;
    bool reboot=action==LC133_RESTART,logout=action==LC133_LOGOUT,switching=action==LC133_SWITCH,poweroff=action==LC133_POWEROFF;
    if(update_visible){session_notice132="Закройте окно обновлений";menu=true;shell_refreshed=true;return;}
    if((logout||reboot||poweroff)&&desk_sessions_has_unsaved(desk_sessions_global())){
        native_input.focus=native_input.raised=0;menu=false;
        open_window(desk_sessions_notes_unsaved(desk_sessions_global())?NOTE_WINDOW:NOTES);
        notice=poweroff?"Сохраните текст перед выключением":reboot?"Сохраните текст перед перезагрузкой":"Сохраните текст перед выходом";shell_refreshed=true;
        (void)desk_present(&(struct desk_damage){.all=true},draw);return;
    }
    if(reboot||poweroff){
        if(s133_prepare_power_close(action)){
            close133_waiting=s133_session_close_requested();menu=!close133_waiting;shell_refreshed=true;
            if(!menu)start132_reset();
            else session_notice132="Закрытие приложений отменено или недоступно";
            (void)desk_present(&(struct desk_damage){.all=true},draw);return;
        }
        if(poweroff)(void)s132_request_poweroff();else (void)s132_request_restart();
        session_notice132=poweroff?"Выключение отменено или недоступно":"Перезагрузка отменена или недоступна";menu=true;shell_refreshed=true;
        (void)desk_present(&(struct desk_damage){.all=true},draw);return;
    }
    /* The legacy desktop currently has one shared set of drafts and view
     * records. Do not lose or disclose an open app by parking it yet. */
    bool clean=!desk_sessions_has_unsaved(desk_sessions_global())&&!paged_editor_open&&!paged_note_open&&
       !win[NOTES].open&&!win[NOTE_WINDOW].open&&!win[TASKS].open&&!win[ABOUT].open;
    if(switching&&!clean){
        session_notice132="Закройте приложения для смены";menu=true;shell_refreshed=true;return;
    }
    bool changed=false;
    if(!s132_session_transition(logout,switching,clean,&changed)){
        session_notice132=logout||switching?"Сохраните файлы и закройте приложения":"Дождитесь завершения файловых операций";
        close133_waiting=s133_session_close_requested();
        menu=!close133_waiting;shell_refreshed=true;
        if(!menu)start132_reset();
        (void)desk_present(&(struct desk_damage){.all=true},draw);return;
    }
    menu=false;start132_reset();session_notice132=0;drag=-1;drag_moved=false;mouse_down=false;
    current_file_click.id=-1;last_file_click.at=0;second_file_click=false;
    transfer.id=-1;transfer.lifted=false;native_input=(struct ndb_input){0};
    native_drag_cancel();native_panel_press=native_secondary_down=false;
    native_view=(struct ndb_tracker){0};native_panel=(struct ndb_task_panel){0};native_hover_drawn=(struct desk_box){0};
    process_cancel();process_selected=0;process_notice=0;process_valid=false;process_dirty=true;
    if(logout||switching||changed){
        initial_windows();win[FILES].open=false;
    }else{
        if(paged_editor_open)(void)s132_rebind_text(&paged_editor_row,&paged_editor_mount);
        if(paged_note_open)(void)s132_rebind_text(&paged_note_row,&paged_note_mount);
    }
    if(!s132_profile_keyboard(&russian))russian=false;
    (void)update_clock();mx=width/2;my=height*3/4;
    shell_refreshed=true;
    (void)desk_present(&(struct desk_damage){.all=true},draw);
    arch_puts("STYLEOS USER DESKTOP132 READY\n");
}
#endif
static void desktop_shell_step(void *opaque)
{
    struct shell_cycle *cycle=opaque;
#ifdef STYLEOS_OWNED_SHELL_865
    if(s865_shell_take_refresh())restart_shell();
    if(s865_shell_take_redraw())shell_refreshed=true;
    unsigned shell_action=s865_shell_take_command();
    if(shell_action==2){menu=!menu;shell_refreshed=true;
#ifdef STYLEOS_CLEAN_INSTALLED_130
        start132_reset();session_notice132=0;
        if(menu)arch_puts("STYLEOS USER VIEW132 START\n");
#endif
    }
    else if(shell_action==3){open_window(TASKS);shell_refreshed=true;}
    else if(shell_action>=4&&shell_action<=8){apply_window_action(shell_action);shell_refreshed=true;}
    else if(shell_action>=9&&shell_action<=20){
        menu=false;
        if(shell_action==9){
#if defined(STYLEOS_CLEAN_INSTALLED_130) && !defined(STYLEOS_NATIVE_PINNED_CATALOG)
            /* Start and desktop shortcuts launch a new independent window.
             * F7 (action 20) and task buttons retain activation semantics. */
            open_system_explorer(true);
#else
            show_folder(DESK_ROOT);
#endif
        }
        else if(shell_action==10)open_window(ABOUT);
        else if(shell_action==11)open_window(TASKS);
        else if(shell_action==12)shell_reboot_request();
        else if(shell_action==13)open_window(NOTES);
        else if(shell_action==14)toggle_language();
#ifndef STYLEOS_CLEAN_INSTALLED_130
        else if(shell_action==16)show_folder(DESK_PROJECTS);
#endif
        else if(shell_action==17){
            if(!ndb_cycle_focus(nwc_global(),&native_input,width,work_area().h)){
                int current=active();
                for(int n=WINDOWS-1;n>=0;--n){
                    int id=order[n];
                    if(id!=current&&visible(id)){front(id);break;}
                }
            }
        }
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
        else if(shell_action==18){
            enum nwc_status result=ndb_request_close((struct nwc_service *)nwc_global(),&native_input,
                width,work_area().h,shell_native_target);
            shell_native_target=0;
            arch_puts(result==NWC_OK?"STYLEOS NATIVE CLOSE REQUESTED\n":"STYLEOS NATIVE CLOSE REFUSED\n");
        }else if(shell_action==19){
            (void)ndb_cycle_focus(nwc_global(),&native_input,width,work_area().h);
        }else if(shell_action==20){
#ifdef STYLEOS_CLEAN_INSTALLED_130
            open_system_explorer(false);
#else
            if(!s865_launch_native_sample())arch_puts("STYLEOS TEA69 LAUNCH REFUSED\n");
#endif
        }
#endif
        shell_refreshed=true;
    }
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
    s133_space_members_tick();ce133_sync();drop_picker_sync();tea133_sync();capsule133_sync();
    if(space133_visible&&(ce133_ui.token||drop_picker_id||tea133_modal||tea133_waiting||update_visible||close133_waiting||session_action132))space133_close();
    if(space133_quick&&(menu||!space133_available()||!s133_space_quick_live()))space133_quick_reset();
    space133_tick();
#endif
    struct desk_event e;
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    s863_shell_guard();
    struct desk_event observed863={0};size_t writes863=0;unsigned batch863=0;
#endif
    struct visual old, next;
    bool captured = false, editor = false, clock = false;
    for (unsigned i = 0; i < 32
#ifdef STYLEOS_OWNED_SHELL_865
         && !shell_action && !s865_shell_command_waiting()
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
         && !session_action132
#endif
         && desk_input_next(&e); ++i) {
        if (!captured) { take_visual(&old); captured = true; }
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
        observed863=e;batch863++;
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && !defined(STYLEOS_REVERSE_ACCEPTANCE)
        if (reverse_global_notice) {
            reverse_global_notice = 0;
            shell_refreshed = true;
        }
#endif
        if (e.mouse) editor |= mouse(&e) &&
                      (active() == NOTES || active() == NOTE_WINDOW);
        else editor |= keyboard(e.key, e.modifiers) &&
                       (active() == NOTES || active() == NOTE_WINDOW);
#ifdef STYLEOS_CLEAN_INSTALLED_130
        if(session_action132)break;
#ifndef STYLEOS_REVERSE_ACCEPTANCE
        if(reverse_global_requested)break;
#endif
#endif
    }
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(session_action132){session_transition132();return;}
    management_tick();
#ifndef STYLEOS_REVERSE_ACCEPTANCE
    if (reverse_global_requested) {
        reverse_global_requested = false;
        reverse_global_finish(reverse_global_allowed() ?
            s133_reverse_global_undo() : PO64_BUSY);
    }
#endif
#ifdef STYLEOS_REVERSE_ACCEPTANCE
    if(reverse_acceptance_requested){
        reverse_acceptance_requested=false;
        if(!menu&&!native_input.focus&&active()<0&&!close133_waiting)
            reverse_acceptance_undo();
        shell_refreshed=true;
    }
#endif
    if(close133_waiting){unsigned action=0,state=s133_session_close_poll(&action);
        if(state==LC133_READY&&lc133_action_valid(action)){close133_waiting=false;session_action132=action;session_transition132();return;}
        if(state!=LC133_WAIT){close133_waiting=false;session_notice132="Автоматическое завершение отменено";menu=true;shell_refreshed=true;}
    }
#if defined(STYLEOS_OWNED_SHELL_865) && !defined(STYLEOS_NATIVE_PINNED_CATALOG)
    if(new_explorer_requested){new_explorer_requested=false;open_system_explorer(true);shell_refreshed=true;}
#endif
#endif
    if (++cycle->tick == 20000) { cycle->tick = 0; clock = update_clock(); }
#if defined(STYLEOS_DESKTOP_V0) || (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    if(captured||clock)desktop_kernel_boundary864();
#endif
    bool imported = false;
#ifdef STYLEOS_DESKTOP_UPDATE
    if (desk_import_active()) imported = desk_import_poll(&filesystem);
#endif
    struct desk_damage damage = {0};
#ifdef STYLEOS_OWNED_SHELL_865
    unsigned native_changes=ndb_track_top(nwc_global(),&native_view,width,work_area().h,native_input.raised,&damage);
    /* The historical pinned catalog proves isolated tile/frame damage with
     * no taskbar controls; the ordinary native .tea path exposes the panel.
     * Keep the original strict diagnostic pixel contract intact. */
#ifndef STYLEOS_NATIVE_PINNED_CATALOG
    if(ndb_task_panel_update(nwc_global(),&native_panel,width,height,legacy_task_count(),
                             native_input.focus,&damage))++native_changes;
    if(native_drag_armed&&(!ndb_task_current(nwc_global(),&native_drag_source)||
       native_input.capture!=native_drag_source.window_id))native_drag_cancel();
    if(native_drag_hover.window_id){
        const struct nwc_task *hit=ndb_task_hit(&native_panel,width,height,legacy_task_count(),mx,my);
        /* A changed layout/identity while the pointer stands still cannot
         * retarget an already observed hover. Cancel until a new press. */
        if(!ndb_task_equal(hit,&native_drag_hover)||
           !ndb_task_current(nwc_global(),&native_drag_hover))native_drag_cancel();
    }
    struct desk_box hover=ndb_task_hover_box(&native_panel,width,height,&native_drag_hover);
    if(!desk_box_equal(hover,native_hover_drawn)){
        if(native_hover_drawn.w)desk_damage_add(&damage,native_hover_drawn);
        if(hover.w)desk_damage_add(&damage,hover);
        native_hover_drawn=hover;++native_changes;
    }
#endif
#else
    unsigned native_changes = ndb_track(nwc_global(), &native_view,
                                        width, work_area().h, &damage);
#endif
    bool process_changed=false;
#ifdef STYLEOS_OWNED_SHELL_865
    const bool process_shown=visible(TASKS);
    bool periodic=false;
    if(++process_poll==128u){process_poll=0;periodic=true;}
    if(!process_shown||active()!=TASKS||menu)process_cancel();
    if(process_shown&&(process_refresh||process_dirty||!process_was_visible||process_snapshot_limit!=process_page_size()||
        (periodic&&(!process_valid||pr_global()->change_serial!=process_reply.process_serial)))){
        process_changed=process_sample(process_refresh)||process_refresh||process_dirty||!process_was_visible;
        if(process_changed)desk_damage_add(&damage,win[TASKS].box);
    }
    process_refresh=false;process_dirty=false;process_was_visible=process_shown;
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
    bool update_changed=update_dirty;
    if(update_changed){desk_damage_add(&damage,update_box());update_dirty=false;}
#else
    const bool update_changed=false;
#endif
    if (captured || clock || imported || shell_refreshed || native_changes || process_changed || update_changed) {
        if (shell_refreshed) { damage.all = true; shell_refreshed = false; }
        bool cursor_only = false;
        if (captured) {
            take_visual(&next);
            invalidate(&damage, &old, &next, editor, clock);
            if (old.x != next.x || old.y != next.y) {
                cursor_only = !damage.all && !damage.count;
                desk_damage_add(&damage, (struct desk_box){old.x, old.y, CURSOR_W, CURSOR_H});
                desk_damage_add(&damage, (struct desk_box){next.x, next.y, CURSOR_W, CURSOR_H});
            }
        } else if(!process_changed||clock) desk_damage_add(&damage, (struct desk_box){width - 96, panel_box().y + 14, 96, 24});
        if (imported && visible(FILES)) {
            desk_damage_add(&damage, win[FILES].box);
            cursor_only = false;
        }
        size_t writes = desk_present(&damage, draw);
#ifdef STYLEOS_CLEAN_INSTALLED_130
        management_presented(writes, damage.all);
#endif
#if defined(STYLEOS_CLEAN_INSTALLED_130) && defined(STYLEOS_OWNED_SHELL_865)
        capsule133_presented(writes,damage.all);tea133_presented(writes,damage.all);ce133_presented(writes,damage.all);
        if(space133_visible&&damage.all&&writes==(size_t)width*(size_t)height&&!space133_presented){
            space133_presented=true;
            /* Evidence is emitted only after the actual complete modal frame.
             * No names, paths, input text or saved application data. */
            size_t rows=(space133_result||space133_waiting)?0:space133_catalog?space133_saved_count:
                space133_first>=space133_total?0:space133_total-space133_first>5?5:space133_total-space133_first;
            arch_puts("STYLEOS SPACE133 PAGE");process_field(" catalog=",space133_catalog);
            process_field(" result=",space133_result);process_field(" status=",space133_status);
            process_field(" first=",space133_first);process_field(" count=",rows);
            process_field(" selected=",space133_selected);process_field(" name-bytes=",space133_catalog?0:space133_name_bytes);arch_putc('\n');
            for(size_t i=0;i<rows;i++){
                arch_puts("STYLEOS SPACE133 ROW");process_field(" index=",i);
                if(space133_catalog){process_field(" active=",space133_saved_rows[i].active);process_field(" closing=",space133_saved_rows[i].closing);process_field(" background=",space133_saved_rows[i].background);}
                else{process_field(" window=",space133_rows[i].window);process_field(" supported=",space133_rows[i].supported);process_field(" selected=",space133_rows[i].selected);}
                arch_putc('\n');
            }
            arch_puts("STYLEOS SPACE133 PAGE END\n");
        }
        if(space133_context&&damage.all&&writes==(size_t)width*(size_t)height)space133_context_presented=true;
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
        if(update_changed&&update_visible&&writes){
            update_drawn=true;
            arch_puts("STYLEOS AB WIZARD FRAME");process_field(" screen-dec=",update_state.screen);arch_putc('\n');
        }
#endif
#ifdef STYLEOS_OWNED_SHELL_865
        if(process_pending&&active()==TASKS&&!menu&&writes)process_confirm_drawn=true;
        if(shell_action&&writes)arch_puts("STYLEOS SHELL ACTION RENDERED\n");
#endif
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
        writes863=writes;
#endif
        if (!cycle->cursor_proven && cursor_only && writes && writes <= 2u * CURSOR_W * CURSOR_H) {
            arch_puts("STYLEOS DESKTOP CURSOR DAMAGE PASS\n");
            cycle->cursor_proven = true;
        }
    }
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    if(captured)s863_shell_observe(&observed863,(unsigned)mx,(unsigned)my,(unsigned)active(),russian,desk_sessions_global()->shell_restarts,note_length863(),note_hash863(),note_dirty863(),note_session863(),writes863,input_flags,batch863);
#endif
}
 
_Noreturn void desktop_v0_run(const struct desktop_surface *surface)
{
#if defined(STYLEOS_DESKTOP_V0) || (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    desktop_kernel_boundary864();
    arch_puts("STYLEOS DESKTOP RUNTIME BOUNDARY PASS\n");
#endif
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    s863_shell_guard();
#endif
    width = (int)surface->width;
    height = (int)surface->height;
    if (width < 800 || height < 600) {
        arch_puts("STYLEOS DESKTOP ERROR mode smaller than 800x600\n");
        arch_halt();
    }
    mx = width / 2;
    my = height * 3 / 4;
    native_view=(struct ndb_tracker){0};
#ifdef STYLEOS_OWNED_SHELL_865
    native_input=(struct ndb_input){0};
    native_drag_cancel();
    native_panel_press=false;
    native_hover_drawn=(struct desk_box){0};
#endif
    desk_sessions_init(desk_sessions_global());
    desk_draw_init(surface);
#ifndef STYLEOS_INSTALLED_STYLEFS
    data_sectors = desk_ata_probe();
    desk_fs_mount(&filesystem, data_sectors);
    if (data_sectors == 4096) desk_store_mount(&store);
#endif
#ifdef STYLEOS_DESKTOP_UPDATE
    arch_puts(!data_sectors ? "STYLEOS DESKTOP DATA ABSENT\n" :
              filesystem.disk.mounted ? "STYLEOS DESKTOP DATA STYLEFS\n" :
              store.writable ? "STYLEOS DESKTOP DATA LEGACY\n" : "STYLEOS DESKTOP DATA UNRECOGNIZED\n");
#endif
    arch_puts(data_available() ? "STYLEOS DESKTOP DATA MOUNT\n" : "STYLEOS DESKTOP DATA UNAVAILABLE\n");
    input_flags = desk_input_init();
    desk_pointer_clock_init();
    arch_puts(input_flags & 1 ? "STYLEOS DESKTOP KEYBOARD PASS\n" : "STYLEOS DESKTOP KEYBOARD UNAVAILABLE\n");
    arch_puts(input_flags & 2 ? "STYLEOS DESKTOP MOUSE PASS\n" : "STYLEOS DESKTOP MOUSE UNAVAILABLE\n");
#ifdef STYLEOS_CLEAN_INSTALLED_130
    if(!s132_profile_keyboard(&russian))arch_puts("STYLEOS PERSONAL KEYBOARD UNAVAILABLE\n");
#endif
    initial_windows();
#ifdef STYLEOS_CLEAN_INSTALLED_130
    /* A real user desktop starts without a legacy file-manager process. */
    win[FILES].open=false;
#else
    print_pid("STYLEOS PROCESS START pid=",
              desk_sessions_start(desk_sessions_global(), DESK_SESSION_EXPLORER));
#endif
    (void)update_clock();
#ifdef STYLEOS_DESKTOP_UPDATE
    size_t painted = desk_present(&(struct desk_damage){.all = true}, draw);
    if ((input_flags & 3) == 3 && painted) desk_update_mark_ready();
#else
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    size_t initial_writes863=desk_present(&(struct desk_damage){.all = true}, draw);
#else
    (void)desk_present(&(struct desk_damage){.all = true}, draw);
#endif
#endif
    arch_puts("STYLEOS DESKTOP READY\n");
#if (defined(STYLEOS_TEST_DESKTOP_INTERACTIVE_863) || defined(STYLEOS_OWNED_SHELL_865))
    s863_shell_observe(0,(unsigned)mx,(unsigned)my,(unsigned)active(),russian,desk_sessions_global()->shell_restarts,note_length863(),note_hash863(),note_dirty863(),note_session863(),initial_writes863,input_flags,0);
#endif
    struct shell_cycle cycle={0};
#ifdef STYLEOS_OWNED_SHELL_865
    s865_native_supervise(desktop_shell_step,&cycle);
#else
    for (;;) {
        desktop_shell_step(&cycle);
#ifdef STYLEOS_TEST_DESKTOP_PUMP_863
        s863_shell_pump();
#endif
        for (unsigned i = 0; i < 64; ++i) __asm__ volatile("pause");
    }
#endif
}
