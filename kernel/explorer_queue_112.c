#include <styleos/explorer_queue_112.h>
#include <limits.h>
static struct ex131_volume_slot *volume_slots(struct ex112_queue *q){return q->volume_heap?q->volume_heap:q->volumes;}
static unsigned volume_capacity(const struct ex112_queue *q){return q->volume_heap?q->volume_capacity:EX115_VOLUME_MAX;}
enum po64_status ex132_set_volume_allocator(struct ex112_queue *q,struct bs_allocator a){
 if(!q||!a.allocate||!a.release)return PO64_INVALID;
 if(q->scope.active||q->state||q->volume_count||q->volume_heap||q->volume_allocator.allocate)return PO64_BUSY;
 q->volume_allocator=a;return PO64_OK;
}

static void put(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)p[i]=(uint8_t)(v>>(i*8));}
static uint64_t get(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;++i)v|=(uint64_t)p[i]<<(i*8);return v;}
static bool separate(const void *a,size_t n,const void *b,size_t m){
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 return a&&b&&n<=UINTPTR_MAX-x&&m<=UINTPTR_MAX-y&&(x+n<=y||y+m<=x);
}
static bool external(const struct ex112_queue *q,const void *p,size_t n){
 const struct ex111_scope *s=&q->scope;
 return separate(p,n,q,sizeof *q)&&(!q->volume_heap||separate(p,n,q->volume_heap,(size_t)q->volume_capacity*sizeof *q->volume_heap))&&separate(p,n,s->fs,sizeof *s->fs)&&
  separate(p,n,s->users,sizeof *s->users)&&separate(p,n,s->users->processes,sizeof *s->users->processes)&&usr_storage_separate(s->users,p,n);
}
static bool authorized(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r){
 return q&&ex111_authorized(&q->scope,p,h,r);
}
static void clear(struct ex112_queue *q){
 if(q->op==EX127_PAGE_OP){
  for(unsigned i=0;i<PO64_PAGE_MAX;++i)q->rows[i]=(struct po64_row){0};
 }
 if(q->op==EX140_PREVIEW_OP||q->op==EX153_STATE_LOAD||q->op==EX153_STATE_SAVE){
  for(unsigned i=0;i<EX151_PACKET_BYTES;++i)q->preview_packet[i]=0;
  q->preview_seen=0;q->preview_cancel=false;
  q->image_width=q->image_height=q->image_offset=q->image_next=q->image_bpp=0;
  q->image_stride=0;q->image_top=false;
 }
 po131_tree_abandon(&q->tree);
 q->paused=q->pause_seen=false;
 q->file_request=q->file_staged=q->file_cancel=q->cross_request=q->replace_request=false;
 q->count=0;
 q->state=0;q->id=0;q->op=0;q->ordinal=0;q->select_mount=0;q->result=PO64_INVALID;
 for(unsigned i=0;i<sizeof q->wire;++i)q->wire[i]=0;
 for(unsigned i=0;i<sizeof q->edit;++i)q->edit[i]=0;
}
/* Only safe supervisor retirement, never a user trap. */
static enum po64_status stop_file(struct ex112_queue *q){
 if(q->cross.active)return po131_cross_cancel(&q->cross);
 if(!q->file.writer.active)return PO64_CANCELLED;
 struct po64_service *fs=q->scope.fs;
 if(fs&&fs->copy==&q->file)return po131_file_cancel(fs,&q->file);
 return pp131_copy_cancel(&q->file)==PP64_CANCELLED?PO64_UNCERTAIN:PO64_BUSY;
}
/* The streaming preview lease is private, never a user file handle.
 * Retire before clearing the queue or switching its scope. */
static bool stop_preview(struct ex112_queue *q){
 struct po64_service *fs=q->scope.fs;
 if(q->preview_reader.active){
  if(!fs||fs->reader!=&q->preview_reader){
   if(pp96_cancel(&q->preview_reader)!=PP64_CANCELLED)return false;
  }else if(po96_cancel(fs,&q->preview_reader)!=PO64_CANCELLED)return false;
 }
 if(q->preview_token){
  if(fs&&fs->active&&fs->mount_id==q->scope.snapshot.mount){
   enum po64_status rc=po64_revoke(fs,UINT64_C(0x4000000000000000)|q->scope.owner.pid,q->preview_token);
   if(rc==PO64_BUSY)return false;
   if(rc!=PO64_OK&&rc!=PO64_DENIED&&rc!=PO64_STALE)return false;
  }
  q->preview_token=0;
 }
 return true;
}
void ex112_discard(struct ex112_queue *q){
 if(!q)return;
 if(!stop_preview(q))return;
 if(q->file.writer.active||q->cross.active){
  (void)stop_file(q);
  if(q->file.writer.active||q->cross.active)return;
 }
 q->cross_clip.active=false;q->search_poll=false;
 clear(q);ex111_close(&q->scope);q->volume=0;q->volume_ro_scratch=0;
 for(unsigned i=0;i<volume_capacity(q);++i)volume_slots(q)[i]=(struct ex131_volume_slot){0};
 if(q->volume_heap){q->volume_allocator.release(q->volume_allocator.context,q->volume_heap,(size_t)q->volume_capacity*sizeof *q->volume_heap);q->volume_heap=0;q->volume_capacity=0;}
 q->volume_count=q->volume_selected=0;
 q->state_fs=0;q->state_mount=q->state_parent=q->state_root=q->state_id=q->state_revision=q->state_container=0;q->state_loaded=false;
}
enum po64_status ex117_bind_volume(struct ex112_queue *q,struct pv64_volume *v,struct sfs64_run *scratch){
 if(!q||!v||!q->scope.active||q->scope.fs!=&v->objects||q->state||q->volume||
    !v->attached||!v->objects.active||(v->objects.writable?!!scratch:!scratch))return PO64_INVALID;
 q->volume=v;q->volume_ro_scratch=scratch;
 volume_slots(q)[0]=(struct ex131_volume_slot){v,scratch,v->generation,q->scope.snapshot.mount,q->scope.directory_root,q->scope.edit_allowed,false};
 q->volume_count=1;q->volume_selected=0;return PO64_OK;
}
/* This file lives inside the trusted profile. A user may remove it,
 * but an unrelated file or changed revision is never overwritten. */
static struct sd64_key state_key(uint64_t parent){
 return (struct sd64_key){.parent=parent,.length=21,.name=".style-explorer-state"};
}
enum po64_status ex153_bind_state(struct ex112_queue *q,uint64_t parent){
 if(!q||!q->scope.active||q->state||q->state_fs||!parent)return PO64_INVALID;
 if(!q->volume_count||q->volume_selected||q->scope.depth!=1)return PO64_DENIED;
 struct po64_service *fs=q->scope.fs;
 if(fs->namespace_account&&(parent!=fs->namespace_root||q->scope.directory_root!=parent||
    !ex111_authorized(&q->scope,q->scope.owner.pid,q->scope.owner.handle,q->scope.owner.root)))return PO64_DENIED;
 struct po64_row row;
 enum po64_status rc=po64_child_at(fs,q->scope.snapshot,parent,0,&row);
 if(rc!=PO64_OK&&rc!=PO64_END)return rc;
 q->state_fs=q->scope.fs;q->state_mount=q->scope.snapshot.mount;
 q->state_root=q->scope.directory_root;q->state_parent=parent;
 return PO64_OK;
}
/* Canonical names are resolved inside the already admitted profile.
 * The wire is metadata only; no new directory or file capability. */
static const char *const place_names[]={"Документы","Проекты","Музыка","Изображения","Видео","Загрузки","Обновления"};
static enum po64_status place_find(struct po64_service *fs,struct po64_snapshot at,uint64_t parent,const char *name,uint64_t *id){
 struct sd64_key key={.parent=parent};
 while(name[key.length]&&key.length<SD64_NAME){key.name[key.length]=(uint8_t)name[key.length];++key.length;}
 if(!key.length||name[key.length])return PO64_INVALID;
 struct po64_row row;
 enum po64_status rc=po159_lookup(fs,at,&key,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
 *id=row.entry.target;return PO64_OK;
}
enum po64_status ex154_bind_places(struct ex112_queue *q,uint64_t container){
 if(!q||!q->state_fs||q->state||q->state_container||!container)return PO64_INVALID;
 if(q->state_fs->namespace_account){
  if(container!=q->state_fs->namespace_root||container!=q->state_parent||container!=q->state_root||
     !ex111_authorized(&q->scope,q->scope.owner.pid,q->scope.owner.handle,q->scope.owner.root))return PO64_DENIED;
  q->state_container=container;return PO64_OK;
 }
 uint64_t id=0;
 enum po64_status rc=place_find(q->state_fs,q->scope.snapshot,q->state_root,"Users",&id);
 if(rc!=PO64_OK||id!=container)return PO64_DENIED;
 /* Temporary account 1 is selected by the installed supervisor. This
  * does not introduce authentication or broaden the current file scope. */
 rc=place_find(q->state_fs,q->scope.snapshot,container,"1",&id);
 if(rc!=PO64_OK||id!=q->state_parent)return PO64_DENIED;
 q->state_container=container;return PO64_OK;
}
enum po64_status ex154_submit_places(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t *id){
 if(!q||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r)||!q->state_fs||!q->state_container)return PO64_DENIED;
 if(!external(q,id,sizeof *id))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll)return PO64_DENIED;
 if(q->serial==UINT64_MAX)return PO64_FULL;
 q->id=++q->serial;q->op=EX154_PLACES;q->state=1;*id=q->id;return PO64_OK;
}
static enum po64_status places_pump(struct ex112_queue *q){
 struct po64_service *fs=q->state_fs;
 if(!fs||!fs->active||fs->mount_id!=q->state_mount)return PO64_STALE;
 struct po64_snapshot at;
 enum po64_status rc=po64_snapshot(fs,&at);
 if(rc!=PO64_OK)return rc;
 if(q->scope.fs==fs&&(at.mount!=q->scope.snapshot.mount||at.sequence!=q->scope.snapshot.sequence))return PO64_STALE;
 uint64_t id=0;
 if(fs->namespace_account){
  const struct usr_session *session=usr_find(q->scope.users,q->scope.owner.session);
  if(!session||session->state!=USR_ACTIVE||session->account_id!=fs->namespace_account||
     fs->namespace_session!=session->id||q->state_root!=fs->namespace_root||
     q->state_parent!=q->state_root||q->state_container!=q->state_root)return PO64_DENIED;
  /* V2 names only the profile root and its accessible child directories.
   * Never disclose the Users container or pretend system updates live here. */
  put(q->wire,2,4);put(q->wire+8,at.mount,8);put(q->wire+16,at.sequence,8);
  put(q->wire+24,q->state_root,8);put(q->wire+40,q->state_root,8);
  for(unsigned i=0;i<6;++i){
   rc=place_find(fs,at,q->state_root,place_names[i],&id);
   if(rc==PO64_OK)put(q->wire+48+8*i,id,8);
   else if(rc!=PO64_END&&rc!=PO64_DENIED)return rc;
  }
  return PO64_OK;
 }
 rc=place_find(fs,at,q->state_root,"Users",&id);
 if(rc!=PO64_OK||id!=q->state_container)return PO64_STALE;
 rc=place_find(fs,at,q->state_container,"1",&id);
 if(rc!=PO64_OK||id!=q->state_parent)return PO64_STALE;
 put(q->wire,1,4);put(q->wire+8,at.mount,8);put(q->wire+16,at.sequence,8);
 put(q->wire+24,q->state_root,8);put(q->wire+32,q->state_container,8);put(q->wire+40,q->state_parent,8);
 for(unsigned i=0;i<sizeof place_names/sizeof place_names[0];++i){
  id=0;rc=place_find(fs,at,i==6?q->state_root:q->state_parent,place_names[i],&id);
  if(rc==PO64_OK)put(q->wire+48+8*i,id,8);
  else if(rc!=PO64_END&&rc!=PO64_DENIED)return rc;
 }
 return PO64_OK;
}
static bool state_header_root(uint64_t root,const uint8_t *p){
 return get(p,4)==UINT32_C(0x31535845)&&(get(p+4,4)==1||get(p+4,4)==2||get(p+4,4)==3)&&get(p+8,8)==root&&
  get(p+16,4)<=3&&!get(p+20,4)&&!get(p+24,8);
}
static bool state_header(const struct ex112_queue *q,const uint8_t *p){return state_header_root(q->state_root,p);}
/* The actual Explorer state file also stores machine-specific pins, history,
 * and graph proofs. Export only bits 0 (warm palette) and 1 (tile view).
 * Import updates exactly those bytes in a fresh, fenced file revision. */
