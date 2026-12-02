#include <styleos/profile_session_132.h>
static enum po64_status directory(struct po64_service *fs,uint64_t parent,const char *name,uint64_t *id){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];++k.length;}
 struct po64_snapshot s;struct po64_row r;enum po64_status rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK)rc=po159_lookup(fs,s,&k,&r);
 if(rc!=PO64_OK)return rc;
 if(r.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=r.entry.target;return PO64_OK;
}
enum po64_status ac132_enter_session(struct po64_service *fs,struct usr_runtime *u,
 struct ac132_gate *gate,uint64_t now,const struct ac132_crypto *crypto,const struct ac132_login *login,
 uint32_t *session){
 if(!fs||!u||!u->ready||!session)return PO64_INVALID;
 if(u->selected_session||fs->busy)return PO64_BUSY;
 if(!fs->active)return PO64_STALE;
 if(fs->namespace_root||!fs->writable)return PO64_DENIED;
 struct ac132_identity identity;
 enum po64_status rc=ac132_authenticate(fs,gate,now,crypto,login,&identity);
 if(rc!=PO64_OK)return rc;
 uint64_t data,users;
 rc=directory(fs,1,"Data",&data);if(rc!=PO64_OK)return rc;
 rc=directory(fs,data,"Users",&users);if(rc!=PO64_OK)return rc;
 uint32_t id=0;bool created=false;
 for(size_t i=0;i<u->session_capacity;i++){
  const struct usr_session *s=&u->sessions[i];
  if(s->id&&s->account_id==identity.account_id){
   if(s->state!=USR_LOCKED||id)return PO64_CORRUPT;
   id=s->id;
  }
 }
 if(!id){enum usr_status st=usr_create(u,identity.account_id,&id);
  if(st!=USR_OK)return st==USR_FULL||st==USR_EXHAUSTED?PO64_FULL:PO64_DENIED;
  created=true;
 }
 rc=po132_restrict_profile(fs,identity.profile_id,users,identity.account_id,id);
 if(rc!=PO64_OK){if(created)(void)usr_close(u,id);return rc;}
 if(usr_select(u,id)!=USR_OK){if(created)(void)usr_close(u,id);return PO64_DENIED;}
 *session=id;return PO64_OK;
}
