/* Native Start menu. Included by desktop_shell.c and the host render/input test. */
enum start132_page { START132_NONE, START132_PROFILE, START132_SETTINGS,
 START132_MANAGE, START132_APPS, START132_POWER, START132_PERSONAL, START132_REMOVE, START132_SPACE };
static enum start132_page start132_page;
static int start132_selection=-1;
static bool start132_keyboard_focus;
#if defined(STYLEOS_OWNED_SHELL_865)
static int start132_context_index=-1,start132_context_selection=-1;
static struct desk_box start132_context_box;
static void start132_context_close(void){start132_context_index=start132_context_selection=-1;start132_context_box=(struct desk_box){0};}
#endif
static bool start132_key(unsigned key,unsigned mods);
enum start132_action { SM_NONE, SM_EXPLORER, SM_TASKS, SM_ABOUT, SM_EDITOR,
 SM_NOTES, SM_LOCK, SM_SWITCH, SM_LOGOUT, SM_RESTART, SM_OFF, SM_LANGUAGE, SM_PERSONAL, SM_APP_NEXT, SM_APP_PREVIOUS, SM_APP_LAUNCH, SM_UNAVAILABLE, SM_APP_REMOVE, SM_APP_CANCEL, SM_SPACE_CREATE, SM_SPACE_OPEN, SM_MANAGEMENT };
enum start132_mini { MI_USER=100,MI_FOLDER,MI_GEAR,MI_MONITOR,MI_SLIDERS,MI_GRID,MI_POWER,
 MI_USERS,MI_LOGOUT,MI_LOCK,MI_RESTART,MI_PAPER,MI_NOTE,MI_INFO,MI_ARROW,MI_KEYBOARD };
struct start132_item { const char *label; unsigned glyph; enum start132_action action; enum start132_page page; };
static const struct start132_item start132_main[]={
 {"Профиль",MI_USER,SM_NONE,START132_PROFILE},
 {"Рабочие пространства",MI_GRID,SM_NONE,START132_SPACE},
 {"Проводник",MI_FOLDER,SM_EXPLORER,START132_NONE},
 {"Параметры",MI_GEAR,SM_NONE,START132_SETTINGS},
 {"Панель процессов",MI_MONITOR,SM_TASKS,START132_NONE},
 {"Управление",MI_SLIDERS,SM_MANAGEMENT,START132_NONE},
 {"Все приложения",MI_GRID,SM_NONE,START132_APPS},
 {"Питание",MI_POWER,SM_NONE,START132_POWER}};
static const struct start132_item start132_profile[]={
 {"Настройки пользователя",MI_GEAR,SM_PERSONAL,START132_NONE},
 {"Смена пользователя",MI_USERS,SM_SWITCH,START132_NONE},
 {"Завершение сеанса",MI_LOGOUT,SM_LOGOUT,START132_NONE},
 {"Заблокировать",MI_LOCK,SM_LOCK,START132_NONE}};
static const struct start132_item start132_settings[]={
 {"Язык ввода",MI_KEYBOARD,SM_LANGUAGE,START132_NONE},
 {"О системе",MI_INFO,SM_ABOUT,START132_NONE}};
static const struct start132_item start132_manage[]={
 {"Style Reverse",MI_SLIDERS,SM_MANAGEMENT,START132_NONE}};
static const struct start132_item start132_builtin[]={
 {"Проводник",MI_FOLDER,SM_EXPLORER,START132_NONE},
 {"Текстовый редактор",MI_PAPER,SM_EDITOR,START132_NONE},
 {"Заметки",MI_NOTE,SM_NOTES,START132_NONE},
 {"Панель процессов",MI_MONITOR,SM_TASKS,START132_NONE}};
