/* Host application controller test. Transport mock only, never linked into package. */
#include <assert.h>
#include <string.h>
#include "../apps/explorer/explorer.c"
static unsigned op,dir,phase;
static uint64_t ordinal;
static unsigned catalog_mock;
static bool shift_folder,child_file,multi_mock,detached_mock,select_fail_mock,tree_mock,poll_mock,known_mock;
static unsigned places_calls,mock_slot;
static bool rebind_mock;
static uint64_t rebind_page_mount=2,rebind_places_mount=2,rebind_path_root=28;
/* Separate long-chain transport fixture; the real broker is tested against
 * actual StyleFS media in test_stylefs_paged_volume64.c. */
static bool deep_mock,deep_stale_once;
static unsigned path_mode;
static uint8_t last_path[STY_EX_PATH_BYTES];
static uint64_t mock_current(void){return deep_mock?dir+1:dir?2:1;}
static unsigned mock_total(void){return deep_mock?1:dir?(child_file?1:0):11;}
static void mock_proof(uint8_t *p,unsigned depth){for(unsigned i=0;i<32;++i)p[i]=(uint8_t)(depth*3+mock_slot+i+1);}

static uint64_t serial;
static bool fail_row,allow_edit,bad_receipt,common_names,reverse_names,changed_receipt;
static bool capsule_row_mock,capsule_revision_mock;
static unsigned capsule_requests;
static uint64_t capsule_mount_mock=1;
static unsigned edits,edit_submissions;
static uint64_t edit_response;
static bool transfer_mock_cancel,transfer_mock_pause;
static uint64_t file_mock_bytes;
static uint8_t last_edit[STY_EX_EDIT_BYTES],last_preview[STY_EX_PREVIEW_REQUEST],last_lookup[STY_EX_EDIT_BYTES];
static unsigned lookup_calls;
static unsigned preview_mock_len;
static uint8_t preview_mock_data[STY_EX_VERIFY_MAX];
static bool preview_bad_id,preview_bad_late,bmp_names,preview_mock_cancel;
static uint64_t preview_mock_total;
static unsigned patch_count,drop_offers,drop_accepts,drop_finishes,drop_cancels;
static bool drop_finish_fail;
static unsigned drop_declines,drop_image_bytes;
static uint8_t drop_image[70];
static unsigned drop_receipt_polls,drop_reports,drop_stream_pos;
static unsigned drop_file_requests,drop_file_takes,drop_file_cancels;
static bool drop_file_mock_ready,drop_file_mock_managed;
static uint64_t drop_file_mock_bytes;
static uint64_t drop_receipt_value=1,drop_receipt_error,drop_stream_type=STY_DROP_UTF8;
static uint8_t drop_stream_data[256]={0xd0,0x90,'b'};
static size_t drop_stream_size=3;
static bool drop_prepare_fail;
static unsigned drop_creates;
static uint64_t drop_create_status,drop_save_status=STY_DD_BUSY,drop_save_value;
static uint8_t offered_text[STY_DROP_TEXT_MAX];static unsigned offered_count;
static uint32_t drag_seq=100;
static void drag_pointer(uint32_t code,int32_t x,int32_t y){
 struct sty_event e={.sequence=++drag_seq,.kind=STY_POINTER,.code=code,.down=code&1u,.size=8};
 sty_put32(e.bytes,(uint32_t)x);sty_put32(e.bytes+4,(uint32_t)y);(void)pointer_event(&e);
}
static bool test_drag(struct sty_event *gesture){
 int32_t y=preview.active?180:149+32*(int32_t)v.selected;
 drag_pointer(STY_POINTER_PRESS|1,200,y);
 drag_pointer(1,220,y+33); /* Moving over another row does not select it. */
 drag_pointer(STY_POINTER_RELEASE,900,450);
 gesture->sequence=++drag_seq;return drop_event(gesture);
}
static void put_row(uint8_t *p,unsigned i){
 if(deep_mock){
  assert(i==0&&dir<=70);memset(p,0,STY_EXPLORER_ROW_BYTES);p[0]=1;p[4]=dir==70?1:2;p[8]=1;
  sty_ex_put64(p+16,dir==70?1000:dir+2);p[40]=dir==70?'z':'n';
  if(dir==70){p[32]=1;p[24]=1;}return;
 }
 if(shift_folder)i=i==8?0:i==0?8:i;
 if(dir&&child_file)i=1;
 memset(p,0,STY_EXPLORER_ROW_BYTES);
 p[0]=1;p[4]=i?1:2;p[8]=1;p[16]=(uint8_t)(i+2);p[40]=common_names?'x':(uint8_t)(reverse_names?'k'-i:'a'+i);
 if(common_names){p[8]=2;p[41]=(uint8_t)('a'+i);}
 if(i){p[32]=1;sty_ex_put64(p+24,preview_mock_total?preview_mock_total:preview_mock_len?preview_mock_len:UINT64_C(1099511627776));}
 if(tree_mock&&dir)p[16]=40;
 if(bmp_names&&i){p[8]=5;p[41]='.';p[42]='b';p[43]='m';p[44]='p';}
 if(capsule_row_mock&&i==1){p[8]=9;memcpy(p+40,"b.capsule",9);p[32]=capsule_revision_mock?2:1;}
 if(known_mock&&!dir&&(i==0||i==8||i==9)){
  const char *name=i==0?"Документы":i==8?"Проекты":"Музыка";
  size_t len=strlen(name);memset(p+40,0,256);memcpy(p+40,name,len);p[8]=(uint8_t)len;
  if(i==8){p[4]=2;memset(p+24,0,16);}
 }
}
struct sty_reply sty_call(uint64_t operation,uint64_t arg,uint64_t address,uint64_t length){
 uint8_t *p=(uint8_t *)(uintptr_t)address;
 if(operation==0x14c){assert(!arg&&!address&&length<=1);poll_mock=length!=0;return (struct sty_reply){0,0};}
 if(operation==0x14d){
  assert(length==sizeof last_preview&&!arg);
  memcpy(last_preview,p,sizeof last_preview);
  op=0x14d;phase=0;preview_mock_cancel=false;return (struct sty_reply){0,++serial};
 }
 if(operation==0x14e&&arg==10){assert(capsule_row_mock&&length==56&&sty_ex_le64(p)==2&&sty_ex_le64(p+8)==capsule_mount_mock&&sty_ex_le64(p+40)==3&&sty_ex_le64(p+48)==1);++capsule_requests;return (struct sty_reply){STY_F_OK,0};}
 if(operation==0x14e&&arg==7){assert(address&&length==64&&sty_ex_le64(p)==9&&sty_ex_le64(p+40)==v.rows[v.selected].id&&sty_ex_le64(p+48)==v.rows[v.selected].revision);drop_file_mock_bytes=sty_ex_le64(p+56);++drop_file_requests;return (struct sty_reply){0,0};}
 if(operation==0x14e&&arg==8){assert(address&&length==32);++drop_file_takes;if(!drop_file_mock_ready)return (struct sty_reply){STY_F_BUSY,0};sty_ex_put64(p,9);sty_ex_put64(p+8,drop_file_mock_managed?0:123);sty_ex_put64(p+16,11);sty_ex_put64(p+24,drop_file_mock_bytes);return (struct sty_reply){0,0};}
 if(operation==0x14e&&arg==9){assert(!address&&length==9);++drop_file_cancels;return (struct sty_reply){0,0};}
 if(operation==0x14e&&arg==2){assert(!address&&!length);++places_calls;op=0x154;phase=0;return (struct sty_reply){0,++serial};}
 if(operation==0x14e&&arg==3){assert(length==sizeof last_lookup);memcpy(last_lookup,p,length);++lookup_calls;op=0x14e;phase=0;return (struct sty_reply){0,++serial};}
 if(operation==0x14e&&arg>=4&&arg<=6){
  assert(arg==4?(!address&&!length):(address&&length==STY_EX_PATH_BYTES));
  path_mode=(unsigned)arg;if(arg!=4)memcpy(last_path,p,length);
  op=0x161;phase=0;return (struct sty_reply){0,++serial};
 }
 if(operation==0x145){
  ++edit_submissions;assert(length==STY_EX_EDIT_BYTES&&arg==0);
  memcpy(last_edit,p,sizeof last_edit);
  if(!allow_edit)return (struct sty_reply){STY_F_DENIED,0};
  op=0x145;phase=0;return (struct sty_reply){0,++serial};
 }
 if(operation==0x14b&&length){assert(length==8&&p&&sty_ex_le64(p)==(tree_mock?1+arg:1));}
 if(operation==0x140||operation==0x141||operation==0x142||operation==0x144||operation==0x14b||operation==0x146||operation==0x147){
  op=(unsigned)operation;ordinal=arg;phase=0;return (struct sty_reply){0,++serial};
 }
 if(operation==0x148){
  assert(arg==serial&&length==40);memset(p,0,length);p[0]=1;p[32]=2;
  if(op==0x14d){p[8]=1;p[32]=1;sty_ex_put64(p+24,preview_mock_total?preview_mock_total:preview_mock_len);return (struct sty_reply){0,0};}
  if(edit.revision){p[8]=1;sty_ex_put64(p+16,file_mock_bytes);sty_ex_put64(p+24,UINT64_MAX);}
  else{p[4]=1;p[8]=3;p[24]=12;}return (struct sty_reply){0,0};
 }
 if(operation==0x14a){assert(arg==serial&&!address&&length<=1);transfer_mock_pause=length!=0;return (struct sty_reply){0,0};}
 if(operation==0x149){assert(arg==serial&&!address&&!length);if(op==0x14d){preview_mock_cancel=true;return (struct sty_reply){0,0};}transfer_mock_cancel=true;edit_response=STY_F_CANCELLED;return (struct sty_reply){0,0};}
 if(operation==0x143){
  assert(arg==serial);
  if(!phase++)return (struct sty_reply){STY_F_BUSY,0};
  if(op==0x14d){
   unsigned version=sty_le32(last_preview);
   assert(length==STY_EX_SNAPSHOT_BYTES&&(version==3||version==4)&&!sty_le32(last_preview+4));
   if(preview_mock_cancel)return (struct sty_reply){STY_F_CANCELLED,0};
   uint64_t total=preview_mock_total?preview_mock_total:preview_mock_len;
   unsigned count=total>STY_EX_SNAPSHOT_PREFIX?STY_EX_SNAPSHOT_PREFIX:(unsigned)total;
   memset(p,0,length);p[0]=(uint8_t)version;sty_put32(p+4,count);
   sty_ex_put64(p+8,sty_ex_le64(last_preview+40)+(preview_bad_id?1:0));
   sty_ex_put64(p+16,sty_ex_le64(last_preview+48));
   sty_ex_put64(p+24,total);memcpy(p+40,preview_mock_data,count);
   if(preview_bad_late&&count<STY_EX_SNAPSHOT_PREFIX)p[length-1]=1;
   return (struct sty_reply){0,0};
  }
  if(rebind_mock&&op==0x161){
   assert(length==STY_EX_PATH_BYTES&&path_mode==4&&!dir);
   memset(p,0,length);p[0]=1;sty_ex_put64(p+8,rebind_path_root);sty_ex_put64(p+16,rebind_path_root);sty_ex_put64(p+24,1);
   return (struct sty_reply){0,0};
  }
  if(op==0x161){
   assert(length==STY_EX_PATH_BYTES);
   if(path_mode!=4){
    unsigned target=(unsigned)sty_ex_le64(last_path+24)-1;uint8_t proof[32];mock_proof(proof,target);
    if(sty_ex_le64(last_path+8)!=1||sty_ex_le64(last_path+16)!=target+1||
       sty_ex_le64(last_path+64)!=(tree_mock?1+mock_slot:1)||sty_ex_le64(last_path+72)!=(changed_receipt?2:1)||
       memcmp(proof,last_path+32,32)||(deep_mock?target>70:target>1)||
       (path_mode==5?dir!=0:target<=dir))return (struct sty_reply){STY_F_STALE,0};
    dir=path_mode==5?target:dir+1;
   }
   memset(p,0,length);p[0]=1;sty_ex_put64(p+8,1);sty_ex_put64(p+16,mock_current());sty_ex_put64(p+24,dir+1);mock_proof(p+32,dir);
   if(dir){p[4]=common_names&&!deep_mock?2:1;p[64]=deep_mock?'n':common_names?'x':'a';if(p[4]==2)p[65]='a';
    sty_ex_put64(p+320,dir);sty_ex_put64(p+328,shift_folder&&!deep_mock?8:0);}
   return (struct sty_reply){0,0};
  }
  if(rebind_mock&&op==0x154){
   assert(length==296);memset(p,0,length);sty_put32(p,2);
   sty_ex_put64(p+8,rebind_places_mount);sty_ex_put64(p+16,2);
   sty_ex_put64(p+24,28);sty_ex_put64(p+40,28);sty_ex_put64(p+48,29);
   return (struct sty_reply){0,0};
  }
  if(op==0x154){
   assert(length==296);memset(p,0,length);sty_put32(p,1);
   sty_ex_put64(p+8,state_mount);sty_ex_put64(p+16,1);sty_ex_put64(p+24,state_root);
   sty_ex_put64(p+32,100);sty_ex_put64(p+40,101);
   return (struct sty_reply){0,0}; /* no folders: must not guess or enter */
  }
  if(op==0x14e){
   assert(length==296);
   if(sty_ex_le64(last_lookup+8)!=(tree_mock?1+mock_slot:1)||sty_ex_le64(last_lookup+16)!=(changed_receipt?2:1)||sty_ex_le64(last_lookup+24)!=(dir?2:1))return (struct sty_reply){STY_F_STALE,0};
   unsigned total=dir?(child_file?1:0):11;
   for(unsigned i=0;i<total;++i){put_row(p,i);if(sty_le32(p+8)==sty_le32(last_lookup+4)&&!memcmp(p+40,last_lookup+32,sty_le32(p+8)))return (struct sty_reply){0,0};}
   return (struct sty_reply){STY_F_END,0};
  }
  if(op==0x145){
   assert(length==STY_EX_RECEIPT_BYTES);++edits;
   if(edit_response)return (struct sty_reply){edit_response,0};
   memset(p,0,length);p[0]=bad_receipt?2:1;p[8]=2;p[16]=dir?2:1;
   return (struct sty_reply){STY_F_OK,0};
  }
  if(op==0x141){if(deep_mock){assert(dir<70&&ordinal==0);++dir;}else dir=1;return (struct sty_reply){0,0};}
  if(op==0x142){if(deep_mock){assert(dir);--dir;}else dir=0;return (struct sty_reply){0,0};}
  if(op==0x146){dir=0;assert(length==24);memset(p,0,24);p[0]=p[16]=1;p[8]=deep_mock&&changed_receipt?2:1;return (struct sty_reply){0,0};}
  if(op==0x14b){assert(length==24);if(select_fail_mock)return (struct sty_reply){STY_F_STALE,0};dir=0;mock_slot=ordinal;memset(p,0,24);p[0]=tree_mock?(uint8_t)(1+mock_slot):1;p[8]=p[16]=1;return (struct sty_reply){0,0};}
  if(op==0x144){assert(length==64);
   unsigned total=catalog_mock?catalog_mock:multi_mock?2u:1u;
   if(ordinal==STY_EXPLORER_VOLUME_COUNT){memset(p,0,length);p[0]=3;sty_put32(p+56,total);return (struct sty_reply){0,0};}
   if(ordinal>=total)return (struct sty_reply){STY_F_END,0};
   if(detached_mock&&!ordinal)return (struct sty_reply){STY_F_STALE,0};
   memset(p,0,64);p[0]=p[8]=p[16]=1;
   if(total>1){p[0]=2;sty_put32(p+56,total);sty_put32(p+60,(unsigned)ordinal);}
   if(tree_mock)p[8]=(uint8_t)(1+ordinal);
   sty_ex_put64(p+24,UINT64_C(1099511627776));sty_ex_put64(p+32,UINT64_C(1099511627776));sty_ex_put64(p+40,512);sty_ex_put64(p+48,512);return (struct sty_reply){0,0};}
  if(rebind_mock&&op==0x147){
   assert(length==STY_EX_PAGE_BYTES);memset(p,0,length);p[0]=1;
   p[4]=!dir&&!ordinal;sty_ex_put64(p+8,rebind_page_mount);sty_ex_put64(p+16,2);sty_ex_put64(p+24,dir?29:28);
   if(p[4]){put_row(p+32,0);sty_ex_put64(p+48,29);}
   return (struct sty_reply){0,0};
  }
  if(op==0x147){
   assert(length==STY_EX_PAGE_BYTES);
   if(deep_stale_once){deep_stale_once=false;return (struct sty_reply){STY_F_STALE,0};}
   if(fail_row&&ordinal==0)return (struct sty_reply){STY_F_STALE,0};
   unsigned total=mock_total();
   unsigned available=ordinal>=total?0:total-ordinal;
   unsigned count=available>STY_EX_PAGE_ROWS?STY_EX_PAGE_ROWS:available;
   memset(p,0,length);p[0]=1;p[4]=(uint8_t)count;p[8]=capsule_row_mock?(uint8_t)capsule_mount_mock:tree_mock?(uint8_t)(1+mock_slot):1;p[16]=changed_receipt?2:1;sty_ex_put64(p+24,mock_current());
   for(unsigned i=0;i<count;++i)put_row(p+32+i*STY_EXPLORER_ROW_BYTES,ordinal+i);
   return (struct sty_reply){0,0};
  }
  assert(op==0x140&&length==296);
  if(fail_row&&ordinal==1)return (struct sty_reply){STY_F_STALE,0};
  if(ordinal>=mock_total())return (struct sty_reply){STY_F_END,0};
  put_row(p,ordinal);
  return (struct sty_reply){0,0};
 }
 if(operation==STY_PATCH){
  assert(length==STY_PATCH_BYTES&&sty_le32(p)==1&&sty_le32(p+4)==2+patch_count);
  if(preview.active)assert(sty_le32(p+8)==368+(patch_count%4)*16&&sty_le32(p+12)==192+(patch_count/4)*16);
  else{
   unsigned i=patch_count+1;
   assert(sty_le32(p+8)==((184+(i%TILE_COLS)*TILE_W+112+15)&~15u));
   assert(sty_le32(p+12)==((144+(i/TILE_COLS)*TILE_H+8+15)&~15u));
  }
  ++patch_count;return (struct sty_reply){0,2+patch_count};
 }
 if(operation==STY_DROP_OFFER){assert(arg==9&&length<=sizeof offered_text);memcpy(offered_text,p,length);offered_count=(unsigned)length;++drop_offers;return (struct sty_reply){0,10};}
 if(operation==STY_DROP_DECLINE){assert(arg==9&&!address&&!length);++drop_declines;return (struct sty_reply){0,0};}
 if(operation==STY_DROP_STREAM_BEGIN_IMAGE){assert(arg==9&&!address&&length==sizeof drop_image);drop_image_bytes=0;return (struct sty_reply){0,11};}
 if(operation==STY_DROP_STREAM_WRITE){assert(arg==11&&length<=sizeof drop_image-drop_image_bytes);memcpy(drop_image+drop_image_bytes,p,length);drop_image_bytes+=(unsigned)length;return (struct sty_reply){0,0};}
 if(operation==STY_DROP_RECEIPT){assert(arg==11&&!address&&!length);return (struct sty_reply){drop_receipt_polls++==0?STY_DD_BUSY:drop_receipt_error,drop_receipt_value};}
 if(operation==STY_DROP_CREATE){assert(arg==12&&!address&&!length);++drop_creates;return (struct sty_reply){drop_create_status,0};}
 if(operation==STY_DROP_REPLACE_RESULT){assert(arg==12&&!address&&!length);return (struct sty_reply){drop_save_status,drop_save_value};}
 if(operation==STY_DROP_STREAM_TYPE){assert(arg==12&&!address&&!length);return (struct sty_reply){0,drop_stream_type};}
 if(operation==STY_DROP_STREAM_INFO){assert(arg==12&&!address&&!length);return (struct sty_reply){0,drop_stream_size};}
 if(operation==STY_DROP_STREAM_CHUNK){assert(arg==12&&length==STY_DROP_TEXT_MAX&&drop_stream_pos<drop_stream_size);p[0]=drop_stream_data[drop_stream_pos++];return (struct sty_reply){0,1};}
 if(operation==STY_DROP_COMMIT_PREPARE){assert(arg==12&&!address&&!length);return (struct sty_reply){drop_prepare_fail?STY_DD_STALE:0,0};}
 if(operation==STY_DROP_COMMIT_OK||operation==STY_DROP_COMMIT_FAIL){assert(arg==12&&!address&&!length);++drop_reports;return (struct sty_reply){0,0};}
 if(operation==STY_DROP_ACCEPT){if(arg==12){assert(!address&&!length);drop_stream_pos=0;return (struct sty_reply){0,0};}assert(arg==10&&!address&&!length);++drop_accepts;return (struct sty_reply){0,0};}
 if(operation==STY_DROP_READ){assert(arg==10&&length==SEARCH_MAX);memcpy(p,"b",1);return (struct sty_reply){0,1};}
 if(operation==STY_DROP_FINISH){assert(arg==10&&!address&&!length);++drop_finishes;return (struct sty_reply){drop_finish_fail?4:0,0};}
 if(operation==STY_DROP_CANCEL){assert((arg==10||arg==12||arg==11)&&!address&&!length);++drop_cancels;return (struct sty_reply){0,0};}
 if(operation==STY_FRAME){assert(length<=16&&length>0);patch_count=0;return (struct sty_reply){0,0};}
 if(operation==STY_FRAME_GEN)return (struct sty_reply){0,1};
 if(operation==STY_TEXT_LAYER){assert(length<=STY_TEXT_WIRE_MAX&&sty_le32(p+8)<=STY_TEXT_RUNS);return (struct sty_reply){0,2};}
 assert(operation==STY_YIELD);return (struct sty_reply){0,0};
}
static bool has_text(const char *s){
 struct sty_text_run expected={0};
 expected.count=literal(&expected,0,s);
 for(unsigned i=0;i<nt;++i)
  if(runs[i].count==expected.count&&!memcmp(runs[i].cp,expected.cp,expected.count*sizeof expected.cp[0]))return true;
 return false;
}
int main(void){
 uint8_t longname[66];for(unsigned i=0;i<66;i+=2){longname[i]=0xd0;longname[i+1]=0x90;}
 struct folder_label shortened=folder_label(longname,sizeof longname);
 assert(shortened.len==63&&shortened.name[60]==0xe2&&shortened.name[61]==0x80&&shortened.name[62]==0xa6);
 assert(!v.warm&&palettes[0].body==STY_THEME_WINDOW&&palettes[0].panel==STY_THEME_PANEL&&
  palettes[0].bar==STY_THEME_BUTTON&&palettes[0].selection==STY_THEME_SELECTION&&
  palettes[0].fg==STY_THEME_TEXT&&palettes[0].accent==STY_THEME_ACCENT);
 assert(palettes[1].body==0x494541&&palettes[1].panel==0x302d2a&&palettes[1].bar==0x312e2b&&
  palettes[1].selection==0x63584d&&palettes[1].fg==0xf4efe8&&palettes[1].accent==0xe8b77c);
 load();assert(v.count==ROWS&&v.more&&v.rows[0].kind==2&&render()&&nt==32);
 key(0x1c,0);assert(v.depth==1&&v.trail==1&&!v.count&&v.status==0&&render()&&has_text("Пустая папка"));
 assert(v.path[0].id==2&&v.path[0].name[0]=='a');
 assert(pointer(12,45)&&!v.depth&&v.count==ROWS);
 assert(pointer(54,45)&&v.depth==1&&!v.count&&render());
 assert(key(0x3f,0)&&v.depth==1&&v.status==STY_F_OK&&v.location.directory==2);
 assert(pointer(110,45)&&!v.depth&&v.count==ROWS);
 assert(pointer(190,177)&&v.selected==1);
 assert(pointer(180,80)&&v.properties&&render()&&has_text("Папка: Том 1 / корень")&&nt==26);
 unsigned old_serial=serial;
 assert(pointer(200,145)&&v.selected==0&&render()&&has_text("Тип: папка"));
 assert(pointer(200,177)&&v.selected==1&&render()&&has_text("Тип: файл")&&serial==old_serial);
 assert(pointer(180,80)&&!v.properties);
 v.selected=0;
 for(unsigned i=0;i<ROWS;++i)key(0x150,0);
 assert(v.first==ROWS&&v.count==5&&!v.more&&render());
 assert(key(0x148,0)&&v.first==0&&v.count==ROWS&&v.selected==ROWS-1);
 assert(!key(0x1e,0)&&!key(0x3f,STY_MOD_CTRL));
 key(0x0f,0);assert(v.computer&&v.volume.volume_bytes==UINT64_C(1099511627776)&&render());
 assert(has_text("Всего на томе: 1 ТиБ")&&has_text("Свободно: 512 Б")&&has_text("Занято: 1023,9 ГиБ"));
 assert(!key(0x40,0)&&!v.warm);assert(pointer(326,80)&&v.warm&&render());
 assert(pointer(326,80)&&!v.warm&&render());key(0x0f,0);assert(!v.computer);
 /* Real catalog size is independent of the four rendered rows. */
 catalog_mock=11;tree_mock=true;computer();
 assert(v.disk_count==11&&v.disk_loaded==4&&!v.disk_first&&render());
 assert(key(0x151,0)&&v.disk_first==4&&v.disk_cursor==4&&v.disk_loaded==4&&render()&&has_text("Том 5: 1 ТиБ / чтение"));
 assert(pointer(550,380)&&v.disk_first==8&&v.disk_loaded==3&&render()&&has_text("Том 11: 1 ТиБ / чтение"));
 assert(key(0x148,0)&&v.disk_first==4&&v.disk_cursor==7&&render());
 assert(key(0x150,0)&&v.disk_first==8&&v.disk_cursor==8&&render());
 assert(pointer(200,245)&&!v.computer&&v.active_volume==10&&v.location.mount==11);
 catalog_mock=0;tree_mock=false;computer();assert(open_volume(0));
 multi_mock=true;detached_mock=true;
 assert(key(0x0f,0)&&v.computer&&v.disk_count==2&&v.disk_status[0]==STY_F_STALE&&v.disk_status[1]==STY_F_OK&&v.disk_cursor==1&&render());
 assert(key(0x148,0)&&v.disk_cursor==0&&!key(0x1c,0));
 assert(key(0x150,0)&&key(0x1c,0)&&!v.computer&&v.depth==0&&render());
 detached_mock=false;
 assert(key(0x0f,0)&&v.computer&&v.disk_count==2&&render());
 assert(has_text("Том 1: 1 ТиБ / чтение")&&has_text("Том 2: 1 ТиБ / чтение")&&has_text("Свободно: 512 Б")&&has_text("Занято: 1023,9 ГиБ"));
 select_fail_mock=true;
 assert(pointer(200,190)&&v.computer&&v.scope_uncertain&&!key(0x0f,0));
 assert(pointer(20,120)&&v.computer);
 select_fail_mock=false;
 assert(pointer(200,190)&&!v.computer&&!v.scope_uncertain&&v.depth==0&&render());
 /* Cross-volume controller: preserve exact COPY/CUT tickets across
  * admitted slots, submit distinct cross paste op. */
 assert(v.active_volume==1);allow_edit=true;v.selected=1;
 assert(mark_file(false)&&clipboard.op==STY_EX_MARK_COPY&&clipboard.slot==1&&clipboard.revision);
 /* Mock mark receipt advances sequence, unlike the real mark; use the
  * actual catalog/list receipt for this navigation-only controller test. */
 clipboard.at=v.location;
 assert(key(0x0f,0)&&v.computer&&open_volume(1)&&v.active_volume==1&&clipboard.op==STY_EX_MARK_COPY);
 assert(key(0x0f,0)&&v.computer&&open_volume(0)&&v.active_volume==0&&clipboard.op==STY_EX_MARK_COPY);
 assert(key(0x0f,0)&&v.computer&&open_volume(1)&&v.active_volume==1&&clipboard.op==STY_EX_MARK_COPY);
 assert(begin_paste()&&edit.op==STY_EX_PASTE);edit_cancel();
 assert(key(0x0f,0)&&v.computer&&open_volume(0)&&v.active_volume==0&&clipboard.op==STY_EX_MARK_COPY);
 assert(begin_paste()&&edit.op==STY_EX_CROSS_PASTE&&edit_confirm()&&transfer_id);
 assert(sty_le32(last_edit+4)==STY_EX_CROSS_PASTE);
 assert(render()&&has_text("Из: Том 2 / корень")&&has_text("В: Том 1 / корень"));
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&!clipboard.op&&edit.result==STY_F_OK);
 /* A directory CUT is not a copy. Cancellation is explicit, and an
  * uncertain result must never look like a completed move. */
 v.selected=0;assert(mark_file(true)&&clipboard.op==STY_EX_MARK_MOVE&&clipboard.slot==0&&!clipboard.revision);
 clipboard.at=v.location;
 assert(key(0x0f,0)&&v.computer&&open_volume(1)&&v.active_volume==1&&clipboard.op==STY_EX_MARK_MOVE);
 assert(begin_paste()&&directory_paste()&&render()&&has_text("Перенести с другого тома"));
 assert(edit_confirm()&&transfer_id&&render()&&has_text("Перенос папки"));
 assert(sty_le32(last_edit+4)==STY_EX_CROSS_PASTE&&sty_ex_le64(last_edit+48)==2&&!sty_ex_le64(last_edit+56));
 edit_response=STY_F_UNCERTAIN;
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&!clipboard.op&&edit.partial_move&&edit.result==STY_F_UNCERTAIN);
 assert(!strcmp(edit_status(),"Проверьте оба тома — перенос не подтверждён"));
 edit_response=0;
 assert(key(0x0f,0)&&v.computer&&open_volume(0)&&v.active_volume==0);
 v.selected=0;unsigned delete_calls=edit_submissions;
 assert(key(0x153,0)&&render()&&has_text("Удалить папку и всё содержимое?"));
 assert(key(0x01,0)&&!edit.op&&edit_submissions==delete_calls);
 assert(key(0x153,0)&&key(0x1c,0)&&edit.result==STY_F_OK&&edit_submissions==delete_calls+1);
 assert(sty_le32(last_edit+4)==STY_EX_DELETE&&sty_ex_le64(last_edit+48)==2&&!sty_ex_le64(last_edit+56));
 allow_edit=false;edit_submissions=0;edits=0;
 multi_mock=false;
 fail_row=true;load();assert(v.status==STY_F_STALE&&!v.count&&render());
 fail_row=false;key(0x3f,0);assert(v.status==0&&v.count==ROWS&&render());
 /* User-side controller only: no kernel grants simulated as product proof. */
 assert(key(0x31,STY_MOD_CTRL)&&edit.op==STY_EX_NEW_FILE&&render());
 assert(!edit_text((const uint8_t *)"/",1));
 assert(key(0x1c,0)&&edit.op&&edit.result==STY_F_INVALID&&edit_submissions==0);
 assert(edit_text((const uint8_t *)"новый",10)&&edit.len==10);
 assert(key(0x0e,0)&&edit.len==8);
 assert(key(0x01,0)&&!edit.op&&edit_submissions==0);
 assert(key(0x31,STY_MOD_CTRL|STY_MOD_SHIFT)&&edit.op==STY_EX_NEW_DIR);
 assert(edit_text((const uint8_t *)"folder",6)&&key(0x1c,0));
 assert(!edit.op&&edit.result==STY_F_DENIED&&edit_submissions==1&&!edits&&render());
 assert(sty_le32(last_edit+4)==STY_EX_NEW_DIR&&sty_ex_le64(last_edit+32)==1);
 allow_edit=true;
 assert(key(0x31,STY_MOD_CTRL)&&edit_text((const uint8_t *)"file",4)&&key(0x1c,0));
 assert(!edit.op&&edit.result==STY_F_OK&&edits==1&&edit_submissions==2);
 assert(sty_le32(last_edit+4)==STY_EX_NEW_FILE&&sty_ex_le64(last_edit+48)==0);
 v.selected=1;
 assert(key(0x3c,0)&&edit.op==STY_EX_RENAME&&edit.id==3&&edit.revision==1);
 assert(key(0x0e,0)&&edit_text((const uint8_t *)"renamed",7));
 assert(pointer(200,260)&&!edit.op&&edit.result==STY_F_OK&&edits==2);
 assert(sty_le32(last_edit+4)==STY_EX_RENAME&&sty_ex_le64(last_edit+40)==1&&sty_ex_le64(last_edit+48)==3&&sty_ex_le64(last_edit+56)==1);
 v.selected=1;assert(key(0x153,0)&&render()&&pointer(400,260)&&!edit.op&&edits==2);
 assert(key(0x153,0)&&key(0x1c,0)&&edits==3&&edit.result==STY_F_OK);
 assert(sty_le32(last_edit+4)==STY_EX_DELETE&&sty_le32(last_edit+12)==0);
 edit_response=STY_F_STALE;
 assert(key(0x31,STY_MOD_CTRL)&&edit_text((const uint8_t *)"file",4)&&key(0x1c,0));
 assert(!edit.op&&edit.result==STY_F_STALE&&edits==4);
 edit_response=0;bad_receipt=true;
 assert(key(0x31,STY_MOD_CTRL)&&edit_text((const uint8_t *)"file",4)&&key(0x1c,0));
 assert(!edit.op&&edit.result==STY_F_UNCERTAIN&&edits==5&&render());
 /* Search all pages of the actual transport fixture, not only visible rows. */
 assert(search_match((const uint8_t *)"Документ",16,(const uint8_t *)"КУМ",6));
 assert(!search_match((const uint8_t *)"Документ",16,(const uint8_t *)"файл",8));
 assert(search_match((const uint8_t *)"README",6,(const uint8_t *)"read",4));
 assert(key(0x21,STY_MOD_CTRL)&&search.active&&render());
 assert(search_text((const uint8_t *)"k",1)&&key(0x1c,0)&&search.running);
 assert(search_step()&&search.running&&search.checked==7&&!search.count);
 assert(search_step()&&!search.running&&search.complete&&search.count==1&&search.rows[0].id==12&&render());
 assert(v.depth==0&&v.count==ROWS);
 assert(key(0x0e,0)&&search_text((const uint8_t *)"Z",1)&&key(0x1c,0));
 while(search.running)assert(search_step());
 assert(search.complete&&!search.count&&render());
 assert(key(0x0e,0)&&search_text((const uint8_t *)"a",1)&&key(0x1c,0));
 fail_row=true;assert(search_step()&&!search.running&&search.status==STY_F_STALE&&!search.count&&render());
 fail_row=false;assert(key(0x01,0)&&!search.active);
 /* More than one result page: construct a deterministic common prefix. */
 common_names=true;
 assert(key(0x21,STY_MOD_CTRL)&&search_text((const uint8_t *)"X",1)&&key(0x1c,0));
 assert(search_step()&&search.more&&!search.running&&search.count==5&&search.cursor==5);
 assert(key(0x151,0)&&search_step()&&search.more&&search.count==5&&search.cursor==10);
 assert(key(0x151,0)&&search_step()&&search.complete&&!search.more&&search.count==1&&search.rows[0].id==12);
 assert(key(0x01,0)&&!search.active);
 common_names=false;
 assert(key(0x21,STY_MOD_CTRL)&&search_text((const uint8_t *)"k",1)&&key(0x1c,0));
 while(search.running)assert(search_step());
 assert(key(0x1c,0)&&!search.active&&v.first==6&&v.selected==4&&v.rows[v.selected].id==12);
 v.first=0;load();
 assert(key(0x21,STY_MOD_CTRL)&&search_text((const uint8_t *)"k",1)&&key(0x1c,0));
 while(search.running)assert(search_step());
 changed_receipt=true;
 assert(key(0x1c,0)&&!search.active&&v.status==STY_F_STALE&&!v.count);
 changed_receipt=false;v.first=0;load();
 reverse_names=true;
 assert(pointer(510,80)&&search.sort==1);
 while(search.running)assert(search_step());
 assert(search.complete&&search.more&&search.count==5&&search.rows[0].id==2&&search.rows[1].id==12&&render());
 assert(search.rows[4].id==9&&search.checked==11);
 assert(key(0x151,0));
 while(search.running)assert(search_step());
 assert(search.more&&search.rows[0].id==8&&search.rows[4].id==4);
 assert(key(0x151,0));
 while(search.running)assert(search_step());
 assert(!search.more&&search.count==1&&search.rows[0].id==3);
 assert(key(0x13,0));while(search.running)assert(search_step());
 assert(search.rows[0].id==2&&search.rows[1].id==3);
 assert(key(0x1f,0));while(search.running)assert(search_step());
 assert(search.sort==2&&search.count==5&&render());
 assert(pointer(210,205)&&!search.active&&v.rows[v.selected].id==3);
 reverse_names=false;
 /* Computer search: two exact mount identities, both roots and nested
  * children, no fake rows; selection replays exact scoped path. */
 tree_mock=multi_mock=child_file=true;v.first=0;load();computer();
 assert(search_open()&&search.global&&search_text((const uint8_t *)"b",1)&&search_start(false)&&poll_mock);
 for(unsigned steps=0;search.running;++steps){assert(steps<80&&search_step());}
 assert(!poll_mock&&search.complete&&search.count==4&&search.checked==24&&render());
 assert(search.hits[0].slot==0&&search.hits[0].depth==1&&search.hits[1].depth==0);
 assert(search.hits[2].slot==1&&search.hits[2].depth==1&&search.rows[2].id==40);
 assert(search.hits[0].folder.len==1&&search.hits[0].folder.name[0]=='a'&&!search.hits[1].folder.len);
 assert(has_text("Том 1 / a")&&has_text("Том 2 / a")&&has_text("Том 1 / корень"));
 assert(has_text("Файл / 1 ТиБ"));
 assert(search_locate(2)&&!search.active&&!v.computer&&!v.scope_uncertain&&v.active_volume==1&&v.depth==1&&v.rows[v.selected].id==40);
 computer();assert(search_open()&&search_text((const uint8_t *)"b",1)&&search_start(false));
 while(search.running)assert(search_step());
 changed_receipt=true;assert(search_locate(2)&&v.computer&&v.scope_uncertain&&!search.active&&edit.result==STY_F_STALE);
 changed_receipt=false;assert(open_volume(0)&&!v.computer);
 computer();detached_mock=true;load();
 assert(search_open()&&search_text((const uint8_t *)"b",1)&&search_start(false));
 while(search.running)assert(search_step());
 assert(search.complete&&search.unavailable==1&&search.count==2&&!poll_mock&&render());
 search_close();assert(v.computer&&v.scope_uncertain);detached_mock=false;load();assert(open_volume(0));
 computer();assert(search_open()&&search_text((const uint8_t *)"b",1)&&search_start(false)&&search_step());
 assert(search_key(0x01,0)&&!poll_mock&&v.computer&&v.scope_uncertain);
 assert(open_volume(0));
 computer();common_names=true;assert(search_open()&&search_text((const uint8_t *)"x",1)&&search_start(false));
 unsigned hits=0,pages=0;
 for(;;){
  for(unsigned steps=0;search.running;++steps){assert(steps<80&&search_step());}
  hits+=search.count;++pages;
  assert(!poll_mock&&render()&&pages<=5);
  if(!search.more)break;
  assert(search_start(true)&&poll_mock);
 }
 assert(search.complete&&hits==24&&pages==5&&search.checked==24);
 search_close();common_names=false;assert(open_volume(0));
 tree_mock=multi_mock=child_file=false;
 v.first=0;load();assert(key(0x1c,0)&&v.depth==1);
 assert(key(0x20,STY_MOD_CTRL)&&pins[0].depth==1&&pins[0].ids[0]==2);
 assert(key(0x0e,0)&&!v.depth);
 assert(key(0x10,STY_MOD_CTRL)&&quick&&render());
 assert(pointer(200,155)&&!quick&&v.depth==1&&v.location.directory==2);
 assert(key(0x0e,0)&&!v.depth);
 reverse_names=true;
 assert(key(0x02,STY_MOD_ALT)&&v.status==STY_F_STALE&&!v.depth&&!v.count);
 reverse_names=false;refresh();
 assert(v.status==STY_F_OK&&!v.depth);
 assert(key(0x02,STY_MOD_ALT)&&v.depth==1);
 assert(key(0x20,STY_MOD_CTRL)&&!pins[0].depth);
 assert(key(0x20,STY_MOD_CTRL)&&pins[0].depth);
 assert(key(0x10,STY_MOD_CTRL)&&quick&&pointer(540,155)&&!pins[0].depth);
 assert(key(0x01,0)&&!quick);
 assert(key(0x32,STY_MOD_CTRL)&&actions&&render());
 unsigned before=edit_submissions;
 assert(key(0x02,0)&&!actions&&edit.op==STY_EX_NEW_FILE);
 assert(key(0x01,0)&&!edit.op&&edit_submissions==before);
 assert(pointer(410,12)&&actions&&pointer(220,178)&&edit.op==STY_EX_NEW_DIR);
 assert(key(0x01,0)&&!edit.op);
 assert(key(0x32,STY_MOD_CTRL)&&key(0x05,0)&&!actions&&!edit.op); /* empty directory */
 assert(key(0x32,STY_MOD_CTRL)&&key(0x01,0)&&!actions);
 assert(key(0x0e,0)&&!v.depth);
 assert(key(0x32,STY_MOD_CTRL)&&key(0x07,0)&&v.depth==1);
 /* Existing shortcut remains valid when its ordinal changes, but never
  * when the ID's name differs. Move source is bound to the current receipt. */
 assert(key(0x20,STY_MOD_CTRL)&&pins[0].depth==1);
 assert(key(0x0e,0)&&!v.depth);
 shift_folder=true;load();
 assert(key(0x02,STY_MOD_ALT)&&v.depth==1&&v.path[0].ordinal==8);
 assert(key(0x0e,0)&&!v.depth);
 shift_folder=false;child_file=true;load();
 assert(key(0x1c,0)&&v.depth==1&&v.count==1);
 assert(key(0x2d,STY_MOD_CTRL|STY_MOD_SHIFT)&&edit.op==STY_EX_MOVE_UP&&edit.ancestor==0&&render());
 assert(!edit_text((const uint8_t *)"x",1)&&!edit_backspace());
 unsigned calls=edit_submissions;
 assert(key(0x01,0)&&edit_submissions==calls);
 bad_receipt=false;edit_response=0;
 assert(key(0x32,STY_MOD_CTRL)&&key(0x08,0)&&edit.op==STY_EX_MOVE_UP&&key(0x1c,0));
 assert(edit.result==STY_F_OK&&edit_submissions==calls+1);
 assert(sty_le32(last_edit+4)==STY_EX_MOVE_UP&&sty_le32(last_edit+8)==0&&sty_ex_le64(last_edit+32)==2&&sty_ex_le64(last_edit+48)==3);
 assert(key(0x0e,0)&&!v.depth&&!begin_move(false));
 /* One translated event selects a menu action without inserting its digit.
  * The following translated event inserts actual UTF-8 once. */
 assert(actions_open());
 const struct sty_event digit={.kind=STY_TEXT,.code=0x02,.size=1,.bytes={'1'}};
 assert(text_event(&digit)&&edit.op==STY_EX_NEW_FILE&&!edit.len);
 const struct sty_event ru={.kind=STY_TEXT,.code=0x2c,.size=2,.bytes={0xd1,0x8f}};
 assert(text_event(&ru)&&edit.len==2&&edit.name[0]==0xd1&&edit.name[1]==0x8f);
 assert(key(0x01,0)&&!edit.op);
 assert(!text_event(&ru));
 /* Copy requires a real regular-file selection and new name.
  * A confirmed collision retains dialog; stale evidence cannot be called a collision. */
 assert(!begin_edit(STY_EX_COPY_FILE));
 v.selected=1;assert(key(0x2e,STY_MOD_CTRL|STY_MOD_SHIFT)&&edit.op==STY_EX_COPY_FILE&&edit.id==3&&render());
 edit_response=STY_F_DENIED;unsigned copy_calls=edit_submissions;
 assert(key(0x1c,0)&&transfer_id&&render());
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&edit.op==STY_EX_COPY_FILE&&edit.notice&&render());
 assert(edit_submissions==copy_calls+1&&sty_le32(last_edit+4)==STY_EX_COPY_FILE);
 assert(key(0x0e,0)&&edit_text((const uint8_t *)"new",3));
 edit_response=0;
 assert(key(0x1c,STY_MOD_CTRL)&&transfer_id&&transfer_paused&&transfer_progress.total==1&&!transfer_progress.done&&render());
 assert(sty_le32(last_edit)==2);
 assert(key(0x19,STY_MOD_CTRL)&&!transfer_paused);
 file_mock_bytes=UINT64_MAX/2;
 assert(transfer_step()&&transfer_id&&transfer_progress.bytes_done==file_mock_bytes&&render()&&has_text("49%"));
 assert(transfer_fill(file_mock_bytes,UINT64_MAX,420)==209);
 assert(transfer_fill(UINT64_MAX,UINT64_MAX,420)==420&&transfer_fill(1,3,420)==140);
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&!edit.op&&edit.result==STY_F_OK&&edit_submissions==copy_calls+2);
 assert(sty_ex_le64(last_edit+48)==3&&sty_le32(last_edit+12)==3);
 /* Clipboard UI uses source ticket, not destination row. */
 v.selected=1;
 assert(key(0x2e,STY_MOD_CTRL)&&clipboard.op==STY_EX_MARK_COPY&&clipboard.id==3);
 assert(sty_le32(last_edit+4)==STY_EX_MARK_COPY);
 assert(key(0x2f,STY_MOD_CTRL)&&edit.op==STY_EX_PASTE&&edit.id==3&&render());
 assert(key(0x01,0)&&clipboard.op==STY_EX_MARK_COPY);
 assert(key(0x2f,STY_MOD_CTRL)&&key(0x1c,0)&&transfer_id);
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&!clipboard.op&&edit.result==STY_F_OK);
 assert(sty_le32(last_edit+4)==STY_EX_PASTE&&sty_ex_le64(last_edit+48)==3);
 v.selected=1;assert(begin_edit(STY_EX_COPY_FILE)&&edit_confirm()&&transfer_id);
 assert(key(0x01,0)&&transfer_cancelling);
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&edit.result==STY_F_CANCELLED&&!edit.partial_tree);
 edit_response=0;file_mock_bytes=0;
 assert(secondary_pointer(620,175)&&context_menu&&v.selected==0&&render());
 assert(context_x==398&&context_y==148);
 assert(key(0x01,0)&&!context_menu);
 assert(secondary_pointer(250,177)&&v.selected==1&&context_menu);
 assert(pointer(260,148+24+24+5)&&!context_menu&&clipboard.op==STY_EX_MARK_COPY);
 assert(secondary_pointer(250,177)&&pointer(10,10)&&!context_menu);
 /* Blank space must not act on the earlier selected object. */
 v.count=1;v.selected=0;
 assert(secondary_pointer(250,350)&&context_menu&&!context_selected);
 unsigned context_calls=edit_submissions;
 assert(context_action(5)&&!edit.op&&edit_submissions==context_calls);
 assert(secondary_pointer(250,350)&&context_action(7)&&edit.op==STY_EX_NEW_DIR);
 assert(key(0x01,0)&&!edit.op);
 assert(mark_file(false)&&clipboard.op==STY_EX_MARK_COPY&&clipboard.revision==0);
 assert(begin_paste()&&edit_confirm()&&transfer_id&&transfer_progress.total==3&&render());
 assert(!key(0x1c,0)&&!text_event(&ru));
 assert(key(0x19,STY_MOD_CTRL)&&transfer_paused&&transfer_mock_pause&&render());
 assert(pointer(400,310)&&!transfer_paused&&!transfer_mock_pause&&render());
 assert(key(0x19,STY_MOD_CTRL)&&transfer_paused&&transfer_mock_pause);
 assert(key(0x01,0)&&transfer_mock_cancel&&transfer_cancelling&&render());
 assert(!transfer_step()&&transfer_id);
 assert(transfer_step()&&!transfer_id&&!transfer_paused&&edit.result==STY_F_CANCELLED&&!clipboard.op);
 edit_response=0;
 assert(mark_file(true)&&clipboard.op==STY_EX_MARK_MOVE&&clipboard.revision==0);
 assert(sty_le32(last_edit+4)==STY_EX_MARK_MOVE);
 assert(begin_paste()&&edit.op==STY_EX_PASTE&&edit.revision==0);
 assert(key(0x01,0)&&!edit.op);
 /* Confirmed conflict choice: no writes on skip or alternate name proposal.
  * The next explicit Enter submits the alternate name using the old receipt. */
 v.first=0;load();v.selected=1;clipboard=(struct edit_dialog){0};
 assert(begin_edit(STY_EX_COPY_FILE));edit_response=STY_F_DENIED;
 assert(edit_confirm()&&transfer_id);
 assert(!transfer_step()&&transfer_step()&&!transfer_id&&conflict_choices()&&render());
 unsigned conflict_calls=edit_submissions,lookups=lookup_calls;
 assert(pointer(200,260)&&edit.op==STY_EX_COPY_FILE&&!edit.notice&&edit.len==5&&!memcmp(edit.name,"b (2)",5));
 assert(edit_submissions==conflict_calls&&lookup_calls==lookups+1);
 edit_response=0;assert(edit_confirm()&&transfer_id&&!transfer_step()&&transfer_step()&&!transfer_id);
 assert(sty_le32(last_edit+12)==5&&!memcmp(last_edit+64,"b (2)",5));
 v.selected=1;assert(begin_edit(STY_EX_COPY_FILE));edit_response=STY_F_DENIED;
 assert(edit_confirm()&&transfer_id&&!transfer_step()&&transfer_step()&&conflict_choices());
 conflict_calls=edit_submissions;
 assert(pointer(400,260)&&!edit.op&&edit.skipped&&edit_submissions==conflict_calls&&render());
 v.selected=1;assert(begin_edit(STY_EX_COPY_FILE));
 assert(edit_confirm()&&transfer_id&&!transfer_step()&&transfer_step()&&conflict_replace_available());
 conflict_calls=edit_submissions;
 assert(key(0x13,STY_MOD_CTRL)&&edit.replace&&!edit.notice&&render());
 assert(edit_submissions==conflict_calls);
 edit_response=0;
 assert(edit_confirm()&&transfer_id&&sty_le32(last_edit)==3&&!transfer_step()&&transfer_step()&&!transfer_id);
 assert(edit_submissions==conflict_calls+1&&edit.result==STY_F_OK);
 /* Quick access survives volume switches and read-only Computer search.
  * Same local folder IDs must not conflate distinct mounted volumes. */
 for(unsigned i=0;i<PIN_MAX;++i)pins[i].depth=0;
 tree_mock=multi_mock=true;child_file=true;computer();assert(open_volume(0));
 assert(key(0x1c,0)&&pin_toggle()&&pins[0].slot==0&&pins[0].mount==1);
 computer();assert(open_volume(1)&&pins[0].depth);
 assert(key(0x1c,0)&&pin_toggle()&&pins[1].slot==1&&pins[1].mount==2);
 assert(pin_open(0)&&v.active_volume==0&&v.location.mount==1&&v.depth==1);
 assert(pin_open(1)&&v.active_volume==1&&v.location.mount==2&&v.depth==1);
 computer();assert(search_open()&&search_text((const uint8_t *)"b",1)&&search_start(false));
 while(search.running)assert(search_step());
 search_close();assert(v.scope_uncertain&&pins[0].depth&&pins[1].depth);
 assert(pin_open(0)&&v.active_volume==0&&v.depth==1&&!v.scope_uncertain);
 detached_mock=true;computer();assert(pin_open(0)&&v.computer&&v.scope_uncertain&&edit.result==STY_F_STALE);
 assert(pins[0].depth&&pins[1].depth&&pin_open(1)&&v.active_volume==1&&v.depth==1);
 detached_mock=false;
 /* Reusing a slot with a different mount cannot reopen the old pin. */
 pins[0].mount=99;assert(pin_open(0)&&v.computer&&v.scope_uncertain&&edit.result==STY_F_STALE);
 assert(pins[0].depth&&pin_remove(0)&&!pins[0].depth);
 /* Six genuine tile rows, stable ordinals, no synthetic previews. */
 computer();assert(open_volume(1));
 v.first=0;load();assert(v.count==ROWS&&!v.tiles);
 v.selected=2;
 assert(key(0x151,0)&&v.first==6&&v.selected==2);
 assert(key(0x149,0)&&v.first==0&&v.selected==2);
 assert(!key(0x149,0)&&v.selected==2);
 assert(key(0x151,0)&&key(0x147,0)&&v.first==0&&v.selected==0);
 assert(!key(0x147,0));
 unsigned requests_before=serial;
 assert(key(0x26,STY_MOD_CTRL)&&v.tiles&&render()&&serial==requests_before);
 assert(nt==30&&nr==13&&has_text("Плитки / Ctrl+L: список"));
 assert(pointer(350,160)&&v.selected==1);
 assert(!pointer(327,160)&&v.selected==1); /* gutter */
 assert(!pointer(628,160)&&v.selected==1); /* outside third column */
 assert(!pointer(629,264)&&v.selected==1);
 assert(key(0x150,0)&&v.selected==4);
 assert(key(0x150,0)&&v.first==6&&v.selected==1);
 assert(key(0x148,0)&&v.first==0&&v.selected==4);
 assert(key(0x14b,0)&&v.selected==3);
 assert(secondary_pointer(490,160)&&v.selected==2&&context_selected);
 assert(key(0x01,0)&&!context_menu);
 assert(pointer(190,160)&&v.selected==0&&key(0x1c,0)&&v.depth==1);
 assert(render()&&v.tiles&&v.count==1);
 assert(key(0x0e,0)&&!v.depth&&pointer(585,80)&&!v.tiles&&render()&&nt==32);
 struct sty_explorer_row typ={.kind=1,.name_bytes=7,.name={'a','.','m','p','3','x','1'}};
 struct sty_text_run tr={.width=124};tr.count=tile_kind(&tr,&typ);
 assert(tr.count==6&&tr.cp[0]=='.'&&tr.cp[1]=='m');
 struct sty_text_run sz={.width=126},expected_sz={.width=126};
 typ.bytes=1536;sz.count=size_label(&sz,&typ);
 expected_sz.count=literal(&expected_sz,0,"1,5 КиБ");
 assert(sz.count==expected_sz.count&&!memcmp(sz.cp,expected_sz.cp,sz.count*sizeof sz.cp[0]));
 /* The installed profile sidebar fits the real 32-run compositor budget
  * for full lists, tiles and properties without an artificial row limit. */
 state_profile=true;state_mount=v.location.mount;state_root=v.root_id;
 assert(profile_sidebar()&&render()&&nt<=STY_TEXT_RUNS&&has_text("Документы")&&has_text("Обновления"));
 assert(toggle_view()&&render()&&nt<=STY_TEXT_RUNS&&has_text("Музыка"));
 assert(toggle_view()&&!v.tiles);
 properties();assert(v.properties&&render()&&nt<=STY_TEXT_RUNS&&has_text("Обновления"));
 unsigned calls_before=places_calls;
 assert(pointer(40,SIDEBAR_TOP+4)&&places_calls==calls_before+1&&!v.properties&&quick_known&&!known[0].id);
 assert(!v.depth&&key(0x01,0)&&!quick);
 state_profile=false;
 /* Discover actual standard directory names, including beyond one page.
  * A regular file named like a standard folder is never exposed as one. */
 known_mock=true;v.first=0;load();
 unsigned edits_before=edit_submissions;
 assert(key(0x24,STY_MOD_CTRL)&&quick&&quick_known&&known_status==STY_F_OK&&render());
 assert(known[0].id==2&&known[1].id==10&&known[1].ordinal==8&&!known[2].id);
 assert(has_text("1. Документы")&&has_text("2. Проекты")&&!has_text("3. Музыка"));
 assert(!key(0x04,0)&&quick&&edit_submissions==edits_before);
 assert(pointer(200,175)&&!quick&&v.depth==1&&v.path[0].id==10);
 assert(key(0x0e,0)&&!v.depth);
 assert(key(0x24,STY_MOD_CTRL)&&quick_known);
 changed_receipt=true;assert(key(0x02,0)&&!quick&&v.status==STY_F_STALE&&!v.count);
 changed_receipt=false;known_mock=false;v.first=0;load();
 assert(key(0x24,STY_MOD_CTRL)&&render()&&has_text("Стандартные папки не найдены"));
 assert(key(0x01,0)&&!quick&&edit_submissions==edits_before);
 /* Repeat import after a catalog remount; reject a changed revision. */
 capsule_row_mock=true;v.first=0;load();v.selected=1;
 assert(open_selected()&&capsule_requests==1);
 capsule_mount_mock=2;
 assert(open_selected()&&capsule_requests==2&&v.location.mount==2);
 capsule_revision_mock=true;
 assert(open_selected()&&capsule_requests==2&&edit.notice&&edit.result==STY_F_STALE);
 capsule_row_mock=capsule_revision_mock=false;capsule_mount_mock=1;
 edit.notice=false;load();
 /* Open the exact selected regular file; text, HEX, stale reply,
  * binary pagination and size refusal all leave namespace unchanged. */
 preview_mock_len=12;memcpy(preview_mock_data,"Hello\nWorld!",12);load();v.selected=1;
 assert(key(0x21,STY_MOD_CTRL)&&search_text((const uint8_t *)"b",1)&&key(0x1c,0));
 while(search.running)assert(search_step());
 assert(search.count==1&&render()&&has_text("Файл / 12 Б"));
 assert(key(0x1c,STY_MOD_CTRL)&&!search.active&&preview.active&&preview.status==STY_F_OK&&!preview.hex&&render());
 assert(has_text("Hello")&&has_text("World!")&&sty_ex_le64(last_preview+40)==v.rows[1].id);
 struct sty_event gesture={.kind=STY_DROP,.code=STY_DROP_REQUEST_TEXT,.size=8,.bytes={9}};
 assert(!test_drag(&gesture)&&drop_offers==1&&offered_count==12&&!memcmp(offered_text,"Hello\nWorld!",12));
 assert(!key(0x31,STY_MOD_CTRL)&&!secondary_pointer(200,180)&&edit_submissions==edits_before);
 assert(key(0x23,0)&&preview.hex&&render()&&has_text("48 65 6C 6C 6F 0A 57 6F 72 6C 64 21"));
 assert(key(0x01,0)&&!preview.active&&!preview.content.count&&v.selected==1);
 assert(key(0x21,STY_MOD_CTRL)&&search_text((const uint8_t *)"b",1)&&key(0x1c,0));
 while(search.running)assert(search_step());
 changed_receipt=true;
 assert(key(0x1c,STY_MOD_CTRL)&&!search.active&&!preview.active&&v.status==STY_F_STALE);
 changed_receipt=false;v.first=0;load();v.selected=1;
 assert(recent_count==1&&recent[0].id==v.rows[1].id&&recent[0].slot==v.active_volume);
 assert(key(0x23,STY_MOD_CTRL)&&quick_recent&&render()&&has_text("Недавно просмотренные файлы"));
 assert(key(0x02,0)&&!quick&&preview.active&&preview.status==STY_F_OK&&recent_count==1&&render());
 assert(key(0x01,0)&&!preview.active);
 preview_bad_id=true;assert(key(0x1c,0)&&preview.status==STY_F_STALE&&!preview.content.count&&render());
 assert(key(0x01,0));preview_bad_id=false;
 preview_mock_len=256;memset(preview_mock_data,0xff,sizeof preview_mock_data);load();v.selected=1;
 assert(key(0x1c,0)&&preview.hex&&render()&&preview.next==84);
 assert(key(0x151,0)&&render()&&preview.next==168);
 assert(key(0x149,0)&&render()&&preview.next==84);
 assert(pointer(590,340)&&!preview.active);
 preview_mock_len=513;memset(preview_mock_data,0xff,sizeof preview_mock_data);preview_mock_data[512]=0x42;load();v.selected=1;
 assert(key(0x1c,0)&&preview.status==STY_F_OK&&preview.content.count==513&&preview.content.data[512]==0x42&&render());
 while(preview.next<preview.content.count)assert(key(0x151,0)&&render());
 assert(preview.next==513&&has_text("FF FF FF FF FF FF FF FF 42"));
 assert(key(0x01,0)&&!preview.active&&!preview.content.data[512]);
 preview_bad_late=true;
 assert(key(0x1c,0)&&preview.status==STY_F_STALE&&!preview.content.count&&!preview.content.data[0]&&render());
 assert(key(0x01,0));preview_bad_late=false;
 preview_mock_len=8193;memset(preview_mock_data,'x',sizeof preview_mock_data);load();v.selected=1;
 uint64_t prior_preview=serial;
 assert(key(0x1c,0)&&preview.id&&preview.status==STY_F_BUSY&&render()&&!preview.content.count);
 assert(!preview_step()&&preview.id);
 assert(preview_step()&&!preview.id&&preview.status==STY_F_OK&&preview.content.total==8193&&preview.content.count==4096&&serial==prior_preview+1&&render());
 assert(has_text("Начало файла / PgUp / PgDn / Esc"));
 assert(!test_drag(&gesture)&&drop_offers==1&&drop_declines==1); /* Never export a partial file as full text. */
 assert(key(0x01,0));
 /* A selected real row is sent through the trusted worker, not a sampled preview. */
 assert(test_drag(&gesture)&&drop_file_gesture==9&&drop_file_requests==1&&drop_file_mock_bytes==8193&&drop_file_active());
 assert(!drop_file_step()&&drop_file_takes==1&&key(0x01,0)&&!drop_file_active()&&drop_file_cancels==1&&drop_notice==4);
 assert(test_drag(&gesture)&&drop_file_requests==2);drop_file_mock_ready=true;
 assert(drop_file_step()&&drop_file.phase==STY_DFS_OPEN&&drop_file.grant==123&&drop_file.drop==11&&drop_file.total==8193);
 assert(key(0x01,0)&&drop_file.phase==STY_DFS_DONE&&drop_file_cancelled&&!drop_file_active()&&drop_notice==4);drop_notice=0;drop_cancels=0;drop_file_mock_ready=false;
 v.rows[v.selected].bytes=0;
 assert(test_drag(&gesture)&&drop_file_gesture==9&&drop_file_mock_bytes==0&&drop_file_active());
 assert(key(0x01,0)&&!drop_file_active()&&drop_notice==4);v.rows[v.selected].bytes=8193;drop_notice=0;
 drop_file_mock_managed=true;drop_file_mock_ready=true;
 assert(test_drag(&gesture)&&drop_file_step()&&drop_file.phase==STY_DFS_MANAGED&&!drop_file.grant&&drop_file.drop==11);
 assert(key(0x01,0)&&!drop_file_active()&&drop_notice==4);drop_file_mock_managed=drop_file_mock_ready=false;drop_notice=0;drop_cancels=0;
 /* Blank/header or stale/duplicate events must not send the old selection. */
 unsigned drag_requests_before=drop_file_requests,selected_before=v.selected;
 drag_pointer(STY_POINTER_PRESS|1,500,390);drag_pointer(1,200,181);drag_pointer(STY_POINTER_RELEASE,900,450);
 gesture.sequence=++drag_seq;assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before&&v.selected==selected_before);
 drag_pointer(STY_POINTER_PRESS|1,200,181);drag_pointer(STY_POINTER_RELEASE,201,181);
 gesture.sequence=++drag_seq;assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before);
 drag_pointer(STY_POINTER_PRESS|1,200,181);drag_pointer(STY_POINTER_RELEASE,900,450);
 ++v.rows[v.selected].revision;gesture.sequence=++drag_seq;assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before);--v.rows[v.selected].revision;
 drag_pointer(STY_POINTER_PRESS|1,200,181);drag_pointer(STY_POINTER_RELEASE,900,450);
 gesture.sequence=drag_seq+2;assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before);
 /* A new explicit press supersedes a lost release; no stale pick survives. */
 drag_pointer(STY_POINTER_PRESS|1,200,181);drag_pointer(STY_POINTER_PRESS|1,500,390);drag_pointer(STY_POINTER_RELEASE,900,450);
 gesture.sequence=++drag_seq;assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before);
 assert(!drop_event(&gesture)&&drop_file_requests==drag_requests_before);
 /* Empty lines are gaps rather than illegal zero-glyph text runs. */
 preview_mock_len=3;memcpy(preview_mock_data,"\n\nx",3);load();v.selected=1;
 assert(key(0x1c,0)&&render()&&has_text("x")&&preview.next==3);
 assert(key(0x01,0));
 /* Verified real 2x2 bottom-up 24-bit BMP; exact sample orientation. */
 preview_mock_len=70;memset(preview_mock_data,0,sizeof preview_mock_data);
 uint8_t *b=preview_mock_data;b[0]='B';b[1]='M';sty_put32(b+2,70);sty_put32(b+10,54);sty_put32(b+14,40);
 sty_put32(b+18,2);sty_put32(b+22,2);b[26]=1;b[28]=24;
 b[54]=255; b[59]=255; b[63]=255; b[67]=255;
 load();v.selected=1;
 assert(key(0x1c,0)&&preview.image&&render()&&patch_count==16);
 assert(test_drag(&gesture)&&drop_sender.id==11&&drop_sender.total==70);
 assert(!drop_send_step()&&drop_sender.id&&drop_image_bytes==70&&!memcmp(drop_image,b,70));
 assert(!drop_send_step()&&drop_sender.id&&drop_notice==0);
 assert(drop_send_step()&&!drop_sender.id&&drop_sender.outcome==STY_DD_OK&&drop_notice==1);
 for(size_t i=0;i<sizeof drop_snapshot;i++)assert(!drop_snapshot[i]);
 drop_receipt_value=0;assert(test_drag(&gesture)&&!drop_send_step()&&drop_send_step()&&drop_notice==2);
 drop_receipt_error=STY_DD_STALE;assert(test_drag(&gesture)&&!drop_send_step()&&drop_send_step()&&drop_notice==3);
 drop_receipt_error=0;drop_receipt_value=1;drop_notice=0;
 assert(bmp_sample(&preview.content,&bmp,0,63)==0x0000ff);
 assert(bmp_sample(&preview.content,&bmp,63,63)==0xff0000);
 assert(bmp_sample(&preview.content,&bmp,0,0)==0x00ff00);
 assert(key(0x23,0)&&!preview.image&&preview.hex&&render()&&!patch_count);
 assert(key(0x23,0)&&preview.image&&render()&&patch_count==16);
 assert(key(0x01,0)&&!preview.image&&!bmp_pixels[0]);
 /* Actual thumbnail pixels use the verified broker snapshot, never file
  * extension alone. No preview history change, no extra reads on selection. */
 bmp_names=true;load();
 unsigned history_before=recent_count;uint64_t reads_before=serial;
 assert(toggle_view()&&v.tiles&&render()&&patch_count==ROWS-1&&serial>reads_before);
 assert(thumbnails[1].valid&&thumbnails[1].rgb[0]==0x00ff00&&recent_count==history_before);
 reads_before=serial;v.selected=2;assert(render()&&serial==reads_before&&patch_count==ROWS-1);
 preview_bad_id=true;load();assert(render()&&!patch_count&&!thumbnails[1].valid);
 preview_bad_id=false;bmp_names=false;assert(toggle_view()&&!v.tiles);load();v.selected=1;
 b[18]=255;load();v.selected=1;
 assert(key(0x1c,0)&&!preview.image&&preview.hex&&render()&&!patch_count);assert(key(0x01,0));
 /* Text offer cannot change the filesystem or search until explicit consent. */
 struct sty_event offer={.kind=STY_DROP,.code=STY_DROP_TEXT_OFFER,.size=8,.bytes={10}};
 assert(!drop_event(&offer)&&drop_cancels==1);
 assert(search_open()&&drop_event(&offer)&&drop_pending==10&&search.len==0&&render());
 struct sty_event cancelled_offer={.kind=STY_DROP,.code=STY_DROP_CANCEL_NOTICE,.size=8,.bytes={10}};
 assert(drop_event(&cancelled_offer)&&!drop_pending&&drop_notice==4&&search.active&&!search.len);
 assert(drop_event(&offer)&&drop_pending==10);
 assert(key(0x01,0)&&!drop_pending&&!search.len&&drop_cancels==2&&search.active);
 assert(drop_event(&offer));drop_finish_fail=true;
 assert(key(0x1c,0)&&!search.len&&drop_cancels==3);drop_finish_fail=false;
 assert(drop_event(&offer)&&key(0x1c,0)&&search.len==1&&search.query[0]=='b'&&drop_accepts==2&&drop_finishes==2);
 assert(key(0x01,0)&&!search.active&&edit_submissions==edits_before);
 /* Typed stream uses the actual search controller and shared SDK. No partial
  * query changes, including when a UTF-8 scalar is split across chunks. */
 struct sty_event stream_offer={.kind=STY_DROP,.code=STY_DROP_STREAM_OFFER,.size=8,.bytes={12}};
 assert(search_open());
 drop_stream_type=STY_DROP_IMAGE;assert(!drop_event(&stream_offer)&&!drop_pending&&!search.len);
 drop_stream_type=STY_DROP_UTF8;drop_stream_size=256;assert(!drop_event(&stream_offer)&&!drop_pending&&!search.len);
 drop_stream_size=3;assert(drop_event(&stream_offer)&&drop_pending==12&&key(0x1c,0)&&drop_receiving());
 assert(!key(0x1c,0)&&!pointer(200,150));
 for(unsigned i=0;i<30&&drop_receiving();i++){assert(!search.len);(void)drop_receive_step();}
 assert(!drop_receiving()&&drop_notice==1&&drop_reports==1&&search.len==3&&!memcmp(search.query,drop_stream_data,3));
 assert(!drop_used&&!drop_text[0]);
 assert(drop_event(&stream_offer)&&key(0x1c,0)&&drop_receiving());
 assert(!drop_receive_step()&&!drop_receive_step()&&!drop_receive_step()&&drop_used==1);
 assert(key(0x01,0)&&!drop_receiving()&&drop_notice==4&&search.len==3&&!drop_used);
 assert(drop_event(&stream_offer)&&key(0x1c,0));drop_prepare_fail=true;
 for(unsigned i=0;i<30&&drop_receiving();i++)(void)drop_receive_step();
 assert(!drop_receiving()&&drop_notice==2&&search.len==3&&drop_reports==1&&!drop_used);drop_prepare_fail=false;
 drop_stream_data[1]=0x20;assert(drop_event(&stream_offer)&&key(0x1c,0));
 for(unsigned i=0;i<30&&drop_receiving();i++)(void)drop_receive_step();
 assert(!drop_receiving()&&search.len==3&&drop_notice==2&&!drop_used);drop_stream_data[1]=0x90;
 assert(key(0x01,0)&&!search.active&&edit_submissions==edits_before);drop_notice=0;

 /* Named FILE offers use the system picker, not text or a raw disk token. */
 load();drop_stream_type=STY_DROP_FILE;drop_stream_size=8193;
 assert(drop_event(&stream_offer)&&drop_save==12&&drop_creates==1&&drop_busy());
 assert(!drop_save_step()&&drop_save==12&&!drop_notice);
 assert(key(0x01,0)&&!drop_save&&drop_notice==4);
 assert(drop_event(&stream_offer)&&drop_save==12&&drop_creates==2);
 struct sty_event save_cancel={.kind=STY_DROP,.code=STY_DROP_CANCEL_NOTICE,.size=8,.bytes={12}};
 assert(drop_event(&save_cancel)&&!drop_save&&drop_notice==4);
 drop_create_status=STY_DD_DENIED;assert(drop_event(&stream_offer)&&!drop_save&&drop_notice==2);drop_create_status=0;
 drop_stream_size=0;assert(drop_event(&stream_offer)&&drop_save==12);
 drop_save_status=STY_DD_OK;drop_save_value=0;assert(drop_save_step()&&!drop_save&&drop_notice==2);
 assert(drop_event(&stream_offer)&&drop_save==12);drop_save_status=STY_DD_STALE;
 assert(drop_save_step()&&!drop_save&&drop_notice==3);
 assert(drop_event(&stream_offer)&&drop_save==12);drop_save_status=STY_DD_OK;drop_save_value=1;
 assert(drop_save_step()&&!drop_save&&drop_notice==1);
 drop_notice=0;drop_stream_type=STY_DROP_UTF8;drop_stream_size=3;
 preview_mock_len=0;load();v.selected=1;uint64_t preview_serial=serial;
 assert(key(0x1c,0)&&preview.confirm&&!preview.id&&serial==preview_serial&&render());
 assert(key(0x01,0)&&!preview.active&&serial==preview_serial);
 preview_mock_total=UINT64_C(1099511627776);load();v.selected=1;
 assert(key(0x1c,0)&&preview.confirm&&key(0x1c,0)&&preview.id&&sty_le32(last_preview)==4);
 assert(!preview_step()&&preview.id&&key(0x01,0)&&preview.cancelling&&preview_mock_cancel);
 assert(preview_step()&&!preview.active&&!preview.content.count&&edit_submissions==edits_before);
 assert(key(0x1c,0)&&preview.confirm&&key(0x1c,0)&&preview.id);
 assert(!preview_step()&&preview_step()&&!preview.id&&preview.status==STY_F_OK&&preview.content.total==preview_mock_total&&preview.content.count==4096);
 assert(key(0x01,0));preview_mock_total=0;
 assert(recent_count==1);
 uint64_t saved_mount=recent[0].mount;recent[0].mount=99;
 assert(key(0x23,STY_MOD_CTRL)&&key(0x02,0)&&!preview.active&&v.computer&&v.scope_uncertain);
 assert(recent_count==1);recent[0].mount=saved_mount;
 assert(key(0x23,STY_MOD_CTRL)&&pointer(540,150)&&!recent_count&&render()&&has_text("История пуста"));
 assert(key(0x01,0)&&!quick);
 /* Real canonical profile wire, stable ID locators, non-primary exclusion. */
 static uint8_t saved_state[STY_EX_STATE_BYTES];
 state_root=1;state_mount=42;
 v.warm=true;v.tiles=true;
 pins[0]=(struct pin){.mount=42,.root=1,.depth=2};
 pins[0].ids[0]=7;pins[0].ids[1]=8;pins[0].len=1;pins[0].name[0]='b';
 pins[1]=pins[0];pins[1].slot=1;
 recent_count=2;
 recent[0]=(struct recent_file){.mount=42,.root=1,.id=9,.revision=2,.depth=1,.len=1,.parents={7},.name={'c'}};
 recent[1]=recent[0];recent[1].mount=99;
 state_encode(saved_state);
 assert(sty_le32(saved_state+16)==3);
 state_mount=43;v.warm=v.tiles=false;
 assert(state_decode(saved_state)&&v.warm&&v.tiles&&pins[0].mount==43&&pins[0].ids[0]==7);
 assert(pins[0].ids[1]==8&&pins[0].name[0]=='b'&&!pins[1].depth);
 assert(recent_count==1&&recent[0].mount==43&&recent[0].id==9&&recent[0].parents[0]==7);
 saved_state[STY_EX_STATE_BYTES-1]=1;v.warm=false;
 assert(!state_decode(saved_state)&&!v.warm&&recent_count==1);
 saved_state[STY_EX_STATE_BYTES-1]=0;
 sty_ex_put64(saved_state+STATE_HEADER+STATE_IDS+8,7);
 assert(!state_decode(saved_state)&&pins[0].ids[1]==8);
 /* V1 compatibility is an actual old packet, not V2 relabeled as V1. */
 memset(saved_state,0,sizeof saved_state);sty_put32(saved_state,UINT32_C(0x31535845));
 sty_put32(saved_state+4,1);sty_ex_put64(saved_state+8,1);
 uint8_t *old=saved_state+STATE_HEADER;sty_put32(old,1);sty_put32(old+4,1);
 sty_ex_put64(old+8,7);sty_ex_put64(old+STATE_IDS,7);old[STATE_V1_NAME]='a';
 assert(state_decode(saved_state)&&pins[0].depth==1&&pins[0].ids[0]==7);
 memset(pins,0,sizeof pins);memset(recent,0,sizeof recent);recent_count=0;
 for(unsigned i=0;i<PIN_MAX;++i){
  pins[i]=(struct pin){.mount=state_mount,.root=1,.depth=DEPTH,.len=255};
  memset(pins[i].name,'p',255);
  for(unsigned j=0;j<DEPTH;++j)pins[i].ids[j]=2+i*100+j;
 }
 recent_count=RECENT_MAX;
 for(unsigned i=0;i<RECENT_MAX;++i){
  recent[i]=(struct recent_file){.mount=state_mount,.root=1,.depth=DEPTH,.len=255,.id=900+i,.revision=1};
  memset(recent[i].name,'f',255);
  for(unsigned j=0;j<DEPTH;++j)recent[i].parents[j]=2+i*100+j;
 }
 state_encode(saved_state);
 assert(sty_le32(saved_state+4)==2&&state_decode(saved_state)&&recent_count==RECENT_MAX);
 assert(pins[2].depth==DEPTH&&pins[2].ids[DEPTH-1]==2+200+DEPTH-1&&pins[2].name[254]=='p');
 assert(recent[4].depth==DEPTH&&recent[4].parents[DEPTH-1]==2+400+DEPTH-1&&recent[4].name[254]=='f');
 uint8_t places[STY_EXPLORER_ROW_BYTES]={0};struct sty_ex_places decoded_places={0};
 sty_put32(places,1);sty_ex_put64(places+8,43);sty_ex_put64(places+16,2);
 sty_ex_put64(places+24,1);sty_ex_put64(places+32,7);sty_ex_put64(places+40,8);sty_ex_put64(places+48,9);
 assert(sty_ex_places_decode(places,sizeof places,&decoded_places)&&decoded_places.ids[0]==9&&!decoded_places.ids[1]);
 sty_ex_put64(places+56,9);assert(!sty_ex_places_decode(places,sizeof places,&decoded_places));
 sty_ex_put64(places+56,0);sty_put32(places,2);sty_ex_put64(places+24,8);sty_ex_put64(places+32,0);
 assert(sty_ex_places_decode(places,sizeof places,&decoded_places)&&decoded_places.root==8&&decoded_places.profile==8&&!decoded_places.container);
 sty_ex_put64(places+32,7);assert(!sty_ex_places_decode(places,sizeof places,&decoded_places));sty_ex_put64(places+32,0);
 sty_ex_put64(places+96,19);assert(!sty_ex_places_decode(places,sizeof places,&decoded_places));sty_ex_put64(places+96,0);
 sty_ex_put64(places+40,7);assert(!sty_ex_places_decode(places,sizeof places,&decoded_places));
 static uint8_t image_wire[STY_EX_SNAPSHOT_BYTES];struct sty_ex_image image_result;
 sty_put32(image_wire,5);sty_put32(image_wire+4,1024);sty_ex_put64(image_wire+8,9);
 sty_ex_put64(image_wire+16,1);sty_ex_put64(image_wire+24,19254);
 sty_put32(image_wire+32,80);sty_put32(image_wire+36,80);
 image_wire[40+1024]=123;image_wire[40+1025]=45;image_wire[40+1026]=67;
 assert(sty_ex_image_decode(image_wire,sizeof image_wire,&image_result)&&image_result.width==80);
 preview.content.image_width=image_result.width;preview.content.image_height=image_result.height;
 memcpy(preview.content.data,image_wire+40,4096);preview.content.count=1024;preview.content.total=19254;
 assert(bmp_decode(&preview.content,&bmp)&&bmp.sampled&&bmp_sample(&preview.content,&bmp,0,0)==0x7b2d43);
 preview_wipe();assert(!preview.content.image_width&&!preview.content.data[1024]);
 sty_put32(image_wire+32,0);assert(!sty_ex_image_decode(image_wire,sizeof image_wire,&image_result));
 uint8_t copy_out[255],long_copy[255];
 unsigned copy_len=copy_name((const uint8_t *)"report.txt",10,true,100,copy_out);
 assert(copy_len==16&&!memcmp(copy_out,"report (100).txt",16));
 copy_len=copy_name((const uint8_t *)"a",1,false,UINT64_MAX,copy_out);
 assert(copy_len==24&&!memcmp(copy_out,"a (18446744073709551615)",24));
 for(unsigned i=0;i<250;i+=2){long_copy[i]=0xd0;long_copy[i+1]=0x90;}
 memcpy(long_copy+250,"x.txt",5);
 copy_len=copy_name(long_copy,255,true,100,copy_out);
 assert(copy_len<=255&&copy_len>240&&sty_ex_name(copy_out,copy_len)&&!memcmp(copy_out+copy_len-10," (100).txt",10));
 edit=(struct edit_dialog){.op=STY_EX_RENAME,.len=3,.name={'a','b','c'}};
 assert(key(0x1e,STY_MOD_CTRL)&&edit.select_all&&edit.len==3);
 assert(!edit_text((const uint8_t *)"/",1)&&edit.select_all&&edit.len==3);
 assert(edit_text((const uint8_t *)"new",3)&&!edit.select_all&&edit.len==3&&!memcmp(edit.name,"new",3));
 assert(key(0x1e,STY_MOD_CTRL)&&edit_backspace()&&!edit.len&&!edit.select_all);
 edit_cancel();
 /* Native controller's real navigation/state/search code against 70 levels.
  * No enlarged fixture array; actual graph verification is separately tested. */
 v=(struct view){0};edit=(struct edit_dialog){0};search_close();preview_close();
 quick=quick_known=quick_recent=false;actions=false;memset(pins,0,sizeof pins);memset(recent,0,sizeof recent);recent_count=0;
 deep_mock=true;tree_mock=multi_mock=common_names=reverse_names=shift_folder=child_file=bmp_names=known_mock=false;
 changed_receipt=false;dir=mock_slot=0;load();assert(v.status==STY_F_OK&&v.count==1);
 for(unsigned i=0;i<70;++i){assert(open_selected()&&v.depth==i+1&&v.location.directory==i+2&&v.status==STY_F_OK);}
 assert(v.graph&&v.deep.depth==71&&v.deep.current==71&&v.deep.len==1&&v.deep.name[0]=='n');
 assert(v.rows[0].id==1000&&v.rows[0].kind==1);
 for(unsigned i=0;i<70;++i){change_directory(true);assert(v.status==STY_F_OK&&v.depth==69-i);}
 for(unsigned i=0;i<70;++i){forward();assert(v.status==STY_F_OK&&v.depth==i+1);}
 changed_receipt=true;deep_stale_once=true;refresh();assert(v.status==STY_F_OK&&v.depth==70&&v.location.sequence==2);
 assert(pin_toggle()&&pins[0].graph&&pins[0].depth==70);recent_record(&v.rows[0]);
 assert(recent[0].graph&&recent[0].depth==70&&recent[0].id==1000);
 state_root=1;state_mount=1;state_encode(saved_state);assert(sty_le32(saved_state+4)==3);
 assert(state_decode(saved_state)&&pins[0].graph&&pins[0].depth==70&&recent[0].graph&&recent[0].depth==70);
 saved_state[STATE_HEADER+STATE_IDS+40]=1;assert(!state_decode(saved_state));saved_state[STATE_HEADER+STATE_IDS+40]=0;
 assert(pin_open(0)&&v.status==STY_F_OK&&v.depth==70&&v.location.directory==71);
 preview_mock_len=1;preview_mock_data[0]='Z';assert(recent_open(0)&&v.depth==70&&preview.active&&preview.status==STY_F_OK);preview_close();
 /* Global traversal and exact parent reopening, with a stale chain refusal. */
 changed_receipt=false;computer();assert(search_open()&&search_text((const uint8_t *)"z",1)&&search_start(false));
 for(unsigned steps=0;search.running;++steps){assert(steps<160&&search_step());}
 assert(search.complete&&search.count==1&&search.checked==71&&search.hits[0].depth==70&&search.hits[0].parent.current==71);
 assert(search_locate(0)&&v.graph&&v.depth==70&&v.rows[v.selected].id==1000);
 computer();assert(search_open()&&search_text((const uint8_t *)"z",1)&&search_start(false));while(search.running)assert(search_step());
 search.hits[0].parent.proof[0]^=1;assert(search_locate(0)&&v.computer&&v.scope_uncertain&&edit.result==STY_F_STALE);
 /* Cold workspace admission may begin at a nested directory. Its first
  * page must not become a new root; back navigation remains possible. */
 search_close();preview_close();v=(struct view){0};dir=3;deep_mock=true;changed_receipt=false;
 initial_load();assert(v.status==STY_F_OK&&v.root_id==1&&v.location.directory==4&&v.depth==3&&v.graph&&v.deep.current==4);
 change_directory(true);assert(v.status==STY_F_OK&&v.depth==2&&v.location.directory==3);
 change_directory(true);change_directory(true);assert(v.status==STY_F_OK&&!v.depth&&v.root_id==1&&v.location.directory==1);
 v=(struct view){0};initial_load();assert(v.status==STY_F_OK&&!v.depth&&!v.graph&&v.root_id==1);
 /* Scoped catalog remount: authenticated places and page/path receipts
  * must agree before old primary locators follow the new mount. */
 rebind_mock=known_mock=true;deep_mock=false;dir=0;
 v=(struct view){.root_id=28,.location={1,1,28}};state_profile=true;state_mount=1;state_root=28;
 quick=quick_known=quick_recent=false;clipboard=(struct edit_dialog){0};
 pins[0]=(struct pin){.mount=1,.root=28,.depth=1,.ids={29}};
 pins[1]=(struct pin){.mount=1,.root=28,.depth=1,.slot=1,.ids={29}};
 recent_count=1;recent[0]=(struct recent_file){.mount=1,.root=28,.id=30,.depth=1};
 rebind_page_mount=3;assert(known_show()&&!known_profile&&state_mount==1&&v.location.mount==1);
 rebind_page_mount=2;rebind_path_root=31;assert(known_show()&&!known_profile&&state_mount==1&&v.location.mount==1);
 rebind_path_root=28;assert(known_show()&&known_profile&&known[0].id==29&&state_mount==2&&v.location.mount==2);
 assert(pins[0].mount==2&&pins[1].mount==1&&recent[0].mount==2);
 assert(known_open(0)&&v.status==STY_F_OK&&v.depth==1&&v.location.directory==29);
 /* The user may refresh before invoking Known Places. The current view
  * already has a fresh mount while cached profile locators still have the
  * previous mount. A third, unrelated mount must never be accepted. */
 dir=0;v=(struct view){.root_id=28,.location={2,2,28}};
 rebind_page_mount=rebind_places_mount=3;
 refresh();assert(v.status==STY_F_OK&&v.location.mount==3&&state_mount==2);
 v.location.mount=4;
 assert(known_show()&&!known_profile&&state_mount==2&&pins[0].mount==2);
 v.location.mount=3;
 assert(known_show()&&known_profile&&known[0].id==29&&state_mount==3);
 assert(pins[0].mount==3&&pins[1].mount==1&&recent[0].mount==3);
 assert(known_open(0)&&v.status==STY_F_OK&&v.depth==1&&v.location.directory==29);
 /* A protected edit receipt alone must not authorize a new mount.
  * Require the matching profile, current page and root proof. */
 dir=0;v=(struct view){.root_id=28,.location={3,1,28}};
 state_mount=3;state_root=28;state_profile=true;
 quick=quick_known=quick_recent=false;
 rebind_page_mount=rebind_places_mount=4;rebind_path_root=31;
 edit=(struct edit_dialog){.op=STY_EX_RENAME,.at=v.location};
 memset(wire,0,STY_EX_RECEIPT_BYTES);
 sty_ex_put64(wire,4);sty_ex_put64(wire+8,2);sty_ex_put64(wire+16,28);
 assert(edit_finish(STY_F_OK,true)&&edit.result==STY_F_UNCERTAIN);
 assert(state_mount==3&&pins[0].mount==3&&recent[0].mount==3);

 /* No sequence advance means no evidence of a protected edit. */
 v=(struct view){.root_id=28,.location={3,2,28}};
 rebind_path_root=28;
 edit=(struct edit_dialog){.op=STY_EX_RENAME,.at=v.location};
 memset(wire,0,STY_EX_RECEIPT_BYTES);
 sty_ex_put64(wire,4);sty_ex_put64(wire+8,2);sty_ex_put64(wire+16,28);
 assert(edit_finish(STY_F_OK,true)&&edit.result==STY_F_UNCERTAIN);
 assert(state_mount==3&&pins[0].mount==3);

 /* Exact matching proof preserves successful native edit semantics and
  * updates only the primary profile's cached locators. */
 v=(struct view){.root_id=28,.location={3,1,28}};
 edit=(struct edit_dialog){.op=STY_EX_RENAME,.at=v.location};
 memset(wire,0,STY_EX_RECEIPT_BYTES);
 sty_ex_put64(wire,4);sty_ex_put64(wire+8,2);sty_ex_put64(wire+16,28);
 assert(edit_finish(STY_F_OK,true)&&edit.result==STY_F_OK);
 assert(v.location.mount==4&&state_mount==4&&pins[0].mount==4&&
        recent[0].mount==4&&pins[1].mount==1);
 /* Separate permanent deletion intent: neither Shift+Delete nor changing
  * the ordinary confirmation submits the operation until confirmation. */
 rebind_mock=known_mock=false;dir=0;deep_mock=false;bad_receipt=false;
 quick=quick_known=quick_recent=false;state_profile=false;edit=(struct edit_dialog){0};
 v=(struct view){0};load();v.selected=1;allow_edit=true;edit_response=0;
 const unsigned prior_submissions=edit_submissions;
 assert(key(0x153,STY_MOD_SHIFT)&&edit.op==STY_EX_DELETE_PERMANENT);
 assert(render()&&has_text("Удалить без возможности восстановления?"));
 assert(!edit_text((const uint8_t *)"x",1)&&!edit_backspace());
 assert(key(0x01,0)&&!edit.op&&edit_submissions==prior_submissions);
 assert(key(0x153,0)&&edit.op==STY_EX_DELETE);
 assert(render()&&has_text("Удалить без возможности восстановления"));
 assert(pointer(220,310)&&edit.op==STY_EX_DELETE_PERMANENT);
 assert(edit_submissions==prior_submissions);
 assert(render()&&has_text("Удалить без возможности восстановления?"));
 assert(pointer(400,265)&&!edit.op&&edit_submissions==prior_submissions);
 assert(key(0x153,0)&&edit.op==STY_EX_DELETE);
 assert(key(0x153,STY_MOD_SHIFT)&&edit.op==STY_EX_DELETE_PERMANENT);
 assert(edit_submissions==prior_submissions&&key(0x1c,0));
 assert(!edit.op&&edit.result==STY_F_OK&&edit_submissions==prior_submissions+1);
 assert(sty_le32(last_edit)==1&&sty_le32(last_edit+4)==STY_EX_DELETE_PERMANENT&&
        !sty_le32(last_edit+12));
 nr=16;overflow=false;rect(0,0,1,1,0);assert(overflow&&nr==16);
 nt=STY_TEXT_RUNS;overflow=false;label(0,0,10,0,0,"a");assert(overflow&&nt==STY_TEXT_RUNS);
 return 0;
}
