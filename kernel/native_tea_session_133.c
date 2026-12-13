#include "monocypher-ed25519.h"
#include <styleos/native_tea_session_133.h>
#include <styleos/style_capsule_session_133.h>
#include <styleos/style_capsule_fs_133.h>
#include <styleos/style_space_portable_catalog_export_133.h>
static void wipe(uint8_t *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
static bool bound(const struct po64_service *fs,const struct usr_runtime *u,struct nas133_binding *out){
 if(!fs||!u||!u->ready||!fs->active||!fs->writable||!fs->namespace_root||!fs->namespace_parent||!fs->namespace_account||!fs->namespace_session)return false;
 const struct usr_session *s=usr_find(u,u->selected_session);
 if(!s||s->state!=USR_ACTIVE||s->id!=fs->namespace_session||s->account_id!=fs->namespace_account)return false;
 *out=(struct nas133_binding){s->account_id,fs->namespace_root,u->selection_epoch,s->id};return true;
}
static bool same(struct nas133_binding a,struct nas133_binding b){return a.account==b.account&&a.profile==b.profile&&a.epoch==b.epoch&&a.session==b.session;}
static bool selected(const struct usr_runtime *u,struct nas133_binding a){
 const struct usr_session *s=usr_find(u,u->selected_session);
 return s&&s->state==USR_ACTIVE&&s->id==a.session&&s->account_id==a.account&&u->selection_epoch==a.epoch;
}
struct buffer {uint8_t *p;size_t n,seen;};
static bool collect(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct buffer *b=ctx;if(at!=b->seen||at>b->n||n>b->n-at)return false;for(size_t i=0;i<n;i++)b->p[at+i]=p[i];b->seen+=n;return true;}
enum po64_status nas133_review(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,uint8_t *scratch,size_t cap,struct nas133_ticket *out){
 if(!row||!scratch||!out||!styleos_package_size_valid(cap)||row->bytes>cap||!styleos_package_size_valid(row->bytes)||row->entry.kind!=SD64_FILE)return PO64_INVALID;
 struct nas133_ticket t={0};if(!bound(fs,u,&t.actor))return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,&t.snapshot);if(rc!=PO64_OK)return rc;
 t.source=*row;uint64_t token=0;struct buffer b={scratch,(size_t)row->bytes,0};
 rc=po64_grant(fs,406,&row->entry.key,row->entry.target,row->revision,&token);
 if(rc==PO64_OK){rc=po64_read(fs,406,token,collect,&b);if(fs->active){enum po64_status rr=po64_revoke(fs,406,token);if(rr!=PO64_OK)rc=rr;}}
 if(rc==PO64_OK&&(b.seen!=b.n||nta133_review_package(scratch,b.n,&t.review)!=NTA133_OK))rc=PO64_DENIED;
 wipe(scratch,cap);struct nas133_binding now;
 if(rc==PO64_OK&&(!bound(fs,u,&now)||!same(now,t.actor)||!po64_snapshot_available(fs,t.snapshot)))rc=PO64_STALE;
 if(rc==PO64_OK)*out=t;
 return rc;
}
struct actor_find {struct nas133_binding binding;struct ac132_identity identity;bool found;};
static bool actor_visit(void *ctx,const struct ac132_summary *a){struct actor_find *f=ctx;if(a->ready&&a->identity.account_id==f->binding.account&&a->identity.profile_id==f->binding.profile){f->identity=a->identity;f->found=true;}return true;}
enum operation {INSTALL,ENTRY,LOAD,REMOVE,PAGE,CAPSULE,DATA_READ,DATA_WRITE,EXPORT,STATE_CAPSULE,STATE_EXPORT_ROW,STATE_EXPORT_PAGE};
struct installed_export {
 const struct nas133_entry *apps;size_t app_count;
 const struct sc133_export_file *files;size_t file_count;
 const struct sc133_export_stage *stage;const uint8_t *key;
 struct sc133_manifest result;struct sc133_state_manifest state_result;bool portable,state_only;
};
struct export_source {
 struct po64_service *fs;const struct ac132_identity *account;const struct usr_runtime *users;
 struct installed_export *request;struct po64_snapshot snapshot;uint8_t *scratch;size_t cap;
 struct sd64_key package_name;enum po64_status error;
};
static bool export_cancel(void *ctx){struct export_source *s=ctx;const struct sc133_export_stage *a=s->request->stage;
 return !selected(s->users,s->request->apps[0].actor)||!po64_snapshot_available(s->fs,s->snapshot)||(a->cancel&&a->cancel(a->authority));
}
static bool export_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){struct export_source *s=ctx;
 return !export_cancel(s)&&s->request->stage->sign(s->request->stage->authority,h,sig);
}
static const uint8_t *export_path(const struct sc133_export_file *f,size_t *n){
 *n=f->path?f->path_bytes:f->row.entry.key.length;return f->path?f->path:f->row.entry.key.name;
}
static bool measure_add(uint64_t *total,uint64_t n){
 if(n>UINT64_MAX-*total)return false;
 *total+=n;return true;
}
enum po64_status sc133_export_measure(const struct nas133_entry *apps,size_t count,
 const struct sc133_export_file *files,size_t file_count,bool portable,struct sc133_export_measurement *out){
 if(!apps||!count||(file_count&&!files)||!out||count>SIZE_MAX-file_count||
    count>SIZE_MAX/sizeof *apps||file_count>SIZE_MAX/sizeof *files)return PO64_INVALID;
 struct sc133_export_measurement m={.records=count+file_count};
 for(size_t i=0;i<count;i++){
  if(!styleos_package_size_valid(apps[i].bytes))return PO64_INVALID;
  struct sd64_key k=nac133_package_key(1,apps[i].sha);
  if(!measure_add(&m.payload_bytes,SC133_RECORD)||!measure_add(&m.payload_bytes,k.length)||
     !measure_add(&m.payload_bytes,apps[i].bytes))return PO64_FULL;
  if(apps[i].bytes>m.package_scratch)m.package_scratch=apps[i].bytes;
 }
 for(size_t i=0;i<file_count;i++){
  const struct sc133_export_file *f=&files[i];size_t n;const uint8_t *path=export_path(f,&n);
  if((f->area!=NAC133_SETTINGS&&f->area!=NAC133_DATA)||(!f->path!=!f->path_bytes)||
     !sd64_key_valid(&f->row.entry.key)||!nac133_data_path_valid(path,n)||
     (f->row.entry.kind!=SD64_FILE&&f->row.entry.kind!=SD64_DIRECTORY)||
     (f->row.entry.kind==SD64_DIRECTORY&&f->row.bytes))return PO64_INVALID;
  if(!measure_add(&m.payload_bytes,SC133_RECORD)||!measure_add(&m.payload_bytes,n)||
     !measure_add(&m.payload_bytes,f->row.bytes))return PO64_FULL;
 }
 m.archive_bytes=m.payload_bytes;
 if(!measure_add(&m.archive_bytes,SC133_HEADER)||
    (portable&&!measure_add(&m.archive_bytes,SC133_PUBLIC_KEY)))return PO64_FULL;
 *out=m;return PO64_OK;
}
static bool path_equal(const uint8_t *a,size_t n,const uint8_t *b,size_t m){
 if(n!=m)return false;
 for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
 return true;
}
/* Resolve each explicitly selected path from the authenticated profile, not
 * from a caller-selected parent. Validate the exact directory edges and row
 * identity on the same immutable snapshot used to stream the bytes. */