#include <styleos/start_apps_132.h>
/* The page is a transfer buffer, never a limit on the installed population. */
enum { START132_APP_PAGE=5 };
static struct start132_item start132_apps[START132_APP_PAGE+2];
static struct start132_app start132_installed[START132_APP_PAGE];
static unsigned start132_apps_count, start132_apps_builtin_count;
static size_t start132_apps_offset;
static struct start132_app start132_remove_target;
static const struct start132_item start132_remove_items[]={
 {start132_remove_target.title,MI_GRID,SM_UNAVAILABLE,START132_NONE},
 {"Документы сохранятся",MI_INFO,SM_UNAVAILABLE,START132_NONE},
 {"Окна не закрываются",MI_INFO,SM_UNAVAILABLE,START132_NONE},
 {"Отмена",MI_ARROW,SM_APP_CANCEL,START132_NONE},
 {"Удалить приложение",MI_LOGOUT,SM_APP_REMOVE,START132_NONE}};
static void start132_apps_clear(void){
#if defined(STYLEOS_OWNED_SHELL_865)
 start132_context_close();
#endif
 for(unsigned i=0;i<START132_APP_PAGE;++i)start132_installed[i]=(struct start132_app){0};
 for(unsigned i=0;i<START132_APP_PAGE+2;++i)start132_apps[i]=(struct start132_item){0};
 start132_apps_count=0;start132_apps_builtin_count=0;start132_apps_offset=0;
}
static void start132_apps_refresh(size_t offset){
 start132_apps_clear();size_t count=0;bool more=false;start132_apps_offset=offset;
 const size_t builtin=sizeof start132_builtin/sizeof *start132_builtin;
 /* One logical list: actual built-ins first, then all installed entries.
  * Navigation rows do not consume app ordinals or application slots. */
 for(size_t i=offset;i<builtin&&start132_apps_count<START132_APP_PAGE;i++)
  start132_apps[start132_apps_count++]=start132_builtin[i];
 start132_apps_builtin_count=start132_apps_count;
 size_t installed_offset=offset>builtin?offset-builtin:0;
 size_t remaining=START132_APP_PAGE-start132_apps_count;
 if(remaining&&s132_start_apps_page(installed_offset,start132_installed,remaining,&count,&more)&&count<=remaining){
  for(size_t i=0;i<count;i++)start132_apps[start132_apps_count++]=(struct start132_item){start132_installed[i].title,MI_GRID,SM_APP_LAUNCH,START132_NONE};
 }else if(remaining){
  more=false;start132_apps[start132_apps_count++]=(struct start132_item){"Каталог недоступен",MI_INFO,SM_UNAVAILABLE,START132_NONE};
 }else more=true;
 if(offset)start132_apps[start132_apps_count++]=(struct start132_item){"Назад",MI_ARROW,SM_APP_PREVIOUS,START132_NONE};
 if(more&&offset<=SIZE_MAX-START132_APP_PAGE)start132_apps[start132_apps_count++]=(struct start132_item){"Далее",MI_ARROW,SM_APP_NEXT,START132_NONE};
}
static const struct start132_item start132_space[]={
 {"Создать",MI_GRID,SM_SPACE_CREATE,START132_NONE},
 {"Открыть",MI_FOLDER,SM_SPACE_OPEN,START132_NONE}};
static const struct start132_item start132_power[]={
 {"Перезагрузка",MI_RESTART,SM_RESTART,START132_NONE},
 {"Выключение",MI_POWER,SM_OFF,START132_NONE}};
static const struct start132_item start132_personal[]={
 {"Язык ввода",MI_KEYBOARD,SM_LANGUAGE,START132_NONE}};
