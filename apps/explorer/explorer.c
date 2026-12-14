/* Independent native Explorer, no kernel headers or fake rows.
 * Namespace mutations require an explicit broker grant; no app self-grant.
 * Expanded text SDK: independent name/type/size columns.
 * Trusted launcher must authorize a real root and supply 640x400 client bounds. */
#include <styleos/explorer_v1.h>
#include <styleos/graphics_v1.h>
#include <styleos/theme_v1.h>
#include <styleos/deep_drop_memory_v1.h>
#include <styleos/deep_drop_content_v1.h>
#include <styleos/deep_drop_file_sender_v1.h>
enum { WIDTH=640,HEIGHT=400,ROWS=6,DEPTH=27,TILE_COLS=3,TILE_W=148,TILE_H=104,DISK_ROWS=4 };
struct path_entry {uint64_t ordinal,id;uint32_t len;uint8_t name[256];};
struct view {
 struct sty_explorer_row rows[STY_EX_PAGE_ROWS];
 struct sty_ex_receipt location;
 struct sty_explorer_volume volume;
 struct sty_explorer_volume disks[DISK_ROWS];
 uint64_t disk_status[DISK_ROWS];
 unsigned disk_count,disk_first,disk_loaded,disk_cursor,active_volume;
 uint64_t first,status,root_id;
 unsigned count,selected,depth;
 bool more,computer,warm,properties,scope_uncertain,tiles;
 unsigned trail;
 /* The original array is a legacy state compatibility cache. Once the
  * path crosses it, use compact graph locators, not an enlarged array. */
 bool graph;
 struct sty_ex_path deep,deep_forward;
 struct path_entry path[DEPTH];
};
static struct view v;
/* Shared packet storage: no second 4 KiB user allocation. */
static union {uint8_t page[STY_EX_PAGE_BYTES];uint8_t snapshot[STY_EX_SNAPSHOT_BYTES];} packets;
#define wire packets.page
static uint8_t input[STY_INPUT_BYTES],text[STY_TEXT_WIRE_MAX];
static struct sty_rect frame[16];
static struct sty_text_run runs[STY_TEXT_RUNS];
struct theme {uint32_t body,panel,bar,selection,fg,accent;};
static const struct theme palettes[]={
 {STY_THEME_WINDOW,STY_THEME_PANEL,STY_THEME_BUTTON,STY_THEME_SELECTION,STY_THEME_TEXT,STY_THEME_ACCENT},
 /* Alternate only: flat RGB samples from approved PDF pages 2, 4 and 16.
  * Keep the system theme above as the zero-initialized default. */
 {0x494541,0x302d2a,0x312e2b,0x63584d,0xf4efe8,0xe8b77c}
};
static uint64_t request(unsigned op,uint64_t ordinal,size_t n){
 struct sty_reply q=sty_explorer_submit(op,ordinal);
 if(q.status!=STY_F_OK)return q.status;
 if(!q.value)return STY_F_CORRUPT;
 for(;;){
  struct sty_reply r=sty_explorer_take(q.value,n?wire:0,n);
  if(r.status!=STY_F_BUSY)return r.status;
  (void)sty_yield();
 }
}
static uint64_t select_mount(unsigned slot,uint64_t mount){
 /* Same packet storage is reused only after the submit has copied it. */
 sty_ex_put64(wire,mount);
 struct sty_reply q=sty_ex_select_mount(slot,wire);
 if(q.status!=STY_F_OK)return q.status;
 if(!q.value)return STY_F_CORRUPT;
 for(;;){uint64_t rc=sty_explorer_take(q.value,wire,STY_EX_RECEIPT_BYTES).status;
  if(rc!=STY_F_BUSY)return rc;
  (void)sty_yield();}
}
static uint64_t path_request_at(unsigned mode,const struct sty_ex_path *target,struct sty_ex_path *out,uint64_t root,struct sty_ex_receipt at){
 if(mode!=4&&!sty_ex_path_encode(wire,STY_EX_PATH_BYTES,target,at.mount,at.sequence))return STY_F_INVALID;
 struct sty_reply q=sty_ex_path_submit(mode,mode==4?0:wire);
 if(q.status!=STY_F_OK)return q.status;
 if(!q.value)return STY_F_CORRUPT;
 uint64_t rc;
 do{rc=sty_explorer_take(q.value,wire,STY_EX_PATH_BYTES).status;if(rc==STY_F_BUSY)(void)sty_yield();}while(rc==STY_F_BUSY);
 if(rc!=STY_F_OK)return rc;
 if(!sty_ex_path_decode(wire,STY_EX_PATH_BYTES,out)||(root&&out->root!=root))return STY_F_CORRUPT;
 return STY_F_OK;
}
static uint64_t path_request(unsigned mode,const struct sty_ex_path *target,struct sty_ex_path *out){return path_request_at(mode,target,out,v.root_id,v.location);}
static void graph_reset(void){v.graph=false;v.deep=(struct sty_ex_path){0};v.deep_forward=(struct sty_ex_path){0};}
static void thumbnails_reset(void);
static bool disk_cached(unsigned slot){return slot>=v.disk_first&&slot-v.disk_first<v.disk_loaded;}
static void disk_page(unsigned cursor){
 v.disk_count=v.disk_loaded=v.disk_first=v.disk_cursor=0;
 v.status=request(STY_EX_VOLUME,STY_EXPLORER_VOLUME_COUNT,STY_EXPLORER_VOLUME_BYTES);
 if(v.status!=STY_F_OK)return;
 if(!sty_explorer_volume_count(wire,STY_EXPLORER_VOLUME_BYTES,&v.disk_count)){v.status=STY_F_CORRUPT;return;}
 if(cursor>=v.disk_count)cursor=v.disk_count-1;
 v.disk_cursor=cursor;v.disk_first=cursor/DISK_ROWS*DISK_ROWS;v.status=STY_F_END;
 for(unsigned j=0;j<DISK_ROWS&&j<v.disk_count-v.disk_first;j++){
  unsigned slot=v.disk_first+j;
  uint64_t rc=request(STY_EX_VOLUME,slot,STY_EXPLORER_VOLUME_BYTES);
  if(rc==STY_F_DENIED||rc==STY_F_END){v.status=rc==STY_F_END?STY_F_STALE:rc;v.disk_count=v.disk_loaded=0;return;}
  struct sty_explorer_volume info={0};
  if(rc==STY_F_OK&&(!sty_explorer_volume_decode(wire,STY_EXPLORER_VOLUME_BYTES,&info)||info.slot!=slot||info.slots!=v.disk_count))rc=STY_F_STALE;
  v.disks[j]=info;v.disk_status[j]=rc;++v.disk_loaded;
  if(rc==STY_F_OK&&v.status!=STY_F_OK){v.status=STY_F_OK;v.volume=info;}
  else if(v.status!=STY_F_OK)v.status=rc;
 }
}
static void load(void){
 thumbnails_reset();
 v.count=0;v.selected=0;v.more=false;
 if(v.computer){
  disk_page(0);
  for(unsigned i=0;i<v.disk_loaded;i++)if(v.disk_status[i]==STY_F_OK){v.disk_cursor=i;break;}
  return;
 }
 v.status=request(STY_EX_PAGE,v.first,STY_EX_PAGE_BYTES);
 if(v.status!=STY_F_OK)return;
 unsigned count;
 if(!sty_ex_page_decode(wire,sizeof wire,&v.location,v.rows,STY_EX_PAGE_ROWS,&count)){
  v.status=STY_F_CORRUPT;return;
 }
 if(!v.depth)v.root_id=v.location.directory;
 if(v.graph){
  struct sty_ex_path p;
  v.status=path_request(4,0,&p);
  if(v.status!=STY_F_OK)return;
  if(p.depth!=(uint64_t)v.depth+1||p.current!=v.location.directory){v.status=STY_F_STALE;return;}
  v.deep=p;
 }
 v.count=count>ROWS?ROWS:count;
 v.more=count>ROWS;
}
/* A freshly admitted workspace Explorer may already point at a nested
 * directory. Discover its real authorized root and breadcrumb from the
 * existing broker, never mistake the first returned page for the root. */
static void initial_load(void){
 load();if(v.status!=STY_F_OK)return;
 struct sty_ex_path p;uint64_t rc=path_request_at(4,0,&p,0,v.location);
 if(rc!=STY_F_OK||p.current!=v.location.directory||p.depth-1>UINT32_MAX){
  v.status=rc==STY_F_OK?STY_F_CORRUPT:rc;v.count=0;return;
 }
 v.root_id=p.root;v.depth=v.trail=(unsigned)(p.depth-1);
 if(v.depth){v.graph=true;v.deep=v.deep_forward=p;}
}
/* Path entries come only from successful scoped navigation. An upward move
 * keeps the branch as forward history; selecting a new child discards it. */
static void change_directory(bool up){
 if(v.computer||v.properties||v.status!=STY_F_OK)return;
 if(up&&!v.depth)return;
 if(!up&&(v.depth==UINT32_MAX||v.selected>=v.count||v.rows[v.selected].kind!=2||v.first>UINT64_MAX-v.selected))return;
 uint64_t ordinal=up?0:v.first+v.selected;
 uint64_t s=request(up?STY_EX_UP:STY_EX_ENTER,ordinal,0);
 if(s!=STY_F_OK){v.status=s;v.count=0;return;}
 if(up)--v.depth;
 else{
  const struct sty_explorer_row *r=&v.rows[v.selected];
  if(!v.graph&&v.depth<DEPTH){
   v.path[v.depth].ordinal=ordinal;v.path[v.depth].id=r->id;v.path[v.depth].len=r->name_bytes;
   for(unsigned i=0;i<r->name_bytes;++i)v.path[v.depth].name[i]=r->name[i];
  }else v.graph=true;
  ++v.depth;v.trail=v.depth;
 }
 v.first=0;load();
 if(!up&&v.graph&&v.status==STY_F_OK)v.deep_forward=v.deep;
}
static void forward(void){
 if(v.computer||v.properties||v.status!=STY_F_OK||v.depth>=v.trail)return;
 if(v.graph){
  struct sty_ex_path p;
  uint64_t rc=path_request(6,&v.deep_forward,&p);
  if(rc!=STY_F_OK||p.depth!=(uint64_t)v.depth+2){v.status=rc==STY_F_OK?STY_F_STALE:rc;v.count=0;v.trail=v.depth;return;}
  ++v.depth;v.first=0;load();return;
 }
 uint64_t ordinal=v.path[v.depth].ordinal;
 struct sty_explorer_row r;
 uint64_t s=request(STY_EX_ROW,ordinal,STY_EXPLORER_ROW_BYTES);
 if(s!=STY_F_OK||!sty_explorer_decode(wire,STY_EXPLORER_ROW_BYTES,&r)||r.kind!=2||r.id!=v.path[v.depth].id||r.name_bytes!=v.path[v.depth].len){
  v.status=s==STY_F_OK?STY_F_STALE:s;v.count=0;v.trail=v.depth;return;
 }
 for(unsigned i=0;i<r.name_bytes;++i)if(r.name[i]!=v.path[v.depth].name[i]){
  v.status=STY_F_STALE;v.count=0;v.trail=v.depth;return;
 }
 s=request(STY_EX_ENTER,ordinal,0);
 if(s!=STY_F_OK){v.status=s;v.count=0;return;}
 ++v.depth;v.first=0;load();
}
static void root(void){
 if(v.computer){if(v.scope_uncertain)return;v.computer=false;load();}
 v.properties=false;
 while(v.depth&&v.status==STY_F_OK)change_directory(true);
}
static void computer(void){
 v.properties=false;v.computer=true;load();
}
static void properties(void){
 if(!v.computer&&v.status==STY_F_OK&&v.count&&v.selected<v.count)v.properties=!v.properties;
}
static bool pin_resolve(struct path_entry *entry);
static void refresh(void)
{
 const bool show_properties=v.properties;
 const uint64_t selected_id=v.selected<v.count?v.rows[v.selected].id:0;
 const unsigned old_depth=v.depth;
 const struct sty_ex_path old_graph=v.deep;
 const uint64_t old_first=v.first;
 load();
 if(v.computer)return;
 if(v.status==STY_F_STALE){
  struct sty_reply q=sty_ex_refresh();
  if(q.status!=STY_F_OK||!q.value){
   v.status=q.status==STY_F_OK?STY_F_CORRUPT:q.status;return;
  }
  do{
   q.status=sty_explorer_take(q.value,wire,STY_EX_RECEIPT_BYTES).status;
   if(q.status==STY_F_BUSY)(void)sty_yield();
  }while(q.status==STY_F_BUSY);
  struct sty_ex_receipt root_scope;
  if(q.status!=STY_F_OK||!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&root_scope)){
   v.status=q.status==STY_F_OK?STY_F_CORRUPT:q.status;return;
  }
  /* Re-enter the actual approved root and find the exact ID/name again.
   * Inserts/deletes before a folder must not break F5 or open a substitute. */
  if(root_scope.directory!=v.root_id||(root_scope.mount!=v.location.mount&&v.active_volume!=0)){v.status=STY_F_STALE;return;}
  v.location=root_scope;v.depth=0;v.first=0;v.properties=false;v.status=STY_F_OK;
  if(v.graph&&old_depth){
   struct sty_ex_path p;
   uint64_t rc=path_request(5,&old_graph,&p);
   if(rc!=STY_F_OK||p.depth!=(uint64_t)old_depth+1||p.current!=old_graph.current){
    v.status=rc==STY_F_OK?STY_F_STALE:rc;v.count=0;v.trail=0;graph_reset();return;
   }
   v.depth=old_depth;v.deep=p;
  }else if(!v.graph)while(v.depth<old_depth&&!v.computer&&v.status==STY_F_OK){
   if(!pin_resolve(&v.path[v.depth]))break;
   forward();
  }
  if(v.depth==old_depth)v.first=old_first;
  else {v.trail=v.depth;v.first=0;}
  load();
 }
 if(v.status!=STY_F_OK)return;
 if(!v.computer&&v.first&&!v.count){v.first=0;load();}
 v.properties=false;
 for(unsigned i=0;i<v.count;++i)if(v.rows[i].id==selected_id){
  v.selected=i;v.properties=show_properties;break;
 }
}
/* Bounded display-only folder label. Exact navigation identity is stored
 * separately. Truncate only at UTF-8 boundaries and explicitly mark it. */
struct folder_label {unsigned len;uint8_t name[64];};
static struct folder_label folder_label(const uint8_t *name,unsigned len){
 struct folder_label f={0};
 while(f.len<len){
  uint32_t cp;size_t n;
  if(!sty_utf8_next(name+f.len,len-f.len,&cp,&n)||n>sizeof f.name-f.len||
     (f.len+n<len&&sizeof f.name-f.len-n<3))break;
  for(size_t i=0;i<n;++i)f.name[f.len+i]=name[f.len+i];
  f.len+=(unsigned)n;
 }
 if(f.len<len&&sizeof f.name-f.len>=3){f.name[f.len++]=0xe2;f.name[f.len++]=0x80;f.name[f.len++]=0xa6;}
 return f;
}
static struct folder_label current_folder(void){
 if(!v.depth)return (struct folder_label){0};
 if(v.graph)return folder_label(v.deep.name,v.deep.len);
 const struct path_entry *p=&v.path[v.depth-1];
 return folder_label(p->name,p->len);
}
static bool accept_rebound_edit_receipt(const struct sty_ex_receipt *receipt);
#include "edit_dialog_131.inc"
#include "search_131.inc"
/* Session quick access. A shortcut is metadata, never a capability.
 * Reopen through admitted root and exact ID/name checks at every level.
 * If a directory changed position, refuse instead of opening a substitute. */
enum { PIN_MAX=3 };
/* Compact durable locator: parent IDs plus exact leaf name. The live path
 * is reconstructed from authorized rows, never copied from a stale ordinal. */
struct compact_path {uint64_t current;uint8_t proof[32];};
static struct pin {uint64_t mount,root;union {uint64_t ids[DEPTH];struct compact_path graph_path;};
 unsigned slot,depth,len;bool graph;uint8_t name[256];} pins[PIN_MAX];
static bool quick,actions,quick_known,quick_recent;
/* Session history is a locator, not a read grant. Stable IDs are local to
 * the admitted mount; record every ancestor and exact viewed revision. */