static enum po64_status export_validate(struct export_source *s,const struct sc133_export_file *f){
 const struct po64_row *row=&f->row;struct po132_route route;
 if(s->request->state_only){
  size_t n;const uint8_t *path=export_path(f,&n);struct po64_row actual;
  enum po64_status rc=nac133_state_export_row(s->fs,s->account,s->request->apps[0].sha,f->area,path,n,&actual);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(actual.entry.key.parent!=row->entry.key.parent||!path_equal(actual.entry.key.name,actual.entry.key.length,row->entry.key.name,row->entry.key.length)||
     actual.entry.target!=row->entry.target||actual.entry.kind!=row->entry.kind||actual.revision!=row->revision||actual.bytes!=row->bytes)return PO64_STALE;
  return PO64_OK;
 }
 enum po64_status rc=po132_directory_route(s->fs,s->snapshot,s->account->profile_id,row->entry.key.parent,0,&route);
 if(rc!=PO64_OK)return rc;
 size_t n;const uint8_t *path=export_path(f,&n);
 struct sd64_key k={.parent=s->account->profile_id};struct po64_row actual={0};
 for(size_t i=0;i<n;i++){
  uint8_t c=path[i];if(c=='/'){
   rc=po159_lookup(s->fs,s->snapshot,&k,&actual);if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
   if(actual.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
   k=(struct sd64_key){.parent=actual.entry.target};
  }else k.name[k.length++]=c;
 }
 if(k.parent!=row->entry.key.parent||!path_equal(k.name,k.length,row->entry.key.name,row->entry.key.length))return PO64_STALE;
 rc=po159_lookup(s->fs,s->snapshot,&k,&actual);if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(actual.entry.kind!=row->entry.kind||actual.entry.target!=row->entry.target||actual.revision!=row->revision||actual.bytes!=row->bytes)return PO64_STALE;
 return PO64_OK;
}
static bool export_describe(void *ctx,uint64_t ordinal,struct sc133_entry *out){
 struct export_source *s=ctx;struct installed_export *q=s->request;
 if(ordinal<q->app_count){
  const struct nas133_entry *e=&q->apps[ordinal];struct nta133_review review;size_t n=0;
  s->error=nac133_load(s->fs,s->account,e->sha,s->scratch,s->cap,&review,&n);
  if(s->error!=PO64_OK)return false;
  if(n!=e->bytes){s->error=PO64_STALE;return false;}
  s->package_name=nac133_package_key(1,e->sha);
  *out=(struct sc133_entry){ordinal?SC133_DEPENDENCY:SC133_APP,0,s->package_name.name,s->package_name.length,n};return true;
 }
 const struct sc133_export_file *f=&q->files[ordinal-q->app_count];const struct po64_row *row=&f->row;
 size_t n;const uint8_t *path=export_path(f,&n);
 *out=(struct sc133_entry){f->area==NAC133_SETTINGS?SC133_SETTINGS:SC133_DATA,row->entry.kind==SD64_DIRECTORY?SC133_DIRECTORY:0,path,n,row->bytes};return true;
}
static bool export_record(void *ctx,uint64_t ordinal,sc133_sink sink,void *sink_ctx){
 struct export_source *s=ctx;struct installed_export *q=s->request;
 if(ordinal<q->app_count){size_t n=(size_t)q->apps[ordinal].bytes;
  for(size_t at=0;at<n;){size_t k=n-at>1024?1024:n-at;if(!sink(sink_ctx,at,s->scratch+at,k))return false;at+=k;}
  wipe(s->scratch,s->cap);return true;
 }
 const struct po64_row *row=&q->files[ordinal-q->app_count].row;
 if(row->entry.kind==SD64_DIRECTORY)return true;
 s->error=po132_read_record(s->fs,s->snapshot,row,sink,sink_ctx);
 return s->error==PO64_OK;
}
static enum po64_status export_installed(struct po64_service *fs,const struct usr_runtime *u,const struct ac132_identity *a,
 struct installed_export *q,uint8_t *scratch,size_t cap){
 struct export_source s={.fs=fs,.account=a,.users=u,.request=q,.scratch=scratch,.cap=cap};
 enum po64_status rc=po64_snapshot(fs,&s.snapshot);if(rc!=PO64_OK)return rc;
 /* Validate the complete selected tree before writing even a partial archive. */
 for(size_t i=0;i<q->file_count;i++){
  if(export_cancel(&s))return PO64_CANCELLED;
  rc=export_validate(&s,&q->files[i]);if(rc!=PO64_OK)return rc;
 }
 const struct sc133_export_stage *t=q->stage;
 struct sc133_export_ops ops={.source=&s,.stage=t->storage,.authority=&s,.describe=export_describe,.write=t->write,.readback=t->read,.sign=export_sign,.cancelled=export_cancel};
 enum sc133_status status;
 if(q->state_only){struct sc133_state_target target={SC133_STATE_CATALOG,1,{0}};
  for(unsigned i=0;i<32;i++)target.identity[i]=q->apps[0].sha[i];
  status=sc133_state_export_stream(&ops,export_record,q->file_count,&target,q->key,&q->state_result);
 }else status=q->portable?sc133_export_stream_portable(&ops,export_record,q->app_count+q->file_count,q->key,&q->result):sc133_export_stream(&ops,export_record,q->app_count+q->file_count,q->key,&q->result);
 if(status==SC133_OK)return PO64_OK;
 if(status==SC133_CANCELLED)return PO64_CANCELLED;
 if(s.error!=PO64_OK)return s.error;
 return status==SC133_AUTH?PO64_DENIED:status==SC133_INVALID?PO64_INVALID:PO64_IO;
}
struct capsule_request {const struct sc133_restore_ticket *ticket;sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;};
struct capsule_guard {const struct usr_runtime *u;const struct capsule_request *q;};
static bool capsule_cancelled(void *ctx){struct capsule_guard *g=ctx;
 return !selected(g->u,g->q->ticket->actor)||(g->q->cancel&&g->q->cancel(g->q->authority));
}
struct state_capsule_request {const struct sc133_state_ticket *ticket;sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;enum sc133_state_policy policy;};
struct state_capsule_guard {const struct usr_runtime *u;const struct state_capsule_request *q;};
static bool state_capsule_cancelled(void *ctx){struct state_capsule_guard *g=ctx;
 return !selected(g->u,g->q->ticket->actor)||(g->q->cancel&&g->q->cancel(g->q->authority));
}
struct data_request {enum nac133_area area;const uint8_t *path;size_t length;uint64_t offset,id,rev;const uint8_t *input;struct nac133_data_version result;struct po64_row row;struct po64_row *rows;size_t row_cap,used;};
struct request {enum operation op;struct installed_export *export;struct data_request *data;const struct capsule_request *capsule;const struct state_capsule_request *state_capsule;const struct nas133_ticket *ticket;const struct nas133_entry *entry;uint64_t ordinal;uint8_t *scratch;size_t cap;bool unsigned_only,consent;struct nas133_entry result;struct nta133_review review;size_t bytes;
 struct start132_app *page;size_t page_cap,used;bool more;uint8_t *(*acquire)(size_t);void (*release)(uint8_t *,size_t);};
static enum po64_status page_read(struct po64_service *fs,const struct ac132_identity *a,struct nas133_binding actor,struct request *q){
 uint64_t ordinal=q->ordinal;
 for(;;){
  struct nas133_entry e={.actor=actor};enum po64_status rc=nac133_entry_at(fs,a,ordinal,e.sha,&e.bytes);
  if(rc==PO64_END)return PO64_OK;
  if(rc!=PO64_OK)return rc;
  if(q->used==q->page_cap){q->more=true;return PO64_OK;}
  size_t n=(size_t)e.bytes,got=0;uint8_t *scratch=q->acquire(n);if(!scratch)return PO64_FULL;
  struct nta133_review review;rc=nac133_load(fs,a,e.sha,scratch,n,&review,&got);
  wipe(scratch,n);q->release(scratch,n);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(got!=n)return PO64_STALE;
  struct start132_app item={.session=actor.session,.local=true,.account=actor.account,.profile=actor.profile,.epoch=actor.epoch,.bytes=e.bytes};
  for(unsigned i=0;i<32;i++)item.digest[i]=e.sha[i];
  for(size_t i=0;i<sizeof item.title;i++)item.title[i]=review.title[i];
  q->page[q->used++]=item;
  if(ordinal==UINT64_MAX)return PO64_FULL;
  ++ordinal;
 }
}
static enum po64_status perform(struct po64_service *fs,const struct usr_runtime *u,struct nas133_binding actor,struct request *q){
 struct nas133_binding before;if(!bound(fs,u,&before)||!same(before,actor))return PO64_DENIED;
 if(!fs->block||fs->block->busy||fs->busy||fs->reader||fs->writer||fs->copy||fs->hold_count)return PO64_BUSY;
 for(unsigned i=0;i<po64_handle_capacity(fs);i++)if(po64_handle_at(fs,i)->token)return PO64_BUSY;
 /* Preserve the mounted block layout and workspace; never copy the service
  * or reset its capability serial. The supervisor owns the block grants. */
 struct pp64_layout layout=fs->layout;struct bs_service *block=fs->block;struct pp64_stream_workspace *work=fs->work;
 struct dc64_node *nodes=fs->nodes;size_t nc=fs->node_cap,rcap=fs->run_cap;struct sfs64_run *runs=fs->runs,*prev=fs->previous;
 uint64_t parent=fs->namespace_parent,sequence=fs->pair.sequence;
 if(fs->serial>UINT64_MAX-2)return PO64_FULL;
 enum po64_status rc=po64_unmount(fs);if(rc!=PO64_OK)return rc;
 rc=po64_mount_rw(fs,block,&layout,work,nodes,nc,runs,prev,rcap);
 if(rc!=PO64_OK)return PO64_UNCERTAIN;
 if(fs->pair.sequence!=sequence||!selected(u,actor)){(void)po64_unmount(fs);return PO64_UNCERTAIN;}
 struct po64_snapshot s;struct actor_find f={.binding=actor};rc=po64_snapshot(fs,&s);
 if(rc==PO64_OK)rc=ac132_scan(fs,s,actor_visit,&f);
 if(rc==PO64_OK&&!f.found)rc=PO64_DENIED;
 if(rc==PO64_OK){
  switch(q->op){
  case EXPORT:rc=export_installed(fs,u,&f.identity,q->export,q->scratch,q->cap);break;
  case STATE_EXPORT_PAGE:{struct data_request *d=q->data;rc=nac133_state_export_page(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,q->ordinal,d->rows,d->row_cap,&d->used);break;}
  case STATE_EXPORT_ROW:{struct data_request *d=q->data;rc=nac133_state_export_row(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,&d->row);break;}
  case INSTALL:rc=nac133_install(fs,&f.identity,&q->ticket->source,q->ticket->review.package_sha,q->unsigned_only,q->consent,q->scratch,q->cap);break;
  case ENTRY:q->result.actor=actor;rc=nac133_entry_at(fs,&f.identity,q->ordinal,q->result.sha,&q->result.bytes);break;
  case LOAD:rc=nac133_load(fs,&f.identity,q->entry->sha,q->scratch,q->cap,&q->review,&q->bytes);if(rc==PO64_OK&&q->bytes!=q->entry->bytes)rc=PO64_STALE;break;
  case REMOVE:rc=nac133_remove(fs,&f.identity,q->entry->sha,q->consent);break;
  case PAGE:rc=page_read(fs,&f.identity,actor,q);break;
  case DATA_READ:{struct data_request *d=q->data;rc=nac133_data_read(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,d->offset,q->scratch,q->cap,&d->result);break;}
  case DATA_WRITE:{struct data_request *d=q->data;rc=nac133_data_write(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,d->id,d->rev,d->input,q->cap);break;}
  case STATE_CAPSULE:{const struct state_capsule_request *c=q->state_capsule;const struct sc133_state_ticket *t=c->ticket;
   struct state_capsule_guard g={u,c};struct po64_row published;
   rc=sc133_publish_state_policy(fs,s,&f.identity,&t->manifest.target,c->read,c->ctx,t->total,t->key,&t->manifest,c->policy,true,state_capsule_cancelled,&g,&published);break;}
  case CAPSULE:{const struct capsule_request *c=q->capsule;const struct sc133_restore_ticket *t=c->ticket;
   struct capsule_guard g={u,c};struct po64_row published;
   rc=sc133_publish_capsule(fs,&f.identity,c->read,c->ctx,t->total,t->key,&t->manifest,q->scratch,q->cap,capsule_cancelled,&g,&published);break;}

  }
 }
 if(!fs->active||rc==PO64_UNCERTAIN||rc==PO64_CORRUPT||!selected(u,actor)){
  if(fs->active)(void)po64_unmount(fs);
  return PO64_UNCERTAIN;
 }
 if(po132_restrict_profile(fs,actor.profile,parent,actor.account,actor.session)!=PO64_OK||!bound(fs,u,&before)||!same(before,actor)){
  if(fs->active)(void)po64_unmount(fs);
  return PO64_UNCERTAIN;
 }
 return rc;
}
static enum po64_status export_file_selection(const struct sc133_export_file *files,size_t file_count){
 if((file_count&&!files)||file_count>SIZE_MAX/sizeof *files)return PO64_INVALID;
 for(size_t i=0;i<file_count;i++){
  const struct sc133_export_file *f=&files[i];const struct po64_row *row=&f->row;
  if((f->area!=NAC133_SETTINGS&&f->area!=NAC133_DATA)||(i&&f->area<files[i-1].area)||
     (row->entry.kind!=SD64_FILE&&row->entry.kind!=SD64_DIRECTORY)||
     (row->entry.kind==SD64_FILE?!row->revision:row->revision||row->bytes)||
     !sd64_key_valid(&row->entry.key)||po134_stage_name(&row->entry.key)||(!f->path!=!f->path_bytes))return PO64_INVALID;
  size_t n;const uint8_t *path=export_path(f,&n);if(!nac133_data_path_valid(path,n))return PO64_INVALID;
  size_t parent=0;for(size_t k=0;k<n;k++)if(path[k]=='/')parent=k;
  bool parent_selected=!parent;
  for(size_t j=0;j<i;j++)if(files[j].area==f->area){
   size_t m;const uint8_t *other=export_path(&files[j],&m);
   if(path_equal(path,n,other,m))return PO64_INVALID;
   if(parent&&path_equal(path,parent,other,m)&&files[j].row.entry.kind==SD64_DIRECTORY)parent_selected=true;
  }
  if(!parent_selected)return PO64_INVALID;
 }
 return PO64_OK;
}
static enum po64_status export_selected(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct nas133_entry *apps,size_t count,const struct sc133_export_file *files,size_t file_count,const struct sc133_export_stage *stage,
 const uint8_t key[32],uint8_t *scratch,size_t cap,bool consent,struct sc133_manifest *out,bool portable){
 if(!fs||!u||!apps||!count||(file_count&&!files)||count>SIZE_MAX-file_count||count>SIZE_MAX/sizeof *apps||file_count>SIZE_MAX/sizeof *files||
    !stage||!stage->write||!stage->read||!stage->sign||!key||!scratch||!styleos_package_size_valid(cap)||!out)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding actor;if(!bound(fs,u,&actor)||!same(actor,apps[0].actor))return PO64_DENIED;
 for(size_t i=0;i<count;i++){
  if(!same(actor,apps[i].actor)||!styleos_package_size_valid(apps[i].bytes))return PO64_DENIED;
  if(apps[i].bytes>cap)return PO64_FULL;
  for(size_t j=0;j<i;j++){unsigned diff=0;for(unsigned n=0;n<32;n++)diff|=apps[i].sha[n]^apps[j].sha[n];if(!diff)return PO64_INVALID;}
 }
 enum po64_status valid=export_file_selection(files,file_count);if(valid!=PO64_OK)return valid;
 struct sc133_export_measurement measured;
 enum po64_status size_rc=sc133_export_measure(apps,count,files,file_count,portable,&measured);
 if(size_rc!=PO64_OK)return size_rc;
 struct installed_export e={.apps=apps,.app_count=count,.files=files,.file_count=file_count,.stage=stage,.key=key,.portable=portable};
 struct request q={.op=EXPORT,.export=&e,.scratch=scratch,.cap=cap};
 enum po64_status rc=perform(fs,u,actor,&q);wipe(scratch,cap);
 if(rc==PO64_OK){
  if(e.result.records!=measured.records||e.result.bytes!=measured.payload_bytes||
     e.result.format!=(portable?2u:1u))return PO64_INVALID;
  *out=e.result;
 }
 return rc;
}
enum po64_status sc133_export_installed(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct nas133_entry *apps,size_t count,const struct sc133_export_file *files,size_t file_count,const struct sc133_export_stage *stage,
 const uint8_t key[32],uint8_t *scratch,size_t cap,bool consent,struct sc133_manifest *out){
 return export_selected(fs,u,snapshot,apps,count,files,file_count,stage,key,scratch,cap,consent,out,false);
}
struct portable_signer {uint8_t secret[64];const struct sc133_export_stage *stage;bool signed_once;};
static bool portable_cancel(void *ctx){struct portable_signer *s=ctx;return s->stage->cancel&&s->stage->cancel(s->stage->authority);}
static bool portable_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){
 struct portable_signer *s=ctx;if(s->signed_once||portable_cancel(s))return false;
 s->signed_once=true;crypto_ed25519_sign(sig,s->secret,h,SC133_SIGNED);wipe(s->secret,sizeof s->secret);return true;
}
enum po64_status sc133_export_installed_portable(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct nas133_entry *apps,size_t count,const struct sc133_export_file *files,size_t file_count,const struct sc133_export_stage *stage,
 bool (*entropy)(void *,uint8_t *,size_t),void *entropy_ctx,uint8_t *scratch,size_t cap,bool consent,struct sc133_manifest *out,uint8_t pk[32]){
 if(!stage||!stage->write||!stage->read||!entropy||!pk||!out)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding actor;if(!apps||!count||!bound(fs,u,&actor)||!same(actor,apps[0].actor))return PO64_DENIED;
 struct portable_signer signer={.stage=stage};uint8_t seed[32]={0},key[32]={0};unsigned nonzero=0;
 if(!entropy(entropy_ctx,seed,sizeof seed)){wipe(seed,sizeof seed);return PO64_BUSY;}
 for(unsigned i=0;i<sizeof seed;i++)nonzero|=seed[i];
 if(!nonzero){wipe(seed,sizeof seed);return PO64_BUSY;}
 crypto_ed25519_key_pair(signer.secret,key,seed);wipe(seed,sizeof seed);
 struct sc133_export_stage local={stage->storage,&signer,stage->write,stage->read,portable_sign,portable_cancel};
 enum po64_status rc=export_selected(fs,u,snapshot,apps,count,files,file_count,&local,key,scratch,cap,true,out,true);
 wipe(signer.secret,sizeof signer.secret);
 if(rc==PO64_OK)for(unsigned i=0;i<32;i++)pk[i]=key[i];
 return rc;
}
/* Private stage owns only free sectors selected under the exact snapshot.
 * Source callbacks may read the mounted catalog, but these callbacks never
 * enter the object broker or change any selected inode/directory metadata. */