static const struct start132_item *start132_items(enum start132_page page,unsigned *n,const char **heading){
 #define MENU132_CASE(p,items,title) case p:*n=sizeof(items)/sizeof(*(items));*heading=title;return items
 switch(page){
 MENU132_CASE(START132_PROFILE,start132_profile,"Профиль");
 MENU132_CASE(START132_SETTINGS,start132_settings,"Параметры");
 MENU132_CASE(START132_MANAGE,start132_manage,"Управление");
 case START132_APPS:*n=start132_apps_count;*heading="Все приложения";return start132_apps;
 MENU132_CASE(START132_REMOVE,start132_remove_items,"Удаление приложения");
 MENU132_CASE(START132_POWER,start132_power,"Питание");
 MENU132_CASE(START132_SPACE,start132_space,"Рабочие пространства");
 MENU132_CASE(START132_PERSONAL,start132_personal,"Настройки пользователя");
 default:*n=0;*heading="";return 0;
 }
 #undef MENU132_CASE
}
static struct desk_box start132_row(unsigned i){
 struct desk_box m=menu_box();
 return (struct desk_box){m.x+8,m.y+8+(i?58+(int)(i-1)*40:0),m.w-16,i?40:54};
}
/* Only profile/power flyouts lose the redundant heading, matching the
 * owner's reference. Main list, avatar frame, input and application grid
 * geometry remain unchanged. */
static int start132_header(enum start132_page page){return page==START132_PROFILE||page==START132_POWER?8:48;}
static struct desk_box start132_side(enum start132_page page){
 unsigned n;const char *heading; (void)start132_items(page,&n,&heading);
 if(!n)return (struct desk_box){0};
 unsigned anchor=page==START132_POWER?7:(page==START132_APPS||page==START132_REMOVE)?6:page==START132_MANAGE?5:page==START132_SETTINGS?3:page==START132_SPACE?1:0;
 struct desk_box m=menu_box(),a=start132_row(anchor);
 int h=start132_header(page)+(int)n*42+8;
 return (struct desk_box){m.x+m.w+4,clamp(a.y-8,8,panel_box().y-8-h),310,h};
}
static struct desk_box start132_side_row(enum start132_page page,unsigned i){
 struct desk_box b=start132_side(page);return (struct desk_box){b.x+8,b.y+start132_header(page)+(int)i*42,b.w-16,40};
}
static void start132_reset(void){start132_remove_target=(struct start132_app){0};start132_apps_clear();start132_page=START132_NONE;start132_selection=-1;start132_keyboard_focus=false;}
static void start132_open(enum start132_page page){
 start132_remove_target=(struct start132_app){0};
 if(page==START132_APPS)start132_apps_refresh(0);else start132_apps_clear();
 start132_page=page;start132_selection=-1;start132_keyboard_focus=false;
 shell_refreshed=true;
 switch(page){
 case START132_PROFILE:arch_puts("STYLEOS START132 PROFILE\n");break;
 case START132_SETTINGS:arch_puts("STYLEOS START132 SETTINGS\n");break;
 case START132_MANAGE:arch_puts("STYLEOS START132 MANAGE\n");break;
 case START132_APPS:arch_puts("STYLEOS START132 APPS\n");break;
 case START132_POWER:arch_puts("STYLEOS START132 POWER\n");break;
 case START132_PERSONAL:arch_puts("STYLEOS START132 PERSONAL\n");break;
 case START132_SPACE:arch_puts("STYLEOS START132 SPACE\n");break;
 default:break;
 }
}
static bool start132_removable(unsigned i){
 return start132_page==START132_APPS&&i>=start132_apps_builtin_count&&i<start132_apps_count&&
        start132_apps[i].action==SM_APP_LAUNCH&&start132_installed[i-start132_apps_builtin_count].local;
}
static struct desk_box start132_remove_button(unsigned i){
 struct desk_box b=start132_side_row(START132_APPS,i);return (struct desk_box){b.x+b.w-34,b.y+5,30,30};
}
#if defined(STYLEOS_OWNED_SHELL_865)
/* One context entry for every actual application, not navigation rows.
 * Built-ins without an export adapter explicitly report unavailable. */
