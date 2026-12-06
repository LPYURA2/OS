#include <styleos/profile_session_132.h>
#include <styleos/initial_setup_132.h>
#include <styleos/crc32.h>
#include <styleos/physical_memory_132.h>
#include <styleos/explorer_scope_111.h>
#include <styleos/explorer_volume_115.h>
#include <sys/random.h>
#include <stdlib.h>
#include <styleos/stylefs_paged_volume64.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=130,I=130,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512],baseline[N][512];
static struct bs_service block;
static struct pv64_volume volume;
static struct pp64_stream_workspace work;
static struct dc64_node nodes[256];
static struct sfs64_run runs[256],previous[256];
static uint64_t gen;
static unsigned writes,fail;
static uint64_t reads;
static bool rd(void *ctx,uint64_t n,uint8_t *p){(void)ctx;if(n>=N)return false;++reads;memcpy(p,disk[n],512);return true;}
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

static uint8_t peer_disk[N][512],primary_before[N][512];
static struct pv64_volume peer_volume;
static struct pp64_stream_workspace peer_work;
static struct dc64_node peer_nodes[256];
static struct sfs64_run peer_runs[256],peer_previous[256];
static bool peer_rd(void *ctx,uint64_t n,uint8_t *p){(void)ctx;if(n>=N)return false;memcpy(p,peer_disk[n],512);return true;}
static bool peer_wr(void *ctx,uint64_t n,const uint8_t *p){(void)ctx;if(n>=N)return false;memcpy(peer_disk[n],p,512);return true;}
static bool peer_fl(void *ctx){(void)ctx;return true;}
static void secondary_storage_test(const struct usr_runtime *u){
 memcpy(primary_before,disk,sizeof disk);
 struct bs_backend backend={0,2,N,true,false,peer_rd,peer_wr,peer_fl};uint64_t pg=0;
 assert(bs_attach(&block,&backend,&pg)==BS_OK&&pg!=gen);
 struct pp64_layout l={.owner=7,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&block,pg,7,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&block,pg,7,2,D,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&block,pg,7,2+D,I,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&block,pg,7,2+D+I,F,3,&l.data)==BS_OK);
 assert(dc64_provision(&block,7,l.dir,D)==DC64_OK);
 assert(ir64_provision(&block,7,l.inode,I,F,1)==IP64_OK);
 struct pp64_pair result;
 assert(pp64_provision_ids(&block,&l,&peer_work.pair,peer_nodes,256,peer_runs,256,&result)==PP64_OK);
 assert(bs_revoke_owner(&block,7)==BS_OK);
 struct pv64_geometry geo={0,N,D,I,1};
 assert(pv64_mount(&peer_volume,&block,pg,8,&geo,true,&peer_work,peer_nodes,256,peer_runs,peer_previous,256)==PO64_OK);
 assert(os132_machine_storage_ready(&volume,u,false)==PO64_DENIED);
 assert(os132_machine_storage_ready_extra(&volume,u,false,&volume)==PO64_DENIED);
 assert(os132_machine_storage_ready_extra(&volume,u,false,&peer_volume)==PO64_OK);
 peer_volume.objects.busy=true;
 assert(os132_machine_storage_ready_extra(&volume,u,false,&peer_volume)==PO64_BUSY);
 peer_volume.objects.busy=false;peer_volume.objects.namespace_account=99;
 assert(os132_machine_storage_ready_extra(&volume,u,false,&peer_volume)==PO64_DENIED);
 peer_volume.objects.namespace_account=0;peer_volume.generation=gen;
 assert(os132_machine_storage_ready_extra(&volume,u,false,&peer_volume)==PO64_DENIED);
 peer_volume.generation=pg;
 struct po64_snapshot snap;struct sd64_key key={.parent=1,.length=10,.name="shared.txt"};
 assert(po64_snapshot(&peer_volume.objects,&snap)==PO64_OK);
 assert(po64_create_empty(&peer_volume.objects,snap,&key,0)==PO64_OK);
 assert(os132_machine_storage_ready_extra(&volume,u,false,&peer_volume)==PO64_OK);
 assert(pv64_close(&peer_volume)==PO64_OK&&bs_detach(&block,pg)==BS_OK);
 assert(os132_machine_storage_ready(&volume,u,false)==PO64_OK);
 assert(!memcmp(primary_before,disk,sizeof disk));
 puts("132 secondary mount: distinct grants, write isolation, retirement, scope and busy refusal PASS");
}