struct disk_export_stage {
 struct po133_transient_stage plan;
 uint64_t next;uint8_t sector[BS_SECTOR_BYTES];bool sealed,failed;
 const struct usr_runtime *users;struct nas133_binding actor;
 bool (*cancel)(void *);void *authority;
};
static bool disk_export_cancel(void *ctx){struct disk_export_stage *s=ctx;
 return !selected(s->users,s->actor)||(s->cancel&&s->cancel(s->authority));
}
static bool disk_sector(const struct disk_export_stage *s,uint64_t logical,uint64_t *physical){
 for(size_t i=0;i<s->plan.count;i++){
  const struct sfs64_run *r=&s->plan.runs[i];
  if(logical<r->sectors){*physical=r->first+logical;return true;}
  logical-=r->sectors;
 }return false;
}
static bool disk_stage_read_sector(struct disk_export_stage *s,uint64_t logical,uint8_t p[BS_SECTOR_BYTES]){
 uint64_t physical;return disk_sector(s,logical,&physical)&&
  bs_read_sector(s->plan.block,s->plan.layout.owner,s->plan.layout.data,physical,p)==BS_OK;
}
static bool disk_stage_flush(struct disk_export_stage *s,uint64_t logical){
 uint64_t physical;uint8_t check[BS_SECTOR_BYTES];
 if(!disk_sector(s,logical,&physical)||bs_write_sector(s->plan.block,s->plan.layout.owner,s->plan.layout.data,physical,s->sector)!=BS_OK||
    !disk_stage_read_sector(s,logical,check)){s->failed=true;return false;}
 unsigned diff=0;for(size_t i=0;i<sizeof check;i++)diff|=check[i]^s->sector[i];
 if(diff)s->failed=true;
 return !s->failed;
}
static bool disk_stage_write(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct disk_export_stage *s=ctx;
 if(s->failed||s->sealed||!p||!n||disk_export_cancel(s))return false;
 if(!at){
  /* Format emits the signed header last. The first sector has already been
   * fully initialized, including a zero prefix; replace only that prefix. */
  if(n!=SC133_HEADER||s->next!=s->plan.bytes||!disk_stage_read_sector(s,0,s->sector)){s->failed=true;return false;}
  for(size_t i=0;i<n;i++)s->sector[i]=p[i];
  if(!disk_stage_flush(s,0))return false;
  s->sealed=true;wipe(s->sector,sizeof s->sector);return true;
 }
 if(at!=s->next||at>s->plan.bytes||n>s->plan.bytes-at)return false;
 for(size_t done=0;done<n;){
  size_t within=(size_t)(s->next%BS_SECTOR_BYTES),k=BS_SECTOR_BYTES-within;
  if(k>n-done)k=n-done;
  for(size_t i=0;i<k;i++)s->sector[within+i]=p[done+i];
  uint64_t logical=s->next/BS_SECTOR_BYTES;s->next+=k;done+=k;
  if(s->next%BS_SECTOR_BYTES==0||s->next==s->plan.bytes){
   if(!disk_stage_flush(s,logical))return false;
   wipe(s->sector,sizeof s->sector);
  }
 }return true;
}
static bool disk_stage_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct disk_export_stage *s=ctx;
 if(!s->sealed||s->failed||!p||at>s->plan.bytes||n>s->plan.bytes-at||disk_export_cancel(s))return false;
 for(size_t done=0;done<n;){
  size_t within=(size_t)(at%BS_SECTOR_BYTES),k=BS_SECTOR_BYTES-within;
  if(k>n-done)k=n-done;
  if(!disk_stage_read_sector(s,at/BS_SECTOR_BYTES,s->sector)){s->failed=true;wipe(s->sector,sizeof s->sector);return false;}
  for(size_t i=0;i<k;i++)p[done+i]=s->sector[within+i];
  at+=k;done+=k;
 }
 wipe(s->sector,sizeof s->sector);return true;
}
enum po64_status sp133_pce_export_disk(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct sd64_key *dest,const struct sp133_catalog_binding *actor,const struct po64_row *source,const struct sp133_pm_group *g,
 struct sp133_pc_buffers *buf,sp133_ps_convert_review conversion,void *conversion_ctx,sp133_pm_provider provider,void *provider_ctx,
 uint8_t *manifest,size_t manifest_bytes,const struct sp133_pw_buffers *review,struct nas133_job_memory memory,
 bool (*entropy)(void *,uint8_t *,size_t),void *entropy_ctx,bool (*cancel)(void *),void *authority,bool consent,struct po64_row *out){
 if(!dest||!actor||!source||!g||!buf||!manifest||!review||!out||!entropy||!memory.allocate||!memory.release||
    !sd64_key_valid(dest)||po134_stage_name(dest))return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding current;
 if(!bound(fs,u,&current)||current.account!=actor->account||current.profile!=actor->profile||
    current.epoch!=actor->epoch||current.session!=actor->session)return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po132_route route;
 enum po64_status rc=po132_directory_route(fs,snapshot,current.profile,dest->parent,0,&route);if(rc!=PO64_OK)return rc;
 struct po64_row exists;rc=po159_lookup(fs,snapshot,dest,&exists);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct sd64_key name=source->entry.key;name.parent=1;
 struct sp133_px_sizes sizes;rc=sp133_px_measure(g,&name,provider,provider_ctx,&sizes);if(rc!=PO64_OK)return rc;
 if(manifest_bytes!=sizes.manifest||review->manifest_bytes!=sizes.manifest||
    review->package_count!=g->package_count||review->data_count!=g->data_count||review->window_count!=g->window_count)return PO64_FULL;
 struct disk_export_stage *s=memory.allocate(memory.ctx,sizeof *s);if(!s)return PO64_FULL;
 wipe((uint8_t *)s,sizeof *s);s->next=SC133_HEADER;s->users=u;s->actor=current;s->cancel=cancel;s->authority=authority;
 struct portable_signer signer={0};uint8_t seed[32]={0},key[32]={0};unsigned nonzero=0;
 rc=po133_plan_transient(fs,snapshot,SC133_HEADER+sizes.body+SC133_PUBLIC_KEY,&s->plan);if(rc!=PO64_OK)goto done_workspace;
 if(!entropy(entropy_ctx,seed,sizeof seed)){rc=PO64_BUSY;goto done_workspace;}
 for(unsigned i=0;i<sizeof seed;i++)nonzero|=seed[i];
 if(!nonzero){rc=PO64_BUSY;goto done_workspace;}
 crypto_ed25519_key_pair(signer.secret,key,seed);wipe(seed,sizeof seed);
 struct sc133_export_stage stage={s,s,disk_stage_write,disk_stage_read,0,disk_export_cancel};signer.stage=&stage;
 struct sc133_export_stage local={s,&signer,disk_stage_write,disk_stage_read,portable_sign,portable_cancel};
 struct sc133_workspace_manifest expected;
 rc=sp133_pce_export(fs,u,actor,snapshot.sequence,source,g,buf,conversion,conversion_ctx,
    provider,provider_ctx,&local,key,manifest,manifest_bytes,review,true,&expected);
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 if(rc==PO64_OK){
  struct nas133_binding now;struct po64_snapshot snap;
  if(!s->sealed||!bound(fs,u,&now)||!same(current,now)||po64_snapshot(fs,&snap)!=PO64_OK||snap.sequence!=snapshot.sequence)rc=PO64_STALE;
  else if(disk_export_cancel(s))rc=PO64_CANCELLED;
  else rc=sc133_publish_workspace_staged_exact(fs,snap,dest,&s->plan,disk_stage_read,s,key,&expected,disk_export_cancel,s,out);
 }
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 else if(rc==PO64_IO&&disk_export_cancel(s))rc=PO64_CANCELLED;
 done_workspace:
 wipe(seed,sizeof seed);wipe(signer.secret,sizeof signer.secret);wipe((uint8_t *)s,sizeof *s);
 memory.release(memory.ctx,s,sizeof *s);return rc;
}
enum po64_status sc133_export_disk_portable(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct sd64_key *dest,const struct nas133_entry *apps,size_t count,const struct sc133_export_file *files,size_t file_count,
 struct nas133_job_memory memory,bool (*entropy)(void *,uint8_t *,size_t),void *entropy_ctx,bool (*cancel)(void *),void *authority,
 uint8_t *scratch,size_t cap,bool consent,struct po64_row *out){
 if(!dest||!sd64_key_valid(dest)||po134_stage_name(dest)||!entropy||!scratch||!out||!apps||!count||!memory.allocate||!memory.release)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding actor;
 if(!bound(fs,u,&actor)||!same(actor,apps[0].actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po132_route route;
 enum po64_status rc=po132_directory_route(fs,snapshot,actor.profile,dest->parent,0,&route);if(rc!=PO64_OK)return rc;
 struct po64_row exists;
 rc=po159_lookup(fs,snapshot,dest,&exists);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct sc133_export_measurement m;
 rc=sc133_export_measure(apps,count,files,file_count,true,&m);if(rc!=PO64_OK)return rc;
 if(m.package_scratch>cap)return PO64_FULL;
 struct disk_export_stage *s=memory.allocate(memory.ctx,sizeof *s);if(!s)return PO64_FULL;
 wipe((uint8_t *)s,sizeof *s);s->next=SC133_HEADER;s->users=u;s->cancel=cancel;s->authority=authority;s->actor=actor;
 rc=po133_plan_transient(fs,snapshot,m.archive_bytes,&s->plan);if(rc!=PO64_OK)goto done;
 struct sc133_export_stage stage={s,s,disk_stage_write,disk_stage_read,0,disk_export_cancel};
 struct sc133_manifest manifest;uint8_t key[32];
 rc=sc133_export_installed_portable(fs,u,snapshot,apps,count,files,file_count,&stage,entropy,entropy_ctx,scratch,cap,true,&manifest,key);
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 if(rc==PO64_OK){
  struct nas133_binding now;struct po64_snapshot current;
  if(!s->sealed||!bound(fs,u,&now)||!same(s->actor,now)||po64_snapshot(fs,&current)!=PO64_OK||current.sequence!=snapshot.sequence)rc=PO64_STALE;
  else if(disk_export_cancel(s))rc=PO64_CANCELLED;
  else rc=sc133_publish_staged_exact(fs,current,dest,&s->plan,disk_stage_read,s,key,&manifest,disk_export_cancel,s,out);
 }
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 else if(rc==PO64_IO&&disk_export_cancel(s))rc=PO64_CANCELLED;
 done:
 wipe((uint8_t *)s,sizeof *s);memory.release(memory.ctx,s,sizeof *s);return rc;
}
enum po64_status nas133_state_export_page(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *app,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t first,struct po64_row *rows,size_t cap,size_t *count){
 if(!app||!rows||!cap||!count||cap>SIZE_MAX/sizeof *rows||(!path!=!length)||(length&&!nac133_data_path_valid(path,length)))return PO64_INVALID;
 *count=0;struct data_request d={.area=area,.path=path,.length=length,.rows=rows,.row_cap=cap};
 struct request q={.op=STATE_EXPORT_PAGE,.entry=app,.data=&d,.ordinal=first};
 enum po64_status rc=perform(fs,u,app->actor,&q);if(rc==PO64_OK)*count=d.used;else wipe((uint8_t*)rows,cap*sizeof *rows);return rc;
}
enum po64_status nas133_state_export_row(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *app,
 enum nac133_area area,const uint8_t *path,size_t length,struct po64_row *out){
 if(!app||!out||!nac133_data_path_valid(path,length))return PO64_INVALID;
 struct data_request d={.area=area,.path=path,.length=length};struct request q={.op=STATE_EXPORT_ROW,.entry=app,.data=&d};
 enum po64_status rc=perform(fs,u,app->actor,&q);if(rc==PO64_OK)*out=d.row;return rc;
}
enum po64_status sc133_export_state_disk(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct sd64_key *dest,const struct nas133_entry *app,const struct sc133_export_file *files,size_t count,
 struct nas133_job_memory memory,bool (*entropy)(void *,uint8_t *,size_t),void *entropy_ctx,
 bool (*cancel)(void *),void *authority,bool consent,struct po64_row *out){
 if(!dest||!sd64_key_valid(dest)||po134_stage_name(dest)||!app||!count||!memory.allocate||!memory.release||!entropy||!out)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding actor;if(!bound(fs,u,&actor)||!same(actor,app->actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 enum po64_status rc=export_file_selection(files,count);if(rc!=PO64_OK)return rc;
 uint64_t payload=SC133_RECORD+6+SC133_STATE_TARGET_BYTES,archive;
 for(size_t i=0;i<count;i++){size_t n;(void)export_path(&files[i],&n);
  if(!measure_add(&payload,SC133_RECORD)||!measure_add(&payload,n)||!measure_add(&payload,files[i].row.bytes))return PO64_FULL;}
 archive=payload;if(!measure_add(&archive,SC133_HEADER+SC133_PUBLIC_KEY))return PO64_FULL;
 struct po132_route route;rc=po132_directory_route(fs,snapshot,actor.profile,dest->parent,0,&route);if(rc!=PO64_OK)return rc;
 struct po64_row exists;rc=po159_lookup(fs,snapshot,dest,&exists);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 struct disk_export_stage *s=memory.allocate(memory.ctx,sizeof *s);if(!s)return PO64_FULL;
 wipe((uint8_t *)s,sizeof *s);s->next=SC133_HEADER;s->users=u;s->cancel=cancel;s->authority=authority;s->actor=actor;
 uint8_t seed[32]={0},key[32]={0};struct portable_signer signer={0};unsigned nonzero=0;
 rc=po133_plan_transient(fs,snapshot,archive,&s->plan);if(rc!=PO64_OK)goto done_state;
 if(!entropy(entropy_ctx,seed,sizeof seed)){rc=PO64_BUSY;goto done_state;}
 for(unsigned i=0;i<sizeof seed;i++)nonzero|=seed[i];
 if(!nonzero){rc=PO64_BUSY;goto done_state;}
 crypto_ed25519_key_pair(signer.secret,key,seed);wipe(seed,sizeof seed);
 struct sc133_export_stage stage={s,s,disk_stage_write,disk_stage_read,0,disk_export_cancel};signer.stage=&stage;
 struct sc133_export_stage local={s,&signer,disk_stage_write,disk_stage_read,portable_sign,portable_cancel};
 struct installed_export e={.apps=app,.files=files,.file_count=count,.stage=&local,.key=key,.state_only=true};
 struct request q={.op=EXPORT,.export=&e};
 rc=perform(fs,u,actor,&q);
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 if(rc==PO64_OK){struct nas133_binding now;struct po64_snapshot current;
  if(e.state_result.manifest.records!=count+1||e.state_result.manifest.bytes!=payload||e.state_result.manifest.format!=3)rc=PO64_INVALID;
  else if(!s->sealed||!bound(fs,u,&now)||!same(actor,now)||po64_snapshot(fs,&current)!=PO64_OK||current.sequence!=snapshot.sequence)rc=PO64_STALE;
  else if(disk_export_cancel(s))rc=PO64_CANCELLED;
  else rc=sc133_publish_state_staged_exact(fs,current,dest,&s->plan,disk_stage_read,s,key,&e.state_result,disk_export_cancel,s,out);
 }
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 else if(rc==PO64_IO&&disk_export_cancel(s))rc=PO64_CANCELLED;
 done_state:
 wipe(seed,sizeof seed);wipe(signer.secret,sizeof signer.secret);wipe((uint8_t *)s,sizeof *s);memory.release(memory.ctx,s,sizeof *s);return rc;
}
/* Built-in state shares the same ordinary-file publication fence and one-use
 * signer as installed packages. No remount is needed for this scoped provider. */
enum po64_status sc133_export_explorer_disk(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot snapshot,
 const struct sd64_key *dest,struct nas133_job_memory memory,bool (*entropy)(void *,uint8_t *,size_t),void *entropy_ctx,
 bool (*cancel)(void *),void *authority,bool consent,struct po64_row *out){
 if(!dest||!sd64_key_valid(dest)||po134_stage_name(dest)||!memory.allocate||!memory.release||!entropy||!out)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,snapshot))return PO64_STALE;
 struct nas133_binding actor;if(!bound(fs,u,&actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po132_route route;enum po64_status rc=po132_directory_route(fs,snapshot,actor.profile,dest->parent,0,&route);if(rc!=PO64_OK)return rc;
 struct po64_row exists;rc=po159_lookup(fs,snapshot,dest,&exists);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 const uint64_t payload=SC133_RECORD+6+SC133_STATE_TARGET_BYTES+SC133_RECORD+sizeof("appearance.flags")-1+4;
 struct disk_export_stage *s=memory.allocate(memory.ctx,sizeof *s);if(!s)return PO64_FULL;
 wipe((uint8_t *)s,sizeof *s);s->next=SC133_HEADER;s->users=u;s->cancel=cancel;s->authority=authority;s->actor=actor;
 uint8_t seed[32]={0},key[32]={0};struct portable_signer signer={0};unsigned nonzero=0;
 rc=po133_plan_transient(fs,snapshot,payload+SC133_HEADER+SC133_PUBLIC_KEY,&s->plan);if(rc!=PO64_OK)goto done;
 if(!entropy(entropy_ctx,seed,sizeof seed)){rc=PO64_BUSY;goto done;}
 for(unsigned i=0;i<sizeof seed;i++)nonzero|=seed[i];
 if(!nonzero){rc=PO64_BUSY;goto done;}
 crypto_ed25519_key_pair(signer.secret,key,seed);wipe(seed,sizeof seed);
 struct sc133_export_stage stage={s,s,disk_stage_write,disk_stage_read,0,disk_export_cancel};signer.stage=&stage;
 struct sc133_export_ops ops={.stage=s,.authority=&signer,.write=disk_stage_write,.readback=disk_stage_read,.sign=portable_sign,.cancelled=portable_cancel};
 struct sc133_state_manifest m;
 rc=sc133_export_explorer_preferences(fs,u,snapshot,memory,&ops,key,&m);
 if(rc==PO64_OK&&!s->failed){struct nas133_binding now;struct po64_snapshot current;
  if(m.manifest.records!=2||m.manifest.bytes!=payload||m.manifest.format!=3||m.settings!=1||m.data||!sc133_is_explorer_target(&m.target))rc=PO64_INVALID;
  else if(!s->sealed||!bound(fs,u,&now)||!same(actor,now)||po64_snapshot(fs,&current)!=PO64_OK||current.mount!=snapshot.mount||current.sequence!=snapshot.sequence)rc=PO64_STALE;
  else if(disk_export_cancel(s))rc=PO64_CANCELLED;
  else rc=sc133_publish_state_staged_exact(fs,current,dest,&s->plan,disk_stage_read,s,key,&m,disk_export_cancel,s,out);
 }
 if(s->failed){if(fs->active)(void)po64_unmount(fs);rc=PO64_UNCERTAIN;}
 else if(rc==PO64_IO&&disk_export_cancel(s))rc=PO64_CANCELLED;
 done:
 wipe(seed,sizeof seed);wipe(signer.secret,sizeof signer.secret);wipe((uint8_t *)s,sizeof *s);memory.release(memory.ctx,s,sizeof *s);return rc;
}
enum po64_status nas133_install(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_ticket *t,bool unsigned_only,bool consent,uint8_t *scratch,size_t cap){
 if(!t||!scratch||!styleos_package_size_valid(cap)||t->source.bytes>cap)return PO64_INVALID;
 if(!consent||unsigned_only==t->review.signed_package)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,t->snapshot))return PO64_STALE;
 struct request q={.op=INSTALL,.ticket=t,.scratch=scratch,.cap=cap,.unsigned_only=unsigned_only,.consent=consent};
 enum po64_status rc=perform(fs,u,t->actor,&q);wipe(scratch,cap);return rc;
}
enum po64_status nas133_entry_at(struct po64_service *fs,const struct usr_runtime *u,uint64_t ordinal,struct nas133_entry *out){
 if(!out)return PO64_INVALID;
 struct nas133_binding actor;if(!bound(fs,u,&actor))return PO64_DENIED;
 struct request q={.op=ENTRY,.ordinal=ordinal};enum po64_status rc=perform(fs,u,actor,&q);if(rc==PO64_OK)*out=q.result;return rc;
}
enum po64_status nas133_load(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *e,uint8_t *scratch,size_t cap,struct nta133_review *out,size_t *bytes){
 if(!e||!scratch||!out||!bytes||!styleos_package_size_valid(cap)||e->bytes>cap)return PO64_INVALID;
 struct request q={.op=LOAD,.entry=e,.scratch=scratch,.cap=cap};enum po64_status rc=perform(fs,u,e->actor,&q);
 if(rc==PO64_OK){*out=q.review;*bytes=q.bytes;}else wipe(scratch,cap);return rc;
}
enum po64_status nas133_page(struct po64_service *fs,const struct usr_runtime *u,uint64_t ordinal,
 struct start132_app *out,size_t cap,size_t *count,bool *more,uint8_t *(*acquire)(size_t),void (*release)(uint8_t *,size_t)){
 if(!count||!more||(cap&&!out)||cap>SIZE_MAX/sizeof *out||!acquire||!release)return PO64_INVALID;
 *count=0;*more=false;for(size_t i=0;i<cap;i++)out[i]=(struct start132_app){0};
 struct nas133_binding actor;if(!bound(fs,u,&actor))return PO64_DENIED;
 struct request q={.op=PAGE,.ordinal=ordinal,.page=out,.page_cap=cap,.acquire=acquire,.release=release};
 enum po64_status rc=perform(fs,u,actor,&q);
 if(rc==PO64_OK){*count=q.used;*more=q.more;}
 else for(size_t i=0;i<q.used;i++)out[i]=(struct start132_app){0};
 return rc;
}
enum po64_status nas133_remove(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *e,bool consent){
 if(!e)return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 struct request q={.op=REMOVE,.entry=e,.consent=consent};return perform(fs,u,e->actor,&q);
}

enum po64_status sc133_commit_install(struct po64_service *fs,const struct usr_runtime *u,struct sc133_restore_ticket *t,
 sc133_read read,void *ctx,uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->pending)return PO64_STALE;
 struct sc133_restore_ticket ticket=*t;sc133_cancel_restore(t);
 if(!read||!scratch||!cap)return PO64_INVALID;
 if(!consent||!ticket.install)return PO64_DENIED;
 if(!fs||!po64_snapshot_available(fs,ticket.snapshot))return PO64_STALE;
 struct nas133_binding actor;if(!bound(fs,u,&actor)||!same(actor,ticket.actor))return PO64_STALE;
 struct capsule_request c={&ticket,read,ctx,cancel,authority};
 struct request q={.op=CAPSULE,.capsule=&c,.scratch=scratch,.cap=cap};
 return perform(fs,u,ticket.actor,&q);
}

/* The selected-state swap changes file identities. Do not leave a running
 * target holding old references. Refuse conservatively on a recorded package
 * owner in this account (including another locked session); normal owner
 * reconciliation retires stopped processes. No forced process termination. */
static bool state_target_closed(const struct usr_runtime *u,const struct sc133_state_ticket *t){
 if(!u||!u->ready||!t)return false;
 const struct usr_owner *owners=usr_owner_records_const(u);
 for(unsigned i=0;i<usr_owner_capacity(u);i++){
  const struct usr_owner *o=&owners[i];if(!o->pid||!o->package.bytes)continue;
  unsigned diff=0;for(unsigned k=0;k<32;k++)diff|=o->package.sha[k]^t->manifest.target.identity[k];
  if(diff)continue;
  const struct usr_session *s=usr_find(u,o->session_id);
  if(!s||s->account_id==t->actor.account)return false;
 }
 return true;
}
enum po64_status sc133_commit_state_flat_policy(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_ticket *t,
 sc133_read read,void *ctx,enum sc133_state_policy policy,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->pending)return PO64_STALE;
 enum po64_status rc=PO64_DENIED;
 if(consent){
  if(!read||t->manifest.target.kind!=SC133_STATE_CATALOG||(policy!=SC133_STATE_EXACT&&policy!=SC133_STATE_MERGE&&policy!=SC133_STATE_REPLACE_SELECTED))rc=PO64_INVALID;
  else if(!sc133_state_flat_live(fs,u,t))rc=PO64_STALE;
  else if(policy!=SC133_STATE_EXACT&&!state_target_closed(u,t))rc=PO64_BUSY;
  else{
   /* The exact reviewed digest/target is private; the provider verifies it
    * again before durable publication. Invalidate before invoking storage. */
   t->pending=false;
   struct state_capsule_request c={t,read,ctx,cancel,authority,policy};
   struct request q={.op=STATE_CAPSULE,.state_capsule=&c};
   rc=perform(fs,u,t->actor,&q);
  }
 }
 sc133_cancel_state_flat(t);return rc;
}

