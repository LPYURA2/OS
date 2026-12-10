/* Real StyleFS instances on independent memory-backed devices. Host only. */
#include <styleos/physical_memory_132.h>
#include <styleos/explorer_contexts_133.h>
#include <styleos/explorer_v1.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum { COUNT=11,D=2+16*4,I=2+16*4,F=64,N=2+D+I+F };
struct disk {uint8_t sectors[N][512];unsigned reads,writes,flushes;};
static struct disk disks[COUNT];
static struct pv64_volume volumes[COUNT];
static struct pp64_stream_workspace work[COUNT];
static struct dc64_node nodes[COUNT][32];
static struct sfs64_run runs[COUNT][32],previous[COUNT][32];
static struct bs_service block;
static struct ex112_queue queue;
static struct pm132 pool;
static struct pm132_table_store tables[4];
static _Alignas(4096) uint8_t memory[16*4096];
static struct pm132_page ledger[16];
static struct pm132_region region={0x100000,16,memory,ledger,sizeof ledger};
static uint64_t generations[COUNT];
static bool read_sector(void *ctx,uint64_t lba,uint8_t *p){struct disk *d=ctx;if(lba>=N)return false;memcpy(p,d->sectors[lba],512);++d->reads;return true;}
static bool write_sector(void *ctx,uint64_t lba,const uint8_t *p){struct disk *d=ctx;if(lba>=N)return false;memcpy(d->sectors[lba],p,512);++d->writes;return true;}
static bool flush(void *ctx){++((struct disk*)ctx)->flushes;return true;}
static void *allocate(void *ctx,size_t n){return pm132_table_allocate(ctx,n);}
static void release(void *ctx,void *p,size_t n){assert(pm132_table_release(ctx,p,n));}
static bool resize(void *ctx,void *p,size_t a,size_t b){return pm132_table_resize(ctx,p,a,b);}
static struct bs_allocator allocator(unsigned i){return (struct bs_allocator){&tables[i],allocate,release,resize};}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){memset(p,*(uint8_t*)ctx,n);assert(at+n<=513);return true;}
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)assert(p[i]==*(uint8_t*)ctx);assert(at+n<=513);return true;}
static void mount(unsigned i){
 struct bs_backend backend={&disks[i],i+1,N,true,false,read_sector,write_sector,flush};
 uint64_t owner=100+i;struct pp64_layout l={.owner=owner,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_attach(&block,&backend,&generations[i])==BS_OK);
 assert(bs_grant_range(&block,generations[i],owner,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&block,generations[i],owner,2,D,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&block,generations[i],owner,2+D,I,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&block,generations[i],owner,2+D+I,F,3,&l.data)==BS_OK);
 assert(dc64_provision(&block,owner,l.dir,D)==DC64_OK);
 assert(ir64_provision(&block,owner,l.inode,I,F,1)==IP64_OK);
 struct pp64_pair result;
 assert(pp64_provision_ids(&block,&l,&work[i].pair,nodes[i],32,runs[i],32,&result)==PP64_OK);
 assert(bs_revoke_owner(&block,owner)==BS_OK);
 struct pv64_geometry g={0,N,D,I,1};
 assert(pv64_mount(&volumes[i],&block,generations[i],owner,&g,true,&work[i],nodes[i],32,runs[i],previous[i],32)==PO64_OK);
 struct po64_snapshot snap;struct po64_row row;uint8_t data=(uint8_t)i;
 struct sd64_key key={.parent=1,.length=1,.name="a"};
 assert(po64_snapshot(&volumes[i].objects,&snap)==PO64_OK);
 assert(po64_create_file(&volumes[i].objects,snap,&key,513,source,&data,&row)==PO64_OK&&row.entry.target==2);
}
/* Multiple independent stable queues, including two clients of one volume.
 * These are real host scopes, not additional installed Explorer instances. */
