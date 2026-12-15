#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/desktop_v0.h>
#include <styleos/desktop_reverse_shortcut.h>
#include "../sdk/native/include/styleos/theme_v1.h"
enum { WINDOW=STY_THEME_WINDOW,LIGHT=STY_THEME_TEXT,MUTED=STY_THEME_MUTED,GOLD=STY_THEME_ACCENT,STROKE=0x586272,PANEL=STY_THEME_PANEL,NOTE_WINDOW=4, MANAGEMENT=5 };
static int width,height,mx,my;
static bool menu,shell_refreshed,russian,power=true,allow=true;
static unsigned session_action132,command,opened;
static const char *session_notice132;
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
static bool contains(struct desk_box b,int x,int y){return x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h;}
static struct desk_box panel_box(void){return(struct desk_box){0,height-54,width,54};}
static struct desk_box menu_box(void){return(struct desk_box){9,panel_box().y-380,284,372};}
static const char *s132_profile_name(void){return "Пользователь";}
static bool s132_power_available(void){return power;}
static bool s865_shell_submit_command(unsigned c){if(!allow)return false;command=c;return true;}
static void open_window(int id){opened=(unsigned)id;}
static void shell_reboot_request(void){session_action132=3;}
static bool capture_serial;
static char serial_evidence[1024];
static size_t serial_length;
static void arch_puts(const char *s)
{
    if (!capture_serial) return;
    const size_t length = strlen(s);
    assert(length < sizeof serial_evidence - serial_length);
    memcpy(serial_evidence + serial_length, s, length + 1);
    serial_length += length;
}
#include <styleos/start_apps_132.h>
static size_t installed_count;static unsigned launched,removed;
static bool catalog_ok=true,local_catalog;
bool s132_start_apps_page(size_t offset,struct start132_app *out,size_t cap,size_t *count,bool *more){
 if(!catalog_ok)return false;
 *count=offset<installed_count?installed_count-offset:0;*more=*count>cap;if(*more)*count=cap;
 for(size_t i=0;i<*count;i++){out[i]=(struct start132_app){.slot=(unsigned)(offset+i),.session=1,.parent=3,.id=offset+i+10,.revision=2};if(local_catalog){out[i].local=true;out[i].account=5;out[i].profile=7;out[i].epoch=9;out[i].bytes=8192;out[i].digest[31]=(uint8_t)(offset+i+1);}snprintf(out[i].title,sizeof out[i].title,"App %zu",offset+i);}return true;
}
bool s132_start_app_launch(const struct start132_app *entry){if(!allow)return false;assert(entry->session==1&&entry->parent==3&&entry->id==entry->slot+10&&entry->revision==2);if(local_catalog)assert(entry->local&&entry->account==5&&entry->profile==7&&entry->epoch==9&&entry->bytes==8192&&entry->digest[31]==entry->slot+1);launched=entry->slot+1;return true;}
bool s132_start_app_remove(const struct start132_app *entry){
 assert(entry->local&&entry->account==5&&entry->profile==7&&entry->epoch==9&&entry->session==1&&entry->digest[31]==entry->slot+1);
 if(!allow)return false;
 removed=entry->slot+1;--installed_count;return true;
}
#if defined(STYLEOS_OWNED_SHELL_865)
static unsigned capsule_calls,builtin_capsule_calls,legacy_capsule_calls,space_calls;
static bool space133_open(void){space_calls++;return allow;}
static bool space133_open_saved(void){space_calls+=10;return allow;}
static enum s133_capsule_builtin last_builtin;
static enum s133_capsule_begin_result ce133_open(const struct s133_capsule_target *target){
 if(target->kind==S133_CAPSULE_BUILTIN){assert(!target->catalog.local&&!target->catalog.id);builtin_capsule_calls++;last_builtin=target->builtin;return S133_CAPSULE_UNSUPPORTED;}
 assert(target->kind==S133_CAPSULE_CATALOG&&!target->builtin);
 const struct start132_app *app=&target->catalog;
 if(!app->local){legacy_capsule_calls++;return S133_CAPSULE_REJECTED;}
 assert(app->account==5&&app->profile==7&&app->epoch==9);capsule_calls++;return allow?S133_CAPSULE_OPENED:S133_CAPSULE_REJECTED;
}
#endif
#include "../kernel/desktop_start_132.inc"
/* Exercise the exact first Control Panel controller with a mock storage
 * service; real persistence and admission remain separate installed tests. */
