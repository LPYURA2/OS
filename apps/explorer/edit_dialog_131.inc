/* User-side namespace controller. No authority is created here.
 * Confirmations bind the exact listing receipt, ordinal, ID and revision. */
static struct edit_dialog {
 struct sty_ex_receipt at;
 uint64_t ordinal,id,revision,result;
 unsigned op,len,ancestor,slot,conflict_kind;
 bool notice,partial_tree,partial_move,skipped,replace,select_all;
 uint8_t name[255];
 struct folder_label folder;
} edit,clipboard;
static uint8_t edit_wire[STY_EX_EDIT_BYTES];
static uint64_t transfer_id;
static struct sty_ex_progress transfer_progress;
static bool transfer_cancelling,transfer_paused;
static uint8_t progress_wire[STY_EX_PROGRESS_BYTES];
static bool edit_is_removal(unsigned operation)
{
    return operation == STY_EX_DELETE || operation == STY_EX_DELETE_PERMANENT;
}

static bool begin_edit(unsigned op){
 if(edit.op||v.computer||v.properties||v.status!=STY_F_OK||
    op<STY_EX_NEW_FILE||(op>STY_EX_MARK_MOVE&&op!=STY_EX_DELETE_PERMANENT)||(op==STY_EX_MOVE_UP&&!v.depth)||
    !v.location.mount||!v.location.sequence||!v.location.directory)return false;
 bool create=op<=STY_EX_NEW_DIR;
 if(!create&&(v.selected>=v.count||v.first>UINT64_MAX-v.selected))return false;
 if(op==STY_EX_COPY_FILE&&v.rows[v.selected].kind!=1)return false;
 edit=(struct edit_dialog){.at=v.location,.op=op,.slot=v.active_volume,.folder=current_folder()};
 if(!create){
  const struct sty_explorer_row *r=&v.rows[v.selected];
  edit.ordinal=v.first+v.selected;edit.id=r->id;edit.revision=r->revision;
  edit.len=r->name_bytes;
  for(unsigned i=0;i<edit.len;++i)edit.name[i]=r->name[i];
 }
 return true;
}
static bool begin_move(bool to_root){
 if(!begin_edit(STY_EX_MOVE_UP))return false;
 edit.ancestor=to_root?0:v.depth-1;return true;
}
static bool begin_paste(void){
 if(edit.op||v.computer||v.properties||v.status!=STY_F_OK||!clipboard.op)return false;
 bool cross=clipboard.slot!=v.active_volume;
 if(cross?(clipboard.op!=STY_EX_MARK_COPY&&clipboard.op!=STY_EX_MARK_MOVE):(clipboard.at.mount!=v.location.mount||clipboard.at.sequence!=v.location.sequence)){
  clipboard=(struct edit_dialog){0};edit.result=STY_F_STALE;edit.notice=true;return true;
 }
 edit=clipboard;edit.at=v.location;edit.op=cross?STY_EX_CROSS_PASTE:STY_EX_PASTE;edit.notice=false;return true;
}
static bool edit_text(const uint8_t *p,size_t n){
 if(!edit.op||(edit_is_removal(edit.op)||edit.op==STY_EX_MOVE_UP)||!n||n>sizeof edit.name-(edit.select_all?0:edit.len))return false;
 for(size_t i=0;i<n;){
  uint32_t cp;size_t k;
  if(!sty_utf8_next(p+i,n-i,&cp,&k)||cp<32||(cp>=127&&cp<=159)||cp=='/'||cp==92)return false;
  i+=k;
 }
 if(edit.select_all){edit.len=0;edit.select_all=false;}
 for(size_t i=0;i<n;++i)edit.name[edit.len++]=p[i];
 edit.notice=false;edit.replace=false;return true;
}
static bool edit_backspace(void){
 if(!edit.op||(edit_is_removal(edit.op)||edit.op==STY_EX_MOVE_UP)||!edit.len)return false;
 if(edit.select_all){edit.len=0;edit.select_all=false;}
 else do{--edit.len;}while(edit.len&&(edit.name[edit.len]&0xc0)==0x80);
 edit.notice=false;edit.replace=false;return true;
}
/* A denied request is a name conflict only if exact snapshot and actual
 * destination name are independently observed. No inferred permission. */
