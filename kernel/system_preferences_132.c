#include <styleos/system_preferences_132.h>
#define SP132_BYTES 16u
#define SP132_OWNER UINT64_C(0x5350433133320001)
static const uint8_t magic[8]={'S','T','Y','P','R','E','F','1'};
static bool offset_ok(int16_t o){return o>=-720&&o<=840;}
bool sp132_valid(const struct sp132_preferences *p){
 return p&&(p->language==SP132_EN||p->language==SP132_RU)&&
  (p->keyboard==SP132_EN||p->keyboard==SP132_RU)&&
  p->region[0]>='A'&&p->region[0]<='Z'&&p->region[1]>='A'&&p->region[1]<='Z'&&offset_ok(p->utc_offset_minutes);
}
static void encode(const struct sp132_preferences *p,uint8_t b[SP132_BYTES]){
 for(unsigned i=0;i<8;i++)b[i]=magic[i];
 b[8]=p->language;b[9]=p->keyboard;b[10]=p->region[0];b[11]=p->region[1];
 unsigned o=(unsigned)(p->utc_offset_minutes+720);b[12]=(uint8_t)o;b[13]=(uint8_t)(o>>8);b[14]=b[15]=0;
}
static bool decode(const uint8_t b[SP132_BYTES],struct sp132_preferences *p){
 for(unsigned i=0;i<8;i++)if(b[i]!=magic[i])return false;
 unsigned o=(unsigned)b[12]|((unsigned)b[13]<<8);
 if(o>1560||b[14]||b[15])return false;
 struct sp132_preferences t={b[8],b[9],{b[10],b[11]},(int16_t)((int)o-720)};
 if(!sp132_valid(&t))return false;
 *p=t;return true;
}
static struct sd64_key key(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];++k.length;}return k;
}
static enum po64_status locate(struct po64_service *fs,struct po64_snapshot *snap,struct sd64_key *k,struct po64_row *row,bool personal){
 if(!fs)return PO64_INVALID;
 if(personal?(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session):fs->namespace_root!=0)return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,snap);if(rc!=PO64_OK)return rc;
 if(personal){
  *k=key(fs->namespace_root,".style-preferences");
  rc=po159_lookup(fs,*snap,k,row);
  if(rc==PO64_OK&&(row->entry.kind!=SD64_FILE||row->bytes!=SP132_BYTES||!row->revision))return PO64_CORRUPT;
  return rc;
 }
 struct sd64_key system=key(1,"System");struct po64_row dir;
 rc=po159_lookup(fs,*snap,&system,&dir);
 if(rc==PO64_END)return PO64_CORRUPT;
 if(rc!=PO64_OK)return rc;
 if(dir.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *k=key(dir.entry.target,"Preferences.v1");
 rc=po159_lookup(fs,*snap,k,row);
 if(rc==PO64_OK&&(row->entry.kind!=SD64_FILE||row->bytes!=SP132_BYTES||!row->revision))return PO64_CORRUPT;
 return rc;
}
struct packet{uint8_t data[SP132_BYTES];size_t seen;};
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct packet *b=ctx;if(at!=b->seen||at>SP132_BYTES||n>SP132_BYTES-at)return false;
 for(size_t i=0;i<n;i++)b->data[at+i]=p[i];
 b->seen+=n;return true;
}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct packet *b=ctx;if(at>SP132_BYTES||n>SP132_BYTES-at)return false;
 for(size_t i=0;i<n;i++)p[i]=b->data[at+i];
 return true;
}
static enum po64_status read_row(struct po64_service *fs,struct po64_snapshot snap,const struct po64_row *row,struct sp132_preferences *out){
 uint64_t token=0;struct packet b={0};
 if(!fs->namespace_root){
  enum po64_status rc=po132_read_record(fs,snap,row,sink,&b);
  if(rc!=PO64_OK)return rc;
  return b.seen==SP132_BYTES&&decode(b.data,out)?PO64_OK:PO64_CORRUPT;
 }
 enum po64_status rc=po64_grant(fs,SP132_OWNER,&row->entry.key,row->entry.target,row->revision,&token);
 if(rc!=PO64_OK)return rc;
 rc=po64_read(fs,SP132_OWNER,token,sink,&b);
 enum po64_status retired=po64_revoke(fs,SP132_OWNER,token);
 if(rc!=PO64_OK)return rc;
 if(retired!=PO64_OK)return retired;
 if(b.seen!=SP132_BYTES||!decode(b.data,out))return PO64_CORRUPT;
 return PO64_OK;
}
enum po64_status sp132_read_view(struct po132_view *v,struct sp132_preferences *out){
 if(!v||!out)return PO64_INVALID;
 struct sd64_key system=key(1,"System");struct po64_row dir,row;
 enum po64_status rc=po132_view_lookup(v,&system,&dir);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 if(dir.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 struct sd64_key k=key(dir.entry.target,"Preferences.v1");
 rc=po132_view_lookup(v,&k,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_FILE||row.bytes!=SP132_BYTES||!row.revision)return PO64_CORRUPT;
 struct packet b={0};rc=po132_view_record(v,&row,sink,&b);
 if(rc!=PO64_OK)return rc;
 return b.seen==SP132_BYTES&&decode(b.data,out)?PO64_OK:PO64_CORRUPT;
}
static enum po64_status read_preferences(struct po64_service *fs,struct sp132_preferences *out,struct sp132_receipt *receipt,bool personal){
 if(!out||!receipt)return PO64_INVALID;
 struct po64_snapshot snap;struct sd64_key k;struct po64_row row;
 enum po64_status rc=locate(fs,&snap,&k,&row,personal);
 if(rc==PO64_END){*receipt=(struct sp132_receipt){snap.mount,0,0};return rc;}
 if(rc!=PO64_OK)return rc;
 struct sp132_preferences candidate;
 rc=read_row(fs,snap,&row,&candidate);if(rc!=PO64_OK)return rc;
 *out=candidate;*receipt=(struct sp132_receipt){snap.mount,row.entry.target,row.revision};return PO64_OK;
}
static enum po64_status commit_preferences(struct po64_service *fs,struct sp132_receipt expected,const struct sp132_preferences *p,bool personal){
 if(!sp132_valid(p)||!expected.mount||(!expected.object!=!expected.revision))return PO64_INVALID;
 struct po64_snapshot snap;struct sd64_key k;struct po64_row row;
 enum po64_status rc=locate(fs,&snap,&k,&row,personal);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 if(snap.mount!=expected.mount)return PO64_STALE;
 if(!fs->writable)return PO64_DENIED;
 struct packet b={0};encode(p,b.data);
 if(rc==PO64_END){
  if(expected.object)return PO64_STALE;
  return po64_create_file(fs,snap,&k,SP132_BYTES,source,&b,&row);
 }
 if(expected.object!=row.entry.target||expected.revision!=row.revision)return PO64_STALE;
 struct sp132_preferences old;
 rc=read_row(fs,snap,&row,&old);if(rc!=PO64_OK)return rc;
 if(old.language==p->language&&old.keyboard==p->keyboard&&old.region[0]==p->region[0]&&old.region[1]==p->region[1]&&old.utc_offset_minutes==p->utc_offset_minutes)return PO64_OK;
 uint64_t token=0;
 rc=po64_grant_access(fs,SP132_OWNER,&k,row.entry.target,row.revision,PO64_WRITE,&token);
 if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,SP132_OWNER,token,SP132_BYTES,source,&b);
 if(rc!=PO64_OK&&fs->active)(void)po64_revoke(fs,SP132_OWNER,token);
 return rc;
}
enum po64_status sp132_read(struct po64_service *fs,struct sp132_preferences *out,struct sp132_receipt *receipt){return read_preferences(fs,out,receipt,false);}
enum po64_status sp132_commit(struct po64_service *fs,struct sp132_receipt expected,const struct sp132_preferences *p){return commit_preferences(fs,expected,p,false);}
enum po64_status sp132_profile_read(struct po64_service *fs,struct sp132_preferences *out,struct sp132_receipt *receipt){return read_preferences(fs,out,receipt,true);}
enum po64_status sp132_profile_commit(struct po64_service *fs,struct sp132_receipt expected,const struct sp132_preferences *p){return commit_preferences(fs,expected,p,true);}
static bool leap(unsigned y){return y%4==0&&(y%100!=0||y%400==0);}
static unsigned month_days(unsigned y,unsigned m){
 static const uint8_t days[]={31,28,31,30,31,30,31,31,30,31,30,31};
 return days[m-1]+(m==2&&leap(y));
}
static int64_t year_days(unsigned y){
 unsigned n=y-1;return (int64_t)(y-1970)*365+n/4-n/100+n/400-(1969/4-1969/100+1969/400);
}
#define SP132_MAX_SECONDS INT64_C(253402300799)
bool sp132_utc(const struct sp132_date *d,int16_t offset,int64_t *out){
 if(!d||!out||!offset_ok(offset)||d->year<1970||d->year>9999||d->month<1||d->month>12||d->day<1||d->day>month_days(d->year,d->month)||d->hour>23||d->minute>59||d->second>59)return false;
 int64_t days=year_days(d->year)+d->day-1;
 for(unsigned m=1;m<d->month;m++)days+=month_days(d->year,m);
 int64_t t=days*86400+d->hour*3600+d->minute*60+d->second-(int64_t)offset*60;
 if(t<0||t>SP132_MAX_SECONDS)return false;
 *out=t;return true;
}
bool sp132_local(int64_t seconds,int16_t offset,struct sp132_date *out){
 if(!out||!offset_ok(offset)||seconds<0||seconds>SP132_MAX_SECONDS)return false;
 int64_t t=seconds+(int64_t)offset*60;if(t<0||t>SP132_MAX_SECONDS)return false;
 int64_t days=t/86400;unsigned lo=1970,hi=10000;
 while(hi-lo>1){unsigned m=(lo+hi)/2;if(year_days(m)<=days)lo=m;else hi=m;}
 days-=year_days(lo);unsigned m=1;while(days>=month_days(lo,m)){days-=month_days(lo,m);++m;}
 *out=(struct sp132_date){(uint16_t)lo,(uint8_t)m,(uint8_t)(days+1),(uint8_t)(t/3600%24),(uint8_t)(t/60%60),(uint8_t)(t%60)};
 return true;
}
