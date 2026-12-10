#ifndef STYLEOS_DEEP_DROP_FILE_SOURCE_133_H
#define STYLEOS_DEEP_DROP_FILE_SOURCE_133_H
#include <styleos/deep_drop_ipc.h>
#include <styleos/explorer_scope_111.h>
/* Trusted serialized supervisor job. One per scoped Explorer worker; the
 * underlying native file reader is exclusive. No user pointer retained.
 * Admission/take/cancel do not perform disk I/O. Only pump resolves a row.
 * A source grant is retired after transfer expiry, cancellation or receipt. */
struct dd133_file_request {uint64_t gesture,mount,sequence,directory,ordinal,id,revision,bytes;};
struct dd133_file_receipt {uint64_t gesture,grant,transfer,bytes;};
struct dd133_file_source {
 struct nf85_owner owner;
 struct dd133_file_request request;
 uint64_t grant,transfer;
 enum po64_status result;
 bool pending,claimed;
 /* An admitted secondary volume has no native FILE85 broker. Read it
  * through the same verified StyleFS cursor, owned only by the worker. */
 struct po64_service *managed_fs;
 struct pp96_reader managed_reader;
 uint64_t managed_token,queued;
 size_t buffered,sent;
 bool verified,managed_primary,replace_finished,direct_handoff;
 uint64_t replace_token;
 struct nf85_owner replace_owner;
 struct nf133_copy replacement;
 uint8_t data[PP96_STEP_SECTORS*BS_SECTOR_BYTES];
};
static inline bool dd133_same_owner(struct nf85_owner a,struct nf85_owner b){
 return a.pid==b.pid&&a.session==b.session&&a.handle==b.handle&&a.root==b.root;
}
static inline bool dd133_endpoint_owner(struct nf85_owner o,struct dd_endpoint e){
 return o.pid==e.pid&&o.handle==e.generation&&o.root==e.root;
}
static inline struct dd_endpoint dd133_caller(struct nf85_owner o){
 return (struct dd_endpoint){.pid=o.pid,.generation=o.handle,.root=o.root};
}
static inline bool dd133_gesture_live(struct dd_ipc *ipc,struct nf85_owner o,uint64_t id,uint64_t now){
 if(!ipc||!ipc->broker.channel||!id||!now)return false;
 (void)dd_ipc_reconcile(ipc,now);
 return ipc->gesture.id==id&&dd133_endpoint_owner(o,ipc->gesture.source);
}
static inline bool dd133_transfer_live(struct dd_ipc *ipc,struct dd133_file_source *j,uint64_t now){
 if(!j->transfer||!ipc||!ipc->broker.channel)return false;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
 return t&&dd133_endpoint_owner(j->owner,t->source);
}
static inline enum po64_status dd133_file_submit(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct ex111_scope *scope,struct nf85_service *f,struct nf85_owner o,struct dd133_file_request request,uint64_t now){
 if(!j||!scope||!f||!request.gesture||!request.mount||!request.sequence||!request.directory||request.id<2||!request.revision)return PO64_INVALID;
 if(j->pending||j->grant||j->managed_fs)return PO64_BUSY;
 if(!ex111_authorized(scope,o.pid,o.handle,o.root)||!dd133_same_owner(scope->owner,o)||
    !f->ready||f->sessions!=scope->users||!dd133_gesture_live(ipc,o,request.gesture,now))return PO64_DENIED;
 if(request.mount!=scope->snapshot.mount||request.sequence!=scope->snapshot.sequence||request.directory!=scope->current)return PO64_STALE;
 *j=(struct dd133_file_source){.owner=o,.request=request,.result=PO64_BUSY,.pending=true,
  .managed_fs=scope->fs==f->fs?0:scope->fs};return PO64_OK;
}
/* Installed scope source is supervised on the primary as well, so the
 * recipient can select the direct route BEFORE any reader owns the disk. */