struct ex153_pref_buffer {uint8_t *p;size_t seen;};
static bool pref_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct ex153_pref_buffer *b=ctx;
 if(at!=b->seen||at>EX153_STATE_BYTES||n>EX153_STATE_BYTES-at)return false;
 for(size_t i=0;i<n;i++)b->p[at+i]=p[i];
 b->seen+=n;return true;
}
static bool pref_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const uint8_t *b=ctx;
 if(at>EX153_STATE_BYTES||n>EX153_STATE_BYTES-at)return false;
 for(size_t i=0;i<n;i++)p[i]=b[at+i];
 return true;
}
static void pref_wipe(uint8_t *p){volatile uint8_t *v=p;for(size_t i=0;i<EX153_STATE_BYTES;i++)v[i]=0;}
#define EX153_PREF_PRINCIPAL UINT64_C(0x5300000000000133)
static enum po64_status pref_load(struct po64_service *fs,struct po64_snapshot at,uint8_t *p,struct po64_row *row,bool *exists){
 if(!fs||!p||!row||!exists)return PO64_INVALID;
 if(!fs->namespace_root||!fs->namespace_account||!fs->namespace_session||!fs->namespace_parent)return PO64_DENIED;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 struct sd64_key k=state_key(fs->namespace_root);
 enum po64_status rc=po159_lookup(fs,at,&k,row);
 if(rc==PO64_END){
  pref_wipe(p);put(p,UINT32_C(0x31535845),4);put(p+4,2,4);put(p+8,fs->namespace_root,8);*exists=false;return PO64_OK;
 }
 if(rc!=PO64_OK)return rc;
 if(row->entry.kind!=SD64_FILE||row->bytes!=EX153_STATE_BYTES)return PO64_CORRUPT;
 uint64_t token;rc=po64_grant(fs,EX153_PREF_PRINCIPAL,&k,row->entry.target,row->revision,&token);
 if(rc!=PO64_OK)return rc;
 struct ex153_pref_buffer b={p,0};rc=po64_read(fs,EX153_PREF_PRINCIPAL,token,pref_sink,&b);
 enum po64_status retired=po64_revoke(fs,EX153_PREF_PRINCIPAL,token);
 if(rc!=PO64_OK)return rc;
 if(retired!=PO64_OK||b.seen!=EX153_STATE_BYTES||!state_header_root(fs->namespace_root,p))return PO64_CORRUPT;
 *exists=true;return PO64_OK;
}
enum po64_status ex153_portable_preferences(struct po64_service *fs,struct po64_snapshot at,uint8_t *p,uint32_t *flags,bool *exists){
 if(!p||!flags||!exists)return PO64_INVALID;
 struct po64_row row;bool present=false;
 enum po64_status rc=pref_load(fs,at,p,&row,&present);
 if(rc==PO64_OK){*flags=(uint32_t)get(p+16,4);*exists=present;}
 pref_wipe(p);return rc;
}
enum po64_status ex153_apply_preferences(struct po64_service *fs,struct po64_snapshot at,uint8_t *p,uint32_t flags,bool replace,bool consent){
 if(!p)return PO64_INVALID;
 enum po64_status rc=PO64_DENIED;
 if(!consent)goto done;
 if(flags>3){rc=PO64_INVALID;goto done;}
 struct po64_row row;bool exists=false;
 rc=pref_load(fs,at,p,&row,&exists);if(rc!=PO64_OK)goto done;
 if(exists&&get(p+16,4)==flags)goto done;
 if(exists&&!replace){rc=PO64_DENIED;goto done;}
 if(!po64_snapshot_available(fs,at)){rc=PO64_STALE;goto done;}
 put(p+16,flags,4);
 struct sd64_key k=state_key(fs->namespace_root);
 if(!exists)rc=po64_create_file(fs,at,&k,EX153_STATE_BYTES,pref_source,p,&row);
 else{
  uint64_t token;rc=po64_grant_access(fs,EX153_PREF_PRINCIPAL,&k,row.entry.target,row.revision,PO64_WRITE,&token);
  if(rc==PO64_OK){rc=po64_write(fs,EX153_PREF_PRINCIPAL,token,EX153_STATE_BYTES,pref_source,p);
   if(rc!=PO64_OK)(void)po64_revoke(fs,EX153_PREF_PRINCIPAL,token);}
 }
done:
 pref_wipe(p);return rc;
}
#undef EX153_PREF_PRINCIPAL
enum po64_status ex153_submit_state(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,
 bool save,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!id||(save?(!packet||n!=EX153_STATE_BYTES):(packet||n)))return PO64_INVALID;
 if(!authorized(q,p,h,r)||!q->state_fs||q->scope.fs!=q->state_fs)return PO64_DENIED;
 if(!external(q,id,sizeof *id)||(save&&(!external(q,packet,n)||!separate(packet,n,id,sizeof *id))))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll)return PO64_DENIED;
 if(save&&(!q->state_loaded||!q->state_fs->writable||q->scope.clip_op||q->cross_clip.active))return PO64_DENIED;
 if(save&&!state_header(q,packet))return PO64_INVALID;
 if(q->serial==UINT64_MAX)return PO64_FULL;
 if(save)for(size_t i=0;i<n;++i)q->preview_packet[i]=packet[i];
 q->id=++q->serial;q->op=save?EX153_STATE_SAVE:EX153_STATE_LOAD;q->state=1;*id=q->id;
 return PO64_OK;
}
static enum po64_status state_find(struct ex112_queue *q,struct po64_snapshot at,struct po64_row *row){
 struct sd64_key key=state_key(q->state_parent);
 enum po64_status rc=po159_lookup(q->state_fs,at,&key,row);
 if(rc!=PO64_OK)return rc;
 return row->entry.kind==SD64_FILE&&row->bytes==EX153_STATE_BYTES?PO64_OK:PO64_CORRUPT;
}
static bool slot_present(const struct ex131_volume_slot *);
/* Only a live, supervisor-admitted non-system device may be parked. */
static uint64_t park_device(const struct ex131_volume_slot *a){
 if(!slot_present(a)||!a->volume->block)return 0;
 const struct po64_service *fs=&a->volume->objects;
 if(fs->namespace_root||fs->namespace_account||fs->namespace_session||fs->busy||fs->reader||fs->writer||fs->copy)return 0;
 for(unsigned i=0;i<bs_device_capacity(a->volume->block);i++){
  const struct bs_device *d=bs_device_at(a->volume->block,i);
  if(d->generation==a->generation)return !d->recovery&&!d->backend.system_media?d->backend.identity:0;
 }
 return 0;
}
enum po64_status ex132_capture(struct ex112_queue *q,struct ex132_park *out){
 if(!q||!out)return PO64_INVALID;
 struct ex111_scope *s=&q->scope;const struct nf85_owner o=s->owner;
 if(!authorized(q,o.pid,o.handle,o.root)||!q->volume_count||q->volume_count>volume_capacity(q)||q->volume_selected>=q->volume_count)return PO64_DENIED;
 const struct ex131_volume_slot *primary=&volume_slots(q)[0],*selected=&volume_slots(q)[q->volume_selected];
 if(!slot_present(primary)||!slot_present(selected)||q->volume!=selected->volume||s->fs!=&selected->volume->objects||s->directory_root!=selected->root)return PO64_STALE;
 struct po64_service *personal=&primary->volume->objects;
 const struct usr_session *actor=usr_find(s->users,o.session);
 if(!actor||!personal->namespace_account||personal->namespace_account!=actor->account_id||personal->namespace_session!=o.session||
    primary->root!=personal->namespace_root||q->state_fs!=personal||q->state_root!=primary->root||q->state_parent!=primary->root||q->state_mount!=primary->mount)return PO64_DENIED;
 if(q->state||q->preview_reader.active||q->preview_token||q->file.writer.active||q->cross.active||
    q->search_poll||s->clip_op||q->cross_clip.active)return PO64_BUSY;
 uint64_t identity=q->volume_selected?park_device(selected):0;
 if(q->volume_selected&&!identity)return PO64_DENIED;
 struct po64_snapshot now;enum po64_status rc=po64_snapshot(s->fs,&now);
 if(rc!=PO64_OK)return rc;
 if(now.mount!=s->snapshot.mount||now.sequence!=s->snapshot.sequence)return PO64_STALE;
 struct ex132_park p={.owner=o,.account=personal->namespace_account,.profile=primary->root,
  .volume_slot=q->volume_selected,.volume_identity=identity,
  .edit_allowed=q->volume_selected?primary->edit:s->edit_allowed,.selected_edit=s->edit_allowed,.state_loaded=q->state_loaded,
  .state_id=q->state_id,.state_revision=q->state_revision};
 rc=ex111_capture_path(s,&p.path);if(rc!=PO64_OK)return rc;
 *out=p;return PO64_OK;
}
enum po64_status ex132_restore(struct ex112_queue *q,const struct ex132_park *p){
 if(!q||!p||!p->path.depth||(!p->volume_slot&&(p->path.root!=p->profile||p->volume_identity||p->edit_allowed!=p->selected_edit)))return PO64_INVALID;
 struct ex111_scope *s=&q->scope;const struct nf85_owner o=p->owner;
 if(!authorized(q,o.pid,o.handle,o.root)||s->owner.session!=o.session||s->depth!=1||
    s->directory_root!=p->profile||s->fs->namespace_account!=p->account||s->fs->namespace_root!=p->profile||
    q->state_fs!=s->fs||q->state_root!=p->profile||q->state_parent!=p->profile||
    s->edit_allowed!=p->edit_allowed||q->state_loaded||q->state_id||q->state_revision)return PO64_DENIED;
 if(q->state||!q->volume_count||q->volume_selected||s->clip_op||q->cross_clip.active)return PO64_BUSY;
 /* Recheck the state file revision, never import an old storage token. */
 if(p->state_loaded){
  struct po64_row row;enum po64_status rc=state_find(q,s->snapshot,&row);
  if(rc==PO64_END){if(p->state_id||p->state_revision)return PO64_STALE;}
  else if(rc!=PO64_OK)return rc;
  else if(row.entry.target!=p->state_id||row.revision!=p->state_revision)return PO64_STALE;
 }else if(p->state_id||p->state_revision)return PO64_CORRUPT;
 if(p->volume_slot>=q->volume_count)return PO64_STALE;
 const struct ex131_volume_slot *selected=&volume_slots(q)[p->volume_slot];
 struct ex111_scope next=*s;
 if(p->volume_slot){
  if(!p->volume_identity||park_device(selected)!=p->volume_identity||selected->root!=p->path.root||selected->edit!=p->selected_edit)return PO64_STALE;
  next=(struct ex111_scope){0};
  enum po64_status rc=ex111_open(&next,&selected->volume->objects,s->users,o.pid,o.handle,o.root,selected->root);
  if(rc!=PO64_OK)return rc;
  if(p->selected_edit&&(rc=ex119_allow_edit(&next,o.pid,o.handle,o.root))!=PO64_OK)return rc;
 }
 enum po64_status restored=ex111_restore_path(&next,&p->path);if(restored!=PO64_OK)return restored;
 volume_slots(q)[0].edit=p->edit_allowed;
 *s=next;q->volume_selected=p->volume_slot;q->volume=selected->volume;q->volume_ro_scratch=selected->scratch;
 q->state_loaded=p->state_loaded;q->state_id=p->state_id;q->state_revision=p->state_revision;
 return PO64_OK;
}
enum po64_status ex133_catalog_rebind(struct ex112_queue *q,struct pv64_volume *v,struct po64_snapshot old){
 if(!q||!v||!q->scope.active||!q->volume_count||q->volume_selected>=q->volume_count)return PO64_INVALID;
 struct ex131_volume_slot *a=&volume_slots(q)[0];struct po64_service *fs=&v->objects;
 if(a->volume!=v||a->generation!=v->generation||a->mount!=old.mount||a->root!=fs->namespace_root||
    q->state_fs!=fs||q->state_mount!=old.mount||q->state_root!=a->root||q->state_parent!=a->root||
    q->scope.owner.session!=fs->namespace_session||!fs->namespace_account||q->state||q->search_poll||q->scope.clip_op||q->cross_clip.active)return PO64_DENIED;
 struct po64_snapshot now;enum po64_status rc=po64_snapshot(fs,&now);if(rc!=PO64_OK)return rc;
 if(now.sequence<old.sequence||!ex111_authorized(&q->scope,q->scope.owner.pid,q->scope.owner.handle,q->scope.owner.root))return PO64_STALE;
 if(!q->volume_selected){
  if(q->scope.fs!=fs||q->scope.snapshot.mount!=old.mount||q->scope.snapshot.sequence>old.sequence||q->scope.directory_root!=a->root)return PO64_STALE;
  struct po132_route route;rc=po132_directory_route(fs,now,a->root,q->scope.current,0,&route);
  if(rc!=PO64_OK||route.depth!=q->scope.depth)return PO64_STALE;
  /* Never bless a client receipt already stale before the catalog write. */
  if(q->scope.snapshot.sequence==old.sequence)q->scope.snapshot.sequence=now.sequence;
  q->scope.snapshot.mount=now.mount;
 }
 a->mount=q->state_mount=now.mount;return PO64_OK;
}
static bool state_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct ex112_queue *q=ctx;
 if(at!=q->preview_seen||at>EX153_STATE_BYTES||n>EX153_STATE_BYTES-at)return false;
 for(size_t i=0;i<n;++i)q->preview_packet[at+i]=p[i];
 q->preview_seen+=n;return true;
}
static bool state_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct ex112_queue *q=ctx;
 if(at>EX153_STATE_BYTES||n>EX153_STATE_BYTES-at)return false;
 for(size_t i=0;i<n;++i)p[i]=q->preview_packet[at+i];
 return true;
}
static enum po64_status state_pump(struct ex112_queue *q){
 struct po64_service *s=q->state_fs;
 if(!s||q->scope.fs!=s||!s->active||s->mount_id!=q->state_mount)return PO64_STALE;
 struct po64_snapshot at;enum po64_status rc=po64_snapshot(s,&at);
 if(rc!=PO64_OK)return rc;
 if(at.mount!=q->scope.snapshot.mount||at.sequence!=q->scope.snapshot.sequence)return PO64_STALE;
 struct po64_row row={0};
 rc=state_find(q,at,&row);
 uint64_t principal=UINT64_C(0x5000000000000000)|q->scope.owner.pid,token=0;
 if(q->op==EX153_STATE_LOAD){
  q->state_loaded=false;q->state_id=q->state_revision=0;
  if(rc==PO64_END){q->state_loaded=true;return rc;}
  if(rc!=PO64_OK)return rc;
  rc=po64_grant(s,principal,&row.entry.key,row.entry.target,row.revision,&token);
  if(rc!=PO64_OK)return rc;
  q->preview_seen=0;
  rc=po64_read(s,principal,token,state_sink,q);
  enum po64_status retired=po64_revoke(s,principal,token);
  if(rc!=PO64_OK)return rc;
  if(retired!=PO64_OK||q->preview_seen!=EX153_STATE_BYTES||!state_header(q,q->preview_packet))return PO64_CORRUPT;
  q->state_id=row.entry.target;q->state_revision=row.revision;q->state_loaded=true;
  return PO64_OK;
 }
 if(!q->state_loaded||!s->writable||q->scope.clip_op||q->cross_clip.active)return PO64_DENIED;
 if(rc==PO64_END){
  if(q->state_id)return PO64_STALE;
  struct sd64_key key=state_key(q->state_parent);
  rc=po64_create_file(s,at,&key,EX153_STATE_BYTES,state_source,q,&row);
  if(rc==PO64_OK){q->state_id=row.entry.target;q->state_revision=row.revision;}
 }else if(rc==PO64_OK){
  if(row.entry.target!=q->state_id||row.revision!=q->state_revision)return PO64_STALE;
  if(row.revision==UINT64_MAX)return PO64_FULL;
  rc=po64_grant_access(s,principal,&row.entry.key,row.entry.target,row.revision,PO64_READ|PO64_WRITE,&token);
  if(rc!=PO64_OK)return rc;
  rc=po64_write(s,principal,token,EX153_STATE_BYTES,state_source,q);
  if(rc==PO64_OK)++q->state_revision;
  else (void)po64_revoke(s,principal,token);
 }
 if(rc==PO64_OK)q->scope.snapshot.sequence=s->pair.sequence;
 return rc;
}
static bool slot_present(const struct ex131_volume_slot *a){
 if(!a||!a->volume||!a->generation||!a->mount)return false;
 const struct pv64_volume *v=a->volume;
 return v->attached&&v->generation==a->generation&&v->objects.mount_id==a->mount&&
  po64_snapshot_available(&v->objects,(struct po64_snapshot){a->mount,v->objects.pair.sequence});
}
enum po64_status ex131_admit_volume(struct ex112_queue *q,struct pv64_volume *v,struct sfs64_run *scratch,uint64_t root,bool edit){
 if(!q||!v||!root||!q->volume_count||q->volume_count>volume_capacity(q)||
    q->volume_selected>=q->volume_count)return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 struct nf85_owner o=q->scope.owner;
 if(!authorized(q,o.pid,o.handle,o.root))return PO64_DENIED;
 if(!v->attached||!v->objects.active||!v->block||
    v->block!=volume_slots(q)[0].volume->block||(v->objects.writable?!!scratch:!scratch)||
    !separate(q,sizeof *q,v,sizeof *v))return PO64_INVALID;
 /* Keep the primary profile slot reserved. Only reuse a stale slot
  * belonging to the very same long-lived service (its mount IDs are
  * monotonic). Different services can have equal local mount IDs. */
 unsigned target=q->volume_count;
 for(unsigned i=0;i<q->volume_count;++i)if(volume_slots(q)[i].volume==v){
  const struct ex131_volume_slot *a=&volume_slots(q)[i];
  if(slot_present(a)||a->generation==v->generation)return PO64_DENIED;
  if(i&&i!=q->volume_selected&&v->generation>a->generation&&v->objects.mount_id>a->mount&&
     target==q->volume_count)target=i;
 }
 /* Prefer stable fresh slots; reuse an exact stale slot only when full. */
 if(q->volume_count<volume_capacity(q))target=q->volume_count;
 if(target>=volume_capacity(q)&&!q->volume_allocator.allocate)return PO64_FULL;
 struct ex111_scope trial={0};
 enum po64_status rc=ex111_open(&trial,&v->objects,q->scope.users,o.pid,o.handle,o.root,root);
 if(rc!=PO64_OK)return rc;
 if(edit){rc=ex119_allow_edit(&trial,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;}
 if(target>=volume_capacity(q)){
  unsigned old=volume_capacity(q);size_t max_slots=SIZE_MAX/sizeof(struct ex131_volume_slot);
  if(old==UINT_MAX||old>=max_slots)return PO64_FULL;
  unsigned cap=old<=UINT_MAX/2?old*2:old+1;
  if(cap>max_slots)cap=old+1;
  struct bs_allocator a=q->volume_allocator;size_t before=(size_t)old*sizeof(struct ex131_volume_slot);
  struct ex131_volume_slot *prior=volume_slots(q),*next=0;
  for(;;){
   size_t n=(size_t)cap*sizeof *next;
   if(q->volume_heap&&a.resize&&a.resize(a.context,prior,before,n))next=prior;
   else if((next=a.allocate(a.context,n))){
    if((uintptr_t)next%_Alignof(struct ex131_volume_slot)||!external(q,next,n)||!separate(next,n,v,sizeof *v))return PO64_INVALID;
    for(unsigned i=0;i<old;i++){next[i]=prior[i];prior[i]=(struct ex131_volume_slot){0};}
    if(q->volume_heap)a.release(a.context,prior,before);
   }
   if(next){for(unsigned i=old;i<cap;i++)next[i]=(struct ex131_volume_slot){0};q->volume_heap=next;q->volume_capacity=cap;break;}
   if(cap==old+1)return PO64_FULL;
   cap=old+1;
  }
 }
 bool recycled=target<q->volume_count;
 if(recycled&&q->cross_clip.active&&q->cross_clip.slot==target)q->cross_clip.active=false;
 volume_slots(q)[target]=(struct ex131_volume_slot){v,scratch,v->generation,trial.snapshot.mount,root,edit,recycled};
 if(!recycled)++q->volume_count;
 return PO64_OK;
}
static enum po64_status volume_wire(struct ex112_queue *q,uint64_t at){
 if(at==UINT64_MAX){
  /* Catalog-only receipt; no device identity or grant is exported. */
  for(unsigned i=0;i<EX117_VOLUME_BYTES;i++)q->wire[i]=0;
  put(q->wire,3,4);put(q->wire+56,q->volume_count,4);return PO64_OK;
 }
 if(at>=q->volume_count)return PO64_END;
 const struct ex131_volume_slot *a=&volume_slots(q)[at];
 if(!slot_present(a))return PO64_STALE;
 struct po64_snapshot snap={a->mount,a->volume->objects.pair.sequence};
 enum po64_status rc=ex117_volume_wire(a->volume,snap,a->scratch,q->wire,EX117_VOLUME_BYTES);
 /* Version 1 remains byte-for-byte identical for the single-volume case.
  * Version 2 supplies stable slot/count; detached entries never shift. */
 if(rc==PO64_OK&&q->volume_count>1){
  put(q->wire,2,4);put(q->wire+56,q->volume_count,4);put(q->wire+60,at,4);
 }
 return rc;
}
static enum po64_status volume_select(struct ex112_queue *q,uint64_t at){
 if(at>=q->volume_count)return PO64_END;
 const struct ex131_volume_slot *a=&volume_slots(q)[at];
 if(!slot_present(a)||(q->select_mount?q->select_mount!=a->mount:a->recycled))return PO64_STALE;
 struct nf85_owner o=q->scope.owner;
 struct ex111_scope trial={0};
 enum po64_status rc=ex111_open(&trial,&a->volume->objects,q->scope.users,o.pid,o.handle,o.root,a->root);
 if(rc!=PO64_OK)return rc;
 bool edit=at==q->volume_selected?q->scope.edit_allowed:a->edit;
 if(edit){rc=ex119_allow_edit(&trial,o.pid,o.handle,o.root);if(rc!=PO64_OK)return rc;}
 /* Navigation is not a mutation. Preserve a same-volume local ticket
  * only while its exact immutable snapshot and write policy survive.
  * Returning to the original slot can reconstruct COPY from the
  * supervisor's captured row, never from client-provided metadata.
  * Only an explicitly marked COPY or CUT may cross volumes. */
 if(at==q->volume_selected&&q->scope.clip_op&&
    q->scope.clip_at.mount==trial.snapshot.mount&&q->scope.clip_at.sequence==trial.snapshot.sequence&&
    (q->scope.clip_op==EX131_MARK_COPY||(q->scope.clip_op==EX131_MARK_MOVE&&trial.edit_allowed))){
  trial.clip=q->scope.clip;trial.clip_at=q->scope.clip_at;
  trial.clip_ordinal=q->scope.clip_ordinal;trial.clip_op=q->scope.clip_op;
 }
 if(q->cross_clip.active&&q->cross_clip.slot==at){
  if(q->cross_clip.at.mount!=trial.snapshot.mount||q->cross_clip.at.sequence!=trial.snapshot.sequence)
   q->cross_clip.active=false;
  else if(q->cross_clip.op==EX131_MARK_MOVE&&!trial.edit_allowed)q->cross_clip.active=false;
  else if(!trial.clip_op){
   trial.clip=q->cross_clip.row;trial.clip_at=q->cross_clip.at;
   trial.clip_ordinal=q->cross_clip.ordinal;trial.clip_op=q->cross_clip.op;
  }
 }
 volume_slots(q)[q->volume_selected].edit=q->scope.edit_allowed;
 q->scope=trial;q->volume_selected=(unsigned)at;
 q->volume=a->volume;q->volume_ro_scratch=a->scratch;
 return PO64_OK;
}
enum po64_status ex112_submit(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,unsigned op,uint64_t ordinal,uint64_t *id){
 if(!q||op<1||(op>4&&op!=6&&op!=EX127_PAGE_OP&&op!=EX131_VOLUME_SELECT_OP)||((op==3||op==6)&&ordinal)||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if((op==4||op==EX131_VOLUME_SELECT_OP)&&!q->volume_count)return PO64_DENIED;
 if(!external(q,id,sizeof *id))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->serial==UINT64_MAX)return PO64_FULL;
 q->id=++q->serial;q->op=op;q->ordinal=ordinal;q->state=1;*id=q->id;
 return PO64_OK;
}
/* Exact catalog identity captured from the client's last listing. No
 * change to its current scope until the supervisor validates the receipt. */
enum po64_status ex156_submit_select(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t slot,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!packet||n!=8||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(!external(q,packet,n)||!external(q,id,sizeof *id)||!separate(packet,n,id,sizeof *id))return PO64_INVALID;
 uint64_t mount=get(packet,8);if(!mount)return PO64_INVALID;
 enum po64_status rc=ex112_submit(q,p,h,r,EX131_VOLUME_SELECT_OP,slot,id);
 if(rc==PO64_OK)q->select_mount=mount;
 return rc;
}
enum po64_status ex120_submit_edit(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!packet||n!=EX120_EDIT_BYTES||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(!external(q,packet,n)||!external(q,id,sizeof *id)||!separate(packet,n,id,sizeof *id))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll)return PO64_DENIED;
 unsigned version=(unsigned)get(packet,4),op=(unsigned)get(packet+4,4),ancestor=(unsigned)get(packet+8,4),len=(unsigned)get(packet+12,4);
 uint64_t ordinal=get(packet+40,8),object=get(packet+48,8),revision=get(packet+56,8);
 if((version<1||version>4)||op<1||op>EX212_DELETE_PERMANENT||len>SD64_NAME)return PO64_INVALID;
 if(!q->scope.edit_allowed&&op!=EX131_MARK_COPY)return PO64_DENIED;
 const bool copy=op==EX131_COPY_FILE||op==EX131_CROSS_PASTE||
  (op==EX131_PASTE&&q->scope.clip_op==EX131_MARK_COPY);
 if(version!=1&&!copy)return PO64_INVALID;
 if(version>=3&&!revision)return PO64_INVALID;
 if(get(packet+16,8)!=q->scope.snapshot.mount||get(packet+24,8)!=q->scope.snapshot.sequence||
    get(packet+32,8)!=q->scope.current)return PO64_STALE;
 if(op<=2?(ordinal||object||revision):object<2)return PO64_INVALID;
 if(op==EX119_MOVE_UP?ancestor>=q->scope.depth-1:ancestor!=0)return PO64_INVALID;
 if((op==EX119_DELETE||op==EX212_DELETE_PERMANENT)?len!=0:len==0)return PO64_INVALID;
 for(unsigned i=len;i<256;++i)if(packet[64+i])return PO64_INVALID;
 if(len){
  struct sd64_key key={.parent=1,.length=(uint16_t)len};
  for(unsigned i=0;i<len;++i)key.name[i]=packet[64+i];
  if(!sd64_key_valid(&key))return PO64_INVALID;
  if(po134_stage_name(&key))return PO64_DENIED;
 }
 if(q->serial==UINT64_MAX)return PO64_FULL;
 for(unsigned i=0;i<EX120_EDIT_BYTES;++i)q->edit[i]=packet[i];
 q->cross_request=op==EX131_CROSS_PASTE;
 q->file_request=q->cross_request||op==EX131_COPY_FILE||(op==EX131_PASTE&&revision&&q->scope.clip_op==EX131_MARK_COPY);
 q->replace_request=version>=3;
 q->paused=version==2||version==4;q->pause_seen=false;
 q->id=++q->serial;q->op=5;q->state=1;*id=q->id;return PO64_OK;
}
enum po64_status ex160_submit_lookup(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!packet||n!=EX120_EDIT_BYTES||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(!external(q,packet,n)||!external(q,id,sizeof *id)||!separate(packet,n,id,sizeof *id))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll)return PO64_DENIED;
 uint64_t len=get(packet+4,4);
 if(get(packet,4)!=1||!len||len>SD64_NAME)return PO64_INVALID;
 if(get(packet+8,8)!=q->scope.snapshot.mount||get(packet+16,8)!=q->scope.snapshot.sequence||
    get(packet+24,8)!=q->scope.current)return PO64_STALE;
 struct sd64_key key={.parent=get(packet+24,8),.length=(uint16_t)len};
 for(unsigned i=0;i<len;++i)key.name[i]=packet[32+i];
 if(!sd64_key_valid(&key))return PO64_INVALID;
 for(size_t i=32+len;i<n;++i)if(packet[i])return PO64_INVALID;
 if(q->serial==UINT64_MAX)return PO64_FULL;
 for(size_t i=0;i<n;++i)q->edit[i]=packet[i];
 q->id=++q->serial;q->op=EX160_LOOKUP;q->state=1;*id=q->id;return PO64_OK;
}
enum po64_status ex161_submit_path(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,unsigned mode,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!id||mode<4||mode>6||(mode==4?(packet||n):(!packet||n!=EX161_PATH_BYTES)))return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(!external(q,id,sizeof *id)||(packet&&(!external(q,packet,n)||!separate(packet,n,id,sizeof *id))))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll&&mode!=4)return PO64_DENIED;
 if(packet){
  if(get(packet,4)!=1||get(packet+4,4)||!get(packet+8,8)||!get(packet+16,8)||!get(packet+24,8))return PO64_INVALID;
  for(size_t i=80;i<n;++i)if(packet[i])return PO64_INVALID;
  if(get(packet+8,8)!=q->scope.directory_root)return PO64_DENIED;
  if(get(packet+64,8)!=q->scope.snapshot.mount||get(packet+72,8)!=q->scope.snapshot.sequence)return PO64_STALE;
 }
 if(q->serial==UINT64_MAX)return PO64_FULL;
 if(packet)for(size_t i=0;i<n;++i)q->edit[i]=packet[i];
 q->ordinal=mode;q->id=++q->serial;q->op=EX161_PATH;q->state=1;*id=q->id;return PO64_OK;
}
static enum po64_status path_pump(struct ex112_queue *q){
 struct ex111_scope next=q->scope;struct ex111_path path={0};
 enum po64_status rc=PO64_OK;
 if(q->ordinal!=4){
  path.root=get(q->edit+8,8);path.current=get(q->edit+16,8);path.depth=get(q->edit+24,8);
  for(unsigned i=0;i<32;++i)path.proof[i]=q->edit[32+i];
  rc=q->ordinal==5?ex111_restore_path(&next,&path):ex161_follow_path(&next,&path);
  if(rc!=PO64_OK)return rc;
 }
 rc=ex111_capture_path(&next,&path);if(rc!=PO64_OK)return rc;
 struct po64_row row={0};uint64_t ordinal=0;
 rc=ex161_path_label(&next,&row,&ordinal);
 if(rc!=PO64_OK&&(rc!=PO64_END||path.depth!=1))return rc;
 if(path.depth!=1&&(!sd64_key_valid(&row.entry.key)||row.entry.target!=path.current||row.entry.kind!=SD64_DIRECTORY))return PO64_CORRUPT;
 put(q->wire,1,4);put(q->wire+4,row.entry.key.length,4);
 put(q->wire+8,path.root,8);put(q->wire+16,path.current,8);put(q->wire+24,path.depth,8);
 for(unsigned i=0;i<32;++i)q->wire[32+i]=path.proof[i];
 for(unsigned i=0;i<row.entry.key.length;++i)q->wire[64+i]=row.entry.key.name[i];
 put(q->wire+320,row.entry.key.parent,8);put(q->wire+328,ordinal,8);
 q->scope=next;return PO64_OK;
}
enum po64_status ex140_submit_preview(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,const uint8_t *packet,size_t n,uint64_t *id){
 if(!q||!packet||n!=EX140_REQUEST_BYTES||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(!external(q,packet,n)||!external(q,id,sizeof *id)||!separate(packet,n,id,sizeof *id))return PO64_INVALID;
 if(q->state)return PO64_BUSY;
 if(q->search_poll)return PO64_DENIED;
 uint64_t version=get(packet,4),offset=get(packet+4,4);
 if((version<1||version>5)||(version!=2&&offset)||
    offset>=EX140_VERIFY_MAX||offset%EX140_PREVIEW_MAX||
    get(packet+40,8)<2||!get(packet+48,8))return PO64_INVALID;
 if(get(packet+8,8)!=q->scope.snapshot.mount||get(packet+16,8)!=q->scope.snapshot.sequence||
    get(packet+24,8)!=q->scope.current)return PO64_STALE;
 if(q->serial==UINT64_MAX)return PO64_FULL;
 for(unsigned i=0;i<EX140_REQUEST_BYTES;++i)q->edit[i]=packet[i];
 q->id=++q->serial;q->op=EX140_PREVIEW_OP;q->ordinal=get(packet+32,8);q->state=1;*id=q->id;
 return PO64_OK;
}
struct preview_sink {uint8_t *out;uint64_t total,seen,offset;};
static bool preview_collect(void *opaque,uint64_t at,const uint8_t *data,size_t n){
 struct preview_sink *s=opaque;
 if(at!=s->seen||at>s->total||n>s->total-at)return false;
 for(size_t i=0;i<n;++i)
  if(at+i>=s->offset&&at+i-s->offset<EX140_PREVIEW_MAX)s->out[at+i-s->offset]=data[i];
 s->seen+=n;return true;
}
static enum po64_status preview_read(struct ex112_queue *q,struct nf85_owner o){
 struct po64_row row;
 enum po64_status rc=ex111_row(&q->scope,o.pid,o.handle,o.root,q->ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.target!=get(q->edit+40,8)||row.revision!=get(q->edit+48,8))return PO64_STALE;
 if(row.entry.kind!=SD64_FILE)return PO64_DENIED;
 if(row.bytes>EX140_VERIFY_MAX)return PO64_FULL;
 uint64_t offset=get(q->edit+4,4);
 if(offset&&offset>=row.bytes)return PO64_INVALID;
 struct po64_service *fs=q->scope.fs;
 /* Temporary read-only token, never exposed to the client or retained
  * across supervisor calls. The normal native broker owns high-bit IDs. */
 const uint64_t principal=UINT64_C(0x4000000000000000)|o.pid;
 uint64_t token=0;
 rc=po64_grant(fs,principal,&row.entry.key,row.entry.target,row.revision,&token);
 if(rc!=PO64_OK)return rc;
 struct preview_sink sink={q->wire+40,row.bytes,0,offset};
 rc=po64_read(fs,principal,token,preview_collect,&sink);
 enum po64_status retired=po64_revoke(fs,principal,token);
 if(rc!=PO64_OK)return rc;
 if(retired!=PO64_OK||sink.seen!=row.bytes)return PO64_UNCERTAIN;
 uint64_t remaining=row.bytes-offset;
 put(q->wire,get(q->edit,4),4);put(q->wire+4,remaining<EX140_PREVIEW_MAX?remaining:EX140_PREVIEW_MAX,4);
 put(q->wire+8,row.entry.target,8);put(q->wire+16,row.revision,8);put(q->wire+24,row.bytes,8);
 put(q->wire+32,offset,8);
 return PO64_OK;
}
/* V5 wire: original prefix (up to 1024 bytes), then a 32x32 RGB
 * sample grid, with actual width/height in the formerly reserved header.
 * Dimensions zero means unsupported or malformed BMP; no invented pixels.
 * A sample may span sectors; advance only after all three BGR bytes arrive. */
static void image_header(struct ex112_queue *q,const uint8_t *b,size_t n,uint64_t total){
 if(n<54||total>UINT32_MAX||b[0]!='B'||b[1]!='M'||get(b+2,4)!=total||
    get(b+6,4)||get(b+14,4)!=40||get(b+26,2)!=1||get(b+30,4))return;
 uint64_t w=get(b+18,4),raw=get(b+22,4),off=get(b+10,4),bits=get(b+28,2);
 bool top=(raw&UINT32_C(0x80000000))!=0;
 uint64_t h=top?UINT64_C(0x100000000)-raw:raw;
 if(!w||w>INT32_MAX||!h||h>INT32_MAX||(bits!=24&&bits!=32)||off<54||off>total)return;
 unsigned bpp=(unsigned)bits/8;
 uint64_t stride=(w*bpp+3)&~UINT64_C(3);
 if(h>(total-off)/stride)return;
 q->image_width=(uint32_t)w;q->image_height=(uint32_t)h;q->image_offset=(uint32_t)off;
 q->image_stride=stride;q->image_bpp=bpp;q->image_top=top;
 put(q->preview_packet+32,w,4);put(q->preview_packet+36,h,4);
}
static void image_samples(struct ex112_queue *q,uint64_t at,const uint8_t *p,size_t n){
 unsigned cols=q->image_width<32?q->image_width:32,rows=q->image_height<32?q->image_height:32;
 if(!cols||!rows)return;
 while(q->image_next<cols*rows){
  unsigned x=q->image_next%cols,file_y=q->image_next/cols;
  unsigned y=q->image_top?file_y:rows-1-file_y;
  uint64_t sx=(uint64_t)x*q->image_width/cols,sy=(uint64_t)y*q->image_height/rows;
  if(!q->image_top)sy=q->image_height-1-sy;
  uint64_t pos=q->image_offset+sy*q->image_stride+sx*q->image_bpp;
  if(pos>=at+n)break;
  uint8_t *out=q->preview_packet+40+1024+(y*32+x)*3;
  for(unsigned j=0;j<3;++j)if(pos+j>=at&&pos+j-at<n)out[2-j]=p[pos+j-at];
  if(pos+3>at+n)break;
  ++q->image_next;
 }
}
static bool preview_stream_sink(void *opaque,uint64_t at,const uint8_t *p,size_t n){
 struct ex112_queue *q=opaque;
 uint64_t total=get(q->preview_packet+24,8);
 if(at!=q->preview_seen||at>total||n>total-at)return false;
 const bool image=get(q->edit,4)==5;
 const unsigned prefix=image?1024:EX151_PREFIX;
 if(at<prefix){
  size_t count=n<prefix-at?n:(size_t)(prefix-at);
  for(size_t i=0;i<count;++i)q->preview_packet[40+at+i]=p[i];
 }
 if(image){if(!at)image_header(q,p,n,total);image_samples(q,at,p,n);}
 q->preview_seen+=n;return true;
}
static enum po64_status preview_stream(struct ex112_queue *q,struct nf85_owner o){
 struct po64_service *fs=q->scope.fs;
 const uint64_t principal=UINT64_C(0x4000000000000000)|o.pid;
 if(q->preview_reader.active){
  if(!po64_snapshot_available(fs,q->scope.snapshot)){
   return stop_preview(q)?PO64_STALE:PO64_BUSY;
  }
  bool done=false;
  enum po64_status rc=po96_step(fs,&q->preview_reader,preview_stream_sink,q,&done);
  if(rc==PO64_BUSY||(rc==PO64_OK&&!done))return PO64_BUSY;
  if(!stop_preview(q))return PO64_BUSY;
  if(rc!=PO64_OK)return rc;
  unsigned cols=q->image_width<32?q->image_width:32,rows=q->image_height<32?q->image_height:32;
  return q->preview_seen==get(q->preview_packet+24,8)&&q->image_next==cols*rows?PO64_OK:PO64_CORRUPT;
 }
 struct po64_row row;
 enum po64_status rc=ex111_row(&q->scope,o.pid,o.handle,o.root,q->ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.target!=get(q->edit+40,8)||row.revision!=get(q->edit+48,8))return PO64_STALE;
 if(row.entry.kind!=SD64_FILE)return PO64_DENIED;
 if(get(q->edit,4)==3&&row.bytes>EX151_VERIFY_MAX)return PO64_FULL;
 rc=po64_grant(fs,principal,&row.entry.key,row.entry.target,row.revision,&q->preview_token);
 if(rc!=PO64_OK)return rc;
 rc=po96_begin(fs,principal,q->preview_token,&q->preview_reader);
 if(rc!=PO64_OK){(void)stop_preview(q);return rc;}
 q->preview_seen=0;
 unsigned prefix=get(q->edit,4)==5?1024:EX151_PREFIX;
 put(q->preview_packet,get(q->edit,4),4);put(q->preview_packet+4,row.bytes<prefix?row.bytes:prefix,4);
 put(q->preview_packet+8,row.entry.target,8);put(q->preview_packet+16,row.revision,8);
 put(q->preview_packet+24,row.bytes,8);
 return PO64_BUSY;
}
static enum po64_status cross_start(struct ex112_queue *q,const uint8_t *p,unsigned len){
 if(!q->cross_clip.active||q->cross_clip.slot>=q->volume_count||
    q->volume_selected>=q->volume_count||q->cross_clip.slot==q->volume_selected)return PO64_STALE;
 const struct ex131_volume_slot *a=&volume_slots(q)[q->cross_clip.slot],*b=&volume_slots(q)[q->volume_selected];
 const struct po64_row *row=&q->cross_clip.row;
 if(!slot_present(a)||!slot_present(b)||q->scope.fs!=&b->volume->objects||
    !po64_snapshot_available(&a->volume->objects,q->cross_clip.at)||
    !po64_snapshot_available(q->scope.fs,q->scope.snapshot)||
    get(p+40,8)!=q->cross_clip.ordinal||get(p+48,8)!=row->entry.target||
    get(p+56,8)!=row->revision)return PO64_STALE;
 if(q->cross_clip.op==EX131_MARK_MOVE&&(!a->edit||!a->volume->objects.writable))return PO64_DENIED;
 if(q->cross_clip.op!=EX131_MARK_COPY&&q->cross_clip.op!=EX131_MARK_MOVE)return PO64_DENIED;
 struct sd64_key dest={.parent=q->scope.current,.length=(uint16_t)len};
 for(unsigned i=0;i<len;++i)dest.name[i]=p[64+i];
 /* Copy the trusted source row out of queue-owned storage; both object
  * services validate exact snapshots and scoped parent before writing. */
 struct po64_row source=*row;
 if(source.entry.kind==SD64_DIRECTORY){
  if(q->replace_request)return PO64_DENIED;
  enum po64_status rc=po131_cross_tree_begin(&a->volume->objects,q->cross_clip.at,&source,
   q->scope.fs,q->scope.snapshot,&dest,&q->tree);
  if(rc==PO64_OK)q->scope.snapshot=q->tree.at;
  return rc;
 }
 return q->replace_request?po131_cross_replace_begin(&q->cross,&a->volume->objects,q->cross_clip.at,&source,
    q->scope.fs,q->scope.snapshot,&dest):po131_cross_begin(&q->cross,&a->volume->objects,q->cross_clip.at,&source,
    q->scope.fs,q->scope.snapshot,&dest);
}
/* A confirmed destination is already durable. Source deletion is a
 * separate exact-snapshot transaction; a failure never retries it. */
static enum po64_status cross_remove162(struct ex112_queue *q,struct nf85_owner o){
 if(q->cross_clip.op!=EX131_MARK_MOVE)return PO64_OK;
 if(!q->cross_clip.active||q->cross_clip.slot>=q->volume_count)return PO64_UNCERTAIN;
 const struct ex131_volume_slot *a=&volume_slots(q)[q->cross_clip.slot];
 struct po64_row original=q->cross_clip.row;
 if(!authorized(q,o.pid,o.handle,o.root)||!a->edit||!slot_present(a)||
    !po64_snapshot_available(&a->volume->objects,q->cross_clip.at))return PO64_UNCERTAIN;
 enum po64_status rc=original.entry.kind==SD64_DIRECTORY?
  po162_remove_tree(&a->volume->objects,q->cross_clip.at,&original):
  po64_change_file(&a->volume->objects,q->cross_clip.at,&original,0);
 return rc==PO64_OK?PO64_OK:PO64_UNCERTAIN;
}
static bool cross_present(const struct ex112_queue *q){
 return q->cross.active&&po64_snapshot_available(q->cross.source,q->cross.from)&&
  po64_snapshot_available(q->cross.destination,q->cross.to);
}
static void encode_row(uint8_t *wire,const struct po64_row *row){
 put(wire,1,4);put(wire+4,row->entry.kind,4);put(wire+8,row->entry.key.length,4);
 put(wire+16,row->entry.target,8);put(wire+24,row->bytes,8);put(wire+32,row->revision,8);
 for(unsigned i=0;i<row->entry.key.length;++i)wire[40+i]=row->entry.key.name[i];
}
static enum po64_status explorer_plan_edit(struct ex112_queue *q,
 uint64_t expected,struct ex178_move_plan *out,bool retain_files){
 if(!q||!expected||!out)return PO64_INVALID;
 if(q->state!=1||q->id!=expected)return PO64_STALE;
 const struct nf85_owner o=q->scope.owner;
 if(!authorized(q,o.pid,o.handle,o.root))return PO64_DENIED;
 if(!external(q,out,sizeof *out))return PO64_INVALID;
 if(q->op!=5||q->cross_request||q->volume_selected||q->file_request||q->replace_request)return PO64_END;
 if(q->tree.active||q->file.writer.active||q->cross.active||q->preview_token||q->search_poll||q->paused||q->file_cancel)return PO64_BUSY;
 const uint8_t *p=q->edit;
 if(get(p,4)!=1||get(p+16,8)!=q->scope.snapshot.mount||
    get(p+24,8)!=q->scope.snapshot.sequence||get(p+32,8)!=q->scope.current)return PO64_STALE;
 unsigned len=(unsigned)get(p+12,4);if(len>SD64_NAME)return PO64_INVALID;
 /* Permanent deletion is never admitted to the retained-file provider. */
 if(get(p+4,4)==EX212_DELETE_PERMANENT)return PO64_END;
 if(retain_files && get(p+4,4)==EX119_DELETE){
  if(len||get(p+8,4)||get(p+48,8)<2)return PO64_INVALID;
  if(!q->scope.edit_allowed||!q->scope.fs->writable)return PO64_DENIED;
  if(q->scope.clip_op||q->cross_clip.active)return PO64_BUSY;
  struct po64_row row;
  enum po64_status status=ex111_row(&q->scope,o.pid,o.handle,o.root,get(p+40,8),&row);
  if(status!=PO64_OK)return status==PO64_END?PO64_STALE:status;
  if(row.entry.target!=get(p+48,8)||row.revision!=get(p+56,8)||
     row.entry.key.parent!=q->scope.current)return PO64_STALE;
  /* A directory is not supported by the retained-file provider. Refuse
   * recoverable deletion rather than falling through to permanent delete. */
  if(row.entry.kind!=SD64_FILE||!row.revision)return PO64_DENIED;
  *out=(struct ex178_move_plan){.at=q->scope.snapshot,.owner=o,
      .source=row,.retain_file=true};
  return PO64_OK;
 }
 return ex178_plan_move(&q->scope,o.pid,o.handle,o.root,(unsigned)get(p+4,4),
  get(p+40,8),get(p+48,8),get(p+56,8),(unsigned)get(p+8,4),len?p+64:0,len,out);
}
enum po64_status ex178_queue_plan(struct ex112_queue *queue,uint64_t request,
                                   struct ex178_move_plan *out)
{
    return explorer_plan_edit(queue, request, out, false);
}

/* Rebinding alone does not establish that the reviewed file moved.
 * Verify the final namespace before publishing a successful receipt.
 * On failed readback the operation may already be durable: do not retry. */
static bool tracked_move_confirmed(struct ex111_scope *scope,
                                   const struct ex178_move_plan *plan)
{
    /* The retained object is intentionally inaccessible in a restricted
     * mount. Its exact durable identity was verified by the provider. */
    if (!plan->retain_file) {
        struct po64_row destination;
        enum po64_status status = po159_lookup(scope->fs, scope->snapshot,
                                               &plan->destination, &destination);
        if (status != PO64_OK ||
            destination.entry.kind != SD64_FILE ||
            destination.entry.target != plan->source.entry.target ||
            destination.revision != plan->source.revision ||
            destination.bytes != plan->source.bytes) {
            return false;
        }
    }

    struct po64_row source;
    enum po64_status status = po159_lookup(scope->fs, scope->snapshot,
                          &plan->source.entry.key, &source);
    return status == PO64_END &&
           po64_snapshot_available(scope->fs, scope->snapshot);
}

static enum po64_status explorer_dispatch_tracked_edit(
    struct ex112_queue *queue, uint64_t request_id,
    explorer_tracked_move_handler dispatch, void *context, bool retain_files)
{
    if (!dispatch || !context) {
        return PO64_INVALID;
    }

    struct ex178_move_plan plan;
    enum po64_status status = explorer_plan_edit(queue, request_id, &plan, retain_files);
    if (status != PO64_OK) {
        return status;
    }

    struct ex111_scope *scope = &queue->scope;
    struct po64_service *fs = scope->fs;
    const uint64_t account = fs->namespace_account;
    const uint64_t profile = fs->namespace_root;
    const uint64_t current_directory = scope->current;
    if (!profile || !account || !fs->namespace_session) {
        return PO64_DENIED;
    }

    /* The synchronous handler needs idle queues to access the protected
     * journal. Park only this request's busy markers, not its identity.
     * No process scheduling or queue pumping is permitted in the handler. */
    const unsigned clipboard_operation = scope->clip_op;
    const bool cross_clipboard = queue->cross_clip.active;
    queue->state = 0;
    scope->clip_op = 0;
    queue->cross_clip.active = false;
    status = dispatch(context, &plan);

    if (queue->id != request_id || queue->state || queue->op != 5 ||
        scope->fs != fs || scope->current != current_directory ||
        scope->owner.pid != plan.owner.pid ||
        scope->owner.session != plan.owner.session ||
        scope->owner.handle != plan.owner.handle ||
        scope->owner.root != plan.owner.root) {
        return PO64_UNCERTAIN;
    }

    const bool unchanged = po64_snapshot_available(fs, plan.at);
    const bool rebound =
        fs->active && fs->namespace_root == profile &&
        fs->namespace_account == account &&
        fs->namespace_session == plan.owner.session &&
        authorized(queue, plan.owner.pid, plan.owner.handle, plan.owner.root) &&
        po64_snapshot_available(fs, scope->snapshot);

    if (status == PO64_BUSY && unchanged && rebound) {
        scope->clip_op = clipboard_operation;
        queue->cross_clip.active = cross_clipboard;
        queue->state = 1;
        return PO64_BUSY;
    }

    /* A handler result is provisional until the exact restricted profile
     * and file identity have been recovered. Never fall back to an
     * unjournaled mutation after entering the protected gate. */
    if (status == PO64_OK &&
        (!rebound || fs->mount_id == plan.at.mount ||
         fs->pair.sequence <= plan.at.sequence ||
         !tracked_move_confirmed(scope, &plan))) {
        status = PO64_UNCERTAIN;
    }
    if (status == PO64_END || status == PO64_BUSY) {
        status = PO64_DENIED;
    }

    if (status == PO64_OK) {
        put(queue->wire, scope->snapshot.mount, 8);
        put(queue->wire + 8, scope->snapshot.sequence, 8);
        put(queue->wire + 16, scope->current, 8);
    }

    if (unchanged && rebound && status != PO64_OK &&
        status != PO64_UNCERTAIN) {
        scope->clip_op = clipboard_operation;
        queue->cross_clip.active = cross_clipboard;
    } else {
        scope->clip_op = 0;
        scope->clip = (struct po64_row){0};
        scope->clip_at = (struct po64_snapshot){0};
        scope->clip_ordinal = 0;
        queue->cross_clip.active = false;
    }

    queue->paused = queue->pause_seen = false;
    queue->result = status;
    queue->state = 2;

    /* The dispatch succeeded in publishing a terminal receipt; the actual
     * operation status belongs to ex112_take, not this return value. */
    return PO64_OK;
}
enum po64_status explorer_dispatch_tracked_move(
    struct ex112_queue *queue, uint64_t request_id,
    explorer_tracked_move_handler dispatch, void *context)
{
    return explorer_dispatch_tracked_edit(queue, request_id, dispatch, context, false);
}

/* Compare the complete reviewed row, not just its ordinal or name. */
static bool reverse_same_row(const struct po64_row *left,
                             const struct po64_row *right)
{
    return left->entry.target == right->entry.target &&
           left->entry.kind == right->entry.kind &&
           left->revision == right->revision &&
           left->bytes == right->bytes &&
           !sd64_compare(&left->entry.key, &right->entry.key);
}

/* Check the destination before history publication and again after rebound.
 * A replacement must still refer to the exact previously observed row. */
static enum po64_status reverse_copy_destination(
    struct ex111_scope *scope, const struct sd64_key *destination,
    const struct po64_row *source, bool replace, struct po64_row *target)
{
    enum po64_status status = po159_lookup(scope->fs, scope->snapshot,
                                           destination, target);
    if (!replace) {
        return status == PO64_END ? PO64_OK :
               status == PO64_OK ? PO64_DENIED : status;
    }
    if (status != PO64_OK) {
        return status == PO64_END ? PO64_STALE : status;
    }
    if (target->entry.kind != SD64_FILE ||
        target->entry.target == source->entry.target) {
        return PO64_DENIED;
    }
    return target->revision && target->revision != UINT64_MAX ?
           PO64_OK : PO64_FULL;
}

/* Validate the immutable packet separately from live transfer controls.
 * An authenticated owner may pause or resume after submitting the packet. */
static bool reverse_edit_packet_valid(const struct ex112_queue *queue,
                                      unsigned operation)
{
    const uint8_t *packet = queue->edit;
    const unsigned version = (unsigned)get(packet, 4);
    const uint64_t length = get(packet + 12, 4);
    const uint64_t ordinal = get(packet + 40, 8);
    const uint64_t object = get(packet + 48, 8);
    const uint64_t revision = get(packet + 56, 8);
    const bool copy = operation == EX131_COPY_FILE;

    if (get(packet + 8, 4) || queue->cross_request ||
        queue->file_request != copy) {
        return false;
    }
    if (copy) {
        return version >= 1 && version <= 4 &&
               queue->replace_request == (version >= 3) &&
               object >= 2 && revision && length && length <= SD64_NAME;
    }
    if (version != 1 || queue->replace_request) {
        return false;
    }
    if (operation == EX119_DELETE || operation == EX212_DELETE_PERMANENT) {
        return !length && object >= 2;
    }
    return !ordinal && !object && !revision && length && length <= SD64_NAME;
}

/* Create/delete and the admission of a direct copy share the same history
 * publication. Never remount a live stream or change the submitted packet. */
static enum po64_status explorer_dispatch_barrier_edit(
    struct ex112_queue *queue, uint64_t request_id,
    explorer_history_barrier_handler record_barrier, void *context)
{
    if (!queue || !request_id || !record_barrier || !context) {
        return PO64_INVALID;
    }
    if (queue->state != 1 || queue->id != request_id) {
        return PO64_STALE;
    }
    const unsigned operation = (unsigned)get(queue->edit + 4, 4);
    const bool remove = operation == EX119_DELETE ||
                        operation == EX212_DELETE_PERMANENT;
    const bool copy = operation == EX131_COPY_FILE;
    const bool replace = copy && queue->replace_request;
    if (queue->op != 5 ||
        (!remove && !copy && operation != EX119_FILE && operation != EX119_DIRECTORY)) {
        return PO64_END;
    }

    struct ex111_scope *scope = &queue->scope;
    const struct nf85_owner owner = scope->owner;
    if (!authorized(queue, owner.pid, owner.handle, owner.root) ||
        !scope->edit_allowed || queue->volume_selected) {
        return PO64_DENIED;
    }
    if (queue->tree.active || queue->file.writer.active ||
        queue->cross.active || queue->preview_reader.active ||
        queue->preview_token || queue->search_poll || (!copy && queue->paused) ||
        queue->file_cancel || scope->clip_op || queue->cross_clip.active) {
        return PO64_BUSY;
    }

    struct po64_service *fs = scope->fs;
    const struct po64_snapshot before = scope->snapshot;
    const uint64_t account = fs->namespace_account;
    const uint64_t profile = fs->namespace_root;
    const uint64_t directory = scope->current;
    if (!account || !profile || fs->namespace_session != owner.session ||
        !fs->writable || !fs->pair.id_floor ||
        scope->directory_root != profile) {
        return PO64_DENIED;
    }

    const uint8_t *packet = queue->edit;
    const uint64_t length = get(packet + 12, 4);
    const uint64_t ordinal = get(packet + 40, 8);
    const uint64_t object = get(packet + 48, 8);
    const uint64_t revision = get(packet + 56, 8);
    if (!reverse_edit_packet_valid(queue, operation)) {
        return PO64_INVALID;
    }
    if (get(packet + 16, 8) != before.mount ||
        get(packet + 24, 8) != before.sequence ||
        get(packet + 32, 8) != directory ||
        !po64_snapshot_available(fs, before)) {
        return PO64_STALE;
    }
    struct sd64_key destination = {
        .parent = directory,
        .length = (uint16_t)length,
    };
    for (size_t i = 0; i < length; ++i) {
        destination.name[i] = packet[64 + i];
    }
    struct po64_row existing;
    struct po64_row source = {0};
    struct po64_row target = {0};
    enum po64_status status;
    if (remove || copy) {
        status = ex111_row(scope, owner.pid, owner.handle, owner.root,
                           ordinal, &source);
        if (status != PO64_OK) {
            return status == PO64_END ? PO64_STALE : status;
        }
        if (source.entry.target != object || source.revision != revision ||
            source.entry.key.parent != directory) {
            return PO64_STALE;
        }
        const bool regular_file = source.entry.kind == SD64_FILE;
        const bool removable_directory = remove &&
            source.entry.kind == SD64_DIRECTORY;
        if (!regular_file && !removable_directory) {
            return PO64_DENIED;
        }
        if (copy) {
            if (!sd64_key_valid(&destination) || po134_stage_name(&destination)) {
                return PO64_INVALID;
            }
            status = reverse_copy_destination(scope, &destination, &source,
                                               replace, &target);
            if (status != PO64_OK) {
                return status;
            }
        }
    } else {
        if (!sd64_key_valid(&destination) || po134_stage_name(&destination)) {
            return PO64_INVALID;
        }
        status = po159_lookup(fs, before, &destination, &existing);
        if (status != PO64_END) {
            return status == PO64_OK ? PO64_DENIED : status;
        }
    }

    queue->state = 0;
    bool history_disabled = false;
    status = record_barrier(context, owner, before, &history_disabled);

    if (queue->id != request_id || queue->state || queue->op != 5 ||
        scope->fs != fs || scope->current != directory ||
        scope->owner.pid != owner.pid || scope->owner.handle != owner.handle ||
        scope->owner.root != owner.root || scope->owner.session != owner.session) {
        return PO64_UNCERTAIN;
    }
    const bool unchanged = po64_snapshot_available(fs, before);
    const bool rebound = fs->active && fs->namespace_account == account &&
        fs->namespace_root == profile && fs->namespace_session == owner.session &&
        scope->directory_root == profile &&
        authorized(queue, owner.pid, owner.handle, owner.root) &&
        scope->edit_allowed && po64_snapshot_available(fs, scope->snapshot);

    if (status == PO64_BUSY && unchanged && rebound) {
        queue->state = 1;
        return PO64_BUSY;
    }
    if (status == PO64_OK) {
        if (!rebound || scope->snapshot.mount == before.mount ||
            (history_disabled ? scope->snapshot.sequence != before.sequence :
                                scope->snapshot.sequence <= before.sequence)) {
            status = PO64_UNCERTAIN;
        } else if (remove || copy) {
            /* An ordinal alone is not a ticket. Recheck the complete
             * visible source identity in the restored restricted mount. */
            status = ex111_row(scope, owner.pid, owner.handle, owner.root,
                               ordinal, &existing);
            if (status == PO64_OK && !reverse_same_row(&existing, &source)) {
                status = PO64_STALE;
            } else if (status == PO64_END) {
                status = PO64_STALE;
            }
            if (status == PO64_OK && copy) {
                struct po64_row current_target = {0};
                status = reverse_copy_destination(scope, &destination, &source,
                                                   replace, &current_target);
                if (status == PO64_OK && replace &&
                    !reverse_same_row(&target, &current_target)) {
                    status = PO64_STALE;
                }
                if (status == PO64_OK) {
                    status = ex131_edit_start(scope, owner.pid, owner.handle,
                        owner.root, operation, ordinal, object, revision, 0,
                        destination.name, destination.length, &queue->tree,
                        &queue->file, replace);
                    if (status == PO64_OK && queue->file.writer.active) {
                        /* The ordinary stream now owns the transaction.
                         * It alone issues the terminal receipt on commit. */
                        queue->state = 1;
                        return PO64_OK;
                    }
                    if (status == PO64_OK) {
                        status = PO64_UNCERTAIN;
                    }
                }
            } else if (status == PO64_OK) {
                status = ex119_edit(scope, owner.pid, owner.handle, owner.root,
                    EX119_DELETE, ordinal, object, revision, 0, 0, 0);
            }
        } else {
            /* Recheck the vacant name after remount. */
            status = po159_lookup(fs, scope->snapshot, &destination, &existing);
            if (status == PO64_END) {
                status = ex119_edit(scope, owner.pid, owner.handle, owner.root,
                    operation, 0, 0, 0, 0, destination.name, destination.length);
            } else if (status == PO64_OK) {
                status = PO64_DENIED;
            }
        }
    }

    /* Once the barrier callback has changed the snapshot, no automatic
     * retry is allowed. A conservative boundary may remain on failure. */
    if (status == PO64_BUSY || status == PO64_END) {
        status = PO64_DENIED;
    }
    if (status == PO64_OK) {
        put(queue->wire, scope->snapshot.mount, 8);
        put(queue->wire + 8, scope->snapshot.sequence, 8);
        put(queue->wire + 16, scope->current, 8);
    }
    queue->result = status;
    queue->state = 2;
    return PO64_OK;
}

/* Retain the existing create-only entry point for its callers and tests. */
enum po64_status explorer_dispatch_barrier_create(
    struct ex112_queue *queue, uint64_t request_id,
    explorer_history_barrier_handler record_barrier, void *context)
{
    if (!queue || !request_id || !record_barrier || !context) {
        return PO64_INVALID;
    }
    if (queue->state != 1 || queue->id != request_id) {
        return PO64_STALE;
    }
    const unsigned operation = (unsigned)get(queue->edit + 4, 4);
    if (queue->op != 5 ||
        (operation != EX119_FILE && operation != EX119_DIRECTORY)) {
        return PO64_END;
    }
    return explorer_dispatch_barrier_edit(queue, request_id, record_barrier, context);
}

static bool explorer_pump_history_mode(
    struct ex112_queue *queue, explorer_tracked_move_handler handler,
    void *context, explorer_history_barrier_handler barrier,
    void *barrier_context, bool retain_files)
{
    if (!queue || queue->state != 1) {
        return false;
    }
    if (!handler) {
        return ex112_pump(queue);
    }

    /* A streaming cursor already owns its transaction. Do not divert it
     * into a protected remount halfway through the ordinary worker. */
    if (queue->op != 5 || queue->tree.active ||
        queue->file.writer.active || queue->cross.active ||
        queue->preview_reader.active) {
        return ex112_pump(queue);
    }

    const uint64_t request_id = queue->id;
    enum po64_status status = explorer_dispatch_tracked_edit(
        queue, request_id, handler, context, retain_files);
    if (status == PO64_END) {
        const unsigned operation = (unsigned)get(queue->edit + 4, 4);
        if (operation == EX131_MARK_COPY || operation == EX131_MARK_MOVE) {
            /* Clipboard marks capture a row; they do not change the disk. */
            return ex112_pump(queue);
        }

        /* A planner END does not authorize an ordinary write. Validate
         * the packet and publish a boundary before supported ordinary edits. */
        if (barrier) {
            status = explorer_dispatch_barrier_edit(
                queue, request_id, barrier, barrier_context);
        }
        if (status == PO64_END) {
            status = PO64_DENIED;
        }
    }
    if (status == PO64_BUSY) {
        return false;
    }
    if (status == PO64_OK) {
        return queue->id == request_id &&
               (queue->state == 2 ||
                (queue->state == 1 && queue->file.writer.active));
    }

    /* Validation failed before dispatch, or its ownership contract was
     * violated. Never run the ordinary edit as a recovery attempt. */
    if (queue->id != request_id || queue->state != 1) {
        return false;
    }
    queue->result = status;
    queue->state = 2;
    queue->paused = queue->pause_seen = false;
    return true;
}

bool explorer_pump_with_history(
    struct ex112_queue *queue, explorer_tracked_move_handler handler,
    void *context, explorer_history_barrier_handler barrier, void *barrier_context)
{
    return explorer_pump_history_mode(queue, handler, context, barrier,
                                      barrier_context, false);
}

bool explorer_pump_with_reverse(
    struct ex112_queue *queue, explorer_tracked_move_handler handler,
    void *context, explorer_history_barrier_handler barrier, void *barrier_context)
{
    return explorer_pump_history_mode(queue, handler, context, barrier,
                                      barrier_context, true);
}

/* Preserve the earlier candidate and all installed callers. */
bool explorer_pump_with_tracking(
    struct ex112_queue *queue, explorer_tracked_move_handler handler,
    void *context)
{
    return explorer_pump_with_history(queue, handler, context, 0, 0);
}

bool ex112_pump(struct ex112_queue *q){
 if(!q||q->state!=1)return false;
 struct nf85_owner o=q->scope.owner;
 struct po64_row row;
 enum po64_status rc;
 if(q->op==1)rc=ex111_row(&q->scope,o.pid,o.handle,o.root,q->ordinal,&row);
 else if(q->op==2)rc=ex111_enter(&q->scope,o.pid,o.handle,o.root,q->ordinal);
 else if(q->op==3)rc=ex111_up(&q->scope,o.pid,o.handle,o.root);
 else if(!authorized(q,o.pid,o.handle,o.root)){
  if(!stop_preview(q))return false;
  rc=q->tree.active?PO64_UNCERTAIN:PO64_DENIED;
  if(q->file.writer.active||q->cross.active){
   enum po64_status stopped=stop_file(q);
   if(q->file.writer.active||q->cross.active)return false;
   if(stopped!=PO64_CANCELLED)rc=stopped;
  }
  po131_tree_abandon(&q->tree);q->cross_clip.active=false;
 }
 else if(q->op==EX127_PAGE_OP){
  const struct ex111_scope *s=&q->scope;
  rc=po134_visible_children(s->fs,s->snapshot,s->current,q->ordinal,q->rows,PO64_PAGE_MAX,&q->count);
 }else if(q->op==5){
  const uint8_t *p=q->edit;
  unsigned len=(unsigned)get(p+12,4);
  if(q->cross_request){
   if(q->tree.active){
    if(q->file_cancel||!po64_snapshot_available(q->tree.source,q->tree.from)||
       !po64_snapshot_available(q->tree.service,q->tree.at)){
     enum po64_status stopped=stop_file(q);
     if(q->cross.active)return false;
     rc=q->file_cancel&&stopped==PO64_CANCELLED?PO64_CANCELLED:PO64_UNCERTAIN;
     po131_tree_abandon(&q->tree);
    }else if(q->paused)return false;
    else{
     rc=po131_cross_tree_step(&q->tree,&q->cross,&q->file_staged);
     if(rc==PO64_OK){
      q->scope.snapshot=q->tree.at;
      if(!q->tree.active)rc=cross_remove162(q,o);
     }else if(rc!=PO64_BUSY){
      (void)stop_file(q);if(q->cross.active)return false;
      po131_tree_abandon(&q->tree);rc=PO64_UNCERTAIN;
     }
    }
   }else if(q->cross.active){
    if(q->file_cancel||!cross_present(q))rc=po131_cross_cancel(&q->cross);
    else if(q->paused)return false;
    else if(q->file_staged){
     rc=po131_cross_commit(&q->cross);
     if(rc==PO64_OK){
      q->scope.snapshot.sequence=q->scope.fs->pair.sequence;
      /* Only after a verified durable destination commit. The source
       * snapshot and original row must still match. No automatic retry.
       * A failure here can leave two copies, never an intentionally
       * deleted source without a committed destination. */
      rc=cross_remove162(q,o);
     }
    }else rc=po131_cross_step(&q->cross,&q->file_staged);
   }else rc=cross_start(q,p,len);
   if(rc==PO64_OK&&(q->cross.active||q->tree.active))return true;
  }else if(q->tree.active){
   if(q->file_cancel||!po64_snapshot_available(q->scope.fs,q->tree.at)){
    const bool cancelled=q->file_cancel;
    enum po64_status stopped=stop_file(q);
    if(q->file.writer.active)return false;
    po131_tree_abandon(&q->tree);q->scope.clip_op=0;q->scope.clip=(struct po64_row){0};
    rc=cancelled&&stopped==PO64_CANCELLED?PO64_CANCELLED:PO64_UNCERTAIN;
   }else if(q->paused)return false;
   else{
    rc=po131_tree_stream_step(q->scope.fs,&q->tree,&q->file,&q->file_staged);
    if(rc==PO64_OK)q->scope.snapshot=q->tree.at;
    else if(rc!=PO64_BUSY&&q->file.writer.active){
     (void)stop_file(q);
     if(q->file.writer.active)return false;
     po131_tree_abandon(&q->tree);rc=PO64_UNCERTAIN;
    }
   }
  }else if(q->file.writer.active){
   if(q->file_cancel||!po64_snapshot_available(q->scope.fs,q->scope.snapshot)){
    rc=stop_file(q);
    if(q->file.writer.active)return false;
    q->scope.clip_op=0;q->scope.clip=(struct po64_row){0};
   }else if(q->paused)return false;
   else if(q->file_staged){
    rc=po131_file_commit(q->scope.fs,&q->file);
    if(rc==PO64_OK)q->scope.snapshot.sequence=q->scope.fs->pair.sequence;
   }else rc=po131_file_step(q->scope.fs,&q->file,&q->file_staged);
  }else rc=ex131_edit_start(&q->scope,o.pid,o.handle,o.root,
   get(p+4,4)==EX212_DELETE_PERMANENT?EX119_DELETE:(unsigned)get(p+4,4),
   get(p+40,8),get(p+48,8),get(p+56,8),(unsigned)get(p+8,4),len?p+64:0,len,&q->tree,&q->file,q->replace_request);
  if(rc==PO64_OK&&(q->tree.active||q->file.writer.active))return true;
  const unsigned edit_op=(unsigned)get(p+4,4);
  if(edit_op==EX131_MARK_COPY||edit_op==EX131_MARK_MOVE){
   q->cross_clip.active=false;
   if(rc==PO64_OK&&q->volume_count&&q->scope.clip_op==edit_op&&
      (q->scope.clip.entry.kind==SD64_FILE||q->scope.clip.entry.kind==SD64_DIRECTORY)){
    q->cross_clip.row=q->scope.clip;q->cross_clip.at=q->scope.clip_at;
    q->cross_clip.ordinal=q->scope.clip_ordinal;q->cross_clip.slot=q->volume_selected;
    q->cross_clip.op=edit_op;q->cross_clip.active=true;
   }
  }else if(rc!=PO64_BUSY&&rc!=PO64_DENIED)q->cross_clip.active=false;
 }else if(q->op==6){
  q->cross_clip.active=false;rc=ex119_refresh(&q->scope,o.pid,o.handle,o.root);
 }
 else if(q->op==EX131_VOLUME_SELECT_OP)rc=volume_select(q,q->ordinal);
 else if(q->op==EX140_PREVIEW_OP){
  if(get(q->edit,4)>=3){
   if(q->preview_cancel){if(!stop_preview(q))return false;rc=PO64_CANCELLED;}
   else{
    rc=preview_stream(q,o);
    if(rc==PO64_BUSY&&q->preview_reader.active)return true;
   }
  }else rc=preview_read(q,o);
 }else if(q->op==EX153_STATE_LOAD||q->op==EX153_STATE_SAVE)rc=state_pump(q);
 else if(q->op==EX154_PLACES)rc=places_pump(q);
 else if(q->op==EX161_PATH)rc=path_pump(q);
 else if(q->op==EX160_LOOKUP){
  struct sd64_key key={.parent=q->scope.current,.length=(uint16_t)get(q->edit+4,4)};
  for(unsigned i=0;i<key.length;++i)key.name[i]=q->edit[32+i];
  rc=po159_lookup(q->scope.fs,q->scope.snapshot,&key,&row);
 }
 else rc=volume_wire(q,q->ordinal);
 if(rc==PO64_BUSY)return false;
 if(rc==PO64_OK&&(q->op==1||q->op==EX160_LOOKUP)){
  if(!sd64_key_valid(&row.entry.key)||row.entry.target<2)rc=PO64_CORRUPT;
  else encode_row(q->wire,&row);
 }
 if(rc==PO64_OK&&(q->op==5||q->op==6||q->op==EX131_VOLUME_SELECT_OP||q->op==EX153_STATE_SAVE)){
  put(q->wire,q->scope.snapshot.mount,8);put(q->wire+8,q->scope.snapshot.sequence,8);
  put(q->wire+16,q->scope.current,8);
 }
 q->paused=q->pause_seen=false;
 q->result=rc;q->state=2;return true;
}
enum po64_status ex112_take(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t id,uint8_t *out,size_t n){
 if(!q||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r)||q->id!=id)return PO64_DENIED;
 size_t expected=q->op==EX161_PATH?EX161_PATH_BYTES:(q->op==EX154_PLACES||q->op==EX160_LOOKUP)?EX112_WIRE_BYTES:q->op==EX153_STATE_LOAD?EX153_STATE_BYTES:q->op==EX153_STATE_SAVE?EX120_RECEIPT_BYTES:q->op==EX140_PREVIEW_OP&&get(q->edit,4)>=3?EX151_PACKET_BYTES:q->op==EX127_PAGE_OP?EX127_PAGE_BYTES:(q->op==1||q->op==EX140_PREVIEW_OP)?EX112_WIRE_BYTES:q->op==4?EX117_VOLUME_BYTES:(q->op==5||q->op==6||q->op==EX131_VOLUME_SELECT_OP)?EX120_RECEIPT_BYTES:0;
 if(expected?(!out||n!=expected||!external(q,out,n)):(out||n))return PO64_INVALID;
 if(q->state!=2)return PO64_BUSY;
 enum po64_status rc=q->result;
 struct po64_service *fs=q->scope.fs;
 /* Edit receipt describes the completed transaction, not a fresh view. */
 if(q->op!=5&&q->op!=4&&(!fs->active||fs->mount_id!=q->scope.snapshot.mount||fs->pair.sequence!=q->scope.snapshot.sequence))rc=PO64_STALE;
 if(q->op==4&&rc==PO64_OK){
  if(q->ordinal==UINT64_MAX){if(get(q->wire,4)!=3||get(q->wire+56,4)!=q->volume_count)rc=PO64_STALE;}
  else if(q->ordinal>=q->volume_count)rc=PO64_STALE;
  else{
   const struct ex131_volume_slot *a=&volume_slots(q)[q->ordinal];
   if(!slot_present(a)||get(q->wire+8,8)!=a->mount||
      !po64_snapshot_available(&a->volume->objects,(struct po64_snapshot){a->mount,get(q->wire+16,8)}))rc=PO64_STALE;
  }
 }
 if(q->op==EX131_VOLUME_SELECT_OP&&rc==PO64_OK&&
    (!slot_present(&volume_slots(q)[q->volume_selected])||!po64_snapshot_available(fs,q->scope.snapshot)))rc=PO64_STALE;
 if((q->op==EX140_PREVIEW_OP||q->op==EX160_LOOKUP||q->op==EX161_PATH)&&rc==PO64_OK&&!po64_snapshot_available(fs,q->scope.snapshot))rc=PO64_STALE;
 if(q->op==EX154_PLACES&&rc==PO64_OK&&(!q->state_fs||!po64_snapshot_available(q->state_fs,(struct po64_snapshot){get(q->wire+8,8),get(q->wire+16,8)})))rc=PO64_STALE;
 if(q->op==EX127_PAGE_OP&&rc==PO64_OK){
  if(!po64_snapshot_available(fs,q->scope.snapshot))rc=PO64_STALE;
  else{
   for(size_t i=0;i<n;++i)out[i]=0;
   put(out,1,4);put(out+4,q->count,4);
   put(out+8,q->scope.snapshot.mount,8);put(out+16,q->scope.snapshot.sequence,8);
   put(out+24,q->scope.current,8);
   for(size_t i=0;i<q->count;++i)encode_row(out+EX127_PAGE_HEADER+i*EX112_WIRE_BYTES,&q->rows[i]);
  }
 }else if(rc==PO64_OK&&expected){
  const uint8_t *src=(q->op==EX153_STATE_LOAD||(q->op==EX140_PREVIEW_OP&&get(q->edit,4)>=3))?q->preview_packet:q->wire;
  for(size_t i=0;i<expected;++i)out[i]=src[i];
 }
 clear(q);return rc;
}
enum po64_status ex135_search_poll(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,bool on){
 if(!authorized(q,p,h,r))return PO64_DENIED;
 if(q->state)return PO64_BUSY;
 q->search_poll=on;return PO64_OK;
}
bool ex131_poll_input(const struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r){
 if(q&&q->search_poll&&ex111_authorized(&q->scope,p,h,r))return true;
 if(q&&q->id&&(q->op==EX153_STATE_LOAD||q->op==EX153_STATE_SAVE)&&ex111_authorized(&q->scope,p,h,r))return true;
 if(q&&q->id&&q->op==EX140_PREVIEW_OP&&get(q->edit,4)>=3&&
    (q->state==1||q->state==2)&&ex111_authorized(&q->scope,p,h,r))return true;
 return q&&q->id&&q->op==5&&(q->state==1||q->state==2)&&q->scope.edit_allowed&&
  (q->file_request||(get(q->edit+4,4)==EX131_PASTE&&!get(q->edit+56,8)))&&ex111_authorized(&q->scope,p,h,r)&&
  (q->state==2||!q->paused||!q->pause_seen);
}
/* No disk I/O, no consumption of the terminal receipt. */
enum po64_status ex131_progress(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t id,uint8_t *out,size_t n){
 if(!q||!id||!out||n!=EX131_PROGRESS_BYTES)return PO64_INVALID;
 if(!authorized(q,p,h,r)||q->id!=id)return PO64_DENIED;
 if(!external(q,out,n))return PO64_INVALID;
 if(q->op==EX140_PREVIEW_OP&&get(q->edit,4)>=3){
  if(q->state==2)return PO64_END;
  if(q->state!=1||!q->preview_reader.active)return PO64_BUSY;
  if(!po64_snapshot_available(q->scope.fs,q->scope.snapshot))return PO64_STALE;
  uint64_t total=get(q->preview_packet+24,8);
  if(q->preview_seen>total)return PO64_CORRUPT;
  for(size_t i=0;i<n;++i)out[i]=0;
  put(out,1,4);put(out+8,1,4);put(out+16,q->preview_seen,8);put(out+24,total,8);
  put(out+32,q->scope.snapshot.sequence,8);return PO64_OK;
 }
 if(q->op!=5||!q->scope.edit_allowed)return PO64_DENIED;
 if(q->state==2)return PO64_END;
 if(q->cross.active&&!q->tree.active){
  if(!cross_present(q))return PO64_STALE;
  for(size_t i=0;i<n;++i)out[i]=0;
  put(out,1,4);put(out+8,1,4);
  put(out+16,q->cross.file.writer.offset,8);put(out+24,q->cross.file.writer.file.bytes,8);
  put(out+32,q->scope.snapshot.sequence,8);
  if(q->paused)q->pause_seen=true;
  return PO64_OK;
 }
 if(q->file.writer.active&&!q->tree.active){
  if(!po64_snapshot_available(q->scope.fs,q->scope.snapshot))return PO64_STALE;
  for(size_t i=0;i<n;++i)out[i]=0;
  put(out,1,4);put(out+8,1,4);
  put(out+16,q->file.writer.offset,8);put(out+24,q->file.writer.file.bytes,8);
  put(out+32,q->scope.snapshot.sequence,8);
  if(q->paused)q->pause_seen=true;
  return PO64_OK;
 }
 if(!q->tree.active)return PO64_BUSY;
 if(!po64_snapshot_available(q->scope.fs,q->tree.at)||
    (q->cross_request&&!po64_snapshot_available(q->tree.source,q->tree.from)))return PO64_STALE;
 for(size_t i=0;i<n;++i)out[i]=0;
 put(out,1,4);put(out+4,q->tree.done,4);put(out+8,q->tree.total,4);
 uint64_t staged=q->cross.active?q->cross.file.writer.offset:q->file.writer.active?q->file.writer.offset:0;
 if(q->tree.bytes_done>q->tree.bytes_total||staged>q->tree.bytes_total-q->tree.bytes_done)return PO64_CORRUPT;
 put(out+16,q->tree.bytes_done+staged,8);put(out+24,q->tree.bytes_total,8);
 put(out+32,q->tree.at.sequence,8);
 /* The authenticated owner has sampled the staged boundary and may park. */
 if(q->paused)q->pause_seen=true;
 return PO64_OK;
}
enum po64_status ex131_cancel(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t id){
 if(!q||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r)||q->id!=id)return PO64_DENIED;
 if(q->op==EX140_PREVIEW_OP&&get(q->edit,4)>=3){
  if(q->state==2||q->preview_cancel)return PO64_END;
  if(q->state!=1)return PO64_DENIED;
  q->preview_cancel=true;return PO64_OK; /* retirement in supervisor pump */
 }
 if(q->op!=5||!q->scope.edit_allowed)return PO64_DENIED;
 if(q->state==2||q->file_cancel)return PO64_END;
 if(q->state!=1)return PO64_DENIED;
 if(q->cross.active||(q->cross_request&&q->tree.active)||(q->file.writer.active&&(q->file_request||q->tree.active))){
  q->file_cancel=true;q->paused=q->pause_seen=false;return PO64_OK;
 }
 if(q->file_request){
  q->cross_clip.active=false;q->scope.clip_op=0;q->scope.clip=(struct po64_row){0};
  q->paused=q->pause_seen=false;q->state=2;q->result=PO64_CANCELLED;
  return PO64_OK;
 }
 if(q->state!=1||get(q->edit+4,4)!=EX131_PASTE||(!q->tree.active&&
    (q->scope.clip_op!=EX131_MARK_COPY||q->scope.clip.entry.kind!=SD64_DIRECTORY)))return PO64_DENIED;
 /* Completed durable steps remain in the explicitly incomplete directory.
  * Cancellation never deletes data or consumes an already completed result. */
 po131_tree_abandon(&q->tree);
 q->scope.clip_op=0;q->scope.clip=(struct po64_row){0};
 q->paused=q->pause_seen=false;
 q->state=2;q->result=PO64_CANCELLED;
 return PO64_OK;
}
/* Serialized with the supervisor pump. A pause before begin permits only
 * preflight and creation of the distinct staging directory, then freezes.
 * Resuming never retries or rebases an expired snapshot. */
