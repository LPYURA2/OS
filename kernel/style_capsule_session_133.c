#include <styleos/style_capsule_session_133.h>
#include <styleos/style_space_portable_import_133.h>
#include <styleos/style_space_portable_catalog_133.h>
#include <styleos/explorer_queue_112.h>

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

static bool disk_layout_same(const struct pp64_layout *a,const struct pp64_layout *b){
 return a->owner==b->owner&&a->receipt==b->receipt&&a->dir==b->dir&&a->inode==b->inode&&a->data==b->data&&
  a->dir_sectors==b->dir_sectors&&a->inode_sectors==b->inode_sectors&&a->data_sectors==b->data_sectors&&a->data_start==b->data_start;
}
static bool disk_source_live(const struct sc133_disk_ticket *t){
 return t&&t->service&&t->service->active&&t->block&&t->service->block==t->block&&
  disk_layout_same(&t->layout,&t->service->layout)&&t->map_bytes&&t->map_bytes<=sizeof t->map;
}
static bool disk_source_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const struct sc133_disk_ticket *t=ctx;struct sfs64_map m;
 if(!disk_source_live(t)||at>t->source.bytes||n>t->source.bytes-at||(!p&&n)||
    !sfs64_map_decode(t->map,t->map_bytes,t->layout.data_sectors,t->layout.data_start,&m)||
    m.file.id!=t->source.entry.target||m.file.revision!=t->source.revision||m.file.bytes!=t->source.bytes)return false;
 size_t done=0;while(done<n){struct sfs_extent64 e;uint64_t local;size_t take,got;
  if(!sfs64_map_chunk(&m,at+done,n-done,&e,&local,&take)||
     sfs64_read_window(t->block,t->layout.owner,t->layout.data,e,local,p+done,take,&got)!=BS_OK||got!=take)return false;
  done+=take;
 }
 return true;
}
void sc133_cancel_disk_install(struct sc133_disk_ticket *t){
 if(t){volatile uint8_t *p=(volatile uint8_t *)t;for(size_t i=0;i<sizeof *t;i++)p[i]=0;}
}
struct disk_check {uint64_t seen,total;bool (*cancel)(void *);void *authority;};
static bool disk_check_chunk(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct disk_check *c=ctx;(void)p;
 if(at!=c->seen||at>c->total||n>c->total-at||(c->cancel&&c->cancel(c->authority)))return false;
 c->seen+=n;return true;
}
static enum po64_status capture_disk(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,bool (*cancel)(void *),void *authority,struct sc133_disk_ticket *t){
 if(!t||!cursor||!row||row->entry.kind!=SD64_FILE||!row->revision||
    row->bytes<SC133_HEADER||!sd64_key_valid(&row->entry.key)||po134_stage_name(&row->entry.key))return PO64_INVALID;
 if(t->service||t->review.pending||cursor->active||cursor->busy)return PO64_BUSY;
 struct nas133_binding actor,now;if(!bound(fs,u,&actor))return PO64_DENIED;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 struct po64_snapshot snapshot;enum po64_status rc=po64_snapshot(fs,&snapshot);if(rc!=PO64_OK)return rc;
 struct po64_row exact;rc=po159_lookup(fs,snapshot,&row->entry.key,&exact);
 if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
 if(exact.entry.kind!=SD64_FILE||exact.entry.target!=row->entry.target||exact.revision!=row->revision||exact.bytes!=row->bytes)return PO64_STALE;
 uint64_t token=0;rc=po64_grant(fs,406,&exact.entry.key,exact.entry.target,exact.revision,&token);
 if(rc!=PO64_OK)return rc;
 rc=po96_begin(fs,406,token,cursor);
 if(rc==PO64_OK){
  struct sfs64_map map;
  if(cursor->map_bytes>sizeof t->map||!sfs64_map_decode(cursor->manifest,cursor->map_bytes,cursor->layout.data_sectors,cursor->layout.data_start,&map)||
     map.file.id!=exact.entry.target||map.file.revision!=exact.revision||map.file.bytes!=exact.bytes)rc=PO64_CORRUPT;
  else{
   t->source=exact;t->service=fs;t->block=cursor->block;t->layout=cursor->layout;t->map_bytes=cursor->map_bytes;
   for(size_t i=0;i<t->map_bytes;i++)t->map[i]=cursor->manifest[i];
   struct disk_check c={0,exact.bytes,cancel,authority};bool done=false;
   while(rc==PO64_OK&&!done)rc=po96_step(fs,cursor,disk_check_chunk,&c,&done);
   if(rc==PO64_OK&&c.seen!=exact.bytes)rc=PO64_CORRUPT;
  }
  if(cursor->active){enum po64_status stopped=po96_cancel(fs,cursor);if(stopped!=PO64_CANCELLED)rc=PO64_UNCERTAIN;}
 }
 if(fs->active){enum po64_status revoked=po64_revoke(fs,406,token);if(revoked!=PO64_OK)rc=revoked;}
 if(rc==PO64_OK&&(!bound(fs,u,&now)||!same(actor,now)||!po64_snapshot_available(fs,snapshot)||!disk_source_live(t)))rc=PO64_STALE;
 if(rc!=PO64_OK)sc133_cancel_disk_install(t);
 return rc;
}
static enum po64_status prepare_disk(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,const uint8_t pk[32],uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 struct sc133_package_list *out,bool (*cancel)(void *),void *authority,struct sc133_disk_ticket *t,bool portable){
 if((!pk&&!portable)||!scratch||!cap||!rows||!slots||!out)return PO64_INVALID;
 enum po64_status rc=capture_disk(fs,u,row,cursor,cancel,authority,t);
 if(rc!=PO64_OK)return rc;
 uint8_t candidate[32];
 if(portable){enum sc133_status v=sc133_candidate_key(disk_source_read,t,t->source.bytes,candidate);
  if(v!=SC133_OK)rc=v==SC133_IO?PO64_IO:v==SC133_AUTH?PO64_DENIED:PO64_INVALID;else pk=candidate;}
 if(rc==PO64_OK)rc=sc133_prepare_install(fs,u,disk_source_read,t,t->source.bytes,pk,scratch,cap,rows,slots,out,cancel,authority,&t->review);
 if(rc!=PO64_OK)sc133_cancel_disk_install(t);
 return rc;
}
enum po64_status sc133_prepare_disk_install(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,const uint8_t pk[32],uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 struct sc133_package_list *out,bool (*cancel)(void *),void *authority,struct sc133_disk_ticket *t){
 return prepare_disk(fs,u,row,cursor,pk,scratch,cap,rows,slots,out,cancel,authority,t,false);
}
enum po64_status sc133_prepare_portable_disk_install(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,uint8_t *scratch,size_t cap,struct sc133_package_review *rows,size_t slots,
 struct sc133_package_list *out,bool (*cancel)(void *),void *authority,struct sc133_disk_ticket *t){
 return prepare_disk(fs,u,row,cursor,0,scratch,cap,rows,slots,out,cancel,authority,t,true);
}
enum po64_status sc133_commit_disk_install(struct po64_service *fs,const struct usr_runtime *u,struct sc133_disk_ticket *t,
 uint8_t *scratch,size_t cap,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->review.pending||!t->service)return PO64_STALE;
 enum po64_status rc=PO64_STALE;
 /* The existing one-shot gate revalidates the mount/sequence and actor. */
 if(t->service==fs&&disk_source_live(t))rc=sc133_commit_install(fs,u,&t->review,disk_source_read,t,scratch,cap,consent,cancel,authority);
 sc133_cancel_disk_install(t);return rc;
}

/* An authenticated sizing pass before allocating the review workspace. The
 * original disk map is supervisor-only, and the second package review must
 * match that exact manifest. No authority is gained from a header count. */
