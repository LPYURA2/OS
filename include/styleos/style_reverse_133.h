#ifndef STYLEOS_STYLE_REVERSE_133_H
#define STYLEOS_STYLE_REVERSE_133_H
#include <styleos/style_space_catalog_133.h>
/* Supervisor-owned serialized service. Initial provider: regular file
 * rename/move in the active private profile on a single mounted StyleFS.
 * In-memory only; persistence and shell admission are subsequent steps. */
enum rev133_state { REV133_READY=1,REV133_UNDONE,REV133_UNCERTAIN };
struct rev133_entry {
 uint64_t id,mount;
 struct sp133_catalog_binding actor;
 struct po64_service *volume;
 struct po64_row after;
 struct sd64_key before;
 enum rev133_state state;
 struct rev133_entry *next;
};
struct rev133_memory {void *ctx;void *(*allocate)(void *,size_t);void (*release)(void *,void *,size_t);};
struct rev133_service {struct rev133_memory memory;struct rev133_entry *head;uint64_t last;bool busy;};
struct rev133_view {uint64_t id;enum rev133_state state;struct sd64_key before,after;};
static inline struct rev133_entry *rev133_latest(struct rev133_service *s,const struct sp133_catalog_binding *a){
 for(struct rev133_entry *e=s->head;e;e=e->next)
  if(e->actor.account==a->account&&e->actor.profile==a->profile&&e->state!=REV133_UNDONE)return e;
 return 0;
}
static inline bool rev133_same_file(const struct po64_row *a,const struct po64_row *b){
 return a->entry.kind==SD64_FILE&&b->entry.kind==SD64_FILE&&a->entry.target==b->entry.target&&
  a->revision==b->revision&&a->bytes==b->bytes&&!sd64_compare(&a->entry.key,&b->entry.key);
}
static inline void rev133_publish(struct rev133_service *s,struct rev133_entry *e,enum rev133_state state){
 e->state=state;e->id=++s->last;e->next=s->head;s->head=e;
}
static inline enum po64_status rev133_move(struct rev133_service *s,struct po64_service *fs,const struct usr_runtime *u,
 const struct po64_row *old,const struct sd64_key *dest){
 if(!s||!fs||!old||!dest||!s->memory.allocate||!s->memory.release||old->entry.kind!=SD64_FILE||
    !sd64_key_valid(&old->entry.key)||!sd64_key_valid(dest)||po134_stage_name(dest)||po134_stage_name(&old->entry.key)||
    !sd64_compare(&old->entry.key,dest))return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 struct sp133_catalog_binding a;enum po64_status rc=sp133_catalog_bind(fs,u,&a);if(rc!=PO64_OK)return rc;
 struct po64_snapshot at;rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return rc;
 struct po64_row actual;rc=po159_lookup(fs,at,&old->entry.key,&actual);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(!rev133_same_file(old,&actual))return PO64_STALE;
 if(s->last==UINT64_MAX)return PO64_FULL;
 s->busy=true;
 struct rev133_entry *e=s->memory.allocate(s->memory.ctx,sizeof *e);
 if(!e){s->busy=false;return PO64_FULL;}
 *e=(struct rev133_entry){.mount=at.mount,.actor=a,.volume=fs,.before=actual.entry.key,.after=actual};
 e->after.entry.key=*dest;
 rc=po64_change_file(fs,at,&actual,dest);
 if(rc==PO64_OK){
  struct po64_snapshot now;struct po64_row published;
  if(po64_snapshot(fs,&now)!=PO64_OK||now.mount!=at.mount||
     po159_lookup(fs,now,dest,&published)!=PO64_OK||published.entry.kind!=SD64_FILE||
     published.entry.target!=actual.entry.target||published.bytes!=actual.bytes){
   rev133_publish(s,e,REV133_UNCERTAIN);rc=PO64_UNCERTAIN;
  }else{e->after=published;rev133_publish(s,e,REV133_READY);}
 }else if(!fs->active||rc==PO64_UNCERTAIN){rev133_publish(s,e,REV133_UNCERTAIN);rc=PO64_UNCERTAIN;}
 else s->memory.release(s->memory.ctx,e,sizeof *e);
 s->busy=false;return rc;
}
/* Trusted broker adapter; the callback is installed by the supervisor,
 * never through application packets. Shared context is not window-owned. */
static inline enum po64_status rev168_broker_move(void *ctx,struct po64_service *fs,const struct usr_runtime *u,
 const struct po64_row *old,const struct sd64_key *dest){
 return rev133_move(ctx,fs,u,old,dest);
}
static inline enum po64_status rev133_view_latest(struct rev133_service *s,struct po64_service *fs,const struct usr_runtime *u,struct rev133_view *out){
 if(!s||!out)return PO64_INVALID;
 *out=(struct rev133_view){0};if(s->busy)return PO64_BUSY;
 struct sp133_catalog_binding a;enum po64_status rc=sp133_catalog_bind(fs,u,&a);if(rc!=PO64_OK)return rc;
 struct rev133_entry *e=rev133_latest(s,&a);if(!e)return PO64_END;
 *out=(struct rev133_view){e->id,e->state,e->before,e->after.entry.key};return PO64_OK;
}
/* Exact latest operation only. Never skip conflict or overwrite a file. */
static inline enum po64_status rev133_undo(struct rev133_service *s,struct po64_service *fs,const struct usr_runtime *u,uint64_t expected){
 if(!s||!expected)return PO64_INVALID;
 if(s->busy)return PO64_BUSY;
 struct sp133_catalog_binding a;enum po64_status rc=sp133_catalog_bind(fs,u,&a);if(rc!=PO64_OK)return rc;
 struct rev133_entry *e=rev133_latest(s,&a);if(!e)return PO64_END;
 if(e->id!=expected)return PO64_STALE;
 if(e->state!=REV133_READY)return PO64_UNCERTAIN;
 struct po64_snapshot at;rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return rc;
 if(e->volume!=fs||e->mount!=at.mount||e->actor.session!=a.session||e->actor.epoch!=a.epoch)return PO64_STALE;
 struct po64_row actual;rc=po159_lookup(fs,at,&e->after.entry.key,&actual);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(!rev133_same_file(&actual,&e->after))return PO64_STALE;
 struct po64_row occupied;rc=po159_lookup(fs,at,&e->before,&occupied);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 s->busy=true;rc=po64_change_file(fs,at,&actual,&e->before);
 if(rc==PO64_OK){
  struct po64_snapshot now;struct po64_row restored;
  if(po64_snapshot(fs,&now)!=PO64_OK||now.mount!=at.mount||
     po159_lookup(fs,now,&e->before,&restored)!=PO64_OK||restored.entry.kind!=SD64_FILE||
     restored.entry.target!=actual.entry.target||restored.bytes!=actual.bytes){e->state=REV133_UNCERTAIN;rc=PO64_UNCERTAIN;}
  else e->state=REV133_UNDONE;
 }else if(!fs->active||rc==PO64_UNCERTAIN){e->state=REV133_UNCERTAIN;rc=PO64_UNCERTAIN;}
 s->busy=false;return rc;
}
static inline void rev133_dispose(struct rev133_service *s){
 if(!s||s->busy||!s->memory.release)return;
 s->busy=true;while(s->head){struct rev133_entry *e=s->head;s->head=e->next;s->memory.release(s->memory.ctx,e,sizeof *e);}s->busy=false;
}
#endif
