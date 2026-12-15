#include <styleos/style_space_catalog_133.h>
#include <styleos/accounts_132.h>
#include <styleos/style_space_create_133.h>
#include "style_space_internal_133.h"
#include <styleos/style_reverse_volume_175.h>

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

/* Reverse uses the same exclusive mount lifecycle, with a specific mutation
 * callback rather than exposing the protected mount or widening the public
 * read-only catalog query contract. */
/* Policy lookup inside the already authenticated protected excursion. */
static enum po64_status reverse_read_policy(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    enum reverse_retention_mode *);

struct rev177_request {
 struct rev175_volume_id volume;
 uint64_t expected, created_at;
 const struct po64_row *row;
 const struct sd64_key *destination;
 bool retain;
};
static __attribute__((noinline)) enum po64_status reverse177_commit(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot at,void *opaque){
 const struct rev177_request *q=opaque;struct rev173_summary s;
 enum po64_status rc=rev173_scan(fs,u,at,b->account,b->profile,&s);if(rc!=PO64_OK)return rc;
 /* Already persisted incomplete history is not a new uncertain IO. Keep
  * the user's restricted mount available, but refuse another mutation. */
 if(s.pending.id)return PO64_BUSY;
 enum reverse_retention_mode mode;
 rc=reverse_read_policy(fs,u,b,at,&mode);if(rc!=PO64_OK)return rc;
 if(mode==REVERSE_RETENTION_DISABLED){
  if(q->expected||q->retain)return PO64_DENIED;
  /* Disabling history never turns a recoverable-delete request into a
   * permanent deletion. Ordinary reviewed moves still work without it. */
  const struct po64_row *row=q->row;
  struct po132_route route;
  rc=po132_directory_route(fs,at,b->profile,row->entry.key.parent,0,&route);
  if(rc!=PO64_OK)return rc;
  rc=po132_directory_route(fs,at,b->profile,q->destination->parent,0,&route);
  if(rc!=PO64_OK)return rc;
  struct po64_row actual;
  rc=po159_lookup(fs,at,&row->entry.key,&actual);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(!same_row(row,&actual))return PO64_STALE;
  return po64_change_file(fs,at,&actual,q->destination);
 }
 if(q->expected){
  if(!s.latest.id)return s.barrier_id?PO64_DENIED:PO64_END;
  if(s.latest.id!=q->expected)return PO64_STALE;
  return rev171_execute(fs,u,at,&s.latest,q->volume.hi,q->volume.lo,true);
 }
 if(s.last_id==UINT64_MAX)return PO64_FULL;
 const struct po64_row *row=q->row;
 struct po132_route route;
 rc=po132_directory_route(fs,at,b->profile,row->entry.key.parent,0,&route);
 if(rc!=PO64_OK)return rc;
 struct sd64_key destination;
 if(q->retain){
  /* Prove the exact source before allocating protected metadata. */
  struct po64_row actual;
  rc=po159_lookup(fs,at,&row->entry.key,&actual);
  if(rc!=PO64_OK)return rc==PO64_END?PO64_STALE:rc;
  if(!same_row(row,&actual))return PO64_STALE;
  rc=reverse_retained_key(fs,&at,b->account,b->profile,s.last_id+1,true,&destination);
  if(rc!=PO64_OK)return rc;
 }else{
  destination=*q->destination;
  /* Ordinary move callers never select a protected destination. */
  rc=po132_directory_route(fs,at,b->profile,destination.parent,0,&route);
  if(rc!=PO64_OK)return rc;
 }
 struct rev169_record r={.id=s.last_id+1,.account=b->account,.profile=b->profile,
  .volume_hi=q->volume.hi,.volume_lo=q->volume.lo,.object=row->entry.target,
  .revision=row->revision,.bytes=row->bytes,.phase=REV169_INTENT,.before=row->entry.key,.after=destination,
  .created_at=q->created_at};
 return rev171_execute(fs,u,at,&r,q->volume.hi,q->volume.lo,false);
}
enum po64_status reverse_scoped_move_at(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot at,struct rev175_volume_id volume,
 const struct po64_row *row,const struct sd64_key *destination, uint64_t created_at){
 if(!row||!destination||row->entry.kind!=SD64_FILE||!row->revision||row->entry.target<=1||
    !sd64_key_valid(&row->entry.key)||!sd64_key_valid(destination)||po134_stage_name(destination)||
    po134_stage_name(&row->entry.key)||!sd64_compare(&row->entry.key,destination)||(!volume.hi&&!volume.lo))return PO64_INVALID;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 /* Copy reviewed metadata; do not retain borrowed row/destination through
  * the mount excursion. */
 const struct po64_row before=*row;const struct sd64_key after=*destination;
 struct rev177_request q={.volume=volume,.row=&before,.destination=&after,.created_at=created_at};
 return scoped(fs,u,b,at.sequence,reverse177_commit,&q);
}
enum po64_status rev177_scoped_move(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct po64_row *row,
    const struct sd64_key *destination)
{
    return reverse_scoped_move_at(fs, users, binding, at, volume, row,
                                  destination, 0);
}

