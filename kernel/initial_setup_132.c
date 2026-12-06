#include <styleos/initial_setup_132.h>
static bool equal(const struct sp132_preferences *a,const struct sp132_preferences *b){
 return a->language==b->language&&a->keyboard==b->keyboard&&a->region[0]==b->region[0]&&a->region[1]==b->region[1]&&a->utc_offset_minutes==b->utc_offset_minutes;
}
struct probe_scan {struct os132_state *state;bool any,admin,one_pending;};
static bool probe_row(void *ctx,const struct ac132_summary *row){
 struct probe_scan *p=ctx;struct os132_state *t=p->state;
 if(!p->any&&!row->ready&&row->identity.role==AC132_ADMIN){p->one_pending=true;t->pending=*row;}
 else p->one_pending=false;
 p->any=true;
 if(row->ready){
  if(t->ready_count==UINT64_MAX)return false;
  if(t->ready_count<2)t->preview[t->ready_count]=*row;
  ++t->ready_count;
  if(row->identity.role==AC132_ADMIN)p->admin=true;
 }
 return true;
}
static enum po64_status probe_view(struct po132_view *v,void *ctx){
 struct probe_scan *scan=ctx;
 struct os132_state *t=scan->state;
 enum po64_status rc=sp132_read_view(v,&t->preferences);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 t->has_preferences=rc==PO64_OK;
 rc=ac132_scan_view(v,probe_row,scan);
 return rc==PO64_END?PO64_OK:rc;
}
enum po64_status os132_probe(struct po64_service *fs,struct os132_state *out){
 if(!fs||!out)return PO64_INVALID;
 if(fs->namespace_root)return PO64_DENIED;
 struct os132_state t={0};enum po64_status rc=po64_snapshot(fs,&t.snapshot);
 if(rc!=PO64_OK)return rc;
 /* One unrestricted validated snapshot for settings and all accounts.
  * Retain pre/post media checks and do not publish partial summaries. */
 struct probe_scan scan={.state=&t};
 rc=po132_read_view(fs,t.snapshot,probe_view,&scan);
 if(rc!=PO64_OK)return rc==PO64_CANCELLED?PO64_CORRUPT:rc;
 if(!po64_snapshot_available(fs,t.snapshot))return PO64_STALE;
 if(!scan.any)t.phase=OS132_NEW;
 else if(t.has_preferences&&scan.admin)t.phase=OS132_READY;
 else if(t.has_preferences&&scan.one_pending)t.phase=OS132_RESUME;
 else return PO64_CORRUPT;
 if(t.phase!=OS132_RESUME)t.pending=(struct ac132_summary){0};
 *out=t;return PO64_OK;
}
enum po64_status os132_finish_diagnose(struct po64_service *fs,struct po64_snapshot expected,
 struct ac132_gate *gate,uint64_t now,const struct ac132_crypto *crypto,const struct sp132_preferences *p,
 const struct ac132_login *login,struct ac132_identity *out,enum os132_finish_stage *stage){
 if(stage)*stage=OS132_FINISH_VALIDATE;
 if(!fs||!gate||!login||!login->name||!out||!sp132_valid(p)||login->password.length>AC132_PASSWORD_MAX||(!login->password.bytes&&login->password.length))return PO64_INVALID;
 if(fs->namespace_root||!fs->writable)return PO64_DENIED;
 if(stage)*stage=OS132_FINISH_PROBE;
 struct os132_state state;enum po64_status rc=os132_probe(fs,&state);
 if(rc!=PO64_OK)return rc;
 if(stage)*stage=OS132_FINISH_SNAPSHOT;
 if(state.snapshot.mount!=expected.mount||state.snapshot.sequence!=expected.sequence)return PO64_STALE;
 if(state.phase==OS132_READY)return PO64_DENIED;
 struct ac132_identity created;
 if(state.phase==OS132_RESUME){
  if(stage)*stage=OS132_FINISH_RESUME;
  if(!equal(&state.preferences,p))return PO64_DENIED;
  /* Exactly one pending first administrator, so another login cannot
   * complete a different account. Authentication applies retry policy. */
  rc=ac132_resume(fs,gate,now,crypto,login,&created);
  if(rc==PO64_OK&&created.account_id!=state.pending.identity.account_id)return PO64_CORRUPT;
 }else{
  struct sp132_preferences old;struct sp132_receipt receipt;
  if(stage)*stage=OS132_FINISH_PREF_READ;
  rc=sp132_read(fs,&old,&receipt);if(rc!=PO64_OK&&rc!=PO64_END)return rc;
  if(stage)*stage=OS132_FINISH_PREF_COMMIT;
  rc=sp132_commit(fs,receipt,p);if(rc!=PO64_OK)return rc;
  if(stage)*stage=OS132_FINISH_CREATE;
  rc=ac132_create(fs,gate,now,crypto,0,login,AC132_ADMIN,&created);
 }
 if(rc!=PO64_OK)return rc;
 if(stage)*stage=OS132_FINISH_IDENTITY;
 if(created.role!=AC132_ADMIN||!created.account_id||!created.profile_id)return PO64_CORRUPT;
 *out=created;if(stage)*stage=OS132_FINISH_DONE;return PO64_OK;
}
enum po64_status os132_finish(struct po64_service *fs,struct po64_snapshot expected,
 struct ac132_gate *gate,uint64_t now,const struct ac132_crypto *crypto,const struct sp132_preferences *p,
 const struct ac132_login *login,struct ac132_identity *out){
 return os132_finish_diagnose(fs,expected,gate,now,crypto,p,login,out,0);
}
enum po64_status os132_enter(struct po64_service *fs,struct usr_runtime *u,struct ac132_gate *gate,uint64_t now,
 const struct ac132_crypto *crypto,const struct ac132_login *login,uint32_t *session){
 if(!fs||!u||!gate||!login||!session)return PO64_INVALID;
 struct os132_state state;enum po64_status rc=os132_probe(fs,&state);
 if(rc!=PO64_OK)return rc;
 if(state.phase!=OS132_READY)return PO64_DENIED;
 return ac132_enter_session(fs,u,gate,now,crypto,login,session);
}
enum po64_status os132_select(struct po64_service *fs,struct po64_snapshot expected,uint64_t ordinal,struct os132_selection *out){
 if(!fs||!out)return PO64_INVALID;
 struct os132_state state;enum po64_status rc=os132_probe(fs,&state);
 if(rc!=PO64_OK)return rc;
 if(state.snapshot.mount!=expected.mount||state.snapshot.sequence!=expected.sequence)return PO64_STALE;
 return os132_select_probed(fs,&state,ordinal,out);
}
enum po64_status os132_select_probed(struct po64_service *fs,const struct os132_state *state,uint64_t ordinal,struct os132_selection *out){
 if(!fs||!state||!out)return PO64_INVALID;
 if(fs->namespace_root||state->phase!=OS132_READY)return PO64_DENIED;
 struct po64_snapshot expected=state->snapshot;
 if(!po64_snapshot_available(fs,expected))return PO64_STALE;
 /* The trusted probe already read and validated these summaries. This
  * is only a display optimization; entry/create perform a fresh probe. */
 if(ordinal>=state->ready_count)return PO64_END;
 if(ordinal<2){
  const struct ac132_summary *row=&state->preview[ordinal];
  if(!row->ready||!row->identity.account_id||!row->identity.profile_id)return PO64_CORRUPT;
  *out=(struct os132_selection){expected,ordinal,*row};return PO64_OK;
 }
 uint64_t ready=0;
 for(uint64_t i=0;;i++){
  struct ac132_summary row;enum po64_status rc=ac132_list(fs,expected,i,&row);
  if(rc!=PO64_OK)return rc;
  if(row.ready){if(ready==ordinal){*out=(struct os132_selection){expected,ordinal,row};return PO64_OK;}++ready;}
  if(i==UINT64_MAX)return PO64_CORRUPT;
 }
}
enum po64_status os132_enter_selected(struct po64_service *fs,struct usr_runtime *u,struct ac132_gate *gate,uint64_t now,
 const struct ac132_crypto *crypto,const struct os132_selection *selected,uint32_t locked_session,struct ac132_secret password,uint32_t *session){
 if(!fs||!u||!gate||!selected||!session||!u->ready||!selected->account.identity.account_id||!selected->account.ready)return PO64_INVALID;
 if(u->selected_session)return PO64_BUSY;
 struct os132_selection actual;enum po64_status rc=os132_select(fs,selected->snapshot,selected->ordinal,&actual);
 if(rc!=PO64_OK)return rc;
 if(actual.account.identity.account_id!=selected->account.identity.account_id)return PO64_STALE;
 if(locked_session){
  const struct usr_session *s=usr_find(u,locked_session);
  if(!s||s->state!=USR_LOCKED||s->account_id!=actual.account.identity.account_id)return PO64_DENIED;
 }
 struct ac132_login login={actual.account.name,password};
 return ac132_enter_session(fs,u,gate,now,crypto,&login,session);
}

