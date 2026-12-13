/* Independent, disposable acceptance app. Its unsaved draft is represented
 * by a visible colour; no filesystem saves or privileged code. */
#include <styleos/space_v1.h>
#ifdef SPACE133_REQUIRED_PROTECTED
#include <styleos/capsule_v1.h>
#endif
static uint8_t input[STY_INPUT_BYTES];
static struct sty_space_info info;
static struct sty_space_transfer transfer;
static struct sty_rect frame={0,0,640,400,0x2579a1};
static uint32_t draft,received;
#ifdef SPACE133_REQUIRED_PROJECT
/* The dependency variant uses STYREF03 with one exact additional
 * package and a scoped ordinary file; the baseline stays STYREF01. */
#ifdef SPACE133_REQUIRED_DEPENDENCY
#include "space133_dependency.h"
static uint8_t portable_state[]={'S','T','Y','R','E','F','0','3',1,0,0,0,1,0,0,0,
 SPACE133_DEPENDENCY_BYTES,0,0,0,0,17,0,0,0,15,0,
 '0','0','0','-','p','r','o','j','e','c','t','.','t','x','t',0,0,0,0};
#elif defined(SPACE133_REQUIRED_PROTECTED)
static uint8_t portable_state[]={'S','T','Y','R','E','F','0','2',3,0,0,0,
 0,0,0,0,17,0,0,0,15,0,'0','0','0','-','p','r','o','j','e','c','t','.','t','x','t',
 1,0,0,0,7,0,0,0,5,0,'p','r','e','f','s',
 2,0,0,0,8,0,0,0,6,0,'a','c','t','i','v','e',0,0,0,0};
#else
static uint8_t portable_state[]={'S','T','Y','R','E','F','0','1',1,0,0,0,17,0,0,0,15,0,
 '0','0','0','-','p','r','o','j','e','c','t','.','t','x','t',0,0,0,0};
#endif
static uint8_t portable_received[sizeof portable_state];
#endif
static bool decline;
static uint32_t colour(uint32_t state){return state==1?0x426e31:state==2?0x5d359a:0x2579a1;}
static bool render(void){frame.rgb=colour(draft);return sty_window_frame(0,&frame,1)==STY_OK;}
#ifdef SPACE133_REQUIRED_PROTECTED
/* Exercise the real asynchronous protected-file ABI from the restored owner.
 * All spans are private static DATA; approval belongs to the system UI. */