static uint64_t edit_name_lookup(const uint8_t *name,unsigned len,unsigned *kind){
 if(!sty_ex_lookup_encode(edit_wire,sizeof edit_wire,edit.at,name,len))return STY_F_INVALID;
 struct sty_reply q=sty_ex_lookup_submit(edit_wire,sizeof edit_wire);
 if(q.status!=STY_F_OK)return q.status;
 if(!q.value)return STY_F_CORRUPT;
 uint64_t rc;
 do{rc=sty_explorer_take(q.value,wire,STY_EXPLORER_ROW_BYTES).status;if(rc==STY_F_BUSY)(void)sty_yield();}while(rc==STY_F_BUSY);
 if(rc!=STY_F_OK)return rc;
 struct sty_explorer_row row;
 if(!sty_explorer_decode(wire,STY_EXPLORER_ROW_BYTES,&row)||row.name_bytes!=len)return STY_F_CORRUPT;
 for(unsigned i=0;i<len;++i)if(row.name[i]!=name[i])return STY_F_STALE;
 if(kind)*kind=row.kind;
 return STY_F_OK;
}
static bool edit_conflict(void){
 if(edit_is_removal(edit.op)||edit.op==STY_EX_MOVE_UP||edit.op==STY_EX_MARK_COPY||edit.op==STY_EX_MARK_MOVE)return false;
 edit.conflict_kind=0;edit.replace=false;
 return edit_name_lookup(edit.name,edit.len,&edit.conflict_kind)==STY_F_OK;
}
static bool copy_transfer(void);
static bool conflict_choices(void){return edit.op&&edit.notice&&edit.result==STY_F_DENIED&&copy_transfer();}
static bool conflict_replace_available(void){return conflict_choices()&&edit.revision&&edit.conflict_kind==1;}
static bool conflict_replace(void){
 if(!conflict_replace_available())return false;
 edit.replace=true;edit.notice=false;return true;
}
static bool conflict_skip(void){
 if(!conflict_choices())return false;
 clipboard=(struct edit_dialog){0};
 edit=(struct edit_dialog){.result=STY_F_CANCELLED,.notice=true,.skipped=true};
 return true;
}
/* Compose a distinct copy name without a two-digit counter ceiling.
 * Preserve the extension and the longest valid UTF-8 stem that fits. */
static unsigned copy_name(const uint8_t *name,unsigned len,bool file,uint64_t number,uint8_t out[255]){
 if(!sty_ex_name(name,len)||number<2)return 0;
 unsigned split=len;
 if(file)for(unsigned i=1;i+1<len;++i)if(name[i]=='.')split=i;
 uint8_t digits[20];unsigned nd=0;
 do{digits[nd++]=(uint8_t)('0'+number%10);number/=10;}while(number);
 unsigned suffix=nd+3,ext=len-split;
 if(ext+suffix>=255)return 0;
 unsigned stem=split;
 if(stem>255-ext-suffix){
  stem=255-ext-suffix;
  while(stem&&(name[stem]&0xc0)==0x80)--stem;
 }
 if(!stem)return 0;
 unsigned n=0;
 for(unsigned i=0;i<stem;++i)out[n++]=name[i];
 out[n++]=' ';out[n++]='(';
 while(nd)out[n++]=digits[--nd];
 out[n++]=')';
 for(unsigned i=split;i<len;++i)out[n++]=name[i];
 return sty_ex_name(out,n)?n:0;
}
/* Offer a verified unused name; never submit or overwrite automatically.
 * The broker still validates the exact destination receipt at confirmation. */