enum po64_status reverse_scoped_retain_file_at(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct po64_row *row,
    uint64_t created_at)
{
    if (!row || row->entry.kind != SD64_FILE || !row->revision ||
        row->entry.target <= 1 || !valid_name(&row->entry.key) ||
        (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    const struct po64_row reviewed = *row;
    struct rev177_request request = {
        .volume = volume,
        .row = &reviewed,
        .retain = true,
        .created_at = created_at,
    };
    return scoped(fs, users, binding, at.sequence, reverse177_commit, &request);
}

enum po64_status reverse_scoped_retain_file(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct po64_row *row)
{
    return reverse_scoped_retain_file_at(fs, users, binding, at, volume, row, 0);
}

enum po64_status rev177_scoped_undo(struct po64_service *fs,const struct usr_runtime *u,
 const struct sp133_catalog_binding *b,struct po64_snapshot at,struct rev175_volume_id volume,uint64_t expected){
 if(!expected||(!volume.hi&&!volume.lo))return PO64_INVALID;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 struct rev177_request q={.volume=volume,.expected=expected};
 return scoped(fs,u,b,at.sequence,reverse177_commit,&q);
}


/* The barrier is a history-only publication. No callback into an app and no
 * unsupported mutation is executed while the private namespace is open. */
struct reverse_barrier_request {
    struct rev175_volume_id volume;
    uint64_t created_at;
    bool history_disabled;
};

static enum po64_status reverse_record_barrier(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_barrier_request *request = context;
    enum reverse_retention_mode mode;
    enum po64_status policy_status = reverse_read_policy(fs, users, binding, at, &mode);
    if (policy_status != PO64_OK) return policy_status;
    if (mode == REVERSE_RETENTION_DISABLED) {
        request->history_disabled = true;
        return PO64_OK;
    }
    const struct rev175_volume_id *volume = &request->volume;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.last_id == UINT64_MAX) {
        return PO64_FULL;
    }

    /* Even with an older unresolved intent, an ordinary action boundary
     * can be recorded. That intent remains visible and blocks tracked undo. */
    const struct rev169_record barrier = {
        .id = history.last_id + 1,
        .account = binding->account,
        .profile = binding->profile,
        .volume_hi = volume->hi,
        .volume_lo = volume->lo,
        .phase = REV169_BARRIER,
        .created_at = request->created_at,
    };
    return rev170_save(fs, users, at, &barrier, 0);
}

enum po64_status reverse_scoped_boundary(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t created_at, bool *history_disabled)
{
    if (!history_disabled || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_barrier_request request = {.volume = volume, .created_at = created_at};
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_record_barrier, &request);
    if (status == PO64_OK) *history_disabled = request.history_disabled;
    return status;
}

enum po64_status reverse_scoped_record_barrier_at(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t created_at)
{
    bool disabled;
    return reverse_scoped_boundary(fs, users, binding, at, volume, created_at, &disabled);
}

enum po64_status reverse_scoped_record_barrier(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume)
{
    return reverse_scoped_record_barrier_at(fs, users, binding, at, volume, 0);
}

/* Expiration is determined by the durable journal, not by a directory
 * name, age estimate or amount of free space supplied by a caller. */
struct reverse_reclaim_request {
    struct rev175_volume_id volume;
    uint64_t operation;
    uint64_t payload_bytes;
};

static enum po64_status reverse_reclaim_expired(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_reclaim_request *request = context;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.pending.id) {
        return PO64_BUSY;
    }
    if (request->operation > history.barrier_id) {
        return PO64_DENIED;
    }

    uint64_t journal;
    status = rev170_profile_dir(fs, &at, binding->account,
                                binding->profile, false, &journal);
    if (status != PO64_OK) {
        return status;
    }
    struct sd64_key journal_key = {.parent = journal, .length = 16};
    rev170_hex(journal_key.name, request->operation);
    struct po64_row entry;
    status = po159_lookup(fs, at, &journal_key, &entry);
    if (status != PO64_OK) {
        return status;
    }
    struct rev169_record record;
    status = rev173_checked_row(fs, at, &entry, binding->account,
                                binding->profile, &record);
    if (status != PO64_OK) {
        return status;
    }
    if (record.id != request->operation || record.phase != REV169_COMMITTED) {
        return PO64_DENIED;
    }
    if (record.volume_hi != request->volume.hi ||
        record.volume_lo != request->volume.lo) {
        return PO64_STALE;
    }

    /* Only the system-derived storage key is eligible. A normal rename
     * behind the same boundary must never be treated as retained data. */
    struct sd64_key retained;
    status = reverse_retained_key(fs, &at, binding->account,
                                  binding->profile, record.id, false, &retained);
    if (status != PO64_OK) {
        return status;
    }
    if (sd64_compare(&record.after, &retained)) {
        return PO64_DENIED;
    }

    struct po64_row stored;
    status = po159_lookup(fs, at, &retained, &stored);
    if (status != PO64_OK) {
        return status; /* END is an already absent payload, not a new success. */
    }
    if (!rev169_exact(&record, &stored, &retained)) {
        return PO64_STALE;
    }
    status = po64_change_file(fs, at, &stored, 0);
    if (status != PO64_OK) {
        return status;
    }
    if (po64_snapshot(fs, &at) != PO64_OK ||
        po159_lookup(fs, at, &retained, &stored) != PO64_END) {
        return PO64_UNCERTAIN;
    }

    /* Keep the record and its existing boundary. IDs are never reused;
     * no historical entry is reactivated by reclaiming its payload. */
    request->payload_bytes = record.bytes;
    return PO64_OK;
}

enum po64_status reverse_scoped_reclaim_expired(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t operation, uint64_t *payload_bytes)
{
    if (!operation || !payload_bytes || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_reclaim_request request = {
        .volume = volume,
        .operation = operation,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_reclaim_expired, &request);
    if (status == PO64_OK) {
        *payload_bytes = request.payload_bytes;
    }
    return status;
}

struct reverse_clear_request {
    struct rev175_volume_id volume;
    uint64_t expected;
    uint64_t result;
};

static __attribute__((noinline)) enum po64_status reverse_begin_clear(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_clear_request *request = context;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.pending.id) {
        return PO64_BUSY;
    }
    if (history.last_id != request->expected) {
        return PO64_STALE;
    }
    if (history.last_id == history.clear_id) {
        return PO64_END; /* Nothing new to clear; resume existing cleanup. */
    }
    if (history.last_id == UINT64_MAX) {
        return PO64_FULL;
    }

    const struct rev169_record marker = {
        .id = history.last_id + 1,
        .account = binding->account,
        .profile = binding->profile,
        .volume_hi = request->volume.hi,
        .volume_lo = request->volume.lo,
        .phase = REV169_CLEAR,
    };
    status = rev170_save(fs, users, at, &marker, 0);
    if (status == PO64_OK) {
        request->result = marker.id;
    }
    return status;
}

