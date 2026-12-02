#include <styleos/accounts_132.h>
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

static bool entropy(void *ctx,uint8_t *p,size_t n){(void)ctx;return getrandom(p,n,0)==(ssize_t)n;}
static bool no_entropy(void *ctx,uint8_t *p,size_t n){(void)ctx;(void)p;(void)n;return false;}
static struct ac132_login alice={"Алиса",{(const uint8_t *)"correct horse battery staple",28}};
static struct ac132_login alias={"АЛИСА",{(const uint8_t *)"correct horse battery staple",28}};
static struct ac132_login wrong={"Алиса",{(const uint8_t *)"incorrect",9}};
static struct ac132_login bob={"Bob",{0,0}};
static struct ac132_login eve={"Eve",{0,0}};
static struct ac132_login carol={"Carol",{0,0}};
static struct ac132_login initial={"Первый",{0,0}};
static void eq(struct ac132_identity a,struct ac132_identity b){assert(a.account_id==b.account_id&&a.profile_id==b.profile_id&&a.role==b.role&&a.has_password==b.has_password);}
int main(int argc,char **argv){
 (void)argv;setvbuf(stdout,NULL,_IONBF,0);
 format();struct po64_service *fs=&volume.objects;struct ac132_gate g={0};
 struct ac132_identity a={0},b={0},out={0};
 void *scratch=malloc(AC132_WORK_BYTES);assert(scratch);struct ac132_crypto c={scratch,AC132_WORK_BYTES,entropy,0};
 struct ac132_crypto bad=c;bad.entropy=no_entropy;
 unsigned before=writes;assert(ac132_create(fs,&g,0,&bad,0,&alice,AC132_ADMIN,&a)==PO64_BUSY&&writes==before&&!a.account_id);
 assert(ac132_create(fs,&g,0,&c,0,&alice,AC132_STANDARD,&a)==PO64_DENIED&&writes==before);
 memcpy(baseline,durable,sizeof durable);
 assert(ac132_create(fs,&g,0,&c,0,&alice,AC132_ADMIN,&a)==PO64_OK&&a.account_id&&a.profile_id&&a.has_password&&a.role==AC132_ADMIN);
 assert(ac132_authenticate(fs,&g,0,&c,&alias,&out)==PO64_OK);eq(a,out);
 assert(ac132_authenticate(fs,&g,10,&c,&wrong,&out)==PO64_DENIED);eq(a,out);
 assert(ac132_authenticate(fs,&g,1009,&c,&alias,&out)==PO64_BUSY);
 assert(ac132_authenticate(fs,&g,1010,&c,&wrong,&out)==PO64_DENIED);
 assert(ac132_authenticate(fs,&g,3009,&c,&alias,&out)==PO64_BUSY);
 assert(ac132_authenticate(fs,&g,3010,&c,&alias,&out)==PO64_OK);eq(a,out);
 before=writes;assert(ac132_create(fs,&g,3010,&c,0,&bob,AC132_ADMIN,&b)==PO64_DENIED&&writes==before);
 assert(ac132_create(fs,&g,3010,&c,&alias,&bob,AC132_STANDARD,&b)==PO64_OK&&b.account_id!=a.account_id&&b.profile_id!=a.profile_id&&!b.has_password&&b.role==AC132_STANDARD);
 assert(ac132_authenticate(fs,&g,3010,0,&bob,&out)==PO64_OK);eq(b,out);
 before=writes;assert(ac132_create(fs,&g,3010,&c,&bob,&eve,AC132_ADMIN,&out)==PO64_DENIED&&writes==before);eq(b,out);
 assert(ac132_create(fs,&g,3010,&c,&alias,&alias,AC132_ADMIN,&out)==PO64_DENIED&&writes==before);
 assert(ac132_create(fs,&g,3010,&c,&alias,&carol,AC132_ADMIN,&out)==PO64_OK&&out.role==AC132_ADMIN);
 struct po64_snapshot snapshot;struct ac132_summary summary={0};
 assert(po64_snapshot(fs,&snapshot)==PO64_OK);
 unsigned seen=0;for(uint64_t i=0;;i++){
  enum po64_status rc=ac132_list(fs,snapshot,i,&summary);if(rc==PO64_END)break;
  assert(rc==PO64_OK&&summary.ready&&summary.identity.account_id&&summary.identity.profile_id);
  if(summary.identity.account_id==a.account_id){assert(!strcmp(summary.name,"Алиса"));seen|=1;}
  if(summary.identity.account_id==b.account_id){assert(!strcmp(summary.name,"Bob"));seen|=2;}
  if(summary.identity.account_id==out.account_id){assert(!strcmp(summary.name,"Carol"));seen|=4;}
 }
 assert(seen==7);uint64_t carol_id=out.account_id;
 before=writes;
 assert(ac132_change_role(fs,&g,3010,&c,&bob,"Bob",b.account_id,AC132_ADMIN)==PO64_DENIED&&writes==before);
 assert(ac132_change_role(fs,&g,3010,&c,&alias,"Carol",b.account_id,AC132_STANDARD)==PO64_STALE&&writes==before);
 assert(ac132_change_role(fs,&g,3010,&c,&alias,"Carol",carol_id,AC132_STANDARD)==PO64_OK);
 assert(ac132_list(fs,snapshot,0,&summary)==PO64_STALE);
 before=writes;assert(ac132_change_role(fs,&g,3010,&c,&alias,"Алиса",a.account_id,AC132_STANDARD)==PO64_DENIED&&writes==before);
 assert(ac132_change_role(fs,&g,3010,&c,&alias,"Bob",b.account_id,AC132_ADMIN)==PO64_OK);b.role=AC132_ADMIN;
 assert(ac132_change_role(fs,&g,3010,&c,&bob,"Алиса",a.account_id,AC132_STANDARD)==PO64_OK);a.role=AC132_STANDARD;
 struct ac132_login new_alice={"Алиса",{(const uint8_t *)"new password",12}};
 before=writes;assert(ac132_change_password(fs,&g,3010,&bad,&alias,new_alice.password)==PO64_BUSY&&writes==before);
 assert(ac132_change_password(fs,&g,3010,&c,&alias,new_alice.password)==PO64_OK);
 assert(ac132_authenticate(fs,&g,3010,&c,&alias,&out)==PO64_DENIED);
 assert(ac132_authenticate(fs,&g,4010,&c,&new_alice,&out)==PO64_OK);eq(a,out);
 assert(ac132_change_password(fs,&g,4010,&c,&new_alice,alice.password)==PO64_OK);
 assert(ac132_change_password(fs,&g,4010,0,&bob,(struct ac132_secret){0})==PO64_OK);
 puts("AC132 listing, stale receipt, password rotation, admin promotion and last-admin protection PASS");
 close_volume();cold(false);g=(struct ac132_gate){0};
 assert(ac132_authenticate(fs,&g,0,&c,&alice,&out)==PO64_OK);eq(a,out);
 assert(ac132_authenticate(fs,&g,0,0,&bob,&out)==PO64_OK);eq(b,out);
 assert(ac132_create(fs,&g,0,&c,&alias,&eve,AC132_STANDARD,&out)==PO64_DENIED);
 free(scratch);close_volume();
 puts("AC132 Argon2id, real entropy, case-folded login, throttling, admin/user, distinct durable profiles PASS");
 if(argc==1)return 0;
 memcpy(durable,baseline,sizeof durable);cold(true);g=(struct ac132_gate){0};writes=0;
 assert(ac132_create(fs,&g,0,0,0,&initial,AC132_ADMIN,&out)==PO64_OK);unsigned cuts=writes;struct ac132_identity expected=out;close_volume();
 for(unsigned cut=1;cut<=cuts;cut++){
  memcpy(durable,baseline,sizeof durable);cold(true);g=(struct ac132_gate){0};writes=0;fail=cut;out=(struct ac132_identity){0};
  assert(ac132_create(fs,&g,0,0,0,&initial,AC132_ADMIN,&out)!=PO64_OK&&!out.account_id);
  close_volume();cold(true);g=(struct ac132_gate){0};out=(struct ac132_identity){0};
  enum po64_status rc=ac132_authenticate(fs,&g,0,0,&initial,&out);
  if(rc==PO64_OK){eq(expected,out);}
  else {
   assert(rc==PO64_DENIED&&!out.account_id);
   rc=ac132_resume(fs,&g,1000,0,&initial,&out);
   if(rc==PO64_DENIED){assert(ac132_create(fs,&g,3000,0,0,&initial,AC132_ADMIN,&out)==PO64_OK);}
   else assert(rc==PO64_OK);
   assert(out.account_id&&out.profile_id&&out.role==AC132_ADMIN);
   struct ac132_identity recovered=out;assert(ac132_authenticate(fs,&g,3000,0,&initial,&out)==PO64_OK);eq(recovered,out);
  }
  assert(ac132_create(fs,&g,3000,0,0,&bob,AC132_ADMIN,&out)==PO64_DENIED);
  close_volume();
 }
 printf("AC132 first-account/profile creation %u sector-write cuts, explicit recovery PASS\n",cuts);
 return 0;
}
