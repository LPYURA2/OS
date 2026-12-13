#ifndef STYLEOS_SPACE_PORTABLE_CATALOG_133_H
#define STYLEOS_SPACE_PORTABLE_CATALOG_133_H
#include <styleos/style_space_portable_source_133.h>
#include <styleos/style_space_catalog_133.h>
#include "monocypher-ed25519.h"
/* Private read-only bridge to the existing protected catalog. Caller
 * quiesces normal storage contexts and MUST rebind them after any remount,
 * even ordinary refusal. Inputs and all scratch/output spans exclusive,
 * immutable and disjoint. Rows are provisional until the final OK.
 * No general unrestricted callback is exposed to applications.
 * Selected data is either profile or explicit package-owned settings/data.
 * Automatic dependency discovery still requires provider inventory. */
struct sp133_pc_buffers {
 struct sp133_restore_bytes local;
 uint8_t *package;size_t package_cap;
 struct po64_row *rows;size_t row_count;
 uint8_t *path;size_t path_cap;
};
struct sp133_pc_reviewed {
 struct sp133_manifest source;
 struct sd64_key name;
 struct sp133_catalog_binding actor;
 uint64_t sequence;
};
struct sp133_pc_actor {const struct sp133_catalog_binding *binding;struct ac132_identity identity;bool found;};
static inline bool sp133_pc_visit(void *ctx,const struct ac132_summary *a){
 struct sp133_pc_actor *q=ctx;
 if(a->ready&&a->identity.account_id==q->binding->account&&a->identity.profile_id==q->binding->profile){
  q->identity=a->identity;q->found=true;
 }
 return true;
}
struct sp133_pc_hash {crypto_sha512_ctx sha;uint64_t total,seen;};
static inline bool sp133_pc_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct sp133_pc_hash *q=ctx;
 if(at!=q->seen||at>q->total||n>q->total-at)return false;
 crypto_sha512_update(&q->sha,p,n);q->seen+=n;return true;
}
struct sp133_pc_request {
 const struct po64_row *source;const struct sp133_pm_group *group;struct sp133_pc_buffers *buffers;
};
static inline void sp133_pc_wipe(uint8_t *p,size_t n){
 volatile uint8_t *v=p;while(n--)*v++=0;
}
/* Build a relative protected path from previously validated ordinals.
 * No arbitrary parent ID from the group is used as a catalog locator. */