enum po64_status sc133_commit_state_flat(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_ticket *t,
 sc133_read read,void *ctx,bool consent,bool (*cancel)(void *),void *authority){
 return sc133_commit_state_flat_policy(fs,u,t,read,ctx,SC133_STATE_EXACT,consent,cancel,authority);
}
enum po64_status nas133_data_read(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *e,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint8_t *buf,size_t cap,bool approved,struct nac133_data_version *out){
 if(!e||!out||!path||!length||(!buf&&cap))return PO64_INVALID;
 if(!approved){wipe(buf,cap);return PO64_DENIED;}
 struct data_request d={.area=area,.path=path,.length=length,.offset=offset};
 struct request q={.op=DATA_READ,.data=&d,.entry=e,.scratch=buf,.cap=cap};
 enum po64_status rc=perform(fs,u,e->actor,&q);if(rc==PO64_OK)*out=d.result;else wipe(buf,cap);return rc;
}
enum po64_status nas133_data_write(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_entry *e,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t id,uint64_t rev,const uint8_t *buf,size_t n,bool approved){
 if(!e||!path||!length||(!buf&&n)||(!id!=!rev))return PO64_INVALID;
 if(!approved)return PO64_DENIED;
 struct data_request d={.area=area,.path=path,.length=length,.id=id,.rev=rev,.input=buf};
 struct request q={.op=DATA_WRITE,.data=&d,.entry=e,.cap=n};return perform(fs,u,e->actor,&q);
}