enum { RECENT_MAX=5 };
struct recent_file {
 uint64_t mount,root,id,revision;union {uint64_t parents[DEPTH];struct compact_path graph_path;};
 unsigned slot,depth,len;bool graph;
 uint8_t name[256];
};
static struct recent_file recent[RECENT_MAX];
static unsigned recent_count;
static bool state_available,state_dirty,state_profile;
static uint64_t state_root,state_mount;
static uint64_t state_notice;
static void recent_record(const struct sty_explorer_row *row){
 unsigned pos=0;
 while(pos<recent_count&&(recent[pos].mount!=v.location.mount||recent[pos].root!=v.root_id||
       recent[pos].slot!=v.active_volume||recent[pos].id!=row->id))++pos;
 if(pos==recent_count&&recent_count<RECENT_MAX)++recent_count;
 if(pos>=RECENT_MAX)pos=RECENT_MAX-1;
 for(unsigned i=pos;i>0;--i)recent[i]=recent[i-1];
 struct recent_file *r=&recent[0];
 *r=(struct recent_file){.mount=v.location.mount,.root=v.root_id,.id=row->id,.revision=row->revision,
  .slot=v.active_volume,.depth=v.depth,.len=row->name_bytes,.graph=v.graph};
 if(v.graph){r->graph_path.current=v.deep.current;for(unsigned i=0;i<32;++i)r->graph_path.proof[i]=v.deep.proof[i];}
 else for(unsigned i=0;i<v.depth;++i)r->parents[i]=v.path[i].id;
 for(unsigned i=0;i<row->name_bytes;++i)r->name[i]=row->name[i];
 state_dirty=true;
}
static bool recent_remove(unsigned i){
 if(i>=recent_count)return false;
 for(unsigned j=i+1;j<recent_count;++j)recent[j-1]=recent[j];
 recent[--recent_count]=(struct recent_file){0};state_dirty=true;return true;
}
/* Standard directory shortcuts are discovered in the admitted current
 * directory, never inferred from a profile number or from a disk name. */
static const char *const known_names[]={"Документы","Проекты","Музыка","Изображения","Видео","Загрузки","Обновления"};
enum { KNOWN_COUNT=sizeof known_names/sizeof known_names[0] };
static struct {uint64_t id,ordinal;} known[KNOWN_COUNT];
static struct sty_ex_receipt known_at;
static uint64_t known_status;
static struct sty_ex_places profile_places;
static bool known_profile;
static uint64_t state_take(struct sty_reply,size_t);
static bool reopen_root(unsigned,uint64_t,uint64_t);
static bool recent_locate(uint64_t,unsigned,uint64_t);
static bool pin_unavailable(void);
static bool known_match(const struct sty_explorer_row *row,unsigned i){
 if(row->kind!=2)return false;
 const uint8_t *s=(const uint8_t *)known_names[i];
 unsigned n=0;while(s[n])++n;
 if(n!=row->name_bytes)return false;
 for(unsigned j=0;j<n;++j)if(s[j]!=row->name[j])return false;
 return true;
}
/* A scoped catalog transaction can replace the primary mount while the
 * same authenticated process stays alive. Reconcile only the exact current
 * directory, using fresh broker receipts; cached locators are not grants. */
static bool profile_places_rebind(const struct sty_ex_places *places){
 if(v.computer||v.active_volume||v.scope_uncertain||clipboard.op||transfer_id||
    v.root_id!=state_root||(v.location.mount!=state_mount&&v.location.mount!=places->mount)||
    places->sequence<v.location.sequence)return false;
 struct sty_ex_receipt at;unsigned count;struct sty_ex_path path;
 if(request(STY_EX_PAGE,v.first,STY_EX_PAGE_BYTES)!=STY_F_OK||
    !sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)||
    at.mount!=places->mount||at.sequence!=places->sequence||at.directory!=v.location.directory||
    path_request_at(4,0,&path,state_root,at)!=STY_F_OK||
    path.current!=at.directory||path.depth!=(uint64_t)v.depth+1)return false;
 const uint64_t old=state_mount,selected=v.selected<v.count?v.rows[v.selected].id:0;
 for(unsigned i=0;i<PIN_MAX;++i)if(pins[i].depth&&!pins[i].slot&&pins[i].root==state_root&&pins[i].mount==old)pins[i].mount=at.mount;
 for(unsigned i=0;i<recent_count;++i)if(!recent[i].slot&&recent[i].root==state_root&&recent[i].mount==old)recent[i].mount=at.mount;
 state_mount=at.mount;v.location=at;v.count=count>ROWS?ROWS:count;v.more=count>ROWS;v.selected=0;
 for(unsigned i=0;i<count;++i){v.rows[i]=search_page[i];if(i<v.count&&v.rows[i].id==selected)v.selected=i;}
 if(v.graph)v.deep=path;
 thumbnails_reset();return true;
}
/* A successful protected edit can advance the mount as well as the
 * sequence. Accept that change only after a fresh primary-profile proof.
 * The terminal response belongs to the exact consumed broker request;
 * places, page and path must independently describe its destination. */
static bool accept_rebound_edit_receipt(const struct sty_ex_receipt *receipt)
{
    if (!state_profile || v.computer || v.scope_uncertain || v.active_volume ||
        transfer_id || state_root != v.root_id ||
        state_mount != edit.at.mount || v.location.mount != edit.at.mount ||
        v.location.directory != edit.at.directory ||
        v.location.sequence != edit.at.sequence ||
        receipt->directory != edit.at.directory ||
        receipt->mount == edit.at.mount ||
        receipt->sequence <= edit.at.sequence ||
        edit.op == STY_EX_MARK_COPY || edit.op == STY_EX_MARK_MOVE) {
        return false;
    }

    struct sty_ex_places places;
    if (state_take(sty_ex_places_submit(), STY_EXPLORER_ROW_BYTES) != STY_F_OK ||
        !sty_ex_places_decode(packets.snapshot, STY_EXPLORER_ROW_BYTES, &places) ||
        places.root != state_root || places.mount != receipt->mount ||
        places.sequence != receipt->sequence) {
        return false;
    }

    /* The completed edit consumed its clipboard ticket. Never carry the
     * old capability across a protected mount change. */
    clipboard = (struct edit_dialog){0};
    return profile_places_rebind(&places);
}
static bool known_show(void){
 if(v.scope_uncertain||v.properties||edit.op||search.active||v.status!=STY_F_OK)return false;
 if(v.computer&&!state_profile)return false;
 quick=quick_known=true;quick_recent=false;edit.notice=false;known_profile=false;
 known_at=v.location;known_status=STY_F_OK;
 for(unsigned i=0;i<KNOWN_COUNT;++i)known[i].id=0;
 if(state_profile){
  known_status=state_take(sty_ex_places_submit(),STY_EXPLORER_ROW_BYTES);
  if(known_status==STY_F_OK){
   struct sty_ex_places places;
   if(!sty_ex_places_decode(packets.snapshot,STY_EXPLORER_ROW_BYTES,&places)||places.root!=state_root){known_status=STY_F_CORRUPT;return true;}
   if(places.mount!=state_mount&&!profile_places_rebind(&places)){known_status=STY_F_STALE;return true;}
   profile_places=places;known_at=v.location;
   known_profile=true;for(unsigned i=0;i<KNOWN_COUNT;++i)known[i].id=profile_places.ids[i];return true;
  }
  /* Never fall back to another profile by guessing a name. */
  return true;
 }
 uint64_t cursor=0;
 for(;;){
  struct sty_ex_receipt at;unsigned count;
  known_status=request(STY_EX_PAGE,cursor,STY_EX_PAGE_BYTES);
  if(known_status!=STY_F_OK)break;
  if(!sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)){known_status=STY_F_CORRUPT;break;}
  if(!search_same(at,known_at)){known_status=STY_F_STALE;break;}
  for(unsigned j=0;j<count;++j)for(unsigned i=0;i<KNOWN_COUNT;++i)if(known_match(&search_page[j],i)){
   if(known[i].id){known_status=STY_F_CORRUPT;break;}
   known[i].id=search_page[j].id;known[i].ordinal=cursor+j;
  }
  if(known_status!=STY_F_OK)break;
  if(count<STY_EX_PAGE_ROWS)return true;
  if(cursor>UINT64_MAX-count){known_status=STY_F_CORRUPT;break;}
  cursor+=count;(void)sty_yield();
 }
 for(unsigned i=0;i<KNOWN_COUNT;++i)known[i].id=0;
 return true;
}
static bool known_open(unsigned i){
 if(!quick||!quick_known||i>=KNOWN_COUNT||!known[i].id)return false;
 quick=quick_known=false;
 if(known_profile){
  const uint64_t target=known[i].id;
  if(!reopen_root(0,profile_places.mount,profile_places.root))return true;
  if(i!=KNOWN_COUNT-1&&profile_places.container){
   if(!recent_locate(profile_places.container,2,0))return true;
   change_directory(false);
   if(v.status!=STY_F_OK||v.location.directory!=profile_places.container)return pin_unavailable();
   if(!recent_locate(profile_places.profile,2,0))return true;
   change_directory(false);
   if(v.status!=STY_F_OK||v.location.directory!=profile_places.profile)return pin_unavailable();
  }
  if(!recent_locate(target,2,0))return true;
  if(!known_match(&v.rows[v.selected],i)){v.status=STY_F_STALE;v.count=0;return true;}
  change_directory(false);return true;
 }
 if(v.computer||v.scope_uncertain||!search_same(v.location,known_at)){
  edit.result=STY_F_STALE;edit.notice=true;return true;
 }
 v.first=known[i].ordinal/ROWS*ROWS;load();
 unsigned pos=(unsigned)(known[i].ordinal-v.first);
 if(v.status!=STY_F_OK||!search_same(v.location,known_at)||pos>=v.count||
    v.rows[pos].id!=known[i].id||!known_match(&v.rows[pos],i)){
  v.status=STY_F_STALE;v.count=0;return true;
 }
 v.selected=pos;change_directory(false);return true;
}
static void search_scope_changed(void){
 /* Search may switch the underlying broker scope while Computer stays
  * visible. Require explicit selection before ordinary navigation. */
 v.scope_uncertain=true;clipboard=(struct edit_dialog){0};
}
/* Slots are kernel-admitted, never guessed physical drive names.
 * COPY/CUT metadata can survive browsing other admitted volumes;
 * the broker still validates the exact source snapshot and grant.
 * Quick access retains metadata only, not a grant. */
static bool open_volume(unsigned i){
 if(!v.computer||i>=v.disk_count||!disk_cached(i)||v.disk_status[i-v.disk_first]!=STY_F_OK)return false;
 uint64_t expected_mount=v.disks[i-v.disk_first].mount;
 uint64_t rc=select_mount(i,expected_mount);
 struct sty_ex_receipt receipt;
 graph_reset();v.depth=v.trail=0;v.first=0;v.properties=false;v.root_id=0;
 /* Do not discard a valid local clipboard just because the user
  * browsed Computer. On returning to the source, require its exact
  * original snapshot; the broker independently enforces this. */
 if(clipboard.op&&((clipboard.slot!=i&&clipboard.op!=STY_EX_MARK_COPY&&clipboard.op!=STY_EX_MARK_MOVE)||
    (clipboard.slot==i&&(rc!=STY_F_OK||!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&receipt)||
      clipboard.at.mount!=receipt.mount||clipboard.at.sequence!=receipt.sequence))))
  clipboard=(struct edit_dialog){0};
 if(rc!=STY_F_OK||!sty_ex_receipt_decode(wire,STY_EX_RECEIPT_BYTES,&receipt)||receipt.mount!=expected_mount){
  clipboard=(struct edit_dialog){0};v.scope_uncertain=true;load();edit.result=rc==STY_F_OK?STY_F_CORRUPT:rc;edit.notice=true;return true;
 }
 v.location=receipt;v.active_volume=i;v.scope_uncertain=false;v.computer=false;load();return true;
}
static bool pin_toggle(void){
 if(v.computer||v.properties||v.status!=STY_F_OK||!v.depth||!v.root_id)return false;
 unsigned slot=PIN_MAX;
 for(unsigned i=0;i<PIN_MAX;++i){
  if(!pins[i].depth){if(slot==PIN_MAX)slot=i;continue;}
  if(pins[i].slot==v.active_volume&&pins[i].mount==v.location.mount&&pins[i].root==v.root_id&&
     (pins[i].graph?pins[i].graph_path.current:pins[i].ids[pins[i].depth-1])==v.location.directory){
   pins[i].depth=0;state_dirty=true;return true;
  }
 }
 if(slot==PIN_MAX)return false;
 struct pin *p=&pins[slot];*p=(struct pin){.mount=v.location.mount,.root=v.root_id,.slot=v.active_volume,.depth=v.depth,.graph=v.graph};
 if(v.graph){
  p->graph_path.current=v.deep.current;for(unsigned i=0;i<32;++i)p->graph_path.proof[i]=v.deep.proof[i];
  p->len=v.deep.len;for(unsigned i=0;i<p->len;++i)p->name[i]=v.deep.name[i];
 }else{
  for(unsigned j=0;j<v.depth;++j)p->ids[j]=v.path[j].id;
  const struct path_entry *last=&v.path[v.depth-1];p->len=last->len;
  for(unsigned j=0;j<p->len;++j)p->name[j]=last->name[j];
 }
 state_dirty=true;return true;
}
static bool pin_remove(unsigned i){
 if(i>=PIN_MAX||!pins[i].depth)return false;
 pins[i].depth=0;state_dirty=true;return true;
}
static bool pin_resolve(struct path_entry *entry){
 uint64_t cursor=0;
 for(;;){
  uint64_t s=request(STY_EX_PAGE,cursor,STY_EX_PAGE_BYTES);
  struct sty_ex_receipt at;unsigned count;
  if(s!=STY_F_OK){v.status=s;return false;}
  if(!sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)){
   v.status=STY_F_CORRUPT;return false;
  }
  if(!search_same(at,v.location)){v.status=STY_F_STALE;return false;}
  for(unsigned j=0;j<count;++j){
   const struct sty_explorer_row *r=&search_page[j];
   if(r->id!=entry->id)continue;
   if(r->kind!=2||(entry->len&&r->name_bytes!=entry->len)){v.status=STY_F_STALE;return false;}
   for(unsigned k=0;k<entry->len;++k)if(r->name[k]!=entry->name[k]){v.status=STY_F_STALE;return false;}
   /* Restored ancestor locators have IDs only, and acquire names from real rows. */
   if(!entry->len){entry->len=r->name_bytes;for(unsigned k=0;k<entry->len;++k)entry->name[k]=r->name[k];}
   if(cursor>UINT64_MAX-j){v.status=STY_F_CORRUPT;return false;}
   entry->ordinal=cursor+j;return true;
  }
  if(count<STY_EX_PAGE_ROWS||cursor>UINT64_MAX-count){v.status=STY_F_STALE;return false;}
  cursor+=count;
  (void)sty_yield();
 }
}
static bool pin_unavailable(void){
 /* Do not navigate an unintended root or advertise a successful opening.
  * The stale shortcut remains removable, even after media loss. */
 graph_reset();v.computer=true;v.scope_uncertain=true;v.depth=v.trail=0;v.first=0;
 clipboard=(struct edit_dialog){0};load();
 edit.result=STY_F_STALE;edit.notice=true;return true;
}
static bool reopen_root(unsigned slot,uint64_t mount,uint64_t root_id){
 quick=quick_known=quick_recent=false;
 if(v.computer||v.scope_uncertain||v.active_volume!=slot||v.location.mount!=mount){
  computer();
  if(slot<v.disk_count&&!disk_cached(slot))disk_page(slot);
  if(slot>=v.disk_count||!disk_cached(slot)||v.disk_status[slot-v.disk_first]!=STY_F_OK||v.disks[slot-v.disk_first].mount!=mount||
     !open_volume(slot)||v.computer||v.status!=STY_F_OK||v.location.mount!=mount||
     v.location.directory!=root_id){pin_unavailable();return false;}
 }else{
  if(v.status!=STY_F_OK)return false;
  root();
  if(v.status!=STY_F_OK)return false;
  if(v.depth||v.location.mount!=mount||v.location.directory!=root_id){
   v.status=STY_F_STALE;v.count=0;return false;
  }
 }
 return true;
}
static bool restore_graph(unsigned depth,uint64_t root,const struct compact_path *a){
 struct sty_ex_path p={.root=root,.current=a->current,.depth=(uint64_t)depth+1},got;
 for(unsigned i=0;i<32;++i)p.proof[i]=a->proof[i];
 uint64_t rc=path_request(5,&p,&got);
 if(rc!=STY_F_OK||got.depth!=p.depth||got.current!=p.current)return false;
 v.graph=true;v.depth=v.trail=depth;v.deep=v.deep_forward=got;v.first=0;load();
 return v.status==STY_F_OK;
}
static bool pin_open(unsigned i){
 if(i>=PIN_MAX||!pins[i].depth)return false;
 struct pin *p=&pins[i];
 if(!reopen_root(p->slot,p->mount,p->root))return true;
 if(p->graph){
  if(!restore_graph(p->depth,p->root,&p->graph_path)||v.deep.len!=p->len)return pin_unavailable();
  for(unsigned j=0;j<p->len;++j)if(v.deep.name[j]!=p->name[j])return pin_unavailable();
  return true;
 }
 graph_reset();
 for(unsigned j=0;j<p->depth;++j)v.path[j]=(struct path_entry){.id=p->ids[j]};
 struct path_entry *leaf=&v.path[p->depth-1];leaf->len=p->len;
 for(unsigned j=0;j<p->len;++j)leaf->name[j]=p->name[j];
 v.trail=p->depth;
 while(v.depth<v.trail&&v.status==STY_F_OK){
  if(!pin_resolve(&v.path[v.depth])){v.count=0;v.trail=v.depth;break;}
  forward();
 }
 return true;
}