static void managed_release(struct nas133_job_memory m,void *p,size_t n){
 if(p){volatile uint8_t *v=p;for(size_t i=0;i<n;i++)v[i]=0;m.release(m.ctx,p,n);}
}
void sc133_cancel_managed_install(struct sc133_managed_install *t){
 if(!t)return;
 managed_release(t->memory,t->rows,t->row_bytes);
 managed_release(t->memory,t->records,t->record_bytes);
 managed_release(t->memory,t->names,t->name_bytes);
 sc133_cancel_disk_install(&t->disk);*t=(struct sc133_managed_install){0};
}
static bool equal_manifest(const struct sc133_manifest *a,const struct sc133_manifest *b){
 if(a->records!=b->records||a->bytes!=b->bytes||a->format!=b->format)return false;
 unsigned diff=0;for(size_t i=0;i<64;i++)diff|=a->digest[i]^b->digest[i];return !diff;
}
struct managed_read {struct sc133_disk_ticket *disk;bool (*cancel)(void *);void *authority;bool stopped;};
static bool managed_read_check(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct managed_read *r=ctx;
 if(r->cancel&&r->cancel(r->authority)){r->stopped=true;return false;}
 return disk_source_read(r->disk,at,p,n);
}
enum po64_status sc133_prepare_managed_install(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,struct nas133_job_memory memory,bool (*cancel)(void *),void *authority,struct sc133_managed_install *t){
 if(!t||!memory.allocate||!memory.release)return PO64_INVALID;
 if(t->rows||t->disk.service||t->memory.allocate)return PO64_BUSY;
 struct nas133_binding actor,now;struct po64_snapshot snapshot;
 if(!bound(fs,u,&actor))return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,&snapshot);if(rc!=PO64_OK)return rc;
 rc=capture_disk(fs,u,row,cursor,cancel,authority,&t->disk);if(rc!=PO64_OK)return rc;
 t->memory=memory;
 struct managed_read reader={&t->disk,cancel,authority,false};uint8_t key[32];
 enum sc133_status v=sc133_candidate_key(managed_read_check,&reader,t->disk.source.bytes,key);
 if(v==SC133_OK)v=sc133_inspect(managed_read_check,&reader,t->disk.source.bytes,key,&t->shape);
 if(v!=SC133_OK){rc=reader.stopped?PO64_CANCELLED:v==SC133_IO?PO64_IO:v==SC133_AUTH?PO64_DENIED:PO64_INVALID;goto failed;}
 if(!t->shape.packages||t->shape.packages>SIZE_MAX/sizeof *t->rows||!styleos_package_size_valid(t->shape.package_max)){rc=PO64_INVALID;goto failed;}
 if(!bound(fs,u,&now)||!same(actor,now)||!po64_snapshot_available(fs,snapshot)){rc=PO64_STALE;goto failed;}
 t->row_bytes=(size_t)t->shape.packages*sizeof *t->rows;t->scratch_bytes=(size_t)t->shape.package_max;
 t->rows=memory.allocate(memory.ctx,t->row_bytes);if(!t->rows){rc=PO64_FULL;goto failed;}
 uint8_t *scratch=memory.allocate(memory.ctx,t->scratch_bytes);if(!scratch){rc=PO64_FULL;goto failed;}
 rc=sc133_prepare_install(fs,u,disk_source_read,&t->disk,t->disk.source.bytes,key,scratch,t->scratch_bytes,t->rows,(size_t)t->shape.packages,&t->list,cancel,authority,&t->disk.review);
 managed_release(memory,scratch,t->scratch_bytes);
 if(rc!=PO64_OK)goto failed;
 if(!equal_manifest(&t->shape.manifest,&t->list.manifest)||t->list.count!=t->shape.packages||
    !same(actor,t->disk.review.actor)||!po64_snapshot_available(fs,snapshot)){rc=PO64_STALE;goto failed;}
 if(t->shape.manifest.records>SIZE_MAX/sizeof *t->records||t->shape.paths>SIZE_MAX||!t->shape.paths){rc=PO64_FULL;goto failed;}
 t->record_bytes=(size_t)t->shape.manifest.records*sizeof *t->records;t->name_bytes=(size_t)t->shape.paths;
 t->records=memory.allocate(memory.ctx,t->record_bytes);if(!t->records){rc=PO64_FULL;goto failed;}
 t->names=memory.allocate(memory.ctx,t->name_bytes);if(!t->names){rc=PO64_FULL;goto failed;}
 v=sc133_inventory(managed_read_check,&reader,t->disk.source.bytes,key,&t->shape,t->records,(size_t)t->shape.manifest.records,t->names,t->name_bytes);
 if(v!=SC133_OK){rc=reader.stopped?PO64_CANCELLED:v==SC133_IO?PO64_IO:v==SC133_AUTH?PO64_DENIED:PO64_INVALID;goto failed;}
 if(!sc133_managed_live(fs,u,t)){rc=PO64_STALE;goto failed;}
 return PO64_OK;
failed:
 sc133_cancel_managed_install(t);return rc;
}
bool sc133_managed_live(struct po64_service *fs,const struct usr_runtime *u,const struct sc133_managed_install *t){
 struct nas133_binding now;
 return t&&t->rows&&t->records&&t->names&&t->disk.review.pending&&t->disk.service==fs&&disk_source_live(&t->disk)&&
  bound(fs,u,&now)&&same(now,t->disk.review.actor)&&po64_snapshot_available(fs,t->disk.review.snapshot);
}
enum po64_status sc133_commit_managed_install(struct po64_service *fs,const struct usr_runtime *u,struct sc133_managed_install *t,
 bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->rows||!t->disk.review.pending)return PO64_STALE;
 enum po64_status rc=PO64_DENIED;
 if(consent){
  if(!sc133_managed_live(fs,u,t))rc=PO64_STALE;
  else{
   uint8_t *scratch=t->memory.allocate(t->memory.ctx,t->scratch_bytes);
   rc=PO64_FULL;
   if(scratch){rc=sc133_commit_disk_install(fs,u,&t->disk,scratch,t->scratch_bytes,true,cancel,authority);managed_release(t->memory,scratch,t->scratch_bytes);}
  }
 }
 sc133_cancel_managed_install(t);return rc;
}

/* Workspace review shares the ordinary-file map and allocation lifecycle.
 * No callbacks enter the protected catalog or modify storage. */
