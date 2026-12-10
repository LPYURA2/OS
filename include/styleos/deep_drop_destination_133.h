#ifndef STYLEOS_DEEP_DROP_DESTINATION_133_H
#define STYLEOS_DEEP_DROP_DESTINATION_133_H
#include <styleos/deep_drop_direct_copy_133.h>
/* Transfer-scoped destination lease. Only the trusted picker/supervisor
 * may admit a previously independently authorized directory and basename.
 * The recipient syscall conveys only consent for the exact offer, not an
 * object ID, path or filesystem token. The owned scope survives the picker. */
struct dd133_destination {
 struct ex111_scope scope;
 struct dd133_direct_copy copy;
 uint64_t offer,epoch;
 struct sd64_key key;
 bool requested;
};
static inline void dd133_destination_clear(struct dd133_destination *d){
 ex111_close(&d->scope);d->offer=d->epoch=0;d->requested=false;d->key=(struct sd64_key){0};
}
static inline enum po64_status dd133_destination_admit(struct dd133_destination *d,struct dd_ipc *ipc,
 uint64_t offer,struct ex111_scope *approved,const uint8_t *name,size_t n,uint64_t now){
 if(!d||!ipc||!ipc->broker.channel||!offer||!approved||!name||!n||n>SD64_NAME||!now)return PO64_INVALID;
 if(d->offer||d->copy.active)return PO64_BUSY;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,offer);
 if(!t||t->phase!=DD_OFFERED||!t->supervisor_source||t->direct_copy||t->create_pending||t->content_type!=DD_TYPE_FILE)return PO64_STALE;
 struct nf85_owner o=approved->owner;
 if(approved->users!=ipc->broker.channel->sessions||!dd133_endpoint_owner(o,t->target)||!approved->edit_allowed||!ex111_authorized(approved,o.pid,o.handle,o.root))return PO64_DENIED;
 struct sd64_key key={.parent=approved->current,.length=(uint16_t)n};
 for(size_t i=0;i<n;i++)key.name[i]=name[i];
 if(!sd64_key_valid(&key)||po134_stage_name(&key))return PO64_DENIED;
 struct ex111_path path;enum po64_status rc=ex111_capture_path(approved,&path);if(rc!=PO64_OK)return rc;
 rc=ex111_open(&d->scope,approved->fs,approved->users,o.pid,o.handle,o.root,approved->directory_root);
 if(rc==PO64_OK)rc=ex111_restore_path(&d->scope,&path);
 if(rc==PO64_OK&&!dd133_snapshot_eq(d->scope.snapshot,approved->snapshot))rc=PO64_STALE;
 if(rc==PO64_OK)rc=ex119_allow_edit(&d->scope,o.pid,o.handle,o.root);
 if(rc!=PO64_OK){dd133_destination_clear(d);return rc;}
 d->offer=offer;d->epoch=t->selection_epoch;d->key=key;return PO64_OK;
}
/* Trap-safe: no disk access. Only the authenticated target can confirm. */
static inline enum dd_status dd133_destination_request(struct dd133_destination *d,struct dd_ipc *ipc,
 struct dd_endpoint caller,uint64_t offer,uint64_t now){
 if(!d||!ipc||!offer||!now)return DD_INVALID;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,offer);
 if(!t)return DD_STALE;
 if(caller.pid!=t->target.pid||caller.generation!=t->target.generation||caller.root!=t->target.root)return DD_DENIED;
 if(d->offer!=offer)return DD_DENIED;
 if(d->requested||d->copy.active)return DD_BUSY;
 if(t->phase!=DD_OFFERED||t->direct_copy||t->create_pending||t->selection_epoch!=d->epoch||!t->supervisor_source)return DD_STALE;
 if(!ex111_authorized(&d->scope,caller.pid,caller.generation,caller.root))return DD_DENIED;
 d->requested=true;t->create_pending=true;return DD_OK;
}
/* Refused admissions after consent must yield a definite negative receipt
 * only if no disk transaction started. No positive result is fabricated. */
static inline void dd133_destination_reject(struct dd133_destination *d,struct dd_ipc *ipc,uint64_t now){
 struct dd_transfer *t=dd_lookup(&ipc->broker,d->offer);
 if(t&&t->create_pending&&t->phase==DD_OFFERED){
  t->create_pending=false;t->direct_copy=t->replace_copy=true;t->phase=DD_REJECTED;dd133_direct_refresh(t,now);
 }
 dd133_destination_clear(d);
}
/* Serialized worker only. Wait for source admission receipt rather than
 * racing ordinary streaming. Each pump advances the existing copy cursor. */
