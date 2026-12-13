/* Style Space uses the same modal presentation and input ownership as
 * Capsule. The first provider covers live native Explorer windows. */
static bool space133_catalog,space133_more,space133_closing_result,space133_saving_result,space133_background_result;
static bool space133_quick,space133_context,space133_context_presented,space133_saved_menu;
static struct desk_box space133_saved_menu_box;
static struct desk_box space133_context_box;
static size_t space133_saved_count,space133_saved_choice;
static struct s133_space_saved space133_saved_rows[5];
static bool space133_visible,space133_result,space133_presented,space133_mouse_capture,space133_waiting;
static enum po64_status space133_status;
static size_t space133_first,space133_total,space133_selected,space133_name_bytes;
static char space133_name[SD64_NAME+1];
static struct s133_space_row space133_rows[5];
static struct desk_box space133_box(void){int w=width>650?620:width-24;return (struct desk_box){(width-w)/2,(work_area().h-438)/2,w,438};}
static bool space133_fits(void){return width>=620&&work_area().h>=450;}
static struct desk_box space133_row(unsigned i){struct desk_box b=space133_box();return (struct desk_box){b.x+20,b.y+82+(int)i*40,b.w-40,36};}
static struct desk_box space133_button(unsigned i){struct desk_box b=space133_box();return (struct desk_box){b.x+20+(int)i*(b.w-40)/4,b.y+b.h-48,(b.w-56)/4,34};}
static void space133_quick_reset(void){
 if(space133_quick){s133_space_cancel();shell_refreshed=true;}
 space133_quick=space133_context=space133_context_presented=false;
}
static void space133_close(void){space133_saved_menu=false;space133_quick_reset();if(space133_visible){s133_space_cancel();space133_visible=false;space133_waiting=false;space133_presented=false;space133_name_bytes=0;space133_name[0]=0;shell_refreshed=true;}}
static void space133_refresh(void){
 if(!space133_visible||space133_result)return;
 if(!s133_space_page(space133_first,space133_rows,5,&space133_total,&space133_selected)){space133_close();return;}
 space133_presented=false;shell_refreshed=true;
}
static bool space133_available(void){return space133_fits()&&!space133_visible&&!ce133_ui.token&&!drop_picker_id&&!tea133_modal&&!tea133_waiting&&!update_visible&&!close133_waiting&&!session_action132&&!native_input.capture;}
static bool space133_enter_create(void){
 space133_visible=true;space133_catalog=false;space133_result=false;space133_first=space133_total=space133_selected=space133_name_bytes=0;space133_name[0]=0;space133_status=PO64_OK;
 native_drag_cancel();space133_refresh();return space133_visible;
}
static bool space133_open(void){
 if(!space133_available())return false;
 space133_quick_reset();if(!s133_space_begin())return false;
 return space133_enter_create();
}
/* Ctrl-click never activates/minimizes a task. Keep the existing selection
 * and use the exact same backend when entering the regular create wizard. */