void sp133_pi_cancel(struct sp133_pi_review *t){
 if(!t)return;
 struct nas133_job_memory m=t->memory;
 managed_release(m,t->buffers.manifest,t->buffers.manifest_bytes);
 managed_release(m,t->buffers.packages,t->buffers.package_count*sizeof *t->buffers.packages);
 managed_release(m,t->buffers.data,t->buffers.data_count*sizeof *t->buffers.data);
 managed_release(m,t->buffers.windows,t->buffers.window_count*sizeof *t->buffers.windows);
 managed_release(m,t->packages,t->buffers.package_count*sizeof *t->packages);
 managed_release(m,t->targets,t->buffers.data_count*sizeof *t->targets);
 sc133_cancel_disk_install(&t->disk);*t=(struct sp133_pi_review){0};
}
bool sp133_pi_live(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_pi_review *t){
 struct nas133_binding now;
 return t&&t->pending&&t->disk.service==fs&&disk_source_live(&t->disk)&&
    bound(fs,u,&now)&&same(now,t->actor)&&po64_snapshot_available(fs,t->snapshot);
}
static enum po64_status pi_targets(struct po64_service *fs,struct sp133_pi_review *t,
 bool (*cancel)(void *),void *authority){
 const struct sp133_pm_group *g=&t->decoded.group;
 for(size_t i=0;i<g->data_count;i++){
  if(cancel&&cancel(authority))return PO64_CANCELLED;
  const struct sp133_pm_data *d=&g->data[i];struct sp133_pi_target target={0};
  if(d->owner){target.kind=SP133_PI_PROTECTED_PENDING;t->targets[i]=target;continue;}
  uint64_t parent=t->actor.profile;
  if(d->parent){
   const struct sp133_pi_target *p=&t->targets[d->parent-1];
   if(p->kind!=SP133_PI_EXISTING){
    target.kind=p->kind==SP133_PI_NEW?SP133_PI_NEW:SP133_PI_BLOCKED;t->targets[i]=target;continue;
   }
   if(p->existing.entry.kind!=SD64_DIRECTORY){target.kind=SP133_PI_BLOCKED;t->targets[i]=target;continue;}
   parent=p->existing.entry.target;
  }
  struct sd64_key k={.parent=parent,.length=d->name_bytes};
  for(size_t j=0;j<d->name_bytes;j++)k.name[j]=d->name[j];
  enum po64_status rc=po159_lookup(fs,t->snapshot,&k,&target.existing);
  if(rc==PO64_END)target.kind=SP133_PI_NEW;
  else if(rc==PO64_OK)target.kind=target.existing.entry.kind==d->kind?SP133_PI_EXISTING:SP133_PI_BLOCKED;
  else return rc;
  t->targets[i]=target;
 }
 return PO64_OK;
}
enum po64_status sp133_pi_prepare(struct po64_service *fs,const struct usr_runtime *u,
 const struct po64_row *row,struct pp96_reader *cursor,struct nas133_job_memory memory,
 sp133_pm_provider provider,void *provider_ctx,bool (*cancel)(void *),void *authority,struct sp133_pi_review *t){
 if(!t||!memory.allocate||!memory.release)return PO64_INVALID;
 if(t->pending||t->disk.service||t->memory.allocate)return PO64_BUSY;
 if(!bound(fs,u,&t->actor))return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,&t->snapshot);if(rc!=PO64_OK)return rc;
 rc=capture_disk(fs,u,row,cursor,cancel,authority,&t->disk);
 if(rc!=PO64_OK){sp133_pi_cancel(t);return rc;}
 t->memory=memory;
 struct managed_read reader={&t->disk,cancel,authority,false};
 enum sc133_status v=sc133_workspace_candidate_key(managed_read_check,&reader,t->disk.source.bytes,t->key);
 rc=sp133_pw_status(v);if(rc!=PO64_OK)goto fail_workspace;
 rc=sp133_pw_inspect(managed_read_check,&reader,t->disk.source.bytes,t->key,&t->shape);
 if(rc!=PO64_OK)goto fail_workspace;
 if(t->shape.packages>SIZE_MAX/sizeof *t->packages||t->shape.data>SIZE_MAX/sizeof *t->targets){rc=PO64_FULL;goto fail_workspace;}
 struct sp133_pw_buffers *b=&t->buffers;
 b->manifest_bytes=(size_t)t->shape.envelope.manifest_bytes;b->package_count=t->shape.packages;
 b->data_count=t->shape.data;b->window_count=t->shape.windows;
 rc=PO64_FULL;
 b->manifest=memory.allocate(memory.ctx,b->manifest_bytes);if(!b->manifest)goto fail_workspace;
 b->windows=memory.allocate(memory.ctx,b->window_count*sizeof *b->windows);if(!b->windows)goto fail_workspace;
 if(b->package_count){
  b->packages=memory.allocate(memory.ctx,b->package_count*sizeof *b->packages);if(!b->packages)goto fail_workspace;
  t->packages=memory.allocate(memory.ctx,b->package_count*sizeof *t->packages);if(!t->packages)goto fail_workspace;
 }
 if(b->data_count){
  b->data=memory.allocate(memory.ctx,b->data_count*sizeof *b->data);if(!b->data)goto fail_workspace;
  t->targets=memory.allocate(memory.ctx,b->data_count*sizeof *t->targets);if(!t->targets)goto fail_workspace;
 }
 rc=sp133_pw_review(managed_read_check,&reader,t->disk.source.bytes,t->key,&t->shape,b,provider,provider_ctx,&t->decoded);
 if(rc!=PO64_OK)goto fail_workspace;
 /* Review actual executable package format with the existing normal .tea
  * reviewer, not just digest or filename. Only one package in scratch. */
 size_t max=0;for(size_t i=0;i<b->package_count;i++)if(b->packages[i].bytes>max)max=(size_t)b->packages[i].bytes;
 if(max){
  uint8_t *scratch=memory.allocate(memory.ctx,max);if(!scratch){rc=PO64_FULL;goto fail_workspace;}
  uint64_t at=SC133_HEADER+t->shape.envelope.manifest_bytes;
  for(size_t i=0;i<b->package_count;i++){
   size_t n=(size_t)b->packages[i].bytes;
   for(size_t pos=0;pos<n;){
    size_t take=n-pos>1024?1024:n-pos;
    if(!managed_read_check(&reader,at+pos,scratch+pos,take)){rc=PO64_IO;break;}
    pos+=take;
   }
   if(rc!=PO64_OK)break;
   struct sp133_pi_package p={.offset=at};
   if(nta133_review_package(scratch,n,&p.tea)!=NTA133_OK||
      sp133_pm_cmp(p.tea.package_sha,32,b->packages[i].digest,32)){rc=PO64_DENIED;break;}
   t->packages[i]=p;at+=n;
  }
  managed_release(memory,scratch,max);
  if(rc!=PO64_OK)goto fail_workspace;
 }
 rc=pi_targets(fs,t,cancel,authority);if(rc!=PO64_OK)goto fail_workspace;
 if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail_workspace;}
 t->pending=true;
 if(!sp133_pi_live(fs,u,t)){rc=PO64_STALE;goto fail_workspace;}
 return PO64_OK;
fail_workspace:
 if(reader.stopped)rc=PO64_CANCELLED;
 sp133_pi_cancel(t);return rc;
}

/* Protected destination review only. Missing roots and absent packages
 * are distinguished from inaccessible providers. Existing settings are
 * conflicts even when their lengths agree; no automatic overwrite. */
struct pi_destination {struct sp133_pi_review *ticket;uint8_t *scratch,*path;size_t cap,path_cap;
 bool (*cancel)(void *);void *authority;};