/* Canonical profile-state packet. Only the original primary volume is
 * persistent; external mounts keep session-only locators. No stored ID
 * grants access: reopen always goes through current broker listings. */
/* V2 uses the remaining bytes of the same 4 KiB profile record.
 * V1 remains readable, with its original exact offsets. */
enum { STATE_HEADER=32,STATE_IDS=32,STATE_V1_DEPTH=15,STATE_V1_RECORD=408,STATE_V1_NAME=152,
       STATE_NAME=STATE_IDS+8*DEPTH,STATE_RECORD=STATE_NAME+256 };
_Static_assert(STATE_HEADER+(PIN_MAX+RECENT_MAX)*STATE_RECORD<=STY_EX_STATE_BYTES,"state wire");
static bool state_zero(const uint8_t *p,size_t n){for(size_t i=0;i<n;++i)if(p[i])return false;return true;}
static void state_record(uint8_t *p,unsigned depth,unsigned len,uint64_t id,uint64_t revision,const uint8_t *name){
 sty_put32(p,depth);sty_put32(p+4,len);sty_ex_put64(p+8,id);sty_ex_put64(p+16,revision);
 for(unsigned i=0;i<len;++i)p[STATE_NAME+i]=name[i];
}
static void state_encode(uint8_t *p){
 for(unsigned i=0;i<STY_EX_STATE_BYTES;++i)p[i]=0;
 sty_put32(p,UINT32_C(0x31535845));sty_put32(p+4,2);sty_ex_put64(p+8,state_root);
 sty_put32(p+16,(v.warm?1u:0u)|(v.tiles?2u:0u));
 for(unsigned i=0;i<PIN_MAX;++i){
  const struct pin *a=&pins[i];
  if(!a->depth||a->slot||a->mount!=state_mount||a->root!=state_root)continue;
  uint8_t *b=p+STATE_HEADER+i*STATE_RECORD;
  state_record(b,a->depth,a->len,a->graph?a->graph_path.current:a->ids[a->depth-1],0,a->name);
  if(a->graph){sty_put32(p+4,3);sty_ex_put64(b+24,1);sty_ex_put64(b+STATE_IDS,a->graph_path.current);
   for(unsigned j=0;j<32;++j)b[STATE_IDS+8+j]=a->graph_path.proof[j];}
  else for(unsigned j=0;j<a->depth;++j)sty_ex_put64(b+STATE_IDS+8*j,a->ids[j]);
 }
 unsigned used=0;
 for(unsigned i=0;i<recent_count;++i){
  const struct recent_file *a=&recent[i];
  if(a->slot||a->mount!=state_mount||a->root!=state_root)continue;
  uint8_t *b=p+STATE_HEADER+(PIN_MAX+used++)*STATE_RECORD;
  state_record(b,a->depth,a->len,a->id,a->revision,a->name);
  if(a->graph){sty_put32(p+4,3);sty_ex_put64(b+24,1);sty_ex_put64(b+STATE_IDS,a->graph_path.current);
   for(unsigned j=0;j<32;++j)b[STATE_IDS+8+j]=a->graph_path.proof[j];}
  else for(unsigned j=0;j<a->depth;++j)sty_ex_put64(b+STATE_IDS+8*j,a->parents[j]);
 }
}
static bool state_decode(const uint8_t *p){
 unsigned version=sty_le32(p+4);
 if(version!=1&&version!=2&&version!=3)return false;
 const unsigned max_depth=version==1?STATE_V1_DEPTH:DEPTH;
 const unsigned record=version==1?STATE_V1_RECORD:STATE_RECORD;
 const unsigned name=version==1?STATE_V1_NAME:STATE_NAME;
 if(sty_le32(p)!=UINT32_C(0x31535845)||sty_ex_le64(p+8)!=state_root||
    sty_le32(p+16)>3||!state_zero(p+20,12)||
    !state_zero(p+STATE_HEADER+(PIN_MAX+RECENT_MAX)*record,STY_EX_STATE_BYTES-STATE_HEADER-(PIN_MAX+RECENT_MAX)*record))return false;
 bool recent_end=false;
 for(unsigned i=0;i<PIN_MAX+RECENT_MAX;++i){
  const uint8_t *b=p+STATE_HEADER+i*record;
  if(state_zero(b,record)){if(i>=PIN_MAX)recent_end=true;continue;}
  unsigned depth=sty_le32(b),len=sty_le32(b+4);
  uint64_t id=sty_ex_le64(b+8),revision=sty_ex_le64(b+16);
  uint64_t tag=sty_ex_le64(b+24);
  if(id<2||id==state_root||!sty_ex_name(b+name,len)||!state_zero(b+name+len,256-len)||tag>(version==3?1u:0u))return false;
  if(tag){
   uint64_t current=sty_ex_le64(b+STATE_IDS);
   if(!current||(!depth)!=(current==state_root)||!state_zero(b+STATE_IDS+40,name-STATE_IDS-40))return false;
   if(i<PIN_MAX){if(!depth||revision||current!=id)return false;}
   else if(!revision||recent_end||current==id)return false;
   continue;
  }
  if(depth>max_depth||!state_zero(b+STATE_IDS+8*depth,8*(max_depth-depth)))return false;
  if(i<PIN_MAX){if(!depth||revision||sty_ex_le64(b+STATE_IDS+8*(depth-1))!=id)return false;}
  else if(!revision||recent_end)return false;
  for(unsigned j=0;j<depth;++j){
   uint64_t a=sty_ex_le64(b+STATE_IDS+8*j);
   if(a<2||a==state_root||(i>=PIN_MAX&&a==id))return false;
   for(unsigned k=0;k<j;++k)if(a==sty_ex_le64(b+STATE_IDS+8*k))return false;
  }
 }
 for(unsigned i=0;i<PIN_MAX;++i)pins[i]=(struct pin){0};
 for(unsigned i=0;i<RECENT_MAX;++i)recent[i]=(struct recent_file){0};
 recent_count=0;v.warm=(sty_le32(p+16)&1)!=0;v.tiles=(sty_le32(p+16)&2)!=0;
 for(unsigned i=0;i<PIN_MAX+RECENT_MAX;++i){
  const uint8_t *b=p+STATE_HEADER+i*record;
  if(state_zero(b,record))continue;
  unsigned depth=sty_le32(b),len=sty_le32(b+4);
  if(i<PIN_MAX){
   struct pin *a=&pins[i];a->mount=state_mount;a->root=state_root;a->depth=depth;
   a->graph=sty_ex_le64(b+24)!=0;
   if(a->graph){a->graph_path.current=sty_ex_le64(b+STATE_IDS);for(unsigned j=0;j<32;++j)a->graph_path.proof[j]=b[STATE_IDS+8+j];}
   else for(unsigned j=0;j<depth;++j)a->ids[j]=sty_ex_le64(b+STATE_IDS+8*j);
   a->len=len;
   for(unsigned j=0;j<len;++j)a->name[j]=b[name+j];
  }else{
   struct recent_file *a=&recent[recent_count++];
   a->mount=state_mount;a->root=state_root;a->depth=depth;a->len=len;
   a->id=sty_ex_le64(b+8);a->revision=sty_ex_le64(b+16);
   a->graph=sty_ex_le64(b+24)!=0;
   if(a->graph){a->graph_path.current=sty_ex_le64(b+STATE_IDS);for(unsigned j=0;j<32;++j)a->graph_path.proof[j]=b[STATE_IDS+8+j];}
   else for(unsigned j=0;j<depth;++j)a->parents[j]=sty_ex_le64(b+STATE_IDS+8*j);
   for(unsigned j=0;j<len;++j)a->name[j]=b[name+j];
  }
 }
 return true;
}
static uint64_t state_take(struct sty_reply q,size_t n){
 if(q.status!=STY_F_OK)return q.status;
 if(!q.value)return STY_F_CORRUPT;
 uint64_t rc;
 do{rc=sty_explorer_take(q.value,packets.snapshot,n).status;if(rc==STY_F_BUSY)(void)sty_yield();}while(rc==STY_F_BUSY);
 return rc;
}
static void state_restore(void){
 if(v.status!=STY_F_OK||v.computer)return;
 state_root=v.root_id;state_mount=v.location.mount;
 uint64_t rc=state_take(sty_ex_state_load(),STY_EX_STATE_BYTES);
 state_profile=rc!=STY_F_DENIED;
 state_available=rc==STY_F_END||(rc==STY_F_OK&&state_decode(packets.snapshot));
 if(rc!=STY_F_DENIED&&!state_available)state_notice=rc==STY_F_OK?STY_F_CORRUPT:rc;
 for(unsigned i=0;i<STY_EX_STATE_BYTES;++i)packets.snapshot[i]=0;
 state_dirty=false;
}
static bool state_store(void){
 if(!state_available||!state_dirty||v.computer||v.scope_uncertain||v.status!=STY_F_OK||
    v.active_volume||v.location.mount!=state_mount||v.root_id!=state_root||clipboard.op||
    edit.op||transfer_id||search.active)return false;
 uint64_t selected=v.selected<v.count?v.rows[v.selected].id:0;
 state_encode(packets.snapshot);
 uint64_t rc=state_take(sty_ex_state_save(packets.snapshot,STY_EX_STATE_BYTES),STY_EX_RECEIPT_BYTES);
 struct sty_ex_receipt at;
 if(rc==STY_F_OK&&(!sty_ex_receipt_decode(packets.snapshot,STY_EX_RECEIPT_BYTES,&at)||
    at.mount!=v.location.mount||at.directory!=v.location.directory||at.sequence<=v.location.sequence))rc=STY_F_UNCERTAIN;
 for(unsigned i=0;i<STY_EX_STATE_BYTES;++i)packets.snapshot[i]=0;
 state_notice=rc;
 if(rc!=STY_F_OK){state_available=false;return true;}
 state_dirty=false;v.location=at;load();
 for(unsigned i=0;i<v.count;++i)if(v.rows[i].id==selected){v.selected=i;break;}
 return true;
}

/* Explicit, bounded, read-only snapshot preview. The current directory,
 * selected object and copy ticket are not changed by opening or closing it. */
struct preview_data {unsigned count;uint64_t total;uint8_t data[STY_EX_VERIFY_MAX];uint32_t image_width,image_height;};
static struct {
 struct preview_data content;
 uint64_t status,id,bytes_done;
 unsigned page,next,version;
 uint16_t starts[STY_EX_VERIFY_MAX/7+2];
 bool active,hex,image,confirm,cancelling;
} preview;
struct bmp_view {unsigned width,height,stride,offset,bpp;bool top_down,sampled;};
static struct bmp_view bmp;
static uint32_t bmp_pixels[256];
/* 8x8 source samples per visible row; compositor cells are 16x16.
 * Only real verified BMPs populate the cache; never a fake picture.
 * No disk I/O on selection-only redraw, F5/navigation invalidate it. */
static struct {bool valid;uint32_t rgb[64];} thumbnails[ROWS];
static bool thumbnails_dirty=true;
static void thumbnails_reset(void){
 thumbnails_dirty=true;
 for(unsigned i=0;i<ROWS;++i){
  thumbnails[i].valid=false;
  for(unsigned j=0;j<64;++j)thumbnails[i].rgb[j]=0;
 }
}
static uint8_t bmp_patch[STY_PATCH_BYTES];
/* Real, bounded uncompressed BMP (24/32-bit BI_RGB). Reject malformed
 * dimensions, layout and truncation before sampling any pixels. */
