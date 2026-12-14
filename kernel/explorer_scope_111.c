#include <styleos/explorer_scope_111.h>
static bool identity(const struct usr_runtime *u,uint32_t pid,uint64_t handle,uint64_t root,uint32_t *session){
 if(!u||!u->ready||!u->processes||!pid||!handle||!root||(root&4095u))return false;
 struct pr_entry p_copy;
 const struct pr_entry *p=pr_copy(u->processes,pid,&p_copy)?&p_copy:0;
 if(!p||p->type!=PR_NATIVE_USER||(p->state!=PR_READY&&p->state!=PR_RUNNING&&p->state!=PR_WAITING)||
    p->scheduler_handle!=handle||p->page_root!=root)return false;
 struct usr_principal principal;
 if(usr_resolve_principal(u,pid,handle,true,&principal)!=USR_OK)return false;
 *session=principal.session_id;return true;
}
static bool profile_bound(const struct po64_service *fs,const struct usr_runtime *u,uint32_t session){
 if(!fs->namespace_account)return true;
 const struct usr_session *v=usr_find(u,session);
 return fs->namespace_session==session&&v&&v->account_id==fs->namespace_account;
}
static bool separated(const void *a,size_t n,const void *b,size_t m){
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 return a&&b&&n<=UINTPTR_MAX-x&&m<=UINTPTR_MAX-y&&(x+n<=y||y+m<=x);
}
void ex111_close(struct ex111_scope *s){if(s)*s=(struct ex111_scope){0};}
bool ex111_authorized(const struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root){
 uint32_t session=0;
 return s&&s->active&&s->fs&&s->depth&&s->directory_root&&s->current&&
  identity(s->users,pid,handle,root,&session)&&profile_bound(s->fs,s->users,session)&&pid==s->owner.pid&&
  handle==s->owner.handle&&root==s->owner.root&&session==s->owner.session;
}
static enum po64_status check(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root){
 if(!s||!s->active||!s->fs||!s->users||!s->depth||!s->directory_root||!s->current)return PO64_INVALID;
 uint32_t session=0;
 if(!identity(s->users,pid,handle,root,&session)||pid!=s->owner.pid||
    handle!=s->owner.handle||root!=s->owner.root||session!=s->owner.session||!profile_bound(s->fs,s->users,session))return PO64_DENIED;
 struct po64_snapshot now;
 enum po64_status rc=po64_snapshot(s->fs,&now);
 if(rc!=PO64_OK)return rc;
 return now.mount==s->snapshot.mount&&now.sequence==s->snapshot.sequence?PO64_OK:PO64_STALE;
}
enum po64_status ex111_open(struct ex111_scope *s,struct po64_service *fs,const struct usr_runtime *u,
 uint32_t pid,uint64_t handle,uint64_t root,uint64_t approved_directory){
 if(!s||!fs||!u||!approved_directory||s->active||
    !separated(s,sizeof *s,fs,sizeof *fs)||!separated(s,sizeof *s,u,sizeof *u)||
    !separated(s,sizeof *s,u->processes,sizeof *u->processes)||!usr_storage_separate(u,s,sizeof *s))return PO64_INVALID;
 uint32_t session=0;
 if(!identity(u,pid,handle,root,&session)||!profile_bound(fs,u,session))return PO64_DENIED;
 struct po64_snapshot snap;
 enum po64_status rc=po64_snapshot(fs,&snap);
 if(rc!=PO64_OK)return rc;
 struct po64_row row;
 rc=po64_child_at(fs,snap,approved_directory,0,&row);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 *s=(struct ex111_scope){.fs=fs,.users=u,.owner={pid,session,handle,root},
  .snapshot=snap,.directory_root=approved_directory,.current=approved_directory,.depth=1,.active=true};
 return PO64_OK;
}
enum po64_status ex111_row(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,uint64_t ordinal,struct po64_row *out){
 enum po64_status rc=check(s,pid,handle,root);
 if(rc!=PO64_OK)return rc;
 if(!separated(out,sizeof *out,s,sizeof *s)||!separated(out,sizeof *out,s->fs,sizeof *s->fs)||
    !separated(out,sizeof *out,s->users,sizeof *s->users)||
    !separated(out,sizeof *out,s->users->processes,sizeof *s->users->processes)||!usr_storage_separate(s->users,out,sizeof *out))return PO64_INVALID;
 return po134_visible_child(s->fs,s->snapshot,s->current,ordinal,out);
}
enum po64_status ex111_enter(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,uint64_t ordinal){
 struct po64_row row;
 enum po64_status rc=ex111_row(s,pid,handle,root,ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
 if(s->depth==UINT64_MAX||row.entry.key.parent!=s->current||row.entry.target==s->current||row.entry.target==s->directory_root)return PO64_CORRUPT;
 s->current=row.entry.target;++s->depth;return PO64_OK;
}
enum po64_status ex111_up(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root){
 enum po64_status rc=check(s,pid,handle,root);
 if(rc!=PO64_OK)return rc;
 if(s->depth==1)return PO64_DENIED;
 struct po132_route route;
 rc=po132_directory_route(s->fs,s->snapshot,s->directory_root,s->current,1,&route);
 if(rc!=PO64_OK)return rc;
 if(route.depth!=s->depth)return PO64_STALE;
 s->current=route.ancestor;--s->depth;return PO64_OK;
}

enum po64_status ex111_capture_path(struct ex111_scope *s,struct ex111_path *out){
 if(!s||!out||!separated(s,sizeof *s,out,sizeof *out))return PO64_INVALID;
 const struct nf85_owner o=s->owner;enum po64_status rc=check(s,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;
 if(!separated(out,sizeof *out,s->fs,sizeof *s->fs)||!separated(out,sizeof *out,s->users,sizeof *s->users)||
    !separated(out,sizeof *out,s->users->processes,sizeof *s->users->processes)||!usr_storage_separate(s->users,out,sizeof *out))return PO64_INVALID;
 struct po132_route route;rc=po132_directory_route(s->fs,s->snapshot,s->directory_root,s->current,0,&route);
 if(rc!=PO64_OK)return rc;
 if(route.depth!=s->depth)return PO64_STALE;
 struct ex111_path p={.root=s->directory_root,.current=s->current,.depth=s->depth};
 for(unsigned i=0;i<32;i++)p.proof[i]=route.proof[i];
 *out=p;return PO64_OK;
}
enum po64_status ex111_restore_path(struct ex111_scope *s,const struct ex111_path *p){
 if(!s||!p||!p->root||!p->current||!p->depth)return PO64_INVALID;
 const struct nf85_owner o=s->owner;enum po64_status rc=check(s,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;
 if(s->depth!=1||s->current!=s->directory_root||s->directory_root!=p->root)return PO64_DENIED;
 struct po132_route route;rc=po132_directory_route(s->fs,s->snapshot,p->root,p->current,0,&route);
 if(rc==PO64_DENIED||rc==PO64_INVALID)return PO64_STALE;
 if(rc!=PO64_OK)return rc;
 if(route.depth!=p->depth)return PO64_STALE;
 for(unsigned i=0;i<32;i++)if(route.proof[i]!=p->proof[i])return PO64_STALE;
 s->current=p->current;s->depth=p->depth;return PO64_OK;
}

enum po64_status ex161_follow_path(struct ex111_scope *s,const struct ex111_path *p){
 if(!s||!p||!p->root||!p->current||!p->depth)return PO64_INVALID;
 const struct nf85_owner o=s->owner;enum po64_status rc=check(s,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;
 if(p->root!=s->directory_root||p->depth<=s->depth)return PO64_DENIED;
 uint64_t distance=p->depth-s->depth;
 struct po132_route route;
 rc=po132_directory_route(s->fs,s->snapshot,p->root,p->current,distance,&route);
 if(rc==PO64_DENIED||rc==PO64_INVALID)return PO64_STALE;
 if(rc!=PO64_OK)return rc;
 if(route.depth!=p->depth||route.ancestor!=s->current)return PO64_STALE;
 for(unsigned i=0;i<32;++i)if(route.proof[i]!=p->proof[i])return PO64_STALE;
 if(!route.child)return PO64_CORRUPT;
 s->current=route.child;++s->depth;return PO64_OK;
}
enum po64_status ex161_path_label(struct ex111_scope *s,struct po64_row *out,uint64_t *ordinal){
 if(!s||!out||!ordinal||!separated(out,sizeof *out,ordinal,sizeof *ordinal))return PO64_INVALID;
 const struct nf85_owner o=s->owner;enum po64_status rc=check(s,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;
 if(!separated(out,sizeof *out,s,sizeof *s)||!separated(out,sizeof *out,s->fs,sizeof *s->fs)||
    !separated(out,sizeof *out,s->users,sizeof *s->users)||!separated(out,sizeof *out,s->users->processes,sizeof *s->users->processes)||
    !usr_storage_separate(s->users,out,sizeof *out)||!separated(ordinal,sizeof *ordinal,s,sizeof *s)||
    !separated(ordinal,sizeof *ordinal,s->fs,sizeof *s->fs)||!separated(ordinal,sizeof *ordinal,s->users,sizeof *s->users)||
    !separated(ordinal,sizeof *ordinal,s->users->processes,sizeof *s->users->processes)||!usr_storage_separate(s->users,ordinal,sizeof *ordinal))return PO64_INVALID;
 if(s->depth==1)return PO64_END;
 struct po132_route route;
 rc=po132_directory_route(s->fs,s->snapshot,s->directory_root,s->current,1,&route);
 if(rc!=PO64_OK)return rc;
 if(route.depth!=s->depth)return PO64_STALE;
 uint64_t first=0;
 for(;;){
  struct po64_row rows[PO64_PAGE_MAX];size_t count=0;
  rc=po134_visible_children(s->fs,s->snapshot,route.ancestor,first,rows,PO64_PAGE_MAX,&count);
  if(rc!=PO64_OK)return rc;
  for(size_t i=0;i<count;++i)if(rows[i].entry.target==s->current){
   if(rows[i].entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
   if(first>UINT64_MAX-i)return PO64_CORRUPT;
   *out=rows[i];*ordinal=first+i;return PO64_OK;
  }
  if(count<PO64_PAGE_MAX||first>UINT64_MAX-count)return PO64_STALE;
  first+=count;
 }
}

enum po64_status ex168_bind_move_provider(struct ex111_scope *s,ex168_move_provider provider,void *context){
 if(!s||!provider||!context||s->move_provider||!s->edit_allowed)return PO64_INVALID;
 const struct nf85_owner o=s->owner;
 enum po64_status rc=check(s,o.pid,o.handle,o.root);
 if(rc!=PO64_OK)return rc;
 if(!s->fs->namespace_account||!s->fs->namespace_root||!s->fs->namespace_session)return PO64_DENIED;
 s->move_provider=provider;s->move_context=context;return PO64_OK;
}
static enum po64_status move_regular(struct ex111_scope *s,const struct po64_row *row,const struct sd64_key *dest){
 if(s->move_provider)return s->move_provider(s->move_context,s->fs,s->users,row,dest);
 return po64_change_file(s->fs,s->snapshot,row,dest);
}
enum po64_status ex119_allow_edit(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root){
 enum po64_status rc=check(s,pid,handle,root);
 if(rc!=PO64_OK)return rc;
 if(!s->fs->writable||!s->fs->pair.id_floor)return PO64_DENIED;
 s->edit_allowed=true;return PO64_OK;
}
enum po64_status ex119_refresh(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root){
 if(!ex111_authorized(s,pid,handle,root))return PO64_DENIED;
 struct po64_snapshot now;
 enum po64_status rc=po64_snapshot(s->fs,&now);
 if(rc!=PO64_OK)return rc;
 if(now.mount!=s->snapshot.mount||!s->fs->pair.id_floor||now.sequence<s->snapshot.sequence)return PO64_STALE;
 struct po64_row row;
 rc=po64_child_at(s->fs,now,s->directory_root,0,&row);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 s->snapshot=now;s->clip_op=0;s->clip=(struct po64_row){0};
 s->current=s->directory_root;s->depth=1;return PO64_OK;
}
static enum po64_status plan_regular(struct ex111_scope *s,const struct po64_row *row,
 const struct sd64_key *dest,struct ex178_move_plan *out){
 if(row->entry.kind!=SD64_FILE)return PO64_END;
 if(!sd64_compare(&row->entry.key,dest))return PO64_INVALID;
 struct po64_row occupied;enum po64_status rc=po159_lookup(s->fs,s->snapshot,dest,&occupied);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 if(!po64_snapshot_available(s->fs,s->snapshot))return PO64_STALE;
 *out=(struct ex178_move_plan){.at=s->snapshot,.owner=s->owner,.source=*row,.destination=*dest};
 return PO64_OK;
}
static enum po64_status edit_start(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,
 unsigned op,uint64_t ordinal,uint64_t expected_id,uint64_t expected_revision,
 unsigned ancestor,const uint8_t *name,size_t name_bytes,struct po131_tree *job,struct pp131_copy *file,bool replace,
 struct ex178_move_plan *plan){
 if(op<EX119_FILE||op>EX131_PASTE)return PO64_INVALID;
 if(plan&&op!=EX119_RENAME&&op!=EX119_MOVE_UP&&op!=EX131_PASTE)return PO64_END;
 if(replace&&(!file||!expected_revision||(op!=EX131_COPY_FILE&&op!=EX131_PASTE)))return PO64_INVALID;
 enum po64_status rc=check(s,pid,handle,root);
 if(rc!=PO64_OK)return rc;
 /* A COPY mark only captures an exact visible row; it never grants
  * write access. All mutations and CUT still require the edit grant. */
 if(op!=EX131_MARK_COPY&&(!s->edit_allowed||!s->fs->writable||!s->fs->pair.id_floor))return PO64_DENIED;
 bool create=op==EX119_FILE||op==EX119_DIRECTORY;
 bool remove=op==EX119_DELETE;
 bool move=op==EX119_MOVE_UP;
 if(create?(ordinal||expected_id||expected_revision):expected_id<2)return PO64_INVALID;
 if(move?(ancestor>=s->depth-1):ancestor!=0)return PO64_INVALID;
 if(remove?(name||name_bytes):(!name||!name_bytes||name_bytes>SD64_NAME))return PO64_INVALID;
 struct sd64_key dest={.parent=s->current};
 if(move){struct po132_route route;rc=po132_directory_route(s->fs,s->snapshot,s->directory_root,s->current,s->depth-1-ancestor,&route);
  if(rc!=PO64_OK)return rc;
  if(route.depth!=s->depth)return PO64_STALE;
  dest.parent=route.ancestor;}

 if(!remove){
  dest.length=(uint8_t)name_bytes;
  for(size_t i=0;i<name_bytes;++i)dest.name[i]=name[i];
  if(!sd64_key_valid(&dest))return PO64_INVALID;
  if(po134_stage_name(&dest))return PO64_DENIED;
 }
 if(op==EX131_MARK_COPY||op==EX131_MARK_MOVE){
  struct po64_row row;
  s->clip_op=0;s->clip=(struct po64_row){0};
  rc=ex111_row(s,pid,handle,root,ordinal,&row);
  if(rc!=PO64_OK)return rc;
  if(row.entry.target!=expected_id||row.revision!=expected_revision)return PO64_STALE;
  if(row.entry.kind!=SD64_FILE&&row.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
  if(row.entry.key.length!=name_bytes)return PO64_STALE;
  for(size_t i=0;i<name_bytes;++i)if(row.entry.key.name[i]!=name[i])return PO64_STALE;
  s->clip=row;s->clip_at=s->snapshot;s->clip_ordinal=ordinal;s->clip_op=op;
  return PO64_OK;
 }
 if(op==EX131_PASTE){
  if(!s->clip_op||s->clip_at.mount!=s->snapshot.mount||s->clip_at.sequence!=s->snapshot.sequence||
     s->clip_ordinal!=ordinal||s->clip.entry.target!=expected_id||s->clip.revision!=expected_revision)return PO64_STALE;
  struct po64_row row;
  rc=po134_visible_child(s->fs,s->snapshot,s->clip.entry.key.parent,ordinal,&row);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(row.entry.target!=expected_id||row.revision!=expected_revision||row.entry.kind!=s->clip.entry.kind||
     row.bytes!=s->clip.bytes||row.entry.key.length!=s->clip.entry.key.length)return PO64_STALE;
  for(unsigned i=0;i<row.entry.key.length;++i)if(row.entry.key.name[i]!=s->clip.entry.key.name[i])return PO64_STALE;
  if(replace&&(row.entry.kind!=SD64_FILE||s->clip_op!=EX131_MARK_COPY))return PO64_DENIED;
  if(plan)return s->clip_op==EX131_MARK_MOVE?plan_regular(s,&row,&dest,plan):PO64_END;
  if(row.entry.kind==SD64_DIRECTORY){
   rc=s->clip_op==EX131_MARK_COPY?(job?(file?po131_tree_stream_begin(s->fs,s->snapshot,&row,&dest,job):po131_tree_begin(s->fs,s->snapshot,&row,&dest,job)):po131_copy_tree(s->fs,s->snapshot,&row,&dest)):
      po64_change_directory(s->fs,s->snapshot,&row,&dest);
  }else if(row.entry.kind==SD64_FILE)rc=s->clip_op==EX131_MARK_COPY?(file?(replace?po131_file_replace_begin(s->fs,s->snapshot,&row,&dest,file):po131_file_begin(s->fs,s->snapshot,&row,&dest,file)):po64_copy_file(s->fs,s->snapshot,&row,&dest,0)):
     move_regular(s,&row,&dest);
  else return PO64_CORRUPT;
 }else if(create){
  rc=op==EX119_FILE?po64_create_empty(s->fs,s->snapshot,&dest,0):
     po64_mkdir(s->fs,s->snapshot,&dest,0);
 }else{
  struct po64_row row;
  rc=ex111_row(s,pid,handle,root,ordinal,&row);
  if(rc!=PO64_OK)return rc;
  if(row.entry.target!=expected_id||row.revision!=expected_revision)return PO64_STALE;
  if(plan)return plan_regular(s,&row,&dest,plan);
  if(op==EX131_COPY_FILE){
   if(row.entry.kind!=SD64_FILE)return PO64_DENIED;
   rc=file?(replace?po131_file_replace_begin(s->fs,s->snapshot,&row,&dest,file):po131_file_begin(s->fs,s->snapshot,&row,&dest,file)):po64_copy_file(s->fs,s->snapshot,&row,&dest,0);
  }else if(row.entry.kind==SD64_FILE)rc=remove?po64_change_file(s->fs,s->snapshot,&row,0):move_regular(s,&row,&dest);
  else if(row.entry.kind==SD64_DIRECTORY)rc=remove?po162_remove_tree(s->fs,s->snapshot,&row):po64_change_directory(s->fs,s->snapshot,&row,&dest);
  else return PO64_CORRUPT;
 }
 /* A successful broker commit already published the validated new pair.
  * Current directory and ancestors are not editable from this operation.
  * No extra I/O that could turn a durable success into an apparent failure. */
 if(rc==PO64_OK){s->snapshot.sequence=s->fs->pair.sequence;s->clip_op=0;s->clip=(struct po64_row){0};}
 return rc;
}
enum po64_status ex131_edit_start(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,
 unsigned op,uint64_t ordinal,uint64_t expected_id,uint64_t expected_revision,
 unsigned ancestor,const uint8_t *name,size_t name_bytes,struct po131_tree *job,struct pp131_copy *file,bool replace){
 return edit_start(s,pid,handle,root,op,ordinal,expected_id,expected_revision,ancestor,name,name_bytes,job,file,replace,0);
}
enum po64_status ex178_plan_move(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,
 unsigned op,uint64_t ordinal,uint64_t expected_id,uint64_t expected_revision,
 unsigned ancestor,const uint8_t *name,size_t name_bytes,struct ex178_move_plan *out){
 if(!out)return PO64_INVALID;
 return edit_start(s,pid,handle,root,op,ordinal,expected_id,expected_revision,ancestor,name,name_bytes,0,0,false,out);
}
enum po64_status ex119_edit(struct ex111_scope *s,uint32_t pid,uint64_t handle,uint64_t root,
 unsigned op,uint64_t ordinal,uint64_t expected_id,uint64_t expected_revision,
 unsigned ancestor,const uint8_t *name,size_t name_bytes){
 return ex131_edit_start(s,pid,handle,root,op,ordinal,expected_id,expected_revision,ancestor,name,name_bytes,0,0,false);
}

/* Resolve through the existing visible-row policy before granting access.
 * The scope and broker must refer to the same mounted service and session. */
enum po64_status ex133_grant_read_named(struct ex111_scope *s,struct nf85_service *f,
 uint32_t pid,uint64_t handle,uint64_t root,struct po64_snapshot at,uint64_t directory,
 uint64_t ordinal,uint64_t id,uint64_t revision,uint64_t bytes,uint64_t *token,struct sd64_key *name){
 if(!s||!f||!token||!id||!revision||!directory||!at.mount||!at.sequence||
    !separated(s,sizeof *s,token,sizeof *token))return PO64_INVALID;
 if(!ex111_authorized(s,pid,handle,root)||!f->ready||f->fs!=s->fs||f->sessions!=s->users)return PO64_DENIED;
 if(at.mount!=s->snapshot.mount||at.sequence!=s->snapshot.sequence||directory!=s->current)return PO64_STALE;
 struct po64_row row;
 enum po64_status rc=ex111_row(s,pid,handle,root,ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_FILE||row.entry.key.parent!=directory)return PO64_DENIED;
 if(row.entry.target!=id||row.revision!=revision||row.bytes!=bytes)return PO64_STALE;
 if(name&&(!separated(name,sizeof *name,s,sizeof *s)||!separated(name,sizeof *name,f,sizeof *f)||!separated(name,sizeof *name,token,sizeof *token)))return PO64_INVALID;
 rc=nf85_grant_read(f,pid,handle,root,&row.entry.key,id,revision,token);
 if(rc==PO64_OK&&name)*name=row.entry.key;
 return rc;
}
enum po64_status ex133_grant_read(struct ex111_scope *s,struct nf85_service *f,
 uint32_t pid,uint64_t handle,uint64_t root,struct po64_snapshot at,uint64_t directory,
 uint64_t ordinal,uint64_t id,uint64_t revision,uint64_t bytes,uint64_t *token){
 return ex133_grant_read_named(s,f,pid,handle,root,at,directory,ordinal,id,revision,bytes,token,0);
}