static bool pi_destination_stopped(const struct pi_destination *q){
 return q->cancel&&q->cancel(q->authority);
}
static enum po64_status pi_destination_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *binding,struct po64_snapshot s,void *ctx){
 struct pi_destination *q=ctx;struct sp133_pi_review *t=q->ticket;
 const struct sp133_pm_group *g=&t->decoded.group;
 struct sp133_pc_actor a={.binding=binding};
 enum po64_status rc=ac132_scan(fs,s,sp133_pc_visit,&a);if(rc!=PO64_OK)return rc;
 if(!a.found)return PO64_DENIED;
 for(size_t i=0;i<g->package_count;i++){
  if(pi_destination_stopped(q))return PO64_CANCELLED;
  const struct sp133_pm_package *p=&g->packages[i];
  rc=nac133_package_absent(fs,&a.identity,p->digest);
  if(rc==PO64_OK){t->packages[i].installed=SP133_PI_PACKAGE_MISSING;continue;}
  if(rc!=PO64_DENIED)return rc;
  struct nta133_review actual;size_t bytes=0;
  rc=nac133_load(fs,&a.identity,p->digest,q->scratch,(size_t)p->bytes,&actual,&bytes);
  sp133_pc_wipe(q->scratch,(size_t)p->bytes);
  if(rc!=PO64_OK)return rc;
  if(bytes!=p->bytes||sp133_pm_cmp(actual.package_sha,32,p->digest,32))return PO64_STALE;
  t->packages[i].installed=SP133_PI_PACKAGE_EXACT;
 }
 for(size_t i=0;i<g->data_count;i++){
  if(pi_destination_stopped(q))return PO64_CANCELLED;
  const struct sp133_pm_data *d=&g->data[i];if(!d->owner)continue;
  struct sp133_pi_target target={0};
  if(t->packages[d->owner-1].installed==SP133_PI_PACKAGE_MISSING)target.kind=SP133_PI_NEW;
  else if(d->parent&&t->targets[d->parent-1].kind!=SP133_PI_EXISTING){
   target.kind=t->targets[d->parent-1].kind==SP133_PI_NEW?SP133_PI_NEW:SP133_PI_BLOCKED;
  }else{
   const uint8_t *sha=g->packages[d->owner-1].digest;
   struct sd64_key root;rc=nac133_state_destination(fs,&a.identity,sha,false,&root);
   if(rc==PO64_OK){struct po64_row r;rc=po159_lookup(fs,s,&root,&r);
    if(rc==PO64_OK&&r.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;}
   if(rc==PO64_END)target.kind=SP133_PI_NEW;
   else if(rc==PO64_DENIED)target.kind=SP133_PI_BLOCKED;
   else if(rc==PO64_OK){
    size_t n=0;rc=sp133_pc_state_path(g,i,q->path,q->path_cap,&n);if(rc!=PO64_OK)return rc;
    rc=nac133_state_export_row(fs,&a.identity,sha,(enum nac133_area)d->area,q->path,n,&target.existing);
    if(rc==PO64_END)target.kind=SP133_PI_NEW;
    else if(rc==PO64_DENIED)target.kind=SP133_PI_BLOCKED;
    else if(rc==PO64_OK)target.kind=target.existing.entry.kind==d->kind?SP133_PI_EXISTING:SP133_PI_BLOCKED;
    else return rc;
   }else return rc;
  }
  t->targets[i]=target;
 }
 struct sp133_pi_target space={0};
 rc=sp133_catalog_find(fs,u,binding,s,t->decoded.name.name,t->decoded.name.length,&space.existing);
 if(rc==PO64_END)space.kind=SP133_PI_NEW;
 else if(rc==PO64_OK)space.kind=SP133_PI_EXISTING;
 else return rc;
 t->space=space;
 return pi_destination_stopped(q)?PO64_CANCELLED:PO64_OK;
}
enum po64_status sp133_pi_review_destination(struct po64_service *fs,const struct usr_runtime *u,
 struct sp133_pi_review *t,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!sp133_pi_live(fs,u,t)){sp133_pi_cancel(t);return PO64_STALE;}
 if(t->destination_reviewed)return PO64_BUSY;
 const struct sp133_pm_group *g=&t->decoded.group;
 struct pi_destination q={.ticket=t,.cancel=cancel,.authority=authority};
 for(size_t i=0;i<g->package_count;i++)if(g->packages[i].bytes>q.cap)q.cap=(size_t)g->packages[i].bytes;
 /* Manifest includes every component, so its byte length bounds any
  * relative protected path including its separators. */
 q.path_cap=t->buffers.manifest_bytes;
 enum po64_status rc=PO64_FULL;
 if(q.cap){q.scratch=t->memory.allocate(t->memory.ctx,q.cap);if(!q.scratch)goto done_destination;}
 q.path=t->memory.allocate(t->memory.ctx,q.path_cap);if(!q.path)goto done_destination;
 if(pi_destination_stopped(&q)){rc=PO64_CANCELLED;goto done_destination;}
 struct sp133_catalog_binding binding={t->actor.account,t->actor.profile,t->actor.epoch,t->actor.session};
 uint64_t sequence=t->snapshot.sequence;
 rc=sp133_catalog_scoped_query(fs,u,&binding,sequence,pi_destination_query,&q);
 if(rc==PO64_OK){
  struct po64_snapshot fresh;struct nas133_binding now;
  if(!bound(fs,u,&now)||!same(now,t->actor)||!disk_source_live(&t->disk)||
     po64_snapshot(fs,&fresh)!=PO64_OK||fresh.sequence!=sequence)rc=PO64_STALE;
  else{t->snapshot=fresh;t->destination_reviewed=true;}
 }
 done_destination:
 managed_release(t->memory,q.scratch,q.cap);managed_release(t->memory,q.path,q.path_cap);
 if(rc!=PO64_OK)sp133_pi_cancel(t);
 return rc;
}

/* First conservative import policy. Reuse requires verified file
 * content, not just matching names. Never modify pre-existing data. */
struct pi_exact {
 struct sp133_pi_review *ticket;struct sd64_key name;
 struct sp133_capture_window *windows;struct sp133_package_id *ids;
 struct sp133_explorer_state *explorer;
 bool (*cancel)(void *);void *authority;struct po64_row published;
};
static bool pi_stop(const struct pi_exact *q){return q->cancel&&q->cancel(q->authority);}
static enum po64_status pi_exact_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct pi_exact *q=ctx;const struct sp133_pm_group *g=&q->ticket->decoded.group;
 struct po64_row row;
 enum po64_status rc=sp133_catalog_find(fs,u,b,s,q->name.name,q->name.length,&row);
 if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 for(size_t i=0;i<g->data_count;i++){
  if(pi_stop(q))return PO64_CANCELLED;
  const struct sp133_pm_data *d=&g->data[i];const struct sp133_pi_target *t=&q->ticket->targets[i];
  if(t->kind!=SP133_PI_EXISTING)continue;
  if(t->existing.entry.kind!=d->kind||t->existing.bytes!=d->bytes)return PO64_DENIED;
  if(d->kind==SD64_FILE){
   struct sp133_pc_hash hash={.total=d->bytes};crypto_sha512_init(&hash.sha);
   rc=po132_read_record(fs,s,&t->existing,sp133_pc_sink,&hash);if(rc!=PO64_OK)return rc;
   uint8_t digest[64];crypto_sha512_final(&hash.sha,digest);
   if(hash.seen!=d->bytes||sp133_pm_cmp(digest,64,d->digest,64))return PO64_DENIED;
  }
 }
 return PO64_OK;
}
struct pi_copy {
 struct sc133_disk_ticket *disk;uint64_t base,total,seen;const uint8_t *digest;
 crypto_sha512_ctx sha;struct pi_exact *q;
};
static bool pi_copy_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct pi_copy *s=ctx;
 if(pi_stop(s->q)||at!=s->seen||at>s->total||n>s->total-at||
    !disk_source_read(s->disk,s->base+at,p,n))return false;
 crypto_sha512_update(&s->sha,p,n);s->seen+=n;
 if(s->seen==s->total){uint8_t digest[64];crypto_sha512_final(&s->sha,digest);
  if(sp133_pm_cmp(digest,64,s->digest,64))return false;}
 return !pi_stop(s->q);
}
static enum po64_status pi_save_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct pi_exact *q=ctx;
 if(pi_stop(q))return PO64_CANCELLED;
 enum po64_status rc=sp133_catalog_save(fs,u,b,s,q->name.name,q->name.length,0,q->windows,
    q->ticket->decoded.group.window_count,q->cancel,q->authority);
 if(rc!=PO64_OK)return rc;
 if(po64_snapshot(fs,&s)!=PO64_OK||
    sp133_catalog_find(fs,u,b,s,q->name.name,q->name.length,&q->published)!=PO64_OK)return PO64_UNCERTAIN;
 return PO64_OK;
}
/* Stage a complete initial settings/data tree for one newly installed
 * flat package. No live tree exists at this destination. On refusal clean
 * the unpublished stage, not any existing application or user data. */
