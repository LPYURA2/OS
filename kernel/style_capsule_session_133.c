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