static inline enum po64_status sp133_pc_state_path(const struct sp133_pm_group *g,size_t i,uint8_t *p,size_t cap,size_t *out){
 size_t n=0;
 for(size_t j=i;;){
  const struct sp133_pm_data *d=&g->data[j];size_t add=(size_t)d->name_bytes+(j==i?0u:1u);
  if(add>SIZE_MAX-n)return PO64_FULL;
  n+=add;if(!d->parent)break;j=(size_t)d->parent-1;
 }
 if(!p||n>cap)return PO64_FULL;
 size_t at=n;
 for(size_t j=i;;){
  const struct sp133_pm_data *d=&g->data[j];if(j!=i)p[--at]='/';
  at-=d->name_bytes;for(size_t k=0;k<d->name_bytes;k++)p[at+k]=d->name[k];
  if(!d->parent)break;
  j=(size_t)d->parent-1;
 }
 if(at||!nac133_data_path_valid(p,n))return PO64_INVALID;
 *out=n;return PO64_OK;
}
static inline enum po64_status sp133_pc_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct sp133_pc_request *q=ctx;struct sp133_pc_buffers *buf=q->buffers;
 const struct sp133_pm_group *g=q->group;
 enum po64_status rc=sp133_catalog_read(fs,u,b,s,q->source,sp133_restore_sink,&buf->local);if(rc!=PO64_OK)return rc;
 struct sp133_manifest local;
 rc=sp133_verify(sp133_restore_reader,&buf->local,buf->local.bytes,&local);
 /* Bad snapshot contents are not necessarily a broken filesystem mount. */
 if(rc!=PO64_OK)return rc==PO64_CORRUPT?PO64_DENIED:rc;
 if(local.count!=g->window_count)return PO64_STALE;
 struct sp133_pc_actor actor={.binding=b};
 rc=ac132_scan(fs,s,sp133_pc_visit,&actor);if(rc!=PO64_OK)return rc;
 if(!actor.found)return PO64_DENIED;
 for(size_t i=0;i<g->package_count;i++){
  const struct sp133_pm_package *p=&g->packages[i];struct nta133_review review;size_t n=0;
  rc=nac133_load(fs,&actor.identity,p->digest,buf->package,(size_t)p->bytes,&review,&n);
  sp133_pc_wipe(buf->package,(size_t)p->bytes);
  if(rc!=PO64_OK)return rc;
  if(n!=p->bytes||sp133_pm_cmp(review.package_sha,32,p->digest,32))return PO64_STALE;
 }
 /* All parent ordinals were structurally validated before this gate.
  * Resolve only exact relative names from the authenticated profile.
  * Retain exact immutable rows for a subsequent serialized export. */
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];
  struct sd64_key key={.parent=d->parent?buf->rows[d->parent-1].entry.target:b->profile,.length=d->name_bytes};
  for(size_t j=0;j<d->name_bytes;j++)key.name[j]=d->name[j];
  struct po64_row row;
  if(d->owner){
   size_t n=0;rc=sp133_pc_state_path(g,i,buf->path,buf->path_cap,&n);if(rc!=PO64_OK)return rc;
   rc=nac133_state_export_row(fs,&actor.identity,g->packages[d->owner-1].digest,(enum nac133_area)d->area,buf->path,n,&row);
  }else rc=po159_lookup(fs,s,&key,&row);
  if(rc!=PO64_OK)return rc;
  if(row.entry.kind!=d->kind||row.bytes!=d->bytes)return PO64_STALE;
  if(d->kind==SD64_FILE){
   struct sp133_pc_hash hash={.total=row.bytes};crypto_sha512_init(&hash.sha);
   rc=po132_read_record(fs,s,&row,sp133_pc_sink,&hash);if(rc!=PO64_OK)return rc;
   uint8_t digest[64];crypto_sha512_final(&hash.sha,digest);
   if(hash.seen!=row.bytes||sp133_pm_cmp(digest,64,d->digest,64))return PO64_STALE;
  }
  buf->rows[i]=row;
 }
 return po64_snapshot_available(fs,s)?PO64_OK:PO64_STALE;
}
/* Read exact protected Space row and review the actual installed packages
 * and selected profile rows under one serialized catalog gate. After the
 * normal mount is restored, bind the converted windows to that same
 * source and sequence. A successful result is review, NOT export consent,
 * a package launch receipt or permission to write destination files. */
static inline enum po64_status sp133_pc_review(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *actor,uint64_t sequence,const struct po64_row *source,
 const struct sp133_pm_group *g,struct sp133_pc_buffers *buf,sp133_ps_convert_review conversion,void *ctx,
 struct sp133_pc_reviewed *out){
 if(!fs||!u||!actor||!sequence||!source||!buf||!out||!buf->local.data||
    source->bytes!=buf->local.bytes||buf->local.received||
    (!buf->package&&buf->package_cap)||(!buf->rows&&buf->row_count)||(!buf->path&&buf->path_cap))return PO64_INVALID;
 enum po64_status rc=sp133_pm_review(g,sp133_ps_shape_only,0);if(rc!=PO64_OK)return rc;
 if(buf->row_count!=g->data_count)return PO64_FULL;
 for(size_t i=0;i<g->package_count;i++)if(!buf->package||g->packages[i].bytes>buf->package_cap)return PO64_FULL;
 struct sp133_pc_request request={source,g,buf};
 rc=sp133_catalog_scoped_query(fs,u,actor,sequence,sp133_pc_query,&request);if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 if(s.sequence!=sequence)return PO64_STALE;
 struct sp133_manifest local;
 rc=sp133_ps_bind(fs,s,&buf->local,g,buf->path,buf->path_cap,conversion,ctx,&local);if(rc!=PO64_OK)return rc;
 struct sd64_key name=source->entry.key;name.parent=1;
 *out=(struct sp133_pc_reviewed){.source=local,.name=name,.actor=*actor,.sequence=sequence};return PO64_OK;
}
#endif