static inline enum po64_status dd133_file_submit_supervised(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct ex111_scope *scope,struct nf85_service *f,struct nf85_owner o,struct dd133_file_request request,uint64_t now){
 enum po64_status rc=dd133_file_submit(j,ipc,scope,f,o,request,now);
 if(rc==PO64_OK&&scope->fs==f->fs){j->managed_fs=f->fs;j->managed_primary=true;}
 return rc;
}
/* Trap-safe admission: no I/O, no grant issuance. Exact target and offered
 * state required. The supplied token is checked by the existing two-grant
 * broker in the supervisor before any destination data can be modified. */
static inline enum dd_status dd133_file_replace_request(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct dd_endpoint caller,uint64_t id,uint64_t token,uint64_t now){
 if(!j||!ipc||!id||!token||!now)return DD_INVALID;
 if(!j->managed_primary||j->transfer!=id)return DD_STALE;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,id);
 if(!t)return DD_STALE;
 if(caller.pid!=t->target.pid||caller.generation!=t->target.generation||caller.root!=t->target.root)return DD_DENIED;
 if(t->phase!=DD_OFFERED||t->create_pending||j->replace_token||!t->supervisor_source)return DD_STALE;
 enum dd_status rc=dd_accept(&ipc->broker,t->target,id,now);if(rc!=DD_OK)return rc;
 j->replace_token=token;j->replace_owner=(struct nf85_owner){t->target.pid,j->owner.session,t->target.generation,t->target.root};
 t->direct_copy=t->replace_copy=true;return DD_OK;
}
/* Private principal namespace, distinct from FILE85 and Explorer preview.
 * Only this trusted worker can use the token; never return it to CPL3. */
