#include <styleos/style_capsule_session_133.h>

static bool bound(const struct po64_service *fs,const struct usr_runtime *u,struct nas133_binding *out){
 if(!fs||!u||!u->ready||!fs->active||!fs->writable||!fs->namespace_root||!fs->namespace_parent||!fs->namespace_account||!fs->namespace_session)return false;
 const struct usr_session *s=usr_find(u,u->selected_session);
 if(!s||s->state!=USR_ACTIVE||s->id!=fs->namespace_session||s->account_id!=fs->namespace_account)return false;
 *out=(struct nas133_binding){s->account_id,fs->namespace_root,u->selection_epoch,s->id};return true;
}
static bool same(struct nas133_binding a,struct nas133_binding b){return a.account==b.account&&a.profile==b.profile&&a.epoch==b.epoch&&a.session==b.session;}
void sc133_cancel_restore(struct sc133_restore_ticket *t){if(t)*t=(struct sc133_restore_ticket){0};}
static void clear_rows(struct sc133_package_review *rows,size_t slots){for(size_t i=0;i<slots;i++)rows[i]=(struct sc133_package_review){0};}
static enum po64_status review_status(enum sc133_review_status rc){
 switch(rc){case SCR133_OK:return PO64_OK;case SCR133_INVALID:return PO64_INVALID;case SCR133_IO:return PO64_IO;
 case SCR133_CANCELLED:return PO64_CANCELLED;case SCR133_RESOURCE:return PO64_FULL;default:return PO64_DENIED;}
}
static enum po64_status prepare(struct po64_service *fs,const struct usr_runtime *u,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],uint8_t *scratch,size_t cap,
 struct sc133_package_review *rows,size_t slots,struct sc133_package_list *out,
 bool (*cancel)(void *),void *authority,struct sc133_restore_ticket *t,bool install){
 if(!t||!read||!pk||!scratch||!cap||!rows||!slots||!out||slots>SIZE_MAX/sizeof *rows||(!install&&(!dest||!sd64_key_valid(dest)||po134_stage_name(dest))))return PO64_INVALID;
 if(t->pending)return PO64_BUSY;
 struct sc133_restore_ticket next={.total=total,.install=install};if(dest)next.dest=*dest;
 if(!bound(fs,u,&next.actor))return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,&next.snapshot);if(rc!=PO64_OK)return rc;
 if(!install){struct po64_row existing;rc=po159_lookup(fs,next.snapshot,dest,&existing);
  if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;}

 for(unsigned i=0;i<32;i++)next.key[i]=pk[i];
 struct sc133_package_list list;
 rc=review_status(sc133_review_packages(read,ctx,total,next.key,scratch,cap,rows,slots,cancel,authority,&list));
 if(rc!=PO64_OK)return rc;
 struct nas133_binding now;
 if(!bound(fs,u,&now)||!same(now,next.actor)||!po64_snapshot_available(fs,next.snapshot)){
  clear_rows(rows,slots);return PO64_STALE;
 }
 next.manifest=list.manifest;next.pending=true;*t=next;*out=list;return PO64_OK;
}
enum po64_status sc133_prepare_restore(struct po64_service *fs,const struct usr_runtime *u,const struct sd64_key *dest,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],uint8_t *scratch,size_t cap,
 struct sc133_package_review *rows,size_t slots,struct sc133_package_list *out,
 bool (*cancel)(void *),void *authority,struct sc133_restore_ticket *t){
 return prepare(fs,u,dest,read,ctx,total,pk,scratch,cap,rows,slots,out,cancel,authority,t,false);
}
enum po64_status sc133_prepare_install(struct po64_service *fs,const struct usr_runtime *u,
 sc133_read read,void *ctx,uint64_t total,const uint8_t pk[32],uint8_t *scratch,size_t cap,
 struct sc133_package_review *rows,size_t slots,struct sc133_package_list *out,
 bool (*cancel)(void *),void *authority,struct sc133_restore_ticket *t){
 return prepare(fs,u,0,read,ctx,total,pk,scratch,cap,rows,slots,out,cancel,authority,t,true);
}
struct guard {struct po64_service *fs;const struct usr_runtime *u;struct nas133_binding actor;bool (*cancel)(void *);void *authority;};
static bool cancelled(void *ctx){
 struct guard *g=ctx;struct nas133_binding now;
 return !bound(g->fs,g->u,&now)||!same(now,g->actor)||(g->cancel&&g->cancel(g->authority));
}
enum po64_status sc133_commit_restore(struct po64_service *fs,const struct usr_runtime *u,struct sc133_restore_ticket *t,
 sc133_read read,void *ctx,uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!t)return PO64_INVALID;
 if(!t->pending)return PO64_STALE;
 struct sc133_restore_ticket ticket=*t;sc133_cancel_restore(t);
 if(!read||!scratch||!cap||!out)return PO64_INVALID;
 if(!consent||ticket.install)return PO64_DENIED;
 struct nas133_binding now;
 if(!bound(fs,u,&now)||!same(now,ticket.actor)||!po64_snapshot_available(fs,ticket.snapshot))return PO64_STALE;
 struct guard g={fs,u,ticket.actor,cancel,authority};
 return sc133_restore_reviewed_tree(fs,ticket.snapshot,&ticket.dest,read,ctx,ticket.total,ticket.key,&ticket.manifest,
  scratch,cap,cancelled,&g,out);
}