enum po64_status os132_boot_inspect(struct pv64_volume *v,struct bs_service *b,uint64_t generation,uint64_t owner,
 const struct pv64_geometry *g,struct pp64_stream_workspace *w,struct dc64_node *nodes,size_t n,
 struct sfs64_run *runs,size_t nr,uint64_t sequence,enum os132_phase *out){
 if(!v||!b||!out||!sequence)return PO64_INVALID;
 if(v->attached||v->objects.active||v->objects.busy)return PO64_BUSY;
 enum po64_status rc=pv64_mount(v,b,generation,owner,g,false,w,nodes,n,runs,0,nr);
 struct os132_state state;
 if(rc==PO64_OK){
  if(v->objects.pair.sequence!=sequence)rc=PO64_STALE;
  else rc=os132_probe(&v->objects,&state);
 }
 /* A failed partial mount may still own grants. Retire only this volume,
  * never detach the caller's device or reset its capability serial. */
 enum po64_status closed=pv64_close(v);
 if(closed!=PO64_OK)return closed;
 if(rc!=PO64_OK)return rc;
 if(v->attached||v->objects.active)return PO64_CORRUPT;
 *out=state.phase;return PO64_OK;
}

uint32_t os132_bound_session(const struct po64_service *fs,const struct usr_runtime *u){
 if(!fs||!u||!fs->active||!fs->writable||!fs->namespace_root||!fs->namespace_account||!fs->namespace_session)return 0;
 const struct usr_session *v=usr_find(u,u->selected_session);
 return v&&v->state==USR_ACTIVE&&fs->namespace_session==v->id&&fs->namespace_account==v->account_id?v->id:0;
}

