/* Independent, disposable acceptance app. Its unsaved draft is represented
 * by a visible colour; no filesystem saves or privileged code. */
#include <styleos/space_v1.h>
static uint8_t input[STY_INPUT_BYTES];
static struct sty_space_info info;
static struct sty_space_transfer transfer;
static struct sty_rect frame={0,0,640,400,0x2579a1};
static uint32_t draft,received;
static bool decline;
static uint32_t colour(uint32_t state){return state==1?0x426e31:state==2?0x5d359a:0x2579a1;}
static bool render(void){frame.rgb=colour(draft);return sty_window_frame(0,&frame,1)==STY_OK;}
static void service_state(void){
 struct sty_reply r=sty_space_query(&info);
 if(r.status!=STY_SPACE_OK||!sty_space_info_valid(&info))return;
 if(info.mode==STY_SPACE_CAPTURE){
  if(decline){(void)sty_space_reply(info.request,false);return;}
  transfer=(struct sty_space_transfer){STY_SPACE_VERSION,sty_space_portable_schema(1),(uintptr_t)&draft,sizeof draft};
  (void)sty_space_transfer(STY_SPACE_SUBMIT,info.request,&transfer);return;
 }
 if(info.schema!=sty_space_portable_schema(1)||info.bytes!=sizeof received){(void)sty_space_reply(info.request,false);return;}
 transfer=(struct sty_space_transfer){STY_SPACE_VERSION,0,(uintptr_t)&received,sizeof received};
 r=sty_space_transfer(STY_SPACE_READ,info.request,&transfer);
 if(r.status!=STY_SPACE_OK||r.value!=sizeof received||received>2){(void)sty_space_reply(info.request,false);return;}
 draft=received;bool shown=render();(void)sty_space_reply(info.request,shown);
}
void explorer_main(void){
 (void)render();
 for(;;){
  service_state();
  struct sty_event e;
  if(sty_window_input(0,input,sizeof input)==STY_OK&&sty_decode_event(input,sizeof input,&e)&&e.kind==STY_KEY&&e.down){
   if(e.code==0x3e&&e.modifiers==STY_MOD_ALT){
    struct sty_reply close=sty_close_query();
    if(close.status==STY_CLOSE_OK)(void)sty_close_reply(close.value,STY_CLOSE_SAVED);
    return;
   }
   if(!e.modifiers){
    if(e.code==0x1e)draft=1;else if(e.code==0x30)draft=2;
    else if(e.code==0x20)decline=true;else if(e.code==0x13)decline=false;else continue;
    (void)render();
   }
  }
  (void)sty_yield();
 }
}