static struct sd64_key pi_key(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];k.length++;}return k;
}
static enum po64_status pi_mkdir(struct po64_service *fs,const struct sd64_key *k,struct po64_row *row){
 struct po64_snapshot s;enum po64_status rc=po64_snapshot(fs,&s);if(rc==PO64_OK)rc=po64_mkdir(fs,s,k,0);
 if(rc==PO64_OK)rc=po64_snapshot(fs,&s);
 return rc==PO64_OK?po159_lookup(fs,s,k,row):rc;
}
static enum po64_status pi_initial_state(struct po64_service *fs,const struct ac132_identity *actor,
 struct pi_exact *q,size_t owner,uint64_t data_at){
 struct sp133_pi_review *t=q->ticket;const struct sp133_pm_group *g=&t->decoded.group;
 bool needed=false;for(size_t i=0;i<g->data_count;i++)if(g->data[i].owner==owner){needed=true;break;}
 if(!needed)return PO64_END;
 const uint8_t *sha=g->packages[owner-1].digest;struct sd64_key dest;
 enum po64_status rc=nac133_state_flat_destination(fs,actor,sha,true,&dest);if(rc!=PO64_OK)return rc;
 struct po64_snapshot s;rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 struct po64_row row;rc=po159_lookup(fs,s,&dest,&row);if(rc!=PO64_END)return rc==PO64_OK?PO64_DENIED:rc;
 if(!fs->pair.id_floor||fs->pair.id_floor==UINT64_MAX)return PO64_FULL;
 uint64_t id=fs->pair.id_floor+1;struct sd64_key stage=pi_key(dest.parent,".style-copy-");stage.length=28;
 static const uint8_t hex[]="0123456789abcdef";
 for(unsigned i=0;i<16;i++)stage.name[12+i]=hex[(id>>(60-4*i))&15u];
 if(pi_stop(q))return PO64_CANCELLED;
 rc=po64_mkdir(fs,s,&stage,0);if(rc!=PO64_OK)return rc;
 struct po64_row staged={.entry={stage,id,SD64_DIRECTORY}};
 uint64_t roots[2];
 for(unsigned i=0;i<2;i++){
  struct sd64_key k=pi_key(id,i?"data":"settings");rc=pi_mkdir(fs,&k,&row);if(rc!=PO64_OK)goto fail_initial;
  roots[i]=row.entry.target;
 }
 uint64_t at=data_at;
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];uint64_t offset=at;at+=d->bytes;
  if(d->owner!=owner)continue;
  if(pi_stop(q)){rc=PO64_CANCELLED;goto fail_initial;}
  struct sd64_key k={.parent=d->parent?t->targets[d->parent-1].existing.entry.target:roots[d->area-1],.length=d->name_bytes};
  for(size_t j=0;j<d->name_bytes;j++)k.name[j]=d->name[j];
  if(d->kind==SD64_DIRECTORY)rc=pi_mkdir(fs,&k,&row);
  else{
   rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)goto fail_initial;
   struct pi_copy copy={.disk=&t->disk,.base=offset,.total=d->bytes,.digest=d->digest,.q=q};
   crypto_sha512_init(&copy.sha);
   rc=po64_create_file(fs,s,&k,d->bytes,d->bytes?pi_copy_source:0,&copy,&row);
  }
  if(rc!=PO64_OK)goto fail_initial;
  t->targets[i].existing=row;
 }
 if(pi_stop(q)){rc=PO64_CANCELLED;goto fail_initial;}
 rc=po64_snapshot(fs,&s);if(rc==PO64_OK)rc=po64_change_directory(fs,s,&staged,&dest);
 if(rc==PO64_OK)return PO64_OK;