static bool conflict_keep_both(void){
 if(!conflict_choices())return false;
 uint8_t candidate[255];
 for(uint64_t number=2;;++number){
  unsigned n=copy_name(edit.name,edit.len,edit.revision!=0,number,candidate);
  if(!n){edit.result=STY_F_INVALID;return true;}
  uint64_t rc=edit_name_lookup(candidate,n,0);
  if(rc==STY_F_OK){if(number==UINT64_MAX)break;(void)sty_yield();continue;}
  if(rc!=STY_F_END){edit.result=rc;return true;}
  for(unsigned i=0;i<n;++i)edit.name[i]=candidate[i];
  edit.len=n;edit.notice=false;edit.select_all=false;return true;
 }
 edit.result=STY_F_FULL;return true;
}
static void edit_cancel(void){edit=(struct edit_dialog){0};}
static bool edit_finish(uint64_t result,bool admitted){
 if(result==STY_F_OK){
  struct sty_ex_receipt receipt;
  if(!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&receipt)||
     receipt.directory!=edit.at.directory||receipt.sequence<edit.at.sequence){
   result=STY_F_UNCERTAIN;
  }else if(receipt.mount!=edit.at.mount){
   if(!accept_rebound_edit_receipt(&receipt))result=STY_F_UNCERTAIN;
  }else v.location=receipt;
 }
 /* No automatic retry. A transaction receipt is not a fresh listing. */
 if(admitted&&result==STY_F_DENIED&&edit_conflict()){
  edit.result=result;edit.notice=true;return true;
 }
 bool partial_move=result==STY_F_UNCERTAIN&&edit.op==STY_EX_CROSS_PASTE&&clipboard.op==STY_EX_MARK_MOVE;
 if(result==STY_F_OK){
  if(edit.op==STY_EX_MARK_COPY||edit.op==STY_EX_MARK_MOVE)clipboard=edit;
  else clipboard=(struct edit_dialog){0};
 }else if(result==STY_F_STALE||result==STY_F_UNCERTAIN||result==STY_F_CANCELLED)clipboard=(struct edit_dialog){0};
 bool partial_tree=(result==STY_F_CANCELLED||result==STY_F_UNCERTAIN||result==STY_F_STALE)&&
  (edit.op==STY_EX_PASTE||edit.op==STY_EX_CROSS_PASTE)&&!edit.revision;
 edit=(struct edit_dialog){.result=result,.notice=true,.partial_tree=partial_tree,.partial_move=partial_move};
 if(result==STY_F_OK)v.first=0;
 load();return true;
}
static bool transfer_sample(void){
 struct sty_reply q=sty_ex_progress(transfer_id,progress_wire,sizeof progress_wire);
 struct sty_ex_progress p;
 if(q.status!=STY_F_OK||!sty_ex_progress_decode(progress_wire,sizeof progress_wire,&p)||
    p.sequence<edit.at.sequence||p.sequence<transfer_progress.sequence||
    p.done<transfer_progress.done||p.bytes_done<transfer_progress.bytes_done||
    (transfer_progress.total&&(p.total!=transfer_progress.total||p.bytes_total!=transfer_progress.bytes_total)))return false;
 bool changed=p.sequence!=transfer_progress.sequence||p.done!=transfer_progress.done||
  p.bytes_done!=transfer_progress.bytes_done||p.total!=transfer_progress.total;
 transfer_progress=p;return changed;
}
static bool transfer_step(void){
 if(!transfer_id)return false;
 if(transfer_sample())return true;
 uint64_t result=sty_explorer_take(transfer_id,wire,STY_EX_RECEIPT_BYTES).status;
 if(result==STY_F_BUSY)return false;
 transfer_id=0;transfer_cancelling=transfer_paused=false;transfer_progress=(struct sty_ex_progress){0};
 return edit_finish(result,true);
}
static bool transfer_cancel(void){
 if(!transfer_id||transfer_cancelling)return false;
 uint64_t status=sty_ex_cancel(transfer_id).status;
 if(status==STY_F_OK){transfer_cancelling=true;return true;}
 /* END means the final receipt won the race; never claim cancellation. */
 return transfer_step();
}
static bool transfer_pause(void){
 if(!transfer_id||transfer_cancelling)return false;
 uint64_t status=sty_ex_pause(transfer_id,!transfer_paused).status;
 if(status==STY_F_OK){transfer_paused=!transfer_paused;(void)transfer_sample();return true;}
 return transfer_step();
}
static bool directory_paste(void){return (edit.op==STY_EX_PASTE||edit.op==STY_EX_CROSS_PASTE)&&(clipboard.op==STY_EX_MARK_COPY||edit.op==STY_EX_CROSS_PASTE)&&!edit.revision;}
static bool copy_transfer(void){return edit.op==STY_EX_COPY_FILE||edit.op==STY_EX_CROSS_PASTE||(edit.op==STY_EX_PASTE&&clipboard.op==STY_EX_MARK_COPY);}
/* Exact floor(width*done/total), even for UINT64_MAX-sized files.
 * Accumulate the fractional numerator without multiplying or overflowing. */