bool os132_setup_region(const char *s,uint8_t out[2]){
 if(!s||!out||!s[0]||!s[1]||s[2])return false;
 uint8_t a=(uint8_t)s[0],b=(uint8_t)s[1];
 if(a>='a'&&a<='z')a-=32;
 if(b>='a'&&b<='z')b-=32;
 if(a<'A'||a>'Z'||b<'A'||b>'Z')return false;
 out[0]=a;out[1]=b;return true;
}
bool os132_setup_offset(const char *s,int16_t *out){
 if(!s||!out)return false;
 bool negative=*s=='-';if(negative||*s=='+')++s;
 if(!*s)return false;
 unsigned value=0,digits=0;
 for(;*s;++s){if(*s<'0'||*s>'9'||++digits>3)return false;value=value*10+(unsigned)(*s-'0');}
 if(value>(negative?720u:840u))return false;
 *out=(int16_t)(negative?-(int)value:(int)value);return true;
}
bool os132_setup_name(const char *s){
 if(!s)return false;
 struct sd64_key k={.parent=1};
 while(s[k.length]){if(k.length==AC132_NAME_MAX)return false;k.name[k.length]=(uint8_t)s[k.length];++k.length;}
 return k.length&&sd64_key_valid(&k)&&k.name[0]!=' '&&k.name[k.length-1]!=' ';
}

