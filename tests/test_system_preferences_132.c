#include <styleos/system_preferences_132.h>
#include <styleos/stylefs_paged_volume64.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {D=130,I=130,F=300,N=2+D+I+F};
static uint8_t disk[N][512],durable[N][512],baseline[N][512];
static struct bs_service block;
static struct pv64_volume volume;
static struct pp64_stream_workspace work;
static struct dc64_node nodes[128];
static struct sfs64_run runs[128],previous[128];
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
 assert(pv64_mount(&volume,&block,gen,8,&g,writable,&work,nodes,128,runs,writable?previous:0,128)==PO64_OK);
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
 assert(pp64_provision_ids(&block,&l,&work.pair,nodes,128,runs,128,&result)==PP64_OK);
 assert(bs_revoke_owner(&block,7)==BS_OK);open_volume(true);
 struct po64_snapshot snap;struct sd64_key key={.parent=1,.length=6,.name="System"};
 assert(po64_snapshot(&volume.objects,&snap)==PO64_OK);
 assert(po64_mkdir(&volume.objects,snap,&key,0)==PO64_OK);
}
static bool same(struct sp132_preferences a,struct sp132_preferences b){return a.language==b.language&&a.keyboard==b.keyboard&&a.region[0]==b.region[0]&&a.region[1]==b.region[1]&&a.utc_offset_minutes==b.utc_offset_minutes;}
static void dates(void){
 int64_t seconds=123;struct sp132_date out={0};
 struct sp132_date d={1970,1,1,0,0,0};assert(sp132_utc(&d,0,&seconds)&&seconds==0);
 d=(struct sp132_date){2000,2,29,23,59,59};assert(sp132_utc(&d,0,&seconds)&&seconds==951868799);
 assert(sp132_local(seconds+1,60,&out)&&out.year==2000&&out.month==3&&out.day==1&&out.hour==1&&out.minute==0&&out.second==0);
 d=(struct sp132_date){2100,2,29,0,0,0};assert(!sp132_utc(&d,0,&seconds)&&seconds==951868799);
 d=(struct sp132_date){2026,1,1,0,30,0};assert(sp132_utc(&d,60,&seconds));
 assert(sp132_local(seconds,0,&out)&&out.year==2025&&out.month==12&&out.day==31&&out.hour==23&&out.minute==30);
 for(unsigned y=1970;y<=9999;y+=17)for(unsigned m=1;m<=12;m++){
  d=(struct sp132_date){(uint16_t)y,(uint8_t)m,1,15,12,11};
  assert(sp132_utc(&d,840,&seconds)&&sp132_local(seconds,840,&out));
  assert(out.year==d.year&&out.month==d.month&&out.day==d.day&&out.hour==d.hour&&out.minute==d.minute&&out.second==d.second);
 }
 assert(sp132_local(INT64_C(253402300799),0,&out)&&out.year==9999&&out.month==12&&out.day==31&&out.hour==23);
 assert(!sp132_local(INT64_MAX,0,&out)&&out.year==9999);
 puts("SP132 Gregorian UTC/fixed-offset calendar PASS");
}
int main(void){
 dates();format();struct po64_service *fs=&volume.objects;
 struct sp132_preferences a={SP132_RU,SP132_EN,{'D','E'},60},b={SP132_EN,SP132_RU,{'I','N'},330},out=b;
 struct sp132_receipt empty={0},first={0},second={0};
 assert(sp132_read(fs,&out,&empty)==PO64_END&&same(out,b)&&empty.mount&&!empty.object&&!empty.revision);
 unsigned before=writes;struct sp132_preferences bad=a;bad.utc_offset_minutes=841;
 assert(sp132_commit(fs,empty,&bad)==PO64_INVALID&&writes==before);
 assert(sp132_commit(fs,empty,&a)==PO64_OK);
 assert(sp132_read(fs,&out,&first)==PO64_OK&&same(out,a)&&first.object&&first.revision==1);
 before=writes;assert(sp132_commit(fs,empty,&b)==PO64_STALE&&writes==before);
 assert(sp132_commit(fs,first,&a)==PO64_OK&&writes==before);
 assert(sp132_commit(fs,first,&b)==PO64_OK);
 assert(sp132_read(fs,&out,&second)==PO64_OK&&same(out,b)&&second.object==first.object&&second.revision==2);
 assert(sp132_commit(fs,first,&a)==PO64_STALE);
 close_volume();cold(false);
 assert(sp132_read(fs,&out,&first)==PO64_OK&&same(out,b)&&first.mount!=second.mount);
 before=writes;assert(sp132_commit(fs,first,&a)==PO64_DENIED&&writes==before);
 close_volume();cold(true);
 assert(sp132_commit(fs,first,&a)==PO64_STALE);
 assert(sp132_read(fs,&out,&first)==PO64_OK&&same(out,b));
 memcpy(baseline,durable,sizeof durable);writes=0;
 assert(sp132_commit(fs,first,&a)==PO64_OK);unsigned cuts=writes;
 close_volume();assert(cuts>0);
 for(unsigned cut=1;cut<=cuts;cut++){
  memcpy(durable,baseline,sizeof durable);cold(true);
  assert(sp132_read(fs,&out,&first)==PO64_OK&&same(out,b));
  writes=0;fail=cut;assert(sp132_commit(fs,first,&a)!=PO64_OK);
  close_volume();cold(false);
  assert(sp132_read(fs,&out,&second)==PO64_OK&&(same(out,a)||same(out,b)));
  assert(second.revision==(same(out,a)?3u:2u));close_volume();
 }
 printf("SP132 mounted StyleFS live apply, cold persistence, readonly/stale refusal, %u write cuts PASS\n",cuts);
 return 0;
}
