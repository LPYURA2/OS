#ifndef STYLEOS_SPACE_PORTABLE_CATALOG_EXPORT_133_H
#define STYLEOS_SPACE_PORTABLE_CATALOG_EXPORT_133_H
#include <styleos/style_space_portable_catalog_133.h>
#include <styleos/style_space_portable_export_133.h>
#include <styleos/style_capsule_session_133.h>
/* Serialized supervisor only. No ordinary filesystem calls from stage,
 * signer, provider or cancellation callbacks. Exact reviewed selection
 * frozen across both catalog gates; caller owns the disjoint buffers and
 * private stage and MUST discard stage on any failure. No publication here.
 * Files flow from po132_read_record once per file during export; only
 * one package at a time occupies the existing package review scratch. */
struct sp133_pce_request {
 struct sp133_pc_request catalog;
 const struct sc133_export_stage *stage;
 const uint8_t *key,*manifest;
 struct sp133_px_sizes sizes;
 struct sc133_workspace_manifest result;
 struct po64_service *fs;struct po64_snapshot snapshot;
 struct ac132_identity identity;
 enum po64_status error;
};
struct sp133_pce_sink {sc133_sink sink;void *ctx;uint64_t base,total,seen;};
static inline bool sp133_pce_file_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct sp133_pce_sink *s=ctx;
 if(at!=s->seen||at>s->total||n>s->total-at||!s->sink(s->ctx,s->base+at,p,n))return false;
 s->seen+=n;return true;
}
static inline bool sp133_pce_stream(void *ctx,sc133_sink sink,void *sink_ctx){
 struct sp133_pce_request *q=ctx;const struct sp133_pm_group *g=q->catalog.group;
 struct sp133_pc_buffers *b=q->catalog.buffers;uint64_t at=q->sizes.manifest;
 if(!sink(sink_ctx,0,q->manifest,q->sizes.manifest))return false;
 for(size_t i=0;i<g->package_count;i++){
  const struct sp133_pm_package *p=&g->packages[i];struct nta133_review review;size_t n=0;
  if(q->stage->cancel&&q->stage->cancel(q->stage->authority))return false;
  q->error=nac133_load(q->fs,&q->identity,p->digest,b->package,(size_t)p->bytes,&review,&n);
  bool ok=q->error==PO64_OK&&n==p->bytes&&!sp133_pm_cmp(review.package_sha,32,p->digest,32)&&
   sink(sink_ctx,at,b->package,n);
  sp133_pc_wipe(b->package,(size_t)p->bytes);
  if(!ok)return false;
  at+=n;
 }
 for(size_t i=0;i<g->data_count;i++){
  const struct po64_row *row=&b->rows[i];if(row->entry.kind==SD64_DIRECTORY)continue;
  if(q->stage->cancel&&q->stage->cancel(q->stage->authority))return false;
  struct sp133_pce_sink s={.sink=sink,.ctx=sink_ctx,.base=at,.total=row->bytes};
  q->error=po132_read_record(q->fs,q->snapshot,row,sp133_pce_file_sink,&s);
  if(q->error!=PO64_OK||s.seen!=row->bytes)return false;
  at+=s.seen;
 }
 return at==q->sizes.body&&po64_snapshot_available(q->fs,q->snapshot);
}
static inline enum po64_status sp133_pce_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,struct po64_snapshot s,void *ctx){
 struct sp133_pce_request *q=ctx;
 /* Recheck exact row and selected identities within the export gate.
  * This does not invoke application providers in the unrestricted mount. */
 enum po64_status rc=sp133_pc_query(fs,u,actor,s,&q->catalog);if(rc!=PO64_OK)return rc;
 struct sp133_pc_actor a={.binding=actor};
 rc=ac132_scan(fs,s,sp133_pc_visit,&a);if(rc!=PO64_OK)return rc;
 if(!a.found)return PO64_DENIED;
 q->identity=a.identity;q->fs=fs;q->snapshot=s;q->error=PO64_OK;
 const struct sc133_export_stage *t=q->stage;
 struct sc133_workspace_ops ops={.source=q,.stage=t->storage,.authority=t->authority,
  .write=t->write,.readback=t->read,.sign=t->sign,.cancelled=t->cancel};
 enum sc133_status status=sc133_workspace_export_stream(&ops,sp133_pce_stream,q->sizes.manifest,q->sizes.body,q->key,&q->result);
 if(status==SC133_CANCELLED)return PO64_CANCELLED;
 if(status!=SC133_OK&&q->error!=PO64_OK)return q->error;
 if(status==SC133_AUTH)return PO64_DENIED;
 return sp133_pw_status(status);
}
static inline enum po64_status sp133_pce_export(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,uint64_t sequence,const struct po64_row *source,const struct sp133_pm_group *g,
 struct sp133_pc_buffers *buf,sp133_ps_convert_review conversion,void *conversion_ctx,
 sp133_pm_provider provider,void *provider_ctx,const struct sc133_export_stage *stage,const uint8_t key[32],
 uint8_t *manifest,size_t manifest_bytes,const struct sp133_pw_buffers *review,bool consent,struct sc133_workspace_manifest *out){
 if(!stage||!stage->write||!stage->read||!stage->sign||!key||!manifest||!review||!out||review->manifest==manifest)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(stage->cancel&&stage->cancel(stage->authority))return PO64_CANCELLED;
 struct sp133_pc_reviewed checked;
 enum po64_status rc=sp133_pc_review(fs,u,actor,sequence,source,g,buf,conversion,conversion_ctx,&checked);
 if(rc!=PO64_OK)return rc;
 struct sp133_px_sizes size;
 rc=sp133_px_encode(g,&checked.name,provider,provider_ctx,manifest,manifest_bytes,&size);if(rc!=PO64_OK)return rc;
 if(review->manifest_bytes!=size.manifest||review->package_count!=g->package_count||
    review->data_count!=g->data_count||review->window_count!=g->window_count)return PO64_FULL;
 buf->local.received=0;
 struct sp133_pce_request q={.catalog={source,g,buf},.stage=stage,.key=key,.manifest=manifest,.sizes=size};
 rc=sp133_catalog_scoped_query(fs,u,actor,sequence,sp133_pce_query,&q);if(rc!=PO64_OK)return rc;
 struct sp133_pw_shape expected={.envelope=q.result,.packages=g->package_count,.data=g->data_count,
  .windows=g->window_count,.name_bytes=checked.name.length,.version=g->version};
 struct sp133_pw_reviewed decoded;
 rc=sp133_pw_review(stage->read,stage->storage,SC133_HEADER+size.body+SC133_PUBLIC_KEY,key,&expected,review,provider,provider_ctx,&decoded);
 if(rc!=PO64_OK)return rc;
 if(sp133_pm_cmp(manifest,manifest_bytes,review->manifest,review->manifest_bytes))return PO64_CORRUPT;
 if(stage->cancel&&stage->cancel(stage->authority))return PO64_CANCELLED;
 struct sp133_catalog_binding now;struct po64_snapshot s;
 rc=sp133_catalog_bind(fs,u,&now);if(rc!=PO64_OK)return rc;
 if(now.account!=actor->account||now.profile!=actor->profile||now.epoch!=actor->epoch||now.session!=actor->session||
    po64_snapshot(fs,&s)!=PO64_OK||s.sequence!=sequence)return PO64_STALE;
 *out=q.result;return PO64_OK;
}
/* Existing same-volume Capsule staging and one-use signing, followed by
 * exact ordinary-file publication. Supervisor owns immutable reviewed
 * selections and disjoint resource-sized buffers, quiesces/rebinds normal
 * contexts across remounts. Consent covers the entire group and destination.
 * No replacement, no application launch, no source modification. */
enum po64_status sp133_pce_export_disk(struct po64_service *,const struct usr_runtime *,struct po64_snapshot,
 const struct sd64_key *,const struct sp133_catalog_binding *,const struct po64_row *,const struct sp133_pm_group *,
 struct sp133_pc_buffers *,sp133_ps_convert_review,void *,sp133_pm_provider,void *,
 uint8_t *,size_t,const struct sp133_pw_buffers *,struct nas133_job_memory,
 bool (*)(void *,uint8_t *,size_t),void *,bool (*)(void *),void *,bool,struct po64_row *);
#endif
