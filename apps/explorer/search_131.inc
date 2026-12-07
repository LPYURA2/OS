/* Scoped read-only search. Local mode keeps its current directory;
 * Computer mode walks only admitted volume roots. Each worker step
 * consumes one real page or navigation boundary. Cached paths are not grants. */
enum { SEARCH_MAX=255,SEARCH_ROWS=5 };
struct search_hit {struct sty_ex_receipt root;unsigned slot;uint64_t depth;struct sty_ex_path parent;struct folder_label folder;};
static void search_scope_changed(void);
static struct search_view {
 struct sty_ex_receipt at;
 struct sty_explorer_row rows[SEARCH_ROWS];
 uint64_t cursor,checked,status,ordinals[SEARCH_ROWS],bound_ordinal;
 struct sty_explorer_row bound;
 unsigned len,count,selected,sort;
 bool active,running,complete,more,bounded,reverse,global,opened,poll;
 unsigned scan_slot,unavailable;uint64_t scan_depth,scan_cursor;
 struct sty_ex_receipt scan_root,scan_at;
 struct sty_ex_path scan_path;
 struct search_hit hits[SEARCH_ROWS];
 uint8_t query[SEARCH_MAX];
} search;
static struct sty_explorer_row search_page[STY_EX_PAGE_ROWS];
static bool search_same(struct sty_ex_receipt a,struct sty_ex_receipt b){
 return a.mount==b.mount&&a.sequence==b.sequence&&a.directory==b.directory;
}
static uint32_t search_fold(uint32_t c){
 if(c>='A'&&c<='Z')return c+32;
 if(c>=0x410&&c<=0x42f)return c+32;
 if(c==0x401)return 0x451;
 return c;
}
static bool search_match(const uint8_t *name,size_t n,const uint8_t *q,size_t m){
 if(!m)return false;
 for(size_t start=0;start<n;){
  uint32_t cp;size_t advance;
  if(!sty_utf8_next(name+start,n-start,&cp,&advance))return false;
  size_t i=start,j=0;
  while(i<n&&j<m){
   uint32_t a,b;size_t x,y;
   if(!sty_utf8_next(name+i,n-i,&a,&x)||!sty_utf8_next(q+j,m-j,&b,&y))return false;
   if(search_fold(a)!=search_fold(b))break;
   i+=x;j+=y;
  }
  if(j==m)return true;
  start+=advance;
 }
 return false;
}
static void search_stop(void){
 if(search.poll){(void)sty_ex_search_poll(false);search.poll=false;}
 search.running=false;
}
static void search_close(void){search_stop();search=(struct search_view){0};}
static bool search_open(void){
 if(edit.op||search.active||v.status!=STY_F_OK||
    (v.computer?!v.disk_count:(!v.location.mount||!v.location.sequence||!v.location.directory)))return false;
 search=(struct search_view){.at=v.location,.active=true,.global=v.computer};return true;
}
static bool search_text(const uint8_t *p,size_t n){
 if(!search.active||search.sort||search.running||!n||n>sizeof search.query-search.len)return false;
 for(size_t i=0;i<n;){
  uint32_t cp;size_t k;
  if(!sty_utf8_next(p+i,n-i,&cp,&k)||cp<32||(cp>=127&&cp<=159))return false;
  i+=k;
 }
 for(size_t i=0;i<n;++i)search.query[search.len++]=p[i];
 search.count=0;search.complete=search.more=false;search.status=STY_F_OK;return true;
}
static bool search_backspace(void){
 if(!search.active||search.running||!search.len)return false;
 do{--search.len;}while(search.len&&(search.query[search.len]&0xc0)==0x80);
 search.count=0;search.complete=search.more=false;search.status=STY_F_OK;return true;
}
/* Total ordering uses names, byte length, ID and original ordinal as
 * deterministic tie breakers. Folders before files for either sort direction. */