size_t os132_setup_key_utf8(unsigned key,bool russian,uint8_t out[3]){
 static const char normal[]="\0\0" "1234567890-=\0\0" "qwertyuiop[]\0\0" "asdfghjkl;'`\0\\" "zxcvbnm,./\0\0\0 ";
 static const char shifted[]="\0\0" "!@#$%^&*()_+\0\0" "QWERTYUIOP{}\0\0" "ASDFGHJKL:\"~\0|" "ZXCVBNM<>?\0\0\0 ";
 static const uint16_t ru[0x3a]={[0x10]=0x439,0x446,0x443,0x43a,0x435,0x43d,0x433,0x448,0x449,0x437,0x445,0x44a,
  [0x1e]=0x444,0x44b,0x432,0x430,0x43f,0x440,0x43e,0x43b,0x434,0x436,0x44d,0x451,
  [0x2c]=0x44f,0x447,0x441,0x43c,0x438,0x442,0x44c,0x431,0x44e};
 static const uint16_t digits[]={ '!', '"', 0x2116, ';', '%', ':', '?', '*', '(', ')' };
 if(!out)return 0;
 bool shift=(key&0x400u)!=0;key&=~0x400u;
 if(key>=sizeof normal-1)return 0;
 uint32_t c=(uint8_t)(shift?shifted[key]:normal[key]);
 if(russian){
  if(ru[key])c=shift?(ru[key]==0x451?0x401:ru[key]-32u):ru[key];
  else if(shift&&key>=2&&key<=11)c=digits[key-2];
  else if(key==0x35)c=shift?',':'.';
  else if(key==0x2b)c=shift?'/':'\\';
 }
 if(!c)return 0;
 if(c<128){out[0]=(uint8_t)c;return 1;}
 if(c<2048){out[0]=(uint8_t)(0xc0|(c>>6));out[1]=(uint8_t)(0x80|(c&63));return 2;}
 out[0]=(uint8_t)(0xe0|(c>>12));out[1]=(uint8_t)(0x80|((c>>6)&63));out[2]=(uint8_t)(0x80|(c&63));return 3;
}