static char prefs_path[]="prefs",active_path[]="active";
static const char prefs_expected[]="Portable preferences: emerald\n",active_expected[]="Portable active document\n";
static struct sty_capsule_request cap_request;
static struct {struct sty_capsule_receipt receipt;uint8_t data[64];} cap_output;
static uint64_t cap_pending;
static bool cap_settings;
static void cap_frame(uint32_t rgb){frame.rgb=rgb;(void)sty_window_frame(0,&frame,1);}
static void cap_start(bool settings){
 if(cap_pending)return;
 cap_settings=settings;
 char *path=settings?prefs_path:active_path;
 cap_request=(struct sty_capsule_request){.version=STY_CAPSULE_VERSION,
  .area=settings?STY_CAPSULE_SETTINGS:STY_CAPSULE_DATA,.path=(uintptr_t)path,
  .path_bytes=settings?sizeof prefs_path-1:sizeof active_path-1,.bytes=sizeof cap_output.data};
 for(size_t i=0;i<sizeof cap_output;i++)((uint8_t*)&cap_output)[i]=0xa5;
 struct sty_reply r=sty_capsule_submit(STY_CAPSULE_READ,&cap_request);
 if(r.status==STY_CAP_OK&&r.value)cap_pending=r.value;
 else cap_frame(0xbb2222);
}
static void cap_service(void){
 if(!cap_pending)return;
 struct sty_reply r=sty_capsule_take(cap_pending,&cap_output,sizeof cap_output);
 if(r.status==STY_CAP_BUSY)return;
 cap_pending=0;
 if(r.status!=STY_CAP_OK){cap_frame(0xbb2222);return;}
 const struct sty_capsule_receipt *p=&cap_output.receipt;
 const char *expected=cap_settings?prefs_expected:active_expected;
 size_t n=cap_settings?sizeof prefs_expected-1:sizeof active_expected-1;
 bool cancelled=p->status==STY_CAP_CANCELLED;
 size_t copied=cancelled?0:n;
 bool ok=(cancelled||p->status==STY_CAP_OK)&&p->copied==copied&&r.value==sizeof *p+copied;
 if(!cancelled)ok=ok&&p->id&&p->revision&&p->bytes==n;
 for(size_t i=0;i<copied;i++)if(cap_output.data[i]!=(uint8_t)expected[i])ok=false;
 for(size_t i=copied;i<sizeof cap_output.data;i++)if(cap_output.data[i]!=0xa5)ok=false;
 cap_frame(!ok?0xbb2222:cancelled?0x367aa2:cap_settings?0x57b675:0x75b675);
}
#endif
static void service_state(void){
 struct sty_reply r=sty_space_query(&info);
 if(r.status!=STY_SPACE_OK||!sty_space_info_valid(&info))return;
 if(info.mode==STY_SPACE_CAPTURE){
  if(decline){(void)sty_space_reply(info.request,false);return;}
#ifdef SPACE133_REQUIRED_PROJECT
  for(unsigned i=0;i<4;i++)portable_state[sizeof portable_state-4+i]=(uint8_t)(draft>>(8*i));
  transfer=(struct sty_space_transfer){STY_SPACE_VERSION,sty_space_portable_refs_schema(1),(uintptr_t)portable_state,sizeof portable_state};
#else
  transfer=(struct sty_space_transfer){STY_SPACE_VERSION,sty_space_portable_schema(1),(uintptr_t)&draft,sizeof draft};
#endif
  (void)sty_space_transfer(STY_SPACE_SUBMIT,info.request,&transfer);return;
 }
#ifdef SPACE133_REQUIRED_PROJECT
 if(info.schema!=sty_space_portable_refs_schema(1)||info.bytes!=sizeof portable_received){(void)sty_space_reply(info.request,false);return;}
 transfer=(struct sty_space_transfer){STY_SPACE_VERSION,0,(uintptr_t)portable_received,sizeof portable_received};
 r=sty_space_transfer(STY_SPACE_READ,info.request,&transfer);
 if(r.status!=STY_SPACE_OK||r.value!=sizeof portable_received){(void)sty_space_reply(info.request,false);return;}
 for(size_t i=0;i<sizeof portable_state-4;i++)if(portable_received[i]!=portable_state[i]){(void)sty_space_reply(info.request,false);return;}
 received=0;for(unsigned i=0;i<4;i++)received|=(uint32_t)portable_received[sizeof portable_received-4+i]<<(8*i);
 if(received>2){(void)sty_space_reply(info.request,false);return;}
#else
 if(info.schema!=sty_space_portable_schema(1)||info.bytes!=sizeof received){(void)sty_space_reply(info.request,false);return;}
 transfer=(struct sty_space_transfer){STY_SPACE_VERSION,0,(uintptr_t)&received,sizeof received};
 r=sty_space_transfer(STY_SPACE_READ,info.request,&transfer);
 if(r.status!=STY_SPACE_OK||r.value!=sizeof received||received>2){(void)sty_space_reply(info.request,false);return;}
#endif
 draft=received;bool shown=render();(void)sty_space_reply(info.request,shown);
}
void explorer_main(void){
 (void)render();
 for(;;){
  service_state();
#ifdef SPACE133_REQUIRED_PROTECTED
  cap_service();
#endif
  struct sty_event e;
  if(sty_window_input(0,input,sizeof input)==STY_OK&&sty_decode_event(input,sizeof input,&e)&&e.kind==STY_KEY&&e.down){
   if(e.code==0x3e&&e.modifiers==STY_MOD_ALT){
    struct sty_reply close=sty_close_query();
    if(close.status==STY_CLOSE_OK)(void)sty_close_reply(close.value,STY_CLOSE_SAVED);
    return;
   }
   if(!e.modifiers){
#ifdef SPACE133_REQUIRED_PROTECTED
    if(e.code==0x2e||e.code==0x2f){cap_start(e.code==0x2e);continue;}
#endif
    if(e.code==0x1e)draft=1;else if(e.code==0x30)draft=2;
    else if(e.code==0x20)decline=true;else if(e.code==0x13)decline=false;else continue;
    (void)render();
   }
  }
  (void)sty_yield();
 }
}