static void catalog_release(void *ctx,void *p,size_t n){assert(ex133_catalog_release_exact(ctx,p,n));}
static void context_cases(struct usr_runtime *users,struct pr_table *processes,uint32_t sid,uint32_t other,uint32_t pid){
 enum { PAGES=3*EX133_CONTEXT_PAGES };
 static _Alignas(4096) uint8_t backing[PAGES*BOOT_MEMORY_PAGE];
 static struct pm132_page marks[PAGES];static struct pm132 context_pool;
 static struct pm132_region context_region={0x200000,PAGES,backing,marks,sizeof marks};
 const uint32_t owner=0x13300001;struct pm132_lease leases[3]={{0}};
 assert(pm132_init(&context_pool,&context_region,1));
 struct ex133_context_storage *b=ex133_context_storage_acquire(&context_pool,owner,&leases[0]);
 struct ex133_context_storage *c=ex133_context_storage_acquire(&context_pool,owner,&leases[1]);
 struct ex133_context_storage *spare=ex133_context_storage_acquire(&context_pool,owner,&leases[2]);
 assert(b&&c&&spare&&b!=c&&c!=spare&&pm132_owner_matches(&context_pool,owner,leases,3));
 struct pm132_lease denied={0},old=leases[2];
 assert(!ex133_context_storage_acquire(&context_pool,owner,&denied)&&!denied.generation);
 assert(!ex133_context_storage_release(&context_pool,owner+1,&leases[2]));
 assert(ex133_context_storage_release(&context_pool,owner,&leases[2]));
 assert(ex133_context_storage_acquire(&context_pool,owner,&leases[2])==spare&&leases[2].generation!=old.generation);
 assert(!ex133_context_storage_release(&context_pool,owner,&old));
 assert(ex133_context_storage_release(&context_pool,owner,&leases[2]));
 struct ex133_context_bank catalog_bank={0};
 assert(ex133_bank_start(&catalog_bank,&context_pool,owner+1,owner+2,0));
 assert(ex133_catalog_bind(b,&catalog_bank,ex133_catalog_allocate,catalog_release,ex133_catalog_resize));
 assert(ex133_catalog_bind(c,&catalog_bank,ex133_catalog_allocate,catalog_release,ex133_catalog_resize));
 struct ex112_queue *peer=&b->queue,*independent=&c->queue;
 struct ex133_context a={0},duplicate={0};struct ex133_contexts contexts={0};
 struct pr_admission spec={PR_NATIVE_USER,0,17,69632,4096,"Explorer peer"};uint32_t p2,p3;
 assert(pr_admit(processes,&spec,&p2)==PR_OK&&usr_bind(users,sid,p2,17)==USR_OK);
 spec.scheduler_handle=18;spec.page_root=73728;
 assert(pr_admit(processes,&spec,&p3)==PR_OK&&usr_bind(users,sid,p3,18)==USR_OK);
 assert(ex111_open(&peer->scope,&volumes[10].objects,users,p2,17,69632,1)==PO64_OK);
 assert(ex117_bind_volume(peer,&volumes[10],0)==PO64_OK);
 assert(ex111_open(&independent->scope,&volumes[0].objects,users,p3,18,73728,1)==PO64_OK);
 assert(ex117_bind_volume(independent,&volumes[0],0)==PO64_OK);
 /* OOM on the first growth must leave the existing inline catalog intact. */
 struct pm132_stats free_stats;assert(pm132_stats(&context_pool,&free_stats)&&free_stats.largest_run==free_stats.free);
 struct pm132_lease catalog_hog={0};assert(pm132_acquire(&context_pool,owner+3,(uint32_t)free_stats.free,&catalog_hog));
 for(unsigned i=0;i<EX115_VOLUME_MAX-1;i++)assert(ex131_admit_volume(peer,&volumes[i],0,1,true)==PO64_OK);
 assert(ex131_admit_volume(peer,&volumes[EX115_VOLUME_MAX-1],0,1,true)==PO64_FULL&&peer->volume_count==EX115_VOLUME_MAX&&!peer->volume_heap);
 assert(pm132_release(&context_pool,owner+3,catalog_hog));
 for(unsigned i=0;i<COUNT;i++)if(i!=9){
  if(i!=10&&i>=EX115_VOLUME_MAX-1)assert(ex131_admit_volume(peer,&volumes[i],0,1,true)==PO64_OK);
  if(i!=0)assert(ex131_admit_volume(independent,&volumes[i],0,1,true)==PO64_OK);
 }
 assert(peer->volume_count==COUNT-1&&independent->volume_count==COUNT-1&&peer->volume_heap&&independent->volume_heap&&peer->volume_heap!=independent->volume_heap);
 assert(ex133_context_bank_audit(&catalog_bank));
 size_t peer_bytes=peer->volume_capacity*sizeof *peer->volume_heap;
 assert(!ex133_catalog_release_exact(&c->catalog,peer->volume_heap,peer_bytes));
 assert(!ex133_catalog_release_exact(&b->catalog,peer->volume_heap,peer_bytes-1));
 assert(!ex133_catalog_resize(&c->catalog,peer->volume_heap,peer_bytes,peer_bytes+1));
 assert(ex133_context_bank_audit(&catalog_bank));
 assert(ex133_context_attach(&contexts,&a,&queue)&&ex133_context_attach(&contexts,&b->node,peer)&&ex133_context_attach(&contexts,&c->node,independent));
 assert(!ex133_context_storage_release(&context_pool,owner,&leases[0])&&!ex133_context_storage_release(&context_pool,owner,&leases[1]));
 assert(!ex133_context_attach(&contexts,&duplicate,&queue)&&!ex133_context_detach(&contexts,&a));
 assert(ex133_context_find(&contexts,pid,16,65536)==&queue);
 assert(ex133_context_find(&contexts,p2,17,69632)==peer);
 assert(ex133_context_find(&contexts,p3,18,73728)==independent);
 assert(!ex133_context_find(&contexts,p2,16,65536)&&!ex133_context_find(&contexts,pid,17,69632));
 uint8_t request[EX140_REQUEST_BYTES],row[EX112_WIRE_BYTES],whole[EX151_PACKET_BYTES];
 struct sty_ex_receipt at={queue.scope.snapshot.mount,queue.scope.snapshot.sequence,queue.scope.current};
 uint64_t id1,id2,id3;
 assert(sty_ex_verify_encode(request,sizeof request,at,0,2,1));
 assert(ex140_submit_preview(&queue,pid,16,65536,request,sizeof request,&id1)==PO64_OK);
 assert(ex133_context_pump(&contexts,false)&&queue.preview_reader.active&&volumes[10].objects.reader==&queue.preview_reader);
 assert(ex133_context_has_cursor(&contexts)&&!ex133_context_detach(&contexts,&a));
 assert(ex112_submit(peer,p2,17,69632,1,0,&id2)==PO64_OK);
 assert(ex112_submit(independent,p3,18,73728,1,0,&id3)==PO64_OK);
 assert(ex133_context_pump(&contexts,false)&&independent->state==2&&peer->state==1&&queue.preview_reader.active);
 assert(ex112_take(independent,p3,18,73728,id3,row,sizeof row)==PO64_OK);
 assert(!ex133_context_pump(&contexts,false));
 assert(ex133_context_pump(&contexts,true)&&!queue.preview_reader.active&&!volumes[10].objects.busy);
 assert(ex112_take(&queue,p2,17,69632,id1,whole,sizeof whole)==PO64_DENIED);
 assert(ex112_take(&queue,pid,16,65536,id1,whole,sizeof whole)==PO64_OK);
 struct sty_ex_snapshot summary={0};assert(sty_ex_snapshot_decode(whole,sizeof whole,&summary)&&summary.total==513&&summary.count==513);
 for(unsigned i=0;i<summary.count;i++)assert(whole[40+i]==10);
 assert(ex133_context_pump(&contexts,false)&&peer->state==2);
 assert(ex112_take(peer,p2,17,69632,id2,row,sizeof row)==PO64_OK);
 assert(ex140_submit_preview(&queue,pid,16,65536,request,sizeof request,&id1)==PO64_OK&&ex133_context_pump(&contexts,false)&&queue.preview_reader.active);
 assert(usr_select(users,other)==USR_OK&&!ex133_context_find(&contexts,pid,16,65536)&&!ex133_context_find(&contexts,p2,17,69632));
 assert(ex133_context_pump(&contexts,true)&&!queue.preview_reader.active&&!volumes[10].objects.busy);
 ex133_context_reconcile(&contexts,users);assert(peer->scope.active&&independent->scope.active);
 assert(usr_select(users,sid)==USR_OK);
 assert(ex112_take(&queue,pid,16,65536,id1,whole,sizeof whole)==PO64_DENIED);
 assert(pr_transition(processes,p2,17,PR_EXITED)==PR_OK);
 ex133_context_reconcile(&contexts,users);
 assert(!peer->scope.active&&independent->scope.active&&ex133_context_any_scope(&contexts));
 assert(!peer->volume_heap&&independent->volume_heap&&independent->volume_count==COUNT-1&&ex133_context_bank_audit(&catalog_bank));
 ex112_discard(independent);
 assert(!catalog_bank.capacity&&!catalog_bank.leases&&ex133_context_bank_audit(&catalog_bank));
 puts("Explorer catalog133: two independently growing catalogs, exact owner/size release and independent retirement PASS");
 assert(ex133_context_detach(&contexts,&b->node)&&ex133_context_detach(&contexts,&c->node)&&contexts.head==&a);
 assert(ex133_context_find(&contexts,pid,16,65536)==&queue&&!ex133_context_find(&contexts,p3,18,73728));
 assert(ex133_context_storage_release(&context_pool,owner,&leases[0])&&ex133_context_storage_release(&context_pool,owner,&leases[1]));
 struct pm132_stats context_stats;assert(pm132_stats(&context_pool,&context_stats)&&!context_stats.used&&pm132_owner_matches(&context_pool,owner,leases,3));
 for(size_t i=0;i<sizeof backing;i++)assert(!backing[i]);
 puts("Explorer context storage133: independent leases, physical exhaustion, stale receipt refusal and full scrub PASS");
 puts("Explorer contexts133: exact routing, independent queues, stable reader, busy mount isolation, session cancellation and retirement PASS");
}
/* The receipt table shares the pool but may grow without moving queues. */
static void context_bank_cases(void){
 enum { N=6, PAGES=N*EX133_CONTEXT_PAGES+1 };
 static _Alignas(4096) uint8_t backing[PAGES*BOOT_MEMORY_PAGE];
 static struct pm132_page marks[PAGES];static struct pm132 pool;
 static struct pm132_region region={0x400000,PAGES,backing,marks,sizeof marks};
 struct ex133_context_bank bank={0};struct pm132_lease ls[N]={{0}};
 struct ex133_context_storage *ptr[N];const uint32_t owner=0x13301001,meta=0x13301002;
 assert(pm132_init(&pool,&region,1)&&ex133_context_bank_start(&bank,&pool,owner,meta));
 assert(ex133_context_bank_audit(&bank));
 for(size_t i=0;i<N;i++){
  ptr[i]=ex133_context_bank_acquire(&bank,&ls[i]);assert(ptr[i]&&ex133_context_bank_audit(&bank));
  ptr[i]->queue.serial=i+1;
  for(size_t j=0;j<=i;j++)assert(ex133_context_storage_at(&pool,owner,ls[j])==ptr[j]&&ptr[j]->queue.serial==j+1);
 }
 assert(bank.capacity>=N);struct pm132_lease rejected={0};
 assert(!ex133_context_bank_acquire(&bank,&rejected)&&!rejected.generation&&ex133_context_bank_audit(&bank));
 struct pm132_lease wrong=ls[0];wrong.owner=meta;
 assert(!ex133_context_bank_release(&bank,&wrong));
 struct ex133_contexts contexts={0};assert(ex133_context_attach(&contexts,&ptr[0]->node,&ptr[0]->queue));
 assert(!ex133_context_bank_release(&bank,&ls[0])&&ex133_context_detach(&contexts,&ptr[0]->node));
 struct pm132_lease stale=ls[0];assert(ex133_context_bank_release(&bank,&ls[0]));
 assert(ex133_context_bank_acquire(&bank,&ls[0])==ptr[0]&&ls[0].generation!=stale.generation&&!ptr[0]->queue.serial);
 assert(!ex133_context_bank_release(&bank,&stale));
 for(size_t i=0;i<N;i++)assert(ex133_context_bank_release(&bank,&ls[i]));
 struct pm132_stats stats;assert(!bank.capacity&&!bank.leases&&ex133_context_bank_audit(&bank)&&pm132_stats(&pool,&stats)&&!stats.used);
 for(size_t i=0;i<sizeof backing;i++)assert(!backing[i]);
 puts("Explorer context bank133: dynamic receipts, stable addresses, physical exhaustion and complete scrub PASS");
}
static void test_exhaustion(void){
 /* Exhaust the available physical pool. Expansion must fail atomically,
  * leave the old receipt valid and never publish a new token/generation. */
 struct bs_service b={0};
 struct bs_backend be={&disks[0],1,N,false,false,read_sector,0,0};
 uint64_t gen[4],tokens[16],sentinel=1234;
 assert(bs_set_allocators(&b,allocator(0),allocator(1))==BS_OK);
 for(unsigned i=0;i<4;i++){be.identity=i+1;assert(bs_attach(&b,&be,&gen[i])==BS_OK);}
 for(unsigned i=0;i<16;i++)assert(bs_grant_range(&b,gen[0],i+1,0,1,BS_READ,&tokens[i])==BS_OK);
 struct pm132_lease hog;assert(pm132_acquire(&pool,99,16,&hog));
 be.identity=5;assert(bs_attach(&b,&be,&sentinel)==BS_FULL&&sentinel==1234);
 assert(bs_grant_range(&b,gen[0],17,0,1,BS_READ,&sentinel)==BS_FULL&&sentinel==1234);
 uint8_t sector[512];assert(bs_read_sector(&b,1,tokens[0],0,sector)==BS_OK);
 assert(!b.device_heap&&!b.grant_heap&&b.serial==20);
 assert(pm132_release(&pool,99,hog));
 for(unsigned i=0;i<4;i++)assert(bs_detach(&b,gen[i])==BS_OK);
 puts("BS132 exhaustion: atomic refusal, surviving token and original index PASS");
}
int main(void){
 assert(pm132_init(&pool,&region,1));
 for(unsigned i=0;i<4;i++)assert(pm132_table_start_shared(&tables[i],&pool,0x13270002u+i));
 test_exhaustion();
 assert(bs_set_allocators(&block,allocator(0),allocator(1))==BS_OK);
 /* The session table occupies the same pool while storage tables grow. */
 void *session=pm132_table_allocate(&tables[3],4096);assert(session);memset(session,0x6a,4096);
 for(unsigned i=0;i<COUNT;i++)mount(i);
 assert(bs_device_capacity(&block)>=COUNT&&bs_grant_capacity(&block)>=COUNT*4);
 assert(block.device_heap&&block.grant_heap&&!bs_external(&block,block.device_heap,sizeof *block.device_heap));
 unsigned grants=0;for(unsigned i=0;i<bs_grant_capacity(&block);i++)if(bs_grant_at(&block,i)->token)++grants;
 assert(grants==COUNT*4);
 /* Ensure read/write range overlap is still denied beyond bootstrap slots. */
 uint64_t bad=1234;assert(bs_grant_range(&block,generations[10],1000,0,1,BS_READ,&bad)==BS_DENIED&&bad==1234);
 for(unsigned i=0;i<COUNT;i++){
  struct po64_service *fs=&volumes[i].objects;struct po64_snapshot snap;struct po64_row row;uint64_t token;
  struct sd64_key key={.parent=1,.length=1,.name="a"};uint8_t value=(uint8_t)i;
  assert(po64_snapshot(fs,&snap)==PO64_OK&&po159_lookup(fs,snap,&key,&row)==PO64_OK&&row.bytes==513);
  assert(po64_grant(fs,200,&key,2,1,&token)==PO64_OK&&po64_read(fs,200,token,sink,&value)==PO64_OK);
  assert(po64_revoke(fs,200,token)==PO64_OK);
 }
 struct pv64_volume *list[COUNT];for(unsigned i=0;i<COUNT;i++)list[i]=&volumes[i];
 struct ex115_volume_info info;assert(ex115_volume_at(&block,list,COUNT,10,&info)==PO64_OK&&info.device_generation==generations[10]);
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime users;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);
 uint32_t sid,other,pid;assert(usr_create(&users,123,&sid)==USR_OK&&usr_create(&users,456,&other)==USR_OK&&usr_select(&users,sid)==USR_OK);
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 assert(pr_admit(&processes,&spec,&pid)==PR_OK&&usr_bind(&users,sid,pid,16)==USR_OK);
 assert(ex132_set_volume_allocator(&queue,allocator(2))==PO64_OK);
 assert(ex111_open(&queue.scope,&volumes[0].objects,&users,pid,16,65536,1)==PO64_OK);
 assert(ex117_bind_volume(&queue,&volumes[0],0)==PO64_OK);
 for(unsigned i=1;i<COUNT;i++)assert(ex131_admit_volume(&queue,&volumes[i],0,1,true)==PO64_OK);
 assert(queue.volume_count==COUNT&&queue.volume_heap);
 uint64_t id;uint8_t wire[EX117_VOLUME_BYTES];unsigned count=0;
 assert(ex112_submit(&queue,pid,16,65536,4,STY_EXPLORER_VOLUME_COUNT,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,wire,sizeof wire)==PO64_OK&&sty_explorer_volume_count(wire,sizeof wire,&count)&&count==COUNT);
 for(unsigned i=0;i<COUNT;i++){
  struct sty_explorer_volume v;
  assert(ex112_submit(&queue,pid,16,65536,4,i,&id)==PO64_OK&&ex112_pump(&queue));
  assert(ex112_take(&queue,pid,16,65536,id,wire,sizeof wire)==PO64_OK&&sty_explorer_volume_decode(wire,sizeof wire,&v)&&v.slots==COUNT&&v.slot==i&&v.mount==volumes[i].objects.mount_id);
 }
 uint8_t select[8];sty_ex_put64(select,volumes[10].objects.mount_id);
 assert(ex156_submit_select(&queue,pid,16,65536,10,select,sizeof select,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,wire,EX120_RECEIPT_BYTES)==PO64_OK&&queue.scope.fs==&volumes[10].objects);
 assert(usr_select(&users,other)==USR_OK&&ex112_submit(&queue,pid,16,65536,4,STY_EXPLORER_VOLUME_COUNT,&id)==PO64_DENIED);
 assert(usr_select(&users,sid)==USR_OK);
 uint64_t stale=generations[9];assert(bs_detach(&block,stale)==BS_OK);
 assert(ex112_submit(&queue,pid,16,65536,4,9,&id)==PO64_OK&&ex112_pump(&queue));
 assert(ex112_take(&queue,pid,16,65536,id,wire,sizeof wire)==PO64_STALE);
 assert(queue.scope.fs==&volumes[10].objects);
 context_cases(&users,&processes,sid,other,pid);
 context_bank_cases();
 ex112_discard(&queue);assert(!queue.volume_count&&!queue.volume_heap&&pm132_table_matches(&tables[2],0,0));
 for(unsigned i=0;i<COUNT;i++){assert(pv64_close(&volumes[i])==PO64_OK);if(i!=9)assert(bs_detach(&block,generations[i])==BS_OK);}
 assert(!block.device_heap&&!block.grant_heap&&pm132_table_matches(&tables[0],0,0)&&pm132_table_matches(&tables[1],0,0));
 for(size_t i=0;i<4096;i++)assert(((uint8_t*)session)[i]==0x6a);
 assert(pm132_table_release(&tables[3],session,4096));struct pm132_stats stats;assert(pm132_stats(&pool,&stats)&&!stats.used);
 for(size_t i=0;i<sizeof memory;i++)assert(!memory[i]);
 printf("STORAGE132: %u independent mounted StyleFS volumes, %u live grants, catalog paging, owner isolation, exact stale refusal, bytes and full reclaim PASS\n",COUNT,COUNT*4);
 return 0;
}