bool nas133_live_entry(const struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,struct nas133_entry *e){
 struct nas133_binding actor;struct usr_package_identity pkg;struct usr_principal who;
 if(!e||!call||!bound(fs,u,&actor)||call->epoch!=actor.epoch||
    usr_resolve_package(u,call->pid,call->handle,call->root,&pkg,&who)!=USR_OK||
    who.account_id!=actor.account||who.session_id!=actor.session||!styleos_package_size_valid(pkg.bytes))return false;
 *e=(struct nas133_entry){.actor=actor,.bytes=pkg.bytes};for(unsigned i=0;i<32;i++)e->sha[i]=pkg.sha[i];return true;
}
enum po64_status nas133_live_data_read(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint8_t *buf,size_t cap,bool approved,struct nac133_data_version *out){
 if(!call||!path||!length||(!buf&&cap)||!out)return PO64_INVALID;
 struct nas133_entry e;
 if(!approved||!nas133_live_entry(fs,u,call,&e)){wipe(buf,cap);return PO64_DENIED;}
 return nas133_data_read(fs,u,&e,area,path,length,offset,buf,cap,approved,out);
}
enum po64_status nas133_live_data_write(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t id,uint64_t rev,const uint8_t *buf,size_t n,bool approved){
 if(!call||!path||!length||(!buf&&n)||(!id!=!rev))return PO64_INVALID;
 struct nas133_entry e;
 if(!approved||!nas133_live_entry(fs,u,call,&e))return PO64_DENIED;
 return nas133_data_write(fs,u,&e,area,path,length,id,rev,buf,n,approved);
}

