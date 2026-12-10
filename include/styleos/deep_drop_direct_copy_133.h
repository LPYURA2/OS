#ifndef STYLEOS_DEEP_DROP_DIRECT_COPY_133_H
#define STYLEOS_DEEP_DROP_DIRECT_COPY_133_H
#include <styleos/deep_drop_file_source_133.h>
/* Trusted supervisor only. The caller has explicit source selection and
 * destination consent from the two authenticated applications. Both scopes
 * must be live, supervisor-owned, and remain allocated until terminal.
 * No public syscall or destination scope acquisition is provided here.
 * One registered transaction per affected volume; no overwrite. */
struct dd133_direct_copy {
 struct po131_cross copy; /* .file is the same-volume cursor as well */
 struct ex111_scope *source,*target;
 struct dd133_file_source *handoff;
 struct po64_service *from,*to;
 struct nf85_owner a,b;
 struct po64_snapshot source_at,target_at;
 uint64_t source_dir,target_dir,transfer,epoch;
 bool active,staged,finishing;
 enum po64_status result;
};
static inline bool dd133_snapshot_eq(struct po64_snapshot a,struct po64_snapshot b){return a.mount==b.mount&&a.sequence==b.sequence;}
static inline bool dd133_direct_live(struct dd133_direct_copy *j,struct dd_ipc *ipc,uint64_t now){
 if(!j||!j->active||!ipc||!ipc->broker.channel||!now)return false;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
 return t&&t->direct_copy&&t->phase==DD_ACCEPTED&&j->epoch==ipc->broker.channel->sessions->selection_epoch&&
  dd133_endpoint_owner(j->a,t->source)&&dd133_endpoint_owner(j->b,t->target)&&
  j->source->fs==j->from&&j->target->fs==j->to&&j->target->edit_allowed&&
  ex111_authorized(j->source,j->a.pid,j->a.handle,j->a.root)&&ex111_authorized(j->target,j->b.pid,j->b.handle,j->b.root)&&
  j->source->current==j->source_dir&&j->target->current==j->target_dir&&
  dd133_snapshot_eq(j->source->snapshot,j->source_at)&&dd133_snapshot_eq(j->target->snapshot,j->target_at)&&
  po64_snapshot_available(j->from,j->source_at)&&po64_snapshot_available(j->to,j->target_at);
}
static inline void dd133_direct_refresh(struct dd_transfer *t,uint64_t now){
 t->deadline=t->idle_ticks>UINT64_MAX-now?UINT64_MAX:now+t->idle_ticks;
}
/* No caller-controlled destination path: only a basename under the explicitly
 * admitted target directory. Unchanged snapshot is required on both sides. */
static inline enum po64_status dd133_direct_begin(struct dd133_direct_copy *j,struct dd_ipc *ipc,
 struct ex111_scope *a,struct ex111_scope *b,struct dd133_file_request r,
 struct po64_snapshot target_at,uint64_t target_dir,const uint8_t *name,size_t n,uint64_t now){
 if(!j||!ipc||!ipc->broker.channel||!a||!b||a==b||j->active||j->copy.file.writer.active||!now||!r.gesture||!name||!n||n>SD64_NAME)return PO64_INVALID;
 (void)dd_ipc_reconcile(ipc,now);
 struct dd_gesture g=ipc->gesture;
 if(g.id!=r.gesture||!dd133_endpoint_owner(a->owner,g.source)||!dd133_endpoint_owner(b->owner,g.target)||
  a->users!=ipc->broker.channel->sessions||b->users!=a->users||a->owner.session!=b->owner.session||
  !ex111_authorized(a,a->owner.pid,a->owner.handle,a->owner.root)||!ex111_authorized(b,b->owner.pid,b->owner.handle,b->owner.root)||!b->edit_allowed)return PO64_DENIED;
 if(!dd133_snapshot_eq(a->snapshot,(struct po64_snapshot){r.mount,r.sequence})||a->current!=r.directory||
  !dd133_snapshot_eq(b->snapshot,target_at)||b->current!=target_dir)return PO64_STALE;
 struct sd64_key dest={.parent=b->current,.length=(uint16_t)n};
 for(size_t i=0;i<n;i++)dest.name[i]=name[i];
 if(!sd64_key_valid(&dest)||po134_stage_name(&dest))return PO64_DENIED;
 struct po64_row row;
 enum po64_status rc=ex111_row(a,a->owner.pid,a->owner.handle,a->owner.root,r.ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_FILE||row.entry.key.parent!=a->current)return PO64_DENIED;
 if(row.entry.target!=r.id||row.revision!=r.revision||row.bytes!=r.bytes)return PO64_STALE;
 uint64_t transfer=0;
 enum dd_status d=dd_stream_begin(&ipc->broker,g.source,g.target,r.bytes,DD_TYPE_FILE,now,g.deadline,true,&transfer);
 if(d!=DD_OK)return d==DD_BUSY?PO64_BUSY:d==DD_CAPACITY||d==DD_EXHAUSTED?PO64_FULL:PO64_DENIED;
 *j=(struct dd133_direct_copy){0};
 rc=a->fs==b->fs?po131_file_begin(a->fs,a->snapshot,&row,&dest,&j->copy.file):
  po131_cross_begin(&j->copy,a->fs,a->snapshot,&row,b->fs,b->snapshot,&dest);
 if(rc!=PO64_OK){(void)dd_cancel(&ipc->broker,g.source,transfer);return rc;}
 struct dd_transfer *t=dd_lookup(&ipc->broker,transfer);
 t->direct_copy=true;t->phase=DD_ACCEPTED;t->idle_ticks=g.lifetime;dd133_direct_refresh(t,now);
 t->name_length=row.entry.key.length;for(size_t i=0;i<t->name_length;i++)t->name[i]=row.entry.key.name[i];
 ipc->gesture=(struct dd_gesture){0};
 j->source=a;j->target=b;j->from=a->fs;j->to=b->fs;j->a=a->owner;j->b=b->owner;
 j->source_at=a->snapshot;j->target_at=b->snapshot;j->source_dir=a->current;j->target_dir=b->current;
 j->transfer=transfer;j->epoch=g.selection_epoch;j->active=true;j->result=PO64_BUSY;return PO64_OK;
}
/* Adopt the installed source worker's existing offer after the source has
 * taken its receipt. Supervisor has independently admitted the target
 * scope and obtained explicit consent to create this exact basename.
 * Call only from the serialized worker, not a trap. Keep both scopes and
 * the source job alive until terminal; fence both mounts against teardown. */