#include <styleos/style_reverse_volume_175.h>
static struct {struct desk_box box;} win[6];
static bool management_focus,close133_waiting;
static unsigned management_reads,management_clears,management_steps;
static uint64_t mock_sequence,mock_clear,mock_left,mock_history;
static enum reverse_retention_mode mock_mode;
static unsigned policy_changes, restore_calls, recovery_calls;
static bool mock_conflict;
static enum po64_status mock_restore_status;
static bool management_foreground(void){return management_focus&&!menu;}
enum po64_status s133_reverse_management_review(struct reverse_management_review *r,
                                                struct reverse_storage_usage *u)
{
    ++management_reads;
    *r=(struct reverse_management_review){.sequence=mock_sequence,
        .last_id=mock_clear?mock_clear:mock_history,.clear_id=mock_clear};
    *u=(struct reverse_storage_usage){.history_entries=mock_history,
        .retained_bytes=mock_left*4096,.cleanup_records=mock_clear?mock_left:0};
    return PO64_OK;
}
enum po64_status s133_reverse_management_policy(const struct reverse_management_review *r,
    enum reverse_retention_mode *out)
{
    if (r->sequence != mock_sequence) return PO64_STALE;
    *out = mock_mode;
    return PO64_OK;
}
enum po64_status s133_reverse_management_set_policy(const struct reverse_management_review *r,
    enum reverse_retention_mode expected, enum reverse_retention_mode desired, bool confirmed)
{
    assert(confirmed);
    if (r->sequence != mock_sequence || expected != mock_mode) return PO64_STALE;
    mock_mode = desired; ++policy_changes; ++mock_sequence;
    return PO64_OK;
}
enum po64_status s133_reverse_management_entry(const struct reverse_management_review *r,
                                               uint64_t offset,struct reverse_history_display *e)
{
    if(r->sequence!=mock_sequence)return PO64_STALE;
    if(offset>=mock_history)return PO64_END;
    *e=(struct reverse_history_display){.id=mock_history-offset,
        .kind=REVERSE_DISPLAY_DELETE,.phase=REV169_COMMITTED,.undo_candidate=offset==0,.before_length=1,
        .retained_state=REVERSE_RETAINED_AVAILABLE,
        .before_name={'a'}};
    if (mock_conflict && offset == 1) {
        e->retained_state = REVERSE_RETAINED_NAME_CONFLICT;
        e->recovery_length = 5;
        memcpy(e->recovery_name, "b.txt", 5);
    }
    return PO64_OK;
}
enum po64_status s133_reverse_management_restore(
    const struct reverse_management_review *r, uint64_t expected)
{
    assert(r->sequence == mock_sequence && expected == mock_history);
    ++restore_calls;
    return mock_restore_status;
}
enum po64_status s133_reverse_management_recover_as(
    const struct reverse_management_review *r, uint64_t expected,
    const uint8_t *name, uint16_t length)
{
    assert(r->sequence == mock_sequence && expected == mock_history - 1);
    assert(length == 5 && !memcmp(name, "b.txt", 5));
    ++recovery_calls;
    return PO64_STALE;
}
enum po64_status s133_reverse_management_clear(const struct reverse_management_review *r,
                                               bool confirmed,uint64_t *id)
{
    assert(confirmed);
    if(r->sequence!=mock_sequence)return PO64_STALE;
    ++management_clears;
    mock_clear=mock_history+1;mock_history=0;++mock_sequence;*id=mock_clear;
    return PO64_OK;
}
enum po64_status s133_reverse_management_clear_step(const struct reverse_management_review *r,
                                                    uint64_t *bytes)
{
    if(r->sequence!=mock_sequence||r->clear_id!=mock_clear)return PO64_STALE;
    if(!mock_left)return PO64_END;
    ++management_steps;--mock_left;++mock_sequence;*bytes=4096;
    return PO64_OK;
}
#include "../kernel/desktop_management.inc"
static void management_scene(void){desk_wallpaper();management_draw(win[MANAGEMENT].box);}
static void test_reverse_chord_repeat(void)
{
    struct desk_reverse_key_state state = {0};
    const unsigned chord = DESK_CTRL | DESK_ALT;
    assert(desk_reverse_shortcut(0x2c, chord));
    assert(!desk_reverse_shortcut(0x2c, DESK_CTRL));
    assert(!desk_reverse_shortcut(0x2c, chord | DESK_SHIFT));
    assert(desk_reverse_key_emit(&state, 0x2c, chord, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, chord, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, 0, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, 0, false));
    assert(desk_reverse_key_emit(&state, 0x2c, chord, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, chord, false));
    assert(desk_reverse_key_emit(&state, 0x2c, DESK_CTRL, true));
    assert(desk_reverse_key_emit(&state, 0x2c, DESK_CTRL, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, chord, true));
    assert(!desk_reverse_key_emit(&state, 0x2c, chord, false));
    assert(desk_reverse_key_emit(&state, 0x30, chord, true));
    assert(!desk_reverse_key_emit(&state, 0x30, chord, false));
}
static void test_management_controller(void)
{
    test_reverse_chord_repeat();
    menu=false;management_focus=true;close133_waiting=false;
    win[MANAGEMENT].box=(struct desk_box){40,20,620,430};
    mock_sequence=1;mock_clear=0;mock_left=2;mock_history=2;
    mock_mode=REVERSE_RETENTION_UNLIMITED;policy_changes=0;
    management_reads=management_clears=management_steps=0;
    management_opened();management_tick();
    assert(management.valid&&management.has_entry&&management_reads==1);
    restore_calls = 0;
    mock_restore_status = PO64_STALE;
    struct desk_box restore = management_restore_button(win[MANAGEMENT].box);
    management_click(restore.x+1,restore.y+1);
    management_tick();
    assert(!restore_calls);
    size_t restore_writes = desk_present(&(struct desk_damage){.all=true},management_scene);
    management_presented(restore_writes,true);
    management_click(restore.x+1,restore.y+1);
    management_tick();
    assert(restore_calls==1 && management.restore_reported &&
           management.restore_status==PO64_STALE && mock_left==2);
    management_opened();management_tick();
    restore_writes = desk_present(&(struct desk_damage){.all=true}, management_scene);
    management_presented(restore_writes, true);
    assert(management.restore_presented);
    management_read_entry();
    assert(!management.restore_presented);
    management_click(restore.x + 1, restore.y + 1);
    management_tick();
    assert(restore_calls == 1);

    /* A previous entry cannot inherit the last completed frame's consent. */
    const struct desk_box older = management_button(win[MANAGEMENT].box, 2);
    management_click(older.x + 1, older.y + 1);
    management_tick();
    assert(management.offset == 1 && management.has_entry);
    restore_writes = desk_present(&(struct desk_damage){.all=true}, management_scene);
    management_presented(restore_writes, true);
    assert(!management.restore_presented && !management_can_restore());
    management_click(restore.x + 1, restore.y + 1);
    management_tick();
    assert(restore_calls == 1 && mock_left == 2);

    /* A conflicting older deletion requires a separately presented name. */
    mock_conflict = true;
    recovery_calls = 0;
    management_read_entry();
    restore_writes = desk_present(&(struct desk_damage){.all=true}, management_scene);
    management_presented(restore_writes, true);
    assert(management_can_recover() && management.restore_presented);
    management_click(restore.x + 1, restore.y + 1);
    management_click(restore.x + 1, restore.y + 1);
    management_tick();
    assert(management.recovery_confirm && !recovery_calls);
    management_presented(restore_writes - 1, true);
    management_click(restore.x + 1, restore.y + 1);
    management_tick();
    assert(!recovery_calls);
    management_focus = false;
    management_tick();
    assert(!management.recovery_confirm && !recovery_calls);
    management_focus = true;
    management_opened(); management_tick();
    management_click(older.x + 1, older.y + 1); management_tick();
    restore_writes = desk_present(&(struct desk_damage){.all=true}, management_scene);
    management_presented(restore_writes, true);
    management_click(restore.x + 1, restore.y + 1);
    restore_writes = desk_present(&(struct desk_damage){.all=true}, management_scene);
    management_presented(restore_writes, true);
    assert(management.recovery_presented);
    management_click(restore.x + 1, restore.y + 1); management_tick();
    assert(recovery_calls == 1 && management.restore_status == PO64_STALE);
    mock_conflict = false;

    /* Eligibility is fail-closed for every noncommitted phase and kind. */
    struct reverse_history_display candidate = {
        .id = 1, .kind = REVERSE_DISPLAY_MOVE, .phase = REV169_COMMITTED,
        .undo_candidate = true,
    };
    assert(reverse_history_can_undo(&candidate));
    candidate.kind = REVERSE_DISPLAY_DELETE;
    candidate.retained_state = REVERSE_RETAINED_AVAILABLE;
    assert(reverse_history_can_undo(&candidate));
    candidate.retained_state = REVERSE_RETAINED_NAME_CONFLICT;
    assert(!reverse_history_can_undo(&candidate));
    candidate.retained_state = REVERSE_RETAINED_MISSING;
    assert(!reverse_history_can_undo(&candidate));
    candidate.kind = REVERSE_DISPLAY_BOUNDARY;
    assert(!reverse_history_can_undo(&candidate));
    candidate.kind = REVERSE_DISPLAY_MOVE;
    candidate.phase = REV169_UNDONE;
    assert(!reverse_history_can_undo(&candidate));
    candidate.phase = REV169_COMMITTED;
    candidate.undo_candidate = false;
    assert(!reverse_history_can_undo(&candidate));

    management_opened();management_tick();
    struct desk_box week=management_policy_button(win[MANAGEMENT].box,1);
    management_click(week.x+1,week.y+1);
    management_click(week.x+1,week.y+1);
    management_tick();
    assert(management.policy_confirm&&!management.presented&&!policy_changes);
    size_t policy_writes=desk_present(&(struct desk_damage){.all=true},management_scene);
    serial_length = 0;
    serial_evidence[0] = 0;
    capture_serial = true;
    management_presented(policy_writes - 1, true);
    management_presented(policy_writes, false);
    assert(!serial_length && !management.presented);
    management_presented(policy_writes,true);
    capture_serial = false;
    assert(!strcmp(serial_evidence,
        "STYLEOS MANAGEMENT221 FRAME valid=1 status=0 history=2 retained=8192"
        " remaining=0 clear=0 confirm=0 cleaning=0 entry=1 kind=2\n"
        "STYLEOS MANAGEMENT239 STORAGE valid=1 free=0\n"
        "STYLEOS MANAGEMENT231 POLICY valid=1 mode=1 confirm=1 desired=2\n"));
    char max_decimal[24];
    management_decimal(max_decimal, UINT64_MAX);
    assert(!strcmp(max_decimal, "18446744073709551615"));
    assert(management_key(1,0)&&!policy_changes);
    management_click(week.x+1,week.y+1);
    policy_writes=desk_present(&(struct desk_damage){.all=true},management_scene);
    management_presented(policy_writes,true);
    assert(management_key(0x1c,0));management_tick();
    assert(policy_changes==1&&management.valid&&management.mode==REVERSE_RETENTION_WEEK);
    struct desk_box disabled=management_policy_button(win[MANAGEMENT].box,2);
    management_click(disabled.x+1,disabled.y+1);
    management_focus=false;management_tick();
    assert(!management.policy_confirm&&policy_changes==1);
    management_focus=true;management_opened();management_tick();
    struct desk_box clear=management_button(win[MANAGEMENT].box,3);
    management_click(clear.x+1,clear.y+1);
    management_click(clear.x+1,clear.y+1);
    management_tick();
    assert(management.confirm&&!management.presented&&!management_clears);
    size_t writes=desk_present(&(struct desk_damage){.all=true},management_scene);
    management_presented(writes,true);
    assert(management.presented);
    assert(management_key(1,0)&&!management.confirm&&!management_clears);
    management_click(clear.x+1,clear.y+1);
    writes=desk_present(&(struct desk_damage){.all=true},management_scene);
    management_presented(writes,true);
    management_focus=false;management_tick();
    assert(!management.confirm&&!management_clears);
    management_focus=true;management_opened();management_tick();
    management_click(clear.x+1,clear.y+1);
    writes=desk_present(&(struct desk_damage){.all=true},management_scene);
    management_presented(writes,true);
    assert(management_key(0x1c,0));management_tick();
    assert(management_clears==1&&management.cleaning&&mock_clear==3);
    management_tick();assert(management_steps==1&&mock_left==1);
    management_focus=false;management_tick();
    assert(!management.cleaning&&mock_left==1);
    management_focus=true;management_opened();management_tick();
    assert(management.valid&&management.usage.cleanup_records==1);
    management_click(clear.x+1,clear.y+1);management_tick();management_tick();
    assert(management_steps==2&&!mock_left&&!management.cleaning);
    management_reset();
    assert(!management.valid&&!management.has_entry);
    puts("MANAGEMENT220: review, rendered confirmation, focus cancellation and explicit resume PASS");
}