static int search_compare(const struct sty_explorer_row *a,uint64_t ao,const struct sty_explorer_row *b,uint64_t bo){
 if(a->kind!=b->kind)return a->kind==2?-1:1;
 int c=0;
 if(search.sort==2&&a->bytes!=b->bytes)c=a->bytes<b->bytes?-1:1;
 for(unsigned i=0,j=0;!c&&(i<a->name_bytes||j<b->name_bytes);){
  if(i==a->name_bytes||j==b->name_bytes){c=i==a->name_bytes?-1:1;break;}
  uint32_t x,y;size_t nx,ny;
  if(!sty_utf8_next(a->name+i,a->name_bytes-i,&x,&nx)||!sty_utf8_next(b->name+j,b->name_bytes-j,&y,&ny))break;
  x=search_fold(x);y=search_fold(y);
  if(x!=y)c=x<y?-1:1;
  i+=(unsigned)nx;j+=(unsigned)ny;
 }
 if(!c&&a->id!=b->id)c=a->id<b->id?-1:1;
 if(!c&&ao!=bo)c=ao<bo?-1:1;
 return search.reverse?-c:c;
}
static void search_insert(const struct sty_explorer_row *a,uint64_t ordinal){
 if(search.bounded&&search_compare(a,ordinal,&search.bound,search.bound_ordinal)<=0)return;
 unsigned i=0;
 while(i<search.count&&search_compare(a,ordinal,&search.rows[i],search.ordinals[i])>0)++i;
 if(search.count==SEARCH_ROWS){search.more=true;if(i==SEARCH_ROWS)return;}
 else ++search.count;
 for(unsigned j=search.count-1;j>i;--j){search.rows[j]=search.rows[j-1];search.ordinals[j]=search.ordinals[j-1];}
 search.rows[i]=*a;search.ordinals[i]=ordinal;
}
static bool search_start(bool next){
 if(!search.active||search.running||(!search.sort&&!search.len)||(next&&!search.more))return false;
 if(search.sort){
  search.bounded=next;
  if(next){search.bound=search.rows[search.count-1];search.bound_ordinal=search.ordinals[search.count-1];}
  search.cursor=search.checked=0;
 }else if(!next){search.cursor=0;search.checked=0;}
 if(search.global&&!next){
  search.scan_slot=search.scan_depth=search.unavailable=0;search.opened=false;
  search.checked=0;search_scope_changed();
 }
 const uint64_t rc=sty_ex_search_poll(true).status;
 if(rc!=STY_F_OK){search.status=rc;search.count=0;search.complete=search.more=false;return true;}
 search.poll=true;
 search.count=search.selected=0;search.complete=search.more=false;search.status=STY_F_OK;search.running=true;
 return true;
}
static void search_error(uint64_t status){
 search_stop();search.status=status;search.count=0;search.complete=search.more=false;
}
/* Stackless depth-first traversal. The exact parent and visible ordinal
 * returned by the scoped broker allow resuming the parent without a depth
 * array. A result retains one compact parent chain, never a permission. */