static bool space133_quick_toggle(const struct nwc_task *t){
 if(!space133_available())return false;
 if(space133_quick&&!s133_space_quick_live())space133_quick_reset();
 if(!space133_quick){if(!s133_space_begin())return false;space133_quick=true;}
 space133_context=space133_context_presented=false;
 enum po64_status rc=s133_space_task_toggle(t);
 if(!s133_space_quick_live())space133_quick_reset();
 shell_refreshed=true;return rc==PO64_OK;
}
static bool space133_quick_context(const struct nwc_task *t,int x){
 if(!space133_quick||!space133_available()||!s133_space_quick_live()||!s133_space_task_selected(t))return false;
 const int w=310;if(x>width-w-8)x=width-w-8;if(x<8)x=8;
 space133_context_box=(struct desk_box){x,work_area().h-46,w,40};
 space133_context=true;space133_context_presented=false;shell_refreshed=true;return true;
}
static bool space133_quick_click(int x,int y){
 if(!space133_context)return false;
 if(!space133_context_presented||!contains(space133_context_box,x,y)||!space133_available()||!s133_space_quick_live()){
  space133_quick_reset();return true;
 }
 space133_quick=space133_context=space133_context_presented=false;
 if(!space133_enter_create())s133_space_cancel();
 return true;
}
static void space133_quick_draw(void){
 if(space133_context){desk_round(space133_context_box,CE133_SURFACE);desk_outline(space133_context_box,CE133_ACCENT);
 desk_text_scaled(space133_context_box.x+12,space133_context_box.y+10,space133_context_box.w-24,"Создать рабочее пространство",CE133_TEXT,15,false,false);}
}
static void space133_saved_refresh(void){
 space133_saved_menu=false;space133_saved_choice=SIZE_MAX;space133_presented=false;space133_saved_count=0;space133_more=false;
 space133_status=s133_space_saved_page(space133_first,space133_saved_rows,5,&space133_saved_count,&space133_more);
 if(space133_status!=PO64_OK)space133_result=true;
 shell_refreshed=true;
}
static bool space133_open_saved(void){
 if(!space133_fits()||space133_visible||ce133_ui.token||drop_picker_id||tea133_modal||tea133_waiting||update_visible||close133_waiting||session_action132||native_input.capture)return false;
 space133_quick_reset();s133_space_cancel();space133_visible=true;space133_catalog=true;space133_result=false;space133_closing_result=space133_saving_result=space133_background_result=false;space133_first=0;
 native_drag_cancel();space133_saved_refresh();return true;
}
static void space133_restore(void){
 if(!space133_visible||!space133_catalog||space133_result||!space133_presented||space133_saved_choice>=space133_saved_count)return;
 uint32_t focus=0;space133_status=s133_space_restore(space133_saved_choice,&focus);
 if(s133_space_restore_pending()){space133_waiting=true;space133_presented=false;shell_refreshed=true;return;}
 if(space133_status==PO64_OK&&focus)native_input.focus=native_input.raised=focus;
 s133_space_cancel();space133_result=true;space133_presented=false;shell_refreshed=true;
}
static void space133_tick(void){
 if(!space133_waiting)return;
 uint32_t focus=0;enum po64_status rc=s133_space_capture_pending()?s133_space_capture_poll():s133_space_restore_poll(&focus);
 if(rc==PO64_BUSY&&(s133_space_restore_pending()||s133_space_capture_pending()))return;
 space133_waiting=false;space133_status=rc;
 if(rc==PO64_OK&&focus)native_input.focus=native_input.raised=focus;
 s133_space_cancel();space133_result=true;space133_presented=false;shell_refreshed=true;
}
static void space133_save(void){
 if(!space133_visible||space133_result||!space133_presented||!space133_name_bytes||!space133_selected)return;
 space133_status=s133_space_save((const uint8_t *)space133_name,space133_name_bytes,native_input.raised,native_input.focus);
 if(s133_space_capture_pending()){space133_waiting=true;space133_presented=false;shell_refreshed=true;return;}
 s133_space_cancel();space133_result=true;space133_presented=false;shell_refreshed=true;
}
static void space133_save_current(bool close){
 if(!space133_visible||!space133_catalog||space133_result||!space133_presented||space133_saved_choice>=space133_saved_count)return;
 const struct s133_space_saved *v=&space133_saved_rows[space133_saved_choice];if(!v->active||v->closing)return;
 space133_status=close?s133_space_save_close(space133_saved_choice,native_input.raised,native_input.focus):s133_space_save_current(space133_saved_choice,native_input.raised,native_input.focus);
 space133_closing_result=close;space133_saving_result=!close;
 if(s133_space_capture_pending()){space133_waiting=true;space133_presented=false;shell_refreshed=true;return;}
 s133_space_cancel();space133_result=true;space133_presented=false;shell_refreshed=true;
}
static void space133_background(void){
 if(!space133_visible||!space133_catalog||space133_result||!space133_presented||space133_saved_choice>=space133_saved_count)return;
 const struct s133_space_saved *v=&space133_saved_rows[space133_saved_choice];if(!v->active||v->closing||v->background)return;
 space133_status=s133_space_background(space133_saved_choice,&native_input.focus,&native_input.raised);
 s133_space_cancel();space133_background_result=true;space133_result=true;space133_presented=false;shell_refreshed=true;
}
static struct desk_box space133_background_button(void){struct desk_box b=space133_box();return (struct desk_box){b.x+20,b.y+302,b.w-40,32};}
static struct desk_box space133_save_button(void){struct desk_box b=space133_box();return (struct desk_box){b.x+20,b.y+340,(b.w-48)/2,34};}
static struct desk_box space133_close_button(void){struct desk_box b=space133_box();return (struct desk_box){b.x+28+(b.w-48)/2,b.y+340,(b.w-48)/2,34};}
static void space133_action(unsigned i){
 if(i==0){space133_close();return;}
 if(space133_result||space133_waiting)return;
 if(space133_catalog){
  if(i==1&&space133_first>=5){space133_first-=5;space133_saved_refresh();}
  else if(i==2&&space133_more&&space133_first<=SIZE_MAX-5){space133_first+=5;space133_saved_refresh();}
  else if(i==3)space133_restore();
  return;
 }
 if(i==1&&space133_first>=5){space133_first-=5;space133_refresh();}
 else if(i==2&&space133_first<space133_total&&space133_total-space133_first>5){space133_first+=5;space133_refresh();}
 else if(i==3)space133_save();
}
static void space133_capsule(void){
 if(!space133_visible||!space133_catalog||space133_result||!space133_presented||space133_saved_choice>=space133_saved_count)return;
 space133_status=ce133_fits()?s133_export_ui_begin_space(space133_saved_choice):PO64_DENIED;
 space133_saved_menu=false;
 if(space133_status==PO64_OK){space133_close();ce133_sync();return;}
 /* No empty or partial capsule is offered if any provider is unsupported. */
 space133_presented=false;shell_refreshed=true;
}
static void space133_secondary(int x,int y){
 if(!space133_visible||!space133_catalog||space133_result||space133_waiting||!space133_presented)return;
 space133_saved_menu=false;
 for(unsigned i=0;i<space133_saved_count;i++)if(contains(space133_row(i),x,y)){
  space133_saved_choice=i;struct desk_box b=space133_box();int w=220;
  if(x>b.x+b.w-w-8)x=b.x+b.w-w-8;
  if(y>b.y+b.h-48)y=b.y+b.h-48;
  space133_saved_menu_box=(struct desk_box){x,y,w,40};
  space133_saved_menu=true;space133_status=PO64_OK;break;
 }
 space133_presented=false;shell_refreshed=true;
}
static void space133_draw(void){
 if(!space133_visible)return;
 struct desk_box b=space133_box();desk_round(b,CE133_SURFACE);desk_outline(b,CE133_ACCENT);
 int x=b.x+20,w=b.w-40;
 desk_text_scaled(x,b.y+16,w,"Рабочие пространства",CE133_ACCENT,16,true,false);
 if(space133_waiting){
  desk_text_scaled(x,b.y+82,w,s133_space_capture_pending()?"Сохранение пространства":"Восстановление пространства",CE133_TEXT,20,true,false);
  desk_text_scaled(x,b.y+126,w,"Ожидание ответа приложений",CE133_MUTED,16,false,false);
  ce133_button_draw(space133_button(0),"Отмена",true);return;
 }
 if(space133_result){
  const char *msg=space133_catalog&&space133_background_result?(space133_status==PO64_OK?"Окна пространства свёрнуты":space133_status==PO64_UNCERTAIN?"Результат не подтверждён":"Сворачивание не выполнено"):space133_catalog&&space133_closing_result?(space133_status==PO64_OK?"Запрошено закрытие окон":space133_status==PO64_UNCERTAIN?"Закрытие не подтверждено":"Операция не завершена"):space133_catalog&&space133_saving_result?(space133_status==PO64_OK?"Рабочее пространство сохранено":space133_status==PO64_UNCERTAIN?"Результат не подтверждён":"Сохранение не выполнено"):space133_catalog?(space133_status==PO64_OK?"Рабочее пространство открыто":space133_status==PO64_UNCERTAIN?"Результат не подтверждён":"Открытие недоступно"):space133_status==PO64_OK?"Рабочее пространство сохранено":space133_status==PO64_UNCERTAIN?"Результат не подтверждён":space133_status==PO64_DENIED?"Имя занято или доступ запрещён":"Сохранение не выполнено";
  desk_text_scaled(x,b.y+82,w,msg,CE133_TEXT,20,true,false);
  desk_text_scaled(x,b.y+126,w,space133_catalog&&space133_closing_result?"Дождитесь обычного завершения выбранных окон.":space133_catalog&&!space133_saving_result?"Остальные приложения не закрывались.":"Открытые приложения не закрывались.",CE133_MUTED,16,false,false);
  ce133_button_draw(space133_button(0),"Закрыть",true);return;
 }
 if(space133_catalog){
  desk_text_scaled(x,b.y+45,w,"Сохранённые пространства",CE133_TEXT,18,true,false);
  if(!space133_saved_count)desk_text_scaled(x,b.y+98,w,"Нет сохранённых пространств",CE133_MUTED,16,false,false);
  for(unsigned i=0;i<space133_saved_count;i++){
   struct desk_box r=space133_row(i);bool selected=i==space133_saved_choice;
   desk_round(r,selected?CE133_ACCENT:CE133_ROW);
   desk_text_scaled(r.x+12,r.y+9,r.w-154,space133_saved_rows[i].name,selected?CE133_ON_ACCENT:CE133_TEXT,16,false,false);
   desk_text_scaled(r.x+r.w-138,r.y+10,126,space133_saved_rows[i].closing?"Закрывается":space133_saved_rows[i].background?"В фоне":space133_saved_rows[i].active?"Открыто":"Сохранено",selected?CE133_ON_ACCENT:CE133_MUTED,13,false,false);
  }
  if(space133_saved_choice<space133_saved_count&&space133_saved_rows[space133_saved_choice].active&&!space133_saved_rows[space133_saved_choice].closing&&!space133_saved_rows[space133_saved_choice].background)ce133_button_draw(space133_background_button(),"Свернуть пространство",false);
  else desk_text_scaled(x,b.y+310,w,"Открытое пространство активируется без дублирования.",CE133_MUTED,14,false,false);
  if(space133_saved_choice<space133_saved_count&&space133_saved_rows[space133_saved_choice].active&&!space133_saved_rows[space133_saved_choice].closing){ce133_button_draw(space133_save_button(),"Сохранить",true);ce133_button_draw(space133_close_button(),"Сохранить и закрыть",true);}
  ce133_button_draw(space133_button(0),"Закрыть",false);ce133_button_draw(space133_button(1),"Назад",false);ce133_button_draw(space133_button(2),"Далее",false);ce133_button_draw(space133_button(3),"Открыть",space133_saved_choice<space133_saved_count);
  if(space133_status!=PO64_OK)desk_text_scaled(x,b.y+64,w,"Экспорт недоступен: сохраните пространство или проверьте поддержку приложений.",CE133_ACCENT,12,false,false);
  if(space133_saved_menu){desk_round(space133_saved_menu_box,CE133_SURFACE);desk_outline(space133_saved_menu_box,CE133_ACCENT);desk_text_scaled(space133_saved_menu_box.x+12,space133_saved_menu_box.y+10,space133_saved_menu_box.w-24,"Капсула",CE133_TEXT,15,false,false);}
  return;
 }
 char num[24];process_decimal(num,space133_selected);
 desk_text_scaled(x,b.y+45,w-100,"Выберите окна",CE133_TEXT,18,true,false);
 desk_text_scaled(b.x+b.w-100,b.y+45,80,num,CE133_ACCENT,18,true,false);
 if(!space133_total)desk_text_scaled(x,b.y+98,w,"Нет открытых нативных окон",CE133_MUTED,16,false,false);
 for(unsigned i=0;i<5&&space133_first+i<space133_total;i++){
  struct desk_box r=space133_row(i);const struct s133_space_row *v=&space133_rows[i];
  desk_round(r,v->selected?CE133_ACCENT:CE133_ROW);uint32_t color=v->selected?CE133_ON_ACCENT:v->supported?CE133_TEXT:CE133_MUTED;
  desk_text_scaled(r.x+8,r.y+9,24,v->selected?"+":"-",color,16,true,false);
  desk_text_scaled(r.x+35,r.y+9,r.w-178,v->title[0]?v->title:"Окно закрыто",color,16,false,false);
  char id[24];process_decimal(id,v->window);desk_text_scaled(r.x+r.w-138,r.y+9,54,id,color,12,false,false);
  desk_text_scaled(r.x+r.w-82,r.y+10,76,!v->supported?"Нет поддержки":v->cooperative?"По запросу":v->minimized?"Свёрнуто":"Открыто",color,11,false,false);
 }
 desk_text_scaled(x,b.y+287,w,"Название пространства (RU / EN)",CE133_MUTED,14,false,false);
 struct desk_box name={x,b.y+310,w,38};desk_round(name,CE133_ROW);desk_outline(name,CE133_ACCENT);
 desk_text_scaled(name.x+10,name.y+9,name.w-20,space133_name_bytes?space133_name:"Введите название",space133_name_bytes?CE133_TEXT:CE133_MUTED,17,false,false);
 if(space133_status!=PO64_OK)desk_text_scaled(x,b.y+353,w,"Выбор окна недоступен",CE133_ACCENT,12,false,false);
 ce133_button_draw(space133_button(0),"Отмена",false);ce133_button_draw(space133_button(1),"Назад",false);ce133_button_draw(space133_button(2),"Далее",false);ce133_button_draw(space133_button(3),"Создать",space133_name_bytes&&space133_selected);
}
static void space133_mouse(int x,int y){
 if(space133_saved_menu){if(contains(space133_saved_menu_box,x,y)&&space133_presented)space133_capsule();else{space133_saved_menu=false;space133_presented=false;shell_refreshed=true;}return;}
 for(unsigned i=0;i<4;i++)if(contains(space133_button(i),x,y)){space133_action(i);return;}
 if(space133_result||space133_waiting)return;
 if(space133_catalog){if(contains(space133_background_button(),x,y)){space133_background();return;}if(contains(space133_save_button(),x,y)){space133_save_current(false);return;}if(contains(space133_close_button(),x,y)){space133_save_current(true);return;}for(unsigned i=0;i<space133_saved_count;i++)if(contains(space133_row(i),x,y)){space133_saved_choice=i;space133_presented=false;shell_refreshed=true;return;}return;}
 for(unsigned i=0;i<5&&space133_first+i<space133_total;i++)if(contains(space133_row(i),x,y)){space133_status=s133_space_toggle(space133_first+i);space133_refresh();return;}
}
static bool space133_key(unsigned key,unsigned mods){
 if(!space133_visible){if(space133_quick&&key==1&&!mods){space133_quick_reset();return true;}return false;}
 if(mods==(DESK_CTRL|DESK_ALT)&&(key==0x26||key==0x10||key==0x1f)){space133_close();return false;}
 if(!mods&&key==1){if(space133_saved_menu){space133_saved_menu=false;space133_presented=false;shell_refreshed=true;}else space133_close();return true;}
 if(space133_saved_menu)return true;
 if(space133_waiting)return true;
 if(space133_result){if(!mods&&(key==0x1c||key==0x11c))space133_close();return true;}
 if(!mods&&(key==0x1c||key==0x11c)){if(space133_catalog)space133_restore();else space133_save();return true;}
 if(!mods&&key==0x149){space133_action(1);return true;}if(!mods&&key==0x151){space133_action(2);return true;}
 if(space133_catalog)return true;
 if(key==DESK_KEY_LANGUAGE||key==0x40)toggle_language();
 else if(mods==DESK_CTRL&&key==0x1e)space133_name_bytes=0;
 else if(!mods&&key==0x0e){if(space133_name_bytes){--space133_name_bytes;while(space133_name_bytes&&((uint8_t)space133_name[space133_name_bytes]&0xc0)==0x80)--space133_name_bytes;}}
 else if(!mods||mods==DESK_SHIFT){uint32_t cp=character(key,mods==DESK_SHIFT);if(cp>=32&&cp!=127&&cp!='/'&&cp!='\\'&&cp<0x800){
  size_t need=cp<0x80?1:2;if(need<=SD64_NAME-space133_name_bytes){if(need==2)space133_name[space133_name_bytes++]=(char)(0xc0|(cp>>6));space133_name[space133_name_bytes++]=(char)(need==1?cp:0x80|(cp&63));}}
 }
 space133_name[space133_name_bytes]=0;space133_presented=false;shell_refreshed=true;return true;
}