static void scene(void){desk_wallpaper();struct desk_box p=panel_box();desk_fill(p.x,p.y,p.w,p.h,PANEL);desk_icon(69,p.y+8,32,DESK_LOGO,LIGHT);start132_draw();}
static void reset(void){menu=true;start132_reset();session_action132=command=opened=0;session_notice132=0;allow=power=true;}
static void hit(struct desk_box b){assert(start132_click(b.x+b.w/2,b.y+b.h/2));}
static void preview(uint32_t *p,const char *prefix,unsigned page){char path[512];snprintf(path,sizeof path,"%s-%u-preview.ppm",prefix,page);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",width,height);for(int y=0;y<height;y++)for(int x=0;x<width;x++){uint32_t c=p[(size_t)y*(width+8)+x];unsigned char b[3]={c>>16,c>>8,c};assert(fwrite(b,1,3,f)==3);}assert(!fclose(f));}
static void run(int w,int h,const char *prefix){width=w;height=h;mx=w-1;my=0;size_t stride=(size_t)w+8,n=stride*h;uint32_t *raw=malloc((n+2)*4);assert(raw);struct desktop_surface s={(uintptr_t)(raw+1),n*4,w,h,stride,DESKTOP_BGR_BYTES};desk_draw_init(&s);
 for(unsigned page=START132_NONE;page<=START132_PERSONAL;page++){
  reset();start132_open(page);struct desk_box m=menu_box(),side=start132_side(page);assert(m.y>=0&&m.y+m.h<=panel_box().y);
  for(unsigned i=0;i<8;i++){struct desk_box b=start132_row(i);assert(contains(m,b.x,b.y)&&contains(m,b.x+b.w-1,b.y+b.h-1));}
  if(side.w){assert(side.x>=m.x+m.w&&side.x+side.w<=w&&side.y>=0&&side.y+side.h<=panel_box().y);unsigned count;const char *heading;assert(start132_items(page,&count,&heading));for(unsigned i=0;i<count;i++){struct desk_box b=start132_side_row(page,i);assert(contains(side,b.x,b.y)&&contains(side,b.x+b.w-1,b.y+b.h-1));}}
  for(size_t i=0;i<n+2;i++)raw[i]=0xdeadbeef;
  assert(desk_present(&(struct desk_damage){.all=true},scene)==(size_t)w*h);assert(raw[0]==0xdeadbeef&&raw[n+1]==0xdeadbeef);
  for(int y=0;y<h;y++)for(size_t x=w;x<stride;x++)assert(raw[1+(size_t)y*stride+x]==0xdeadbeef);
  if(prefix)preview(raw+1,prefix,page);
 }
 reset();hit(start132_row(0));assert(start132_page==START132_PROFILE&&!session_action132);hit(start132_side_row(start132_page,0));assert(start132_page==START132_PERSONAL);hit(start132_side_row(start132_page,0));assert(command==0x306&&!menu);
 reset();hit(start132_row(0));hit(start132_side_row(start132_page,1));assert(session_action132==4&&!menu);
 reset();hit(start132_row(0));hit(start132_side_row(start132_page,2));assert(session_action132==2&&!menu);
 reset();hit(start132_row(0));hit(start132_side_row(start132_page,3));assert(session_action132==1&&!menu);
#if defined(STYLEOS_OWNED_SHELL_865)
 reset();space_calls=0;hit(start132_row(1));assert(start132_page==START132_SPACE&&!space_calls);
 hit(start132_side_row(start132_page,0));assert(space_calls==1&&!menu);
 reset();allow=false;hit(start132_row(1));hit(start132_side_row(start132_page,0));assert(space_calls==2&&menu&&session_notice132);
 reset();hit(start132_row(1));hit(start132_side_row(start132_page,1));assert(space_calls==12&&!menu);
#endif
 reset();hit(start132_row(2));assert(command==0x301&&!menu);
 reset();hit(start132_row(4));assert(command==0x303&&!menu);
 reset();hit(start132_row(5));assert(opened==MANAGEMENT&&!command&&!menu);
 unsigned management_count;const char *management_heading;
 const struct start132_item *management_items=start132_items(START132_MANAGE,&management_count,&management_heading);
 assert(management_count==1&&!strcmp(management_items[0].label,"Style Reverse"));
 reset();hit(start132_row(6));hit(start132_side_row(start132_page,1));assert(command==0x305&&!menu);
 reset();hit(start132_row(6));hit(start132_side_row(start132_page,2));assert(opened==NOTE_WINDOW&&!menu);
 reset();hit(start132_row(7));hit(start132_side_row(start132_page,0));assert(session_action132==3&&!menu);
 reset();hit(start132_row(7));power=false;hit(start132_side_row(start132_page,1));assert(!session_action132&&menu&&session_notice132);power=true;hit(start132_side_row(start132_page,1));assert(session_action132==5&&!menu);
 reset();allow=false;hit(start132_row(2));assert(menu&&!command);assert(start132_click(w-1,0)&&!menu&&!command);
 reset();assert(start132_key(0x150,0)&&start132_selection==0);assert(start132_key(0x14d,0)&&start132_page==START132_PROFILE&&start132_selection==0);assert(start132_key(0x14b,0)&&start132_page==START132_NONE);assert(start132_key(1,0)&&!menu);
 /* One list: four real built-ins and the first installed app, no separate
  * category. First-page launch, forward/back navigation, and every ordinal. */
 reset();local_catalog=true;installed_count=65;hit(start132_row(6));
 assert(start132_apps_count==6&&start132_apps_builtin_count==4&&start132_apps[4].action==SM_APP_LAUNCH&&start132_installed[0].slot==0);
 hit(start132_side_row(start132_page,4));assert(!menu&&launched==1);
 reset();hit(start132_row(6));hit(start132_side_row(start132_page,5));
 assert(start132_apps_offset==5&&start132_apps_builtin_count==0&&start132_installed[0].slot==1);
 struct desk_box full=start132_side(start132_page);assert(start132_apps_count==7&&full.y>=0&&full.y+full.h<=panel_box().y&&full.x+full.w<=w);
 for(unsigned i=0;i<start132_apps_count;i++){struct desk_box b=start132_side_row(start132_page,i);assert(contains(full,b.x,b.y)&&contains(full,b.x+b.w-1,b.y+b.h-1));}
 for(size_t i=0;i<n+2;i++)raw[i]=0xdeadbeef;
 assert(desk_present(&(struct desk_damage){.all=true},scene)==(size_t)w*h);assert(raw[0]==0xdeadbeef&&raw[n+1]==0xdeadbeef);
 for(int y=0;y<h;y++)for(size_t x=(size_t)w;x<stride;x++)assert(raw[1+(size_t)y*stride+x]==0xdeadbeef);
 hit(start132_side_row(start132_page,5));assert(start132_apps_offset==0&&start132_installed[0].slot==0);
 hit(start132_side_row(start132_page,5));
 for(unsigned off=5;off<65;off+=5){assert(start132_apps_offset==off&&start132_installed[0].slot==off-4&&start132_apps_count==7);for(unsigned i=0;i<5;i++)assert(start132_installed[i].slot==off-4+i);hit(start132_side_row(start132_page,start132_apps_count-1));}
 assert(start132_apps_count==5&&start132_installed[0].slot==61&&start132_installed[3].slot==64);
 hit(start132_side_row(start132_page,3));assert(!menu&&launched==65);
 reset();installed_count=1;hit(start132_row(6));assert(start132_apps_count==5&&start132_apps[4].action==SM_APP_LAUNCH);
 assert(start132_key(0x148,0)&&start132_selection==4&&start132_key(0x1c,0)&&!menu&&launched==1);
 reset();installed_count=1;removed=0;hit(start132_row(6));assert(!start132_removable(0)&&start132_removable(4));
 hit(start132_remove_button(4));assert(start132_page==START132_REMOVE&&!removed&&start132_remove_target.digest[31]==1);
 assert(start132_key(0x1c,0)&&!removed);
 hit(start132_side_row(start132_page,3));assert(start132_page==START132_APPS&&!removed&&installed_count==1);
 assert(start132_key(0x148,0)&&start132_selection==4&&start132_key(0x153,0)&&start132_page==START132_REMOVE);
 assert(start132_key(1,0)&&start132_page==START132_APPS&&!removed);
 hit(start132_remove_button(4));allow=false;hit(start132_side_row(start132_page,4));assert(!removed&&installed_count==1&&session_notice132);
 allow=true;hit(start132_remove_button(4));hit(start132_side_row(start132_page,4));assert(removed==1&&!installed_count&&start132_page==START132_APPS&&start132_apps_count==4);
 reset();installed_count=1;local_catalog=false;hit(start132_row(6));assert(!start132_removable(4));local_catalog=true;
#if defined(STYLEOS_OWNED_SHELL_865)
 reset();installed_count=1;capsule_calls=0;hit(start132_row(6));
 struct desk_box app=start132_side_row(START132_APPS,4);
 assert(start132_secondary(app.x+10,app.y+10)&&start132_context_index==4&&!capsule_calls);
 assert(start132_context_box.x+start132_context_box.w<=width&&start132_context_box.y+start132_context_box.h<=panel_box().y);
 scene();assert(start132_key(1,0)&&start132_context_index<0&&menu&&!capsule_calls);
 /* The installed roundtrip guest uses this real right-click/left-click
  * path. Check its exact coordinates at every supported test resolution. */
 assert(contains(app,325,h-92));
 assert(start132_secondary(325,h-92)&&start132_context_index==4);
 assert(contains(start132_context_row(1),345,h-113));
 assert(start132_click(345,h-113)&&capsule_calls==1&&!menu);
 reset();hit(start132_row(6));builtin_capsule_calls=0;
 const enum s133_capsule_builtin ids[]={S133_CAPSULE_EXPLORER,S133_CAPSULE_EDITOR,S133_CAPSULE_NOTES,S133_CAPSULE_TASKS};
 for(unsigned i=0;i<4;i++){app=start132_side_row(START132_APPS,i);assert(!start132_removable(i));
  assert(start132_secondary(app.x+10,app.y+10)&&start132_context_index==(int)i);hit(start132_context_row(1));
  assert(capsule_calls==1&&builtin_capsule_calls==i+1&&last_builtin==ids[i]&&menu&&session_notice132);}
 reset();local_catalog=false;legacy_capsule_calls=0;hit(start132_row(6));app=start132_side_row(START132_APPS,4);
 assert(!start132_removable(4)&&start132_secondary(app.x+10,app.y+10));hit(start132_context_row(1));assert(legacy_capsule_calls==1&&capsule_calls==1&&menu&&session_notice132);local_catalog=true;
 reset();installed_count=65;hit(start132_row(6));app=start132_side_row(START132_APPS,5);
 assert(start132_secondary(app.x+10,app.y+10)&&start132_context_index<0);
 reset();installed_count=1;hit(start132_row(6));app=start132_side_row(START132_APPS,4);
 assert(start132_secondary(app.x+10,app.y+10));assert(start132_click(width-1,0)&&menu&&start132_context_index<0&&capsule_calls==1);
 assert(start132_secondary(app.x+10,app.y+10));start132_apps_refresh(0);assert(start132_context_index<0);
 assert(start132_secondary(app.x+10,app.y+10));assert(start132_key(0x150,0)&&start132_key(0x150,0)&&start132_context_selection==1);assert(start132_key(0x1c,0)&&capsule_calls==2&&!menu);
#endif
 reset();installed_count=0;hit(start132_row(6));assert(start132_apps_count==4&&start132_apps_builtin_count==4);
 reset();catalog_ok=false;hit(start132_row(6));assert(start132_apps_count==5&&start132_apps[4].action==SM_UNAVAILABLE);hit(start132_side_row(start132_page,4));assert(menu);catalog_ok=true;installed_count=0;local_catalog=false;
 test_management_controller();
 free(raw);printf("START132 %dx%d: all panels, pixel bounds, unified system/installed list, 65 app pagination, first-page launch, exact removal/cancel/refusal, profile/power, refusal, keyboard and outside-click PASS\n",w,h);
}
int main(int argc,char **argv){run(800,600,0);run(1280,800,argc>1?argv[1]:0);run(1920,1080,0);return 0;}