static bool scan_path(void){
 if(!search.scan_path.depth){
  uint64_t rc=path_request_at(4,0,&search.scan_path,search.scan_root.directory,search.scan_at);
  if(rc!=STY_F_OK){search_error(rc);return false;}
 }
 if(search.scan_path.current!=search.scan_at.directory||search.scan_path.depth!=search.scan_depth+1){search_error(STY_F_STALE);return false;}
 return true;
}
static bool global_step(void){
 if(!search.opened){
  if(search.scan_slot>=v.disk_count){search_stop();search.complete=true;return true;}
  unsigned slot=search.scan_slot,count=v.disk_count;
  if(!disk_cached(slot))disk_page(slot);
  if(v.disk_count!=count||!disk_cached(slot)){search_error(STY_F_STALE);return true;}
  unsigned local=slot-v.disk_first;
  if(v.disk_status[local]!=STY_F_OK){++search.unavailable;++search.scan_slot;return true;}
  uint64_t rc=select_mount(slot,v.disks[local].mount);
  if(rc!=STY_F_OK){search_error(rc);return true;}
  if(!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&search.scan_root)){
   search_error(STY_F_CORRUPT);return true;
  }
  if(search.scan_root.mount!=v.disks[local].mount||search.scan_root.sequence!=v.disks[local].sequence){
   search_error(STY_F_STALE);return true;
  }
  search.opened=true;search.scan_depth=0;search.scan_cursor=0;search.scan_at=search.scan_root;
  search.scan_path.depth=0;return true;
 }
 uint64_t *cursor=&search.scan_cursor;
 struct sty_ex_receipt at;
 unsigned count;
 uint64_t rc=request(STY_EX_PAGE,*cursor,STY_EX_PAGE_BYTES);
 if(rc!=STY_F_OK){search_error(rc);return true;}
 if(!sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)){
  search_error(STY_F_CORRUPT);return true;
 }
 if(!search_same(at,search.scan_at)){search_error(STY_F_STALE);return true;}
 for(unsigned i=0;i<count;++i){
  const struct sty_explorer_row *row=&search_page[i];
  bool match=search_match(row->name,row->name_bytes,search.query,search.len);
  if(match&&search.count==SEARCH_ROWS){search.more=true;search_stop();return true;}
  if(*cursor==UINT64_MAX||search.checked==UINT64_MAX){search_error(STY_F_FULL);return true;}
  uint64_t ordinal=(*cursor)++;++search.checked;
  if(match){
   if(!scan_path())return true;
   unsigned j=search.count++;
   search.rows[j]=*row;search.ordinals[j]=ordinal;
   search.hits[j]=(struct search_hit){.root=search.scan_root,.slot=search.scan_slot,.depth=search.scan_depth,.parent=search.scan_path};
   if(search.scan_depth)search.hits[j].folder=folder_label(search.scan_path.name,search.scan_path.len);
  }
  if(row->kind==2){
   if(search.scan_depth==UINT64_MAX-1||row->id==search.scan_at.directory||row->id==search.scan_root.directory){search_error(STY_F_CORRUPT);return true;}
   rc=request(STY_EX_ENTER,ordinal,0);
   if(rc!=STY_F_OK){search_error(rc);return true;}
   search.scan_at.directory=row->id;++search.scan_depth;*cursor=0;search.scan_path.depth=0;return true;
  }
 }
 if(count<STY_EX_PAGE_ROWS){
  if(search.scan_depth){
   if(!scan_path())return true;
   if(!search.scan_path.parent||search.scan_path.ordinal==UINT64_MAX){search_error(STY_F_CORRUPT);return true;}
   rc=request(STY_EX_UP,0,0);if(rc!=STY_F_OK){search_error(rc);return true;}
   --search.scan_depth;search.scan_at.directory=search.scan_path.parent;
   *cursor=search.scan_path.ordinal+1;search.scan_path.depth=0;
  }else{search.opened=false;++search.scan_slot;}
 }
 return true;
}
static bool search_step(void){
 if(!search.active||!search.running)return false;
 if(search.global)return global_step();
 uint64_t s=request(STY_EX_PAGE,search.cursor,STY_EX_PAGE_BYTES);
 struct sty_ex_receipt at;unsigned count;
 if(s!=STY_F_OK){search_error(s);return true;}
 if(!sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)){
  search_error(STY_F_CORRUPT);return true;
 }
 if(!search_same(at,search.at)){search_error(STY_F_STALE);return true;}
 for(unsigned i=0;i<count;++i){
  /* Stop before consuming the next matching row when this page is full.
   * Nonmatching rows may be consumed while seeking that exact lookahead. */
  if(search.sort){
   if(search.cursor==UINT64_MAX||search.checked==UINT64_MAX){search_error(STY_F_FULL);return true;}
   search_insert(&search_page[i],search.cursor++);++search.checked;continue;
  }
  bool match=search_match(search_page[i].name,search_page[i].name_bytes,search.query,search.len);
  if(match&&search.count==SEARCH_ROWS){search.more=true;search_stop();return true;}
  if(search.cursor==UINT64_MAX||search.checked==UINT64_MAX){search_error(STY_F_FULL);return true;}
  ++search.cursor;++search.checked;
  if(match){search.ordinals[search.count]=search.cursor-1;search.rows[search.count++]=search_page[i];}
 }
 if(count<STY_EX_PAGE_ROWS){search_stop();search.complete=true;}
 return true;
}
static bool sort_open(void){
 if(v.computer||!search_open())return false;
 search.sort=1;return search_start(false);
}
/* Resolve a result against the real current listing again. No result ordinal
 * or cached metadata is used for mutation or directory entry. */