enum po64_status ex131_pause(struct ex112_queue *q,uint32_t p,uint64_t h,uint64_t r,uint64_t id,bool pause){
 if(!q||!id)return PO64_INVALID;
 if(!authorized(q,p,h,r)||q->id!=id||q->op!=5||!q->scope.edit_allowed)return PO64_DENIED;
 if(q->state==2||q->file_cancel)return PO64_END;
 if(q->state!=1)return PO64_DENIED;
 if(q->file_request){
  if(q->cross.active&&!cross_present(q))return PO64_STALE;
  if(q->cross_request&&q->tree.active&&(!po64_snapshot_available(q->tree.source,q->tree.from)||
     !po64_snapshot_available(q->tree.service,q->tree.at)))return PO64_STALE;
  if(q->file.writer.active&&!po64_snapshot_available(q->scope.fs,q->scope.snapshot))return PO64_STALE;
  q->paused=pause;q->pause_seen=false;return PO64_OK;
 }
 if(q->state!=1||get(q->edit+4,4)!=EX131_PASTE||(!q->tree.active&&
    (q->scope.clip_op!=EX131_MARK_COPY||q->scope.clip.entry.kind!=SD64_DIRECTORY)))return PO64_DENIED;
 if(q->tree.active&&!po64_snapshot_available(q->scope.fs,q->tree.at))return PO64_STALE;
 q->paused=pause;q->pause_seen=false;return PO64_OK;
}
