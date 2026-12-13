#include <styleos/style_space_catalog_133.h>
#include <styleos/accounts_132.h>
#include <styleos/style_space_create_133.h>
#include "style_space_internal_133.h"

static bool active(const struct usr_runtime *u,const struct sp133_catalog_binding *b){
 if(!u||!u->ready||!b||!b->account||!b->profile||!b->session||!b->epoch||
    u->selected_session!=b->session||u->selection_epoch!=b->epoch)return false;
 const struct usr_session *s=usr_find(u,b->session);
 return s&&s->state==USR_ACTIVE&&s->account_id==b->account;
}
enum po64_status sp133_catalog_bind(struct po64_service *fs,const struct usr_runtime *u,struct sp133_catalog_binding *out){
 if(!fs||!u||!out)return PO64_INVALID;
 if(!fs->active)return PO64_STALE;
 if(fs->busy)return PO64_BUSY;
 struct sp133_catalog_binding b={fs->namespace_account,fs->namespace_root,u->selection_epoch,fs->namespace_session};
 if(!active(u,&b))return PO64_DENIED;
 struct po64_snapshot s;enum po64_status rc=po64_snapshot(fs,&s);if(rc!=PO64_OK)return rc;
 *out=b;return PO64_OK;
}
struct account_check {const struct sp133_catalog_binding *binding;bool found;};
static bool visit(void *ctx,const struct ac132_summary *a){
 struct account_check *c=ctx;
 if(a->ready&&a->identity.account_id==c->binding->account&&a->identity.profile_id==c->binding->profile)c->found=true;
 return true;
}
static enum po64_status authorize(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot snap){
 if(!fs||!u||!b)return PO64_INVALID;
 if(!active(u,b)||fs->namespace_root||fs->namespace_account||fs->namespace_session)return PO64_DENIED;
 if(!po64_snapshot_available(fs,snap))return PO64_STALE;
 struct account_check c={b,false};enum po64_status rc=ac132_scan(fs,snap,visit,&c);
 return rc==PO64_OK&&!c.found?PO64_DENIED:rc;
}
static struct sd64_key key(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];k.length++;}return k;
}
static bool valid_name(const struct sd64_key *k){
 return sd64_key_valid(k)&&!po134_stage_name(k);
}
static enum po64_status directory(struct po64_service *fs,struct po64_snapshot *s,struct sd64_key *k,bool create,uint64_t *id){
 struct po64_row row;enum po64_status rc=po159_lookup(fs,*s,k,&row);
 if(rc==PO64_END&&create){rc=po64_mkdir(fs,*s,k,0);if(rc!=PO64_OK)return rc;
  rc=po64_snapshot(fs,s);if(rc==PO64_OK)rc=po159_lookup(fs,*s,k,&row);}
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
static enum po64_status root(struct po64_service *fs,struct po64_snapshot *s,const struct sp133_catalog_binding *b,bool create,uint64_t *out){
 uint64_t system,spaces;struct sd64_key k=key(1,"System");
 enum po64_status rc=directory(fs,s,&k,false,&system);if(rc!=PO64_OK)return rc==PO64_END?PO64_CORRUPT:rc;
 k=key(system,"Workspaces.v1");rc=directory(fs,s,&k,create,&spaces);if(rc!=PO64_OK)return rc;
 static const char hex[]="0123456789abcdef";
 k=(struct sd64_key){.parent=spaces,.length=33};k.name[16]='-';
 for(unsigned i=0;i<16;i++){k.name[i]=hex[(b->account>>(60-4*i))&15u];k.name[17+i]=hex[(b->profile>>(60-4*i))&15u];}
 return directory(fs,s,&k,create,out);
}
static bool same_row(const struct po64_row *a,const struct po64_row *b){
 return a->entry.kind==SD64_FILE&&b->entry.kind==SD64_FILE&&a->entry.target==b->entry.target&&a->revision==b->revision&&a->bytes==b->bytes&&
  sd64_key_valid(&a->entry.key)&&!sd64_compare(&a->entry.key,&b->entry.key);
}
enum po64_status sp133_catalog_list(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,
 struct po64_snapshot s,uint64_t first,struct po64_row *out,size_t cap,size_t *count){
 if(!out||!count||!cap||cap>PO64_PAGE_MAX)return PO64_INVALID;
 enum po64_status rc=authorize(fs,u,b,s);if(rc!=PO64_OK)return rc;
 uint64_t parent;rc=root(fs,&s,b,false,&parent);if(rc==PO64_END){*count=0;return PO64_OK;}if(rc!=PO64_OK)return rc;
 struct po64_row rows[PO64_PAGE_MAX];size_t n=0;
 rc=po64_children(fs,s,parent,first,rows,cap,&n);if(rc!=PO64_OK)return rc;
 for(size_t i=0;i<n;i++)if(rows[i].entry.kind!=SD64_FILE||!valid_name(&rows[i].entry.key)||rows[i].bytes<SP133_HEADER)return PO64_CORRUPT;
 for(size_t i=0;i<n;i++)out[i]=rows[i];
 *count=n;return PO64_OK;
}
enum po64_status sp133_catalog_find(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,
 struct po64_snapshot s,const uint8_t *name,size_t n,struct po64_row *out){
 if(!name||!n||n>SD64_NAME||!out)return PO64_INVALID;
 struct sd64_key k={.parent=1,.length=(uint16_t)n};
 for(size_t i=0;i<n;i++)k.name[i]=name[i];
 if(!valid_name(&k))return PO64_INVALID;
 enum po64_status rc=authorize(fs,u,b,s);if(rc!=PO64_OK)return rc;
 rc=root(fs,&s,b,false,&k.parent);if(rc!=PO64_OK)return rc;
 struct po64_row row;rc=po159_lookup(fs,s,&k,&row);
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_FILE||row.bytes<SP133_HEADER)return PO64_CORRUPT;
 *out=row;return PO64_OK;
}
enum po64_status sp133_catalog_save(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,
 struct po64_snapshot s,const uint8_t *name,size_t n,const struct po64_row *old,const struct sp133_capture_window *windows,size_t count,bool (*cancel)(void *),void *ctx){
 if(!name||!n||n>SD64_NAME||(!windows&&count))return PO64_INVALID;
 struct sd64_key k={.parent=1,.length=(uint16_t)n};for(size_t i=0;i<n;i++)k.name[i]=name[i];
 if(!valid_name(&k))return PO64_INVALID;
 enum po64_status rc=authorize(fs,u,b,s);if(rc!=PO64_OK)return rc;
 if(!fs->writable)return PO64_DENIED;
 if(cancel&&cancel(ctx))return PO64_CANCELLED;
 uint64_t parent;rc=root(fs,&s,b,!old,&parent);if(rc!=PO64_OK)return rc;
 k.parent=parent;struct po64_row current;rc=po159_lookup(fs,s,&k,&current);
 if(old){if(rc!=PO64_OK)return rc;if(!same_row(old,&current))return PO64_STALE;}
 else {if(rc==PO64_OK)return PO64_DENIED;if(rc!=PO64_END)return rc;}
 return sp133_capture_save_trusted(fs,s,&k,old?&current:0,windows,count,cancel,ctx);
}
enum po64_status sp133_catalog_read(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,
 struct po64_snapshot s,const struct po64_row *row,pp64_sink sink,void *ctx){
 if(!row||!sink||!valid_name(&row->entry.key)||row->entry.kind!=SD64_FILE)return PO64_INVALID;
 enum po64_status rc=authorize(fs,u,b,s);if(rc!=PO64_OK)return rc;
 uint64_t parent;rc=root(fs,&s,b,false,&parent);if(rc!=PO64_OK)return rc;
 if(row->entry.key.parent!=parent)return PO64_DENIED;
 struct po64_row current;rc=po159_lookup(fs,s,&row->entry.key,&current);if(rc!=PO64_OK)return rc;
 if(!same_row(row,&current))return PO64_STALE;
 return po132_read_record(fs,s,&current,sink,ctx);
}