static inline uint64_t dd133_managed_principal(const struct dd133_file_source *j){return UINT64_C(0x2000000000000000)|j->owner.pid;}
static inline bool dd133_managed_scope(const struct dd133_file_source *j,struct ex111_scope *scope){
 return scope&&scope->fs==j->managed_fs&&ex111_authorized(scope,j->owner.pid,j->owner.handle,j->owner.root)&&
  dd133_same_owner(scope->owner,j->owner)&&scope->current==j->request.directory&&
  scope->snapshot.mount==j->request.mount&&scope->snapshot.sequence==j->request.sequence&&
  po64_snapshot_available(j->managed_fs,scope->snapshot);
}
static inline void dd133_managed_wipe(struct dd133_file_source *j){
 volatile uint8_t *p=j->data;for(size_t i=0;i<sizeof j->data;i++)p[i]=0;j->buffered=j->sent=0;
}
static inline bool dd133_managed_release(struct dd133_file_source *j){
 struct po64_service *fs=j->managed_fs;
 if(j->managed_reader.active){
  if(fs->reader==&j->managed_reader){if(po96_cancel(fs,&j->managed_reader)!=PO64_CANCELLED)return false;}
  else if(pp96_cancel(&j->managed_reader)!=PP64_CANCELLED)return false;
 }
 if(j->managed_token&&(!fs->active||fs->mount_id!=j->request.mount))j->managed_token=0;
 if(j->managed_token){
  enum po64_status r=po64_revoke(fs,dd133_managed_principal(j),j->managed_token);
  if(r!=PO64_OK&&r!=PO64_STALE&&r!=PO64_DENIED)return false;
  j->managed_token=0;
 }
 return true;
}
static inline bool dd133_managed_abort(struct dd133_file_source *j,struct dd_ipc *ipc,uint64_t now){
 if(j->pending){uint64_t ignored=0;(void)dd_ipc_call(ipc,dd133_caller(j->owner),DD_CALL_DECLINE,j->request.gesture,0,0,now,&ignored);}
 if(j->transfer){
  /* Trusted worker invalidates its own failed offer, even after the
   * source process loses authority. Never fabricate a receipt. */
  struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
  if(t&&t->phase<DD_COMMITTING){t->deadline=now;(void)dd_ipc_reconcile(ipc,now);}
 }
 j->pending=false;j->result=PO64_STALE;dd133_managed_wipe(j);
 if(!dd133_managed_release(j))return false;
 j->managed_fs=0;j->transfer=0;return true;
}
static inline bool dd133_managed_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct dd133_file_source *j=ctx;
 if(at<j->queued||at-j->queued!=j->buffered||n>sizeof j->data-j->buffered||at>j->request.bytes||n>j->request.bytes-at)return false;
 for(size_t i=0;i<n;i++)j->data[j->buffered+i]=p[i];
 j->buffered+=n;return true;
}
static inline bool dd133_managed_pump(struct dd133_file_source *j,struct dd_ipc *ipc,struct ex111_scope *scope,uint64_t now){
 if(!j->managed_fs)return false;
 if(j->pending){
  if(!dd133_managed_scope(j,scope)||!dd133_gesture_live(ipc,j->owner,j->request.gesture,now))return dd133_managed_abort(j,ipc,now);
  struct po64_row row;enum po64_status rc=ex111_row(scope,j->owner.pid,j->owner.handle,j->owner.root,j->request.ordinal,&row);
  if(rc==PO64_BUSY)return false;
  if(rc!=PO64_OK||row.entry.kind!=SD64_FILE||row.entry.key.parent!=j->request.directory||row.entry.target!=j->request.id||row.revision!=j->request.revision||row.bytes!=j->request.bytes)return dd133_managed_abort(j,ipc,now);
  uint64_t token=0;rc=po64_grant(j->managed_fs,dd133_managed_principal(j),&row.entry.key,row.entry.target,row.revision,&token);
  if(rc==PO64_BUSY)return false;
  if(rc!=PO64_OK)return dd133_managed_abort(j,ipc,now);
  j->managed_token=token;
  uint64_t transfer=0;enum dd_status d=dd_ipc_call(ipc,dd133_caller(j->owner),DD_CALL_STREAM_BEGIN_FILE,j->request.gesture,0,j->request.bytes,now,&transfer);
  if(d!=DD_OK)return dd133_managed_abort(j,ipc,now);
  struct dd_transfer *t=dd_lookup(&ipc->broker,transfer);t->supervisor_source=true;
  t->name_length=row.entry.key.length;for(size_t i=0;i<t->name_length;i++)t->name[i]=row.entry.key.name[i];
  j->transfer=transfer;j->pending=false;j->result=PO64_OK;return true;
 }
 if(!dd133_transfer_live(ipc,j,now))return dd133_managed_abort(j,ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
 if(!t->supervisor_source||(!j->verified&&!dd133_managed_scope(j,scope)))return dd133_managed_abort(j,ipc,now);
 if(t->phase!=DD_ACCEPTED||t->size)return false;
 if(j->verified&&!j->buffered){
  if(!dd133_managed_release(j))return false;
  if(!j->request.bytes&&!t->empty_ready)return dd_stream_seal_empty(&ipc->broker,t->source,t->id,now)==DD_OK;
  return false;
 }
 if(j->buffered){
  if(j->verified&&!dd133_managed_release(j))return false;
  size_t n=j->buffered-j->sent;if(n>DD_TEXT_MAX)n=DD_TEXT_MAX;
  enum dd_status d=dd_stream_write(&ipc->broker,t->source,t->id,now,j->data+j->sent,n);
  if(d==DD_BUSY)return false;
  if(d!=DD_OK)return dd133_managed_abort(j,ipc,now);
  j->sent+=n;j->queued+=n;if(j->sent==j->buffered)dd133_managed_wipe(j);return true;
 }
 if(!j->managed_reader.active){
  enum po64_status rc=po96_begin(j->managed_fs,dd133_managed_principal(j),j->managed_token,&j->managed_reader);
  if(rc==PO64_BUSY)return false;
  if(rc!=PO64_OK)return dd133_managed_abort(j,ipc,now);
  return true;
 }
 bool done=false;enum po64_status rc=po96_step(j->managed_fs,&j->managed_reader,dd133_managed_sink,j,&done);
 if(rc==PO64_BUSY)return false;
 if(rc!=PO64_OK||done!=(j->buffered==j->request.bytes-j->queued)||(!done&&!j->buffered))return dd133_managed_abort(j,ipc,now);
 j->verified=done;return true;
}
/* Retire before an admitted secondary mount is torn down. */
static inline bool dd133_file_before_unmount(struct dd133_file_source *j,struct dd_ipc *ipc,struct po64_service *fs,uint64_t now){
 return j->managed_fs!=fs||(!j->direct_handoff&&!j->replace_token&&dd133_managed_abort(j,ipc,now));
}
static inline void dd133_replace_refresh(struct dd_transfer *t,uint64_t now){
 t->deadline=t->idle_ticks>UINT64_MAX-now?UINT64_MAX:now+t->idle_ticks;
}
/* One existing same-volume transaction, not two competing native streams. */
static inline bool dd133_replace_pump(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct ex111_scope *scope,struct nf85_service *f,uint64_t now){
 bool live=dd133_transfer_live(ipc,j,now);
 struct dd_transfer *t=live?dd_lookup(&ipc->broker,j->transfer):0;
 if(j->replace_finished){
  if(j->grant){enum po64_status rc=nf133_retire_read(f,j->owner,j->request.mount,j->grant);
   if(rc!=PO64_OK&&rc!=PO64_STALE)return false;
   j->grant=0;}
  if(!live||j->claimed){if(!dd133_managed_abort(j,ipc,now))return false;j->replace_token=0;return true;}
  return false;
 }
 enum po64_status rc=PO64_OK;
 if(!live||!dd133_managed_scope(j,scope)){
  if(j->replacement.files){rc=nf133_copy_cancel(&j->replacement);if(j->replacement.files)return false;}
  rc=PO64_CANCELLED;
 }else if(!j->replacement.files){
  if(!dd133_managed_release(j))return false;
  if(!j->grant){struct dd133_file_request r=j->request;
   rc=ex133_grant_read(scope,f,j->owner.pid,j->owner.handle,j->owner.root,
     (struct po64_snapshot){r.mount,r.sequence},r.directory,r.ordinal,r.id,r.revision,r.bytes,&j->grant);
   if(rc==PO64_BUSY)return false;
  }
  if(rc==PO64_OK)rc=nf133_copy_begin(&j->replacement,f,j->owner,j->grant,j->replace_owner,j->replace_token);
  if(rc==PO64_BUSY)return false;
  if(rc==PO64_OK)return true;
 }else if(!j->replacement.staged){
  bool done=false;rc=nf133_copy_step(&j->replacement,&done);
  if(rc==PO64_BUSY)return false;
  if(rc==PO64_OK&&j->replacement.files){
   uint64_t bytes=j->replacement.cursor.writer.offset;
   if(bytes>t->total||bytes<t->consumed||(done&&bytes!=t->total))rc=PO64_CORRUPT;
   else{if(bytes>t->consumed||done)dd133_replace_refresh(t,now);t->consumed=bytes;return true;}
  }
  if(rc==PO64_OK)rc=PO64_UNCERTAIN;
 }else{
  t->phase=DD_COMMITTING;rc=nf133_copy_commit(&j->replacement);
  if(rc==PO64_BUSY){t->phase=DD_ACCEPTED;return false;}
 }
 /* A failed active cursor must be retired; cancellation does not make an
  * uncertain commit a known failure. */
 if(j->replacement.files){(void)nf133_copy_cancel(&j->replacement);if(j->replacement.files)return false;if(rc==PO64_OK)rc=PO64_UNCERTAIN;}
 j->replace_finished=true;
 if(t){
  if(rc==PO64_OK){t->phase=DD_COMMITTED;dd133_replace_refresh(t,now);}
  else if(rc==PO64_DENIED||rc==PO64_STALE||rc==PO64_CANCELLED||rc==PO64_FULL){t->phase=DD_REJECTED;dd133_replace_refresh(t,now);}
  else{t->deadline=now;(void)dd_ipc_reconcile(ipc,now);}
 }
 return true;
}
static inline bool dd133_file_pump(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct ex111_scope *scope,struct nf85_service *f,uint64_t now){
 if(!j||!j->request.gesture)return false;
 if(j->direct_handoff)return false;
 if(j->replace_token)return dd133_replace_pump(j,ipc,scope,f,now);
 if(j->managed_fs)return dd133_managed_pump(j,ipc,scope,now);
 if(j->grant){
  if(dd133_transfer_live(ipc,j,now))return false;
  enum po64_status r=nf133_retire_read(f,j->owner,j->request.mount,j->grant);
  if(r!=PO64_OK&&r!=PO64_STALE)return false;
  j->grant=j->transfer=0;j->result=PO64_STALE;return true;
 }
 if(!j->pending)return false;
 if(!dd133_gesture_live(ipc,j->owner,j->request.gesture,now)){
  j->pending=false;j->result=PO64_STALE;return true;
 }
 struct dd133_file_request r=j->request;
 uint64_t token=0;struct sd64_key name={0};
 enum po64_status status=ex133_grant_read_named(scope,f,j->owner.pid,j->owner.handle,j->owner.root,
  (struct po64_snapshot){r.mount,r.sequence},r.directory,r.ordinal,r.id,r.revision,r.bytes,&token,&name);
 if(status==PO64_BUSY)return false;
 j->pending=false;j->result=status;
 if(status!=PO64_OK){uint64_t ignored=0;(void)dd_ipc_call(ipc,dd133_caller(j->owner),DD_CALL_DECLINE,r.gesture,0,0,now,&ignored);return true;}
 j->grant=token;
 uint64_t transfer=0;
 enum dd_status d=dd_ipc_call(ipc,dd133_caller(j->owner),DD_CALL_STREAM_BEGIN_FILE,r.gesture,0,r.bytes,now,&transfer);
 if(d!=DD_OK){
  uint64_t ignored=0;(void)dd_ipc_call(ipc,dd133_caller(j->owner),DD_CALL_DECLINE,r.gesture,0,0,now,&ignored);
  enum po64_status close=nf133_retire_read(f,j->owner,r.mount,token);
  if(close==PO64_OK||close==PO64_STALE)j->grant=0;
  j->result=PO64_DENIED;return true;
 }
 /* The serialized worker attaches the verified basename before the recipient runs. */
 struct dd_transfer *t=dd_lookup(&ipc->broker,transfer);
 t->name_length=name.length;for(size_t i=0;i<name.length;i++)t->name[i]=name.name[i];
 j->transfer=transfer;j->result=PO64_OK;return true;
}
static inline enum po64_status dd133_file_take(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct nf85_owner o,struct dd133_file_receipt *out,uint64_t now){
 if(!j||!out||!j->request.gesture||!dd133_same_owner(j->owner,o)||j->claimed)return PO64_DENIED;
 if(j->pending)return PO64_BUSY;
 if(j->result!=PO64_OK){j->claimed=true;return j->result;}
 if((!j->grant&&!j->managed_fs)||!dd133_transfer_live(ipc,j,now)){j->claimed=true;return PO64_STALE;}
 *out=(struct dd133_file_receipt){j->request.gesture,j->managed_fs?0:j->grant,j->transfer,j->request.bytes};j->claimed=true;return PO64_OK;
}
static inline enum po64_status dd133_file_cancel(struct dd133_file_source *j,struct dd_ipc *ipc,struct nf85_owner o,uint64_t gesture,uint64_t now){
 if(!j||!ipc||!gesture||j->request.gesture!=gesture||!dd133_same_owner(j->owner,o)||j->claimed)return PO64_DENIED;
 uint64_t ignored=0;
 if(j->pending){(void)dd_ipc_call(ipc,dd133_caller(o),DD_CALL_DECLINE,gesture,0,0,now,&ignored);j->pending=false;j->result=PO64_CANCELLED;j->claimed=true;return PO64_OK;}
 if(j->transfer){enum dd_status d=dd_ipc_call(ipc,dd133_caller(o),DD_CALL_CANCEL,j->transfer,0,0,now,&ignored);if(d==DD_BUSY)return PO64_BUSY;}
 j->result=PO64_CANCELLED;j->claimed=true;return PO64_OK;
}
#endif