static bool start132_app_row(unsigned i){return start132_page==START132_APPS&&i<start132_apps_count&&(i<start132_apps_builtin_count||start132_apps[i].action==SM_APP_LAUNCH);}
static void start132_request_capsule(unsigned i){
 if(!start132_app_row(i))return;
 struct s133_capsule_target target={0};
 if(i<start132_apps_builtin_count){target.kind=S133_CAPSULE_BUILTIN;
  switch(start132_apps[i].action){
   case SM_EXPLORER:target.builtin=S133_CAPSULE_EXPLORER;break;
   case SM_EDITOR:target.builtin=S133_CAPSULE_EDITOR;break;
   case SM_NOTES:target.builtin=S133_CAPSULE_NOTES;break;
   case SM_TASKS:target.builtin=S133_CAPSULE_TASKS;break;
   default:return;
  }
 }else{target.kind=S133_CAPSULE_CATALOG;target.catalog=start132_installed[i-start132_apps_builtin_count];}
 enum s133_capsule_begin_result rc=ce133_open(&target);
 if(rc==S133_CAPSULE_OPENED){menu=false;start132_reset();}
 else session_notice132=rc==S133_CAPSULE_UNSUPPORTED?"Перенос этого приложения пока недоступен":"Создание капсулы недоступно";
 shell_refreshed=true;
}
static struct desk_box start132_context_row(unsigned i){struct desk_box b=start132_context_box;return (struct desk_box){b.x+4,b.y+4+(int)i*34,b.w-8,34};}
static bool start132_context_open(unsigned i,int x,int y){
 if(!start132_app_row(i))return false;
 int w=216,h=110;
 if(width<w+8||panel_box().y<h+8)return false;
 start132_context_index=(int)i;start132_context_selection=-1;start132_context_box=(struct desk_box){clamp(x,4,width-w-4),clamp(y,4,panel_box().y-h-4),w,h};
 start132_selection=(int)i;start132_keyboard_focus=false;shell_refreshed=true;return true;
}
static bool start132_secondary(int x,int y){
 if(!menu)return false;
 start132_context_close();shell_refreshed=true;
 if(start132_page==START132_APPS)for(unsigned i=0;i<start132_apps_count;i++)if(contains(start132_side_row(START132_APPS,i),x,y)){(void)start132_context_open(i,x,y);break;}
 return true; /* no click-through to underlying windows */
}
#endif
static void start132_request_remove(unsigned i){
 if(!start132_removable(i))return;
 start132_remove_target=start132_installed[i-start132_apps_builtin_count];
 start132_page=START132_REMOVE;start132_selection=-1;start132_keyboard_focus=false;shell_refreshed=true;
 arch_puts("STYLEOS START132 REMOVE REVIEW\n");
}
static void start132_activate(const struct start132_item *item);
static bool start132_click(int x,int y){
#if defined(STYLEOS_OWNED_SHELL_865)
 if(start132_context_index>=0){unsigned i=(unsigned)start132_context_index;int action=-1;
  for(unsigned j=0;j<3;j++)if(contains(start132_context_row(j),x,y))action=(int)j;
  start132_context_close();shell_refreshed=true;
  if(start132_app_row(i)){
   if(action==0)start132_activate(&start132_apps[i]);
   else if(action==1)start132_request_capsule(i);
   else if(action==2&&start132_removable(i))start132_request_remove(i);
  }
  return true;
 }
#endif
 unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
 for(unsigned i=0;i<n;++i)if(contains(start132_side_row(start132_page,i),x,y)){
  if(start132_removable(i)&&contains(start132_remove_button(i),x,y))start132_request_remove(i);
  else start132_activate(&items[i]);
  return true;
 }
 if(contains(start132_side(start132_page),x,y))return true;
 for(unsigned i=0;i<sizeof start132_main/sizeof *start132_main;++i)if(contains(start132_row(i),x,y)){start132_activate(&start132_main[i]);return true;}
 if(contains(menu_box(),x,y))return true;
 menu=false;start132_reset();shell_refreshed=true;return true; /* no click-through */
}
static void shell_reboot_request(void);
static void start132_activate(const struct start132_item *item){
 if(item->page!=START132_NONE){start132_open(start132_page==item->page?START132_NONE:item->page);return;}
 if(item->action==SM_PERSONAL){start132_open(START132_PERSONAL);return;}
 if(item->action==SM_SPACE_CREATE||item->action==SM_SPACE_OPEN){
#if defined(STYLEOS_OWNED_SHELL_865)
  if(item->action==SM_SPACE_CREATE?space133_open():space133_open_saved()){menu=false;start132_reset();}else session_notice132="Создание пространства недоступно";
#else
  session_notice132="Создание пространства недоступно";
#endif
  shell_refreshed=true;return;
 }
 if(item->action==SM_UNAVAILABLE)return;
 if(item->action==SM_APP_CANCEL){start132_open(START132_APPS);return;}
 if(item->action==SM_APP_REMOVE){
  bool ok=start132_remove_target.local&&s132_start_app_remove(&start132_remove_target);
  start132_open(START132_APPS);session_notice132=ok?"Приложение удалено":"Удаление недоступно";return;
 }
 if(item->action==SM_APP_NEXT||item->action==SM_APP_PREVIOUS){
  if(item->action==SM_APP_NEXT&&start132_apps_offset<=SIZE_MAX-START132_APP_PAGE)start132_apps_refresh(start132_apps_offset+START132_APP_PAGE);
  else if(item->action==SM_APP_PREVIOUS&&start132_apps_offset>=START132_APP_PAGE)start132_apps_refresh(start132_apps_offset-START132_APP_PAGE);
  start132_selection=-1;shell_refreshed=true;return;
 }
 if(item->action==SM_APP_LAUNCH){
  size_t i=(size_t)(item-start132_apps);
  if(i<start132_apps_builtin_count||i-start132_apps_builtin_count>=START132_APP_PAGE||!s132_start_app_launch(&start132_installed[i-start132_apps_builtin_count])){
   session_notice132="Запуск приложения не выполнен";shell_refreshed=true;return;
  }
  menu=false;start132_reset();shell_refreshed=true;return;
 }
 if(item->action==SM_OFF&&!s132_power_available()){session_notice132="Выключение недоступно";shell_refreshed=true;return;}
 if(item->action==SM_LANGUAGE){
  if(s865_shell_submit_command(0x306)){menu=false;start132_reset();shell_refreshed=true;}return;
 }
 unsigned command=item->action==SM_EXPLORER?0x301:item->action==SM_TASKS?0x303:item->action==SM_ABOUT?0x302:item->action==SM_EDITOR?0x305:0;
 if(command){if(s865_shell_submit_command(command)){menu=false;start132_reset();shell_refreshed=true;}return;}
 enum start132_action action=item->action;
 menu=false;start132_reset();shell_refreshed=true;
 switch(action){
 case SM_NOTES:open_window(NOTE_WINDOW);break;
 case SM_MANAGEMENT:open_window(MANAGEMENT);break;
 case SM_LOCK:session_action132=1;break;
 case SM_LOGOUT:session_action132=2;break;
 case SM_RESTART:shell_reboot_request();break;
 case SM_SWITCH:session_action132=4;break;
 case SM_OFF:session_action132=5;break;
 default:break;
 }
}
static bool start132_key(unsigned key,unsigned mods){
 if((!mods&&(key==0x15b||key==0x3e||key==0x40))||key==DESK_KEY_LANGUAGE)return false;
#if defined(STYLEOS_OWNED_SHELL_865)
 if(start132_context_index>=0){
  if(!mods&&key==1){start132_context_close();shell_refreshed=true;return true;}
  if(!mods&&key==0x15d){start132_context_close();shell_refreshed=true;return true;}
  if(!mods&&(key==0x148||key==0x150)){
   int n=start132_removable((unsigned)start132_context_index)?3:2;
   start132_context_selection=start132_context_selection<0?(key==0x148?n-1:0):(start132_context_selection+(key==0x148?n-1:1))%n;
   shell_refreshed=true;return true;
  }
  if(!mods&&(key==0x1c||key==0x11c)&&start132_context_selection>=0){struct desk_box b=start132_context_row((unsigned)start132_context_selection);return start132_click(b.x+5,b.y+5);}
  return true;
 }
 if(!mods&&key==0x15d&&start132_selection>=0){struct desk_box b=start132_side_row(START132_APPS,(unsigned)start132_selection);(void)start132_context_open((unsigned)start132_selection,b.x+32,b.y+16);return true;}
#endif
 if(mods)return true;
 unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
 if((key==1||key==0x14b)&&start132_page==START132_REMOVE){start132_open(START132_APPS);return true;}
 if(key==0x153&&start132_page==START132_APPS&&start132_selection>=0){start132_request_remove((unsigned)start132_selection);return true;}
 if(key==1){if(start132_page!=START132_NONE)start132_open(START132_NONE);else {menu=false;start132_reset();shell_refreshed=true;}return true;}
 if(key==0x14b&&start132_page!=START132_NONE){start132_open(START132_NONE);return true;}
 if(!items){items=start132_main;n=sizeof start132_main/sizeof *start132_main;}
 if(key==0x148||key==0x150){start132_keyboard_focus=true;start132_selection=start132_selection<0?(key==0x148?(int)n-1:0):(start132_selection+(key==0x148?(int)n-1:1))%(int)n;shell_refreshed=true;return true;}
 if(key==0x1c||key==0x11c||key==0x14d){if(start132_selection>=0&&(unsigned)start132_selection<n){
  const struct start132_item *item=&items[start132_selection];
  if(key!=0x14d||item->page!=START132_NONE){start132_activate(item);if(menu&&start132_page!=START132_NONE){start132_selection=0;start132_keyboard_focus=true;}}
 }return true;}
 return true; /* menu owns unmodified input */
}
/* Start-only line miniatures following the owner's reference. A pen lift
 * separates contours; the 24px viewport has an interior stroke margin.
 * These never modify desktop or application icon assets. */
