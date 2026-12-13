#include <styleos/profile_session_132.h>
#include <styleos/system_preferences_132.h>
#include <styleos/explorer_scope_111.h>
#include <styleos/explorer_volume_115.h>
#include <styleos/explorer_contexts_133.h>
#include <styleos/style_space_explorer_133.h>
#include <styleos/style_space_catalog_133.h>
#include <styleos/style_space_create_133.h>
#include <styleos/style_space_restore_133.h>
#include <styleos/native_file_85.h>
#include <styleos/explorer_v1.h>
#include <sys/random.h>
#include <stdlib.h>
#include <styleos/stylefs_paged_volume64.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=130,I=130,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512];
static struct bs_service block;
static struct pv64_volume volume;
static struct pp64_stream_workspace work;
static struct dc64_node nodes[256];
static struct sfs64_run runs[256],previous[256];
static uint64_t gen;
static unsigned writes,fail;
static bool rd(void *ctx,uint64_t n,uint8_t *p){(void)ctx;if(n>=N)return false;memcpy(p,disk[n],512);return true;}
static bool wr(void *ctx,uint64_t n,const uint8_t *p){(void)ctx;if(n>=N||++writes==fail)return false;memcpy(disk[n],p,512);return true;}
static bool fl(void *ctx){(void)ctx;memcpy(durable,disk,sizeof disk);return true;}
static void attach(void){
 struct bs_backend backend={0,1,N,true,false,rd,wr,fl};
 assert(bs_attach(&block,&backend,&gen)==BS_OK);
}
static void open_volume(bool writable){
 struct pv64_geometry g={0,N,D,I,1};
 assert(pv64_mount(&volume,&block,gen,8,&g,writable,&work,nodes,256,runs,writable?previous:0,256)==PO64_OK);
}
static void close_volume(void){assert(pv64_close(&volume)==PO64_OK);assert(bs_detach(&block,gen)==BS_OK);}
static void cold(bool writable){memcpy(disk,durable,sizeof disk);fail=writes=0;attach();open_volume(writable);}
static void format(void){
 attach();struct pp64_layout l={.owner=7,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&block,gen,7,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&block,gen,7,2,D,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&block,gen,7,2+D,I,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&block,gen,7,2+D+I,F,3,&l.data)==BS_OK);
 assert(dc64_provision(&block,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&block,7,l.inode,I,F,1)==IP64_OK);
 struct pp64_pair result;
 assert(pp64_provision_ids(&block,&l,&work.pair,nodes,256,runs,256,&result)==PP64_OK);
 assert(bs_revoke_owner(&block,7)==BS_OK);open_volume(true);
 struct po64_snapshot snap;struct sd64_key key={.parent=1,.length=6,.name="System"};
 assert(po64_snapshot(&volume.objects,&snap)==PO64_OK);
 assert(po64_mkdir(&volume.objects,snap,&key,0)==PO64_OK);
 key=(struct sd64_key){.parent=1,.length=4,.name="Data"};
 assert(po64_snapshot(&volume.objects,&snap)==PO64_OK);
 assert(po64_mkdir(&volume.objects,snap,&key,0)==PO64_OK);
 struct po64_row data;assert(po64_snapshot(&volume.objects,&snap)==PO64_OK);
 assert(po159_lookup(&volume.objects,snap,&key,&data)==PO64_OK);
 key=(struct sd64_key){.parent=data.entry.target,.length=5,.name="Users"};
 assert(po64_mkdir(&volume.objects,snap,&key,0)==PO64_OK);
}

