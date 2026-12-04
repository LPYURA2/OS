/* Native Start menu. Included by desktop_shell.c and the host render/input test. */
enum start132_page { START132_NONE, START132_PROFILE, START132_SETTINGS,
 START132_MANAGE, START132_APPS, START132_POWER, START132_PERSONAL };
static enum start132_page start132_page;
static int start132_selection=-1;
static bool start132_keyboard_focus;
static bool start132_key(unsigned key,unsigned mods);
enum start132_action { SM_NONE, SM_EXPLORER, SM_TASKS, SM_ABOUT, SM_EDITOR,
 SM_NOTES, SM_LOCK, SM_SWITCH, SM_LOGOUT, SM_RESTART, SM_OFF, SM_LANGUAGE, SM_PERSONAL, SM_APP_NEXT, SM_APP_PREVIOUS, SM_APP_LAUNCH, SM_UNAVAILABLE };
struct start132_item { const char *label; unsigned glyph; enum start132_action action; enum start132_page page; };
static const struct start132_item start132_main[]={
 {"Профиль",DESK_INFO,SM_NONE,START132_PROFILE},
 {"Проводник",DESK_APP_EXPLORER,SM_EXPLORER,START132_NONE},
 {"Параметры",DESK_APP_SETTINGS,SM_NONE,START132_SETTINGS},
 {"Панель процессов",DESK_APP_PROCESSES,SM_TASKS,START132_NONE},
 {"Управление",DESK_TASK,SM_NONE,START132_MANAGE},
 {"Все приложения",DESK_APP_DOCUMENTS,SM_NONE,START132_APPS},
 {"Питание",DESK_POWER,SM_NONE,START132_POWER}};
static const struct start132_item start132_profile[]={
 {"Настройки пользователя",DESK_APP_SETTINGS,SM_PERSONAL,START132_NONE},
 {"Смена пользователя",DESK_INFO,SM_SWITCH,START132_NONE},
 {"Завершение сеанса",DESK_POWER,SM_LOGOUT,START132_NONE},
 {"Заблокировать",DESK_INFO,SM_LOCK,START132_NONE}};
static const struct start132_item start132_settings[]={
 {"Язык ввода",DESK_APP_SETTINGS,SM_LANGUAGE,START132_NONE},
 {"О системе",DESK_INFO,SM_ABOUT,START132_NONE}};
static const struct start132_item start132_manage[]={
 {"Панель процессов",DESK_APP_PROCESSES,SM_TASKS,START132_NONE},
 {"О системе",DESK_INFO,SM_ABOUT,START132_NONE}};
static const struct start132_item start132_builtin[]={
 {"Проводник",DESK_APP_EXPLORER,SM_EXPLORER,START132_NONE},
 {"Текстовый редактор",DESK_APP_EDITOR,SM_EDITOR,START132_NONE},
 {"Заметки",DESK_APP_NOTES,SM_NOTES,START132_NONE},
 {"Панель процессов",DESK_APP_PROCESSES,SM_TASKS,START132_NONE}};