static bool bmp_decode(const struct preview_data *p,struct bmp_view *out){
 const uint8_t *b=p->data;
 if(p->image_width&&p->image_height){*out=(struct bmp_view){p->image_width,p->image_height,96,1024,3,true,true};return true;}
 if(p->count!=p->total||p->count<54||b[0]!='B'||b[1]!='M'||sty_le32(b+2)!=p->count||
    sty_le32(b+6)||sty_le32(b+14)!=40||b[26]!=1||b[27]||b[29]||
    (b[28]!=24&&b[28]!=32)||sty_le32(b+30))return false;
 uint32_t w=sty_le32(b+18),raw_h=sty_le32(b+22),offset=sty_le32(b+10);
 bool top=(raw_h&UINT32_C(0x80000000))!=0;
 uint32_t height=top?0u-raw_h:raw_h;
 if(!w||!height||w>STY_EX_VERIFY_MAX||height>STY_EX_VERIFY_MAX||offset<54||offset>p->count)return false;
 unsigned bpp=b[28]/8,stride=(w*bpp+3u)&~3u;
 if(height>(p->count-offset)/stride)return false;
 *out=(struct bmp_view){w,height,stride,offset,bpp,top,false};return true;
}
static uint32_t bmp_sample(const struct preview_data *p,const struct bmp_view *b,unsigned x,unsigned y){
 if(b->sampled){
  unsigned cols=b->width<32?b->width:32,rows=b->height<32?b->height:32;
  const uint8_t *q=p->data+1024+(y*rows/64*32+x*cols/64)*3;
  return (uint32_t)q[0]<<16|(uint32_t)q[1]<<8|q[2];
 }
 unsigned sx=x*b->width/64,sy=y*b->height/64;
 if(!b->top_down)sy=b->height-1-sy;
 const uint8_t *q=p->data+b->offset+sy*b->stride+sx*b->bpp;
 return (uint32_t)q[2]<<16|(uint32_t)q[1]<<8|q[0];
}
static bool bmp_publish(uint32_t generation){
 /* 16 retained 16x16 cells: exact existing compositor budget. */
 for(unsigned y=0;y<64;y+=16)for(unsigned x=0;x<64;x+=16){
  for(unsigned j=0;j<16;++j)for(unsigned i=0;i<16;++i)
   bmp_pixels[j*16+i]=bmp_sample(&preview.content,&bmp,x+i,y+j);
  if(!sty_patch_encode(bmp_patch,sizeof bmp_patch,generation,368+x,192+y,16,16,bmp_pixels))return false;
  struct sty_reply q=sty_window_patch(0,bmp_patch,sizeof bmp_patch);
  if(q.status!=STY_OK||!q.value||q.value>UINT32_MAX)return false;
  generation=(uint32_t)q.value;
 }
 return true;
}
static uint8_t preview_request[STY_EX_PREVIEW_REQUEST];
static bool preview_is_text(const struct preview_data *p){
 for(unsigned i=0;i<p->count;){
  uint32_t cp;size_t n;
  if(!sty_utf8_next(p->data+i,p->count-i,&cp,&n)||
     (cp<32&&cp!=9&&cp!=10&&cp!=13)||(cp>=127&&cp<=159))return false;
  uint32_t advance;
  if(cp!=9&&cp!=10&&cp!=13&&!sty_glyph_advance(cp,&advance))return false;
  i+=(unsigned)n;
 }
 return true;
}
static void preview_wipe(void){
 for(unsigned i=0;i<sizeof preview.content.data;++i)preview.content.data[i]=0;
 preview.content.count=0;preview.content.total=0;preview.content.image_width=preview.content.image_height=0;
}
static void preview_close(void){
 preview_wipe();
 preview.active=preview.image=preview.confirm=preview.cancelling=false;
 preview.id=preview.bytes_done=0;preview.version=0;preview.page=preview.next=0;
 bmp=(struct bmp_view){0};
 for(unsigned i=0;i<256;++i)bmp_pixels[i]=0;
 for(unsigned i=0;i<sizeof bmp_patch;++i)bmp_patch[i]=0;
}
static struct sty_reply snapshot_submit(unsigned index,unsigned version){
 preview_wipe();
 if(index>=v.count||v.rows[index].kind!=1||v.first>UINT64_MAX-index)return (struct sty_reply){STY_F_INVALID,0};
 const struct sty_explorer_row *r=&v.rows[index];
 if(version==3&&r->bytes>STY_EX_SNAPSHOT_VERIFY_MAX)return (struct sty_reply){STY_F_FULL,0};
 bool encoded=version==5?sty_ex_image_encode(preview_request,sizeof preview_request,v.location,v.first+index,r->id,r->revision):version==4?sty_ex_verify_encode(preview_request,sizeof preview_request,v.location,v.first+index,r->id,r->revision):
  sty_ex_snapshot_encode(preview_request,sizeof preview_request,v.location,v.first+index,r->id,r->revision);
 if(!encoded)return (struct sty_reply){STY_F_INVALID,0};
 struct sty_reply q=sty_ex_preview_submit(preview_request,sizeof preview_request);
 for(unsigned i=0;i<sizeof preview_request;++i)preview_request[i]=0;
 if(q.status==STY_F_OK&&!q.value)q.status=STY_F_CORRUPT;
 return q;
}
static uint64_t snapshot_take(uint64_t id,unsigned index,unsigned version){
 uint64_t rc=sty_explorer_take(id,packets.snapshot,sizeof packets.snapshot).status;
 if(rc==STY_F_BUSY)return rc;
 struct sty_ex_snapshot result={0};
 if(rc==STY_F_OK){
  const struct sty_explorer_row *r=&v.rows[index];
  struct sty_ex_image image={0};
  bool decoded=version==5?sty_ex_image_decode(packets.snapshot,sizeof packets.snapshot,&image):sty_ex_snapshot_decode(packets.snapshot,sizeof packets.snapshot,&result);
  if(version==5&&decoded)result=image.file;
  if(sty_le32(packets.snapshot)!=version||!decoded||
     result.id!=r->id||result.revision!=r->revision||result.total!=r->bytes)rc=STY_F_STALE;
  else{
   unsigned count=version==5?STY_EX_VERIFY_MAX:result.count;
   for(unsigned i=0;i<count;++i)preview.content.data[i]=packets.snapshot[40+i];
   preview.content.count=result.count;preview.content.total=result.total;
   preview.content.image_width=image.width;preview.content.image_height=image.height;
  }
 }
 for(unsigned i=0;i<sizeof packets.snapshot;++i)packets.snapshot[i]=0;
 return rc;
}
/* Automatic tiny thumbnails and small files keep their bounded fast path. */
static uint64_t read_snapshot_version(unsigned index,unsigned version){
 struct sty_reply q=snapshot_submit(index,version);
 if(q.status!=STY_F_OK)return q.status;
 uint64_t rc;
 do{rc=snapshot_take(q.value,index,version);if(rc==STY_F_BUSY)(void)sty_yield();}while(rc==STY_F_BUSY);
 return rc;
}
static uint64_t read_snapshot(unsigned index){return read_snapshot_version(index,3);}
static void preview_finish(void){
 if(preview.status==STY_F_OK){
  preview.image=bmp_decode(&preview.content,&bmp);
  preview.hex=!preview_is_text(&preview.content)&&!preview.image;
  recent_record(&v.rows[v.selected]);
 }
}
static bool preview_begin(unsigned version){
 preview.confirm=false;preview.version=version;
 struct sty_reply q=snapshot_submit(v.selected,version);
 preview.status=q.status;
 if(q.status==STY_F_OK){preview.id=q.value;preview.status=STY_F_BUSY;}
 return true;
}
static bool preview_step(void){
 if(!preview.id)return false;
 uint64_t rc=snapshot_take(preview.id,v.selected,preview.version);
 if(rc==STY_F_BUSY){
  struct sty_ex_progress p;
  if(sty_ex_progress(preview.id,progress_wire,sizeof progress_wire).status==STY_F_OK&&
     sty_ex_progress_decode(progress_wire,sizeof progress_wire,&p)&&p.sequence==v.location.sequence&&
     p.bytes_total==v.rows[v.selected].bytes&&p.bytes_done>=preview.bytes_done&&
     p.bytes_done-preview.bytes_done>=65536){
   preview.bytes_done=p.bytes_done;return true;
  }
  return false;
 }
 preview.id=0;
 if(preview.cancelling){preview_close();return true;}
 preview.status=rc;preview_finish();return true;
}
static bool bmp_name(const struct sty_explorer_row *r);
static unsigned image_version(const struct sty_explorer_row *r,unsigned normal){return bmp_name(r)&&r->bytes>STY_EX_VERIFY_MAX?5:normal;}
static bool open_selected(void){
 if(v.computer||v.properties||v.scope_uncertain||v.status!=STY_F_OK||v.selected>=v.count)return false;
 const struct sty_explorer_row *r=&v.rows[v.selected];
 if(r->kind==2){
  if(v.depth==UINT32_MAX){edit.result=STY_F_FULL;edit.notice=true;return true;}
  change_directory(false);return true;
 }
 if(r->kind!=1||v.first>UINT64_MAX-v.selected)return false;
 bool capsule=false;
 if(r->name_bytes>8){const uint8_t *p=r->name+r->name_bytes-8;const char *ext=".capsule";capsule=true;
  for(unsigned i=0;i<8;i++){unsigned c=p[i];if(c>='A'&&c<='Z')c+='a'-'A';if(c!=(unsigned)ext[i])capsule=false;}}
 if(r->name_bytes>4){
  const uint8_t *p=r->name+r->name_bytes-4;
  if(capsule||(p[0]=='.'&&(p[1]=='t'||p[1]=='T')&&(p[2]=='e'||p[2]=='E')&&(p[3]=='a'||p[3]=='A'))){
   /* Read-only catalog review can replace the primary mount on cancel.
    * Renew the observed receipt, but never open a substitute or changed file. */
   const uint64_t id=r->id,revision=r->revision,directory=v.location.directory,root_id=v.root_id;
   const unsigned volume=v.active_volume;
   refresh();
   if(v.status!=STY_F_OK||v.computer||v.scope_uncertain||v.active_volume!=volume||
      v.root_id!=root_id||v.location.directory!=directory||v.selected>=v.count||
      v.rows[v.selected].kind!=1||v.rows[v.selected].id!=id||
      v.rows[v.selected].revision!=revision||v.first>UINT64_MAX-v.selected){
    edit.result=v.status==STY_F_OK?STY_F_STALE:v.status;edit.notice=true;return true;
   }
   if(!sty_ex_preview_encode(preview_request,sizeof preview_request,v.location,v.first+v.selected,id,revision))return false;
   if(capsule)preview_request[0]=2; /* same scoped selection, distinct import action */
   struct sty_reply reply=sty_call(0x14eu,10,(uintptr_t)preview_request,sizeof preview_request);
   if(reply.status!=STY_F_INVALID){edit.result=reply.status;edit.notice=reply.status!=STY_F_OK;return true;}
  }
 }
 preview_close();preview.active=true;preview.hex=false;preview.starts[0]=0;
 if(r->bytes>STY_EX_SNAPSHOT_VERIFY_MAX){
  preview.confirm=true;preview.status=STY_F_BUSY;return true;
 }
 if(r->bytes>STY_EX_VERIFY_MAX)return preview_begin(image_version(r,3));
 preview.status=read_snapshot(v.selected);preview_finish();return true;
}
static bool bmp_name(const struct sty_explorer_row *r){
 if(r->kind!=1||r->name_bytes<5||r->bytes<54)return false;
 const uint8_t *p=r->name+r->name_bytes-4;
 return p[0]=='.'&&(p[1]=='b'||p[1]=='B')&&(p[2]=='m'||p[2]=='M')&&(p[3]=='p'||p[3]=='P');
}
static void thumbnails_prepare(void){
 if(!thumbnails_dirty)return;
 thumbnails_dirty=false;
 for(unsigned i=0;i<v.count;++i){
  if(!bmp_name(&v.rows[i])||v.rows[i].bytes>STY_EX_SNAPSHOT_VERIFY_MAX)continue;
  uint64_t result=read_snapshot_version(i,image_version(&v.rows[i],3));
  if(result==STY_F_STALE||result==STY_F_DENIED||result==STY_F_UNCERTAIN){
   /* If a snapshot/owner is no longer valid, publish none of its images. */
   preview_wipe();thumbnails_reset();thumbnails_dirty=false;return;
  }
  struct bmp_view b;
  if(result==STY_F_OK&&bmp_decode(&preview.content,&b)){
   for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)
    thumbnails[i].rgb[y*8+x]=bmp_sample(&preview.content,&b,x*8,y*8);
   thumbnails[i].valid=true;
  }
  preview_wipe();(void)sty_yield();
 }
}
static bool thumbnails_publish(uint32_t generation){
 for(unsigned k=0;k<v.count;++k)if(thumbnails[k].valid){
  unsigned x=(184+(k%TILE_COLS)*TILE_W+112+15)&~15u;
  unsigned y=(144+(k/TILE_COLS)*TILE_H+8+15)&~15u;
  for(unsigned j=0;j<16;++j)for(unsigned i=0;i<16;++i)
   bmp_pixels[j*16+i]=thumbnails[k].rgb[(j/2)*8+i/2];
  if(!sty_patch_encode(bmp_patch,sizeof bmp_patch,generation,x,y,16,16,bmp_pixels))return false;
  struct sty_reply q=sty_window_patch(0,bmp_patch,sizeof bmp_patch);
  if(q.status!=STY_OK||!q.value||q.value>UINT32_MAX)return false;
  generation=(uint32_t)q.value;
 }
 return true;
}
/* Re-find stable object ID, then re-read the visible page before acting.
 * No arbitrary directory ID is ever passed to the broker. */
static bool recent_locate(uint64_t id,unsigned kind,uint64_t revision){
 uint64_t cursor=0;
 for(;;){
  struct sty_ex_receipt at;unsigned count;
  uint64_t rc=request(STY_EX_PAGE,cursor,STY_EX_PAGE_BYTES);
  if(rc!=STY_F_OK){v.status=rc;break;}
  if(!sty_ex_page_decode(wire,sizeof wire,&at,search_page,STY_EX_PAGE_ROWS,&count)){v.status=STY_F_CORRUPT;break;}
  if(!search_same(at,v.location)){v.status=STY_F_STALE;break;}
  for(unsigned i=0;i<count;++i)if(search_page[i].id==id){
   if(search_page[i].kind!=kind||(kind==1&&search_page[i].revision!=revision)||cursor>UINT64_MAX-i)goto stale;
   uint64_t ordinal=cursor+i;
   v.first=ordinal/ROWS*ROWS;load();
   unsigned pos=(unsigned)(ordinal-v.first);
   if(v.status!=STY_F_OK||!search_same(at,v.location)||pos>=v.count||v.rows[pos].id!=id||
      v.rows[pos].kind!=kind||(kind==1&&v.rows[pos].revision!=revision))goto stale;
   v.selected=pos;return true;
  }
  if(count<STY_EX_PAGE_ROWS||cursor>UINT64_MAX-count)goto stale;
  cursor+=count;(void)sty_yield();
 }
 v.count=0;return false;
stale:
 v.status=STY_F_STALE;v.count=0;return false;
}
static bool recent_open(unsigned i){
 if(i>=recent_count)return false;
 const struct recent_file r=recent[i];
 if(!reopen_root(r.slot,r.mount,r.root))return true;
 if(r.graph){
  if(!restore_graph(r.depth,r.root,&r.graph_path))return pin_unavailable();
 }else for(unsigned j=0;j<r.depth;++j){
  if(!recent_locate(r.parents[j],2,0))return true;
  change_directory(false);
  if(v.status!=STY_F_OK||v.depth!=j+1||v.location.directory!=r.parents[j])return pin_unavailable();
 }
 if(!recent_locate(r.id,1,r.revision))return true;
 return open_selected();
}
static bool preview_key(uint32_t code){
 if(preview.confirm){
  if(code==0x1c)return preview_begin(image_version(&v.rows[v.selected],4));
  if(code==0x01||code==0x0e){preview_close();return true;}
  return false;
 }
 if(preview.id){
  if((code==0x01||code==0x0e)&&!preview.cancelling){
   uint64_t rc=sty_ex_cancel(preview.id).status;
   if(rc==STY_F_OK||rc==STY_F_END){preview.cancelling=true;return true;}
  }
  return false;
 }
 if(code==0x01||code==0x0e){preview_close();return true;}
 if(preview.status!=STY_F_OK)return false;
 if(code==0x23){
  struct bmp_view image;
  if(bmp_decode(&preview.content,&image)){preview.image=!preview.image;preview.hex=!preview.image;bmp=image;preview.page=0;return true;}
  if(preview_is_text(&preview.content)){preview.hex=!preview.hex;preview.page=0;return true;}
 }
 if(preview.image)return false;
 if(code==0x149&&preview.page){--preview.page;return true;}
 if(code==0x151&&preview.next<preview.content.count&&preview.page+1<sizeof preview.starts/sizeof preview.starts[0]){
  preview.starts[++preview.page]=(uint16_t)preview.next;return true;
 }
 return false;
}
/* Action palette shares the real controller, not a second file API. */
static bool context_menu,context_selected;
/* Only explicit search input accepts text. Never interpret received
 * content as a path, command, file authority or automatic mutation. */
static uint64_t drop_pending;
static unsigned drop_pending_kind;
static uint64_t drop_save; /* authenticated file save awaiting system result */
static struct sty_drop_content_receiver drop_receiver;
static bool drop_receiving(void){return drop_receiver.id!=0;}
static unsigned drop_notice; /* 1 confirmed, 2 rejected, 3 unconfirmed, 4 cancelled */
static struct sty_drop_memory_sender drop_sender;
static uint8_t drop_snapshot[STY_EX_VERIFY_MAX];
static struct sty_drop_file_sender drop_file;
static uint64_t drop_file_gesture,drop_file_total;
static bool drop_file_cancelled;
static uint8_t drop_file_wire[64];
static bool drop_file_active(void){return drop_file_gesture||(drop_file.phase!=STY_DFS_IDLE&&drop_file.phase!=STY_DFS_DONE);}
static bool drop_busy(void){return drop_file_active()||drop_sender.id||drop_receiving()||drop_save;}
static void drop_file_wipe(void){volatile uint8_t *p=drop_file_wire;for(size_t i=0;i<sizeof drop_file_wire;i++)p[i]=0;}
static bool drop_file_step(void){
 if(drop_file_gesture){
  struct sty_reply q=sty_ex_drop_file_take(drop_file_wire);
  if(q.status==STY_F_BUSY)return false;
  uint64_t gesture=sty_ex_le64(drop_file_wire),grant=sty_ex_le64(drop_file_wire+8),transfer=sty_ex_le64(drop_file_wire+16),bytes=sty_ex_le64(drop_file_wire+24);
  bool valid=!q.status&&gesture==drop_file_gesture&&bytes==drop_file_total&&transfer;
  drop_file_wipe();drop_file_gesture=drop_file_total=0;
  drop_file=(struct sty_drop_file_sender){0};
  if(!valid||!sty_drop_file_send_adopt(&drop_file,transfer,grant,bytes)){if(!q.status&&transfer)(void)sty_drop_control(STY_DROP_CANCEL,transfer);drop_notice=2;return true;}
  return true;
 }
 if(!drop_file_active()||!sty_drop_file_send_step(&drop_file))return false;
 drop_notice=drop_file_cancelled?4:drop_file.drop_status==STY_DD_OK?1:drop_file.drop_status==STY_DD_RECEIVER_REJECTED?2:3;
 return true;
}
static void drop_snapshot_wipe(void){
 volatile uint8_t *p=drop_snapshot;for(size_t i=0;i<sizeof drop_snapshot;i++)p[i]=0;
}
static bool drop_send_step(void){
 if(!drop_sender.id)return false;
 if(!sty_drop_memory_step(&drop_sender,drop_snapshot,sizeof drop_snapshot))return false;
 drop_snapshot_wipe();
 drop_notice=drop_sender.outcome==STY_DD_OK?1:drop_sender.outcome==STY_DD_RECEIVER_REJECTED?2:3;return true;
}
static uint8_t drop_text[SEARCH_MAX];
static size_t drop_used;
static bool drop_search_ready(void){return search.active&&!search.sort&&!search.running&&!edit.op&&!transfer_id&&!preview.active;}
static void drop_search_wipe(void *ctx){(void)ctx;volatile uint8_t *p=drop_text;for(size_t i=0;i<sizeof drop_text;i++)p[i]=0;drop_used=0;}
static bool drop_search_prepare(void *ctx,enum sty_drop_type type,uint64_t total){
 drop_search_wipe(ctx);return drop_search_ready()&&type==STY_DROP_UTF8&&total&&total<=sizeof search.query-search.len;
}
static enum sty_dc_stage drop_search_stage(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 (void)ctx;if(!drop_search_ready()||at!=drop_used||n>sizeof drop_text-drop_used)return STY_DC_REFUSE;
 for(size_t i=0;i<n;i++)drop_text[drop_used+i]=p[i];
 drop_used+=n;return STY_DC_STAGED;
}
static bool drop_search_validate(void *ctx){
 (void)ctx;if(!drop_search_ready()||!drop_used||drop_used>sizeof search.query-search.len)return false;
 for(size_t i=0;i<drop_used;){uint32_t cp;size_t len;
  if(!sty_utf8_next(drop_text+i,drop_used-i,&cp,&len)||cp<32||(cp>=127&&cp<=159))return false;
  i+=len;
 }return true;
}
static bool drop_search_commit(void *ctx){
 bool ok=drop_search_validate(ctx)&&search_text(drop_text,drop_used);drop_search_wipe(ctx);return ok;
}
static bool drop_receive_step(void){
 if(!drop_receiving()||!sty_drop_content_step(&drop_receiver))return false;
 drop_notice=drop_receiver.outcome==STY_DC_OK?1:drop_receiver.outcome==STY_DC_CANCELLED?4:2;return true;
}
static bool drop_save_step(void){
 if(!drop_save)return false;
 struct sty_reply q=sty_drop_replace_result(drop_save);
 if(q.status==STY_DD_BUSY)return false;
 drop_save=0;
 drop_notice=q.status||q.value>1?3:q.value?1:2;
 if(drop_notice==1)refresh();
 return true;
}
static bool drop_cancel_active(void){
 if(drop_save){struct sty_reply q=sty_drop_control(STY_DROP_CANCEL,drop_save);
  if(q.status!=STY_DD_BUSY){drop_save=0;drop_notice=q.status?3:4;}return true;}
 if(drop_file_gesture){struct sty_reply q=sty_ex_drop_file_cancel(drop_file_gesture);if(q.status==STY_F_BUSY)return true;
  drop_file_gesture=drop_file_total=0;drop_file_wipe();drop_notice=q.status?3:4;return true;}
 if(drop_file_active()){if(sty_drop_file_send_cancel(&drop_file)){drop_file_cancelled=true;if(drop_file.phase==STY_DFS_DONE)drop_notice=4;}return true;}
 if(drop_receiving()){(void)sty_drop_content_cancel(&drop_receiver);drop_notice=4;return true;}
 if(drop_sender.id){
  struct sty_reply q=sty_drop_control(STY_DROP_CANCEL,drop_sender.id);
  if(q.status!=STY_DD_BUSY){drop_sender.id=0;drop_sender.outcome=q.status?q.status:STY_DD_STALE;drop_snapshot_wipe();drop_notice=q.status?3:4;}
  return true;
 }
 return false;
}
static bool drop_decide(bool accept){
 uint64_t id=drop_pending;unsigned kind=drop_pending_kind;drop_pending=0;drop_pending_kind=0;
 if(!id)return false;
 if(!accept||!drop_search_ready()){(void)sty_drop_control(STY_DROP_CANCEL,id);return true;}
 if(kind==STY_DROP_STREAM_OFFER){
  drop_receiver=(struct sty_drop_content_receiver){0};
  if(sty_drop_content_receive(&drop_receiver,kind,id,(struct sty_dc_sink){0,drop_search_prepare,drop_search_stage,drop_search_validate,drop_search_commit,drop_search_wipe}))
   (void)sty_drop_content_confirm(&drop_receiver);
  else drop_notice=2;
  return true;
 }
 struct sty_reply q=sty_drop_control(STY_DROP_ACCEPT,id);
 if(!q.status)q=sty_drop_read(id,drop_text,sizeof drop_text);
 bool valid=!q.status&&q.value&&q.value<=sizeof drop_text&&q.value<=sizeof search.query-search.len;
 if(valid)for(size_t i=0;i<q.value;){
  uint32_t cp;size_t len;
  if(!sty_utf8_next(drop_text+i,q.value-i,&cp,&len)||cp<32||(cp>=127&&cp<=159)){valid=false;break;}
  i+=len;
 }
 if(valid&&!sty_drop_control(STY_DROP_FINISH,id).status)(void)search_text(drop_text,q.value);
 else (void)sty_drop_control(STY_DROP_CANCEL,id);
 for(unsigned i=0;i<sizeof drop_text;++i)drop_text[i]=0;
 return true;
}
/* A drag exports the object under the initial press, never the old selection
 * or a row encountered during motion. Bind the release to the next offer. */
