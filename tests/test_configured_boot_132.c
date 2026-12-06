/* Only a disposable, freshly installed regular image from the test driver.
 * Reuse the production filesystem/image helpers; never a physical drive. */
#define main installed_stylefs_image_main
#include "../tools/installed_stylefs_image.c"
#undef main
#include <styleos/initial_setup_132.h>
#include <assert.h>
static struct pv64_volume volume;
static struct usr_runtime users;
static struct pr_table processes;
static struct ws_service windows;
static uint64_t generation;
static const struct ac132_login account[]={ {"Тест A",{0,0}}, {"Тест B",{0,0}} };
static struct ac132_identity identity[2];
static void mount_fixture(struct image *part,const struct pv64_geometry *g){
 struct bs_backend be={part,1,part->sectors,true,false,read_sector,write_sector,flush};
 assert(bs_attach(&block,&be,&generation)==BS_OK);
 assert(pv64_mount(&volume,&block,generation,7,g,true,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,HOST_PREVIOUS,HOST_RUN_CAP)==PO64_OK);
}
static void unmount_fixture(void){assert(pv64_close(&volume)==PO64_OK&&bs_detach(&block,generation)==BS_OK);}
int main(int argc,char **argv){
 assert(argc==3);char *end=0;long fd=strtol(argv[1],&end,10);struct stat st;
 assert(!*end&&fd>=0&&fd<=INT32_MAX&&!fstat((int)fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&!(st.st_size%512));
 struct image disk={(int)fd,0,(uint64_t)st.st_size/512};
 uint8_t public_key[32],extra;int keyfd=open(argv[2],O_RDONLY|O_CLOEXEC);
 assert(keyfd>=0&&read(keyfd,public_key,32)==32&&read(keyfd,&extra,1)==0&&!close(keyfd));
 struct installed_pool_disk pool;struct pv64_geometry g;bool redundant=false;
 assert(installed_pool_open(read_sector,&disk,disk.sectors,&pool)&&pool.redundant&&
        installed_volume_open(read_sector,&disk,&pool.part[IP130_POOL],&g,&redundant)&&redundant&&host_scratch(&g));
 struct image part={disk.fd,pool.part[IP130_POOL].first,pool.part[IP130_POOL].sectors};
 struct pc130_control control;struct iu_io io={&disk,read_sector,write_sector,flush};
 assert(pc130_open(&control,&io,disk.sectors,false)&&control.hold.state.phase==UR130_FREE);
 mount_fixture(&part,&g);struct po64_service *fs=&volume.objects;
 struct po64_row system;struct im_manifest manifest;struct po64_snapshot snapshot;
 assert(pg130_selected(fs,public_key,&system,&manifest,&snapshot));
 struct os132_state state;struct ac132_gate gate={0};
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_NEW&&!state.has_preferences);
 const struct sp132_preferences prefs={SP132_RU,SP132_EN,{'D','E'},0};
 assert(os132_finish(fs,state.snapshot,&gate,0,NULL,&prefs,&account[0],&identity[0])==PO64_OK);
 assert(ac132_create(fs,&gate,0,NULL,&account[0],&account[1],AC132_STANDARD,&identity[1])==PO64_OK);
 assert(identity[0].profile_id!=identity[1].profile_id);
 assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY);
 uint64_t sequence=state.snapshot.sequence;unmount_fixture();
 uint8_t *loaded=NULL;size_t bytes=0;struct im_manifest selected_manifest;struct pg130_selection selected;
 assert(pg130_load(&pool_workspace,&control,public_key,64u*1024u*1024u,pool_alloc,pool_free,NULL,&loaded,&bytes,&selected_manifest,&selected));
 free(loaded);assert(selected.sequence==sequence&&selected.object==system.entry.target&&selected.revision==system.revision&&
     selected_manifest.build==manifest.build&&!memcmp(selected_manifest.digest,manifest.digest,sizeof manifest.digest));
 struct pg130_boot_context context;
 assert(pg130_context_make(&control,disk.sectors,1,public_key,&selected_manifest,&selected,&context)&&
        pg130_context_match(&pool_workspace,&control,disk.sectors,&context));
 /* Diagnostic distinctions preserve the exact previous denial contract.
  * Deliberately use a wrong sequence, identity and signed build; no write
  * or retained volume is permitted on any refusal. */
 assert(pg130_running_match_detail(&pool_workspace,&control,disk.sectors,&context,sequence)==PG130_MATCH_OK);
 struct pg130_boot_context bad=context;bad.disk_id[0]^=1;
 assert(pg130_running_match_detail(&pool_workspace,&control,disk.sectors,&bad,sequence)==PG130_MATCH_CONTEXT);
 assert(pg130_running_match_detail(&pool_workspace,&control,disk.sectors,&context,sequence+1)==PG130_MATCH_GENERATION);
 bad=context;bad.build++;
 assert(pg130_running_match_detail(&pool_workspace,&control,disk.sectors,&bad,sequence)==PG130_MATCH_GENERATION);
 bad=context;bad.public_key[0]^=1;
 assert(pg130_running_match_detail(&pool_workspace,&control,disk.sectors,&bad,sequence)==PG130_MATCH_AUTHENTICATE);
 assert(!pool_workspace.volume.attached&&!pool_workspace.volume.objects.active&&
        pg130_context_match(&pool_workspace,&control,disk.sectors,&context));
 puts("CONFIGURED132 cold match diagnosis PASS: identity, sequence, build, key, retired volume");
 for(unsigned i=0;i<2;i++){
  struct bs_backend be={&part,1,part.sectors,true,false,read_sector,write_sector,flush};
  assert(bs_attach(&block,&be,&generation)==BS_OK);enum os132_phase phase=0;
  assert(os132_boot_inspect(&volume,&block,generation,7,&g,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,HOST_RUN_CAP,sequence,&phase)==PO64_OK&&phase==OS132_READY);
  assert(!volume.attached&&!volume.objects.active);
  assert(pv64_mount(&volume,&block,generation,7,&g,true,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,HOST_PREVIOUS,HOST_RUN_CAP)==PO64_OK);
  assert(os132_probe(fs,&state)==PO64_OK&&state.phase==OS132_READY&&state.snapshot.sequence==sequence);
  struct os132_selection pick;
  assert(os132_select(fs,state.snapshot,i,&pick)==PO64_OK&&pick.account.identity.account_id==identity[i].account_id);
  assert(!pick.account.identity.has_password);
  if(!i){pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK);}
  gate=(struct ac132_gate){0};uint32_t sid=0;
  assert(!os132_bound_session(fs,&users));
  assert(os132_enter_selected(fs,&users,&gate,0,NULL,&pick,0,(struct ac132_secret){0,0},&sid)==PO64_OK&&sid&&os132_bound_session(fs,&users)==sid);
  assert(fs->namespace_root==identity[i].profile_id&&fs->namespace_account==identity[i].account_id&&fs->pair.sequence==sequence);
  struct po64_snapshot snap;struct po64_row rows[PO64_PAGE_MAX];size_t count=0;
  assert(po64_snapshot(fs,&snap)==PO64_OK&&po64_children(fs,snap,fs->namespace_root,0,rows,PO64_PAGE_MAX,&count)==PO64_OK&&count==7);
  assert(po64_children(fs,snap,2,0,rows,PO64_PAGE_MAX,&count)==PO64_DENIED);
  assert(po64_children(fs,snap,identity[1-i].profile_id,0,rows,PO64_PAGE_MAX,&count)==PO64_DENIED);
  assert(usr_lock(&users)==USR_OK&&!os132_bound_session(fs,&users));unmount_fixture();
 }
 assert(pg130_context_match(&pool_workspace,&control,disk.sectors,&context));
 printf("CONFIGURED132: signed build=%llu, sequence=%llu, two durable accounts, exact profile handoff, no writes on login PASS\n",
   (unsigned long long)manifest.build,(unsigned long long)sequence);
 return 0;
}