enum po64_status reverse_scoped_clear_history(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t expected_last, bool confirmed,
    uint64_t *clear_id)
{
    if (!clear_id || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!confirmed) {
        return PO64_CANCELLED;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_clear_request request = {
        .volume = volume, .expected = expected_last,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_begin_clear, &request);
    if (status == PO64_OK) {
        *clear_id = request.result;
    }
    return status;
}

/* Reclaim the exact system-owned payload, if any, before removing its
 * journal record. A crash between these two commits leaves a resumable
 * retired record, never a resurrected undo or an unindexed payload. */
static __attribute__((noinline)) enum po64_status reverse_clear_payload(
    struct po64_service *fs, struct po64_snapshot *at,
    const struct rev169_record *record, uint64_t *bytes)
{
    struct sd64_key retained;
    enum po64_status status = reverse_retained_key(fs, at, record->account,
        record->profile, record->id, false, &retained);
    if (status == PO64_END) {
        *bytes = 0;
        return PO64_OK;
    }
    if (status != PO64_OK) {
        return status;
    }
    struct po64_row row;
    status = po159_lookup(fs, *at, &retained, &row);
    if (status == PO64_END) {
        *bytes = 0;
        return PO64_OK;
    }
    if (status != PO64_OK) {
        return status;
    }
    if (record->phase != REV169_COMMITTED ||
        sd64_compare(&record->after, &retained) ||
        !rev169_exact(record, &row, &retained)) {
        return PO64_CORRUPT;
    }
    status = po64_change_file(fs, *at, &row, 0);
    if (status != PO64_OK) {
        return status;
    }
    if (po64_snapshot(fs, at) != PO64_OK ||
        po159_lookup(fs, *at, &retained, &row) != PO64_END) {
        return PO64_UNCERTAIN;
    }
    *bytes = record->bytes;
    return PO64_OK;
}

static __attribute__((noinline)) enum po64_status reverse_clear_oldest(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_clear_request *request = context;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.pending.id) {
        return PO64_BUSY;
    }
    if (history.clear_id != request->expected) {
        return PO64_STALE;
    }
    if (history.first_id > history.clear_id ||
        (history.first_id == history.clear_id && !history.clear_inclusive)) {
        return PO64_END;
    }

    uint64_t journal;
    status = rev170_profile_dir(fs, &at, binding->account,
                                binding->profile, false, &journal);
    if (status != PO64_OK) {
        return status;
    }
    struct po64_row row;
    status = po64_child_at(fs, at, journal, 0, &row);
    if (status != PO64_OK) {
        return status;
    }
    struct rev169_record record;
    status = rev173_checked_row(fs, at, &row, binding->account,
                                binding->profile, &record);
    if (status != PO64_OK) {
        return status;
    }
    if (record.id != history.first_id || record.id > history.clear_id ||
        (record.id == history.clear_id && !history.clear_inclusive) ||
        record.volume_hi != request->volume.hi ||
        record.volume_lo != request->volume.lo) {
        return PO64_STALE;
    }

    uint64_t bytes = 0;
    status = reverse_clear_payload(fs, &at, &record, &bytes);
    if (status != PO64_OK) {
        return status;
    }
    struct po64_row current;
    status = po159_lookup(fs, at, &row.entry.key, &current);
    if (status != PO64_OK || !same_row(&row, &current)) {
        return PO64_UNCERTAIN;
    }
    status = po64_change_file(fs, at, &current, 0);
    if (status != PO64_OK) {
        return status;
    }
    if (po64_snapshot(fs, &at) != PO64_OK ||
        po159_lookup(fs, at, &row.entry.key, &current) != PO64_END) {
        return PO64_UNCERTAIN;
    }
    request->result = bytes;
    return PO64_OK;
}

enum po64_status reverse_scoped_clear_step(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t clear_id, uint64_t *payload_bytes)
{
    if (!clear_id || !payload_bytes || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_clear_request request = {
        .volume = volume, .expected = clear_id,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_clear_oldest, &request);
    if (status == PO64_OK) {
        *payload_bytes = request.result;
    }
    return status;
}

struct reverse_usage_request {
    struct rev175_volume_id volume;
    struct reverse_storage_usage usage;
};

/* Parse only canonical 16-digit operation names. Reject malformed or
 * orphaned objects instead of displaying a misleading zero-byte total. */
static bool reverse_retained_operation(const struct sd64_key *key, uint64_t *id)
{
    if (key->length != 16) {
        return false;
    }
    uint64_t value = 0;
    for (unsigned index = 0; index < 16; ++index) {
        const uint8_t c = key->name[index];
        unsigned digit;
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else {
            return false;
        }
        value = (value << 4) | digit;
    }
    if (!value) {
        return false;
    }
    *id = value;
    return true;
}

static __attribute__((noinline)) enum po64_status reverse_account_payload(
    struct po64_service *fs, struct po64_snapshot at,
    const struct sp133_catalog_binding *binding, uint64_t journal,
    const struct po64_row *payload, const struct rev173_summary *history,
    struct reverse_usage_request *request)
{
    uint64_t id;
    if (!reverse_retained_operation(&payload->entry.key, &id)) {
        return PO64_CORRUPT;
    }
    struct sd64_key key = {.parent = journal, .length = 16};
    rev170_hex(key.name, id);
    struct po64_row entry;
    enum po64_status status = po159_lookup(fs, at, &key, &entry);
    if (status != PO64_OK) {
        return status == PO64_END ? PO64_CORRUPT : status;
    }
    struct rev169_record record;
    status = rev173_checked_row(fs, at, &entry, binding->account,
                                binding->profile, &record);
    if (status != PO64_OK) {
        return status;
    }
    if (record.volume_hi != request->volume.hi ||
        record.volume_lo != request->volume.lo) {
        return PO64_STALE;
    }
    if (record.id != id || !rev169_exact(&record, payload, &record.after)) {
        return PO64_CORRUPT;
    }
    const bool pending = record.phase == REV169_INTENT ||
                         record.phase == REV169_UNDO_INTENT ||
                         record.phase == REV169_UNCERTAIN;
    if (!pending && record.phase != REV169_COMMITTED) {
        return PO64_CORRUPT;
    }

    struct reverse_storage_usage *usage = &request->usage;
    if (usage->retained_files == UINT64_MAX ||
        record.bytes > UINT64_MAX - usage->retained_bytes) {
        return PO64_FULL;
    }
    ++usage->retained_files;
    usage->retained_bytes += record.bytes;
    /* All categories are disjoint subsets of retained_bytes. */
    if (pending) {
        usage->pending_bytes += record.bytes;
    } else if (record.id <= history->barrier_id) {
        usage->expired_bytes += record.bytes;
    }
    return PO64_OK;
}

static __attribute__((noinline)) enum po64_status reverse_read_payload_usage(
    struct po64_service *fs, struct po64_snapshot at,
    const struct sp133_catalog_binding *binding,
    const struct rev173_summary *history, struct reverse_usage_request *request)
{
    struct sd64_key retained;
    enum po64_status status = reverse_retained_key(fs, &at, binding->account,
                                  binding->profile, 1, false, &retained);
    if (status == PO64_END) {
        return PO64_OK;
    }
    if (status != PO64_OK) {
        return status;
    }
    uint64_t journal;
    status = rev170_profile_dir(fs, &at, binding->account,
                                binding->profile, false, &journal);
    if (status != PO64_OK) {
        /* An empty retained directory may precede the first journal
         * publication. A non-empty one without a journal is corrupt. */
        if (status != PO64_END) {
            return status;
        }
        struct po64_row row;
        status = po64_child_at(fs, at, retained.parent, 0, &row);
        return status == PO64_END ? PO64_OK :
               status == PO64_OK ? PO64_CORRUPT : status;
    }
    for (uint64_t ordinal = 0;; ++ordinal) {
        struct po64_row row;
        status = po64_child_at(fs, at, retained.parent, ordinal, &row);
        if (status == PO64_END) {
            return PO64_OK;
        }
        if (status != PO64_OK) {
            return status;
        }
        status = reverse_account_payload(fs, at, binding, journal, &row,
                                         history, request);
        if (status != PO64_OK) {
            return status;
        }
        if (ordinal == UINT64_MAX) {
            return PO64_FULL;
        }
    }
}

static __attribute__((noinline)) enum po64_status reverse_read_storage_usage(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_usage_request *request = context;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.physical_count > UINT64_MAX / REV169_BYTES) {
        return PO64_FULL;
    }
    request->usage.history_entries = history.count;
    request->usage.journal_records = history.physical_count;
    request->usage.journal_bytes = history.physical_count * REV169_BYTES;
    request->usage.clear_id = history.clear_id;
    if (history.clear_id && history.first_id <= history.clear_id) {
        request->usage.cleanup_records = history.clear_id - history.first_id +
                                         (uint64_t)history.clear_inclusive;
    }