static struct {
 struct sty_ex_receipt at;
 uint64_t ordinal,id,revision,bytes;
 uint32_t release_sequence;
 int32_t x,y;
 bool held,eligible,preview;
} drag_pick;
static void drag_clear(void){drag_pick.release_sequence=0;drag_pick.eligible=false;}
static bool drag_row_ready(void){
 return !drop_busy()&&!drop_pending&&!preview.active&&!v.computer&&!v.properties&&!v.scope_uncertain&&
  !edit.op&&!search.active&&!quick&&!actions&&!context_menu&&!transfer_id&&v.status==STY_F_OK;
}
static bool drag_matches(bool is_preview,uint32_t sequence){
 if(!drag_pick.eligible||drag_pick.held||!drag_pick.release_sequence||sequence!=drag_pick.release_sequence+1u||drag_pick.preview!=is_preview)return false;
 if(v.selected>=v.count||v.first>UINT64_MAX-v.selected)return false;
 const struct sty_explorer_row *r=&v.rows[v.selected];
 return drag_pick.at.mount==v.location.mount&&drag_pick.at.sequence==v.location.sequence&&drag_pick.at.directory==v.location.directory&&
  drag_pick.ordinal==v.first+v.selected&&drag_pick.id==r->id&&drag_pick.revision==r->revision&&drag_pick.bytes==r->bytes;
}
static bool drop_event(const struct sty_event *ev){
 if(ev->kind!=STY_DROP||ev->size!=8)return false;
 uint64_t id=sty_ex_le64(ev->bytes);if(!id)return false;
 if(ev->code==STY_DROP_CANCEL_NOTICE){
  if(drop_save==id){drop_save=0;drop_notice=4;return true;}
  if(drop_pending==id){drop_pending=0;drop_pending_kind=0;drop_notice=4;return true;}
  if(drop_receiver.id==id){(void)sty_drop_content_cancel(&drop_receiver);drop_notice=4;return true;}
  if(drop_file.drop==id){drop_file_cancelled=true;return true;}
  if(drop_sender.id==id){drop_sender.id=0;drop_snapshot_wipe();drop_notice=4;return true;}
  return false;
 }
 if(ev->code==STY_DROP_REQUEST_TEXT){
  bool file_pick=drag_matches(false,ev->sequence),preview_pick=drag_matches(true,ev->sequence);drag_clear();
  if(preview_pick&&!drop_busy()&&!drop_pending&&preview.active&&preview.status==STY_F_OK&&
     preview.content.count&&preview.content.count==preview.content.total&&
     preview.content.count<=sizeof drop_snapshot&&!preview.content.image_width&&!preview.content.image_height){
   size_t n=preview.content.count;
   if(!preview.image&&!preview.hex&&n<=STY_DROP_TEXT_MAX){
    if(!sty_drop_offer(id,preview.content.data,n).status)return false;
   }else{
    enum sty_drop_type type=preview.image?STY_DROP_IMAGE:preview.hex?STY_DROP_FILE:STY_DROP_UTF8;
    for(size_t i=0;i<n;i++)drop_snapshot[i]=preview.content.data[i];
    if(sty_drop_memory_begin(&drop_sender,id,n,type)){(void)sty_drop_memory_confirm(&drop_sender);drop_notice=0;return true;}
    drop_snapshot_wipe();
   }
  }
  if(file_pick&&drag_row_ready()&&
     v.selected<v.count&&v.first<=UINT64_MAX-v.selected&&v.rows[v.selected].kind==1){
   struct sty_reply q=sty_ex_drop_file_request(drop_file_wire,id,v.location,v.first+v.selected,&v.rows[v.selected]);
   drop_file_wipe();if(q.status==STY_F_OK){drop_file_gesture=id;drop_file_total=v.rows[v.selected].bytes;drop_file_cancelled=false;drop_notice=0;return true;}
  }
  (void)sty_drop_decline(id);return false;
 }
 if(ev->code!=STY_DROP_TEXT_OFFER&&ev->code!=STY_DROP_STREAM_OFFER)return false;
 if(drop_pending||drop_busy()){
  (void)sty_drop_control(STY_DROP_CANCEL,id);return false;
 }
 if(ev->code==STY_DROP_STREAM_OFFER){
  struct sty_reply t=sty_drop_stream_type(id),q=sty_drop_stream_info(id);
  if(!t.status&&!q.status&&t.value==STY_DROP_FILE&&drag_row_ready()){
   /* The drop requests a trusted Save dialog; only the system can authorize
    * its destination. A queued request is never a successful file write. */
   struct sty_reply create=sty_drop_create(id);
   if(!create.status){drop_save=id;drop_notice=0;return true;}
   (void)sty_drop_control(STY_DROP_CANCEL,id);drop_notice=2;return true;
  }
  if(!drop_search_ready()||t.status||t.value!=STY_DROP_UTF8||q.status||!q.value||q.value>sizeof search.query-search.len){(void)sty_drop_control(STY_DROP_CANCEL,id);return false;}
 }else if(!drop_search_ready()){
  (void)sty_drop_control(STY_DROP_CANCEL,id);return false;
 }
 drop_pending=id;drop_pending_kind=ev->code;drop_notice=0;return true;
}
static unsigned context_x,context_y;
static bool actions_open(void){
 if(v.computer||v.properties||v.status!=STY_F_OK||edit.op||search.active||quick)return false;
 context_menu=false;actions=true;return true;
}
static bool action(unsigned i){
 if(!actions||i>8)return false;
 actions=false;
 switch(i){
 case 0:(void)begin_edit(STY_EX_NEW_FILE);break;
 case 1:(void)begin_edit(STY_EX_NEW_DIR);break;
 case 2:(void)begin_edit(STY_EX_RENAME);break;
 case 3:(void)begin_edit(STY_EX_DELETE);break;
 case 4:properties();break;
 case 5:(void)open_selected();break;
 case 6:(void)begin_move(false);break;
 case 7:(void)begin_move(true);break;
 case 8:(void)begin_edit(STY_EX_COPY_FILE);break;
 }
 return true;
}
static bool context_action(unsigned i){
 if(!context_menu||i>7)return false;
 context_menu=false;
 if(!context_selected&&i!=3&&i!=7)return true;
 switch(i){
 case 0:(void)open_selected();break;
 case 1:(void)mark_file(false);break;
 case 2:(void)mark_file(true);break;
 case 3:(void)begin_paste();break;
 case 4:(void)begin_edit(STY_EX_RENAME);break;
 case 5:(void)begin_edit(STY_EX_DELETE);break;
 case 6:properties();break;
 case 7:(void)begin_edit(STY_EX_NEW_DIR);break;
 }
 return true;
}
static unsigned row_at(int32_t x,int32_t y){
 if(x<184||x>=630||y<144)return ROWS;
 if(!v.tiles)return (unsigned)(y-144)/32;
 unsigned dx=(unsigned)(x-184),dy=(unsigned)(y-144);
 if(dx/TILE_W>=TILE_COLS||dx%TILE_W>=140||dy%TILE_H>=96)return ROWS;
 unsigned i=(dy/TILE_H)*TILE_COLS+dx/TILE_W;
 return i<ROWS?i:ROWS;
}
static bool toggle_view(void){
 if(v.computer||v.properties||v.status!=STY_F_OK)return false;
 v.tiles=!v.tiles;state_dirty=true;thumbnails_reset();return true;
}
static bool secondary_pointer(int32_t x,int32_t y){
 if(x<184||x>=630||y<110||y>=370||v.computer||v.properties||v.status!=STY_F_OK||edit.op||search.active||quick||preview.active||transfer_id)return false;
 unsigned i=row_at(x,y);
 context_selected=i<v.count;
 if(context_selected)v.selected=i;
 context_x=(unsigned)x>398?398:(unsigned)x;
 context_y=(unsigned)y>148?148:(unsigned)y;
 actions=false;context_menu=true;return true;
}
static unsigned utf(struct sty_text_run *r,unsigned at,const uint8_t *p,size_t n,unsigned limit){
 while(n&&at<limit&&at<STY_TEXT_GLYPHS){
  uint32_t cp;size_t k;
  if(!sty_utf8_next(p,n,&cp,&k))break;
  r->cp[at++]=cp;p+=k;n-=k;
 }
 return at;
}
static unsigned literal(struct sty_text_run *r,unsigned at,const char *s){
 size_t n=0;while(s[n])++n;return utf(r,at,(const uint8_t *)s,n,STY_TEXT_GLYPHS);
}
static unsigned decimal(struct sty_text_run *r,unsigned at,uint64_t x){
 uint8_t d[20];unsigned n=0;
 do{d[n++]=(uint8_t)('0'+x%10);x/=10;}while(x);
 while(n&&at<STY_TEXT_GLYPHS)r->cp[at++]=d[--n];
 return at;
}
static unsigned nr,nt;
static bool overflow;
static struct sty_text_run discard;
static void rect(unsigned x,unsigned y,unsigned w,unsigned h,uint32_t rgb){
 if(nr>=sizeof frame/sizeof frame[0]){overflow=true;return;}
 frame[nr++]=(struct sty_rect){x,y,w,h,rgb};
}
static struct sty_text_run *line(unsigned x,unsigned y,unsigned width,uint32_t fg,uint32_t bg){
 struct sty_text_run *r=&discard;
 if(nt<STY_TEXT_RUNS)r=&runs[nt++];else overflow=true;
 *r=(struct sty_text_run){.x=x,.y=y,.width=width,.foreground=fg,.background=bg};return r;
}
static void label(unsigned x,unsigned y,unsigned width,uint32_t fg,uint32_t bg,const char *s){
 struct sty_text_run *r=line(x,y,width,fg,bg);r->count=literal(r,0,s);
}
/* Clip by measured glyph width, preserving UTF-8 boundaries and indicating
 * omitted text. Full raw name stays in the row (used for identity checks). */