static inline enum po64_status dd133_direct_adopt(struct dd133_direct_copy *j,struct dd_ipc *ipc,
 struct dd133_file_source *source,struct ex111_scope *a,struct ex111_scope *b,
 struct po64_snapshot at,uint64_t dir,const uint8_t *name,size_t n,uint64_t now){
 if(!j||!ipc||!source||!a||!b||a==b||j->active||j->copy.file.writer.active||!name||!n||n>SD64_NAME||!now)return PO64_INVALID;
 if(!source->claimed||source->pending||source->replace_token||source->direct_handoff||!source->managed_fs||source->managed_reader.active||source->queued||source->buffered||source->verified)return PO64_BUSY;
 if(!dd133_transfer_live(ipc,source,now)||!dd133_managed_scope(source,a))return PO64_STALE;
 struct dd_transfer *t=dd_lookup(&ipc->broker,source->transfer);
 if(t->phase!=DD_OFFERED||!t->supervisor_source||t->direct_copy||t->content_type!=DD_TYPE_FILE)return PO64_STALE;
 if(!dd133_endpoint_owner(b->owner,t->target)||b->users!=a->users||b->owner.session!=a->owner.session||
  !ex111_authorized(b,b->owner.pid,b->owner.handle,b->owner.root)||!b->edit_allowed)return PO64_DENIED;
 if(!dd133_snapshot_eq(b->snapshot,at)||b->current!=dir)return PO64_STALE;
 struct sd64_key dest={.parent=dir,.length=(uint16_t)n};
 for(size_t i=0;i<n;i++)dest.name[i]=name[i];
 if(!sd64_key_valid(&dest)||po134_stage_name(&dest))return PO64_DENIED;
 struct dd133_file_request r=source->request;struct po64_row row;
 enum po64_status rc=ex111_row(a,a->owner.pid,a->owner.handle,a->owner.root,r.ordinal,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_FILE||row.entry.key.parent!=a->current||row.entry.target!=r.id||row.revision!=r.revision||row.bytes!=r.bytes||t->total!=r.bytes)return PO64_STALE;
 /* No concurrent reader exists. The original private grant is no longer
  * needed once the direct cursor has been opened. Retire only at terminal,
  * so a refused destination leaves the original offer usable. */
 *j=(struct dd133_direct_copy){0};
 rc=a->fs==b->fs?po131_file_begin(a->fs,a->snapshot,&row,&dest,&j->copy.file):
  po131_cross_begin(&j->copy,a->fs,a->snapshot,&row,b->fs,b->snapshot,&dest);
 if(rc!=PO64_OK)return rc;
 t->direct_copy=t->replace_copy=true;t->phase=DD_ACCEPTED;dd133_direct_refresh(t,now);
 j->source=a;j->target=b;j->from=a->fs;j->to=b->fs;j->a=a->owner;j->b=b->owner;
 j->source_at=a->snapshot;j->target_at=b->snapshot;j->source_dir=a->current;j->target_dir=b->current;
 j->transfer=t->id;j->epoch=t->selection_epoch;j->active=true;j->result=PO64_BUSY;
 j->handoff=source;source->direct_handoff=true;return PO64_OK;
}
/* Finalize only after the filesystem has released its registered cursor.
 * A failed or uncertain publication never becomes a positive receipt. */