    status = reverse_read_payload_usage(fs, at, binding, &history, request);
    if (status != PO64_OK) {
        return status;
    }
    struct sfs64_space space;
    status = po116_space(fs, at, 0, &space);
    if (status == PO64_OK) {
        request->usage.free_sectors = space.free_sectors;
    }
    return status;
}

enum po64_status reverse_scoped_storage_usage(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, struct reverse_storage_usage *out)
{
    if (!out || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_usage_request request = {.volume = volume};
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_read_storage_usage, &request);
    if (status == PO64_OK) {
        *out = request.usage;
    }
    return status;
}
struct reverse_history_request {
    struct rev175_volume_id volume;
    uint64_t last, clear, offset;
    struct reverse_history_entry entry;
    struct reverse_history_display *display;
};

/* Classify only destinations proven to be either the canonical retained
 * key or a directory in this profile. Unknown historical routes remain
 * generic; in particular never copy a protected destination name. */
/* Read-only check of the actual retained file and original directory.
 * This is display evidence, not a mutation grant. The commit provider
 * independently checks the exact source, destination and current review. */
static __attribute__((noinline)) enum po64_status reverse_inspect_retained_file(
    struct po64_service *fs, struct po64_snapshot at,
    const struct sp133_catalog_binding *binding, const struct rev169_record *record,
    const struct sd64_key *retained, enum reverse_retained_state *out)
{
    struct po64_row row;
    enum po64_status status = po159_lookup(fs, at, retained, &row);
    if (status == PO64_END) {
        *out = REVERSE_RETAINED_MISSING;
        return PO64_OK;
    }
    if (status != PO64_OK) return status;
    if (!rev169_exact(record, &row, retained)) return PO64_CORRUPT;
    if (record->phase != REV169_COMMITTED) {
        *out = REVERSE_RETAINED_UNAVAILABLE;
        return PO64_OK;
    }
    struct po132_route route;
    status = po132_directory_route(fs, at, binding->profile,
                                    record->before.parent, 0, &route);
    if (status == PO64_DENIED || status == PO64_END || status == PO64_STALE) {
        *out = REVERSE_RETAINED_UNAVAILABLE;
        return PO64_OK;
    }
    if (status != PO64_OK) return status;
    status = po159_lookup(fs, at, &record->before, &row);
    if (status == PO64_END) {
        *out = REVERSE_RETAINED_AVAILABLE;
        return PO64_OK;
    }
    if (status != PO64_OK) return status;
    *out = row.entry.kind == SD64_FILE && row.entry.target != record->object
        ? REVERSE_RETAINED_NAME_CONFLICT : REVERSE_RETAINED_UNAVAILABLE;
    return PO64_OK;
}

/* A short, literal, collision-checked proposal. Preserve a simple file
 * extension where possible; never truncate a UTF-8 character. The exact
 * proposed name must be presented and separately confirmed by the user. */
static __attribute__((noinline)) enum po64_status reverse_propose_recovery_name(
    struct po64_service *fs, struct po64_snapshot at,
    const struct rev169_record *record, struct reverse_history_display *out)
{
    const struct sd64_key *original = &record->before;
    uint16_t extension = original->length;
    for (uint16_t i = 1; i < original->length; ++i)
        if (original->name[i] == '.') extension = i;
    if (original->length - extension > 9 || extension + 1 == original->length)
        extension = original->length;
    for (uint16_t i = extension + 1; i < original->length; ++i) {
        const uint8_t c = original->name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9'))) {
            extension = original->length;
            break;
        }
    }

    for (unsigned attempt = 0; attempt < 10; ++attempt) {
        struct sd64_key name = {.parent = original->parent};
        const char prefix[] = "restored-";
        for (unsigned i = 0; i < sizeof prefix - 1; ++i)
            name.name[name.length++] = (uint8_t)prefix[i];
        rev170_hex(name.name + name.length, record->object);
        name.length += 16;
        if (attempt) {
            name.name[name.length++] = '-';
            name.name[name.length++] = (uint8_t)('0' + attempt);
        }
        for (uint16_t i = extension; i < original->length; ++i)
            name.name[name.length++] = original->name[i];
        if (name.length > REVERSE_RECOVERY_NAME_MAX || !valid_name(&name))
            return PO64_INVALID;
        struct po64_row occupied;
        enum po64_status status = po159_lookup(fs, at, &name, &occupied);
        if (status == PO64_OK) continue;
        if (status != PO64_END) return status;
        out->recovery_length = name.length;
        for (uint16_t i = 0; i < name.length; ++i)
            out->recovery_name[i] = name.name[i];
        return PO64_OK;
    }
    /* No safe automatic proposal. Do not select or replace an occupied name. */
    return PO64_OK;
}