static unsigned clipped(struct sty_text_run *r,unsigned at,const uint8_t *p,size_t n){
 uint32_t width=0,advance=0,ellipsis=0;
 for(unsigned i=0;i<at;++i)if(sty_glyph_advance(r->cp[i],&advance))width+=advance;
 (void)sty_glyph_advance(0x2026,&ellipsis);
 while(n&&at<STY_TEXT_GLYPHS){
  uint32_t cp;size_t k;
  if(!sty_utf8_next(p,n,&cp,&k)||!sty_glyph_advance(cp,&advance))break;
  if(width>r->width||advance>r->width-width||
     (n>k&&(at+1==STY_TEXT_GLYPHS||ellipsis>r->width-width-advance)))break;
  r->cp[at++]=cp;width+=advance;p+=k;n-=k;
 }
 if(n&&at<STY_TEXT_GLYPHS&&width<=r->width&&ellipsis<=r->width-width)r->cp[at++]=0x2026;
 return at;
}
static unsigned preview_line(struct sty_text_run *r,unsigned pos){
 const struct preview_data *p=&preview.content;
 if(preview.hex){
  static const char digits[]="0123456789ABCDEF";
  /* 12 bytes fit the actual proportional font in the 420px pane. */
  for(unsigned i=0;i<12&&pos<p->count;++i,++pos){
   uint8_t b=p->data[pos];
   r->cp[r->count++]=(uint32_t)digits[b>>4];
   r->cp[r->count++]=(uint32_t)digits[b&15];
   if(i!=11&&pos+1<p->count)r->cp[r->count++]=' ';
  }
  return pos;
 }
 unsigned width=0;
 while(pos<p->count&&r->count<STY_TEXT_GLYPHS){
  uint32_t cp,advance;size_t n;
  if(!sty_utf8_next(p->data+pos,p->count-pos,&cp,&n))break;
  if(cp==10||cp==13){
   pos+=(unsigned)n;
   if(cp==13&&pos<p->count&&p->data[pos]==10)++pos;
   break;
  }
  if(cp==9)cp=' ';
  if(!sty_glyph_advance(cp,&advance)||advance>r->width-width)break;
  r->cp[r->count++]=cp;pos+=(unsigned)n;width+=advance;
 }
 return pos;
}
static void preview_render(const struct theme *t){
 rect(184,110,446,248,t->panel);
 const struct sty_explorer_row *a=&v.rows[v.selected];
 struct sty_text_run *r=line(196,116,420,t->fg,t->panel);
 r->count=clipped(r,literal(r,0,"Просмотр: "),a->name,a->name_bytes);
 if(preview.confirm){
  label(196,164,420,t->accent,t->panel,"Нужна проверка всего файла");
  label(196,196,420,t->fg,t->panel,"Большой файл: проверка может быть долгой");
  label(196,336,420,t->fg,t->panel,"Enter: проверить                  Esc: закрыть");return;
 }
 if(preview.id){
  label(196,164,420,t->accent,t->panel,preview.cancelling?"Отмена проверки...":"Проверка содержимого...");
  r=line(196,196,420,t->fg,t->panel);
  r->count=decimal(r,literal(r,0,"Байт: "),preview.bytes_done);
  r->count=decimal(r,literal(r,r->count," / "),a->bytes);
  label(196,336,420,t->fg,t->panel,"Esc: отменить");return;
 }
 if(preview.status!=STY_F_OK){
  label(196,164,420,t->accent,t->panel,preview.status==STY_F_FULL?"Файл слишком большой для просмотра":
   preview.status==STY_F_STALE?"Файл изменился или том отключён":
   preview.status==STY_F_DENIED?"Чтение запрещено":"Не удалось прочитать файл");
  label(196,336,420,t->fg,t->panel,"Esc: закрыть");return;
 }
 const struct preview_data *p=&preview.content;
 if(preview.image){
  r=line(196,140,420,t->accent,t->panel);
  r->count=decimal(r,literal(r,0,"BMP / "),bmp.width);
  r->count=decimal(r,literal(r,r->count," x "),bmp.height);
  label(196,168,420,t->fg,t->panel,bmp.sampled?"Потоковый предпросмотр":"Предпросмотр 64 x 64");
  label(196,334,420,t->fg,t->panel,"H: HEX / изображение   Esc");
  return;
 }
 r=line(196,140,420,t->accent,t->panel);
 r->count=decimal(r,literal(r,0,preview.hex?"HEX / Байт: ":"Текст / Байт: "),p->count);
 r->count=decimal(r,literal(r,r->count," / "),p->total);
 if(!p->count)label(196,168,420,t->fg,t->panel,"Пустой файл");
 unsigned pos=preview.starts[preview.page];
 for(unsigned i=0;i<7&&pos<p->count;++i){
  r=line(196,168+i*23,420,t->fg,t->panel);
  unsigned next=preview_line(r,pos);
  if(next==pos){--nt;break;}
  if(!r->count)--nt; /* Empty source line: preserve vertical gap, no invalid zero-glyph run. */
  pos=next;
 }
 preview.next=pos;
 label(196,334,420,t->fg,t->panel,p->count<p->total?"Начало файла / PgUp / PgDn / Esc":"PgUp / PgDn   H: текст/HEX   Esc");
}
static unsigned bytes_value(struct sty_text_run *r,unsigned at,uint64_t n){
 unsigned unit=0,remainder=0;
 const char *units[]={" Б"," КиБ"," МиБ"," ГиБ"," ТиБ"," ПиБ"," ЭиБ"};
 while(n>=1024&&unit<6){remainder=(unsigned)(n%1024);n/=1024;++unit;}
 at=decimal(r,at,n);
 /* Display a tenth only when nonzero, without overflowing on 64-bit sizes.
  * Properties still show the exact byte count. */
 unsigned tenth=remainder*10/1024;
 if(unit&&tenth)at=decimal(r,literal(r,at,","),tenth);
 return literal(r,at,units[unit]);
}
static unsigned size_value(struct sty_text_run *r,unsigned at,const struct sty_explorer_row *a){
 return a->kind==2?literal(r,at,"—"):bytes_value(r,at,a->bytes);
}
static unsigned size_label(struct sty_text_run *r,const struct sty_explorer_row *a){
 return size_value(r,0,a);
}
static unsigned search_kind_size(struct sty_text_run *r,const struct sty_explorer_row *a){
 if(a->kind==2)return literal(r,0,"Папка");
 return size_value(r,literal(r,0,"Файл / "),a);
}
/* Extensions are names, not a content signature or a thumbnail. */
static unsigned tile_kind(struct sty_text_run *r,const struct sty_explorer_row *a){
 if(a->kind==2)return literal(r,0,"Папка");
 unsigned dot=a->name_bytes;
 while(dot&&a->name[dot-1]!='.')--dot;
 if(dot<=1||dot==a->name_bytes||a->name_bytes-dot>8)return literal(r,0,"Файл");
 for(unsigned i=dot;i<a->name_bytes;++i){
  unsigned ch=a->name[i];
  if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')))return literal(r,0,"Файл");
 }
 return clipped(r,literal(r,0,"."),a->name+dot,a->name_bytes-dot);
}
static unsigned location_label(struct sty_text_run *r,unsigned at,unsigned slot,const struct folder_label *f){
 at=decimal(r,literal(r,at,"Том "),slot+1);
 if(!f->len)return literal(r,at," / корень");
 return clipped(r,literal(r,at," / "),f->name,f->len);
}
static unsigned breadcrumb(struct sty_text_run *r){
 unsigned at=literal(r,0,"StyleFS");
 if(quick)return literal(r,0,"Быстрый доступ");
 if(v.computer)return literal(r,0,"Мой компьютер");
 /* Keep current component visible, indicate omitted ancestors. */
 if(v.depth){at=literal(r,at,v.depth>1?" / ... / ":" / ");
  at=v.graph?clipped(r,at,v.deep.name,v.deep.len):clipped(r,at,v.path[v.depth-1].name,v.path[v.depth-1].len);}
 return at;
}
static const char *status(void){
 if(drop_file_gesture)return "Deep Drop: проверка выбранного файла / Esc — отменить";
 if(drop_file_active())return drop_file.phase==STY_DFS_RECEIPT?"Deep Drop: ожидается подтверждение":"Deep Drop: передача файла / Esc — отменить";
 if(drop_sender.id)return drop_sender.queued==drop_sender.total?"Deep Drop: ожидается подтверждение":"Deep Drop: передача / Esc — отменить";
 if(drop_save)return "Deep Drop: сохранение файла / Esc — отменить";
 if(drop_receiving())return "Deep Drop: приём текста / Esc — отменить";
 if(drop_pending)return "Deep Drop: Enter — принять текст / Esc — отклонить";
 if(drop_notice==1)return "Deep Drop: содержимое принято";
 if(drop_notice==2)return "Deep Drop: содержимое отклонено";
 if(drop_notice==3)return "Deep Drop: результат не подтверждён";
 if(drop_notice==4)return "Deep Drop: передача отменена";
 if(state_notice&&!preview.active&&!transfer_id&&!edit.op&&!search.active)return "Настройки не сохранены / перезапустите Проводник";
 if(preview.active)return preview.id||preview.confirm?"Проверка / только чтение":preview.status==STY_F_OK?"Проверенный снимок / только чтение":"Снимок / только чтение";
 if(context_menu)return "Контекстное меню / Esc: закрыть";
 if(actions)return "1–9: действие / Esc: закрыть";
 if(quick)return quick_recent?(state_available?"Недавние файлы / профиль":"Недавние файлы этой сессии"):quick_known?(known_profile?"Стандартные папки профиля":"Реальные папки текущего каталога"):state_available?"Закрепления / профиль":"Закрепления до закрытия приложения";
 if(search.active)return search.sort?"Сортировка текущей папки":search.global?"Поиск по доступным томам":"Поиск: только текущая папка";
 if(edit.notice&&edit.result!=STY_F_OK)return edit_status();
 if(clipboard.op)return clipboard.op==STY_EX_MARK_MOVE?"Выбран для переноса: Ctrl+V":"Выбран для копирования: Ctrl+V";
 if(edit.notice)return edit_status();
 switch(v.status){
 case STY_F_OK:return v.properties?"Свойства выбранного объекта":v.computer?(v.disk_count>1?"Enter: открыть выбранный том":"Сведения о томе"):v.count?"Enter: открыть  /  Backspace: вверх":"Пустая папка";
 case STY_F_DENIED:return "Нет разрешения";
 case STY_F_STALE:return "Данные изменились — F5";
 case STY_F_END:return "Нет доступного тома";
 case STY_F_BUSY:return "Занято";
 case STY_F_IO:return "Ошибка чтения";
 default:return "Данные недоступны";
 }
}
/* The installed sidebar is a navigation surface, not a second catalog.
 * Every click resolves the currently admitted profile using known_show.
 * Retain the diagnostic layout only in packages with no profile grant. */