/* The private deferred path is deliberately separate from a raw syscall.
 * In particular, a client cannot set approval or choose a package digest. */
enum job_state { JOB_DRAFT,JOB_REVIEWED,JOB_APPROVED,JOB_DONE };
struct nas133_job {
 struct nas133_job *next;
 uint64_t serial;
 struct nas133_job_info info;
 enum job_state state;
 enum po64_status status;
 struct po64_snapshot completion;
 struct nac133_data_version version;
 size_t allocation;
 uint8_t payload[];
};
static bool jobs_ready(const struct nas133_jobs *q){return q&&q->fs&&q->users&&q->memory.allocate&&q->memory.release;}
static bool job_call_equal(const struct nas133_live_call *a,const struct nas133_live_call *b){
 return a&&b&&a->pid==b->pid&&a->handle==b->handle&&a->root==b->root&&a->epoch==b->epoch;
}
static bool job_actor_live(const struct nas133_jobs *q,const struct nas133_job *j){
 const struct nas133_job_info *i=&j->info;
 struct usr_package_identity pkg;struct usr_principal who;
 if(!selected(q->users,i->app.actor)||i->caller.epoch!=i->app.actor.epoch||
    usr_resolve_package(q->users,i->caller.pid,i->caller.handle,i->caller.root,&pkg,&who)!=USR_OK||
    who.account_id!=i->app.actor.account||who.session_id!=i->app.actor.session||pkg.bytes!=i->app.bytes)return false;
 unsigned diff=0;for(unsigned n=0;n<32;n++)diff|=pkg.sha[n]^i->app.sha[n];return !diff;
}
static bool job_storage_live(const struct nas133_jobs *q,const struct nas133_job *j){
 struct nas133_binding a;return bound(q->fs,q->users,&a)&&same(a,j->info.app.actor);
}
static struct nas133_job **job_find(struct nas133_jobs *q,uint64_t id){
 struct nas133_job **link=&q->head;while(*link&&(*link)->serial!=id)link=&(*link)->next;return link;
}
static void job_free(struct nas133_jobs *q,struct nas133_job **link){
 struct nas133_job *j=*link;size_t n=j->allocation;*link=j->next;wipe((uint8_t *)j,n);q->memory.release(q->memory.ctx,j,n);
}
static void job_finish(struct nas133_job *j,enum po64_status rc){
 if(rc!=PO64_OK||j->info.op==NAS133_JOB_WRITE){wipe(j->payload+j->info.length,j->info.bytes);j->version=(struct nac133_data_version){0};}
 j->status=rc;j->state=JOB_DONE;
}
enum po64_status nas133_jobs_start(struct nas133_jobs *q,struct po64_service *fs,const struct usr_runtime *u,struct nas133_job_memory m){
 if(!q||!fs||!u||!m.allocate||!m.release||q->fs||q->users||q->memory.allocate||q->memory.release||q->head||q->serial||q->busy)return PO64_INVALID;
 *q=(struct nas133_jobs){.fs=fs,.users=u,.memory=m};return PO64_OK;
}
size_t nas133_jobs_reconcile(struct nas133_jobs *q){
 if(!jobs_ready(q)||q->busy)return 0;
 q->busy=true;size_t count=0;
 struct nas133_job **link=&q->head;
 while(*link){if(!job_actor_live(q,*link)){job_free(q,link);count++;}else link=&(*link)->next;}
 q->busy=false;return count;
}
enum po64_status nas133_job_submit(struct nas133_jobs *q,const struct nas133_live_call *call,enum nas133_job_op op,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint64_t id,uint64_t revision,const uint8_t *data,size_t bytes,uint64_t *request){
 if(!jobs_ready(q)||!call||!request||(area!=NAC133_SETTINGS&&area!=NAC133_DATA)||
    (op!=NAS133_JOB_READ&&op!=NAS133_JOB_WRITE)||length>SIZE_MAX-sizeof(struct nas133_job)||
    bytes>SIZE_MAX-sizeof(struct nas133_job)-length||!nac133_data_path_valid(path,length)||
    (op==NAS133_JOB_READ&&(data||id||revision))||(op==NAS133_JOB_WRITE&&(offset||(!id!=!revision)||(!data&&bytes))))return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 struct nas133_entry e;if(!nas133_live_entry(q->fs,q->users,call,&e))return PO64_DENIED;
 (void)nas133_jobs_reconcile(q);
 if(q->serial==UINT64_MAX)return PO64_FULL;
 q->busy=true;size_t n=sizeof(struct nas133_job)+length+bytes;
 struct nas133_job *j=q->memory.allocate(q->memory.ctx,n);
 if(!j){q->busy=false;return PO64_FULL;}
 wipe((uint8_t *)j,n);j->allocation=n;j->serial=++q->serial;
 j->info=(struct nas133_job_info){.caller=*call,.app=e,.op=op,.area=area,.path=j->payload,
  .input=op==NAS133_JOB_WRITE?j->payload+length:0,.length=length,.bytes=bytes,.offset=offset,.id=id,.revision=revision};
 for(size_t i=0;i<length;i++)j->payload[i]=path[i];
 if(op==NAS133_JOB_WRITE)for(size_t i=0;i<bytes;i++)j->payload[length+i]=data[i];
 struct nas133_job **link=&q->head;while(*link)link=&(*link)->next;*link=j;
 *request=j->serial;q->busy=false;return PO64_OK;
}
enum po64_status nas133_job_review(struct nas133_jobs *q,uint64_t id,struct nas133_job_info *out){
 if(!jobs_ready(q)||!id||!out)return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 (void)nas133_jobs_reconcile(q);struct nas133_job *j=*job_find(q,id);
 if(!j||!job_storage_live(q,j))return PO64_STALE;
 if(j->state!=JOB_DRAFT&&j->state!=JOB_REVIEWED)return PO64_BUSY;
 *out=j->info;j->state=JOB_REVIEWED;return PO64_OK;
}
enum po64_status nas133_job_next_review(struct nas133_jobs *q,uint64_t *id,struct nas133_job_info *out){
 if(!jobs_ready(q)||!id||!out)return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 (void)nas133_jobs_reconcile(q);
 for(struct nas133_job *j=q->head;j;j=j->next)if(j->state==JOB_DRAFT||j->state==JOB_REVIEWED){
  if(!job_storage_live(q,j))return PO64_STALE;
  *id=j->serial;*out=j->info;j->state=JOB_REVIEWED;return PO64_OK;
 }
 return PO64_END;
}
enum po64_status nas133_job_decide(struct nas133_jobs *q,uint64_t id,bool approve){
 if(!jobs_ready(q)||!id)return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 (void)nas133_jobs_reconcile(q);struct nas133_job *j=*job_find(q,id);
 if(!j||!job_storage_live(q,j))return PO64_STALE;
 if(j->state!=JOB_REVIEWED)return PO64_BUSY;
 if(approve)j->state=JOB_APPROVED;else job_finish(j,PO64_CANCELLED);
 return PO64_OK;
}
enum po64_status nas133_job_cancel(struct nas133_jobs *q,const struct nas133_live_call *call,uint64_t id){
 if(!jobs_ready(q)||!call||!id)return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 (void)nas133_jobs_reconcile(q);struct nas133_job *j=*job_find(q,id);
 if(!j||!job_call_equal(call,&j->info.caller))return PO64_DENIED;
 if(j->state==JOB_DONE)return PO64_BUSY;
 job_finish(j,PO64_CANCELLED);return PO64_OK;
}
bool nas133_jobs_pump(struct nas133_jobs *q,bool (*gate)(void *),enum po64_status (*finish)(void *,enum po64_status),void *ctx){
 if(!jobs_ready(q)||q->busy||!gate||!finish)return false;
 (void)nas133_jobs_reconcile(q);struct nas133_job *j=q->head;
 while(j&&j->state!=JOB_APPROVED)j=j->next;
 if(!j)return false;
 if(!job_storage_live(q,j)){job_finish(j,PO64_STALE);return true;}
 q->busy=true;
 if(!gate(ctx)){q->busy=false;return false;}
 const struct nas133_job_info *i=&j->info;uint8_t *data=j->payload+i->length;
 enum po64_status rc=PO64_STALE;
 if(job_actor_live(q,j)&&job_storage_live(q,j)){
  if(i->op==NAS133_JOB_READ)rc=nas133_live_data_read(q->fs,q->users,&i->caller,i->area,i->path,i->length,i->offset,data,i->bytes,true,&j->version);
  else rc=nas133_live_data_write(q->fs,q->users,&i->caller,i->area,i->path,i->length,i->id,i->revision,data,i->bytes,true);
 }
 enum po64_status rebound=finish(ctx,rc);
 /* The rebind callback can downgrade a result, but cannot turn a failed
  * transaction into success. After a successful write, a failed rebind is
  * an uncertain receipt, not a cancellation or a safe automatic retry. */
 if(rebound!=rc){rc=PO64_UNCERTAIN;}
 if(rc==PO64_OK&&i->op==NAS133_JOB_READ){
  if(po64_snapshot(q->fs,&j->completion)!=PO64_OK)rc=PO64_STALE;
 }
 job_finish(j,rc);q->busy=false;return true;
}
enum po64_status nas133_job_take(struct nas133_jobs *q,const struct nas133_live_call *call,uint64_t id,
 uint8_t *out,size_t cap,struct nac133_data_version *version,enum po64_status *status){
 if(!jobs_ready(q)||!call||!id||(!out&&cap)||!version||!status)return PO64_INVALID;
 if(q->busy)return PO64_BUSY;
 (void)nas133_jobs_reconcile(q);struct nas133_job **link=job_find(q,id);struct nas133_job *j=*link;
 if(!j||!job_call_equal(call,&j->info.caller))return PO64_DENIED;
 if(j->state!=JOB_DONE)return PO64_BUSY;
 if(j->status==PO64_OK&&j->info.op==NAS133_JOB_READ&&
    (!job_storage_live(q,j)||!po64_snapshot_available(q->fs,j->completion)))job_finish(j,PO64_STALE);
 if(j->version.copied>cap)return PO64_FULL;
 for(size_t i=0;i<j->version.copied;i++)out[i]=j->payload[j->info.length+i];
 *version=j->version;*status=j->status;
 q->busy=true;job_free(q,link);q->busy=false;return PO64_OK;
}
