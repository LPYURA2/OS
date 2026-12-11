#include <styleos/native_tea_session_133.h>
#include <styleos/style_capsule_session_133.h>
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
enum operation {INSTALL,ENTRY,LOAD,REMOVE,PAGE,CAPSULE,DATA_READ,DATA_WRITE};
struct capsule_request {const struct sc133_restore_ticket *ticket;sc133_read read;void *ctx;bool (*cancel)(void *);void *authority;};
struct capsule_guard {const struct usr_runtime *u;const struct capsule_request *q;};
static bool capsule_cancelled(void *ctx){struct capsule_guard *g=ctx;
 return !selected(g->u,g->q->ticket->actor)||(g->q->cancel&&g->q->cancel(g->q->authority));
}
struct data_request {enum nac133_area area;const uint8_t *path;size_t length;uint64_t offset,id,rev;const uint8_t *input;struct nac133_data_version result;};
struct request {enum operation op;struct data_request *data;const struct capsule_request *capsule;const struct nas133_ticket *ticket;const struct nas133_entry *entry;uint64_t ordinal;uint8_t *scratch;size_t cap;bool unsigned_only,consent;struct nas133_entry result;struct nta133_review review;size_t bytes;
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
  case INSTALL:rc=nac133_install(fs,&f.identity,&q->ticket->source,q->ticket->review.package_sha,q->unsigned_only,q->consent,q->scratch,q->cap);break;
  case ENTRY:q->result.actor=actor;rc=nac133_entry_at(fs,&f.identity,q->ordinal,q->result.sha,&q->result.bytes);break;
  case LOAD:rc=nac133_load(fs,&f.identity,q->entry->sha,q->scratch,q->cap,&q->review,&q->bytes);if(rc==PO64_OK&&q->bytes!=q->entry->bytes)rc=PO64_STALE;break;
  case REMOVE:rc=nac133_remove(fs,&f.identity,q->entry->sha,q->consent);break;
  case PAGE:rc=page_read(fs,&f.identity,actor,q);break;
  case DATA_READ:{struct data_request *d=q->data;rc=nac133_data_read(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,d->offset,q->scratch,q->cap,&d->result);break;}
  case DATA_WRITE:{struct data_request *d=q->data;rc=nac133_data_write(fs,&f.identity,q->entry->sha,d->area,d->path,d->length,d->id,d->rev,d->input,q->cap);break;}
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

static bool live_entry(const struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,struct nas133_entry *e){
 struct nas133_binding actor;struct usr_package_identity pkg;struct usr_principal who;
 if(!call||!bound(fs,u,&actor)||call->epoch!=actor.epoch||
    usr_resolve_package(u,call->pid,call->handle,call->root,&pkg,&who)!=USR_OK||
    who.account_id!=actor.account||who.session_id!=actor.session||!styleos_package_size_valid(pkg.bytes))return false;
 *e=(struct nas133_entry){.actor=actor,.bytes=pkg.bytes};for(unsigned i=0;i<32;i++)e->sha[i]=pkg.sha[i];return true;
}
enum po64_status nas133_live_data_read(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint8_t *buf,size_t cap,bool approved,struct nac133_data_version *out){
 if(!call||!path||!length||(!buf&&cap)||!out)return PO64_INVALID;
 struct nas133_entry e;
 if(!approved||!live_entry(fs,u,call,&e)){wipe(buf,cap);return PO64_DENIED;}
 return nas133_data_read(fs,u,&e,area,path,length,offset,buf,cap,approved,out);
}
enum po64_status nas133_live_data_write(struct po64_service *fs,const struct usr_runtime *u,const struct nas133_live_call *call,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t id,uint64_t rev,const uint8_t *buf,size_t n,bool approved){
 if(!call||!path||!length||(!buf&&n)||(!id!=!rev))return PO64_INVALID;
 struct nas133_entry e;
 if(!approved||!live_entry(fs,u,call,&e))return PO64_DENIED;
 return nas133_data_write(fs,u,&e,area,path,length,id,rev,buf,n,approved);
}
