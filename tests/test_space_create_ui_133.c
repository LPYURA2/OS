/* Exact production wizard render/input, mocked trusted runtime bridge. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/desktop_v0.h>
#include <styleos/native_runtime_865.h>
#include <styleos/native_desktop_bridge.h>
static int width,height;
static bool shell_refreshed,drop_picker_id,tea133_modal,tea133_waiting,update_visible,close133_waiting,session_action132;
static struct s133_export_view ce133_ui;
static bool capsule_fits=true,capsule_opened;
static unsigned capsule_calls;
static enum po64_status capsule_result=PO64_OK;
static bool ce133_fits(void){return capsule_fits;}
static void ce133_sync(void){assert(capsule_opened);ce133_ui.token=1;}
enum po64_status s133_export_ui_begin_space(size_t index){assert(index==1);capsule_calls++;capsule_opened=capsule_result==PO64_OK;return capsule_result;}
static struct ndb_input native_input;
static struct desk_box work_area(void){return (struct desk_box){0,0,width,height-54};}
static bool contains(struct desk_box b,int x,int y){return x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h;}
static void native_drag_cancel(void){}
static void process_decimal(char out[24],uint64_t n){snprintf(out,24,"%llu",(unsigned long long)n);}
static bool russian;
static uint32_t character(unsigned key,bool shift){(void)shift;return key==0x1e?(russian?0x444:'a'):key==0x30?'b':0;}
static void toggle_language(void){russian=!russian;}
enum { CE133_SURFACE=0x242321,CE133_ROW=0x33312f,CE133_ACCENT=0xdcad72,CE133_TEXT=0xefece6,CE133_MUTED=0xb9b5ad,CE133_ON_ACCENT=0x171716 };
static void ce133_button_draw(struct desk_box b,const char *label,bool primary){desk_round(b,primary?CE133_ACCENT:CE133_ROW);desk_text_scaled(b.x+12,b.y+11,b.w-24,label,primary?CE133_ON_ACCENT:CE133_TEXT,15,false,false);}
static bool backend,picks[8],pending_restore,pending_capture,async_capture;static enum po64_status capture_result;static unsigned saves,cancels;
bool s133_space_begin(void){backend=true;memset(picks,0,sizeof picks);return true;}
void s133_space_cancel(void){backend=false;pending_restore=pending_capture=false;cancels++;}
bool s133_space_page(size_t first,struct s133_space_row *rows,size_t cap,size_t *total,size_t *selected){
 if(!backend)return false;
 *total=8;*selected=0;for(size_t i=0;i<8;i++)*selected+=picks[i];
 for(size_t i=0;i<cap;i++){rows[i]=(struct s133_space_row){0};if(first+i>=8)continue;rows[i].window=(uint32_t)(first+i+1);rows[i].supported=first+i!=2;rows[i].selected=picks[first+i];rows[i].minimized=first+i==5;snprintf(rows[i].title,sizeof rows[i].title,"Explorer %zu",first+i);}
 return true;
}
enum po64_status s133_space_toggle(size_t n){if(n>=8||n==2)return PO64_DENIED;picks[n]=!picks[n];return PO64_OK;}
enum po64_status s133_space_save(const uint8_t *name,size_t n,uint32_t raised,uint32_t focus){
 assert(backend&&picks[0]&&picks[5]&&!picks[2]&&n==2&&!memcmp(name,"ab",2)&&raised==6&&focus==1);saves++;if(async_capture){pending_capture=true;return PO64_BUSY;}return PO64_OK;
}
enum po64_status s133_space_task_toggle(const struct nwc_task *t){return t&&t->generation==17&&t->window_id?s133_space_toggle(t->window_id-1):PO64_STALE;}
bool s133_space_task_selected(const struct nwc_task *t){return backend&&t&&t->generation==17&&t->window_id&&t->window_id<=8&&picks[t->window_id-1];}
bool s133_space_quick_live(void){if(!backend)return false;for(unsigned i=0;i<8;i++)if(picks[i])return true;return false;}
static unsigned restores,closes,updates,backgrounds;static bool hidden,async_restore;static enum po64_status poll_result;
enum po64_status s133_space_saved_page(size_t first,struct s133_space_saved *rows,size_t cap,size_t *count,bool *more){
 assert(cap==5&&first<=5);*count=first?2:5;*more=!first;
 for(size_t i=0;i<*count;i++){rows[i]=(struct s133_space_saved){.active=i==1,.background=i==1&&hidden};snprintf(rows[i].name,sizeof rows[i].name,"Space %zu",first+i);}
 return PO64_OK;
}
enum po64_status s133_space_restore(size_t index,uint32_t *focus){assert(index==1);restores++;hidden=false;if(async_restore){pending_restore=true;return PO64_BUSY;}*focus=77;return PO64_OK;}
bool s133_space_capture_pending(void){return pending_capture;}
enum po64_status s133_space_capture_poll(void){assert(pending_capture);if(capture_result!=PO64_BUSY)pending_capture=false;return capture_result;}
bool s133_space_restore_pending(void){return pending_restore;}
enum po64_status s133_space_restore_poll(uint32_t *focus){assert(pending_restore);if(poll_result!=PO64_BUSY)pending_restore=false;if(poll_result==PO64_OK)*focus=77;return poll_result;}
enum po64_status s133_space_background(size_t index,uint32_t *focus,uint32_t *raised){assert(index==1&&!hidden&&*focus==77&&*raised==77);*focus=*raised=0;backgrounds++;hidden=true;return PO64_OK;}
enum po64_status s133_space_save_current(size_t index,uint32_t raised,uint32_t focus){assert(index==1&&raised==77&&focus==77);updates++;if(async_capture){pending_capture=true;return PO64_BUSY;}return PO64_OK;}
enum po64_status s133_space_save_close(size_t index,uint32_t raised,uint32_t focus){assert(index==1&&raised==77&&focus==77);closes++;if(async_capture){pending_capture=true;return PO64_BUSY;}return PO64_OK;}
#include "../kernel/desktop_space_133.inc"
static void hit(struct desk_box b){space133_mouse(b.x+b.w/2,b.y+b.h/2);}
static void render(uint32_t *raw,size_t n){
 for(size_t i=0;i<n+2;i++)raw[i]=0xdeadbeef;
 size_t writes=desk_present(&(struct desk_damage){.all=true},space133_visible?space133_draw:space133_quick_draw);
 assert(writes==(size_t)width*height&&raw[0]==0xdeadbeef&&raw[n+1]==0xdeadbeef);
 if(space133_visible)space133_presented=true;
 if(space133_context)space133_context_presented=true;
}
static void run(int w,int h){
 width=w;height=h;size_t n=(size_t)w*h;uint32_t *raw=malloc((n+2)*4);assert(raw);
 struct desktop_surface s={(uintptr_t)(raw+1),n*4,w,h,w,DESKTOP_BGR_BYTES};desk_draw_init(&s);
 assert(!space133_mouse_capture);saves=cancels=0;native_input=(struct ndb_input){.raised=6,.focus=1};
 assert(space133_open()&&space133_visible&&space133_total==8&&!space133_selected);render(raw,n);
 hit(space133_row(0));assert(space133_selected==1&&!space133_presented);
 hit(space133_row(2));assert(space133_selected==1&&space133_status==PO64_DENIED);
 hit(space133_button(2));assert(space133_first==5);hit(space133_row(0));assert(space133_selected==2&&picks[5]);
 assert(space133_key(0x1e,0)&&space133_key(0x40,0)&&russian&&space133_key(0x1e,0)&&space133_name_bytes==3);
 assert(space133_key(0x0e,0)&&space133_name_bytes==1&&space133_key(0x40,0)&&!russian&&space133_key(0x30,0)&&space133_name_bytes==2);
 assert(space133_key(0x1c,0)&&!saves);render(raw,n);
 hit(space133_button(3));assert(saves==1&&space133_result&&!backend);hit(space133_button(3));assert(saves==1);render(raw,n);
 hit(space133_button(0));assert(!space133_visible);
 assert(space133_open());hit(space133_row(0));assert(space133_key(1,0)&&!space133_visible&&!backend&&saves==1);
 ce133_ui.token=1;assert(!space133_open());ce133_ui.token=0;
 assert(space133_open());backend=false;space133_refresh();assert(!space133_visible);
 restores=0;assert(space133_open_saved()&&space133_saved_count==5&&space133_more);
 render(raw,n);hit(space133_button(2));assert(space133_first==5&&space133_saved_count==2&&!space133_more);
 hit(space133_row(1));assert(!space133_presented);hit(space133_button(3));assert(!restores);
 render(raw,n);hit(space133_button(3));assert(restores==1&&native_input.focus==77&&space133_result);
 hit(space133_button(3));assert(restores==1);hit(space133_button(0));assert(!space133_visible);
 assert(space133_open_saved());hit(space133_row(0));assert(space133_key(1,0)&&!space133_visible&&restores==1);
 backgrounds=0;hidden=false;assert(space133_open_saved());hit(space133_row(0));render(raw,n);hit(space133_background_button());assert(!backgrounds);
 hit(space133_row(1));hit(space133_background_button());assert(!backgrounds);render(raw,n);hit(space133_background_button());assert(backgrounds==1&&hidden&&space133_background_result&&space133_result&&!native_input.focus&&!native_input.raised);hit(space133_background_button());assert(backgrounds==1);render(raw,n);hit(space133_button(0));
 assert(space133_open_saved());hit(space133_row(1));render(raw,n);assert(space133_saved_rows[1].background);hit(space133_background_button());assert(backgrounds==1&&!space133_result);hit(space133_button(3));assert(!hidden&&space133_result);hit(space133_button(0));
 updates=closes=0;assert(space133_open_saved());hit(space133_row(0));render(raw,n);hit(space133_save_button());assert(!updates);
 hit(space133_row(1));hit(space133_save_button());assert(!updates);render(raw,n);hit(space133_save_button());assert(updates==1&&!closes&&space133_result&&space133_saving_result&&!space133_closing_result);hit(space133_save_button());assert(updates==1);render(raw,n);hit(space133_button(0));assert(!space133_visible);
 async_restore=true;assert(space133_open_saved());hit(space133_row(1));render(raw,n);unsigned prior=restores;hit(space133_button(3));assert(space133_waiting&&pending_restore&&!space133_result&&restores==prior+1);
 render(raw,n);hit(space133_button(3));assert(space133_key(0x1c,0)&&restores==prior+1);poll_result=PO64_BUSY;space133_tick();assert(space133_waiting&&!space133_result);
 poll_result=PO64_OK;space133_tick();assert(!space133_waiting&&space133_result&&!pending_restore&&native_input.focus==77);hit(space133_button(0));
 assert(space133_open_saved());hit(space133_row(1));render(raw,n);hit(space133_button(3));assert(space133_waiting);assert(space133_key(1,0)&&!pending_restore&&!space133_visible&&!space133_waiting);
 assert(space133_open_saved());hit(space133_row(1));render(raw,n);hit(space133_button(3));poll_result=PO64_CANCELLED;space133_tick();assert(space133_result&&space133_status==PO64_CANCELLED&&!space133_waiting);hit(space133_button(0));async_restore=false;
 closes=0;assert(space133_open_saved());hit(space133_row(0));render(raw,n);hit(space133_close_button());assert(!closes);
 hit(space133_row(1));hit(space133_close_button());assert(!closes);render(raw,n);hit(space133_close_button());assert(closes==1&&space133_result&&space133_closing_result);hit(space133_close_button());assert(closes==1);render(raw,n);hit(space133_button(0));assert(!space133_visible);
 native_input=(struct ndb_input){.raised=6,.focus=1};
 struct nwc_task t={.window_id=1,.generation=17},u={.window_id=6,.generation=17},stale={.window_id=1,.generation=18};
 assert(space133_quick_toggle(&t)&&space133_quick&&!space133_visible);
 assert(space133_quick_toggle(&u)&&picks[0]&&picks[5]);
 assert(!space133_quick_toggle(&stale)&&picks[0]&&picks[5]);
 assert(!space133_quick_context(&stale,400)&&!space133_context);
 assert(space133_quick_context(&u,w-4)&&space133_context&&!space133_context_presented);
 assert(space133_quick_click(space133_context_box.x+2,space133_context_box.y+2)&&!backend&&!space133_visible);
 async_capture=true;assert(space133_open());hit(space133_row(0));hit(space133_button(2));hit(space133_row(0));assert(space133_key(0x1e,0)&&space133_key(0x30,0));render(raw,n);
 hit(space133_button(3));assert(pending_capture&&space133_waiting&&!space133_result&&saves==2);render(raw,n);hit(space133_button(3));assert(saves==2);
 capture_result=PO64_BUSY;space133_tick();assert(space133_waiting);capture_result=PO64_OK;space133_tick();assert(!space133_waiting&&space133_result&&!pending_capture&&!backend);hit(space133_button(0));
 native_input.focus=native_input.raised=77;assert(space133_open_saved());hit(space133_row(1));render(raw,n);hit(space133_save_button());assert(space133_waiting&&space133_saving_result&&!space133_result);assert(space133_key(1,0)&&!pending_capture&&!space133_visible);
 assert(space133_open_saved());hit(space133_row(1));render(raw,n);hit(space133_close_button());assert(space133_waiting&&space133_closing_result);capture_result=PO64_CANCELLED;space133_tick();assert(space133_result&&space133_status==PO64_CANCELLED&&!space133_waiting);hit(space133_button(0));
 async_capture=false;native_input=(struct ndb_input){.raised=6,.focus=1};
 assert(space133_quick_toggle(&t)&&space133_quick_toggle(&u)&&space133_quick_context(&t,10));
 render(raw,n);assert(space133_quick_click(space133_context_box.x+2,space133_context_box.y+2));
 assert(space133_visible&&space133_selected==2&&picks[0]&&picks[5]&&!space133_quick&&!space133_context);
 assert(space133_key(0x1e,0)&&space133_key(0x30,0));render(raw,n);hit(space133_button(3));assert(saves==3);hit(space133_button(0));
 assert(space133_quick_toggle(&t)&&space133_quick_toggle(&t)&&!space133_quick&&!backend);
 assert(space133_quick_toggle(&t)&&space133_key(1,0)&&!backend&&!space133_quick);
 /* Real context menu input, using mocked exact-row backend. Verify no
  * command before presentation, no action on outside click, refusal
  * preserves Space modal, and successful handoff opens only Capsule. */
 capsule_calls=0;capsule_opened=false;capsule_fits=true;capsule_result=PO64_OK;
 assert(space133_open_saved());struct desk_box row=space133_row(1);
 space133_secondary(row.x+2,row.y+2);assert(!space133_saved_menu&&!capsule_calls);
 render(raw,n);space133_secondary(row.x+2,row.y+2);assert(space133_saved_menu&&!space133_presented);
 hit(space133_saved_menu_box);assert(!capsule_calls&&!space133_saved_menu&&space133_visible);
 render(raw,n);space133_secondary(row.x+2,row.y+2);render(raw,n);
 assert(space133_key(1,0)&&!space133_saved_menu&&space133_visible&&!capsule_calls);
 render(raw,n);space133_secondary(row.x+2,row.y+2);render(raw,n);hit(space133_button(0));
 assert(!space133_saved_menu&&space133_visible&&!capsule_calls);
 render(raw,n);space133_secondary(row.x+2,row.y+2);render(raw,n);capsule_fits=false;hit(space133_saved_menu_box);
 assert(space133_visible&&!space133_saved_menu&&!capsule_calls&&space133_status==PO64_DENIED);
 capsule_fits=true;capsule_result=PO64_DENIED;render(raw,n);space133_secondary(row.x+2,row.y+2);render(raw,n);hit(space133_saved_menu_box);
 assert(space133_visible&&!space133_saved_menu&&capsule_calls==1&&!ce133_ui.token);
 capsule_result=PO64_OK;render(raw,n);space133_secondary(row.x+2,row.y+2);render(raw,n);hit(space133_saved_menu_box);
 assert(!space133_visible&&ce133_ui.token&&capsule_calls==2&&capsule_opened);ce133_ui.token=0;
 free(raw);printf("SPACE133 wizard %dx%d: paged selection, unsupported window, RU/EN name, pre-presentation refusal, one-shot save, saved catalog pagination, presented open, cancellation, modal exclusion, exact taskbar preselection and shared wizard PASS\n",w,h);
}
int main(void){run(800,600);run(1280,800);run(1920,1080);return 0;}
