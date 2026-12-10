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
 if(j->pending||j->grant)return PO64_BUSY;
 if(!ex111_authorized(scope,o.pid,o.handle,o.root)||!dd133_same_owner(scope->owner,o)||
    !f->ready||f->fs!=scope->fs||f->sessions!=scope->users||!dd133_gesture_live(ipc,o,request.gesture,now))return PO64_DENIED;
 if(request.mount!=scope->snapshot.mount||request.sequence!=scope->snapshot.sequence||request.directory!=scope->current)return PO64_STALE;
 *j=(struct dd133_file_source){.owner=o,.request=request,.result=PO64_BUSY,.pending=true};return PO64_OK;
}
static inline bool dd133_file_pump(struct dd133_file_source *j,struct dd_ipc *ipc,
 struct ex111_scope *scope,struct nf85_service *f,uint64_t now){
 if(!j||!j->request.gesture)return false;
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
 if(!j->grant||!dd133_transfer_live(ipc,j,now)){j->claimed=true;return PO64_STALE;}
 *out=(struct dd133_file_receipt){j->request.gesture,j->grant,j->transfer,j->request.bytes};j->claimed=true;return PO64_OK;
}
static inline enum po64_status dd133_file_cancel(struct dd133_file_source *j,struct dd_ipc *ipc,struct nf85_owner o,uint64_t gesture,uint64_t now){
 if(!j||!ipc||!gesture||j->request.gesture!=gesture||!dd133_same_owner(j->owner,o)||j->claimed)return PO64_DENIED;
 uint64_t ignored=0;
 if(j->pending){(void)dd_ipc_call(ipc,dd133_caller(o),DD_CALL_DECLINE,gesture,0,0,now,&ignored);j->pending=false;j->result=PO64_CANCELLED;j->claimed=true;return PO64_OK;}
 if(j->transfer){enum dd_status d=dd_ipc_call(ipc,dd133_caller(o),DD_CALL_CANCEL,j->transfer,0,0,now,&ignored);if(d==DD_BUSY)return PO64_BUSY;}
 j->result=PO64_CANCELLED;j->claimed=true;return PO64_OK;
}
#endif