enum po64_status sp133_catalog_change(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,
 struct po64_snapshot s,const struct po64_row *row,const uint8_t *name,size_t n,bool consent){
 if(!row||row->entry.kind!=SD64_FILE||!valid_name(&row->entry.key)||(name&&(!n||n>SD64_NAME))||(!name&&n))return PO64_INVALID;
 if(!consent)return PO64_DENIED;
 enum po64_status rc=authorize(fs,u,b,s);if(rc!=PO64_OK)return rc;
 if(!fs->writable)return PO64_DENIED;
 uint64_t parent;rc=root(fs,&s,b,false,&parent);if(rc!=PO64_OK)return rc;
 if(row->entry.key.parent!=parent)return PO64_DENIED;
 struct po64_row current;rc=po159_lookup(fs,s,&row->entry.key,&current);if(rc!=PO64_OK)return rc;
 if(!same_row(row,&current))return PO64_STALE;
 struct sd64_key k={.parent=parent,.length=(uint16_t)n};
 if(name){for(size_t i=0;i<n;i++)k.name[i]=name[i];if(!valid_name(&k))return PO64_INVALID;
  if(!sd64_compare(&k,&current.entry.key))return PO64_OK;}
 return po64_change_file(fs,s,&current,name?&k:0);
}

/* One mount gate for both creating and inspecting saved spaces. */
static enum po64_status scoped(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *expected,uint64_t expected_sequence,sp133_catalog_query query,void *ctx){
 struct sp133_catalog_binding b;
 enum po64_status rc=sp133_catalog_bind(fs,u,&b);if(rc!=PO64_OK)return rc;
 if(!expected||!query)return PO64_INVALID;
 if(b.account!=expected->account||b.profile!=expected->profile||b.session!=expected->session||b.epoch!=expected->epoch)return PO64_STALE;
 if(expected_sequence&&fs->pair.sequence!=expected_sequence)return PO64_STALE;
 if(!fs->writable||!fs->block||fs->block->busy||fs->busy||fs->reader||fs->writer||fs->copy||fs->hold_count)return PO64_BUSY;
 for(unsigned i=0;i<po64_handle_capacity(fs);i++)if(po64_handle_at(fs,i)->token)return PO64_BUSY;
 if(fs->serial>UINT64_MAX-2)return PO64_FULL;
 struct pp64_layout layout=fs->layout;struct bs_service *block=fs->block;struct pp64_stream_workspace *work=fs->work;
 struct dc64_node *nodes=fs->nodes;size_t nc=fs->node_cap,rcap=fs->run_cap;struct sfs64_run *runs=fs->runs,*prev=fs->previous;
 uint64_t parent=fs->namespace_parent,sequence=fs->pair.sequence;
 rc=po64_unmount(fs);if(rc!=PO64_OK)return rc;
 rc=po64_mount_rw(fs,block,&layout,work,nodes,nc,runs,prev,rcap);if(rc!=PO64_OK)return PO64_UNCERTAIN;
 struct po64_snapshot s;
 if(fs->pair.sequence!=sequence||!active(u,&b)||po64_snapshot(fs,&s)!=PO64_OK)rc=PO64_UNCERTAIN;
 else rc=query(fs,u,&b,s,ctx);
 if(!fs->active||rc==PO64_UNCERTAIN||rc==PO64_CORRUPT||!active(u,&b)||
    po132_restrict_profile(fs,b.profile,parent,b.account,b.session)!=PO64_OK){
  if(fs->active)(void)po64_unmount(fs);
  return PO64_UNCERTAIN;
 }
 return rc;
}
enum po64_status sp133_catalog_scoped_query(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,uint64_t sequence,sp133_catalog_query query,void *ctx){
 if(!sequence)return PO64_INVALID;
 return scoped(fs,u,b,sequence,query,ctx);
}
struct save_receipt {struct sp133_create_request request;struct po64_row row;};
static enum po64_status save_query(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct save_receipt *q=ctx;struct sd64_key k=q->request.name;
 enum po64_status rc=sp133_create_commit(fs,u,s,&q->request,true,0,0);if(rc!=PO64_OK)return rc;
 if(po64_snapshot(fs,&s)!=PO64_OK||root(fs,&s,b,false,&k.parent)!=PO64_OK||po159_lookup(fs,s,&k,&q->row)!=PO64_OK||q->row.entry.kind!=SD64_FILE||!q->row.entry.target)return PO64_UNCERTAIN;
 return PO64_OK;
}
enum po64_status sp133_create_scoped_commit_row(struct po64_service *fs,const struct usr_runtime *u,struct sp133_create_request *r,bool consent,struct po64_row *out){
 if(!r||!r->ready)return PO64_STALE;
 struct save_receipt q={.request=*r};struct sp133_catalog_binding b=r->binding;sp133_create_discard(r);
 if(!consent)return PO64_CANCELLED;
 enum po64_status rc=scoped(fs,u,&b,0,save_query,&q);if(rc==PO64_OK&&out)*out=q.row;return rc;
}
enum po64_status sp133_create_scoped_commit(struct po64_service *fs,const struct usr_runtime *u,struct sp133_create_request *r,bool consent){return sp133_create_scoped_commit_row(fs,u,r,consent,0);}

struct update_capture {const struct po64_row *row;const struct sp133_capture_window *windows;size_t count;};
static enum po64_status update_query(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct update_capture *q=ctx;const struct po64_row *r=q->row;
 return sp133_catalog_save(fs,u,b,s,r->entry.key.name,r->entry.key.length,r,q->windows,q->count,0,0);
}
enum po64_status sp133_catalog_scoped_update(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,uint64_t sequence,const struct po64_row *row,const struct sp133_capture_window *windows,size_t count){
 if(!sequence||!row||!windows||!count)return PO64_INVALID;
 struct update_capture q={row,windows,count};return scoped(fs,u,b,sequence,update_query,&q);
}
