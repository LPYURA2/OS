/* Scoped, read-only search of the current directory. Each worker step
 * consumes one real page, never a fabricated result or raw disk access.
 * The view remains unchanged, and results cannot be used as edit authority. */
enum { SEARCH_MAX=255,SEARCH_ROWS=5 };
static struct search_view {
 struct sty_ex_receipt at;
 struct sty_explorer_row rows[SEARCH_ROWS];
 uint64_t cursor,checked,status;
 unsigned len,count;
 bool active,running,complete,more;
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
static void search_close(void){search=(struct search_view){0};}
static bool search_open(void){
 if(edit.op||search.active||v.computer||v.status!=STY_F_OK||
    !v.location.mount||!v.location.sequence||!v.location.directory)return false;
 search=(struct search_view){.at=v.location,.active=true};return true;
}
static bool search_text(const uint8_t *p,size_t n){
 if(!search.active||search.running||!n||n>sizeof search.query-search.len)return false;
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
static bool search_start(bool next){
 if(!search.active||search.running||!search.len||(next&&!search.more))return false;
 if(!next){search.cursor=0;search.checked=0;}
 search.count=0;search.complete=search.more=false;search.status=STY_F_OK;search.running=true;
 return true;
}
static void search_error(uint64_t status){
 search.status=status;search.count=0;search.running=search.complete=search.more=false;
}
static bool search_step(void){
 if(!search.active||!search.running)return false;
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
  bool match=search_match(search_page[i].name,search_page[i].name_bytes,search.query,search.len);
  if(match&&search.count==SEARCH_ROWS){search.more=true;search.running=false;return true;}
  if(search.cursor==UINT64_MAX||search.checked==UINT64_MAX){search_error(STY_F_FULL);return true;}
  ++search.cursor;++search.checked;
  if(match)search.rows[search.count++]=search_page[i];
 }
 if(count<STY_EX_PAGE_ROWS){search.running=false;search.complete=true;}
 return true;
}
static bool search_key(uint32_t code,uint32_t modifiers){
 if(modifiers)return false;
 if(code==0x01){search_close();return true;}
 if(code==0x0e)return search_backspace();
 if(code==0x1c)return search_start(false);
 if(code==0x151)return search_start(true);
 return false;
}