static struct usr_runtime u;
static struct pr_table processes;
static struct ws_service windows;
static struct nwc_service space_ipc;
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent};k.length=strlen(name);memcpy(k.name,name,k.length);return k;}
static struct po64_row find(struct po64_service *fs,uint64_t parent,const char *name){struct po64_snapshot s;struct po64_row r;struct sd64_key k=key(parent,name);assert(po64_snapshot(fs,&s)==PO64_OK);assert(po159_lookup(fs,s,&k,&r)==PO64_OK);return r;}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){memcpy(p,(const char*)ctx+at,n);return true;}
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){memcpy((char*)ctx+at,p,n);return true;}
/* Capacity describes the whole admitted volume, never a private profile. */
static uint64_t le64(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<8;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
static uint64_t pool_free(void){
 struct po64_snapshot s;uint8_t wire[EX117_VOLUME_BYTES]={0};
 unsigned before=writes;
 assert(po64_snapshot(&volume.objects,&s)==PO64_OK);
 assert(ex117_volume_wire(&volume,s,0,wire,sizeof wire)==PO64_OK);
 assert(le64(wire+24)==(uint64_t)N*512&&le64(wire+32)==(uint64_t)N*512);
 assert(le64(wire+40)<=F*512u&&le64(wire+48)<=le64(wire+40)&&writes==before);
 return le64(wire+40);
}
static uint32_t app(uint32_t sid,uint64_t handle){struct pr_admission a={PR_NATIVE_USER,0,handle,handle*4096,0,"Explorer"};uint32_t pid=0;assert(pr_admit(&processes,&a,&pid)==PR_OK);assert(usr_bind(&u,sid,pid,handle)==USR_OK);return pid;}
static struct ex112_queue profile_queue;
static struct nf85_service native_files;
static uint8_t packet[EX153_STATE_BYTES],readback[EX153_STATE_BYTES];
static void profile_ui(uint32_t pid,uint64_t handle,uint64_t root,uint64_t profile,uint64_t foreign,uint64_t doc,unsigned theme,bool fresh){
 struct po64_service *fs=&volume.objects;struct ex112_queue *q=&profile_queue;
 assert(ex111_open(&q->scope,fs,&u,pid,handle,root,profile)==PO64_OK);
 assert(ex117_bind_volume(q,&volume,0)==PO64_OK);
 assert(ex153_bind_state(q,foreign)==PO64_DENIED);
 assert(ex153_bind_state(q,doc)==PO64_DENIED);
 assert(ex153_bind_state(q,profile)==PO64_OK);
 assert(ex154_bind_places(q,foreign)==PO64_DENIED&&ex154_bind_places(q,profile)==PO64_OK);
 uint64_t id=0;uint8_t wire[EX112_WIRE_BYTES];struct sty_ex_places places;
 assert(ex154_submit_places(q,pid,handle,root,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire)==PO64_OK);
 assert(sty_le32(wire)==2&&sty_ex_places_decode(wire,sizeof wire,&places));
 assert(places.root==profile&&places.profile==profile&&!places.container&&places.ids[0]==doc&&!places.ids[6]);
 for(unsigned i=0;i<6;i++)assert(places.ids[i]&&places.ids[i]!=foreign);
 assert(ex153_submit_state(q,pid,handle,root,false,0,0,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,readback,sizeof readback)==(fresh?PO64_END:PO64_OK));
 if(fresh){
  memset(packet,0,sizeof packet);sty_put32(packet,UINT32_C(0x31535845));sty_put32(packet+4,2);sty_ex_put64(packet+8,profile);sty_put32(packet+16,theme);
  sty_ex_put64(packet+8,foreign);assert(ex153_submit_state(q,pid,handle,root,true,packet,sizeof packet,&id)==PO64_INVALID);sty_ex_put64(packet+8,profile);
  assert(ex153_submit_state(q,pid,handle,root,true,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(q));
  uint8_t receipt[EX120_RECEIPT_BYTES];assert(ex112_take(q,pid,handle,root,id,receipt,sizeof receipt)==PO64_OK);
 }else assert(sty_ex_le64(readback+8)==profile&&sty_le32(readback+16)==theme);
 ex112_discard(q);assert(!q->scope.active&&!q->state_fs);
}
/* Exercise ordinary Explorer operations through the same authenticated scope
 * used by the desktop broker, not an unrestricted filesystem fixture. */
static uint64_t visible_row(struct ex111_scope *scope,const char *name,struct po64_row *row){
 size_t len=strlen(name);
 for(uint64_t i=0;;i++){
  assert(ex111_row(scope,scope->owner.pid,scope->owner.handle,scope->owner.root,i,row)==PO64_OK);
  if(row->entry.key.length==len&&!memcmp(row->entry.key.name,name,len))return i;
 }
}
static void open_park_queue(uint32_t pid,uint64_t handle,uint64_t root,uint64_t profile){
 struct ex112_queue *q=&profile_queue;
 assert(ex111_open(&q->scope,&volume.objects,&u,pid,handle,root,profile)==PO64_OK);
 assert(ex117_bind_volume(q,&volume,0)==PO64_OK&&ex153_bind_state(q,profile)==PO64_OK);
 assert(ex154_bind_places(q,profile)==PO64_OK&&ex119_allow_edit(&q->scope,pid,handle,root)==PO64_OK);
}
static void save_park_queue(uint32_t pid,uint64_t handle,uint64_t root,uint64_t profile,uint64_t doc,struct ex132_park *park){
 struct ex112_queue *q=&profile_queue;open_park_queue(pid,handle,root,profile);
 uint64_t id=0;assert(ex153_submit_state(q,pid,handle,root,false,0,0,&id)==PO64_OK);
 assert(ex132_capture(q,park)==PO64_BUSY&&park->owner.pid==0);
 assert(ex112_pump(q)&&ex112_take(q,pid,handle,root,id,readback,sizeof readback)==PO64_OK);
 struct po64_row row;uint64_t at=visible_row(&q->scope,"Документы",&row);assert(row.entry.target==doc);
 assert(ex111_enter(&q->scope,pid,handle,root,at)==PO64_OK);
 q->search_poll=true;assert(ex132_capture(q,park)==PO64_BUSY&&!park->owner.pid);q->search_poll=false;
 unsigned before=writes;assert(ex132_capture(q,park)==PO64_OK&&writes==before);
 assert(park->owner.pid==pid&&park->profile==profile&&park->path.depth==2&&park->path.current==doc&&park->state_loaded&&park->state_id);
 ex112_discard(q);
}
/* Separate media, exact identity and path, new generation after retirement.
 * No old mount, grant, or shared clipboard is restored. */
static uint8_t shared_disk[N][512];
static struct pv64_volume shared_volume;
static struct pp64_stream_workspace shared_work;
static struct dc64_node shared_nodes[256];
static struct sfs64_run shared_runs[256],shared_previous[256];
static bool shared_rd(void *ctx,uint64_t n,uint8_t *p){(void)ctx;if(n>=N)return false;memcpy(p,shared_disk[n],512);return true;}
static bool shared_wr(void *ctx,uint64_t n,const uint8_t *p){(void)ctx;if(n>=N)return false;memcpy(shared_disk[n],p,512);return true;}
static bool shared_fl(void *ctx){(void)ctx;return true;}
static uint64_t shared_attach(uint64_t identity,bool format){
 struct bs_backend backend={0,identity,N,true,false,shared_rd,shared_wr,shared_fl};uint64_t g=0;
 assert(bs_attach(&block,&backend,&g)==BS_OK);
 if(format){
  struct pp64_layout l={.owner=7,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
  assert(bs_grant_range(&block,g,7,0,2,3,&l.receipt)==BS_OK);
  assert(bs_grant_range(&block,g,7,2,D,3,&l.dir)==BS_OK);
  assert(bs_grant_range(&block,g,7,2+D,I,3,&l.inode)==BS_OK);
  assert(bs_grant_range(&block,g,7,2+D+I,F,3,&l.data)==BS_OK);
  assert(dc64_provision(&block,7,l.dir,D)==DC64_OK);
  assert(ir64_provision(&block,7,l.inode,I,F,1)==IP64_OK);
  struct pp64_pair result;
  assert(pp64_provision_ids(&block,&l,&shared_work.pair,shared_nodes,256,shared_runs,256,&result)==PP64_OK);
  assert(bs_revoke_owner(&block,7)==BS_OK);
 }
 struct pv64_geometry geo={0,N,D,I,1};
 assert(pv64_mount(&shared_volume,&block,g,8,&geo,true,&shared_work,shared_nodes,256,shared_runs,shared_previous,256)==PO64_OK);
 return g;
}
static void shared_close(uint64_t g){assert(pv64_close(&shared_volume)==PO64_OK&&bs_detach(&block,g)==BS_OK);}
static void shared_park_test(uint32_t pid,uint64_t handle,uint64_t root,uint64_t profile){
 struct ex112_queue *q=&profile_queue;uint64_t g=shared_attach(2,true),id=0;
 struct po64_snapshot snap;struct po64_service *fs=&shared_volume.objects;
 struct sd64_key dir=key(1,"Shared");struct po64_row row;
 assert(po64_snapshot(fs,&snap)==PO64_OK&&po64_mkdir(fs,snap,&dir,0)==PO64_OK);
 assert(po64_snapshot(fs,&snap)==PO64_OK&&po159_lookup(fs,snap,&dir,&row)==PO64_OK);
 uint64_t parent=row.entry.target;
 for(unsigned i=1;i<70;i++){
  struct sd64_key child=key(parent,"n");
  assert(po64_snapshot(fs,&snap)==PO64_OK&&po64_mkdir(fs,snap,&child,0)==PO64_OK);
  assert(po64_snapshot(fs,&snap)==PO64_OK&&po159_lookup(fs,snap,&child,&row)==PO64_OK);
  parent=row.entry.target;
 }
 open_park_queue(pid,handle,root,profile);
 assert(ex153_submit_state(q,pid,handle,root,false,0,0,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,readback,sizeof readback)==PO64_OK);
 assert(ex131_admit_volume(q,&shared_volume,0,1,true)==PO64_OK);
 assert(ex112_submit(q,pid,handle,root,EX131_VOLUME_SELECT_OP,1,&id)==PO64_OK&&ex112_pump(q));
 uint8_t receipt[EX120_RECEIPT_BYTES];
 assert(ex112_take(q,pid,handle,root,id,receipt,sizeof receipt)==PO64_OK);
 assert(q->scope.fs==fs&&q->volume_selected==1);
 uint64_t ordinal=visible_row(&q->scope,"Shared",&row),directory=row.entry.target;
 assert(ex111_enter(&q->scope,pid,handle,root,ordinal)==PO64_OK);
 for(unsigned i=1;i<70;i++)assert(ex111_enter(&q->scope,pid,handle,root,0)==PO64_OK);
 directory=q->scope.current;assert(directory==parent&&q->scope.depth==71);
 /* Exercise the actual broker wire, not only direct supervisor calls. */
 uint8_t wire[EX161_PATH_BYTES],packet[EX161_PATH_BYTES];struct sty_ex_path path;
 assert(ex161_submit_path(q,pid,handle+1,root,4,0,0,&id)==PO64_DENIED);
 assert(ex161_submit_path(q,pid,handle,root,4,0,0,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire-1)==PO64_INVALID);
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire)==PO64_OK&&sty_ex_path_decode(wire,sizeof wire,&path));
 assert(path.root==1&&path.current==directory&&path.depth==71&&path.len==1&&path.name[0]=='n'&&path.ordinal==0);
 for(unsigned i=0;i<70;i++)assert(ex111_up(&q->scope,pid,handle,root)==PO64_OK);
 assert(sty_ex_path_encode(packet,sizeof packet,&path,q->scope.snapshot.mount,q->scope.snapshot.sequence));
 packet[80]=1;assert(ex161_submit_path(q,pid,handle,root,5,packet,sizeof packet,&id)==PO64_INVALID);packet[80]=0;
 packet[32]^=1;
 assert(ex161_submit_path(q,pid,handle,root,5,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire)==PO64_STALE&&q->scope.current==1);packet[32]^=1;
 assert(ex135_search_poll(q,pid,handle,root,true)==PO64_OK);
 assert(ex161_submit_path(q,pid,handle,root,5,packet,sizeof packet,&id)==PO64_DENIED);
 assert(ex135_search_poll(q,pid,handle,root,false)==PO64_OK);
 assert(ex161_submit_path(q,pid,handle,root,6,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire)==PO64_OK&&sty_ex_path_decode(wire,sizeof wire,&path)&&path.depth==2&&path.len==6&&!memcmp(path.name,"Shared",6));
 assert(ex111_up(&q->scope,pid,handle,root)==PO64_OK);
 assert(ex161_submit_path(q,pid,handle,root,5,packet,sizeof packet,&id)==PO64_OK&&ex112_pump(q));
 assert(ex112_take(q,pid,handle,root,id,wire,sizeof wire)==PO64_OK&&sty_ex_path_decode(wire,sizeof wire,&path)&&path.depth==71&&path.current==directory);
 puts("EX161 actual broker: depth 71 read/follow/restore, forged proof and owner refusal PASS");
 struct ex132_park park={0};
 q->cross_clip.active=true;assert(ex132_capture(q,&park)==PO64_BUSY);q->cross_clip.active=false;
 unsigned before=writes;assert(ex132_capture(q,&park)==PO64_OK&&writes==before);
 assert(park.profile==profile&&park.volume_slot==1&&park.volume_identity==2&&park.path.root==1&&park.path.current==directory&&park.path.depth==71&&park.state_loaded);
 struct sp133_explorer_state refused={0};struct sp133_live_state refused_state={0};
 struct nwc_task shared_task={.pid=pid,.session_id=q->scope.owner.session,.generation=handle,.root=root};
 assert(sp133_explorer_capture(q,&shared_task,&refused,&refused_state)==PO64_DENIED&&!refused_state.state);
 uint64_t old_mount=q->scope.snapshot.mount;
 ex112_discard(q);shared_close(g);
 open_park_queue(pid,handle,root,profile);
 assert(ex132_restore(q,&park)==PO64_STALE&&q->volume_selected==0&&!q->state_loaded);
 g=shared_attach(3,false);assert(ex131_admit_volume(q,&shared_volume,0,1,true)==PO64_OK);
 assert(ex132_restore(q,&park)==PO64_STALE&&q->volume_selected==0&&!q->state_loaded);
 ex112_discard(q);shared_close(g);
 g=shared_attach(2,false);open_park_queue(pid,handle,root,profile);
 assert(ex131_admit_volume(q,&shared_volume,0,1,true)==PO64_OK);
 struct ex132_park wrong=park;wrong.account++;
 assert(ex132_restore(q,&wrong)==PO64_DENIED&&q->volume_selected==0);
 wrong=park;wrong.path.current=UINT64_MAX;
 assert(ex132_restore(q,&wrong)==PO64_STALE&&q->volume_selected==0);
 wrong=park;wrong.path.proof[0]^=1;
 assert(ex132_restore(q,&wrong)==PO64_STALE&&q->volume_selected==0);
 wrong=park;wrong.path.depth--;
 assert(ex132_restore(q,&wrong)==PO64_STALE&&q->volume_selected==0);
 assert(ex132_restore(q,&park)==PO64_OK&&q->volume_selected==1&&q->scope.snapshot.mount!=old_mount&&q->scope.current==directory&&q->state_loaded&&writes==before);
 struct ex132_park again;assert(ex132_capture(q,&again)==PO64_OK&&again.volume_identity==2&&again.profile==profile);
 for(unsigned i=0;i<70;i++)assert(ex111_up(&q->scope,pid,handle,root)==PO64_OK);
 assert(q->scope.current==1&&q->scope.depth==1&&ex111_up(&q->scope,pid,handle,root)==PO64_DENIED);
 ex112_discard(q);
 /* Same-depth reparenting cannot reuse the former parked chain. The
  * stable leaf ID is unchanged, so checking only ID/depth is insufficient. */
 uint64_t previous_parent=0,grandparent=0;
 assert(po64_snapshot(fs,&snap)==PO64_OK&&po132_directory_parent(fs,snap,directory,&previous_parent)==PO64_OK);
 assert(po132_directory_parent(fs,snap,previous_parent,&grandparent)==PO64_OK);
 struct sd64_key alternative=key(grandparent,"alt"),leaf=key(previous_parent,"n");
 assert(po64_mkdir(fs,snap,&alternative,0)==PO64_OK&&po64_snapshot(fs,&snap)==PO64_OK);
 assert(po159_lookup(fs,snap,&alternative,&row)==PO64_OK);uint64_t alternate=row.entry.target;
 assert(po159_lookup(fs,snap,&leaf,&row)==PO64_OK&&row.entry.target==directory);
 leaf.parent=alternate;assert(po64_change_directory(fs,snap,&row,&leaf)==PO64_OK);
 shared_close(g);g=shared_attach(2,false);open_park_queue(pid,handle,root,profile);
 assert(ex131_admit_volume(q,&shared_volume,0,1,true)==PO64_OK);
 assert(ex132_restore(q,&park)==PO64_STALE&&q->volume_selected==0);
 ex112_discard(q);shared_close(g);
 puts("PROFILE132 shared-volume park: 70 nested directories, same-depth reparent/digest/depth refusal, exact identity, remount, same path, foreign account/missing media/stale path and clipboard refusal PASS");
}
static void personal_workflow(struct po64_service *fs,uint32_t pid,uint64_t handle,uint64_t root,uint64_t profile,uint64_t doc,const char *payload,size_t length){
 struct ex111_scope scope={0};struct po64_row row;
 assert(ex111_open(&scope,fs,&u,pid,handle,root,profile)==PO64_OK);
 assert(ex119_allow_edit(&scope,pid,handle,root)==PO64_OK);
 uint64_t ordinal=visible_row(&scope,"Документы",&row);assert(row.entry.target==doc);
 assert(ex111_enter(&scope,pid,handle,root,ordinal)==PO64_OK);
 assert(ex119_edit(&scope,pid,handle,root,EX119_DIRECTORY,0,0,0,0,(const uint8_t *)"Projects",8)==PO64_OK);
 ordinal=visible_row(&scope,"private",&row);uint64_t original=row.entry.target;
 assert(ex119_edit(&scope,pid,handle,root,EX131_MARK_COPY,ordinal,original,row.revision,0,(const uint8_t *)"private",7)==PO64_OK);
 uint64_t revision=row.revision,source_ordinal=ordinal;
 ordinal=visible_row(&scope,"Projects",&row);
 assert(ex111_enter(&scope,pid,handle,root,ordinal)==PO64_OK);
 assert(ex119_edit(&scope,pid,handle,root,EX131_PASTE,source_ordinal,original,revision,0,(const uint8_t *)"copy",4)==PO64_OK);
 ordinal=visible_row(&scope,"copy",&row);uint64_t copy=row.entry.target;
 assert(copy!=original&&row.bytes==length);
 assert(ex119_edit(&scope,pid,handle,root,EX119_RENAME,ordinal,copy,row.revision,0,(const uint8_t *)"Saved",5)==PO64_OK);
 ordinal=visible_row(&scope,"Saved",&row);assert(row.entry.target==copy);
 uint64_t token=0;char buf[8]={0};
 assert(length<=sizeof buf&&po64_grant(fs,55,&row.entry.key,copy,row.revision,&token)==PO64_OK);
 assert(po64_read(fs,55,token,sink,buf)==PO64_OK&&!memcmp(buf,payload,length));assert(po64_revoke(fs,55,token)==PO64_OK);
 assert(ex119_edit(&scope,pid,handle,root,EX119_MOVE_UP,ordinal,copy,row.revision,1,(const uint8_t *)"Saved",5)==PO64_OK);
 assert(ex111_up(&scope,pid,handle,root)==PO64_OK);
 ordinal=visible_row(&scope,"Projects",&row);
 assert(ex119_edit(&scope,pid,handle,root,EX119_DELETE,ordinal,row.entry.target,row.revision,0,0,0)==PO64_OK);
 ordinal=visible_row(&scope,"Saved",&row);assert(row.entry.target==copy);
 assert(ex119_edit(&scope,pid,handle,root,EX119_FILE,0,0,0,0,(const uint8_t *)"Empty",5)==PO64_OK);
 ordinal=visible_row(&scope,"Empty",&row);assert(!row.bytes);
 assert(ex119_edit(&scope,pid,handle,root,EX119_DELETE,ordinal,row.entry.target,row.revision,0,0,0)==PO64_OK);
 ex111_close(&scope);
}
static bool space_read(void *ctx,uint64_t at,uint8_t *out,size_t n){
 if(at>SP133_HEADER+SP133_RECORD+20+SP133_EXPLORER_BYTES||n>SP133_HEADER+SP133_RECORD+20+SP133_EXPLORER_BYTES-at)return false;
 memcpy(out,(uint8_t *)ctx+at,n);return true;
}
struct space_query_fixture {struct po64_row row;struct sp133_restore_bytes bytes;size_t count;};
static enum po64_status space_query_fixture_list(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct space_query_fixture *q=ctx;return sp133_catalog_list(fs,u,b,s,0,&q->row,1,&q->count);
}
static enum po64_status space_query_fixture_read(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct space_query_fixture *q=ctx;return sp133_catalog_read(fs,u,b,s,&q->row,sp133_restore_sink,&q->bytes);
}
int main(void){
 format();struct po64_service *fs=&volume.objects;struct ac132_gate gate={0};
 struct ac132_login alice={"Alice",{0}},bob={"Bob",{0}},wrong={"Unknown",{0}};
 const struct sp132_preferences defaults={SP132_RU,SP132_EN,{'D','E'},60};
 struct sp132_preferences personal=defaults;
 struct sp132_receipt system_receipt={0},alice_receipt={0},bob_receipt={0},receipt={0};
 assert(sp132_profile_read(fs,&personal,&receipt)==PO64_DENIED);
 assert(sp132_read(fs,&personal,&system_receipt)==PO64_END);
 assert(sp132_commit(fs,system_receipt,&defaults)==PO64_OK);
 assert(sp132_read(fs,&personal,&system_receipt)==PO64_OK);
 struct ac132_identity a,b;assert(ac132_create(fs,&gate,0,0,0,&alice,AC132_ADMIN,&a)==PO64_OK);
 assert(ac132_create(fs,&gate,0,0,&alice,&bob,AC132_STANDARD,&b)==PO64_OK);
 uint64_t users=find(fs,find(fs,1,"Data").entry.target,"Users").entry.target;
 uint64_t ad=find(fs,a.profile_id,"Документы").entry.target,bd=find(fs,b.profile_id,"Документы").entry.target;
 struct po64_snapshot old,s;struct po64_row ar,br,tmp;struct sd64_key ak=key(ad,"private"),bk=key(bd,"private"),dest=key(bd,"stolen");
 assert(po64_snapshot(fs,&s)==PO64_OK&&po64_create_file(fs,s,&ak,5,source,"ALICE",&ar)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK&&po64_create_file(fs,s,&bk,3,source,"BOB",&br)==PO64_OK);
 uint64_t whole_free=pool_free();
 assert(po64_snapshot(fs,&old)==PO64_OK);uint64_t token=0;
 assert(po64_grant(fs,55,&bk,br.entry.target,br.revision,&token)==PO64_OK);
 pr_init(&processes);ws_init(&windows);assert(usr_init(&u,&processes,&windows)==USR_OK);
 assert(nwc_start(&space_ipc,&processes,&u,&windows)==NWC_OK);
 uint32_t sa=99,sb=0;assert(ac132_enter_session(fs,&u,&gate,0,0,&wrong,&sa)==PO64_DENIED&&sa==99&&!u.selected_session&&!fs->namespace_root);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&alice,&sa)==PO64_OK&&sa!=99&&u.selected_session==sa&&fs->namespace_root==a.profile_id);
 assert(pool_free()==whole_free);
 uint8_t stale_wire[EX117_VOLUME_BYTES];memset(stale_wire,0xa5,sizeof stale_wire);
 assert(ex117_volume_wire(&volume,old,0,stale_wire,sizeof stale_wire)==PO64_STALE);
 for(unsigned i=0;i<sizeof stale_wire;i++)assert(stale_wire[i]==0xa5);
 assert(!po64_snapshot_available(fs,old));char buf[8]={0};assert(po64_read(fs,55,token,sink,buf)!=PO64_OK&&!buf[0]);
 assert(po64_snapshot(fs,&s)==PO64_OK);assert(po64_child_at(fs,s,users,0,&tmp)==PO64_DENIED);
 assert(po64_child_at(fs,s,b.profile_id,0,&tmp)==PO64_DENIED);assert(po159_lookup(fs,s,&bk,&tmp)==PO64_DENIED);
 assert(po64_grant(fs,55,&bk,br.entry.target,br.revision,&token)==PO64_DENIED);
 assert(po64_grant(fs,55,&ak,ar.entry.target,ar.revision,&token)==PO64_OK&&po64_read(fs,55,token,sink,buf)==PO64_OK&&!memcmp(buf,"ALICE",5));
 unsigned before=writes;assert(po64_create_empty(fs,s,&dest,0)==PO64_DENIED);
 assert(po64_copy_file(fs,s,&ar,&dest,0)==PO64_DENIED);
 assert(po64_change_file(fs,s,&ar,&dest)==PO64_DENIED);
 assert(po64_change_file(fs,s,&br,0)==PO64_DENIED);
 assert(po132_restrict_profile(fs,b.profile_id,users,b.account_id,sa)==PO64_DENIED&&writes==before);
 uint32_t pa=app(sa,10);struct ex111_scope scope={0};
 assert(ex111_open(&scope,fs,&u,pa,10,40960,b.profile_id)==PO64_DENIED);
 assert(ex111_open(&scope,fs,&u,pa,10,40960,a.profile_id)==PO64_OK);
 assert(ex119_allow_edit(&scope,pa,10,40960)==PO64_OK);
 uint32_t win=0;assert(ws_open_app(&windows,&processes,pa,"Explorer",(struct ws_bounds){0,0,320,240},&win)==WS_OK);
 assert(usr_visible_windows(&u,0,0)==1);
 assert(nwc_claim(&space_ipc,pa,10,40960,win)==NWC_OK);
 profile_ui(pa,10,40960,a.profile_id,b.profile_id,ad,1,true);
 assert(sp132_read(fs,&personal,&receipt)==PO64_DENIED);
 assert(sp132_profile_read(fs,&personal,&receipt)==PO64_END);
 assert(sp132_profile_commit(fs,system_receipt,&defaults)==PO64_STALE);
 personal=defaults;personal.keyboard=SP132_RU;
 assert(sp132_profile_commit(fs,receipt,&personal)==PO64_OK);
 assert(sp132_profile_read(fs,&personal,&alice_receipt)==PO64_OK&&personal.keyboard==SP132_RU);
 before=writes;assert(sp132_profile_commit(fs,alice_receipt,&personal)==PO64_OK&&writes==before);
 personal_workflow(fs,pa,10,40960,a.profile_id,ad,"ALICE",5);
 struct sd64_key saved_a=key(ad,"Saved"),saved_b=key(bd,"Saved");
 whole_free=pool_free();
 struct ex132_park saved={0};save_park_queue(pa,10,40960,a.profile_id,ad,&saved);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&bob,&sb)==PO64_BUSY);
 assert(usr_lock(&u)==USR_OK&&usr_visible_windows(&u,0,0)==0&&!ex111_authorized(&scope,pa,10,40960));
 ex111_close(&scope);close_volume();cold(true);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&bob,&sb)==PO64_OK&&sb!=sa&&fs->namespace_root==b.profile_id);
 assert(pr_is_live(&processes,pa)&&usr_visible_windows(&u,0,0)==0);
 uint32_t pb=app(sb,11);assert(ex111_open(&scope,fs,&u,pb,11,45056,b.profile_id)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK&&po159_lookup(fs,s,&ak,&tmp)==PO64_DENIED);
 assert(po159_lookup(fs,s,&bk,&tmp)==PO64_OK&&tmp.entry.target==br.entry.target);
 assert(pool_free()==whole_free);
 profile_ui(pb,11,45056,b.profile_id,a.profile_id,bd,2,true);
 open_park_queue(pb,11,45056,b.profile_id);
 before=writes;assert(ex132_restore(&profile_queue,&saved)==PO64_DENIED&&profile_queue.scope.depth==1&&!profile_queue.state_loaded&&writes==before);
 ex112_discard(&profile_queue);
 assert(sp132_profile_read(fs,&personal,&receipt)==PO64_END);
 assert(sp132_profile_commit(fs,alice_receipt,&defaults)==PO64_STALE);
 assert(sp132_profile_commit(fs,receipt,&defaults)==PO64_OK);
 assert(sp132_profile_read(fs,&personal,&bob_receipt)==PO64_OK&&personal.keyboard==SP132_EN&&bob_receipt.object!=alice_receipt.object);
 personal_workflow(fs,pb,11,45056,b.profile_id,bd,"BOB",3);
 assert(po64_snapshot(fs,&s)==PO64_OK&&po159_lookup(fs,s,&saved_a,&tmp)==PO64_DENIED);
 whole_free=pool_free();
 assert(po64_snapshot(fs,&s)==PO64_OK);
 uint8_t extra[4096];memset(extra,0x42,sizeof extra);
 struct sd64_key extra_key=key(bd,"shared-space-test");
 assert(po64_create_file(fs,s,&extra_key,sizeof extra,source,extra,&tmp)==PO64_OK);
 uint64_t after_free=pool_free();assert(after_free==whole_free-sizeof extra);
 assert(usr_lock(&u)==USR_OK);ex111_close(&scope);close_volume();cold(true);
 uint32_t again=0;assert(ac132_enter_session(fs,&u,&gate,1000,0,&alice,&again)==PO64_OK&&again==sa);
 assert(usr_visible_windows(&u,0,0)==1&&pr_is_live(&processes,pb));
 assert(pool_free()==after_free);
 assert(po64_snapshot(fs,&s)==PO64_OK&&po159_lookup(fs,s,&saved_b,&tmp)==PO64_DENIED);
 assert(po159_lookup(fs,s,&saved_a,&tmp)==PO64_OK&&tmp.bytes==5);
 uint64_t saved_token=0;char saved_data[8]={0};
 assert(po64_grant(fs,55,&saved_a,tmp.entry.target,tmp.revision,&saved_token)==PO64_OK);
 assert(po64_read(fs,55,saved_token,sink,saved_data)==PO64_OK&&!memcmp(saved_data,"ALICE",5));
 assert(po64_revoke(fs,55,saved_token)==PO64_OK);
 puts("PROFILE132 ordinary Explorer create/copy/rename/move/delete, separate same-name files and cold data PASS");
 assert(po64_snapshot(fs,&s)==PO64_OK&&po159_lookup(fs,s,&extra_key,&tmp)==PO64_DENIED);
 printf("PROFILE132 shared pool: total=%llu free before=%llu after other user=%llu; no repartition or quota PASS\n",(unsigned long long)N*512,(unsigned long long)whole_free,(unsigned long long)after_free);
 assert(ex111_open(&scope,fs,&u,pa,10,40960,a.profile_id)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK&&po159_lookup(fs,s,&ak,&tmp)==PO64_OK&&tmp.entry.target==ar.entry.target);
 open_park_queue(pa,10,40960,a.profile_id);
 struct ex132_park stale=saved;stale.state_revision++;
 before=writes;assert(ex132_restore(&profile_queue,&stale)==PO64_STALE&&profile_queue.scope.depth==1&&!profile_queue.state_loaded&&writes==before);
 stale=saved;stale.path.current=bd;
 assert(ex132_restore(&profile_queue,&stale)==PO64_STALE&&profile_queue.scope.depth==1&&!profile_queue.state_loaded&&writes==before);
 assert(ex132_restore(&profile_queue,&saved)==PO64_OK&&profile_queue.scope.depth==2&&profile_queue.scope.current==ad&&profile_queue.state_loaded&&writes==before);
 assert(visible_row(&profile_queue.scope,"Saved",&tmp)<UINT64_MAX&&tmp.bytes==5);
 /* Two independent live windows share a profile but not a queue, path,
  * or preference writer. A sibling save advances the common mount. */
 static struct ex112_queue sibling;
 uint32_t pc=app(sa,12);uint64_t req=0;
 assert(ex111_open(&sibling.scope,fs,&u,pc,12,49152,a.profile_id)==PO64_OK);
 assert(ex117_bind_volume(&sibling,&volume,0)==PO64_OK&&ex153_bind_state(&sibling,a.profile_id)==PO64_OK);
 assert(ex154_bind_places(&sibling,a.profile_id)==PO64_OK&&ex119_allow_edit(&sibling.scope,pc,12,49152)==PO64_OK);
 struct ex133_contexts contexts={0};struct ex133_context n1={0},n2={0};
 assert(ex133_context_attach(&contexts,&n1,&profile_queue)&&ex133_context_attach(&contexts,&n2,&sibling)&&ex133_context_active_count(&contexts)==2);
 assert(ex153_submit_state(&sibling,pc,12,49152,false,0,0,&req)==PO64_OK&&ex112_pump(&sibling));
 assert(ex112_take(&sibling,pc,12,49152,req,readback,sizeof readback)==PO64_OK);
 assert(sty_le32(readback+16)==1);sty_put32(readback+16,3);
 assert(ex153_submit_state(&sibling,pc,12,49152,true,readback,sizeof readback,&req)==PO64_OK&&ex112_pump(&sibling));
 uint8_t receipt_wire[EX120_RECEIPT_BYTES];assert(ex112_take(&sibling,pc,12,49152,req,receipt_wire,sizeof receipt_wire)==PO64_OK);
 struct ex132_park parks[2]={0};struct po64_snapshot prior=profile_queue.scope.snapshot;
 before=writes;assert(ex132_capture(&profile_queue,&parks[0])==PO64_STALE);
 assert(ex133_context_capture(&profile_queue,&parks[0])==PO64_OK&&ex133_context_capture(&sibling,&parks[1])==PO64_OK&&writes==before);
 assert(profile_queue.scope.snapshot.sequence==prior.sequence&&parks[0].path.current==ad&&parks[1].path.current==a.profile_id&&parks[0].state_revision!=parks[1].state_revision);
 assert(usr_lock(&u)==USR_OK&&!ex133_context_find(&contexts,pa,10,40960)&&!ex133_context_find(&contexts,pc,12,49152));
 ex112_discard(&profile_queue);ex112_discard(&sibling);ex111_close(&scope);close_volume();cold(true);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&alice,&again)==PO64_OK&&again==sa);
 assert(ex111_open(&scope,fs,&u,pa,10,40960,a.profile_id)==PO64_OK);
 open_park_queue(pa,10,40960,a.profile_id);
 assert(ex111_open(&sibling.scope,fs,&u,pc,12,49152,a.profile_id)==PO64_OK);
 assert(ex117_bind_volume(&sibling,&volume,0)==PO64_OK&&ex153_bind_state(&sibling,a.profile_id)==PO64_OK);
 assert(ex154_bind_places(&sibling,a.profile_id)==PO64_OK&&ex119_allow_edit(&sibling.scope,pc,12,49152)==PO64_OK);
 before=writes;struct ex132_park wrong_path=parks[0];wrong_path.path.current=bd;
 assert(ex133_context_restore(&profile_queue,&wrong_path)==PO64_STALE&&!profile_queue.state_loaded);
 assert(ex133_context_restore(&profile_queue,&parks[0])==PO64_OK&&profile_queue.scope.current==ad&&!profile_queue.state_loaded);
 assert(ex133_context_restore(&sibling,&parks[1])==PO64_OK&&sibling.scope.current==a.profile_id&&sibling.state_loaded&&writes==before);
 assert(ex153_submit_state(&profile_queue,pa,10,40960,true,readback,sizeof readback,&req)==PO64_DENIED);
 assert(pr_transition(&processes,pc,12,PR_EXITED)==PR_OK);ex133_context_reconcile(&contexts,&u);
 assert(!sibling.scope.active&&profile_queue.scope.active&&ex133_context_active_count(&contexts)==1);
 assert(ex133_context_detach(&contexts,&n2));(void)usr_reconcile(&u);assert(pr_reap(&processes,pc,12)==PR_OK);
 ex112_discard(&profile_queue);assert(ex133_context_detach(&contexts,&n1));
 /* Restore the fixture preference for subsequent independent tests. */
 open_park_queue(pa,10,40960,a.profile_id);
 assert(ex153_submit_state(&profile_queue,pa,10,40960,false,0,0,&req)==PO64_OK&&ex112_pump(&profile_queue));
 assert(ex112_take(&profile_queue,pa,10,40960,req,readback,sizeof readback)==PO64_OK);sty_put32(readback+16,1);
 assert(ex153_submit_state(&profile_queue,pa,10,40960,true,readback,sizeof readback,&req)==PO64_OK&&ex112_pump(&profile_queue));
 assert(ex112_take(&profile_queue,pa,10,40960,req,receipt_wire,sizeof receipt_wire)==PO64_OK);ex112_discard(&profile_queue);
 puts("PROFILE133 two independent windows: sibling commit, exact park/resume, stale writer refusal and independent retirement PASS");
 puts("PROFILE132 parked Explorer exact identity, path and state revision, foreign/stale refusal PASS");
 shared_park_test(pa,10,40960,a.profile_id);
 profile_ui(pa,10,40960,a.profile_id,b.profile_id,ad,1,false);
 assert(sp132_profile_read(fs,&personal,&receipt)==PO64_OK&&personal.keyboard==SP132_RU&&receipt.object==alice_receipt.object);
 assert(sp132_profile_commit(fs,bob_receipt,&defaults)==PO64_STALE);
 assert(sp132_profile_commit(fs,alice_receipt,&defaults)==PO64_STALE);
 assert(nf85_start(&native_files,fs,&u)==PO64_OK);
 uint64_t native_token=0;size_t bytes=99;uint8_t content[8]={0};
 assert(nf85_grant_read(&native_files,pa,10,40960,&bk,br.entry.target,br.revision,&native_token)==PO64_DENIED&&!native_token);
 assert(nf85_grant_read(&native_files,pa,10,40960,&ak,ar.entry.target,ar.revision,&native_token)==PO64_OK);
 assert(nf85_read(&native_files,pa,10,40960,native_token,content,sizeof content,&bytes)==PO64_OK&&bytes==5&&!memcmp(content,"ALICE",5));
 assert(usr_select(&u,sb)==USR_OK);struct ex111_scope foreign={0};
 assert(ex111_open(&foreign,fs,&u,pb,11,45056,a.profile_id)==PO64_DENIED);
 assert(!ex111_authorized(&scope,pa,10,40960));
 uint64_t denied=99;assert(nf85_grant_read(&native_files,pb,11,45056,&ak,ar.entry.target,ar.revision,&denied)==PO64_DENIED&&denied==99);
 assert(nf85_read(&native_files,pb,11,45056,native_token,content,sizeof content,&bytes)==PO64_DENIED);
 assert(nf85_read(&native_files,pa,10,40960,native_token,content,sizeof content,&bytes)==PO64_DENIED);
 assert(usr_select(&u,sa)==USR_OK);
 assert(nf85_close(&native_files,pa,10,40960,native_token)==PO64_OK);
 puts("PROFILE132 generic native file broker rejects mismatched profile and session PASS");
 /* Real Explorer queue -> real native window selection -> durable Space
  * snapshot -> fresh process and fresh authorized queue after cold mount. */
 open_park_queue(pa,10,40960,a.profile_id);
 assert(ex111_enter(&profile_queue.scope,pa,10,40960,visible_row(&profile_queue.scope,"Документы",&tmp))==PO64_OK);
 struct nwc_task selected,selection_item;
 assert(nwc_task_lookup(&space_ipc,win,&selected));
 struct sp133_selection choice={0};assert(sp133_selection_begin(&space_ipc,&choice,&selection_item,1)==PO64_OK);
 assert(sp133_selection_toggle(&space_ipc,&choice,&selected)==PO64_OK);
 struct sp133_explorer_state captured={0};struct sp133_explorer_provider_context provider={&profile_queue,&captured};
 struct sp133_capture_window window={0};struct sp133_live_state rejected={0};
 struct nwc_task forged=selected;forged.generation++;
 before=writes;assert(sp133_explorer_capture(&profile_queue,&forged,&captured,&rejected)==PO64_DENIED&&!rejected.state);
 profile_queue.search_poll=true;
 assert(sp133_live_collect(&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&window,1)==PO64_BUSY);
 profile_queue.search_poll=false;
 assert(sp133_live_collect(&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&window,1)==PO64_OK&&writes==before);
 assert(window.width==320&&window.height==240&&window.flags==SP133_FOCUSED&&window.state_bytes==SP133_EXPLORER_BYTES);
 /* Both UI entry points use the same prepared create command. It binds
  * the real selection to the account before an exclusive remount. */
 const uint8_t first[]="Курсач",second[]="Работа";
 struct sp133_create_request prepared={0};struct sp133_capture_window prepared_window={0};
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  first,sizeof first-1,&prepared)==PO64_OK&&writes==before);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_create_commit(fs,&u,s,&prepared,false,0,0)==PO64_CANCELLED&&!prepared.ready&&writes==before);
 assert(sp133_create_commit(fs,&u,s,&prepared,true,0,0)==PO64_STALE);
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  first,sizeof first-1,&prepared)==PO64_OK);
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  second,sizeof second-1,&prepared)==PO64_BUSY);
 struct sp133_catalog_binding created_binding=prepared.binding;
 struct sd64_key workspace=key(a.profile_id,"Workspace-test");
 assert(po64_snapshot(fs,&s)==PO64_OK&&sp133_capture_save(fs,s,&workspace,0,&window,1,0,0)==PO64_OK);
 assert(ex119_refresh(&profile_queue.scope,pa,10,40960)==PO64_OK);
 assert(ex111_enter(&profile_queue.scope,pa,10,40960,visible_row(&profile_queue.scope,"Документы",&tmp))==PO64_OK);
 /* Production scoped commit, including rebind of the still-live Explorer. */
 assert(po64_snapshot(fs,&s)==PO64_OK);
 uint64_t original_mount=s.mount;
 struct po64_row created_receipt={0};
 assert(sp133_create_scoped_commit_row(fs,&u,&prepared,true,&created_receipt)==PO64_OK&&!prepared.ready&&created_receipt.entry.target);
 assert(fs->namespace_root==a.profile_id&&fs->namespace_account==a.account_id&&fs->namespace_session==sa&&fs->mount_id!=original_mount);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK);
 assert(profile_queue.scope.current==ad&&visible_row(&profile_queue.scope,"Saved",&tmp)<UINT64_MAX&&tmp.bytes==5);
 assert(sp133_create_scoped_commit(fs,&u,&prepared,true)==PO64_STALE);
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  first,sizeof first-1,&prepared)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);before=writes;
 assert(sp133_create_scoped_commit(fs,&u,&prepared,false)==PO64_CANCELLED&&!prepared.ready&&writes==before&&fs->mount_id==s.mount);
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  first,sizeof first-1,&prepared)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 uint64_t busy_token;struct po64_row busy_row=find(fs,a.profile_id,"Workspace-test");
 assert(po64_grant(fs,55,&workspace,busy_row.entry.target,busy_row.revision,&busy_token)==PO64_OK);
 before=writes;assert(sp133_create_scoped_commit(fs,&u,&prepared,true)==PO64_BUSY&&!prepared.ready&&writes==before&&fs->mount_id==s.mount);
 assert(po64_revoke(fs,55,busy_token)==PO64_OK);
 assert(sp133_create_prepare(fs,&space_ipc,&choice,&win,1,win,sp133_explorer_provider,&provider,&prepared_window,1,
  first,sizeof first-1,&prepared)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_create_scoped_commit(fs,&u,&prepared,true)==PO64_DENIED&&!prepared.ready);
 assert(fs->namespace_root==a.profile_id&&ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK);
 /* Read through the production scoped query, then preflight in the restricted
  * mount before any launch. Retain the real live queue across both reads. */
 uint8_t query_bytes[SP133_HEADER+SP133_RECORD+20+SP133_EXPLORER_BYTES];
 struct space_query_fixture query={.bytes={query_bytes,sizeof query_bytes,0}};
 struct sp133_catalog_binding active_binding;assert(sp133_catalog_bind(fs,&u,&active_binding)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);before=writes;
 assert(sp133_catalog_scoped_query(fs,&u,&active_binding,s.sequence+1,space_query_fixture_list,&query)==PO64_STALE&&fs->mount_id==s.mount);
 assert(sp133_catalog_scoped_query(fs,&u,&active_binding,s.sequence,space_query_fixture_list,&query)==PO64_OK&&query.count==1&&writes==before);
 assert(query.row.entry.target==created_receipt.entry.target&&query.row.revision==created_receipt.revision);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK&&profile_queue.scope.current==ad);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 struct sp133_catalog_binding foreign_binding=active_binding;foreign_binding.account=b.account_id;
 assert(sp133_catalog_scoped_query(fs,&u,&foreign_binding,s.sequence,space_query_fixture_read,&query)==PO64_STALE&&fs->mount_id==s.mount);
 assert(sp133_catalog_scoped_query(fs,&u,&active_binding,s.sequence,space_query_fixture_read,&query)==PO64_OK&&query.bytes.received==sizeof query_bytes&&writes==before);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK&&profile_queue.scope.current==ad);
 struct sp133_restore_item planned={0};size_t planned_count=99;
 assert(sp133_restore_plan(fs,&query.bytes,&planned,1,&planned_count)==PO64_OK&&planned_count==1&&planned.bounds.width==320&&planned.bounds.height==240&&planned.flags==SP133_FOCUSED&&planned.provider==0&&planned.schema==1&&planned.state_bytes==sizeof captured.bytes&&!memcmp(planned.state,captured.bytes,sizeof captured.bytes));
 query_bytes[sizeof query_bytes-1]^=1;planned_count=99;
 assert(sp133_restore_plan(fs,&query.bytes,&planned,1,&planned_count)==PO64_CORRUPT&&planned_count==99&&writes==before);
 query_bytes[sizeof query_bytes-1]^=1;query.bytes.received--;
 assert(sp133_restore_plan(fs,&query.bytes,&planned,1,&planned_count)==PO64_INVALID&&planned_count==99);
 puts("SPACE133 scoped catalog read and complete restore preflight: exact row, same scope, stale sequence, foreign account, corrupt and short snapshot refusal PASS");
 assert(po64_snapshot(fs,&s)==PO64_OK);struct sp133_capture_window changed_window=prepared_window;changed_window.width=480;
 before=writes;assert(sp133_catalog_scoped_update(fs,&u,&active_binding,s.sequence+1,&query.row,&changed_window,1)==PO64_STALE&&writes==before);
 assert(sp133_catalog_scoped_update(fs,&u,&foreign_binding,s.sequence,&query.row,&changed_window,1)==PO64_STALE&&writes==before);
 assert(sp133_catalog_scoped_update(fs,&u,&active_binding,s.sequence,&query.row,&changed_window,1)==PO64_OK);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK&&profile_queue.scope.current==ad);
 assert(po64_snapshot(fs,&s)==PO64_OK);before=writes;
 assert(sp133_catalog_scoped_update(fs,&u,&active_binding,s.sequence,&query.row,&changed_window,1)==PO64_STALE&&writes==before);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);struct space_query_fixture updated={.bytes={query_bytes,sizeof query_bytes,0}};
 assert(sp133_catalog_scoped_query(fs,&u,&active_binding,s.sequence,space_query_fixture_list,&updated)==PO64_OK&&updated.count==1&&updated.row.entry.target==query.row.entry.target&&updated.row.revision!=query.row.revision);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_scoped_query(fs,&u,&active_binding,s.sequence,space_query_fixture_read,&updated)==PO64_OK);
 assert(ex133_catalog_rebind(&profile_queue,&volume,s)==PO64_OK);
 assert(sp133_restore_plan(fs,&updated.bytes,&planned,1,&planned_count)==PO64_OK&&planned.bounds.width==480);
 puts("SPACE133 scoped update: exact revision, same object, stale and foreign refusal, changed geometry readback, live queue rebind PASS");
 ex112_discard(&profile_queue);assert(pr_is_live(&processes,pa)&&pr_is_live(&processes,pb));
 ex111_close(&scope);close_volume();cold(true);assert(po64_snapshot(fs,&s)==PO64_OK);
 struct po64_row empty_row;size_t empty_count=99;before=writes;
 assert(sp133_catalog_list(fs,&u,&created_binding,s,0,&empty_row,1,&empty_count)==PO64_OK&&empty_count==1&&writes==before);
 puts("SPACE133 scoped commit: exact live Explorer rebind, protected scope restored, busy grant/duplicate/cancel/one-shot refusal PASS");
 assert(pr_is_live(&processes,pa)&&pr_is_live(&processes,pb));
 assert(usr_lock(&u)==USR_OK);close_volume();cold(true);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&alice,&again)==PO64_OK&&again==sa);
 struct po64_row wsrow=find(fs,a.profile_id,"Workspace-test");
 uint8_t wsbytes[SP133_HEADER+SP133_RECORD+20+SP133_EXPLORER_BYTES];uint64_t wstoken;
 assert(wsrow.bytes==sizeof wsbytes&&po64_grant(fs,55,&workspace,wsrow.entry.target,wsrow.revision,&wstoken)==PO64_OK);
 assert(po64_read(fs,55,wstoken,sink,wsbytes)==PO64_OK&&po64_revoke(fs,55,wstoken)==PO64_OK);
 struct sp133_window saved_window;assert(sp133_window_at(space_read,wsbytes,sizeof wsbytes,0,&saved_window)==PO64_OK);
 assert(saved_window.schema==1&&saved_window.state_bytes==SP133_EXPLORER_BYTES&&saved_window.id_bytes==20&&saved_window.width==320&&saved_window.flags==SP133_FOCUSED);
 assert(!memcmp(wsbytes+saved_window.id_at,"org.styleos.explorer",20));
 const uint8_t *locator=wsbytes+saved_window.state_at;assert(!memcmp(locator,captured.bytes,sizeof captured.bytes));
 uint32_t fresh_pid=app(sa,31);open_park_queue(fresh_pid,31,31*4096,a.profile_id);
 struct sp133_explorer_state damaged=captured;damaged.bytes[8]^=1;before=writes;
 assert(sp133_explorer_restore(&profile_queue,1,damaged.bytes,sizeof damaged.bytes)==PO64_DENIED);
 damaged=captured;damaged.bytes[48]^=1;
 assert(sp133_explorer_restore(&profile_queue,1,damaged.bytes,sizeof damaged.bytes)==PO64_STALE);
 assert(sp133_explorer_restore(&profile_queue,2,locator,SP133_EXPLORER_BYTES)==PO64_INVALID);
 assert(profile_queue.scope.depth==1&&profile_queue.scope.current==a.profile_id&&!profile_queue.state_loaded&&writes==before);
 assert(sp133_explorer_restore(&profile_queue,1,locator,SP133_EXPLORER_BYTES)==PO64_OK&&writes==before);
 assert(profile_queue.scope.current==ad&&profile_queue.scope.depth==2&&profile_queue.scope.owner.pid==fresh_pid&&!profile_queue.state_loaded&&!profile_queue.state_id);
 assert(visible_row(&profile_queue.scope,"Saved",&tmp)<UINT64_MAX&&tmp.bytes==5);
 ex112_discard(&profile_queue);
 puts("SPACE133 real Explorer provider: selected native window, authenticated directory, durable snapshot, cold new process restore, wrong owner/schema/account/proof and active worker refusal PASS");
 /* Protected Space catalog: the same trusted capture, no user-visible
  * file, and exact account / selection epoch on every unrestricted call. */
 struct sp133_catalog_binding ca,cb;
 assert(sp133_catalog_bind(fs,&u,&ca)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 struct po64_row list[2]={0},saved_row,second_row;size_t count=99;
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,2,&count)==PO64_DENIED&&count==99);
 close_volume();cold(true);
 assert(po64_snapshot(fs,&s)==PO64_OK);before=writes;
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,2,&count)==PO64_OK&&count==1&&writes==before);
 struct sp133_catalog_binding bogus=ca;bogus.profile=b.profile_id;
 assert(sp133_catalog_list(fs,&u,&bogus,s,0,list,2,&count)==PO64_DENIED&&writes==before);
 assert(sp133_catalog_save(fs,&u,&ca,s,(const uint8_t *)"../bad",6,0,&window,1,0,0)==PO64_INVALID&&writes==before);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,1,&count)==PO64_OK&&count==1);
 saved_row=list[0];assert(saved_row.bytes==sizeof wsbytes);
 assert(sp133_catalog_save(fs,&u,&ca,s,first,sizeof first-1,0,&window,1,0,0)==PO64_DENIED);
 uint8_t read_space[sizeof wsbytes];memset(read_space,0,sizeof read_space);
 assert(sp133_catalog_read(fs,&u,&ca,s,&saved_row,sink,read_space)==PO64_OK&&!memcmp(read_space,query_bytes,sizeof query_bytes));
 assert(sp133_catalog_save(fs,&u,&ca,s,second,sizeof second-1,0,&window,1,0,0)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,1,&count)==PO64_STALE);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca,s,1,list,1,&count)==PO64_OK&&count==1);second_row=list[0];
 assert(sp133_catalog_list(fs,&u,&ca,s,2,list,1,&count)==PO64_OK&&!count);
 assert(sp133_catalog_save(fs,&u,&ca,s,first,sizeof first-1,&second_row,&window,1,0,0)==PO64_STALE);
 struct sp133_capture_window changed=window;changed.x+=10;
 fail=writes+1;assert(sp133_catalog_save(fs,&u,&ca,s,first,sizeof first-1,&saved_row,&changed,1,0,0)!=PO64_OK);
 close_volume();cold(true);assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_read(fs,&u,&ca,s,&saved_row,sink,read_space)==PO64_OK&&!memcmp(read_space,query_bytes,sizeof query_bytes));
 assert(sp133_catalog_save(fs,&u,&ca,s,first,sizeof first-1,&saved_row,&changed,1,0,0)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_read(fs,&u,&ca,s,&saved_row,sink,read_space)==PO64_STALE);
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,2,&count)==PO64_OK&&count==2);saved_row=list[0];
 assert(sp133_catalog_read(fs,&u,&ca,s,&saved_row,sink,read_space)==PO64_OK);
 assert(sp133_window_at(space_read,read_space,sizeof read_space,0,&saved_window)==PO64_OK&&saved_window.x==changed.x);
 /* The normal profile mount rejects the protected key by parent scope. */
 assert(po132_restrict_profile(fs,a.profile_id,users,a.account_id,sa)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(po159_lookup(fs,s,&saved_row.entry.key,&tmp)==PO64_DENIED);
 assert(po64_grant(fs,55,&saved_row.entry.key,saved_row.entry.target,saved_row.revision,&token)==PO64_DENIED);
 assert(po64_change_file(fs,s,&saved_row,0)==PO64_DENIED);
 assert(usr_lock(&u)==USR_OK);close_volume();cold(true);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&bob,&again)==PO64_OK&&again==sb);
 assert(sp133_catalog_bind(fs,&u,&cb)==PO64_OK);
 close_volume();cold(true);assert(po64_snapshot(fs,&s)==PO64_OK);before=writes;
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,2,&count)==PO64_DENIED);
 assert(sp133_catalog_list(fs,&u,&cb,s,0,list,2,&count)==PO64_OK&&!count&&writes==before);
 assert(sp133_catalog_read(fs,&u,&cb,s,&saved_row,sink,read_space)!=PO64_OK&&writes==before);
 assert(sp133_catalog_save(fs,&u,&cb,s,first,sizeof first-1,0,0,0,0,0)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&cb,s,0,list,2,&count)==PO64_OK&&count==1);
 assert(sp133_catalog_read(fs,&u,&cb,s,&saved_row,sink,read_space)==PO64_DENIED);
 assert(sp133_catalog_change(fs,&u,&cb,s,&saved_row,0,0,true)==PO64_DENIED);
 assert(usr_lock(&u)==USR_OK);close_volume();cold(true);
 assert(ac132_enter_session(fs,&u,&gate,1000,0,&alice,&again)==PO64_OK&&again==sa);
 struct sp133_catalog_binding ca2;assert(sp133_catalog_bind(fs,&u,&ca2)==PO64_OK&&ca2.epoch!=ca.epoch);
 close_volume();cold(true);assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca,s,0,list,2,&count)==PO64_DENIED);
 assert(sp133_catalog_list(fs,&u,&ca2,s,0,list,2,&count)==PO64_OK&&count==2);
 assert(sp133_catalog_read(fs,&u,&ca2,s,&saved_row,sink,read_space)==PO64_OK);
 assert(sp133_window_at(space_read,read_space,sizeof read_space,0,&saved_window)==PO64_OK&&saved_window.x==changed.x);
 /* Rename and delete only catalog metadata, retaining source files. */
 const uint8_t renamed[]="Учёба";
 assert(sp133_catalog_change(fs,&u,&ca2,s,&saved_row,renamed,sizeof renamed-1,false)==PO64_DENIED);
 assert(sp133_catalog_change(fs,&u,&ca2,s,&saved_row,second,sizeof second-1,true)==PO64_DENIED);
 assert(sp133_catalog_change(fs,&u,&ca2,s,&saved_row,renamed,sizeof renamed-1,true)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_change(fs,&u,&ca2,s,&saved_row,0,0,true)!=PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca2,s,0,list,2,&count)==PO64_OK&&count==2);
 assert(list[1].entry.key.length==sizeof renamed-1&&!memcmp(list[1].entry.key.name,renamed,sizeof renamed-1));
 assert(sp133_catalog_read(fs,&u,&ca2,s,&list[1],sink,read_space)==PO64_OK);
 assert(sp133_window_at(space_read,read_space,sizeof read_space,0,&saved_window)==PO64_OK&&saved_window.x==changed.x);
 assert(sp133_catalog_change(fs,&u,&ca2,s,&list[1],0,0,true)==PO64_OK);
 assert(po64_snapshot(fs,&s)==PO64_OK);
 assert(sp133_catalog_list(fs,&u,&ca2,s,0,list,2,&count)==PO64_OK&&count==1);
 assert(find(fs,ad,"Saved").bytes==5);
 puts("SPACE133 protected catalog: shared prepared create command, cancellation, one-shot consent, named spaces, exact revision, pagination, cold read, failed replace, confirmed rename/delete, source retained, no ordinary file grant, account/epoch isolation PASS");
 assert(usr_lock(&u)==USR_OK);close_volume();
 cold(true);assert(sp132_read(fs,&personal,&receipt)==PO64_OK&&personal.keyboard==SP132_EN&&receipt.object==system_receipt.object);
 assert(sp132_profile_read(fs,&personal,&receipt)==PO64_DENIED);close_volume();
 puts("PROFILE132 independent durable keyboard preferences, idempotent write, stale receipts and untouched system defaults PASS");
 puts("PROFILE132 Explorer personal places, separate persistent state, foreign profile refusal PASS");
 puts("AC132 profile scope: real account login, revoke old token, foreign read/write/copy/delete denied, lock/switch/resume, preserved windows PASS");return 0;
}