static void start132_mini(int x,int y,unsigned symbol,uint32_t color){
 #define M_BREAK 255,255
 #define M_ICON(name,...) static const uint8_t name[]={__VA_ARGS__}
 M_ICON(user,12,2,15,3,16,6,15,9,12,10,9,9,8,6,9,3,12,2,M_BREAK,3,21,3,18,5,15,8,13,16,13,19,15,21,18,21,21,3,21);
 M_ICON(folder,2,6,2,4,9,4,12,7,21,7,21,20,2,20,2,6,21,6);
 M_ICON(gear,9,2,14,2,15,5,17,5,19,4,21,7,19,10,19,13,22,15,20,19,17,18,15,19,14,22,9,22,8,19,6,18,3,19,1,15,4,13,4,10,2,8,4,4,7,5,9,2,M_BREAK,12,8,15,9,16,12,15,15,12,16,9,15,8,12,9,9,12,8);
 M_ICON(monitor,2,4,21,4,21,20,2,20,2,4,M_BREAK,4,12,8,12,10,8,14,16,16,12,19,12);
 M_ICON(sliders,2,5,8,5,M_BREAK,12,5,21,5,M_BREAK,8,3,12,3,12,7,8,7,8,3,M_BREAK,2,12,15,12,M_BREAK,19,12,21,12,M_BREAK,15,10,19,10,19,14,15,14,15,10,M_BREAK,2,19,5,19,M_BREAK,9,19,21,19,M_BREAK,5,17,9,17,9,21,5,21,5,17);
 M_ICON(grid,3,3,10,3,10,10,3,10,3,3,M_BREAK,14,3,21,3,21,10,14,10,14,3,M_BREAK,3,14,10,14,10,21,3,21,3,14,M_BREAK,14,14,21,14,21,21,14,21,14,14);
 M_ICON(power,7,4,4,7,3,10,3,14,5,18,8,21,15,21,19,18,21,14,21,10,19,6,17,4,M_BREAK,12,2,12,12);
 M_ICON(users,8,2,11,3,12,6,11,9,8,10,5,9,4,6,5,3,8,2,M_BREAK,2,21,2,16,5,13,11,13,14,16,14,21,2,21,M_BREAK,16,5,19,6,20,9,19,11,16,12,14,10,M_BREAK,16,15,19,15,22,18,22,21,17,21);
 M_ICON(logout,11,3,3,3,3,21,11,21,M_BREAK,8,12,21,12,16,7,M_BREAK,21,12,16,17);
 M_ICON(lock,7,10,7,6,9,3,15,3,17,6,17,10,M_BREAK,4,10,20,10,20,21,4,21,4,10,M_BREAK,12,14,12,17);
 M_ICON(restart,20,6,17,3,13,2,8,3,4,7,3,12,4,16,8,20,13,21,18,19,21,15,M_BREAK,21,2,21,7,16,7);
 M_ICON(paper,5,2,15,2,20,7,20,21,5,21,5,2,M_BREAK,15,2,15,7,20,7,M_BREAK,8,11,17,11,M_BREAK,8,15,17,15);
 M_ICON(note,4,3,20,3,20,15,14,21,4,21,4,3,M_BREAK,14,21,14,15,20,15,M_BREAK,7,7,17,7,M_BREAK,7,11,17,11);
 M_ICON(info,8,3,16,3,21,8,21,16,16,21,8,21,3,16,3,8,8,3,M_BREAK,12,7,12,8,M_BREAK,12,11,12,17);
 M_ICON(arrow,5,5,12,12,5,19,M_BREAK,12,12,21,12);
 M_ICON(keyboard,2,5,21,5,21,19,2,19,2,5,M_BREAK,5,9,7,9,M_BREAK,10,9,12,9,M_BREAK,15,9,17,9,M_BREAK,6,14,18,14);
 const uint8_t *path=0;size_t bytes=0;
 #define M_CASE(id,name) case id:path=name;bytes=sizeof name;break
 switch(symbol){M_CASE(MI_USER,user);M_CASE(MI_FOLDER,folder);M_CASE(MI_GEAR,gear);M_CASE(MI_MONITOR,monitor);
  M_CASE(MI_SLIDERS,sliders);M_CASE(MI_GRID,grid);M_CASE(MI_POWER,power);M_CASE(MI_USERS,users);M_CASE(MI_LOGOUT,logout);
  M_CASE(MI_LOCK,lock);M_CASE(MI_RESTART,restart);M_CASE(MI_PAPER,paper);M_CASE(MI_NOTE,note);M_CASE(MI_INFO,info);
  M_CASE(MI_ARROW,arrow);M_CASE(MI_KEYBOARD,keyboard);default:return;}
 #undef M_CASE
 #undef M_ICON
 #undef M_BREAK
 for(size_t i=2;i<bytes;i+=2){
  if(path[i]==255||path[i-2]==255)continue;
  int ax=path[i-2],ay=path[i-1],bx=path[i],by=path[i+1];
  desk_line(x+ax,y+ay,x+bx,y+by,color);
  int dx=bx-ax,dy=by-ay;if(dx<0)dx=-dx;if(dy<0)dy=-dy;
  desk_line(x+ax+(dx<dy),y+ay+(dx>=dy),x+bx+(dx<dy),y+by+(dx>=dy),color);
 }
}
static void start132_draw(void){
    if(menu){
        struct desk_box m=menu_box(),side=start132_side(start132_page);
        if(desk_clip_visible(m)){
            desk_round(m,WINDOW);desk_outline(m,STROKE);
            for(unsigned i=0;i<sizeof start132_main/sizeof *start132_main;++i){
                const struct start132_item *item=&start132_main[i];struct desk_box b=start132_row(i);
                bool selected=item->page!=START132_NONE&&(start132_page==item->page||(item->page==START132_PROFILE&&start132_page==START132_PERSONAL));
                bool focus=start132_page==START132_NONE&&start132_keyboard_focus&&start132_selection==(int)i;
                if(selected||focus||contains(b,mx,my)){desk_round(b,STY_THEME_BUTTON);desk_fill(b.x,b.y+5,3,b.h-10,GOLD);}
                if(i==0){
                    desk_round((struct desk_box){b.x+12,b.y+7,40,40},STY_THEME_BUTTON);
                    desk_outline((struct desk_box){b.x+12,b.y+7,40,40},STROKE);
                    start132_mini(b.x+20,b.y+15,MI_USER,selected||focus?GOLD:LIGHT);
                    const char *name=s132_profile_name();
                    desk_text_scaled(b.x+65,b.y+7,b.w-92,name?name:"Профиль",LIGHT,19,true,false);
                    desk_text_scaled(b.x+65,b.y+29,b.w-92,"Локальный профиль",MUTED,14,false,false);
                    desk_fill(m.x+12,b.y+b.h+2,m.w-24,1,STROKE);
                }else{
                    start132_mini(b.x+14,b.y+8,item->glyph,selected||focus?GOLD:LIGHT);
                    desk_text_scaled(b.x+54,b.y+11,b.w-79,item->label,LIGHT,18,false,false);
                }
                if(item->page!=START132_NONE){int x=b.x+b.w-15,y=b.y+b.h/2;desk_line(x-3,y-4,x+1,y,GOLD);desk_line(x+1,y,x-3,y+4,GOLD);}
            }
            if(session_notice132)desk_text_scaled(m.x+10,m.y+m.h-17,m.w-20,session_notice132,GOLD,12,false,false);
        }
        if(side.w&&desk_clip_visible(side)){
            unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
            desk_round(side,WINDOW);desk_outline(side,STROKE);
            if(start132_header(start132_page)>8){
                desk_text_scaled(side.x+15,side.y+14,side.w-30,heading,LIGHT,19,true,false);
                desk_fill(side.x+12,side.y+40,side.w-24,1,STROKE);
            }
            for(unsigned i=0;i<n;++i){
                const struct start132_item *item=&items[i];struct desk_box b=start132_side_row(start132_page,i);
                bool enabled=item->action!=SM_UNAVAILABLE&&(item->action!=SM_OFF||s132_power_available());
                if(enabled&&(contains(b,mx,my)||(start132_keyboard_focus&&start132_selection==(int)i))){desk_round(b,STY_THEME_BUTTON);desk_fill(b.x,b.y+5,3,b.h-10,GOLD);}
                start132_mini(b.x+12,b.y+8,item->glyph,enabled?LIGHT:MUTED);
                const char *label=item->action==SM_LANGUAGE?(russian?"Язык ввода: RU / EN":"Язык ввода: EN / RU"):item->label;
                bool removable=start132_removable(i);
                desk_text_scaled(b.x+50,b.y+11,b.w-(removable?100:62),label,enabled?LIGHT:MUTED,18,false,false);
                if(removable){struct desk_box r=start132_remove_button(i);desk_round(r,STY_THEME_BUTTON);
                    desk_line(r.x+10,r.y+10,r.x+20,r.y+20,MUTED);desk_line(r.x+20,r.y+10,r.x+10,r.y+20,MUTED);}

            }
        }
#if defined(STYLEOS_OWNED_SHELL_865)
        if(start132_context_index>=0&&desk_clip_visible(start132_context_box)){
            unsigned i=(unsigned)start132_context_index;
            const char *labels[]={"Открыть","Капсула","Удалить"};
            desk_round(start132_context_box,WINDOW);desk_outline(start132_context_box,STROKE);
            for(unsigned j=0;j<3;j++){
                struct desk_box b=start132_context_row(j);bool enabled=j!=2||start132_removable(i);
                if(enabled&&(contains(b,mx,my)||start132_context_selection==(int)j))desk_round(b,STY_THEME_BUTTON);
                desk_text_scaled(b.x+12,b.y+8,b.w-24,labels[j],!enabled?MUTED:j==1?GOLD:LIGHT,16,false,false);
            }
        }
#endif
    }
}