static unsigned transfer_fill(uint64_t done,uint64_t total,unsigned width){
 if(!total)return 0;
 if(done>=total)return width;
 uint64_t rem=0;unsigned fill=0;
 for(unsigned i=0;i<width;++i){
  if(rem>=total-done){rem-=total-done;++fill;}else rem+=done;
 }
 return fill;
}
static bool edit_confirm_mode(bool paused){
 if(!edit.op||(paused&&!copy_transfer()))return false;
 const bool remove=edit_is_removal(edit.op);
 bool encoded=edit.replace?sty_ex_edit_encode_replace(edit_wire,sizeof edit_wire,edit.op,edit.ancestor,edit.at,
    edit.ordinal,edit.id,edit.revision,edit.name,edit.len,paused):
    (paused?sty_ex_edit_encode_paused:sty_ex_edit_encode)(edit_wire,sizeof edit_wire,edit.op,edit.ancestor,edit.at,
    edit.ordinal,edit.id,edit.revision,remove?0:edit.name,remove?0:edit.len);
 if(!encoded){
  edit.result=STY_F_INVALID;edit.notice=true;return true;
 }
 struct sty_reply q=sty_ex_edit_submit(edit_wire,sizeof edit_wire);
 bool admitted=q.status==STY_F_OK&&q.value;
 uint64_t result=q.status;
 for(unsigned i=0;i<sizeof edit_wire;++i)edit_wire[i]=0;
 if(admitted&&copy_transfer()){
  transfer_id=q.value;transfer_progress=(struct sty_ex_progress){0};transfer_cancelling=transfer_paused=false;
  if(paused)return transfer_pause();
  (void)transfer_sample();return true;
 }
 if(result==STY_F_OK){
  if(!q.value)result=STY_F_UNCERTAIN;
  else do{
   result=sty_explorer_take(q.value,wire,STY_EX_RECEIPT_BYTES).status;
   if(result==STY_F_BUSY)(void)sty_yield();
  }while(result==STY_F_BUSY);
 }
 return edit_finish(result,admitted);
}

static bool edit_confirm(void){return edit_confirm_mode(false);}
static bool mark_file(bool move){
 if(!begin_edit(move?STY_EX_MARK_MOVE:STY_EX_MARK_COPY))return false;
 clipboard=(struct edit_dialog){0};return edit_confirm();
}
static const char *edit_status(void){
 switch(edit.result){
 case STY_F_OK:return "Операция завершена";
 case STY_F_INVALID:return "Недопустимое имя или операция";
 case STY_F_DENIED:return "Нет разрешения на изменение";
 case STY_F_STALE:return edit.partial_tree?"Копия не завершена — заново выберите источник":"Данные изменились — F5";
 case STY_F_FULL:return "Недостаточно места или ресурсов";
 case STY_F_UNCERTAIN:return edit.partial_move?"Проверьте оба тома — перенос не подтверждён":edit.partial_tree?"Неполная копия скрыта — проверить том":"Не завершено — проверить том (F5)";
 case STY_F_BUSY:return "Служба занята";
 case STY_F_IO:return "Ошибка дисковой операции";
 case STY_F_CANCELLED:return edit.skipped?"Объект пропущен":edit.partial_tree?"Отменено; неполная копия скрыта":"Копирование отменено";
 default:return "Операция не выполнена";
 }
}