static const struct sp132_preferences prefs={SP132_RU,SP132_EN,{'D','E'},60};
static const struct ac132_login first={"Первый",{0,0}},second={"Second",{0,0}};
static void eq(struct ac132_identity a,struct ac132_identity b){assert(a.account_id==b.account_id&&a.profile_id==b.profile_id&&a.role==b.role);}
static void boot_inspect(enum os132_phase expected,uint64_t sequence){
 /* Same admitted device and workspaces as the installed boot path. */
 assert(pv64_close(&volume)==PO64_OK);unsigned before=writes;
 struct pv64_geometry geometry={0,N,D,I,1};
 uint64_t serial=block.serial;enum os132_phase phase=0;
 assert(os132_boot_inspect(&volume,&block,gen,8,&geometry,&work,nodes,256,runs,256,sequence+1,&phase)==PO64_STALE);
 assert(!phase&&!volume.attached&&!volume.objects.active&&writes==before);
 for(unsigned i=0;i<BS_GRANTS;i++)assert(!block.grants[i].token);
 assert(os132_boot_inspect(&volume,&block,gen,8,&geometry,&work,nodes,256,runs,256,sequence,&phase)==PO64_OK&&phase==expected);
 assert(!volume.attached&&!volume.objects.active&&writes==before&&block.serial>serial);
 for(unsigned i=0;i<BS_GRANTS;i++)assert(!block.grants[i].token);
 open_volume(true);
 assert(volume.objects.pair.sequence==sequence);
}
struct scan_count {size_t n;uint64_t ids[4];};
static bool collect_account(void *ctx,const struct ac132_summary *row){
 struct scan_count *c=ctx;assert(row->ready&&row->identity.account_id&&row->identity.profile_id&&c->n<4);
 c->ids[c->n++]=row->identity.account_id;return true;
}
static bool cancel_account(void *ctx,const struct ac132_summary *row){(void)ctx;(void)row;return false;}
static bool scan_exclusive(void *ctx,const struct ac132_summary *row){
 struct po64_service *fs=ctx;struct po64_snapshot tmp;
 assert(row->ready&&fs->busy&&po64_snapshot(fs,&tmp)==PO64_BUSY&&po64_unmount(fs)==PO64_BUSY);
 return true;
}
/* Inject a media fault after the first summary, then cancel. The final
 * validation must win over cancellation and invalidate the mount. */
static bool scan_media_fault(void *ctx,const struct ac132_summary *row){
 struct po64_service *fs=ctx;assert(row->ready&&fs->busy&&fs->pair.slot<2);
 disk[fs->pair.slot][0]^=1;return false;
}
static void crc_compat(void){
 static uint8_t bytes[4096];uint32_t x=UINT32_C(0x2d0b152a);
 for(size_t i=0;i<sizeof bytes;i++){x=x*UINT32_C(1664525)+UINT32_C(1013904223);bytes[i]=(uint8_t)(x>>24);}
 assert(~style_crc32_update(UINT32_MAX,(const uint8_t *)"123456789",9)==UINT32_C(0xcbf43926));
 uint32_t c=UINT32_MAX;
 for(size_t i=0;i<sizeof bytes;i++){
  c^=bytes[i];for(unsigned b=0;b<8;b++)c=(c>>1)^((c&1)?UINT32_C(0xedb88320):0);
  assert(c==style_crc32_update(UINT32_MAX,bytes,i+1));
 }
 assert(style_crc32_update(style_crc32_update(UINT32_MAX,bytes,137),bytes+137,sizeof bytes-137)==c);
 puts("CRC32 exact compatibility: known vector, all page prefixes, split update PASS");
}