static inline enum po64_status dd133_direct_end(struct dd133_direct_copy *j,struct dd_ipc *ipc,enum po64_status rc,uint64_t now){
 if(j->copy.file.writer.active||j->copy.active)return PO64_BUSY;
 if(j->finishing)rc=j->result;else{j->finishing=true;j->result=rc;}
 if(j->handoff){
  struct dd133_file_source *source=j->handoff;
  if(!dd133_managed_release(source))return PO64_BUSY;
  dd133_managed_wipe(source);source->direct_handoff=false;source->managed_fs=0;source->transfer=0;j->handoff=0;
 }
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
 if(t&&t->direct_copy){
  if(rc==PO64_OK){t->phase=DD_COMMITTED;dd133_direct_refresh(t,now);}
  else if(rc==PO64_CANCELLED||rc==PO64_DENIED||rc==PO64_STALE){t->phase=DD_REJECTED;dd133_direct_refresh(t,now);}
  else{t->deadline=now;(void)dd_ipc_reconcile(ipc,now);}
 }
 j->active=false;j->staged=false;j->finishing=false;j->source=j->target=0;j->from=j->to=0;j->result=rc;return rc;
}
static inline enum po64_status dd133_direct_cancel(struct dd133_direct_copy *j,struct dd_ipc *ipc,uint64_t now){
 if(!j||!j->active||!ipc||!now)return PO64_INVALID;
 if(j->finishing)return dd133_direct_end(j,ipc,j->result,now);
 enum po64_status rc=j->from==j->to?po131_file_cancel(j->from,&j->copy.file):po131_cross_cancel(&j->copy);
 return dd133_direct_end(j,ipc,rc,now);
}
/* Supervisor calls this for either mount before releasing its service. A
 * finishing transaction preserves its actual result during cleanup. */
static inline bool dd133_direct_before_unmount(struct dd133_direct_copy *j,struct dd_ipc *ipc,struct po64_service *fs,uint64_t now){
 if(!j||!fs||!ipc||!now)return false;
 if(!j->active||(j->from!=fs&&j->to!=fs))return true;
 (void)dd133_direct_cancel(j,ipc,now);return !j->active;
}
/* A bounded pump step. No reentry or calls from a trap context. */
static inline enum po64_status dd133_direct_step(struct dd133_direct_copy *j,struct dd_ipc *ipc,uint64_t now){
 if(!j||!j->active||!ipc||!now)return PO64_INVALID;
 if(j->finishing)return dd133_direct_end(j,ipc,j->result,now);
 if(!dd133_direct_live(j,ipc,now))return dd133_direct_cancel(j,ipc,now);
 if(j->staged)return PO64_OK;
 bool done=false;
 enum po64_status rc=j->from==j->to?po131_file_step(j->from,&j->copy.file,&done):po131_cross_step(&j->copy,&done);
 if(rc!=PO64_OK){if(j->copy.file.writer.active&&rc!=PO64_BUSY)return dd133_direct_cancel(j,ipc,now);return dd133_direct_end(j,ipc,rc,now);}
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);
 uint64_t bytes=j->copy.file.writer.offset;
 if(bytes>t->total||bytes<t->consumed||(done&&bytes!=t->total))return dd133_direct_cancel(j,ipc,now);
 if(bytes>t->consumed||done)dd133_direct_refresh(t,now);
 t->consumed=bytes;j->staged=done;return PO64_OK;
}
static inline enum po64_status dd133_direct_commit(struct dd133_direct_copy *j,struct dd_ipc *ipc,uint64_t now){
 if(!j||!j->active||!ipc||!now)return PO64_INVALID;
 if(j->finishing)return dd133_direct_end(j,ipc,j->result,now);
 if(!j->staged)return PO64_INVALID;
 if(!dd133_direct_live(j,ipc,now))return dd133_direct_cancel(j,ipc,now);
 struct dd_transfer *t=dd_lookup(&ipc->broker,j->transfer);t->phase=DD_COMMITTING;
 enum po64_status rc=j->from==j->to?po131_file_commit(j->from,&j->copy.file):po131_cross_commit(&j->copy);
 if(j->copy.file.writer.active){t->phase=DD_ACCEPTED;if(rc==PO64_BUSY)return rc;return dd133_direct_cancel(j,ipc,now);}
 return dd133_direct_end(j,ipc,rc,now);
}
#endif