enum { SIDEBAR_TOP=184,SIDEBAR_STEP=26 };
static bool profile_sidebar(void){
 return state_profile&&!quick&&!preview.active&&!actions&&!context_menu&&!search.active&&!edit.op&&!transfer_id;
}
static bool sidebar_open(unsigned i){
 if(i>=KNOWN_COUNT||!profile_sidebar())return false;
 bool properties_open=v.properties;v.properties=false;
 if(!known_show()){v.properties=properties_open;return false;}
 if(known_status!=STY_F_OK||!known[i].id)return true; /* real missing/unavailable state */
 return known_open(i);
}
static bool render(void){
 const bool sidebar=profile_sidebar();
 const struct theme *t=&palettes[v.warm?1:0];
 const bool tile_images=v.tiles&&!v.computer&&!v.properties&&!preview.active&&!quick&&!actions&&
  !context_menu&&!search.active&&!edit.op&&!transfer_id&&v.status==STY_F_OK;
 if(tile_images)thumbnails_prepare();
 nr=nt=0;overflow=false;
 rect(0,0,WIDTH,HEIGHT,t->body);
 rect(0,0,WIDTH,32,t->bar);rect(0,32,WIDTH,36,t->panel);
 rect(0,68,WIDTH,36,t->bar);rect(0,104,174,266,t->panel);
 rect(0,370,WIDTH,30,t->bar);
 rect(4,quick?184:v.computer?148:112,166,28,t->selection);
 if(!preview.active&&!v.tiles&&!quick&&!v.computer&&!v.properties&&v.status==STY_F_OK&&v.count)
  rect(184,144+v.selected*32,446,30,t->selection);
 label(12,6,600,t->fg,t->bar,"Проводник     Быстрый доступ       Действия");
 label(12,40,40,v.depth&&!v.computer?t->fg:t->accent,t->panel,"<");
 label(54,40,40,v.depth<v.trail&&!v.computer?t->fg:t->accent,t->panel,">");
 label(96,40,48,v.depth&&!v.computer?t->fg:t->accent,t->panel,"Вверх");
 struct sty_text_run *address=line(150,40,476,t->fg,t->panel);
 address->count=breadcrumb(address);
 label(12,76,142,t->fg,t->bar,"Обновить");
 label(166,76,142,t->fg,t->bar,v.properties?"Закрыть":"Свойства");
 label(320,76,306,t->fg,t->bar,"Тема    Поиск    Сортировка    Вид");
 label(12,116,150,t->fg,v.computer?t->panel:t->selection,"Каталог");
 label(12,152,150,t->fg,v.computer?t->selection:t->panel,"Мой компьютер");
 if(sidebar)for(unsigned i=0;i<KNOWN_COUNT;++i){
  bool current=known_profile&&known[i].id&&!v.computer&&v.location.mount==profile_places.mount&&v.location.directory==known[i].id;
  label(12,SIDEBAR_TOP+4+i*SIDEBAR_STEP,150,current?t->accent:t->fg,t->panel,known_names[i]);
 }
 if(preview.active)preview_render(t);
 else if(quick){
  label(12,188,150,t->fg,t->selection,"Быстрый доступ");
  if(quick_recent){
   label(188,114,434,t->fg,t->body,"Недавно просмотренные файлы");
   if(!recent_count)label(188,150,434,t->fg,t->body,"История пуста");
   for(unsigned i=0;i<recent_count;++i){
    const struct recent_file *f=&recent[i];
    struct sty_text_run *r=line(188,144+i*34,330,t->fg,t->body);
    r->count=decimal(r,0,i+1);r->count=decimal(r,literal(r,r->count,". Том "),f->slot+1);
    r->count=clipped(r,literal(r,r->count," / "),f->name,f->len);
    label(526,144+i*34,104,t->accent,t->body,"Убрать");
   }
   label(188,350,434,t->accent,t->body,"Ctrl+H: закрепления");
  }else if(quick_known){
   label(188,114,434,t->fg,t->body,known_profile?"Стандартные папки профиля":"Стандартные папки текущего каталога");
   unsigned shown=0;
   for(unsigned i=0;i<KNOWN_COUNT;++i)if(known[i].id){
    struct sty_text_run *r=line(188,144+i*26,434,t->fg,t->body);
    r->count=literal(r,decimal(r,0,i+1),". ");r->count=literal(r,r->count,known_names[i]);++shown;
   }
   if(!shown)label(188,144,434,t->fg,t->body,known_status==STY_F_OK?"Стандартные папки не найдены":"Не удалось проверить папки");
   if(known_status==STY_F_FULL)label(188,328,434,t->accent,t->body,"Проверена только часть каталога");
   label(188,350,434,t->accent,t->body,"Ctrl+J: закрепления");
  }else{
  label(188,114,434,t->fg,t->body,"Закреплённые папки");
  for(unsigned i=0;i<PIN_MAX;++i){
   const struct pin *p=&pins[i];
   struct sty_text_run *r=line(188,150+i*48,330,t->fg,t->body);
   r->count=decimal(r,0,i+1);r->count=literal(r,r->count,". ");
   if(p->depth){
    r->count=decimal(r,literal(r,r->count,"Том "),p->slot+1);
    r->count=clipped(r,literal(r,r->count," / "),p->name,p->len);}
   else r->count=literal(r,r->count,"Свободно");
   if(p->depth)label(526,150+i*48,104,t->accent,t->body,"Убрать");
  }
  label(188,310,434,t->fg,t->body,"Ctrl+D: закрепить текущую папку");
  label(188,330,434,t->accent,t->body,"Ctrl+H: недавние файлы");
  label(188,350,434,t->accent,t->body,"Ctrl+J: стандартные папки");
  }
 }else if(context_menu){
  rect(context_x,context_y,232,216,t->panel);
  label(context_x+8,context_y+2,216,t->accent,t->panel,"Действия");
  static const char *names[]={"Открыть / просмотр","Копировать","Вырезать","Вставить","Переименовать","Удалить","Свойства","Создать папку"};
  bool selected=context_selected&&v.selected<v.count;
  for(unsigned i=0;i<8;++i){
   bool enabled=i==3?clipboard.op!=0:i==7?true:selected;
   label(context_x+8,context_y+24+i*24,216,enabled?t->fg:t->accent,t->panel,names[i]);
  }
 }else if(actions){
  rect(184,110,446,248,t->panel);
  label(196,116,420,t->fg,t->panel,"Действия с файлами");
  static const char *names[]={"1. Создать файл","2. Создать папку","3. Переименовать","4. Удалить","5. Свойства","6. Открыть / просмотр","7. Переместить вверх","8. Переместить в корень","9. Копировать файл"};
  for(unsigned i=0;i<9;++i){
   bool enabled=i<2||(v.selected<v.count&&((i!=6&&i!=7)||v.depth)&&(i!=8||v.rows[v.selected].kind==1));
   label(196,146+24*i,420,enabled?t->fg:t->accent,t->panel,names[i]);
  }
 }else if(search.active){
  rect(184,110,446,248,t->panel);
  label(196,116,420,t->fg,t->panel,search.sort?"Сортировка текущей папки":search.global?"Поиск по компьютеру":"Поиск в текущей папке");
  rect(196,140,420,28,t->body);
  struct sty_text_run *q=line(204,146,402,t->fg,t->body);
  q->count=search.sort?literal(q,0,search.sort==1?"Имя (N) / Размер (S) / Реверс (R)":"Размер (S) / Имя (N) / Реверс (R)"):search.len?clipped(q,0,search.query,search.len):literal(q,0,"Введите имя");
  for(unsigned i=0;i<search.count;++i){
   const struct sty_explorer_row *a=&search.rows[i];
   uint32_t bg=i==search.selected?t->selection:t->panel;
   if(i==search.selected)rect(196,178+i*24,420,22,bg);
   struct sty_text_run *r=line(198,180+i*24,search.global?148:274,t->fg,bg);
   r->count=clipped(r,0,a->name,a->name_bytes);
   if(search.global){
    r=line(350,180+i*24,144,t->fg,bg);
    r->count=location_label(r,0,search.hits[i].slot,&search.hits[i].folder);
   }
   /* Keep five real results within the 32-run compositor limit.
    * Type and size share a single measured column, no invented metadata. */
   r=line(search.global?498:476,180+i*24,search.global?124:146,t->fg,bg);
   r->count=search_kind_size(r,a);
  }
  label(196,304,420,t->fg,t->panel,search.more&&!search.running?"Enter: показать / Ctrl+Enter: открыть / PgDn":search.complete&&search.count?"Enter: показать / Ctrl+Enter: открыть":search.sort?"Esc: закрыть":"Enter: искать / Esc: закрыть");
  struct sty_text_run *r=line(196,330,420,t->accent,t->panel);
  if(search.status!=STY_F_OK)r->count=literal(r,0,search.status==STY_F_STALE?"Данные изменились — Esc, F5":"Поиск прерван: ошибка чтения");
  else if(search.running)r->count=literal(r,0,"Поиск...");
  else if(search.global&&search.unavailable)r->count=decimal(r,literal(r,0,"Недоступных томов: "),search.unavailable);
  else if(search.complete&&!search.count)r->count=literal(r,0,"Ничего не найдено");
  else if(search.complete||search.more){r->count=decimal(r,literal(r,0,"Проверено объектов: "),search.checked);}
  else r->count=literal(r,0,"Поиск по имени");
 }else if(transfer_id){
  rect(184,110,446,248,t->panel);
  label(196,122,310,t->fg,t->panel,edit.op==STY_EX_CROSS_PASTE&&clipboard.op==STY_EX_MARK_MOVE?(directory_paste()?"Перенос папки":"Перенос файла"):directory_paste()?"Копирование папки":"Копирование файла");
  if(transfer_progress.total){
   struct sty_text_run *percent=line(512,122,104,t->accent,t->panel);
   unsigned value=transfer_progress.bytes_total?transfer_fill(transfer_progress.bytes_done,transfer_progress.bytes_total,100):
       transfer_fill(transfer_progress.done,transfer_progress.total,100);
   /* The percentage describes staged bytes/objects, not commit success.
    * The separate status line still requires the final durable receipt. */
   percent->count=literal(percent,decimal(percent,0,value),"%");
  }
  struct sty_text_run *r=line(196,150,420,t->fg,t->panel);
  r->count=clipped(r,0,edit.name,edit.len);
  r=line(196,174,204,t->fg,t->panel);
  r->count=location_label(r,literal(r,0,"Из: "),edit.slot,&edit.folder);
  struct folder_label dest=current_folder();
  r=line(408,174,208,t->fg,t->panel);
  r->count=location_label(r,literal(r,0,"В: "),v.active_volume,&dest);
  r=line(196,198,420,t->fg,t->panel);
  if(transfer_progress.total){
   r->count=decimal(r,literal(r,0,"Объекты: "),transfer_progress.done);
   r->count=decimal(r,literal(r,r->count," / "),transfer_progress.total);
  }else r->count=literal(r,0,"Подготовка...");
  r=line(196,220,420,t->fg,t->panel);
  if(transfer_progress.total){
   r->count=decimal(r,literal(r,0,"Байт: "),transfer_progress.bytes_done);
   r->count=decimal(r,literal(r,r->count," / "),transfer_progress.bytes_total);
  }else r->count=literal(r,0,"Ожидание данных службы");
  rect(196,244,420,12,t->body);
  if(transfer_progress.total){
   unsigned fill=transfer_progress.bytes_total?transfer_fill(transfer_progress.bytes_done,transfer_progress.bytes_total,420):
      transfer_fill(transfer_progress.done,transfer_progress.total,420);
   if(fill)rect(196,244,fill,12,t->accent);
  }
  label(196,265,420,t->accent,t->panel,transfer_cancelling?"Отмена запрошена":transfer_paused?(transfer_progress.total?"Пауза":"Подготовка к паузе..."):transfer_progress.total&&transfer_progress.bytes_done==transfer_progress.bytes_total&&(!directory_paste()||transfer_progress.done==transfer_progress.total)?"Завершение записи...":"Копирование...");
  rect(196,294,176,32,t->body);
  label(204,302,160,t->fg,t->body,"Отмена");
  rect(380,294,236,32,t->body);
  label(388,302,220,t->fg,t->body,transfer_paused?"Продолжить (Ctrl+P)":"Пауза (Ctrl+P)");
 }else if(edit.op){
  rect(184,110,446,248,t->panel);
  label(196,122,420,t->fg,t->panel,edit.replace?"Заменить существующий файл?":edit.op==STY_EX_NEW_FILE?"Создать файл":edit.op==STY_EX_NEW_DIR?"Создать папку":edit.op==STY_EX_RENAME?"Переименовать":edit.op==STY_EX_MOVE_UP?"Переместить объект?":edit.op==STY_EX_COPY_FILE?"Копировать под новым именем":edit.op==STY_EX_CROSS_PASTE?(clipboard.op==STY_EX_MARK_MOVE?"Перенести с другого тома":"Копировать с другого тома"):edit.op==STY_EX_PASTE?"Вставить в текущую папку":edit.op==STY_EX_DELETE_PERMANENT?"Удалить без возможности восстановления?":edit.revision?"Удалить файл?":"Удалить папку и всё содержимое?");
  uint32_t name_bg=edit.select_all&&edit.len?t->selection:t->body;
  rect(196,157,420,32,name_bg);
  struct sty_text_run *r=line(204,165,402,t->fg,name_bg);
  r->count=edit.len?clipped(r,0,edit.name,edit.len):literal(r,0,"Введите имя");
  if(conflict_choices())label(196,205,420,t->accent,t->panel,"Имя занято — выберите действие");
  else if(edit.notice&&edit.result==STY_F_DENIED)label(196,205,420,t->accent,t->panel,"Имя занято — другое имя / Esc");
  else if(edit.op==STY_EX_MOVE_UP){
   struct sty_text_run *dest=line(196,205,420,t->fg,t->panel);
   dest->count=literal(dest,0,"В: ");
   if(edit.ancestor&&v.graph)dest->count=literal(dest,dest->count,"родительская папка");
   else if(edit.ancestor){const struct path_entry *p=&v.path[edit.ancestor-1];dest->count=clipped(dest,dest->count,p->name,p->len);}
   else dest->count=literal(dest,dest->count,"корень доступного каталога");
  }else label(196,205,420,t->fg,t->panel,edit.replace?"Старые данные будут заменены":edit.op==STY_EX_DELETE_PERMANENT?"Отменить это удаление будет нельзя":edit.op==STY_EX_DELETE?"Удаление требует подтверждения":copy_transfer()?"Enter: начать / Ctrl+Enter: с паузой":"Enter: подтвердить / Esc: отменить");
  if(conflict_replace_available()){
   rect(196,250,144,32,t->selection);rect(348,250,132,32,t->body);rect(488,250,128,32,t->body);
   label(204,258,128,t->fg,t->selection,"Сохранить оба");
   label(356,258,116,t->fg,t->body,"Пропустить");
   label(496,258,112,t->fg,t->body,"Заменить");
   label(196,299,420,t->fg,t->panel,"Ctrl+R: заменить / Enter: оба / Esc: пропустить");
  }else{
   rect(196,250,176,32,t->selection);rect(380,250,176,32,t->body);
   label(204,258,160,t->fg,t->selection,conflict_choices()?"Сохранить оба":edit_is_removal(edit.op)?"Удалить":"Подтвердить");
   label(388,258,160,t->fg,t->body,conflict_choices()?"Пропустить":"Отмена");
   if(conflict_choices())label(196,299,420,t->fg,t->panel,"Enter: новое имя / Esc: пропустить");
   else if(edit.op==STY_EX_DELETE){
    rect(196,294,420,32,t->body);
    label(204,302,404,t->fg,t->body,"Удалить без возможности восстановления");
   }
  }
 }else if(v.properties&&v.status==STY_F_OK&&v.count&&v.selected<v.count){
  /* Keep the actual directory visible beside the selected object's details.
   * Compact names only in the left pane; the original row stays authoritative. */
  rect(184,110,184,28,t->bar);
  rect(184,144+v.selected*32,184,30,t->selection);
  rect(378,110,252,248,t->panel);
  label(188,114,176,t->fg,t->bar,"Имя");
  for(unsigned i=0;i<v.count;++i){
   const struct sty_explorer_row *row=&v.rows[i];
   struct sty_text_run *name=line(188,149+i*32,176,t->fg,i==v.selected?t->selection:t->body);
   name->count=clipped(name,0,row->name,row->name_bytes);
  }
  const struct sty_explorer_row *a=&v.rows[v.selected];
  label(386,116,232,t->fg,t->panel,"Свойства");
  struct sty_text_run *r=line(386,144,232,t->fg,t->panel);
  r->count=clipped(r,literal(r,0,"Имя: "),a->name,a->name_bytes);
  label(386,176,232,t->fg,t->panel,a->kind==2?"Тип: папка":"Тип: файл");
  r=line(386,208,232,t->fg,t->panel);
  r->count=literal(r,0,"Размер: ");
  if(a->kind==1){r->count=decimal(r,r->count,a->bytes);r->count=literal(r,r->count," Б");}
  else r->count=literal(r,r->count,"—");
  if(!sidebar){
   r=line(386,240,232,t->fg,t->panel);r->count=decimal(r,literal(r,0,"ID: "),a->id);
   r=line(386,272,232,t->fg,t->panel);
   r->count=a->kind==1?decimal(r,literal(r,0,"Ревизия: "),a->revision):literal(r,0,"Ревизия: —");
   label(386,304,232,t->accent,t->panel,"Даты: недоступны в SDK");
  }else label(386,272,232,t->accent,t->panel,"Даты пока не сохранены");
  struct folder_label folder=current_folder();
  r=line(386,332,232,t->fg,t->panel);
  r->count=location_label(r,literal(r,0,"Папка: "),v.active_volume,&folder);
 }else if(v.computer&&v.disk_count>1){
  for(unsigned i=0;i<v.disk_loaded;++i){
   unsigned slot=v.disk_first+i,y=112+i*62;uint32_t bg=slot==v.disk_cursor?t->selection:t->body;
   if(slot==v.disk_cursor)rect(184,y,446,60,bg);
   struct sty_text_run *r=line(188,y+5,434,t->fg,bg);
   r->count=decimal(r,literal(r,0,"Том "),(uint64_t)slot+1);
   if(v.disk_status[i]==STY_F_OK){
    r->count=bytes_value(r,literal(r,r->count,": "),v.disks[i].volume_bytes);
    if(!v.disks[i].writable)r->count=literal(r,r->count," / чтение");
    r=line(188,y+22,434,t->fg,bg);
    r->count=bytes_value(r,literal(r,0,"Свободно: "),v.disks[i].free_bytes);
    r=line(188,y+39,434,t->fg,bg);
    r->count=bytes_value(r,literal(r,0,"Занято: "),v.disks[i].volume_bytes-v.disks[i].free_bytes);
    rect(188,y+56,420,4,t->bar);
    unsigned used=transfer_fill(v.disks[i].volume_bytes-v.disks[i].free_bytes,v.disks[i].volume_bytes,420);
    if(used)rect(188,y+56,used,4,t->accent);
   }else label(188,y+31,434,t->accent,bg,v.disk_status[i]==STY_F_STALE?"Подключение недействительно":"Том недоступен");
  }
 }else if(v.computer&&v.status==STY_F_OK){
  struct sty_text_run *r=line(188,120,434,t->fg,t->body);
  r->count=bytes_value(r,literal(r,0,"Всего на томе: "),v.volume.volume_bytes);
  r=line(188,154,434,t->fg,t->body);
  r->count=bytes_value(r,literal(r,0,"Свободно: "),v.volume.free_bytes);
  r=line(188,188,434,t->fg,t->body);
  r->count=bytes_value(r,literal(r,0,"Занято: "),v.volume.volume_bytes-v.volume.free_bytes);
  label(188,222,434,t->accent,t->body,v.volume.writable?"Том допускает запись":"Том только для чтения");
  rect(188,256,420,8,t->panel);
  unsigned fill=transfer_fill(v.volume.volume_bytes-v.volume.free_bytes,v.volume.volume_bytes,420);
  if(fill)rect(188,256,fill,8,t->accent);
 }else if(!v.computer&&v.tiles){
  label(188,114,434,t->fg,t->body,"Плитки / Ctrl+L: список");
  if(v.status==STY_F_OK&&!v.count)label(188,150,434,t->fg,t->body,"Пустая папка");
  if(v.status==STY_F_OK)for(unsigned i=0;i<v.count;++i){
   const struct sty_explorer_row *a=&v.rows[i];
   unsigned x=184+(i%TILE_COLS)*TILE_W,y=144+(i/TILE_COLS)*TILE_H;
   uint32_t bg=i==v.selected?t->selection:t->panel;
   rect(x,y,140,96,bg);
   if(sidebar){
    struct sty_text_run *r=line(x+8,y+8,tile_images&&thumbnails[i].valid?96:124,t->fg,bg);
    r->count=clipped(r,0,a->name,a->name_bytes);
    r=line(x+8,y+64,124,t->accent,bg);r->count=search_kind_size(r,a);
   }else{
    struct sty_text_run *r=line(x+8,y+8,tile_images&&thumbnails[i].valid?96:124,t->accent,bg);r->count=tile_kind(r,a);
    r=line(x+8,y+36,124,t->fg,bg);r->count=clipped(r,0,a->name,a->name_bytes);
    r=line(x+8,y+64,124,t->fg,bg);r->count=size_label(r,a);
   }
  }
 }else if(!v.computer){
  rect(184,110,446,28,t->bar);
  label(188,114,234,t->fg,t->bar,"Имя");
  if(sidebar)label(426,114,202,t->fg,t->bar,"Тип / размер");
  else{label(426,114,72,t->fg,t->bar,"Тип");label(502,114,126,t->fg,t->bar,"Размер");}
  if(v.status==STY_F_OK&&!v.count)label(188,150,434,t->fg,t->body,"Пустая папка");
  if(v.status==STY_F_OK)for(unsigned i=0;i<v.count;++i){
   const struct sty_explorer_row *a=&v.rows[i];
   unsigned y=149+i*32;
   uint32_t bg=i==v.selected?t->selection:t->body;
   struct sty_text_run *r=line(188,y,234,t->fg,bg);
   r->count=clipped(r,0,a->name,a->name_bytes);
   if(sidebar){r=line(426,y,202,t->fg,bg);r->count=search_kind_size(r,a);}
   else{
    label(426,y,72,t->fg,bg,a->kind==2?"Папка":"Файл");
    r=line(502,y,126,t->fg,bg);r->count=size_label(r,a);
   }
  }
 }
 if(v.computer&&v.disk_count>DISK_ROWS){
  label(12,375,360,t->fg,t->bar,status());
  label(380,375,116,t->fg,t->bar,"< PgUp");label(510,375,116,t->fg,t->bar,"PgDn >");
 }else label(12,375,616,t->fg,t->bar,status());
 if(overflow||sty_window_frame(0,frame,nr)!=STY_OK)return false;
 struct sty_reply g=sty_window_generation(0);
 if(g.status!=STY_OK||!g.value||g.value>UINT32_MAX)return false;
 size_t n=sty_text_wire_size(nt);
 if(!sty_text_encode(text,n,(uint32_t)g.value,runs,nt))return false;
 struct sty_reply composed=sty_window_text(0,text,n);
 if(composed.status!=STY_OK)return false;
 if(preview.active&&preview.image){
  if(!composed.value||composed.value>UINT32_MAX||!bmp_publish((uint32_t)composed.value)){
   /* Full frame replacement clears any partial raster cells. */
   preview.image=false;preview.hex=true;preview.page=0;return render();
  }
 }
 if(tile_images){
  bool any=false;for(unsigned i=0;i<v.count;++i)if(thumbnails[i].valid)any=true;
  if(any&&(!composed.value||composed.value>UINT32_MAX||!thumbnails_publish((uint32_t)composed.value))){
   thumbnails_reset();thumbnails_dirty=false;return render();
  }
 }
 return true;
}
static bool key(uint32_t code, uint32_t modifiers)
{
    if(drop_busy())return !modifiers&&code==0x01&&drop_cancel_active();
    if(drop_pending)return !modifiers&&(code==0x1c||code==0x01)&&drop_decide(code==0x1c);
    if(preview.active)return !modifiers&&preview_key(code);
    if(transfer_id)return (code==0x01&&!modifiers)?transfer_cancel():code==0x19&&modifiers==STY_MOD_CTRL&&transfer_pause();
    if(context_menu){
        if(!modifiers&&code==0x01){context_menu=false;return true;}
        return false;
    }
    if(actions){
        if(!modifiers&&code==0x01){actions=false;return true;}
        if(!modifiers&&code>=0x02&&code<=0x0a)return action(code-0x02);
        return false;
    }
    if(code==0x32&&modifiers==STY_MOD_CTRL)return actions_open();
    if(search.active){
        if(code==0x1c&&modifiers==STY_MOD_CTRL){
            if(search.running||(!search.complete&&!search.more)||search.selected>=search.count)return false;
            if(!search_locate(search.selected))return false;
            /* A locate failure must never open the old selected object. */
            if(!v.computer&&!v.scope_uncertain&&v.status==STY_F_OK&&v.selected<v.count)(void)open_selected();
            return true;
        }
        return search_key(code,modifiers);
    }
    if(quick){
        if(!modifiers&&code==0x01){quick=quick_known=quick_recent=false;return true;}
        if(code==0x23&&modifiers==STY_MOD_CTRL){quick_recent=!quick_recent;quick_known=false;return true;}
        if(code==0x24&&modifiers==STY_MOD_CTRL){if(quick_known){quick_known=false;return true;}return known_show();}
        if(!modifiers&&code>=0x02){
            unsigned i=code-0x02;
            if(quick_recent)return recent_open(i);
            if(quick_known)return i<KNOWN_COUNT&&known_open(i);
            return i<PIN_MAX&&pin_open(i);
        }
        return false;
    }
    if(!edit.op&&code==0x23&&modifiers==STY_MOD_CTRL){quick=quick_recent=true;quick_known=false;return true;}
    if(!edit.op&&code==0x24&&modifiers==STY_MOD_CTRL)return known_show();
    if(!edit.op&&code==0x20&&modifiers==STY_MOD_CTRL)return pin_toggle();
    if(!edit.op&&code==0x10&&modifiers==STY_MOD_CTRL){quick=true;quick_known=quick_recent=false;return true;}
    if(!edit.op&&modifiers==STY_MOD_ALT&&code>=0x02&&code<0x02+PIN_MAX)return pin_open(code-0x02);
    if(code==0x1f&&modifiers==(STY_MOD_CTRL|STY_MOD_SHIFT))return sort_open();
    if(code==0x21&&modifiers==STY_MOD_CTRL)return search_open();
    if(edit.op){
        if(code==0x153&&modifiers==STY_MOD_SHIFT&&edit.op==STY_EX_DELETE){
            edit.op=STY_EX_DELETE_PERMANENT;return true;
        }
        if(code==0x1e&&modifiers==STY_MOD_CTRL&&!edit_is_removal(edit.op)&&edit.op!=STY_EX_MOVE_UP){
            edit.select_all=true;return true;
        }
        if(code==0x13&&modifiers==STY_MOD_CTRL&&conflict_replace_available())return conflict_replace();
        if(conflict_choices()&&!modifiers){
            if(code==0x1c)return conflict_keep_both();
            if(code==0x01)return conflict_skip();
        }
        if(code==0x1c&&modifiers==STY_MOD_CTRL)return edit_confirm_mode(true);
        if(modifiers)return false;
        if(code==0x01){edit_cancel();return true;}
        if(code==0x1c)return edit_confirm();
        if(code==0x0e)return edit_backspace();
        return false;
    }
    if(code==0x1f&&modifiers==STY_MOD_CTRL)return state_store();
    if(code==0x26&&modifiers==STY_MOD_CTRL)return toggle_view();
    if(code==0x2e&&modifiers==STY_MOD_CTRL)return mark_file(false);
    if(code==0x2d&&modifiers==STY_MOD_CTRL)return mark_file(true);
    if(code==0x2f&&modifiers==STY_MOD_CTRL)return begin_paste();
    if(code==0x2e&&modifiers==(STY_MOD_CTRL|STY_MOD_SHIFT))return begin_edit(STY_EX_COPY_FILE);
    if(code==0x2d&&modifiers==(STY_MOD_CTRL|STY_MOD_SHIFT))return begin_move(false);
    if(code==0x31&&(modifiers==STY_MOD_CTRL||modifiers==(STY_MOD_CTRL|STY_MOD_SHIFT)))
        return begin_edit(modifiers==STY_MOD_CTRL?STY_EX_NEW_FILE:STY_EX_NEW_DIR);
    if(code==0x153&&modifiers==STY_MOD_SHIFT)return begin_edit(STY_EX_DELETE_PERMANENT);
    if(!modifiers&&(code==0x3c||code==0x153))
        return begin_edit(code==0x3c?STY_EX_RENAME:STY_EX_DELETE);
    edit.notice=false;
    if (modifiers == STY_MOD_ALT) {
        if (code == 0x1c && !v.computer && v.count && v.status == STY_F_OK) {
            properties();
            return true;
        }
        if (code == 0x14d && !v.computer && !v.properties && v.depth < v.trail) {
            forward();
            return true;
        }
        if (code != 0x14b && code != 0x148) return false;
        code = 0x0e;
    } else if (modifiers) {
        return false;
    }

    if (code == 0x3f) {
        refresh();
        return true;
    }
    if (code == 0x0f) {
        if (v.computer) { if(v.scope_uncertain)return false;v.computer = false; load(); }
        else computer();
        return true;
    }
    if(v.computer){
        if(code==0x1c)return open_volume(v.disk_cursor);
        if(code==0x150||code==0x50){if(!v.disk_count||v.disk_cursor>=v.disk_count-1)return false;unsigned next=v.disk_cursor+1;if(!disk_cached(next))disk_page(next);else v.disk_cursor=next;return true;}
        if(code==0x148||code==0x48){if(!v.disk_cursor)return false;unsigned next=v.disk_cursor-1;if(!disk_cached(next))disk_page(next);else v.disk_cursor=next;return true;}
        if(code==0x149||code==0x151){
         if(code==0x149){if(!v.disk_first)return false;disk_page(v.disk_first-DISK_ROWS);}
         else{if(v.disk_count-v.disk_first<=DISK_ROWS)return false;disk_page(v.disk_first+DISK_ROWS);}
         return true;
        }
        return false;
    }
    if (v.properties || v.status != STY_F_OK) return false;
    /* Page navigation keeps broker ordinals and selection in sync.
     * Same semantics in list and tile view; no sorting of just one page. */
    if(code==0x149||code==0x151){
        if(!v.count)return false;
        unsigned selected=v.selected;
        if(code==0x149){
            if(!v.first)return false;
            v.first=v.first>=ROWS?v.first-ROWS:0;
        }else{
            if(!v.more||v.first>UINT64_MAX-v.count)return false;
            v.first+=v.count;
        }
        load();
        if(v.count)v.selected=selected<v.count?selected:v.count-1;
        return true;
    }
    if(code==0x147){
        if(!v.first&&!v.selected)return false;
        if(v.first){v.first=0;load();}
        v.selected=0;return true;
    }
    if(v.tiles&&(code==0x150||code==0x50||code==0x148||code==0x48)){
        if(!v.count)return false;
        unsigned col=v.selected%TILE_COLS;
        if(code==0x150||code==0x50){
            if(v.selected+TILE_COLS<v.count)v.selected+=TILE_COLS;
            else if(v.more&&v.first<=UINT64_MAX-v.count){
                v.first+=v.count;load();
                if(v.count)v.selected=col<v.count?col:v.count-1;
            }else return false;
        }else{
            if(v.selected>=TILE_COLS)v.selected-=TILE_COLS;
            else if(v.first){
                v.first=v.first>=ROWS?v.first-ROWS:0;load();
                if(v.count)v.selected=TILE_COLS+col<v.count?TILE_COLS+col:v.count-1;
            }else return false;
        }
        return true;
    }
    if(v.tiles&&(code==0x14d||code==0x4d))code=0x150;
    if(v.tiles&&(code==0x14b||code==0x4b))code=0x148;
    switch (code) {
    case 0x1c:
        return open_selected();
    case 0x0e:
        if (!v.depth) return false;
        change_directory(true);
        return true;
    case 0x150: case 0x50:
        if (v.selected + 1 < v.count) ++v.selected;
        else if (v.more && v.first <= UINT64_MAX - v.count) { v.first += v.count; load(); }
        else return false;
        return true;
    case 0x148: case 0x48:
        if (v.selected) --v.selected;
        else if (v.first) {
            v.first = v.first >= ROWS ? v.first - ROWS : 0;
            load();
            if (v.count) v.selected = v.count - 1;
        } else return false;
        return true;
    default:
        return false;
    }
}
/* Layout-aware keyboard events carry both text and the physical key.
 * In an actual text field insert once; elsewhere interpret the key as
 * a command (sort/menu digits) without accidentally inserting it. */