#include <styleos/start_apps_132.h>
/* The page is a transfer buffer, never a limit on the installed population. */
enum { START132_APP_PAGE=4 };
static struct start132_item start132_apps[START132_APP_PAGE+2];
static struct start132_app start132_installed[START132_APP_PAGE];
static unsigned start132_apps_count;
static size_t start132_apps_offset;
static void start132_apps_clear(void){
 for(unsigned i=0;i<START132_APP_PAGE;++i)start132_installed[i]=(struct start132_app){0};
 for(unsigned i=0;i<START132_APP_PAGE+2;++i)start132_apps[i]=(struct start132_item){0};
 start132_apps_count=0;start132_apps_offset=0;
}
static void start132_apps_refresh(size_t offset){
 start132_apps_clear();size_t count=0;bool more=false;start132_apps_offset=offset;
 if(!offset){
  for(unsigned i=0;i<sizeof start132_builtin/sizeof *start132_builtin;i++)start132_apps[start132_apps_count++]=start132_builtin[i];
  if(!s132_start_apps_page(0,start132_installed,1,&count,&more))start132_apps[start132_apps_count++]=(struct start132_item){"Каталог недоступен",DESK_INFO,SM_UNAVAILABLE,START132_NONE};
  else if(count)start132_apps[start132_apps_count++]=(struct start132_item){"Другие приложения",DESK_APP_DOCUMENTS,SM_APP_NEXT,START132_NONE};
 }else{
  if(s132_start_apps_page(offset-START132_APP_PAGE,start132_installed,START132_APP_PAGE,&count,&more)){
   for(size_t i=0;i<count;i++)start132_apps[start132_apps_count++]=(struct start132_item){start132_installed[i].title,DESK_APP_DOCUMENTS,SM_APP_LAUNCH,START132_NONE};
  }else {more=false;start132_apps[start132_apps_count++]=(struct start132_item){"Каталог недоступен",DESK_INFO,SM_UNAVAILABLE,START132_NONE};}
  start132_apps[start132_apps_count++]=(struct start132_item){"Назад",DESK_FOLDER,SM_APP_PREVIOUS,START132_NONE};
  if(more&&offset<=SIZE_MAX-START132_APP_PAGE)start132_apps[start132_apps_count++]=(struct start132_item){"Далее",DESK_APP_DOCUMENTS,SM_APP_NEXT,START132_NONE};
 }
}
static const struct start132_item start132_power[]={
 {"Перезагрузка",DESK_RESTART,SM_RESTART,START132_NONE},
 {"Выключение",DESK_POWER,SM_OFF,START132_NONE}};
static const struct start132_item start132_personal[]={
 {"Язык ввода",DESK_APP_SETTINGS,SM_LANGUAGE,START132_NONE}};