struct file_copy {uint8_t *p;size_t bytes,seen;bool (*cancel)(void *);void *authority;};
static bool copy_file(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct file_copy *c=ctx;
 if(at!=c->seen||at>c->bytes||n>c->bytes-at||(c->cancel&&c->cancel(c->authority)))return false;
 for(size_t i=0;i<n;i++)c->p[at+i]=p[i];
 c->seen+=n;return true;
}
static bool stage_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct sc133_file_ticket *t=ctx;
 if(at>t->bytes||n>t->bytes-at)return false;
 for(size_t i=0;i<n;i++)p[i]=t->stage[at+i];
 return true;
}
void sc133_cancel_file_install(struct sc133_file_ticket *t){
 if(!t)return;
 if(t->stage){volatile uint8_t *p=t->stage;for(size_t i=0;i<t->bytes;i++)p[i]=0;
  t->memory.release(t->memory.ctx,t->stage,t->bytes);}
 *t=(struct sc133_file_ticket){0};
}
enum po64_status sc133_prepare_file_install(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct nas133_job_memory memory,const uint8_t pk[32],uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 struct sc133_package_list *out,bool (*cancel)(void *),void *authority,struct sc133_file_ticket *t){
 if(!t||!row||!memory.allocate||!memory.release||!pk||!scratch||!cap||!rows||!slots||!out||
    row->entry.kind!=SD64_FILE||!row->revision||row->bytes<SC133_HEADER||row->bytes>SIZE_MAX||
    !sd64_key_valid(&row->entry.key)||po134_stage_name(&row->entry.key))return PO64_INVALID;
 if(t->stage||t->review.pending)return PO64_BUSY;
 struct nas133_binding actor,now;if(!bound(fs,u,&actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po64_snapshot snapshot;enum po64_status rc=po64_snapshot(fs,&snapshot);if(rc!=PO64_OK)return rc;
 struct po64_row exact;rc=po159_lookup(fs,snapshot,&row->entry.key,&exact);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(exact.entry.kind!=SD64_FILE||exact.entry.target!=row->entry.target||exact.revision!=row->revision||exact.bytes!=row->bytes)return PO64_STALE;
 struct sc133_file_ticket next={.source=exact,.memory=memory,.bytes=(size_t)exact.bytes};
 next.stage=memory.allocate(memory.ctx,next.bytes);if(!next.stage)return PO64_FULL;
 struct file_copy c={next.stage,next.bytes,0,cancel,authority};uint64_t token=0;
 rc=po64_grant(fs,406,&exact.entry.key,exact.entry.target,exact.revision,&token);
 if(rc==PO64_OK){rc=po64_read(fs,406,token,copy_file,&c);
  if(fs->active){enum po64_status revoked=po64_revoke(fs,406,token);if(revoked!=PO64_OK)rc=revoked;}}
 if(cancel&&cancel(authority))rc=PO64_CANCELLED;
 if(rc==PO64_OK&&(c.seen!=c.bytes||!bound(fs,u,&now)||!same(actor,now)||!po64_snapshot_available(fs,snapshot)))rc=PO64_STALE;
 if(rc==PO64_OK)rc=sc133_prepare_install(fs,u,stage_read,&next,next.bytes,pk,scratch,cap,rows,slots,out,cancel,authority,&next.review);
 if(rc==PO64_OK)*t=next;else sc133_cancel_file_install(&next);
 return rc;
}
enum po64_status sc133_commit_file_install(struct po64_service *fs,const struct usr_runtime *u,struct sc133_file_ticket *t,
 uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->stage||!t->review.pending)return PO64_STALE;
 enum po64_status rc=sc133_commit_install(fs,u,&t->review,stage_read,t,scratch,cap,consent,cancel,authority);
 sc133_cancel_file_install(t);return rc;
}

struct stream_copy {
 struct sc133_stream_ticket *ticket;
 uint64_t seen;
 bool failed,stopped;
 bool (*cancel)(void *);void *authority;
};
static bool copy_stream(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct stream_copy *c=ctx;struct sc133_stream_ticket *t=c->ticket;
 if(c->cancel&&c->cancel(c->authority)){c->stopped=true;return false;}
 if(at!=c->seen||at>t->bytes||n>t->bytes-at||!t->storage.append(t->stage,at,p,n)){c->failed=true;return false;}
 c->seen+=n;return true;
}
static bool stream_stage_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct sc133_stream_ticket *t=ctx;
 return t->stage&&at<=t->bytes&&n<=t->bytes-at&&t->storage.read(t->stage,at,p,n);
}
void sc133_cancel_stream_install(struct sc133_stream_ticket *t){
 if(!t)return;
 if(t->stage)t->storage.discard(t->stage);
 *t=(struct sc133_stream_ticket){0};
}
enum po64_status sc133_prepare_stream_install(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct sc133_stream_storage storage,const uint8_t pk[32],uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 struct sc133_package_list *out,bool (*cancel)(void *),void *authority,struct sc133_stream_ticket *t){
 if(!t||!row||!storage.open||!storage.append||!storage.seal||!storage.read||!storage.discard||!pk||!scratch||!cap||!rows||!slots||!out||
    row->entry.kind!=SD64_FILE||!row->revision||row->bytes<SC133_HEADER||!sd64_key_valid(&row->entry.key)||po134_stage_name(&row->entry.key))return PO64_INVALID;
 if(t->stage||t->review.pending)return PO64_BUSY;
 struct nas133_binding actor,now;if(!bound(fs,u,&actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po64_snapshot snapshot;enum po64_status rc=po64_snapshot(fs,&snapshot);if(rc!=PO64_OK)return rc;
 struct po64_row exact;rc=po159_lookup(fs,snapshot,&row->entry.key,&exact);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(exact.entry.kind!=SD64_FILE||exact.entry.target!=row->entry.target||exact.revision!=row->revision||exact.bytes!=row->bytes)return PO64_STALE;
 struct sc133_stream_ticket next={.source=exact,.storage=storage,.bytes=exact.bytes};
 rc=storage.open(storage.ctx,next.bytes,&next.stage);
 if(rc!=PO64_OK||!next.stage){sc133_cancel_stream_install(&next);return rc==PO64_OK?PO64_IO:rc;}
 struct stream_copy c={.ticket=&next,.cancel=cancel,.authority=authority};uint64_t token=0;
 rc=po64_grant(fs,406,&exact.entry.key,exact.entry.target,exact.revision,&token);
 if(rc==PO64_OK){rc=po64_read(fs,406,token,copy_stream,&c);
  if(fs->active){enum po64_status revoked=po64_revoke(fs,406,token);if(revoked!=PO64_OK)rc=revoked;}}
 if(c.stopped||(cancel&&cancel(authority)))rc=PO64_CANCELLED;
 else if(c.failed)rc=PO64_IO;
 if(rc==PO64_OK&&(c.seen!=next.bytes||!bound(fs,u,&now)||!same(actor,now)||!po64_snapshot_available(fs,snapshot)))rc=PO64_STALE;
 if(rc==PO64_OK&&!storage.seal(next.stage,next.bytes))rc=PO64_IO;
 if(rc==PO64_OK)rc=sc133_prepare_install(fs,u,stream_stage_read,&next,next.bytes,pk,scratch,cap,rows,slots,out,cancel,authority,&next.review);
 if(rc==PO64_OK)*t=next;else sc133_cancel_stream_install(&next);
 return rc;
}
enum po64_status sc133_commit_stream_install(struct po64_service *fs,const struct usr_runtime *u,struct sc133_stream_ticket *t,
 uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->stage||!t->review.pending)return PO64_STALE;
 enum po64_status rc=sc133_commit_install(fs,u,&t->review,stream_stage_read,t,scratch,cap,consent,cancel,authority);
 sc133_cancel_stream_install(t);return rc;
}