static inline bool dd133_destination_pump(struct dd133_destination *d,struct dd_ipc *ipc,
 struct dd133_file_source *source,struct ex111_scope *a,uint64_t now){
 if(!d||!d->offer||!ipc||!source||!now)return false;
 if(d->copy.active){
  if(d->copy.staged||d->copy.finishing)(void)dd133_direct_commit(&d->copy,ipc,now);
  else (void)dd133_direct_step(&d->copy,ipc,now);
  if(!d->copy.active)dd133_destination_clear(d);
  return true;
 }
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,d->offer);
 if(!t||t->phase!=DD_OFFERED||t->selection_epoch!=d->epoch){dd133_destination_clear(d);return true;}
 if(!d->requested)return false;
 if(source->transfer!=d->offer||!dd133_managed_scope(source,a)||!ex111_authorized(&d->scope,d->scope.owner.pid,d->scope.owner.handle,d->scope.owner.root)||!d->scope.edit_allowed||!po64_snapshot_available(d->scope.fs,d->scope.snapshot)){
  dd133_destination_reject(d,ipc,now);return true;
 }
 if(!source->claimed)return false;
 enum po64_status rc=dd133_direct_adopt(&d->copy,ipc,source,a,&d->scope,d->scope.snapshot,d->key.parent,d->key.name,d->key.length,now);
 if(rc==PO64_BUSY)return false;
 if(rc!=PO64_OK){
  if(rc==PO64_IO||rc==PO64_CORRUPT||rc==PO64_UNCERTAIN){t->deadline=now;(void)dd_ipc_reconcile(ipc,now);dd133_destination_clear(d);}
  else dd133_destination_reject(d,ipc,now);
  return true;
 }
 t=dd_lookup(&ipc->broker,d->offer);t->create_pending=false;return true;
}
/* Close the one-shot lease before either involved mount is torn down. */
static inline bool dd133_destination_before_unmount(struct dd133_destination *d,struct dd_ipc *ipc,struct po64_service *fs,uint64_t now){
 if(!d||!ipc||!fs||!now)return false;
 if(!d->offer)return true;
 (void)dd_ipc_reconcile(ipc,now);
 if(d->copy.active){if(!dd133_direct_before_unmount(&d->copy,ipc,fs,now))return false;if(!d->copy.active)dd133_destination_clear(d);return true;}
 if(d->scope.fs==fs)dd133_destination_reject(d,ipc,now);
 return true;
}
/* A receiver may request the system picker without a pre-admitted path.
 * Only a trusted UI can resolve/approve the directory; the app supplies no path. */
struct dd133_picker {uint64_t offer,epoch;struct dd_endpoint target;};
static inline struct dd_transfer *dd133_picker_live(struct dd133_picker *p,struct dd_ipc *ipc,uint64_t now){
 if(!p||!p->offer||!ipc||!now)return 0;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,p->offer);
 if(!t||t->phase!=DD_OFFERED||!t->create_pending||t->selection_epoch!=p->epoch||
    t->target.pid!=p->target.pid||t->target.generation!=p->target.generation||t->target.root!=p->target.root||t->target.window!=p->target.window){*p=(struct dd133_picker){0};return 0;}
 return t;
}
static inline enum dd_status dd133_picker_request(struct dd133_picker *p,struct dd133_destination *d,struct dd_ipc *ipc,struct dd_endpoint caller,uint64_t id,uint64_t now){
 if(!p||!d||!ipc||!id||!now)return DD_INVALID;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,id);
 if(!t)return DD_STALE;
 if(caller.pid!=t->target.pid||caller.generation!=t->target.generation||caller.root!=t->target.root)return DD_DENIED;
 if(dd133_picker_live(p,ipc,now)||d->offer||d->copy.active)return DD_BUSY;
 if(t->phase!=DD_OFFERED||t->create_pending||!t->supervisor_source||t->direct_copy||t->content_type!=DD_TYPE_FILE||!t->name_length)return DD_STALE;
 *p=(struct dd133_picker){id,t->selection_epoch,t->target};t->create_pending=true;return DD_OK;
}
static inline bool dd133_picker_cancel(struct dd133_picker *p,struct dd_ipc *ipc,uint64_t now){
 struct dd_transfer *t=dd133_picker_live(p,ipc,now);if(!t)return false;
 /* No transaction has started. Both endpoints can receive a definite
  * negative result instead of mistaking explicit cancellation for a lost receipt. */
 t->create_pending=false;t->direct_copy=t->replace_copy=true;t->phase=DD_REJECTED;
 dd133_direct_refresh(t,now);*p=(struct dd133_picker){0};return true;
}
static inline enum po64_status dd133_picker_choose(struct dd133_picker *p,struct dd133_destination *d,struct dd_ipc *ipc,struct ex111_scope *approved,uint64_t now){
 struct dd_transfer *t=dd133_picker_live(p,ipc,now);if(!t)return PO64_STALE;
 if(d->offer||d->copy.active)return PO64_BUSY;
 uint64_t id=t->id;t->create_pending=false;
 enum po64_status rc=dd133_destination_admit(d,ipc,id,approved,t->name,t->name_length,now);
 t=dd_lookup(&ipc->broker,id);
 if(rc!=PO64_OK){if(t)t->create_pending=true;return rc;}
 if(dd133_destination_request(d,ipc,p->target,id,now)!=DD_OK){dd133_destination_clear(d);if(t)t->create_pending=true;return PO64_DENIED;}
 *p=(struct dd133_picker){0};return PO64_OK;
}
/* Trusted browser: a fixed-size viewport, not a directory or depth limit.
 * Every navigation uses the exact scope snapshot and visible ordinal. */