static const struct start132_item *start132_items(enum start132_page page,unsigned *n,const char **heading){
 #define MENU132_CASE(p,items,title) case p:*n=sizeof(items)/sizeof(*(items));*heading=title;return items
 switch(page){
 MENU132_CASE(START132_PROFILE,start132_profile,"Профиль");
 MENU132_CASE(START132_SETTINGS,start132_settings,"Параметры");
 MENU132_CASE(START132_MANAGE,start132_manage,"Управление");
 case START132_APPS:*n=start132_apps_count;*heading="Приложения";return start132_apps;
 MENU132_CASE(START132_POWER,start132_power,"Питание");
 MENU132_CASE(START132_PERSONAL,start132_personal,"Настройки пользователя");
 default:*n=0;*heading="";return 0;
 }
 #undef MENU132_CASE
}
static struct desk_box start132_row(unsigned i){
 struct desk_box m=menu_box();
 return (struct desk_box){m.x+8,m.y+8+(i?58+(int)(i-1)*40:0),m.w-16,i?40:54};
}
static struct desk_box start132_side(enum start132_page page){
 unsigned n;const char *heading; (void)start132_items(page,&n,&heading);
 if(!n)return (struct desk_box){0};
 unsigned anchor=page==START132_POWER?6:page==START132_APPS?5:page==START132_MANAGE?4:page==START132_SETTINGS?2:0;
 struct desk_box m=menu_box(),a=start132_row(anchor);
 int h=48+(int)n*42+8;
 return (struct desk_box){m.x+m.w+4,clamp(a.y-8,8,panel_box().y-8-h),310,h};
}
static struct desk_box start132_side_row(enum start132_page page,unsigned i){
 struct desk_box b=start132_side(page);return (struct desk_box){b.x+8,b.y+48+(int)i*42,b.w-16,40};
}
static void start132_reset(void){start132_apps_clear();start132_page=START132_NONE;start132_selection=-1;start132_keyboard_focus=false;}
static void start132_open(enum start132_page page){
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
 default:break;
 }
}
static void start132_activate(const struct start132_item *item);
static bool start132_click(int x,int y){
 unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
 for(unsigned i=0;i<n;++i)if(contains(start132_side_row(start132_page,i),x,y)){start132_activate(&items[i]);return true;}
 if(contains(start132_side(start132_page),x,y))return true;
 for(unsigned i=0;i<sizeof start132_main/sizeof *start132_main;++i)if(contains(start132_row(i),x,y)){start132_activate(&start132_main[i]);return true;}
 if(contains(menu_box(),x,y))return true;
 menu=false;start132_reset();shell_refreshed=true;return true; /* no click-through */
}
static void shell_reboot_request(void);
static void start132_activate(const struct start132_item *item){
 if(item->page!=START132_NONE){start132_open(start132_page==item->page?START132_NONE:item->page);return;}
 if(item->action==SM_PERSONAL){start132_open(START132_PERSONAL);return;}
 if(item->action==SM_UNAVAILABLE)return;
 if(item->action==SM_APP_NEXT||item->action==SM_APP_PREVIOUS){
  if(item->action==SM_APP_NEXT&&start132_apps_offset<=SIZE_MAX-START132_APP_PAGE)start132_apps_refresh(start132_apps_offset+START132_APP_PAGE);
  else if(item->action==SM_APP_PREVIOUS&&start132_apps_offset>=START132_APP_PAGE)start132_apps_refresh(start132_apps_offset-START132_APP_PAGE);
  start132_selection=-1;shell_refreshed=true;return;
 }
 if(item->action==SM_APP_LAUNCH){
  size_t i=(size_t)(item-start132_apps);
  if(i>=START132_APP_PAGE||!start132_apps_offset||!s132_start_app_launch(&start132_installed[i])){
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
 if(mods)return true;
 unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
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
                    desk_avatar_132((struct desk_box){b.x+12,b.y+7,40,40});
                    const char *name=s132_profile_name();
                    desk_text_scaled(b.x+65,b.y+7,b.w-92,name?name:"Профиль",LIGHT,19,true,false);
                    desk_text_scaled(b.x+65,b.y+29,b.w-92,"Локальный профиль",MUTED,14,false,false);
                    desk_fill(m.x+12,b.y+b.h+2,m.w-24,1,STROKE);
                }else{
                    desk_icon(b.x+14,b.y+8,24,item->glyph,LIGHT);
                    desk_text_scaled(b.x+54,b.y+11,b.w-79,item->label,LIGHT,18,false,false);
                }
                if(item->page!=START132_NONE){int x=b.x+b.w-15,y=b.y+b.h/2;desk_line(x-3,y-4,x+1,y,GOLD);desk_line(x+1,y,x-3,y+4,GOLD);}
            }
            if(session_notice132)desk_text_scaled(m.x+10,m.y+m.h-17,m.w-20,session_notice132,GOLD,12,false,false);
        }
        if(side.w&&desk_clip_visible(side)){
            unsigned n;const char *heading;const struct start132_item *items=start132_items(start132_page,&n,&heading);
            desk_round(side,WINDOW);desk_outline(side,STROKE);
            desk_text_scaled(side.x+15,side.y+14,side.w-30,heading,LIGHT,19,true,false);
            desk_fill(side.x+12,side.y+40,side.w-24,1,STROKE);
            for(unsigned i=0;i<n;++i){
                const struct start132_item *item=&items[i];struct desk_box b=start132_side_row(start132_page,i);
                bool enabled=item->action!=SM_UNAVAILABLE&&(item->action!=SM_OFF||s132_power_available());
                if(enabled&&(contains(b,mx,my)||(start132_keyboard_focus&&start132_selection==(int)i))){desk_round(b,STY_THEME_BUTTON);desk_fill(b.x,b.y+5,3,b.h-10,GOLD);}
                desk_icon(b.x+12,b.y+8,24,item->glyph,enabled?LIGHT:MUTED);
                const char *label=item->action==SM_LANGUAGE?(russian?"Язык ввода: RU / EN":"Язык ввода: EN / RU"):item->label;
                desk_text_scaled(b.x+50,b.y+11,b.w-62,label,enabled?LIGHT:MUTED,18,false,false);
            }
        }
    }
}