struct record_read {struct po64_service *fs;uint8_t bytes[200];size_t n;bool cancel;};
static bool record_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct record_read *r=ctx;assert(at==r->n&&n<=sizeof r->bytes-r->n);
 struct po64_snapshot tmp;assert(po64_snapshot(r->fs,&tmp)==PO64_BUSY);
 memcpy(r->bytes+r->n,p,n);r->n+=n;return !r->cancel;
}
static void record_read_test(struct po64_service *fs,struct po64_snapshot snap,struct po64_row *row){
 struct po64_row system;struct sd64_key key={.parent=1,.length=6,.name="System"};
 assert(po159_lookup(fs,snap,&key,&system)==PO64_OK);
 key=(struct sd64_key){.parent=system.entry.target,.length=14,.name="Preferences.v1"};
 assert(po159_lookup(fs,snap,&key,row)==PO64_OK);
 struct sd64_key path[2]={{.parent=1,.length=6,.name="System"},{.length=14,.name="Preferences.v1"}};
 struct po64_row found={0};uint64_t path_begin=reads;
 assert(po132_lookup_path(fs,snap,path,2,&found)==PO64_OK&&found.entry.target==row->entry.target&&found.revision==row->revision);
 uint64_t path_reads=reads-path_begin;path_begin=reads;
 assert(po159_lookup(fs,snap,&path[0],&system)==PO64_OK);
 assert(po159_lookup(fs,snap,&key,&found)==PO64_OK&&reads-path_begin>path_reads);
 printf("Supervisor path reads: repeated=%llu exact=%llu PASS\n",(unsigned long long)(reads-path_begin),(unsigned long long)path_reads);
 path[1].parent=1;assert(po132_lookup_path(fs,snap,path,2,&found)==PO64_INVALID);path[1].parent=0;
 struct po64_row unchanged=found;
 assert(po132_lookup_path(fs,(struct po64_snapshot){snap.mount,snap.sequence-1},path,2,&found)==PO64_STALE&&!memcmp(&found,&unchanged,sizeof found));
 path[1]=(struct sd64_key){.length=1,.name="x"};
 assert(po132_lookup_path(fs,snap,path,2,&found)==PO64_END&&!memcmp(&found,&unchanged,sizeof found));

 struct record_read a={.fs=fs},b={.fs=fs};uint64_t before=reads,t=0;
 assert(po64_grant(fs,12,&row->entry.key,row->entry.target,row->revision,&t)==PO64_OK);
 assert(po64_read(fs,12,t,record_sink,&a)==PO64_OK&&po64_revoke(fs,12,t)==PO64_OK);
 uint64_t legacy=reads-before;before=reads;
 assert(po132_read_record(fs,snap,row,record_sink,&b)==PO64_OK&&b.n==a.n&&!memcmp(a.bytes,b.bytes,a.n));
 uint64_t exact=reads-before;assert(exact<legacy);
 for(size_t i=0;i<sizeof fs->work->transfer;i++)assert(!fs->work->transfer[i]);
 before=reads;b.n=0;
 assert(po132_read_record(fs,(struct po64_snapshot){snap.mount,snap.sequence-1},row,record_sink,&b)==PO64_STALE&&!b.n&&reads==before);
 fs->busy=true;assert(po132_read_record(fs,snap,row,record_sink,&b)==PO64_BUSY&&!b.n);fs->busy=false;
 b.cancel=true;assert(po132_read_record(fs,snap,row,record_sink,&b)==PO64_CANCELLED&&fs->active&&!fs->busy);
 printf("Supervisor exact record reads: legacy=%llu exact=%llu PASS\n",(unsigned long long)legacy,(unsigned long long)exact);
}
static void setup_fields(void){
 uint8_t r[2]={'X','Y'};int16_t offset=99;
 assert(!os132_setup_region("",r)&&!os132_setup_region("D",r)&&!os132_setup_region("D1",r)&&!os132_setup_region("DEU",r)&&r[0]=='X'&&r[1]=='Y');
 assert(os132_setup_region("de",r)&&r[0]=='D'&&r[1]=='E');
 assert(os132_setup_offset("+60",&offset)&&offset==60);
 assert(os132_setup_offset("-720",&offset)&&offset==-720);
 assert(os132_setup_offset("840",&offset)&&offset==840);
 assert(!os132_setup_offset("841",&offset)&&!os132_setup_offset("-721",&offset)&&!os132_setup_offset("-",&offset)&&!os132_setup_offset("1a",&offset)&&!os132_setup_offset("9999",&offset)&&offset==840);
 assert(os132_setup_name("Первый")&&os132_setup_name("Alice-2")&&!os132_setup_name("")&&!os132_setup_name(" Alice")&&!os132_setup_name("Alice ")&&!os132_setup_name("a/b"));
 uint8_t bytes[3];
 assert(os132_setup_key_utf8(0x402,false,bytes)==1&&bytes[0]=='!');
 assert(os132_setup_key_utf8(0x403,false,bytes)==1&&bytes[0]=='@');
 assert(os132_setup_key_utf8(0x410,false,bytes)==1&&bytes[0]=='Q');
 assert(os132_setup_key_utf8(0x410,true,bytes)==2&&!memcmp(bytes,"Й",2));
 assert(os132_setup_key_utf8(0x404,true,bytes)==3&&!memcmp(bytes,"№",3));
 assert(os132_setup_key_utf8(0x35,true,bytes)==1&&bytes[0]=='.');
 assert(os132_setup_key_utf8(0x435,true,bytes)==1&&bytes[0]==',');
 assert(os132_setup_key_utf8(0x148,false,bytes)==0&&os132_setup_key_utf8(0x1c,true,bytes)==0);
 puts("OOBE132: explicit region, UTC offset, account name and RU/EN key validation PASS");
}
/* Host-only: real PM132 pages, real Argon2id and OS entropy, not the
 * privileged guest adapter or keyboard hardware. */