static bool text_event(const struct sty_event *ev){
 if(drop_pending||drop_busy()||transfer_id||preview.active||ev->modifiers&(STY_MOD_CTRL|STY_MOD_ALT))return false;
 if(search.active&&!search.sort)return search_text(ev->bytes,ev->size);
 if(edit.op)return edit_text(ev->bytes,ev->size);
 return ev->code&&key(ev->code,ev->modifiers);
}
static bool pointer(int32_t x,int32_t y){
 if(x<0||y<0||x>=WIDTH||y>=HEIGHT||drop_pending||drop_busy())return false;
 if(preview.active){
  if(y>=326&&y<358&&x>=184&&x<630){
   if(preview.confirm)return preview_key(x<515?0x1c:0x01);
   if(preview.id)return preview_key(0x01);
   return preview_key(x<300?0x149:x<410?0x151:x<515?0x23:0x01);
  }
  return false;
 }
 if(transfer_id)return y>=294&&y<326&&(x>=196&&x<372?transfer_cancel():x>=380&&x<616&&transfer_pause());
 if(context_menu){
  if(x>=(int32_t)context_x&&x<(int32_t)(context_x+232)&&y>=(int32_t)(context_y+24)&&y<(int32_t)(context_y+216))return context_action((unsigned)(y-context_y-24)/24);
  context_menu=false;return true;
 }
 if(actions){
  if(x>=184&&x<630&&y>=140&&y<356)return action((unsigned)(y-140)/24);
  actions=false;return true;
 }
 if(quick){
  if(x<174&&y>=112&&y<176){quick=quick_known=quick_recent=false;if(y<144)root();else computer();return true;}
  if(x>=188&&x<630&&y>=350&&y<370){if(quick_known||quick_recent){quick_known=quick_recent=false;return true;}return known_show();}
  if(quick_recent){
   if(x>=188&&x<630&&y>=144&&(unsigned)y<144+recent_count*34){
    unsigned i=(unsigned)(y-144)/34;return x>=526?recent_remove(i):recent_open(i);
   }
   return false;
  }
  if(!quick_known&&x>=188&&x<630&&y>=330&&y<350){quick_recent=true;return true;}
  if(quick_known)return x>=188&&x<630&&y>=144&&y<144+KNOWN_COUNT*26&&known_open((unsigned)(y-144)/26);
  if(x>=188&&x<630&&y>=144&&y<144+PIN_MAX*48){unsigned i=(unsigned)(y-144)/48;return x>=526?pin_remove(i):pin_open(i);}
  return false;
 }
 if(search.active){
  if(x>=196&&x<616&&y>=178&&y<178+SEARCH_ROWS*24)return search_locate((unsigned)(y-178)/24);
  if(x>=196&&x<616&&y>=300&&y<326)return search_start(search.more);
  return false;
 }
 if(edit.op){
  if(edit.op==STY_EX_DELETE&&x>=196&&x<616&&y>=294&&y<326){
   /* Selecting permanent deletion changes intent only; the existing
    * confirmation must still be accepted before a request is submitted. */
   edit.op=STY_EX_DELETE_PERMANENT;
   return true;
  }
  if(y>=250&&y<282){
   if(conflict_replace_available()){
    if(x>=196&&x<340)return conflict_keep_both();
    if(x>=348&&x<480)return conflict_skip();
    if(x>=488&&x<616)return conflict_replace();
    return false;
   }
   if(x>=196&&x<372)return conflict_choices()?conflict_keep_both():edit_confirm();
   if(x>=380&&x<556){if(conflict_choices())return conflict_skip();edit_cancel();return true;}
  }
  return false;
 }
 edit.notice=false;
 if(y>=32&&y<68&&x<144){
  if(x<96){if(x<52)change_directory(true);else forward();}
  else change_directory(true);
  return true;
 }
 if(y>=68&&y<104){
  if(x<154)refresh();else if(x<308)properties();else if(x<400){v.warm=!v.warm;state_dirty=true;}else if(x<462)return search_open();else if(x<560)return sort_open();else return toggle_view();
  return true;
 }
 if(y<32&&x>=340)return actions_open();
 if(y<32&&x>=120){quick=true;quick_known=quick_recent=false;return true;}
 if(x<174&&y>=112&&y<176){if(y<144)root();else computer();return true;}
 if(x<174&&y>=SIDEBAR_TOP&&y<SIDEBAR_TOP+KNOWN_COUNT*SIDEBAR_STEP&&profile_sidebar())return sidebar_open((unsigned)(y-SIDEBAR_TOP)/SIDEBAR_STEP);
 if(v.computer&&v.disk_count>DISK_ROWS&&y>=375&&x>=380){
  return key(x<500?0x149:0x151,0);
 }
 if(v.computer&&x>=184&&x<630&&y>=112&&y<360){
  unsigned i=v.disk_count==1?0:(unsigned)(y-112)/62;
  if(i>=v.disk_loaded)return false;
  v.disk_cursor=v.disk_first+i;
  if(v.disk_status[i]==STY_F_OK)return open_volume(v.disk_cursor);
  return true;
 }
 if(!v.computer&&v.properties&&v.status==STY_F_OK&&x>=184&&x<368&&y>=144){
  unsigned i=(unsigned)(y-144)/32;
  if(i<v.count&&v.selected!=i){v.selected=i;return true;}
  return false;
 }
 if(!v.computer&&!v.properties&&v.status==STY_F_OK){
  unsigned i=row_at(x,y);
  if(i<v.count&&v.selected!=i){v.selected=i;return true;}
 }
 return false;
}
/* Handle primary press once; motion must not select a different row or
 * trigger buttons. Release is needed even outside the client rectangle. */
static bool pointer_event(const struct sty_event *ev){
 int32_t x=(int32_t)sty_le32(ev->bytes),y=(int32_t)sty_le32(ev->bytes+4);
 if(ev->down){
  if(!(ev->code&STY_POINTER_PRESS))return false;
  drag_clear();drag_pick.held=true;drag_pick.x=x;drag_pick.y=y;
  if(drop_busy()||drop_pending)return false;
  unsigned row=row_at(x,y);
  bool in_file=drag_row_ready()&&y<370&&row<v.count&&v.rows[row].kind==1;
  bool in_preview=preview.active&&!preview.id&&!preview.confirm&&preview.status==STY_F_OK&&x>=196&&x<616&&y>=168&&y<330;
  bool changed=pointer(x,y);
  if((in_file&&v.selected==row&&drag_row_ready())||(in_preview&&preview.active&&v.selected<v.count)){
   if(v.first<=UINT64_MAX-v.selected){
    const struct sty_explorer_row *r=&v.rows[v.selected];
    drag_pick.at=v.location;drag_pick.ordinal=v.first+v.selected;drag_pick.id=r->id;drag_pick.revision=r->revision;drag_pick.bytes=r->bytes;
    drag_pick.preview=in_preview;drag_pick.eligible=true;
   }
  }
  return changed;
 }
 if(ev->code==2u){drag_clear();drag_pick.held=false;return !drop_busy()&&secondary_pointer(x,y);}
 if(drag_pick.held&&(ev->code&STY_POINTER_RELEASE)){
  drag_pick.held=false;
  int64_t dx=(int64_t)x-drag_pick.x,dy=(int64_t)y-drag_pick.y;
  if(drag_pick.eligible&&(dx>5||dx< -5||dy>5||dy< -5))drag_pick.release_sequence=ev->sequence;
  else drag_clear();
 }else{drag_pick.held=false;drag_clear();}
 return false;
}
void explorer_main(void){
 initial_load();state_restore();
 for(;;){
  /* Input may park the process instead of returning EMPTY. Save before
   * entering that trap, not only after a hypothetical empty poll. */
  if(!preview.active&&!quick&&!actions&&!context_menu&&!drop_pending&&!drop_busy())(void)state_store();
  if(!render())return;
  for(;;){
   if(drop_file_step()||drop_send_step()||drop_receive_step()||drop_save_step())break;
   uint64_t s=(drop_busy())?sty_window_poll(0,input,sizeof input):sty_window_input(0,input,sizeof input);
   if(s==STY_EMPTY){if(preview_step()||transfer_step()||search_step())break;
    if(!preview.active&&!quick&&!actions&&!context_menu&&!drop_pending&&!drop_busy()&&state_store())break;
    (void)sty_yield();continue;}
   if(s!=STY_OK)return;
   struct sty_event ev;
   if(!sty_decode_event(input,sizeof input,&ev))continue;
   if(ev.kind==STY_DROP){if(drop_event(&ev))break;drag_clear();continue;}
   if(ev.kind!=STY_POINTER)drag_clear();
   if(ev.kind==STY_KEY&&ev.down){
    if((drop_busy())&&ev.code==0x01&&!ev.modifiers){(void)drop_cancel_active();break;}
    if(!drop_busy())drop_notice=0;
    if((ev.code==0x01&&!ev.modifiers&&!edit.op&&!search.active&&!quick&&!actions&&!context_menu&&!preview.active&&!drop_pending)||(ev.code==0x3e&&ev.modifiers==STY_MOD_ALT)){if(drop_pending)(void)drop_decide(false);if(drop_busy())(void)drop_cancel_active();if(!preview.id)(void)state_store();return;}
    if(key(ev.code,ev.modifiers))break;
   }
   if(ev.kind==STY_TEXT&&!drop_busy()){drop_notice=0;if(text_event(&ev))break;}
   if(ev.kind==STY_POINTER){
    if(ev.code&STY_POINTER_PRESS&&!drop_busy())drop_notice=0;
    if(pointer_event(&ev))break;
   }
  }
 }
}