fail_initial:
 if(rc==PO64_UNCERTAIN||rc==PO64_CORRUPT||!fs->active)return PO64_UNCERTAIN;
 if(po64_snapshot(fs,&s)!=PO64_OK||po162_remove_tree(fs,s,&staged)!=PO64_OK)return PO64_UNCERTAIN;
 return pi_stop(q)?PO64_CANCELLED:rc;
}
struct pi_install {struct pi_exact *exact;uint8_t *scratch;size_t cap;struct sp133_pi_result *result;};
static enum po64_status pi_install_query(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *binding,struct po64_snapshot s,void *ctx){
 (void)u;
 struct pi_install *r=ctx;struct pi_exact *q=r->exact;struct sp133_pi_review *t=q->ticket;
 const struct sp133_pm_group *g=&t->decoded.group;
 struct sp133_pc_actor a={.binding=binding};
 enum po64_status rc=ac132_scan(fs,s,sp133_pc_visit,&a);if(rc!=PO64_OK)return rc;if(!a.found)return PO64_DENIED;
 uint64_t at=SC133_HEADER+t->shape.envelope.manifest_bytes;
 for(size_t i=0;i<g->package_count;i++){
  const struct sp133_pm_package *p=&g->packages[i];uint64_t offset=at;at+=p->bytes;
  if(t->packages[i].installed!=SP133_PI_PACKAGE_MISSING)continue;
  if(pi_stop(q))return PO64_CANCELLED;
  size_t n=(size_t)p->bytes;
  if(n>r->cap)return PO64_FULL;
  for(size_t pos=0;pos<n;){
   size_t k=n-pos>1024?1024:n-pos;
   if(pi_stop(q))return PO64_CANCELLED;
   if(!disk_source_read(&t->disk,offset+pos,r->scratch+pos,k))return PO64_IO;
   pos+=k;
  }
  rc=nac133_install_reviewed_bytes(fs,&a.identity,p->digest,!t->packages[i].tea.signed_package,true,r->scratch,n);
  sp133_pc_wipe(r->scratch,n);
  if(rc!=PO64_OK)return rc;
  r->result->installed++;
  /* Keep the originally reviewed MISSING marker until state publication. */
 }
 for(size_t i=0;i<g->package_count;i++)if(t->packages[i].installed==SP133_PI_PACKAGE_MISSING){
  rc=pi_initial_state(fs,&a.identity,q,i+1,at);
  if(rc!=PO64_OK&&rc!=PO64_END)return rc;
  if(rc==PO64_OK){
   r->result->state_trees++;
   for(size_t j=0;j<g->data_count;j++)if(g->data[j].owner==i+1)r->result->created++;
  }
 }
 return PO64_OK;
}
static enum po64_status pi_restore_impl(struct po64_service *fs,const struct usr_runtime *u,
 struct sp133_pi_review *t,const struct sd64_key *name,sp133_pi_closure closure,sp133_pi_localize localize,void *ctx,
 bool consent,bool (*cancel)(void *),void *authority,struct sp133_pi_result *out,bool allow_new){
 if(!t||!out)return PO64_INVALID;
 *out=(struct sp133_pi_result){0};
 enum po64_status rc=PO64_DENIED;
 struct pi_exact q={.ticket=t,.cancel=cancel,.authority=authority};
 size_t count=0,package_cap=0;uint8_t *package_scratch=0;uint64_t new_sectors=0;
 if(!consent)goto done_exact;
 if(!sp133_pi_live(fs,u,t)||!t->destination_reviewed){rc=PO64_STALE;goto done_exact;}
 if(!name||!sp133_portable_component(name)||!closure){rc=PO64_INVALID;goto done_exact;}
 q.name=*name;q.name.parent=1;
 const struct sp133_pm_group *g=&t->decoded.group;
 count=g->window_count;
 if(count>SIZE_MAX/sizeof *q.windows||count>SIZE_MAX/sizeof *q.ids||count>SIZE_MAX/sizeof *q.explorer){rc=PO64_FULL;goto done_exact;}
 for(size_t i=0;i<g->package_count;i++){
  if(t->packages[i].installed==SP133_PI_PACKAGE_EXACT)continue;
  if(!allow_new||t->packages[i].installed!=SP133_PI_PACKAGE_MISSING)goto done_exact;
  uint64_t bytes=g->packages[i].bytes,sectors=bytes/512u+(bytes%512u!=0);
  if(sectors>UINT64_MAX-new_sectors){rc=PO64_FULL;goto done_exact;}new_sectors+=sectors;
  if(bytes>package_cap)package_cap=(size_t)bytes;
 }
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];enum sp133_pi_target_kind k=t->targets[i].kind;
  if(k!=SP133_PI_EXISTING&&(k!=SP133_PI_NEW||
     (d->owner&&(!allow_new||t->packages[d->owner-1].installed!=SP133_PI_PACKAGE_MISSING))))goto done_exact;
  if(k==SP133_PI_NEW&&d->kind==SD64_FILE){
   uint64_t sectors=d->bytes/512u+(d->bytes%512u!=0);
   if(sectors>UINT64_MAX-new_sectors){rc=PO64_FULL;goto done_exact;}new_sectors+=sectors;
  }
 }
 if(pi_stop(&q)){rc=PO64_CANCELLED;goto done_exact;}
 rc=closure(ctx,t);if(rc!=PO64_OK)goto done_exact;
 struct managed_read reader={&t->disk,cancel,authority,false};struct sc133_workspace_manifest envelope;
 rc=sp133_pw_status(sc133_workspace_verify(managed_read_check,&reader,t->disk.source.bytes,t->key,&envelope));
 if(reader.stopped)rc=PO64_CANCELLED;
 if(rc!=PO64_OK)goto done_exact;
 if(envelope.body_bytes!=t->shape.envelope.body_bytes||envelope.manifest_bytes!=t->shape.envelope.manifest_bytes||
    sp133_pm_cmp(envelope.digest,64,t->shape.envelope.digest,64)){rc=PO64_STALE;goto done_exact;}
 rc=PO64_FULL;
 q.windows=t->memory.allocate(t->memory.ctx,count*sizeof *q.windows);if(!q.windows)goto done_exact;
 q.ids=t->memory.allocate(t->memory.ctx,count*sizeof *q.ids);if(!q.ids)goto done_exact;
 q.explorer=t->memory.allocate(t->memory.ctx,count*sizeof *q.explorer);if(!q.explorer)goto done_exact;
 if(package_cap){package_scratch=t->memory.allocate(t->memory.ctx,package_cap);if(!package_scratch)goto done_exact;}
 for(size_t i=0;i<count;i++){
  const struct sp133_pm_window *w=&g->windows[i];
  struct sp133_capture_window v={.runtime=SP133_NATIVE,.flags=w->flags,.x=w->x,.y=w->y,.width=w->width,.height=w->height};
  if(w->kind==SP133_PM_EXPLORER){v.identity=(const uint8_t *)"org.styleos.explorer";v.identity_bytes=20;v.schema=1;
   v.state=q.explorer[i].bytes;v.state_bytes=sizeof q.explorer[i].bytes;}
  else{
   const struct sp133_pm_package *p=&g->packages[w->package-1];struct nas133_entry e={.actor=t->actor,.bytes=p->bytes};
   for(unsigned j=0;j<32;j++)e.sha[j]=p->digest[j];
   if(!localize||!sp133_package_encode(&e,&q.ids[i])){rc=PO64_DENIED;goto done_exact;}
   v.identity=q.ids[i].bytes;v.identity_bytes=sizeof q.ids[i].bytes;
   rc=localize(ctx,g,p,w,&v.schema,&v.state,&v.state_bytes);if(rc!=PO64_OK)goto done_exact;
   if(!v.schema||(v.state_bytes&&!v.state)){rc=PO64_INVALID;goto done_exact;}
  }
  q.windows[i]=v;
 }
 struct sp133_catalog_binding b={t->actor.account,t->actor.profile,t->actor.epoch,t->actor.session};
 uint64_t sequence=t->snapshot.sequence;
 rc=sp133_catalog_scoped_query(fs,u,&b,sequence,pi_exact_query,&q);if(rc!=PO64_OK)goto done_exact;
 struct po64_snapshot s;struct nas133_binding now;
 if(!bound(fs,u,&now)||!same(now,t->actor)||po64_snapshot(fs,&s)!=PO64_OK||s.sequence!=sequence){rc=PO64_STALE;goto done_exact;}
 struct sfs64_space space;rc=po116_space(fs,s,0,&space);if(rc!=PO64_OK)goto done_exact;
 /* Lower bound only; metadata/COW allocation can still fail per operation. */
 if(new_sectors>space.free_sectors){rc=PO64_FULL;goto done_exact;}
 if(package_cap){
  struct pi_install install={&q,package_scratch,package_cap,out};
  rc=sp133_catalog_scoped_query(fs,u,&b,s.sequence,pi_install_query,&install);if(rc!=PO64_OK)goto done_exact;
  if(!bound(fs,u,&now)||!same(now,t->actor)||po64_snapshot(fs,&s)!=PO64_OK){rc=PO64_STALE;goto done_exact;}
 }
 uint64_t at=SC133_HEADER+envelope.manifest_bytes;
 for(size_t i=0;i<g->package_count;i++)at+=g->packages[i].bytes;
 for(size_t i=0;i<g->data_count;i++){
  const struct sp133_pm_data *d=&g->data[i];struct sp133_pi_target *target=&t->targets[i];
  if(pi_stop(&q)){rc=PO64_CANCELLED;goto done_exact;}
  if(target->kind==SP133_PI_EXISTING){out->reused++;at+=d->bytes;continue;}
  if(d->owner){at+=d->bytes;continue;}
  struct sd64_key k={.parent=d->parent?t->targets[d->parent-1].existing.entry.target:b.profile,.length=d->name_bytes};
  for(size_t j=0;j<d->name_bytes;j++)k.name[j]=d->name[j];
  if(d->kind==SD64_DIRECTORY){
   rc=po64_mkdir(fs,s,&k,0);
   if(rc==PO64_OK){out->created++;rc=po64_snapshot(fs,&s);if(rc==PO64_OK)rc=po159_lookup(fs,s,&k,&target->existing);}
  }else{
   struct pi_copy copy={.disk=&t->disk,.base=at,.total=d->bytes,.digest=d->digest,.q=&q};
   crypto_sha512_init(&copy.sha);
   rc=po64_create_file(fs,s,&k,d->bytes,d->bytes?pi_copy_source:0,&copy,&target->existing);
   if(rc==PO64_OK){out->created++;rc=po64_snapshot(fs,&s);}
  }
  if(rc!=PO64_OK){if(rc==PO64_IO&&pi_stop(&q))rc=PO64_CANCELLED;goto done_exact;}
  target->kind=SP133_PI_EXISTING;at+=d->bytes;
 }
 for(size_t i=0;i<count;i++)if(g->windows[i].kind==SP133_PM_EXPLORER){
  rc=sp133_explorer_portable_resolve(fs,s,g->windows[i].state,g->windows[i].state_bytes,&q.explorer[i]);
  if(rc!=PO64_OK)goto done_exact;
 }
 rc=sp133_catalog_scoped_query(fs,u,&b,s.sequence,pi_save_query,&q);
 if(rc==PO64_OK){out->space=q.published;out->published=true;}
 done_exact:
 managed_release(t->memory,package_scratch,package_cap);
 managed_release(t->memory,q.windows,count*sizeof *q.windows);
 managed_release(t->memory,q.ids,count*sizeof *q.ids);
 managed_release(t->memory,q.explorer,count*sizeof *q.explorer);
 sp133_pi_cancel(t);return rc;
}

enum po64_status sp133_pi_restore_exact(struct po64_service *fs,const struct usr_runtime *u,
 struct sp133_pi_review *t,const struct sd64_key *name,sp133_pi_closure closure,sp133_pi_localize localize,void *ctx,
 bool consent,bool (*cancel)(void *),void *authority,struct sp133_pi_result *out){
 return pi_restore_impl(fs,u,t,name,closure,localize,ctx,consent,cancel,authority,out,false);
}
enum po64_status sp133_pi_restore_new(struct po64_service *fs,const struct usr_runtime *u,
 struct sp133_pi_review *t,const struct sd64_key *name,sp133_pi_closure closure,sp133_pi_localize localize,void *ctx,
 bool consent,bool (*cancel)(void *),void *authority,struct sp133_pi_result *out){
 return pi_restore_impl(fs,u,t,name,closure,localize,ctx,consent,cancel,authority,out,true);
}

