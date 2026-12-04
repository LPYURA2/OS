#include <styleos/accounts_132.h>
#include "monocypher.h"
#define AC_OWNER UINT64_C(0x4143433133320001)
enum { REC=200, SALT=16, HASH=32, NAME=72 };
static const uint8_t magic[8]={'S','T','Y','A','C','C','0','1'};
static const char *const folders[]={"Документы","Проекты","Музыка","Изображения","Видео","Загрузки","Рабочий стол"};
struct record {uint8_t b[REC];size_t seen;};
static bool zero(const uint8_t *p,size_t n){uint8_t v=0;while(n--)v|=*p++;return !v;}
static uint64_t get64(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<8;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
static void put64(uint8_t *p,uint64_t x){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(x>>(8*i));}
static bool secret_ok(struct ac132_secret p){return p.length<=AC132_PASSWORD_MAX&&(!p.length||p.bytes);}
static bool name_key(uint64_t parent,const char *name,struct sd64_key *out){
 if(!name)return false;
 struct sd64_key k={.parent=parent};
 while(name[k.length]){if(k.length==AC132_NAME_MAX)return false;k.name[k.length]=(uint8_t)name[k.length];++k.length;}
 if(!sd64_key_valid(&k)||k.name[0]==' '||k.name[k.length-1]==' ')return false;
 /* ASCII and Russian Cyrillic case fold; other Unicode exact, no NFC claim. */
 for(unsigned i=0;i<k.length;i++){
  uint8_t c=k.name[i];
  if(c>='A'&&c<='Z')k.name[i]=(uint8_t)(c+32);
  else if(c==0xd0&&i+1<k.length){uint8_t d=k.name[i+1];
   if(d==0x81){k.name[i]=0xd1;k.name[++i]=0x91;}
   else if(d>=0x90&&d<=0x9f)k.name[++i]=(uint8_t)(d+32);
   else if(d>=0xa0&&d<=0xaf){k.name[i]=0xd1;k.name[++i]=(uint8_t)(d-32);}
  }
 }
 *out=k;return true;
}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];++k.length;}return k;}
static enum po64_status lookup(struct po64_service *fs,struct sd64_key k,struct po64_row *row){struct po64_snapshot s;enum po64_status rc=po64_snapshot(fs,&s);return rc==PO64_OK?po159_lookup(fs,s,&k,row):rc;}
static enum po64_status dir(struct po64_service *fs,uint64_t parent,const char *name,bool create,uint64_t *id){
 struct sd64_key k=key(parent,name);struct po64_row row;enum po64_status rc=lookup(fs,k,&row);
 if(rc==PO64_END&&create){struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;rc=po64_mkdir(fs,s,&k,0);if(rc!=PO64_OK)return rc;rc=lookup(fs,k,&row);}
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
static enum po64_status roots(struct po64_service *fs,bool create,uint64_t *accounts,uint64_t *users){
 if(!fs)return PO64_INVALID;
 if(fs->namespace_root||(create&&!fs->writable))return PO64_DENIED;
 uint64_t system,data;enum po64_status rc=dir(fs,1,"System",false,&system);if(rc!=PO64_OK)return rc;
 rc=dir(fs,1,"Data",false,&data);if(rc!=PO64_OK)return rc;
 rc=dir(fs,data,"Users",false,users);if(rc!=PO64_OK)return rc;
 return dir(fs,system,"Accounts.v1",create,accounts);
}
static bool sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct record *r=ctx;if(at!=r->seen||at>REC||n>REC-at)return false;for(size_t i=0;i<n;i++)r->b[at+i]=p[i];r->seen+=n;return true;}
static bool source(void *ctx,uint64_t at,uint8_t *p,size_t n){struct record *r=ctx;if(at>REC||n>REC-at)return false;for(size_t i=0;i<n;i++)p[i]=r->b[at+i];return true;}
static bool valid(const struct record *r,const struct sd64_key *k){
 const uint8_t *b=r->b;for(unsigned i=0;i<8;i++)if(b[i]!=magic[i])return false;
 if((b[8]!=AC132_STANDARD&&b[8]!=AC132_ADMIN)||b[9]>1||b[10]>1||!b[11]||b[11]>AC132_NAME_MAX||!zero(b+12,4)||!zero(b+NAME+b[11],REC-NAME-b[11]))return false;
 if((b[10]!=0)!=(get64(b+16)!=0))return false;
 if(b[9]?zero(b+24,SALT):!zero(b+24,SALT+HASH))return false;
 char name[AC132_NAME_MAX+1]={0};for(unsigned i=0;i<b[11];i++){if(!b[NAME+i])return false;name[i]=(char)b[NAME+i];}
 struct sd64_key canonical;return name_key(k->parent,name,&canonical)&&!sd64_compare(k,&canonical);
}
/* Reuse the exact snapshot for path lookups. Required roots must exist. */
static enum po64_status dir_at(struct po64_service *fs,struct po64_snapshot snap,uint64_t parent,const char *name,uint64_t *id){
 struct sd64_key k=key(parent,name);struct po64_row row;
 enum po64_status rc=po159_lookup(fs,snap,&k,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
static enum po64_status roots_at(struct po64_service *fs,struct po64_snapshot snap,uint64_t *accounts,uint64_t *users){
 struct sd64_key user_path[]={key(1,"Data"),key(0,"Users")};
 struct sd64_key account_path[]={key(1,"System"),key(0,"Accounts.v1")};
 struct po64_row row;enum po64_status rc=po132_lookup_path(fs,snap,user_path,2,&row);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 uint64_t u=row.entry.target;
 rc=po132_lookup_path(fs,snap,account_path,2,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *users=u;*accounts=row.entry.target;return PO64_OK;
}
static enum po64_status load(struct po64_service *fs,uint64_t parent,const char *name,struct po64_row *row,struct record *r){
 struct sd64_key k;if(!name_key(parent,name,&k))return PO64_INVALID;
 struct po64_snapshot snap;enum po64_status rc=po64_snapshot(fs,&snap);if(rc!=PO64_OK)return rc;
 rc=po159_lookup(fs,snap,&k,row);if(rc!=PO64_OK)return rc;
 if(row->entry.kind!=SD64_FILE||row->bytes!=REC||!row->revision)return PO64_CORRUPT;
 *r=(struct record){0};rc=po132_read_record(fs,snap,row,sink,r);
 if(rc!=PO64_OK)return rc;
 return r->seen==REC&&valid(r,&k)?PO64_OK:PO64_CORRUPT;
}
static bool crypto_ready(const struct ac132_crypto *c){return c&&c->work&&c->work_bytes>=AC132_WORK_BYTES&&!((uintptr_t)c->work&7u);}
static void derive(const struct ac132_crypto *c,struct ac132_secret p,const uint8_t *salt,uint8_t hash[32]){
 crypto_argon2(hash,32,c->work,(crypto_argon2_config){CRYPTO_ARGON2_ID,65536,3,4},(crypto_argon2_inputs){p.bytes,salt,(uint32_t)p.length,16},crypto_argon2_no_extras);
 crypto_wipe(c->work,AC132_WORK_BYTES);
}
static enum po64_status match(const struct record *r,const struct ac132_crypto *c,struct ac132_secret p){
 if(!secret_ok(p))return PO64_INVALID;
 if(!r->b[9])return p.length?PO64_DENIED:PO64_OK;
 if(!p.length)return PO64_DENIED;
 if(!crypto_ready(c))return PO64_BUSY;
 uint8_t hash[32];derive(c,p,r->b+24,hash);int same=crypto_verify32(hash,r->b+40);crypto_wipe(hash,sizeof hash);return same?PO64_DENIED:PO64_OK;
}
static bool gate_enter(struct ac132_gate *g,uint64_t now){if(!g||(g->used&&now<g->last_ms))return false;g->last_ms=now;g->used=true;return now>=g->until_ms;}
static enum po64_status gate_result(struct ac132_gate *g,uint64_t now,enum po64_status rc){
 if(rc==PO64_DENIED||rc==PO64_END){if(g->failures<6)++g->failures;uint64_t wait=UINT64_C(1000)<<(g->failures-1);g->until_ms=now>UINT64_MAX-wait?UINT64_MAX:now+wait;return PO64_DENIED;}
 if(rc==PO64_OK){g->failures=0;g->until_ms=now;}return rc;
}
static void profile_name(uint64_t id,char out[19]){static const char hex[]="0123456789abcdef";out[0]='p';out[1]='-';for(unsigned i=0;i<16;i++)out[2+i]=hex[(id>>(60-4*i))&15u];out[18]=0;}
static enum po64_status check_profile(struct po64_service *fs,uint64_t users,const struct po64_row *row,const struct record *r,struct ac132_identity *out){
 if(!r->b[10])return PO64_DENIED;
 char n[19];profile_name(row->entry.target,n);uint64_t profile;enum po64_status rc=dir(fs,users,n,false,&profile);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 if(profile!=get64(r->b+16))return PO64_CORRUPT;
 *out=(struct ac132_identity){row->entry.target,profile,(enum ac132_role)r->b[8],r->b[9]!=0};return PO64_OK;
}
static enum po64_status authenticate(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *login,struct ac132_identity *out){
 if(!login||!out||!g||!secret_ok(login->password))return PO64_INVALID;
 if(!gate_enter(g,now))return PO64_BUSY;
 uint64_t accounts,users;enum po64_status rc=roots(fs,false,&accounts,&users);struct po64_row row;struct record r={0};
 if(rc==PO64_OK)rc=load(fs,accounts,login->name,&row,&r);
 if(rc==PO64_OK)rc=match(&r,c,login->password);
 if(rc==PO64_OK)rc=check_profile(fs,users,&row,&r,out);
 crypto_wipe(&r,sizeof r);return gate_result(g,now,rc);
}
enum po64_status ac132_authenticate(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *login,struct ac132_identity *out){return authenticate(fs,g,now,c,login,out);}
static enum po64_status finish(struct po64_service *fs,uint64_t users,struct po64_row *row,struct record *r,struct ac132_identity *out){
 if(r->b[10])return check_profile(fs,users,row,r,out);
 char n[19];profile_name(row->entry.target,n);uint64_t profile;enum po64_status rc=dir(fs,users,n,true,&profile);if(rc!=PO64_OK)return rc;
 /* Pending profile must be exclusively supervisor-owned, containing only
  * the known empty directories. Never adopt arbitrary existing data. */
 for(unsigned i=0;i<sizeof folders/sizeof folders[0];i++){uint64_t id;rc=dir(fs,profile,folders[i],true,&id);if(rc!=PO64_OK)return rc;
  struct po64_snapshot s;struct po64_row child;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
  rc=po64_child_at(fs,s,id,0,&child);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 }
 struct po64_snapshot s;struct po64_row extra;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 rc=po64_child_at(fs,s,profile,sizeof folders/sizeof folders[0],&extra);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 r->b[10]=1;put64(r->b+16,profile);uint64_t t;
 rc=po64_grant_access(fs,AC_OWNER,&row->entry.key,row->entry.target,row->revision,PO64_WRITE,&t);if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,AC_OWNER,t,REC,source,r);if(rc!=PO64_OK){if(fs->active)(void)po64_revoke(fs,AC_OWNER,t);return rc;}
 return check_profile(fs,users,row,r,out);
}
enum po64_status ac132_resume(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *login,struct ac132_identity *out){
 if(!login||!out||!g||!secret_ok(login->password))return PO64_INVALID;
 if(!gate_enter(g,now))return PO64_BUSY;
 uint64_t accounts,users;enum po64_status rc=roots(fs,false,&accounts,&users);struct po64_row row;struct record r={0};
 if(rc==PO64_OK)rc=load(fs,accounts,login->name,&row,&r);
 if(rc==PO64_OK)rc=match(&r,c,login->password);
 if(rc==PO64_OK)rc=finish(fs,users,&row,&r,out);
 crypto_wipe(&r,sizeof r);return gate_result(g,now,rc);
}
enum po64_status ac132_create(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *actor,const struct ac132_login *user,enum ac132_role role,struct ac132_identity *out){
 struct sd64_key checked;if(!user||!out||!g||!secret_ok(user->password)||!name_key(1,user->name,&checked)||(role!=AC132_STANDARD&&role!=AC132_ADMIN))return PO64_INVALID;
 if(!actor&&role!=AC132_ADMIN)return PO64_DENIED;
 if(!fs||fs->namespace_root||!fs->writable)return PO64_DENIED;
 if(actor){struct ac132_identity who;enum po64_status rc=authenticate(fs,g,now,c,actor,&who);if(rc!=PO64_OK)return rc;if(who.role!=AC132_ADMIN)return PO64_DENIED;}
 struct record r={0};for(unsigned i=0;i<8;i++)r.b[i]=magic[i];r.b[8]=(uint8_t)role;r.b[9]=user->password.length!=0;r.b[11]=(uint8_t)checked.length;
 for(unsigned i=0;i<checked.length;i++)r.b[NAME+i]=(uint8_t)user->name[i];
 if(r.b[9]){if(!crypto_ready(c)||!c->entropy||!c->entropy(c->ctx,r.b+24,SALT)||zero(r.b+24,SALT)){crypto_wipe(&r,sizeof r);return PO64_BUSY;}derive(c,user->password,r.b+24,r.b+40);}
 uint64_t accounts=0,users=0;enum po64_status rc=roots(fs,true,&accounts,&users);struct po64_row row;struct po64_snapshot s;
 if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK&&!actor){rc=po64_child_at(fs,s,accounts,0,&row);rc=rc==PO64_END?PO64_OK:rc==PO64_OK?PO64_DENIED:rc;}
 struct sd64_key k=checked;k.parent=accounts;
 if(rc==PO64_OK){rc=po159_lookup(fs,s,&k,&row);rc=rc==PO64_END?PO64_OK:rc==PO64_OK?PO64_DENIED:rc;}
 /* Refuse an already existing future profile before publishing the pending
  * account; subsequent resume relies on exclusive trusted Users ownership. */
 if(rc==PO64_OK){if(fs->pair.id_floor==UINT64_MAX)rc=PO64_FULL;else{char n[19];profile_name(fs->pair.id_floor+1,n);struct sd64_key pk=key(users,n);rc=po159_lookup(fs,s,&pk,&row);rc=rc==PO64_END?PO64_OK:rc==PO64_OK?PO64_DENIED:rc;}}
 if(rc==PO64_OK)rc=po64_create_file(fs,s,&k,REC,source,&r,&row);
 if(rc==PO64_OK)rc=finish(fs,users,&row,&r,out);
 crypto_wipe(&r,sizeof r);return rc;
}

static enum po64_status summarize_row(struct po64_service *fs,struct po64_snapshot snap,struct po132_view *view,uint64_t users,const struct po64_row *row,struct ac132_summary *out){
 struct record r={0};
 if(row->entry.key.length>AC132_NAME_MAX||row->entry.kind!=SD64_FILE||row->bytes!=REC||!row->revision)return PO64_CORRUPT;
 /* One full validated mount and exact key/id/revision/data check. */
 enum po64_status rc=view?po132_view_record(view,row,sink,&r):po132_read_record(fs,snap,row,sink,&r);
 if(rc==PO64_OK&&(r.seen!=REC||!valid(&r,&row->entry.key)))rc=PO64_CORRUPT;
 if(rc==PO64_OK&&!view&&!po64_snapshot_available(fs,snap))rc=PO64_STALE;
 if(rc==PO64_OK){
  struct ac132_summary summary={0};summary.ready=r.b[10]!=0;
  if(summary.ready){
   char name[19];profile_name(row->entry.target,name);uint64_t profile=0;
   if(view){
    struct sd64_key k=key(users,name);struct po64_row found;
    rc=po132_view_lookup(view,&k,&found);
    if(rc==PO64_OK){if(found.entry.kind!=SD64_DIRECTORY)rc=PO64_CORRUPT;else profile=found.entry.target;}
   }else rc=dir_at(fs,snap,users,name,&profile);
   if(rc==PO64_END||(rc==PO64_OK&&profile!=get64(r.b+16)))rc=PO64_CORRUPT;
   if(rc==PO64_OK)summary.identity=(struct ac132_identity){row->entry.target,profile,(enum ac132_role)r.b[8],r.b[9]!=0};
  }
  else summary.identity=(struct ac132_identity){row->entry.target,0,(enum ac132_role)r.b[8],r.b[9]!=0};
  if(rc==PO64_OK){for(unsigned i=0;i<r.b[11];i++)summary.name[i]=(char)r.b[NAME+i];*out=summary;}
 }
 crypto_wipe(&r,sizeof r);return rc;
}
static enum po64_status list_row(struct po64_service *fs,struct po64_snapshot snap,uint64_t accounts,uint64_t users,uint64_t ordinal,struct ac132_summary *out){
 struct po64_row row;enum po64_status rc=po64_child_at(fs,snap,accounts,ordinal,&row);
 return rc==PO64_OK?summarize_row(fs,snap,0,users,&row,out):rc;
}
enum po64_status ac132_list(struct po64_service *fs,struct po64_snapshot snap,uint64_t ordinal,struct ac132_summary *out){
 if(!fs||!out)return PO64_INVALID;
 if(fs->namespace_root)return PO64_DENIED;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 uint64_t accounts,users;enum po64_status rc=roots_at(fs,snap,&accounts,&users);
 if(rc!=PO64_OK)return rc;
 return list_row(fs,snap,accounts,users,ordinal,out);
}
struct account_scan {ac132_visitor visit;void *ctx;};
static enum po64_status view_dir(struct po132_view *v,uint64_t parent,const char *name,uint64_t *id){
 struct sd64_key k=key(parent,name);struct po64_row row;
 enum po64_status rc=po132_view_lookup(v,&k,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
enum po64_status ac132_scan_view(struct po132_view *v,ac132_visitor visit,void *ctx){
 if(!v||!visit)return PO64_INVALID;
 uint64_t system,data,accounts,users;
 enum po64_status rc=view_dir(v,1,"System",&system);
 if(rc==PO64_OK)rc=view_dir(v,1,"Data",&data);
 if(rc==PO64_OK)rc=view_dir(v,data,"Users",&users);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 rc=view_dir(v,system,"Accounts.v1",&accounts);if(rc!=PO64_OK)return rc;
 /* Bounded staging per iteration, not a limit on the account count. */
 struct po64_row rows[3];
 for(uint64_t first=0;;){
  size_t n=0;rc=po132_view_children(v,accounts,first,rows,3,&n);
  if(rc!=PO64_OK)return rc;
  for(size_t i=0;i<n;i++){
   struct ac132_summary summary;
   rc=summarize_row(0,(struct po64_snapshot){0},v,users,&rows[i],&summary);
   if(rc!=PO64_OK)return rc;
   if(!visit(ctx,&summary))return PO64_CANCELLED;
   /* Next view operation and final view retirement revalidate the exact
    * snapshot even if a visitor cancels; no nested filesystem call. */
  }
  if(n<3)return PO64_OK;
  if(first>UINT64_MAX-n)return PO64_CORRUPT;
  first+=n;
 }
}
static enum po64_status scan_view(struct po132_view *v,void *ctx){
 struct account_scan *c=ctx;return ac132_scan_view(v,c->visit,c->ctx);
}
enum po64_status ac132_scan(struct po64_service *fs,struct po64_snapshot snap,ac132_visitor visit,void *ctx){
 if(!fs||!visit)return PO64_INVALID;
 struct account_scan c={visit,ctx};return po132_read_view(fs,snap,scan_view,&c);
}
static enum po64_status store_record(struct po64_service *fs,const struct po64_row *row,struct record *r){
 uint64_t t=0;enum po64_status rc=po64_grant_access(fs,AC_OWNER,&row->entry.key,row->entry.target,row->revision,PO64_WRITE,&t);
 if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,AC_OWNER,t,REC,source,r);
 if(rc!=PO64_OK&&fs->active)(void)po64_revoke(fs,AC_OWNER,t);
 return rc;
}
enum po64_status ac132_change_password(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *login,struct ac132_secret replacement){
 if(!fs||!login||!secret_ok(replacement))return PO64_INVALID;
 if(fs->namespace_root||!fs->writable)return PO64_DENIED;
 struct ac132_identity who;enum po64_status rc=authenticate(fs,g,now,c,login,&who);
 if(rc!=PO64_OK)return rc;
 uint64_t accounts,users;struct po64_row row;struct record r={0};
 rc=roots(fs,false,&accounts,&users);
 if(rc==PO64_OK)rc=load(fs,accounts,login->name,&row,&r);
 if(rc==PO64_OK&&(row.entry.target!=who.account_id||!r.b[10]||get64(r.b+16)!=who.profile_id))rc=PO64_STALE;
 if(rc==PO64_OK){
  crypto_wipe(r.b+24,SALT+HASH);r.b[9]=replacement.length!=0;
  if(replacement.length){
   if(!crypto_ready(c)||!c->entropy||!c->entropy(c->ctx,r.b+24,SALT)||zero(r.b+24,SALT))rc=PO64_BUSY;
   else derive(c,replacement,r.b+24,r.b+40);
  }
  if(rc==PO64_OK)rc=store_record(fs,&row,&r);
 }
 crypto_wipe(&r,sizeof r);return rc;
}
enum po64_status ac132_change_role(struct po64_service *fs,struct ac132_gate *g,uint64_t now,const struct ac132_crypto *c,const struct ac132_login *actor,const char *target,uint64_t expected_id,enum ac132_role role){
 if(!fs||!actor||!target||!expected_id||(role!=AC132_STANDARD&&role!=AC132_ADMIN))return PO64_INVALID;
 if(fs->namespace_root||!fs->writable)return PO64_DENIED;
 struct ac132_identity who,subject;enum po64_status rc=authenticate(fs,g,now,c,actor,&who);
 if(rc!=PO64_OK)return rc;
 if(who.role!=AC132_ADMIN)return PO64_DENIED;
 uint64_t accounts,users;struct po64_row row;struct record r={0};
 rc=roots(fs,false,&accounts,&users);
 if(rc==PO64_OK)rc=load(fs,accounts,target,&row,&r);
 if(rc==PO64_OK&&row.entry.target!=expected_id)rc=PO64_STALE;
 if(rc==PO64_OK)rc=check_profile(fs,users,&row,&r,&subject);
 if(rc==PO64_OK&&subject.role!=role){
  if(role==AC132_STANDARD){
   struct po64_snapshot snap;rc=po64_snapshot(fs,&snap);bool other=false;
   for(uint64_t i=0;rc==PO64_OK&&!other;i++){
    struct ac132_summary summary;rc=list_row(fs,snap,accounts,users,i,&summary);
    if(rc==PO64_END){rc=PO64_DENIED;break;}
    if(rc==PO64_OK&&summary.ready&&summary.identity.role==AC132_ADMIN&&summary.identity.account_id!=expected_id)other=true;
    if(i==UINT64_MAX&&!other){rc=PO64_CORRUPT;break;}
   }
  }
  if(rc==PO64_OK){r.b[8]=(uint8_t)role;rc=store_record(fs,&row,&r);}
 }
 crypto_wipe(&r,sizeof r);return rc;
}