enum po64_status os132_leave(struct pv64_volume *v,struct usr_runtime *u,bool logout,uint64_t *sequence,uint32_t *locked){
 if(!v||!u||!sequence||!locked)return PO64_INVALID;
 struct po64_service *fs=&v->objects;
 uint32_t sid=os132_bound_session(fs,u);
 if(!sid||!v->attached||!v->block)return PO64_DENIED;
 if(fs->busy||fs->reader||fs->writer||fs->copy||v->block->busy)return PO64_BUSY;
 if(logout)for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid&&usr_owner_records_const(u)[i].session_id==sid)return PO64_BUSY;
 struct po64_snapshot snap;enum po64_status rc=po64_snapshot(fs,&snap);if(rc!=PO64_OK)return rc;
 if(usr_lock(u)!=USR_OK)return PO64_DENIED;
 rc=pv64_close(v);if(rc!=PO64_OK)return rc;
 if(logout&&usr_close(u,sid)!=USR_OK)return PO64_CORRUPT;
 *sequence=snap.sequence;*locked=logout?0:sid;return PO64_OK;
}
enum po64_status os132_machine_storage_ready_extra(const struct pv64_volume *v,const struct usr_runtime *u,bool allow_parked,const struct pv64_volume *extra){
 if(!v||!u||!u->ready||!v->attached||!v->block||!v->generation)return PO64_INVALID;
 const struct po64_service *fs=&v->objects;
 if(!fs->active||!fs->writable||fs->block!=v->block)return PO64_DENIED;
 if(fs->busy||fs->reader||fs->writer||fs->copy||v->block->busy)return PO64_BUSY;
 uint32_t sid=os132_bound_session(fs,u);
 if(u->selected_session){if(!sid)return PO64_DENIED;}
 else if(fs->namespace_root||fs->namespace_account||fs->namespace_session)return PO64_DENIED;
 /* Even an empty parked desktop needs explicit terminal confirmation. */
 for(size_t i=0;i<u->session_capacity;i++)if(u->sessions[i].id&&u->sessions[i].id!=sid){
  if(u->sessions[i].state!=USR_LOCKED)return PO64_CORRUPT;
  if(!allow_parked)return PO64_BUSY;
 }
 if(extra){
  const struct po64_service *e=&extra->objects;
  if(extra==v||!extra->attached||extra->block!=v->block||!extra->generation||extra->generation==v->generation||
     !e->active||!e->writable||e->block!=v->block||e->namespace_root||e->namespace_account||e->namespace_session)return PO64_DENIED;
  if(e->busy||e->reader||e->writer||e->copy)return PO64_BUSY;
  if(!po64_snapshot_available(e,(struct po64_snapshot){e->mount_id,e->pair.sequence}))return PO64_STALE;
 }
 unsigned devices=0;
 for(unsigned i=0;i<bs_device_capacity(v->block);i++){
  const struct bs_device *d=bs_device_at(v->block,i);
  if(!d->generation)continue;
  if((d->generation!=v->generation&&(!extra||d->generation!=extra->generation))||d->recovery)return PO64_DENIED;
  ++devices;
 }
 if(devices!=(extra?2u:1u))return PO64_STALE;
 /* A second broker's live grant must not be silently detached. */
 for(unsigned i=0;i<bs_grant_capacity(v->block);i++){
  const struct bs_grant *g=bs_grant_at(v->block,i);
  if(!g->token)continue;
  const struct pv64_volume *owner=g->generation==v->generation?v:extra;
  if(!owner||g->generation!=owner->generation||g->owner!=owner->layout.owner||
     (g->token!=owner->layout.receipt&&g->token!=owner->layout.dir&&g->token!=owner->layout.inode&&g->token!=owner->layout.data))return PO64_BUSY;
 }
 return PO64_OK;
}
enum po64_status os132_machine_storage_ready(const struct pv64_volume *v,const struct usr_runtime *u,bool allow_parked){
 return os132_machine_storage_ready_extra(v,u,allow_parked,0);
}
enum po64_status os132_machine_ready_confirmed(const struct pv64_volume *v,const struct usr_runtime *u,bool allow_parked){
 enum po64_status rc=os132_machine_storage_ready(v,u,allow_parked);if(rc!=PO64_OK)return rc;
 for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid)return PO64_BUSY;
 return PO64_OK;
}
enum po64_status os132_machine_ready(const struct pv64_volume *v,const struct usr_runtime *u){
 return os132_machine_ready_confirmed(v,u,false);
}
enum po64_status os132_machine_retire_confirmed(struct pv64_volume *v,struct usr_runtime *u,bool allow_parked){
 enum po64_status rc=os132_machine_ready_confirmed(v,u,allow_parked);if(rc!=PO64_OK)return rc;
 struct bs_service *b=v->block;uint64_t generation=v->generation;
 if(u->selected_session){uint64_t seq;uint32_t locked;rc=os132_leave(v,u,true,&seq,&locked);}
 else {struct po64_snapshot snap;rc=po64_snapshot(&v->objects,&snap);if(rc==PO64_OK)rc=pv64_close(v);}
 if(rc!=PO64_OK)return rc;
 if(bs_detach(b,generation)!=BS_OK)return PO64_CORRUPT;
 /* usr_close may compact storage, so never retain a pointer or index. */
 for(;;){
  uint32_t id=0;
  for(size_t i=0;i<u->session_capacity;i++)if(u->sessions[i].id){id=u->sessions[i].id;break;}
  if(!id)break;
  if(!allow_parked||usr_close(u,id)!=USR_OK)return PO64_CORRUPT;
 }
 return PO64_OK;
}
enum po64_status os132_machine_retire(struct pv64_volume *v,struct usr_runtime *u){
 return os132_machine_retire_confirmed(v,u,false);
}
enum po64_status os132_create_selected(struct po64_service *fs,struct usr_runtime *u,struct ac132_gate *gate,uint64_t now,
 const struct ac132_crypto *crypto,const struct os132_selection *selected,struct ac132_secret password,const struct ac132_login *user,enum ac132_role role,struct ac132_identity *out){
 if(!fs||!u||!u->ready||!gate||!selected||!user||!out)return PO64_INVALID;
 if(u->selected_session)return PO64_BUSY;
 struct os132_selection actual;enum po64_status rc=os132_select(fs,selected->snapshot,selected->ordinal,&actual);
 if(rc!=PO64_OK)return rc;
 if(actual.account.identity.account_id!=selected->account.identity.account_id)return PO64_STALE;
 if(actual.account.identity.role!=AC132_ADMIN)return PO64_DENIED;
 struct ac132_login admin={actual.account.name,password};
 return ac132_create(fs,gate,now,crypto,&admin,user,role,out);
}