/* Exact state-only review, no disk writes or data-sized allocation. */
struct state_reader {sc133_read read;void *source;struct guard guard;bool stopped;};
static bool read_state(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct state_reader *r=ctx;
 if(cancelled(&r->guard)){r->stopped=true;return false;}
 return r->read(r->source,at,p,n);
}
void sc133_cancel_state_flat(struct sc133_state_ticket *t){
 if(!t)return;
 managed_release(t->memory,t->records,t->record_bytes);
 managed_release(t->memory,t->names,t->name_bytes);
 *t=(struct sc133_state_ticket){0};
}
bool sc133_state_flat_live(struct po64_service *fs,const struct usr_runtime *u,const struct sc133_state_ticket *t){
 struct nas133_binding now;
 return t&&t->pending&&t->service==fs&&t->records&&t->names&&bound(fs,u,&now)&&
  same(now,t->actor)&&po64_snapshot_available(fs,t->snapshot);
}
static enum po64_status state_status(enum sc133_status rc,bool stopped){
 if(stopped||rc==SC133_CANCELLED)return PO64_CANCELLED;
 return rc==SC133_OK?PO64_OK:rc==SC133_AUTH?PO64_DENIED:rc==SC133_IO?PO64_IO:PO64_INVALID;
}
enum po64_status sc133_prepare_state_flat(struct po64_service *fs,const struct usr_runtime *u,
 const struct sc133_state_target *target,sc133_read read,void *source,uint64_t total,struct nas133_job_memory memory,
 bool (*cancel)(void *),void *authority,struct sc133_state_ticket *t){
 if(!t||(target&&(target->kind!=SC133_STATE_CATALOG||target->schema!=1)&&!sc133_is_explorer_target(target))||!read||!memory.allocate||!memory.release)return PO64_INVALID;
 if(t->pending||t->service||t->records||t->names)return PO64_BUSY;
 struct sc133_state_ticket next={.service=fs,.total=total,.memory=memory};
 if(!bound(fs,u,&next.actor))return PO64_DENIED;
 enum po64_status rc=po64_snapshot(fs,&next.snapshot);if(rc!=PO64_OK)return rc;
 struct state_reader r={read,source,{fs,u,next.actor,cancel,authority},false};
 enum sc133_status v=sc133_state_candidate_key(read_state,&r,total,next.key);
 if(v==SC133_OK)v=target?sc133_state_verify_for(read_state,&r,total,next.key,target,&next.manifest):sc133_state_verify(read_state,&r,total,next.key,&next.manifest);
 if(v!=SC133_OK)return state_status(v,r.stopped);
 /* The authenticated declaration is review information, not authority to
  * apply. The protected catalog provider independently checks installation
  * identity, schema, actor and conflicts at commit. Unknown providers fail. */
 if((next.manifest.target.kind!=SC133_STATE_CATALOG||next.manifest.target.schema!=1)&&
    !(target&&sc133_is_explorer_target(target)&&sc133_is_explorer_target(&next.manifest.target)))return PO64_DENIED;
 uint64_t count=next.manifest.manifest.records-1,paths=next.manifest.paths;
 if(!count||!paths||count>SIZE_MAX/sizeof *next.records||paths>SIZE_MAX)return PO64_FULL;
 next.record_bytes=(size_t)count*sizeof *next.records;next.name_bytes=(size_t)paths;
 next.records=memory.allocate(memory.ctx,next.record_bytes);if(!next.records){rc=PO64_FULL;goto fail;}
 next.names=memory.allocate(memory.ctx,next.name_bytes);if(!next.names){rc=PO64_FULL;goto fail;}
 v=sc133_state_inventory(read_state,&r,total,next.key,&next.manifest,next.records,(size_t)count,next.names,next.name_bytes);
 if(v!=SC133_OK){rc=state_status(v,r.stopped);goto fail;}
 next.pending=true;
 if(!sc133_state_flat_live(fs,u,&next)){rc=PO64_STALE;goto fail;}
 if(cancel&&cancel(authority)){rc=PO64_CANCELLED;goto fail;}
 *t=next;return PO64_OK;
fail:
 sc133_cancel_state_flat(&next);return rc;
}

void sc133_cancel_state_disk(struct sc133_state_disk_ticket *t){
 if(t){sc133_cancel_state_flat(&t->state);sc133_cancel_disk_install(&t->disk);}
}
bool sc133_state_disk_live(struct po64_service *fs,const struct usr_runtime *u,const struct sc133_state_disk_ticket *t){
 return t&&t->disk.service==fs&&disk_source_live(&t->disk)&&sc133_state_flat_live(fs,u,&t->state);
}
enum po64_status sc133_prepare_state_disk(struct po64_service *fs,const struct usr_runtime *u,const struct po64_row *row,
 struct pp96_reader *cursor,const struct sc133_state_target *target,struct nas133_job_memory memory,
 bool (*cancel)(void *),void *authority,struct sc133_state_disk_ticket *t){
 if(!t||!memory.allocate||!memory.release)return PO64_INVALID;
 if(t->disk.service||t->state.service||t->state.pending)return PO64_BUSY;
 enum po64_status rc=capture_disk(fs,u,row,cursor,cancel,authority,&t->disk);
 if(rc!=PO64_OK)return rc;
 rc=sc133_prepare_state_flat(fs,u,target,disk_source_read,&t->disk,t->disk.source.bytes,memory,cancel,authority,&t->state);
 if(rc==PO64_OK&&!sc133_state_disk_live(fs,u,t))rc=PO64_STALE;
 if(rc!=PO64_OK)sc133_cancel_state_disk(t);
 return rc;
}
enum po64_status sc133_commit_state_disk_policy(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_disk_ticket *t,
 enum sc133_state_policy policy,bool consent,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->state.pending)return PO64_STALE;
 enum po64_status rc=PO64_STALE;
 if(sc133_state_disk_live(fs,u,t))rc=sc133_commit_state_flat_policy(fs,u,&t->state,disk_source_read,&t->disk,policy,consent,cancel,authority);
 sc133_cancel_state_disk(t);return rc;
}
enum po64_status sc133_commit_state_disk(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_disk_ticket *t,
 bool consent,bool (*cancel)(void *),void *authority){
 return sc133_commit_state_disk_policy(fs,u,t,SC133_STATE_EXACT,consent,cancel,authority);
}

/* Built-in identity is a stable system-issued namespace label, not a local
 * package hash, user ID, filename or publisher trust assertion. */
const struct sc133_state_target sc133_explorer_target={SC133_STATE_BUILTIN,1,"org.styleos.explorer"};
bool sc133_is_explorer_target(const struct sc133_state_target *t){
 if(!t||t->kind!=SC133_STATE_BUILTIN||t->schema!=1)return false;
 unsigned diff=0;for(unsigned i=0;i<32;i++)diff|=t->identity[i]^sc133_explorer_target.identity[i];return !diff;
}
static const uint8_t explorer_prefs_name[]="appearance.flags";
static bool explorer_describe(void *ctx,uint64_t i,struct sc133_entry *e){
 (void)ctx;if(i)return false;
 *e=(struct sc133_entry){SC133_SETTINGS,0,explorer_prefs_name,sizeof explorer_prefs_name-1,4};return true;
}
static bool explorer_stream(void *ctx,uint64_t i,sc133_sink sink,void *out){return !i&&sink(out,0,ctx,4);}
enum po64_status sc133_export_explorer_preferences(struct po64_service *fs,const struct usr_runtime *u,struct po64_snapshot at,
 struct nas133_job_memory memory,const struct sc133_export_ops *stage,const uint8_t key[32],struct sc133_state_manifest *out){
 if(!memory.allocate||!memory.release||!stage||!key||!out)return PO64_INVALID;
 struct nas133_binding actor,now;if(!bound(fs,u,&actor))return PO64_DENIED;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 if(stage->cancelled&&stage->cancelled(stage->authority))return PO64_CANCELLED;
 uint8_t *scratch=memory.allocate(memory.ctx,EX153_STATE_BYTES);if(!scratch)return PO64_FULL;
 uint32_t flags;bool present;enum po64_status rc=ex153_portable_preferences(fs,at,scratch,&flags,&present);
 managed_release(memory,scratch,EX153_STATE_BYTES);if(rc!=PO64_OK)return rc;
 uint8_t data[4]={(uint8_t)flags,0,0,0};struct sc133_export_ops ops=*stage;
 ops.source=data;ops.describe=explorer_describe;ops.data=0;
 struct sc133_state_manifest result;
 enum sc133_status v=sc133_state_export_stream(&ops,explorer_stream,1,&sc133_explorer_target,key,&result);
 if(v!=SC133_OK)return state_status(v,false);
 if(!bound(fs,u,&now)||!same(actor,now)||!po64_snapshot_available(fs,at))return PO64_STALE;
 *out=result;return PO64_OK;
}
struct explorer_apply {struct guard guard;struct po64_snapshot snapshot;enum sc133_state_policy policy;
 uint8_t *scratch,bytes[4];size_t seen;enum po64_status result;struct sc133_explorer_preview *preview;};