static bool setup_entropy(void *ctx,uint8_t *p,size_t n){(void)ctx;return getrandom(p,n,0)==(ssize_t)n;}
static void protected_setup(void){
 const size_t pages=AC132_WORK_BYTES/4096;
 uint8_t *memory=aligned_alloc(4096,AC132_WORK_BYTES);struct pm132_page *ledger=calloc(pages,sizeof *ledger);
 assert(memory&&ledger);struct pm132 pool={0};struct pm132_region region={0x100000000,pages,memory,ledger,pages*sizeof *ledger};
 assert(pm132_init(&pool,&region,1));struct pm132_lease l;const uint32_t owner=0x132a0001u;
 struct ac132_crypto crypto={memory,AC132_WORK_BYTES,setup_entropy,0};
 const struct ac132_login account={"Protected",{(const uint8_t*)"fixture password",16}};
 const struct ac132_secret wrong={(const uint8_t*)"wrong",5};
 format();struct po64_service *fs=&volume.objects;struct ac132_gate gate={0};struct os132_state state;
 struct ac132_identity identity={0};struct os132_selection pick;
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_NEW);
 enum os132_finish_stage stage=0;
 assert(os132_finish_diagnose(fs,state.snapshot,&gate,0,0,&prefs,&account,&identity,&stage)==PO64_BUSY&&stage==OS132_FINISH_CREATE&&!identity.account_id);
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_NEW&&state.has_preferences);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_finish_diagnose(fs,state.snapshot,&gate,0,&crypto,&prefs,&account,&identity,&stage)==PO64_OK&&stage==OS132_FINISH_DONE&&identity.has_password);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 close_volume();cold(true);assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY);
 assert(os132_select(fs,state.snapshot,0,&pick)==PO64_OK&&pick.account.identity.has_password);
 struct usr_runtime u={0};struct pr_table p;struct ws_service w;pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK);
 uint32_t sid=0;assert(os132_enter_selected(fs,&u,&gate,0,0,&pick,0,account.password,&sid)==PO64_BUSY&&!sid&&!u.selected_session);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_enter_selected(fs,&u,&gate,0,&crypto,&pick,0,wrong,&sid)==PO64_DENIED&&!sid&&!u.selected_session);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 assert(os132_enter_selected(fs,&u,&gate,999,0,&pick,0,account.password,&sid)==PO64_BUSY&&!sid);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_enter_selected(fs,&u,&gate,1000,&crypto,&pick,0,account.password,&sid)==PO64_OK&&sid&&os132_bound_session(fs,&u)==sid);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 struct pm132_stats stats;assert(pm132_stats(&pool,&stats)&&stats.free==pages&&!stats.used);
 assert(fs->namespace_root==identity.profile_id);
 uint64_t seq=0;uint32_t locked=0,previous_sid=sid;
 assert(os132_leave(&volume,&u,false,&seq,&locked)==PO64_OK&&locked==sid&&!volume.attached);
 open_volume(true);assert(fs->pair.sequence==seq&&os132_probe(fs,&state)==PO64_OK);
 assert(os132_select(fs,state.snapshot,0,&pick)==PO64_OK&&pick.account.identity.account_id==identity.account_id);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_enter_selected(fs,&u,&gate,1000,&crypto,&pick,locked,wrong,&sid)==PO64_DENIED&&!u.selected_session&&sid==previous_sid);
 assert(pm132_release(&pool,owner,l));
 assert(os132_enter_selected(fs,&u,&gate,1999,0,&pick,locked,account.password,&sid)==PO64_BUSY);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_enter_selected(fs,&u,&gate,2000,&crypto,&pick,locked,account.password,&sid)==PO64_OK&&sid==previous_sid&&os132_bound_session(fs,&u)==sid);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 assert(os132_leave(&volume,&u,true,&seq,&locked)==PO64_OK&&!locked&&!usr_find(&u,sid));
 open_volume(true);assert(os132_probe(fs,&state)==PO64_OK);
 assert(os132_select(fs,state.snapshot,0,&pick)==PO64_OK);
 struct ac132_identity created={0};const struct ac132_login new_user={"Second protected",{(const uint8_t*)"fixture second",14}};
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_create_selected(fs,&u,&gate,2000,&crypto,&pick,account.password,&new_user,AC132_STANDARD,&created)==PO64_OK&&created.has_password&&created.role==AC132_STANDARD);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 close_volume();cold(true);assert(os132_probe(fs,&state)==PO64_OK);
 for(uint64_t i=0;i<2;i++){assert(os132_select(fs,state.snapshot,i,&pick)==PO64_OK);if(pick.account.identity.account_id==created.account_id)break;}
 assert(pick.account.identity.account_id==created.account_id);
 assert(pm132_acquire(&pool,owner,(uint32_t)pages,&l));
 assert(os132_enter_selected(fs,&u,&gate,2000,&crypto,&pick,0,new_user.password,&sid)==PO64_OK&&sid!=previous_sid&&fs->namespace_root==created.profile_id);
 assert(pm132_release(&pool,owner,l));for(size_t i=0;i<AC132_WORK_BYTES;i++)assert(!memory[i]);
 assert(os132_leave(&volume,&u,true,&seq,&locked)==PO64_OK&&!locked);assert(bs_detach(&block,gen)==BS_OK);
 free(ledger);free(memory);puts("OOBE132 protected setup, cold login, wrong password, retry interval, protected unlock, administrator reauth/create, other account login, PM132 release/wipe PASS");
}
int main(int argc,char **argv){
 crc_compat();
 if(argc==2&&!strcmp(argv[1],"--protected")){protected_setup();return 0;}
 setup_fields();
 (void)argv;format();struct po64_service *fs=&volume.objects;struct ac132_gate gate={0};
 struct os132_state state;struct ac132_identity a={0},out={0};
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_NEW&&!state.has_preferences);
 boot_inspect(OS132_NEW,state.snapshot.sequence);
 assert(os132_probe(fs,&state)==PO64_OK);
 memcpy(baseline,durable,sizeof durable);writes=0;
 struct po64_snapshot old=state.snapshot;
 struct usr_runtime u={0};struct pr_table p;struct ws_service w;pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK);
 assert(!os132_bound_session(fs,&u));
 uint32_t sid=99;assert(os132_enter(fs,&u,&gate,0,0,&first,&sid)==PO64_DENIED&&sid==99&&!u.selected_session);
 struct os132_selection selection={0},other={0};
 assert(os132_select(fs,state.snapshot,0,&selection)==PO64_DENIED&&!selection.account.identity.account_id);
 assert(os132_finish(fs,state.snapshot,&gate,0,0,&prefs,&first,&a)==PO64_OK&&a.role==AC132_ADMIN&&a.account_id&&a.profile_id);
 unsigned cuts=writes;
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY&&state.has_preferences);
 boot_inspect(OS132_READY,state.snapshot.sequence);
 assert(os132_probe(fs,&state)==PO64_OK);
 enum os132_finish_stage stage=0;
 assert(os132_finish_diagnose(fs,old,&gate,0,0,&prefs,&second,&out,&stage)==PO64_STALE&&stage==OS132_FINISH_SNAPSHOT&&!out.account_id);
 unsigned before=writes;assert(os132_finish(fs,state.snapshot,&gate,0,0,&prefs,&second,&out)==PO64_DENIED&&writes==before&&!out.account_id);
 assert(os132_select(fs,state.snapshot,0,&selection)==PO64_OK&&selection.account.identity.account_id==a.account_id);
 assert(os132_select(fs,state.snapshot,1,&other)==PO64_END&&!other.account.identity.account_id);
 struct os132_selection stale=selection;
 struct ac132_identity b;assert(os132_create_selected(fs,&u,&gate,0,0,&selection,first.password,&second,AC132_STANDARD,&b)==PO64_OK);
 assert(os132_enter_selected(fs,&u,&gate,0,0,&stale,0,first.password,&sid)==PO64_STALE&&sid==99);
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY);
 struct os132_selection display={0};uint64_t read_start=reads;
 assert(os132_select(fs,state.snapshot,0,&selection)==PO64_OK);
 uint64_t full_reads=reads-read_start;read_start=reads;
 assert(os132_select_probed(fs,&state,0,&display)==PO64_OK);
 uint64_t display_reads=reads-read_start;
 assert(display.account.identity.account_id==selection.account.identity.account_id&&display.account.identity.profile_id==selection.account.identity.profile_id&&display.ordinal==selection.ordinal);
 assert(full_reads>0&&display_reads==0&&state.ready_count==2);
 printf("CHOOSER132 disk reads: full=%llu display=%llu PASS\n",(unsigned long long)full_reads,(unsigned long long)display_reads);
 struct os132_state old_state=state;old_state.snapshot.sequence--;
 assert(os132_select_probed(fs,&old_state,0,&display)==PO64_STALE);
 old_state=state;old_state.phase=OS132_NEW;
 assert(os132_select_probed(fs,&old_state,0,&display)==PO64_DENIED);
 assert(os132_select(fs,state.snapshot,1,&other)==PO64_OK);
 read_start=reads;
 assert(os132_select_probed(fs,&state,1,&display)==PO64_OK&&display.account.identity.account_id==other.account.identity.account_id);
 assert(os132_select_probed(fs,&state,2,&display)==PO64_END&&reads==read_start);
 if(selection.account.identity.account_id!=a.account_id){struct os132_selection t=selection;selection=other;other=t;}
 assert(selection.account.identity.account_id==a.account_id&&other.account.identity.account_id==b.account_id);
 const struct ac132_login third={"Third",{0,0}};struct ac132_identity added={0};before=writes;
 assert(os132_create_selected(fs,&u,&gate,0,0,&stale,first.password,&third,AC132_ADMIN,&added)==PO64_STALE&&!added.account_id&&writes==before);
 struct os132_selection forged=other;forged.account.identity.role=AC132_ADMIN;
 assert(os132_create_selected(fs,&u,&gate,0,0,&forged,second.password,&third,AC132_ADMIN,&added)==PO64_DENIED&&!added.account_id&&writes==before);
 assert(os132_create_selected(fs,&u,&gate,0,0,&selection,first.password,&third,AC132_ADMIN,&added)==PO64_OK&&added.role==AC132_ADMIN);
 assert(os132_probe(fs,&state)==PO64_OK);
 assert(state.ready_count==3);
 struct po64_row record_row;record_read_test(fs,state.snapshot,&record_row);
 struct scan_count scanned={0};read_start=reads;unsigned scan_writes=writes;
 assert(ac132_scan(fs,state.snapshot,collect_account,&scanned)==PO64_OK&&scanned.n==3&&writes==scan_writes);
 uint64_t scan_reads=reads-read_start;read_start=reads;
 for(uint64_t i=0;i<3;i++){struct ac132_summary row;assert(ac132_list(fs,state.snapshot,i,&row)==PO64_OK&&row.identity.account_id==scanned.ids[i]);}
 struct ac132_summary past;assert(ac132_list(fs,state.snapshot,3,&past)==PO64_END);
 uint64_t ordinal_reads=reads-read_start;
 assert(scan_reads<ordinal_reads&&writes==scan_writes);
 assert(ac132_scan(fs,(struct po64_snapshot){state.snapshot.mount,state.snapshot.sequence-1},collect_account,&scanned)==PO64_STALE&&scanned.n==3);
 assert(ac132_scan(fs,state.snapshot,cancel_account,0)==PO64_CANCELLED&&writes==scan_writes);
 printf("AC132 scan reads: paged=%llu repeated=%llu PASS\n",(unsigned long long)scan_reads,(unsigned long long)ordinal_reads);
 /* Compare the combined login probe to the former separate operations
  * on the identical committed snapshot. No bypass of exact media checks. */
 struct sp132_preferences separate_prefs;struct sp132_receipt separate_receipt;
 struct scan_count separate_scan={0};
 read_start=reads;
 assert(sp132_read(fs,&separate_prefs,&separate_receipt)==PO64_OK);
 assert(ac132_scan(fs,state.snapshot,collect_account,&separate_scan)==PO64_OK&&separate_scan.n==3);
 uint64_t separate_reads=reads-read_start;read_start=reads;
 struct os132_state joined={0};
 assert(os132_probe(fs,&joined)==PO64_OK&&joined.phase==OS132_READY&&joined.ready_count==3&&
        joined.snapshot.mount==state.snapshot.mount&&joined.snapshot.sequence==state.snapshot.sequence&&
        joined.preferences.utc_offset_minutes==separate_prefs.utc_offset_minutes&&writes==scan_writes);
 uint64_t joined_reads=reads-read_start;assert(joined_reads<separate_reads);
 printf("CHOOSER132 combined validated view: separate=%llu combined=%llu PASS\n",(unsigned long long)separate_reads,(unsigned long long)joined_reads);
 assert(ac132_scan(fs,state.snapshot,scan_exclusive,fs)==PO64_OK&&!fs->busy&&writes==scan_writes);
 assert(ac132_scan(fs,state.snapshot,scan_media_fault,fs)==PO64_CORRUPT&&!fs->busy&&!fs->active&&writes==scan_writes);
 close_volume();cold(true);assert(os132_probe(fs,&state)==PO64_OK&&state.ready_count==3);
 puts("AC132 read transaction: final media fault rejects provisional summaries, cold recovery PASS");



 assert(os132_select_probed(fs,&state,2,&display)==PO64_OK&&display.ordinal==2);
 assert(os132_select_probed(fs,&state,3,&display)==PO64_END);
 /* The new administrator changes ordering; re-enumerate stable IDs. */
 for(uint64_t i=0;i<3;i++){struct os132_selection item;assert(os132_select(fs,state.snapshot,i,&item)==PO64_OK);if(item.account.identity.account_id==a.account_id)selection=item;if(item.account.identity.account_id==b.account_id)other=item;}
 assert(selection.account.identity.account_id==a.account_id&&other.account.identity.account_id==b.account_id);
 stale=selection;stale.account.identity.account_id=b.account_id;
 assert(os132_enter_selected(fs,&u,&gate,0,0,&stale,0,first.password,&sid)==PO64_STALE&&sid==99);
 /* The display name is not trusted when authorizing the selected ID. */
 selection.account.name[0]='X';
 assert(os132_enter_selected(fs,&u,&gate,0,0,&selection,0,first.password,&sid)==PO64_OK&&sid!=99&&u.selected_session==sid&&fs->namespace_root==a.profile_id);
 assert(os132_bound_session(fs,&u)==sid);
 fs->namespace_account=b.account_id;assert(!os132_bound_session(fs,&u));fs->namespace_account=a.account_id;
 struct sd64_key denied_path={.parent=1,.length=6,.name="System"};struct po64_row denied_row={0};
 assert(po132_lookup_path(fs,state.snapshot,&denied_path,1,&denied_row)==PO64_DENIED&&!denied_row.entry.target);
 assert(ac132_scan(fs,state.snapshot,scan_exclusive,fs)==PO64_DENIED&&!fs->busy);

 struct record_read denied={.fs=fs};assert(po132_read_record(fs,state.snapshot,&record_row,record_sink,&denied)==PO64_DENIED&&!denied.n);
 struct pr_admission app={PR_NATIVE_USER,0,77,0x10000,0,"Explorer"};uint32_t pid=0,win=0;
 assert(pr_admit(&p,&app,&pid)==PR_OK&&usr_bind(&u,sid,pid,77)==USR_OK);
 assert(ws_open_app(&w,&p,pid,"Explorer",(struct ws_bounds){0,0,320,240},&win)==WS_OK);
 uint64_t seq=0,prior_mount=fs->mount_id;uint32_t locked=0;before=writes;
 assert(os132_leave(&volume,&u,true,&seq,&locked)==PO64_BUSY&&os132_bound_session(fs,&u)==sid&&!seq&&!locked);
 assert(os132_machine_storage_ready(&volume,&u,false)==PO64_OK&&pr_is_live(&p,pid));
 secondary_storage_test(&u);
 assert(os132_machine_ready(&volume,&u)==PO64_BUSY&&os132_machine_retire(&volume,&u)==PO64_BUSY&&os132_bound_session(fs,&u)==sid);
 fs->busy=true;assert(os132_leave(&volume,&u,false,&seq,&locked)==PO64_BUSY&&!seq&&!locked);fs->busy=false;
 assert(os132_leave(&volume,&u,false,&seq,&locked)==PO64_OK&&locked==sid&&!volume.attached&&!fs->active&&!os132_bound_session(fs,&u));
 assert(!usr_visible_windows(&u,0,0)&&pr_is_live(&p,pid)&&writes==before);
 for(unsigned i=0;i<BS_GRANTS;i++)assert(!block.grants[i].token);
 assert(os132_leave(&volume,&u,false,&seq,&locked)==PO64_DENIED);
 open_volume(true);assert(fs->pair.sequence==seq&&fs->mount_id!=prior_mount);
 assert(os132_machine_storage_ready(&volume,&u,false)==PO64_BUSY);
 assert(os132_machine_storage_ready(&volume,&u,true)==PO64_OK&&pr_is_live(&p,pid));
 assert(os132_machine_ready(&volume,&u)==PO64_BUSY&&os132_machine_retire_confirmed(&volume,&u,true)==PO64_BUSY&&volume.attached&&usr_find(&u,sid));
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY&&state.preferences.utc_offset_minutes==60);
 assert(ac132_authenticate(fs,&gate,0,0,&first,&out)==PO64_OK);eq(a,out);
 uint32_t previous_sid=sid;
 assert(os132_select(fs,state.snapshot,selection.ordinal,&selection)==PO64_OK);
 assert(os132_select(fs,state.snapshot,other.ordinal,&other)==PO64_OK);
 assert(os132_enter_selected(fs,&u,&gate,0,0,&other,previous_sid,second.password,&sid)==PO64_DENIED&&sid==previous_sid&&!u.selected_session);
 assert(os132_enter_selected(fs,&u,&gate,0,0,&selection,previous_sid,first.password,&sid)==PO64_OK&&sid==previous_sid&&u.selected_session==sid&&fs->namespace_root==a.profile_id);
 assert(os132_bound_session(fs,&u)==sid);
 assert(os132_probe(fs,&state)==PO64_DENIED&&usr_visible_windows(&u,0,0)==1&&pr_is_live(&p,pid));
 assert(os132_leave(&volume,&u,true,&seq,&locked)==PO64_BUSY);
 assert(pr_transition(&p,pid,77,PR_EXITED)==PR_OK);
 (void)usr_reconcile(&u);assert(pr_reap(&p,pid,77)==PR_OK);
 assert(os132_leave(&volume,&u,true,&seq,&locked)==PO64_OK&&!locked&&!usr_find(&u,sid)&&!volume.attached);
 open_volume(true);assert(os132_probe(fs,&state)==PO64_OK);
 assert(os132_select(fs,state.snapshot,other.ordinal,&other)==PO64_OK&&other.account.identity.account_id==b.account_id);
 uint32_t bob_sid=0;assert(os132_enter_selected(fs,&u,&gate,0,0,&other,0,second.password,&bob_sid)==PO64_OK&&bob_sid!=sid&&fs->namespace_root==b.profile_id);
 assert(!usr_visible_windows(&u,0,0));
 assert(os132_machine_ready(&volume,&u)==PO64_OK);
 uint32_t parked=0;assert(usr_create(&u,a.account_id,&parked)==USR_OK);
 assert(os132_machine_retire(&volume,&u)==PO64_BUSY&&os132_bound_session(fs,&u)==bob_sid);
 assert(os132_machine_ready_confirmed(&volume,&u,true)==PO64_OK&&usr_find(&u,parked));
 struct bs_backend extra={0,2,N,false,true,rd,0,0};uint64_t extra_gen=0;
 assert(bs_attach(&block,&extra,&extra_gen)==BS_OK);
 assert(os132_machine_retire_confirmed(&volume,&u,true)==PO64_DENIED&&os132_bound_session(fs,&u)==bob_sid&&usr_find(&u,parked));
 assert(bs_detach(&block,extra_gen)==BS_OK);
 fs->busy=true;assert(os132_machine_retire_confirmed(&volume,&u,true)==PO64_BUSY&&usr_find(&u,parked));fs->busy=false;
 before=writes;assert(os132_machine_retire_confirmed(&volume,&u,true)==PO64_OK&&!volume.attached&&!fs->active&&!u.selected_session&&!usr_find(&u,bob_sid)&&!usr_find(&u,parked)&&writes==before);
 for(unsigned i=0;i<BS_DEVICES;i++)assert(!block.devices[i].generation);
 for(unsigned i=0;i<BS_GRANTS;i++)assert(!block.grants[i].token);
 cold(true);assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY);
 before=writes;assert(os132_machine_ready(&volume,&u)==PO64_OK&&os132_machine_retire(&volume,&u)==PO64_OK&&!volume.attached&&!fs->active&&writes==before);
 for(unsigned i=0;i<BS_DEVICES;i++)assert(!block.devices[i].generation);
 for(unsigned i=0;i<BS_GRANTS;i++)assert(!block.grants[i].token);
 puts("SESSION132: restart preparation refuses live/parked sessions, extra device and busy I/O; retires active user or chooser; cold profiles preserved PASS");
 puts("SESSION132: administrator creation, ordinary-user refusal, live-owner logout refusal, lock/remount/unlock preserving window and PID, logout/new user PASS");
 puts("OOBE132: boot read-only inspection and retirement, first administrator, real account selection, stale selection refusal, exact locked session, immediate and cold login PASS");fflush(stdout);
 printf("OOBE132: %u write positions in setup transaction\n",cuts);fflush(stdout);
 if(argc==1)return 0;
 unsigned start=argc>2?(unsigned)strtoul(argv[2],0,10):1,end=argc>3?(unsigned)strtoul(argv[3],0,10):cuts;
 assert(start&&start<=end&&end<=cuts);
 unsigned resumed=0, fresh=0, ready=0;
 for(unsigned cut=start;cut<=end;cut++){
  memcpy(durable,baseline,sizeof durable);cold(true);gate=(struct ac132_gate){0};out=(struct ac132_identity){0};
  assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_NEW);writes=0;fail=cut;
  assert(os132_finish(fs,state.snapshot,&gate,0,0,&prefs,&first,&out)!=PO64_OK&&!out.account_id);
  close_volume();cold(true);gate=(struct ac132_gate){0};
  assert(os132_probe(fs,&state)==PO64_OK);
  boot_inspect(state.phase,state.snapshot.sequence);
  assert(os132_probe(fs,&state)==PO64_OK);
  if(state.phase==OS132_RESUME){
   ++resumed;assert(state.has_preferences&&state.pending.identity.role==AC132_ADMIN);
   struct sp132_preferences changed=prefs;changed.utc_offset_minutes=120;before=writes;
   assert(os132_finish(fs,state.snapshot,&gate,0,0,&changed,&first,&out)==PO64_DENIED&&writes==before);
   assert(os132_finish(fs,state.snapshot,&gate,0,0,&prefs,&second,&out)==PO64_DENIED&&writes==before);
   assert(os132_finish(fs,state.snapshot,&gate,1000,0,&prefs,&first,&out)==PO64_OK);
  }else if(state.phase==OS132_NEW){++fresh;assert(os132_finish(fs,state.snapshot,&gate,0,0,&prefs,&first,&out)==PO64_OK);}
  else {++ready;assert(state.phase==OS132_READY);assert(ac132_authenticate(fs,&gate,0,0,&first,&out)==PO64_OK);}
  assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY&&state.has_preferences);
  assert(state.preferences.utc_offset_minutes==60&&out.account_id&&out.profile_id&&out.role==AC132_ADMIN);
  struct ac132_identity verified;assert(ac132_authenticate(fs,&gate,1000,0,&first,&verified)==PO64_OK);eq(out,verified);
  before=writes;assert(os132_finish(fs,state.snapshot,&gate,1000,0,&prefs,&second,&out)==PO64_DENIED&&writes==before);
  close_volume();
 }
 printf("OOBE132: write cuts %u..%u/%u recovered (%u new, %u resume, %u ready) PASS\n",start,end,cuts,fresh,resumed,ready);
 return 0;
}