static __attribute__((noinline)) enum po64_status reverse_project_history(
    struct po64_service *fs, struct po64_snapshot at,
    const struct sp133_catalog_binding *binding,
    const struct reverse_history_entry *entry, struct rev175_volume_id volume,
    struct reverse_history_display *out)
{
    const struct rev169_record *record = &entry->record;
    struct reverse_history_display result = {
        .id = record->id, .bytes = record->bytes, .phase = record->phase,
        .kind = REVERSE_DISPLAY_FILE_ACTION,
        .undo_candidate = entry->undo_candidate,
    };
    if (record->phase == REV169_BARRIER || record->phase == REV169_CLEAR ||
        record->phase == REV169_EXPIRE) {
        result.kind = REVERSE_DISPLAY_BOUNDARY;
    } else if (record->volume_hi == volume.hi && record->volume_lo == volume.lo) {
        struct sd64_key retained;
        enum po64_status status = reverse_retained_key(fs, &at,
            binding->account, binding->profile, record->id, false, &retained);
        if (status != PO64_OK && status != PO64_END) {
            return status;
        }
        if (status == PO64_OK && !sd64_compare(&record->after, &retained)) {
            result.kind = REVERSE_DISPLAY_DELETE;
            status = reverse_inspect_retained_file(fs, at, binding, record,
                                                   &retained, &result.retained_state);
            if (status != PO64_OK) return status;
            if (result.retained_state == REVERSE_RETAINED_NAME_CONFLICT) {
                status = reverse_propose_recovery_name(fs, at, record, &result);
                if (status != PO64_OK) return status;
            }
        } else {
            struct po132_route route;
            status = po132_directory_route(fs, at, binding->profile,
                                            record->after.parent, 0, &route);
            if (status == PO64_OK) {
                result.kind = REVERSE_DISPLAY_MOVE;
                result.after_length = record->after.length;
                for (uint16_t i = 0; i < result.after_length; ++i) {
                    result.after_name[i] = record->after.name[i];
                }
            } else if (status != PO64_DENIED && status != PO64_END &&
                       status != PO64_STALE) {
                return status;
            }
        }
        /* The original name was authenticated when the operation was
         * recorded. It is not a full path or a protected storage key. */
        result.before_length = record->before.length;
        for (uint16_t i = 0; i < result.before_length; ++i) {
            result.before_name[i] = record->before.name[i];
        }
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    *out = result;
    return PO64_OK;
}

static __attribute__((noinline)) enum po64_status reverse_read_history_entry(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_history_request *request = context;
    struct rev173_summary history;
    enum po64_status status = rev173_scan(
        fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.last_id != request->last || history.clear_id != request->clear) {
        return PO64_STALE;
    }
    if (request->offset >= history.count) {
        return PO64_END;
    }

    /* The checked scan proves a contiguous suffix. Lookup the exact ID
     * directly instead of scanning the entire history a second time. */
    const uint64_t id = history.last_id - request->offset;
    uint64_t journal;
    status = rev170_profile_dir(fs, &at, binding->account,
                                binding->profile, false, &journal);
    if (status != PO64_OK) {
        return status == PO64_END ? PO64_CORRUPT : status;
    }
    struct sd64_key key = {.parent = journal, .length = 16};
    rev170_hex(key.name, id);
    struct po64_row row;
    status = po159_lookup(fs, at, &key, &row);
    if (status != PO64_OK) {
        return status == PO64_END ? PO64_CORRUPT : status;
    }
    struct rev169_record *record = &request->entry.record;
    status = rev173_checked_row(fs, at, &row, binding->account,
                                binding->profile, record);
    if (status != PO64_OK) {
        return status;
    }
    if (record->id != id || !po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    request->entry.undo_candidate = !history.pending.id &&
        history.latest.id == id && record->phase == REV169_COMMITTED &&
        record->volume_hi == request->volume.hi &&
        record->volume_lo == request->volume.lo;
    if (request->display) {
        enum po64_status projected = reverse_project_history(
            fs, at, binding, &request->entry, request->volume, request->display);
        if (projected == PO64_OK && (history.pending.id || history.last_id == UINT64_MAX))
            request->display->recovery_length = 0;
        return projected;
    }
    return PO64_OK;
}

enum po64_status reverse_scoped_history_entry(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t expected_last,
    uint64_t expected_clear, uint64_t newest_offset,
    struct reverse_history_entry *out)
{
    if (!out || expected_clear > expected_last || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_history_request request = {
        .volume = volume, .last = expected_last,
        .clear = expected_clear, .offset = newest_offset,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_read_history_entry, &request);
    if (status == PO64_OK) {
        *out = request.entry;
    }
    return status;
}

enum po64_status reverse_scoped_history_display(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, uint64_t expected_last,
    uint64_t expected_clear, uint64_t newest_offset,
    struct reverse_history_display *out)
{
    if (!out || expected_clear > expected_last || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_history_display display;
    struct reverse_history_request request = {
        .volume = volume, .last = expected_last,
        .clear = expected_clear, .offset = newest_offset, .display = &display,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                      reverse_read_history_entry, &request);
    if (status == PO64_OK) {
        *out = display;
    }
    return status;
}

/* Explicit recovery is deliberately distinct from latest-action undo.
 * Never rewrite the immutable original deletion record. Publish a fresh
 * history boundary, then atomically move the exact retained file. */
struct reverse_recovery_request {
    struct rev175_volume_id volume;
    uint64_t last, clear, operation;
    struct sd64_key destination;
};

struct reverse_recovery_plan {
    struct rev169_record record;
    struct po64_row retained, replacement;
};

static __attribute__((noinline)) enum po64_status reverse_plan_recovery(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    const struct reverse_recovery_request *request,
    struct reverse_recovery_plan *plan)
{
    struct rev173_summary history;
    enum po64_status status = rev173_scan(fs, users, at, binding->account,
                                         binding->profile, &history);
    if (status != PO64_OK) return status;
    if (history.last_id != request->last || history.clear_id != request->clear)
        return PO64_STALE;
    if (history.pending.id) return PO64_BUSY;
    if (history.last_id == UINT64_MAX) return PO64_FULL;

    enum reverse_retention_mode mode;
    status = reverse_read_policy(fs, users, binding, at, &mode);
    if (status != PO64_OK) return status;
    if (mode == REVERSE_RETENTION_DISABLED) return PO64_DENIED;

    status = rev173_at(fs, users, at, binding->account, binding->profile,
                       request->operation - history.clear_id - 1, &plan->record);
    if (status != PO64_OK) return status;
    const struct rev169_record *record = &plan->record;
    if (record->id != request->operation || record->phase != REV169_COMMITTED)
        return PO64_DENIED;
    if (record->volume_hi != request->volume.hi ||
        record->volume_lo != request->volume.lo) return PO64_STALE;

    struct sd64_key retained;
    status = reverse_retained_key(fs, &at, binding->account, binding->profile,
                                  record->id, false, &retained);
    if (status != PO64_OK) return status;
    if (sd64_compare(&record->after, &retained)) return PO64_DENIED;
    status = po159_lookup(fs, at, &retained, &plan->retained);
    if (status != PO64_OK) return status;
    if (!rev169_exact(record, &plan->retained, &retained)) return PO64_STALE;

    const struct sd64_key *destination = &request->destination;
    if (destination->parent != record->before.parent ||
        !sd64_compare(destination, &record->before)) return PO64_DENIED;
    struct po132_route route;
    status = po132_directory_route(fs, at, binding->profile,
                                    destination->parent, 0, &route);
    if (status != PO64_OK) return status;

    status = po159_lookup(fs, at, &record->before, &plan->replacement);
    if (status != PO64_OK) return status == PO64_END ? PO64_DENIED : status;
    if (plan->replacement.entry.kind != SD64_FILE ||
        plan->replacement.entry.target == record->object) return PO64_DENIED;
    struct po64_row occupied;
    status = po159_lookup(fs, at, destination, &occupied);
    return status == PO64_END ? PO64_OK :
           status == PO64_OK ? PO64_STALE : status;
}

static __attribute__((noinline)) enum po64_status reverse_verify_recovery(
    struct po64_service *fs, const struct reverse_recovery_plan *plan,
    const struct sd64_key *destination)
{
    struct po64_snapshot at;
    struct po64_row restored, replacement;
    if (po64_snapshot(fs, &at) != PO64_OK ||
        po159_lookup(fs, at, destination, &restored) != PO64_OK ||
        !rev169_exact(&plan->record, &restored, destination) ||
        po159_lookup(fs, at, &plan->record.before, &replacement) != PO64_OK ||
        !same_row(&plan->replacement, &replacement) ||
        po159_lookup(fs, at, &plan->record.after, &restored) != PO64_END)
        return PO64_UNCERTAIN;
    return PO64_OK;
}

static __attribute__((noinline)) enum po64_status reverse_commit_recovery(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    const struct reverse_recovery_request *request = context;
    struct reverse_recovery_plan plan;
    enum po64_status status = reverse_plan_recovery(fs, users, binding, at,
                                                    request, &plan);
    if (status != PO64_OK) return status;

    /* If the subsequent move fails, the conservative boundary remains.
     * The old file is still retained unless the move itself committed.
     * No retry or replay is performed automatically. */
    const struct rev169_record barrier = {
        .id = request->last + 1,
        .account = binding->account, .profile = binding->profile,
        .volume_hi = request->volume.hi, .volume_lo = request->volume.lo,
        .phase = REV169_BARRIER,
    };
    status = rev170_save(fs, users, at, &barrier, 0);
    if (status != PO64_OK) return status;
    if (po64_snapshot(fs, &at) != PO64_OK) return PO64_UNCERTAIN;
    status = po64_change_file(fs, at, &plan.retained, &request->destination);
    /* Once the history boundary is durable, the operation has crossed its
     * publication point. Never describe a failed move as a no-write refusal.
     * Require a fresh cold review on any failure rather than retrying. */
    if (status != PO64_OK) return PO64_UNCERTAIN;
    return reverse_verify_recovery(fs, &plan, &request->destination);
}

enum po64_status reverse_reviewed_recover_as(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct reverse_management_review *review,
    uint64_t operation, const struct sd64_key *destination, bool confirmed)
{
    if (!review || !destination || !valid_name(destination) ||
        !operation || operation <= review->clear_id || operation > review->last_id ||
        (!volume.hi && !volume.lo)) return PO64_INVALID;
    if (!confirmed) return PO64_CANCELLED;
    if (!reverse_management_review_matches(review, binding, volume, at.sequence) ||
        !po64_snapshot_available(fs, at)) return PO64_STALE;

    struct reverse_recovery_request request = {
        .volume = volume, .last = review->last_id, .clear = review->clear_id,
        .operation = operation, .destination = *destination,
    };
    return scoped(fs, users, binding, at.sequence, reverse_commit_recovery, &request);
}

/* Controller review is not an authorization token: the protected gate
 * still authenticates the binding and checks the exact durable journal. */
enum po64_status reverse_reviewed_clear(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct reverse_management_review *review,
    bool confirmed, uint64_t *clear_id)
{
    if (!review || !clear_id || review->clear_id > review->last_id) {
        return PO64_INVALID;
    }
    if (!confirmed) {
        return PO64_CANCELLED;
    }
    if (!reverse_management_review_matches(review, binding, volume, at.sequence) ||
        !po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    return reverse_scoped_clear_history(fs, users, binding, at, volume,
                                        review->last_id, true, clear_id);
}

enum po64_status reverse_reviewed_clear_step(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, const struct reverse_management_review *review,
    uint64_t *payload_bytes)
{
    if (!review || !payload_bytes || review->clear_id > review->last_id) {
        return PO64_INVALID;
    }
    if (!reverse_management_review_matches(review, binding, volume, at.sequence) ||
        !po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    if (!review->clear_id) {
        return PO64_DENIED;
    }
    return reverse_scoped_clear_step(fs, users, binding, at, volume,
                                     review->clear_id, payload_bytes);
}

/* Keep policy outside the operation directory. Journal v1 remains byte
 * compatible and scans still contain only canonical operation records. */
enum { REVERSE_POLICY_BYTES = 32 };
struct reverse_policy_request {
    enum reverse_retention_mode expected, desired, result;
    bool write;
};
struct reverse_policy_wire {
    uint8_t bytes[REVERSE_POLICY_BYTES];
    size_t seen;
};

static bool reverse_policy_sink(void *ctx, uint64_t offset,
                                const uint8_t *bytes, size_t count)
{
    struct reverse_policy_wire *wire = ctx;
    if (offset != wire->seen || offset > REVERSE_POLICY_BYTES ||
        count > REVERSE_POLICY_BYTES - offset) return false;
    for (size_t i = 0; i < count; ++i) wire->bytes[offset + i] = bytes[i];
    wire->seen += count;
    return true;
}

static bool reverse_policy_source(void *ctx, uint64_t offset,
                                  uint8_t *bytes, size_t count)
{
    const struct reverse_policy_wire *wire = ctx;
    if (offset > REVERSE_POLICY_BYTES ||
        count > REVERSE_POLICY_BYTES - offset) return false;
    for (size_t i = 0; i < count; ++i) bytes[i] = wire->bytes[offset + i];
    return true;
}

static enum po64_status reverse_policy_key(struct po64_service *fs,
    struct po64_snapshot *at, const struct sp133_catalog_binding *binding,
    bool create, struct sd64_key *out)
{
    uint64_t system, folder;
    struct sd64_key name = rev170_name(1, "System");
    enum po64_status status = rev170_directory(fs, at, &name, false, &system);
    if (status != PO64_OK) return status == PO64_END ? PO64_CORRUPT : status;
    name = rev170_name(system, "ReversePolicy.v1");
    status = rev170_directory(fs, at, &name, create, &folder);
    if (status != PO64_OK) return status;
    name = (struct sd64_key){.parent = folder, .length = 33};
    rev170_hex(name.name, binding->account);
    name.name[16] = '-';
    rev170_hex(name.name + 17, binding->profile);
    *out = name;
    return PO64_OK;
}

static bool reverse_policy_decode(const struct reverse_policy_wire *wire,
    const struct sp133_catalog_binding *binding, enum reverse_retention_mode *mode)
{
    const uint8_t *p = wire->bytes;
    const char magic[] = "STYRPOL1";
    if (wire->seen != REVERSE_POLICY_BYTES ||
        rev169_get(p + 28, 4) != rev169_crc(p, 28)) return false;
    for (unsigned i = 0; i < 8; ++i) if (p[i] != (uint8_t)magic[i]) return false;
    if (rev169_get(p + 8, 8) != binding->account ||
        rev169_get(p + 16, 8) != binding->profile) return false;
    const uint64_t value = rev169_get(p + 24, 4);
    if (value > REVERSE_RETENTION_DISABLED ||
        !reverse_retention_valid((enum reverse_retention_mode)value)) return false;
    *mode = (enum reverse_retention_mode)value;
    return true;
}

static __attribute__((noinline)) enum po64_status reverse_policy_query(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_policy_request *request = context;
    enum po64_status status = authorize(fs, users, binding, at);
    if (status != PO64_OK) return status;
    struct sd64_key name;
    struct po64_row row;
    status = reverse_policy_key(fs, &at, binding, false, &name);
    if (status == PO64_OK) status = po159_lookup(fs, at, &name, &row);
    const bool present = status == PO64_OK;
    enum reverse_retention_mode current = REVERSE_RETENTION_UNLIMITED;
    if (present) {
        struct reverse_policy_wire wire = {0};
        if (row.entry.kind != SD64_FILE || row.bytes != REVERSE_POLICY_BYTES)
            return PO64_CORRUPT;
        status = po132_read_record(fs, at, &row, reverse_policy_sink, &wire);
        if (status != PO64_OK) return status;
        if (!reverse_policy_decode(&wire, binding, &current)) return PO64_CORRUPT;
    } else if (status != PO64_END) {
        return status;
    }
    if (!request->write) {
        request->result = current;
        return PO64_OK;
    }
    if (current != request->expected) return PO64_STALE;
    if (current == request->desired) return PO64_OK;

    /* Before crossing a disabled interval, retire old undo claims with
     * an ordinary durable barrier, but preserve all history and payloads.
     * If publishing the setting fails afterwards, the conservative
     * barrier remains; never allow an unsafe undo on recovery. */
    if (current == REVERSE_RETENTION_DISABLED ||
        request->desired == REVERSE_RETENTION_DISABLED) {
        struct rev173_summary history;
        status = rev173_scan(fs, users, at, binding->account,
                             binding->profile, &history);
        if (status != PO64_OK) return status;
        if (history.pending.id) return PO64_BUSY;
        if (history.latest.id) {
            if (history.last_id == UINT64_MAX) return PO64_FULL;
            const struct rev169_record marker = {
                .id = history.last_id + 1,
                .account = binding->account, .profile = binding->profile,
                .volume_hi = history.latest.volume_hi,
                .volume_lo = history.latest.volume_lo,
                .phase = REV169_BARRIER,
            };
            status = rev170_save(fs, users, at, &marker, 0);
            if (status != PO64_OK) return status;
            if (po64_snapshot(fs, &at) != PO64_OK) return PO64_UNCERTAIN;
            if (present) {
                struct po64_row actual;
                status = po159_lookup(fs, at, &name, &actual);
                if (status != PO64_OK || !same_row(&row, &actual))
                    return PO64_UNCERTAIN;
            }
        }
    }

    struct reverse_policy_wire wire = {0};
    const char magic[] = "STYRPOL1";
    for (unsigned i = 0; i < 8; ++i) wire.bytes[i] = (uint8_t)magic[i];
    rev169_put(wire.bytes + 8, binding->account, 8);
    rev169_put(wire.bytes + 16, binding->profile, 8);
    rev169_put(wire.bytes + 24, request->desired, 4);
    rev169_put(wire.bytes + 28, rev169_crc(wire.bytes, 28), 4);
    if (!present) {
        status = reverse_policy_key(fs, &at, binding, true, &name);
        if (status != PO64_OK) return status;
        return po64_create_file(fs, at, &name, REVERSE_POLICY_BYTES,
                                reverse_policy_source, &wire, &row);
    }
    const uint64_t principal = UINT64_C(0x5300000000000223);
    uint64_t token;
    status = po64_grant_access(fs, principal, &name, row.entry.target,
                               row.revision, PO64_WRITE, &token);
    if (status != PO64_OK) return status;
    status = po64_write(fs, principal, token, REVERSE_POLICY_BYTES,
                        reverse_policy_source, &wire);
    if (status != PO64_OK) (void)po64_revoke(fs, principal, token);
    return status;
}

static enum po64_status reverse_read_policy(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    enum reverse_retention_mode *out)
{
    struct reverse_policy_request request = {0};
    enum po64_status status = reverse_policy_query(fs, users, binding, at, &request);
    if (status == PO64_OK) *out = request.result;
    return status;
}

enum po64_status reverse_scoped_retention_get(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    enum reverse_retention_mode *out)
{
    if (!out) return PO64_INVALID;
    if (!po64_snapshot_available(fs, at)) return PO64_STALE;
    struct reverse_policy_request request = {0};
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                    reverse_policy_query, &request);
    if (status == PO64_OK) *out = request.result;
    return status;
}

enum po64_status reverse_scoped_retention_set(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    enum reverse_retention_mode expected, enum reverse_retention_mode desired,
    bool confirmed)
{
    if (!reverse_retention_valid(expected) || !reverse_retention_valid(desired))
        return PO64_INVALID;
    if (!confirmed) return PO64_CANCELLED;
    if (!po64_snapshot_available(fs, at)) return PO64_STALE;
    struct reverse_policy_request request = {
        .expected = expected, .desired = desired, .write = true,
    };
    return scoped(fs, users, binding, at.sequence, reverse_policy_query, &request);
}

/* Evaluate the stored policy and the canonical history in one protected
 * snapshot. No expiry marker, payload mutation or journal write occurs. */
static __attribute__((noinline)) enum po64_status reverse_expiry_scan(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_expiry_review *review = context;
    struct reverse_policy_request policy = {0};
    enum po64_status status = reverse_policy_query(
        fs, users, binding, at, &policy);
    if (status != PO64_OK) {
        return status;
    }
    if (policy.result != REVERSE_RETENTION_WEEK) {
        return PO64_DENIED;
    }

    struct rev173_summary history;
    status = rev173_scan(fs, users, at, binding->account,
                         binding->profile, &history);
    if (status != PO64_OK) {
        return status;
    }
    if (history.pending.id) {
        return PO64_BUSY;
    }
    review->history.sequence = at.sequence;
    review->history.last_id = history.last_id;
    review->history.clear_id = history.clear_id;
    if (!history.count) {
        return PO64_OK;
    }

    uint64_t journal;
    status = rev170_profile_dir(fs, &at, binding->account,
                                binding->profile, false, &journal);
    if (status != PO64_OK) {
        return status;
    }
    bool prefix_open = true;
    uint64_t previous_time = 0;
    for (uint64_t ordinal = 0; ordinal < history.count; ++ordinal) {
        struct sd64_key key = {.parent = journal, .length = 16};
        rev170_hex(key.name, history.clear_id + ordinal + 1);
        struct po64_row row;
        status = po159_lookup(fs, at, &key, &row);
        if (status != PO64_OK) {
            return status;
        }
        struct rev169_record record;
        status = rev173_checked_row(fs, at, &row, binding->account,
                                    binding->profile, &record);
        if (status != PO64_OK) {
            return status;
        }
        /* Even a later, ineligible record may expose a backwards clock.
         * Do not return an earlier partial result in that case. */
        if (record.created_at) {
            if (record.created_at > review->now ||
                record.created_at < previous_time) {
                return PO64_STALE;
            }
            previous_time = record.created_at;
        }
        if (!prefix_open) {
            continue;
        }
        const struct rev175_volume_id volume = review->history.volume;
        if (record.volume_hi != volume.hi || record.volume_lo != volume.lo ||
            !reverse_retention_expired(policy.result, record.created_at,
                                       review->now)) {
            prefix_open = false;
            continue;
        }
        review->through_id = record.id;
        ++review->eligible_count;
    }
    return po64_snapshot_available(fs, at) ? PO64_OK : PO64_STALE;
}

enum po64_status reverse_scoped_expiry_review(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, bool trusted_utc, uint64_t now,
    struct reverse_expiry_review *out)
{
    if (!out || !binding || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!trusted_utc || !now) {
        return PO64_DENIED;
    }
    if (!po64_snapshot_available(fs, at)) {
        return PO64_STALE;
    }
    struct reverse_expiry_review review = {
        .history = {.binding = *binding, .volume = volume},
        .now = now,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                    reverse_expiry_scan, &review);
    if (status == PO64_OK) {
        *out = review;
    }
    return status;
}

struct reverse_expiry_commit_request {
    struct reverse_expiry_review current;
    const struct reverse_expiry_review *expected;
    uint64_t retired_through;
};

static enum po64_status reverse_publish_expiry(
    struct po64_service *, const struct usr_runtime *,
    const struct sp133_catalog_binding *, struct po64_snapshot,
    const struct reverse_expiry_review *, uint64_t *);

static __attribute__((noinline)) enum po64_status reverse_commit_expiry(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_expiry_commit_request *request = context;
    struct reverse_expiry_review *current = &request->current;
    const struct reverse_expiry_review *expected = request->expected;
    enum po64_status status = reverse_expiry_scan(fs, users, binding, at, current);
    if (status != PO64_OK) {
        return status;
    }
    if (current->history.last_id != expected->history.last_id ||
        current->history.clear_id != expected->history.clear_id ||
        current->through_id != expected->through_id ||
        current->eligible_count != expected->eligible_count) {
        return PO64_STALE;
    }
    return reverse_publish_expiry(fs, users, binding, at, current,
                                  &request->retired_through);
}

static __attribute__((noinline)) enum po64_status reverse_publish_expiry(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    const struct reverse_expiry_review *current, uint64_t *retired_through)
{
    if (!current->eligible_count) {
        return PO64_END;
    }
    if (current->history.last_id == UINT64_MAX) {
        return PO64_FULL;
    }

    /* Publishing the boundary precedes reclaiming any bytes. The marker's
     * own ID does not fence fresh actions between the target and the tail. */
    const struct rev169_record marker = {
        .id = current->history.last_id + 1,
        .account = binding->account,
        .profile = binding->profile,
        .volume_hi = current->history.volume.hi,
        .volume_lo = current->history.volume.lo,
        .object = current->through_id,
        .phase = REV169_EXPIRE,
        .created_at = current->now,
    };
    enum po64_status status = rev170_save(fs, users, at, &marker, 0);
    if (status == PO64_OK) {
        *retired_through = current->through_id;
    }
    return status;
}

enum po64_status reverse_scoped_expiry_commit(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, bool trusted_utc, uint64_t now,
    const struct reverse_expiry_review *review, uint64_t *retired_through)
{
    if (!review || !retired_through || !binding || (!volume.hi && !volume.lo)) {
        return PO64_INVALID;
    }
    if (!trusted_utc || !now) {
        return PO64_DENIED;
    }
    if (now < review->now || !review->now ||
        !po64_snapshot_available(fs, at) ||
        !reverse_management_review_matches(&review->history, binding,
                                           volume, at.sequence)) {
        return PO64_STALE;
    }
    const struct reverse_expiry_review expected = *review;
    struct reverse_expiry_commit_request request = {
        .current = {.history = {.binding = *binding, .volume = volume}, .now = now},
        .expected = &expected,
    };
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                    reverse_commit_expiry, &request);
    if (status == PO64_OK) {
        *retired_through = request.retired_through;
    }
    return status;
}

/* No queued destructive authority survives a policy/session change.
 * A caller may invoke this at a later safe point with a fresh snapshot
 * and a new trusted time sample, including after a cold boot. */
struct reverse_maintenance_request {
    struct rev175_volume_id volume;
    uint64_t now;
    struct reverse_maintenance_result result;
};

static __attribute__((noinline)) enum po64_status reverse_weekly_step(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    void *context)
{
    struct reverse_maintenance_request *request = context;
    struct reverse_expiry_review review = {
        .history = {.binding = *binding, .volume = request->volume},
        .now = request->now,
    };
    enum po64_status status = reverse_expiry_scan(fs, users, binding, at, &review);
    if (status != PO64_OK) return status;

    struct rev173_summary history;
    status = rev173_scan(fs, users, at, binding->account, binding->profile, &history);
    if (status != PO64_OK) return status;
    const bool cleanup_pending = history.first_id &&
        (history.first_id < history.clear_id ||
         (history.first_id == history.clear_id && history.clear_inclusive));
    if (cleanup_pending) {
        /* Do not silently resume an explicitly stopped manual clear.
         * Only a dated automatic expiry marker authorizes this route. */
        if (!history.clear_inclusive) return PO64_BUSY;
        struct reverse_clear_request clear = {
            .volume = request->volume, .expected = history.clear_id,
        };
        status = reverse_clear_oldest(fs, users, binding, at, &clear);
        if (status == PO64_OK) {
            request->result.retired_through = history.clear_id;
            request->result.reclaimed_bytes = clear.result;
        }
        return status;
    }

    status = reverse_publish_expiry(fs, users, binding, at, &review,
                                    &request->result.retired_through);
    if (status == PO64_OK) request->result.boundary_published = true;
    return status;
}

enum po64_status reverse_scoped_weekly_step(
    struct po64_service *fs, const struct usr_runtime *users,
    const struct sp133_catalog_binding *binding, struct po64_snapshot at,
    struct rev175_volume_id volume, bool trusted_utc, uint64_t now,
    struct reverse_maintenance_result *out)
{
    if (!out || !binding || (!volume.hi && !volume.lo)) return PO64_INVALID;
    if (!trusted_utc || !now) return PO64_DENIED;
    if (!po64_snapshot_available(fs, at)) return PO64_STALE;
    struct reverse_maintenance_request request = {.volume = volume, .now = now};
    enum po64_status status = scoped(fs, users, binding, at.sequence,
                                    reverse_weekly_step, &request);
    if (status == PO64_OK) *out = request.result;
    return status;
}