#include <styleos/deep_drop_picker_view.h>
struct dd133_picker_browser {struct ex111_scope scope;uint64_t offer,first;struct dd133_picker_page page;};
static inline void dd133_browser_clear(struct dd133_picker_browser *b){*b=(struct dd133_picker_browser){0};}
static inline void dd133_browser_name(char *out,const struct sd64_key *key){
 for(size_t i=0;i<key->length;i++)out[i]=(char)key->name[i];
 out[key->length]=0;
}
static inline enum po64_status dd133_browser_page(struct dd133_picker_browser *b,struct ex111_scope *scope,uint64_t first){
 struct dd133_picker_page page={0};struct po64_row row;uint64_t ordinal=0;
 struct nf85_owner o=scope->owner;
 enum po64_status rc=ex161_path_label(scope,&row,&ordinal);
 if(rc==PO64_OK)dd133_browser_name(page.directory,&row.entry.key);
 else if(rc!=PO64_END)return rc;
 if(first>UINT64_MAX-DD133_PICK_ROWS)return PO64_INVALID;
 for(unsigned i=0;i<=DD133_PICK_ROWS;i++){
  rc=ex111_row(scope,o.pid,o.handle,o.root,first+i,&row);
  if(rc==PO64_END)break;
  if(rc!=PO64_OK)return rc;
  if(i==DD133_PICK_ROWS){page.next=true;break;}
  dd133_browser_name(page.names[i],&row.entry.key);page.folder[i]=row.entry.kind==SD64_DIRECTORY;page.count++;
 }
 page.previous=first!=0;page.up=scope->depth>1;b->scope=*scope;b->page=page;b->first=first;return PO64_OK;
}
static inline bool dd133_browser_live(struct dd133_picker_browser *b,struct dd133_picker *p,struct dd_ipc *ipc,uint64_t now){
 struct dd_transfer *t=dd133_picker_live(p,ipc,now);
 if(!t||b->offer!=t->id){dd133_browser_clear(b);return false;}
 return b->scope.edit_allowed&&ex111_authorized(&b->scope,p->target.pid,p->target.generation,p->target.root)&&po64_snapshot_available(b->scope.fs,b->scope.snapshot);
}
static inline enum po64_status dd133_browser_open(struct dd133_picker_browser *b,struct dd133_picker *p,struct dd_ipc *ipc,struct ex111_scope *approved,uint64_t now){
 struct dd_transfer *t=dd133_picker_live(p,ipc,now);if(!t)return PO64_STALE;
 if(!approved||approved->users!=ipc->broker.channel->sessions||!approved->edit_allowed||!ex111_authorized(approved,p->target.pid,p->target.generation,p->target.root))return PO64_DENIED;
 enum po64_status rc=dd133_browser_page(b,approved,0);
 if(rc==PO64_OK){b->offer=t->id;dd133_direct_refresh(t,now);}return rc;
}
static inline enum po64_status dd133_browser_move(struct dd133_picker_browser *b,struct dd133_picker *p,struct dd_ipc *ipc,unsigned action,uint64_t now){
 if(!dd133_browser_live(b,p,ipc,now))return PO64_STALE;
 struct ex111_scope s=b->scope;struct nf85_owner o=s.owner;uint64_t first=b->first;enum po64_status rc=PO64_OK;
 if(action==DD133_PICK_PREV&&b->page.previous)first-=DD133_PICK_ROWS;
 else if(action==DD133_PICK_NEXT&&b->page.next)first+=DD133_PICK_ROWS;
 else if(action==DD133_PICK_UP&&b->page.up){rc=ex111_up(&s,o.pid,o.handle,o.root);first=0;}
 else if(action<b->page.count&&b->page.folder[action]){rc=ex111_enter(&s,o.pid,o.handle,o.root,first+action);first=0;}
 else return PO64_DENIED;
 if(rc==PO64_OK)rc=dd133_browser_page(b,&s,first);
 if(rc==PO64_OK)dd133_direct_refresh(dd_lookup(&ipc->broker,b->offer),now);
 return rc;
}
static inline enum po64_status dd133_browser_save(struct dd133_picker_browser *b,struct dd133_picker *p,struct dd133_destination *d,struct dd_ipc *ipc,uint64_t now){
 if(!dd133_browser_live(b,p,ipc,now))return PO64_STALE;
 enum po64_status rc=dd133_picker_choose(p,d,ipc,&b->scope,now);
 if(rc==PO64_OK)dd133_browser_clear(b);
 return rc;
}
#endif