static bool explorer_apply_begin(void *ctx,const struct sc133_state_target *target){(void)ctx;return sc133_is_explorer_target(target);}
static bool explorer_apply_record(void *ctx,uint64_t i,const struct sc133_entry *e){
 (void)ctx;if(i||e->kind!=SC133_SETTINGS||e->flags||e->data_bytes!=4||e->name_bytes!=sizeof explorer_prefs_name-1)return false;
 for(size_t j=0;j<e->name_bytes;j++)if(e->name[j]!=explorer_prefs_name[j])return false;
 return true;
}
static bool explorer_apply_write(void *ctx,uint64_t i,uint64_t at,const uint8_t *p,size_t n){
 struct explorer_apply *a=ctx;if(i||at!=a->seen||at>4||n>4-at)return false;
 for(size_t j=0;j<n;j++)a->bytes[at+j]=p[j];
 a->seen+=n;return true;
}
static bool explorer_apply_cancel(void *ctx){struct explorer_apply *a=ctx;return cancelled(&a->guard);}
static enum sc133_status explorer_apply_publish(void *ctx){
 struct explorer_apply *a=ctx;
 if(a->seen!=4||a->bytes[0]>3||a->bytes[1]||a->bytes[2]||a->bytes[3]){a->result=PO64_INVALID;return SC133_INVALID;}
 if(explorer_apply_cancel(a)){a->result=PO64_CANCELLED;return SC133_CANCELLED;}
 if(a->preview){
  struct sc133_explorer_preview next={.incoming=a->bytes[0]};
  a->result=ex153_portable_preferences(a->guard.fs,a->snapshot,a->scratch,&next.current,&next.present);
  if(a->result==PO64_OK)*a->preview=next;
 }else a->result=ex153_apply_preferences(a->guard.fs,a->snapshot,a->scratch,a->bytes[0],a->policy==SC133_STATE_REPLACE_SELECTED,true);
 return a->result==PO64_OK?SC133_OK:SC133_IO;
}
static void explorer_apply_discard(void *ctx){struct explorer_apply *a=ctx;for(unsigned i=0;i<4;i++)a->bytes[i]=0;a->seen=0;}
bool sc133_explorer_deferred_live(struct po64_service *fs,const struct usr_runtime *u,const struct sc133_explorer_deferred *d){
 struct nas133_binding now;return d&&d->pending&&bound(fs,u,&now)&&same(now,d->actor);
}
enum po64_status sc133_defer_explorer_state(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_disk_ticket *t,struct sc133_explorer_deferred *d){
 if(!d||!t)return PO64_INVALID;
 if(d->pending)return PO64_BUSY;
 if(!sc133_state_disk_live(fs,u,t)||!sc133_is_explorer_target(&t->state.manifest.target))return PO64_STALE;
 *d=(struct sc133_explorer_deferred){.actor=t->state.actor,.source=t->disk.source,.pending=true};
 for(unsigned i=0;i<64;i++)d->digest[i]=t->state.manifest.manifest.digest[i];
 for(unsigned i=0;i<32;i++)d->key[i]=t->state.key[i];
 sc133_cancel_state_disk(t);return PO64_OK;
}
enum po64_status sc133_resume_explorer_state(struct po64_service *fs,const struct usr_runtime *u,struct sc133_explorer_deferred *d,struct pp96_reader *cursor,struct nas133_job_memory memory,bool closed,struct sc133_state_disk_ticket *t){
 if(!d||!t||!cursor)return PO64_INVALID;
 if(!sc133_explorer_deferred_live(fs,u,d)){*d=(struct sc133_explorer_deferred){0};return PO64_STALE;}
 if(!closed)return PO64_BUSY;
 enum po64_status rc=sc133_prepare_state_disk(fs,u,&d->source,cursor,&sc133_explorer_target,memory,0,0,t);
 if(rc==PO64_OK){unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=d->digest[i]^t->state.manifest.manifest.digest[i];
  for(unsigned i=0;i<32;i++)diff|=d->key[i]^t->state.key[i];
  if(diff){sc133_cancel_state_disk(t);rc=PO64_STALE;}}
 *d=(struct sc133_explorer_deferred){0};return rc;
}
enum po64_status sc133_preview_explorer_state_disk(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_disk_ticket *t,struct sc133_explorer_preview *out){
 if(!t||!out)return PO64_INVALID;
 if(!sc133_state_disk_live(fs,u,t))return PO64_STALE;
 if(!sc133_is_explorer_target(&t->state.manifest.target)||t->state.record_bytes!=sizeof *t->state.records||
    t->state.name_bytes!=sizeof explorer_prefs_name-1||t->state.manifest.settings!=1||t->state.manifest.data)return PO64_INVALID;
 uint8_t *scratch=t->state.memory.allocate(t->state.memory.ctx,EX153_STATE_BYTES);if(!scratch)return PO64_FULL;
 struct sc133_explorer_preview next={0};
 struct explorer_apply a={.guard={fs,u,t->state.actor,0,0},.snapshot=t->state.snapshot,.scratch=scratch,.result=PO64_OK,.preview=&next};
 const struct sc133_state_apply_ops ops={&a,explorer_apply_begin,explorer_apply_record,explorer_apply_write,explorer_apply_publish,explorer_apply_discard,explorer_apply_cancel};
 enum sc133_status v=sc133_state_apply_reviewed(disk_source_read,&t->disk,t->state.total,t->state.key,
  &sc133_explorer_target,&t->state.manifest,t->state.records,1,t->state.names,t->state.name_bytes,true,&ops);
 enum po64_status rc=a.result!=PO64_OK?a.result:state_status(v,false);
 managed_release(t->state.memory,scratch,EX153_STATE_BYTES);
 if(rc==PO64_OK&&!sc133_state_disk_live(fs,u,t))rc=PO64_STALE;
 if(rc==PO64_OK)*out=next;
 return rc;
}
enum po64_status sc133_commit_explorer_state_disk(struct po64_service *fs,const struct usr_runtime *u,struct sc133_state_disk_ticket *t,
 enum sc133_state_policy policy,bool consent,bool explorer_closed,bool (*cancel)(void *),void *authority){
 if(!t)return PO64_INVALID;
 if(!t->state.pending)return PO64_STALE;
 enum po64_status rc=PO64_DENIED;
 if(!consent)goto done;
 if(!sc133_is_explorer_target(&t->state.manifest.target)||
    (policy!=SC133_STATE_EXACT&&policy!=SC133_STATE_MERGE&&policy!=SC133_STATE_REPLACE_SELECTED)){rc=PO64_INVALID;goto done;}
 if(!explorer_closed){rc=PO64_BUSY;goto done;}
 if(!sc133_state_disk_live(fs,u,t)){rc=PO64_STALE;goto done;}
 if(t->state.record_bytes!=sizeof *t->state.records||t->state.name_bytes!=sizeof explorer_prefs_name-1||
    t->state.manifest.settings!=1||t->state.manifest.data){rc=PO64_INVALID;goto done;}
 uint8_t *scratch=t->state.memory.allocate(t->state.memory.ctx,EX153_STATE_BYTES);if(!scratch){rc=PO64_FULL;goto done;}
 struct explorer_apply a={.guard={fs,u,t->state.actor,cancel,authority},.snapshot=t->state.snapshot,.policy=policy,.scratch=scratch,.result=PO64_OK};
 const struct sc133_state_apply_ops ops={&a,explorer_apply_begin,explorer_apply_record,explorer_apply_write,explorer_apply_publish,explorer_apply_discard,explorer_apply_cancel};
 t->state.pending=false;
 enum sc133_status v=sc133_state_apply_reviewed(disk_source_read,&t->disk,t->state.total,t->state.key,
  &sc133_explorer_target,&t->state.manifest,t->state.records,1,t->state.names,t->state.name_bytes,true,&ops);
 rc=a.result!=PO64_OK?a.result:state_status(v,false);
 managed_release(t->state.memory,scratch,EX153_STATE_BYTES);
done:
 sc133_cancel_state_disk(t);return rc;
}