static bool global_locate(unsigned i){
 const struct search_hit *hit=&search.hits[i];
 struct sty_ex_receipt at;
 uint64_t rc=select_mount(hit->slot,hit->root.mount);
 if(rc!=STY_F_OK)goto fail;
 if(!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&at)){rc=STY_F_CORRUPT;goto fail;}
 if(!search_same(at,hit->root)){rc=STY_F_STALE;goto fail;}
 graph_reset();v.depth=v.trail=0;v.root_id=at.directory;v.properties=false;
 if(hit->depth){
  struct sty_ex_path got;
  if(hit->depth>UINT32_MAX){rc=STY_F_FULL;goto fail;}
  rc=path_request_at(5,&hit->parent,&got,at.directory,at);
  if(rc!=STY_F_OK)goto fail;
  if(got.current!=hit->parent.current||got.depth!=hit->parent.depth){rc=STY_F_STALE;goto fail;}
  v.graph=true;v.depth=(unsigned)hit->depth;v.deep=v.deep_forward=got;at.directory=got.current;
 }
 v.trail=v.depth;v.first=search.ordinals[i]/ROWS*ROWS;
 v.active_volume=hit->slot;v.computer=false;v.location=at;load();
 unsigned pos=(unsigned)(search.ordinals[i]-v.first);
 const struct sty_explorer_row *a=&search.rows[i];
 if(v.status!=STY_F_OK||!search_same(v.location,at)||pos>=v.count||
    v.rows[pos].id!=a->id||v.rows[pos].revision!=a->revision||v.rows[pos].kind!=a->kind||
    v.rows[pos].name_bytes!=a->name_bytes){rc=STY_F_STALE;goto fail;}
 for(unsigned k=0;k<a->name_bytes;++k)if(v.rows[pos].name[k]!=a->name[k]){rc=STY_F_STALE;goto fail;}
 v.selected=pos;v.scope_uncertain=false;search_close();return true;
fail:
 graph_reset();v.computer=true;v.scope_uncertain=true;v.depth=v.trail=v.count=0;
 edit.result=rc;edit.notice=true;search_close();return true;
}
static bool search_locate(unsigned i){
 if(search.running||(!search.complete&&!search.more)||i>=search.count)return false;
 if(search.global)return global_locate(i);
 const struct sty_explorer_row *a=&search.rows[i];
 uint64_t ordinal=search.ordinals[i],first=ordinal/ROWS*ROWS;
 v.first=first;v.properties=false;load();
 unsigned pos=(unsigned)(ordinal-first);
 if(v.status!=STY_F_OK||!search_same(v.location,search.at)||pos>=v.count||
    v.rows[pos].id!=a->id||v.rows[pos].revision!=a->revision||v.rows[pos].kind!=a->kind||
    v.rows[pos].name_bytes!=a->name_bytes){
  v.count=0;if(v.status==STY_F_OK)v.status=STY_F_STALE;
 }else{
  for(unsigned j=0;j<a->name_bytes;++j)if(a->name[j]!=v.rows[pos].name[j]){
   v.count=0;v.status=STY_F_STALE;break;
  }
  if(v.status==STY_F_OK)v.selected=pos;
 }
 search_close();return true;
}
static bool search_key(uint32_t code,uint32_t modifiers){
 if(modifiers)return false;
 if(code==0x01){search_close();return true;}
 if(search.sort&&!search.running&&(code==0x31||code==0x1f||code==0x13)){
  if(code==0x13)search.reverse=!search.reverse;else search.sort=code==0x31?1:2;
  return search_start(false);
 }
 if(code==0x0e)return !search.sort&&search_backspace();
 if(!search.running&&(search.complete||search.more)){
  if(code==0x150&&search.selected+1<search.count){++search.selected;return true;}
  if(code==0x148&&search.selected){--search.selected;return true;}
  if(code==0x1c&&search.count)return search_locate(search.selected);
 }
 if(code==0x1c)return search_start(false);
 if(code==0x151)return search_start(true);
 return false;
}
