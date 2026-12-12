#include <styleos/stylefs_paged_pair64.h>
#include <styleos/crc32.h>
static bool sep(const void *a,size_t n,const void *b,size_t m){
 return a&&b&&n<=UINTPTR_MAX-(uintptr_t)a&&m<=UINTPTR_MAX-(uintptr_t)b&&
 ((uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a);
}
static uint32_t digest(uint32_t c,const uint8_t *p,size_t n){return style_crc32_update(c,p,n);}
static enum pp64_status ip(enum ip64_status r){
 switch(r){
 case IP64_OK:return PP64_OK;case IP64_FULL:return PP64_FULL;case IP64_IO:return PP64_IO;
 case IP64_UNCERTAIN:return PP64_UNCERTAIN;case IP64_CANCELLED:return PP64_CANCELLED;
 case IP64_CORRUPT:return PP64_CORRUPT;default:return PP64_INVALID;
 }
}
static enum pp64_status dc(enum dc64_status r){
 switch(r){
 case DC64_OK:return PP64_OK;case DC64_FULL:return PP64_FULL;case DC64_IO:return PP64_IO;
 case DC64_UNCERTAIN:return PP64_UNCERTAIN;case DC64_CORRUPT:return PP64_CORRUPT;
 default:return PP64_INVALID;
 }
}
static bool args(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,const struct sd64_key *key){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs)return false;
 const void *p[]={b,l,w,a,runs,key};size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,sizeof *key};
 for(unsigned i=0;i<6;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return false;
 for(unsigned i=0;i<6;i++)if(i!=0&&!bs_external(b,p[i],n[i]))return false;
 return sd64_key_valid(key);
}
static enum pp64_status check_key(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 const struct sd64_key *key,uint64_t id,uint64_t rev){
 uint64_t found=0;uint8_t kind=0;struct dc64_state *d=&w->pair.dir;
 enum sd64_status rc=d->count?sd64_lookup(b,l->owner,l->dir,&d->root,key,w->pair.dw.page,&found,&kind):SD64_MISSING;
 if(rc==SD64_IO)return PP64_IO;
 if(rc!=SD64_OK&&rc!=SD64_MISSING)return PP64_CORRUPT;
 if(!rev)return rc==SD64_MISSING?PP64_OK:PP64_INVALID;
 if(rc!=SD64_OK||found!=id||kind!=SD64_FILE)return PP64_INVALID;
 struct sfs64_file f;enum ip64_status ir=ip64_stat(b,l->owner,l->inode,&w->pair.inode.root,id,&w->pair.iw,&f);
 if(ir!=IP64_OK)return ip(ir);
 return f.revision==rev?PP64_OK:PP64_INVALID;
}
struct merge {
 struct bs_service *b;const struct pp64_layout *l;struct pp64_stream_workspace *w;
 const struct dc64_node *nodes;size_t count,at,manifest_len;
 struct ip64_root old;
 uint64_t id;bool added;
 enum pp64_status error;
};
static bool next(void *ctx,uint64_t ordinal,uint8_t *out,size_t cap,size_t *n){
 (void)ordinal;struct merge *m=ctx;
 while(m->at<m->count&&m->nodes[m->at].kind!=SD64_FILE)m->at++;
 uint64_t id=m->at<m->count?m->nodes[m->at].id:UINT64_MAX;
 if(!m->added&&(m->at==m->count||m->id<=id)){
  if(m->at<m->count&&id==m->id)m->at++;
  if(m->manifest_len>cap){m->error=PP64_FULL;return false;}
  *n=m->manifest_len;
  for(size_t i=0;i<*n;i++)out[i]=m->w->manifest[i];
  m->added=true;return true;
 }
 if(m->at==m->count){m->error=PP64_CORRUPT;return false;}
 size_t len=0;
 enum ip64_status rc=ip64_export(m->b,m->l->owner,m->l->inode,&m->old,id,&m->w->source,&len);
 if(rc!=IP64_OK){m->error=ip(rc);return false;}
 if(len>cap){m->error=PP64_FULL;return false;}
 for(size_t i=0;i<len;i++)out[i]=m->w->source.map[i];
 *n=len;m->at++;return true;
}
/* Validate the immutable fence before any workspace mutation or recovery.
 * A caller may not alias the fence to a scratch array that mount overwrites. */
static bool fence_span(struct sfs64_inventory hold,const struct pp64_layout *l,
 const void *const *p,const size_t *n,unsigned count){
 if(!l||hold.count>SIZE_MAX/sizeof *hold.runs||(hold.count&&!hold.runs))return false;
 if(!hold.count)return true;
 for(unsigned i=0;i<count;i++)if(!sep(p[i],n[i],hold.runs,hold.count*sizeof *hold.runs))return false;
 uint64_t end=l->data_start;
 for(size_t i=0;i<hold.count;i++){
  struct sfs64_run r=hold.runs[i];
  if(!r.sectors||r.first<end||r.first>=l->data_sectors||r.sectors>l->data_sectors-r.first)return false;
  end=r.first+r.sectors;
 }
 return true;
}
enum pp64_status pp130_put_fenced(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *key,uint64_t id,uint64_t rev,uint64_t bytes,
 pp64_source source,void *ctx,struct pp64_pair *out){
 if(!args(b,l,w,a,cap,current,rcap,key)||!expected||id<=1||rev==UINT64_MAX||(bytes&&!source)||
    !sep(previous,rcap*sizeof *previous,w,sizeof *w)||!sep(previous,rcap*sizeof *previous,key,sizeof *key)||
    !sep(previous,rcap*sizeof *previous,out,sizeof *out)||
    !sep(out,sizeof *out,w,sizeof *w)||!sep(out,sizeof *out,key,sizeof *key)||
    !bs_external(b,out,sizeof *out)||!sep(out,sizeof *out,l,sizeof *l)||
    !sep(out,sizeof *out,a,cap*sizeof *a)||!sep(out,sizeof *out,current,rcap*sizeof *current))return PP64_INVALID;
 const void *spans[]={b,l,w,a,current,previous,key,out};
 size_t lengths[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *current,rcap*sizeof *previous,sizeof *key,sizeof *out};
 if(!bs_external(b,previous,rcap*sizeof *previous)||!fence_span(hold,l,spans,lengths,8))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 rc=pp64_prepare(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 if(!rev&&pair.id_floor){
  if(pair.id_floor==UINT64_MAX)return PP64_FULL;
  if(id!=pair.id_floor+1)return PP64_INVALID;
 }
 if(expected==UINT64_MAX||pair.inode_epoch==UINT64_MAX||(!rev&&pair.dir_epoch==UINT64_MAX))return PP64_FULL;
 bool parent=key->parent==1,used=false;
 for(size_t i=0;i<(size_t)w->pair.dir.count;i++){
  if(a[i].id==id)used=true;
  if(a[i].id==key->parent&&a[i].kind==SD64_DIRECTORY)parent=true;
 }
 if(!parent||used!=(rev!=0))return PP64_INVALID;
 if(!rev&&w->pair.dir.count>=cap)return PP64_FULL;
 rc=check_key(b,l,w,key,id,rev);if(rc!=PP64_OK)return rc;
 size_t nr=0;
 rc=pp130_plan_fenced(b,l,&w->pair,a,cap,current,previous,rcap,expected,hold,bytes,w->plan,PP64_FILE_RUNS,&nr);
 if(rc!=PP64_OK)return rc;
 struct sfs64_file f={id,rev+1,bytes,0};size_t len=sfs64_map_length(nr);
 if(!len||len>sizeof w->manifest||!sfs64_map_encode(w->manifest,len,f,l->data_sectors,l->data_start,w->plan,nr))return PP64_CORRUPT;
 struct sfs64_map map;
 if(!sfs64_map_decode(w->manifest,len,l->data_sectors,l->data_start,&map))return PP64_CORRUPT;
 uint32_t sum=UINT32_MAX;
 for(uint64_t at=0;at<bytes;){
  uint64_t left=bytes-at;size_t n=left>sizeof w->transfer?sizeof w->transfer:(size_t)left;
  if(!source(ctx,at,w->transfer,n))return PP64_CANCELLED;
  size_t done=0;
  while(done<n){
   struct sfs_extent64 e;uint64_t local;size_t take=0,written=0;
   if(!sfs64_map_chunk(&map,at+done,n-done,&e,&local,&take))return PP64_CORRUPT;
   if(sfs64_stage_window(b,l->owner,l->data,e,local,w->transfer+done,take,&written)!=BS_OK||written!=take)return PP64_UNCERTAIN;
   for(size_t k=0;k<take;k+=512){
    uint8_t check[512];if(bs_read_sector(b,l->owner,l->data,e.first+local/512+k/512,check)!=BS_OK)return PP64_UNCERTAIN;
    size_t used_bytes=take-k<512?take-k:512;
    for(size_t j=0;j<512;j++)if(check[j]!=(j<used_bytes?w->transfer[done+k+j]:0))return PP64_UNCERTAIN;
   }
   done+=take;
  }
  sum=digest(sum,w->transfer,n);at+=n;
 }
 f.checksum=~sum;
 if(!sfs64_map_encode(w->manifest,len,f,l->data_sectors,l->data_start,w->plan,nr))return PP64_CORRUPT;
 struct ir64_state *inode=&w->pair.inode;
 if(!rev&&inode->root.files==UINT64_MAX)return PP64_FULL;
 struct merge m={.b=b,.l=l,.w=w,.nodes=a,.count=(size_t)w->pair.dir.count,
  .manifest_len=len,.old=inode->root,.id=id,.error=PP64_OK};
 enum ip64_status ir=ir64_publish(inode,&w->pair.iw,current,rcap,inode->root.files+(rev?0:1),next,&m);
 if(ir!=IP64_OK)return ir==IP64_CANCELLED&&m.error!=PP64_OK?m.error:ip(ir);
 uint64_t de=pair.dir_epoch;
 if(!rev){
  struct dc64_edit e={.op=DC64_CREATE,.entry={*key,id,SD64_FILE}};
  enum dc64_status dr=dc64_hierarchy_apply(&w->pair.dir,&w->pair.dw,a,cap,&e);
  if(dr!=DC64_OK)return dc(dr);
  de=w->pair.dir.epoch;
 }
 return pp64_commit(b,l,&w->pair,a,cap,current,rcap,expected,de,inode->root.epoch,out);
}
enum pp64_status pp64_put(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,const struct sd64_key *key,uint64_t id,uint64_t rev,uint64_t bytes,
 pp64_source source,void *ctx,struct pp64_pair *out){
 return pp130_put_fenced(b,l,w,a,cap,current,previous,rcap,expected,(struct sfs64_inventory){0},key,id,rev,bytes,source,ctx,out);
}
/* Validated roots are borrowed only during an exclusive synchronous read. */
enum pp64_status pp132_read_mounted(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 const struct pp64_pair *pair,const struct sd64_key *key,uint64_t id,uint64_t rev,pp64_sink sink,void *ctx){
 if(!b||!l||!w||!pair||!key||!id||id<=1||!rev||!sink||!sd64_key_valid(key)||
    !w->pair.dir.valid||!w->pair.inode.valid||w->pair.dir.epoch!=pair->dir_epoch||
    w->pair.inode.root.epoch!=pair->inode_epoch||w->pair.dir.block!=b||w->pair.inode.block!=b||
    w->pair.dir.owner!=l->owner||w->pair.inode.owner!=l->owner||
    w->pair.dir.token!=l->dir||w->pair.inode.token!=l->inode)return PP64_INVALID;
 enum pp64_status rc=check_key(b,l,w,key,id,rev);if(rc!=PP64_OK)return rc;
 size_t len=0;enum ip64_status ir=ip64_export(b,l->owner,l->inode,&w->pair.inode.root,id,&w->source,&len);
 if(ir!=IP64_OK)return ip(ir);
 struct sfs64_map map;
 if(!sfs64_map_decode(w->source.map,len,l->data_sectors,l->data_start,&map))return PP64_CORRUPT;
 uint32_t sum=UINT32_MAX;
 for(uint64_t at=0;at<map.file.bytes;){
  uint64_t left=map.file.bytes-at;size_t n=left>sizeof w->transfer?sizeof w->transfer:(size_t)left;
  size_t done=0;
  while(done<n){
   struct sfs_extent64 e;uint64_t local;size_t take=0,got=0;
   if(!sfs64_map_chunk(&map,at+done,n-done,&e,&local,&take))return PP64_CORRUPT;
   if(sfs64_read_window(b,l->owner,l->data,e,local,w->transfer+done,take,&got)!=BS_OK||got!=take)return PP64_IO;
   done+=take;
  }
  sum=digest(sum,w->transfer,n);
  if(!sink(ctx,at,w->transfer,n))return PP64_CANCELLED;
  at+=n;
 }
 return ~sum==map.file.checksum?PP64_OK:PP64_CORRUPT;
}

static enum pp64_status get_record(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,const struct pp64_pair *exact,const struct sd64_key *key,uint64_t id,uint64_t rev,pp64_sink sink,void *ctx){
 if(!args(b,l,w,a,cap,runs,rcap,key)||!expected||id<=1||!rev||!sink)return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected||(exact&&(pair.dir_epoch!=exact->dir_epoch||pair.inode_epoch!=exact->inode_epoch||pair.slot!=exact->slot||pair.id_floor!=exact->id_floor)))return PP64_INVALID;
 return pp132_read_mounted(b,l,w,&pair,key,id,rev,sink,ctx);
}

enum pp64_status pp64_get(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,const struct sd64_key *key,uint64_t id,uint64_t rev,pp64_sink sink,void *ctx){
 return get_record(b,l,w,a,cap,runs,rcap,expected,0,key,id,rev,sink,ctx);
}
enum pp64_status pp132_get_exact(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,const struct pp64_pair *exact,
 const struct sd64_key *key,uint64_t id,uint64_t rev,pp64_sink sink,void *ctx){
 if(!exact)return PP64_INVALID;
 struct pp64_pair expected=*exact;
 return get_record(b,l,w,a,cap,runs,rcap,expected.sequence,&expected,key,id,rev,sink,ctx);
}

static void pp96_wipe(void *p,size_t n){
 volatile uint8_t *v=p;while(n--)*v++=0;
}
enum pp64_status pp96_begin(struct pp96_reader *r,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,const struct sd64_key *key,uint64_t id,uint64_t rev){
 if(!r||r->active||r->busy||!args(b,l,w,a,cap,runs,rcap,key)||!expected||id<=1||!rev||
    !bs_external(b,r,sizeof *r)||!sep(r,sizeof *r,l,sizeof *l)||!sep(r,sizeof *r,w,sizeof *w)||
    !sep(r,sizeof *r,a,cap*sizeof *a)||!sep(r,sizeof *r,runs,rcap*sizeof *runs)||
    !sep(r,sizeof *r,key,sizeof *key))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 rc=check_key(b,l,w,key,id,rev);if(rc!=PP64_OK)return rc;
 size_t len=0;
 enum ip64_status ir=ip64_export(b,l->owner,l->inode,&w->pair.inode.root,id,&w->source,&len);
 if(ir!=IP64_OK)return ip(ir);
 struct sfs64_map map;
 if(len>sizeof r->manifest||!sfs64_map_decode(w->source.map,len,l->data_sectors,l->data_start,&map)||
    map.file.id!=id||map.file.revision!=rev)return PP64_CORRUPT;
 pp96_wipe(r,sizeof *r);r->block=b;r->layout=*l;r->map_bytes=len;r->crc=UINT32_MAX;
 for(size_t i=0;i<len;++i)r->manifest[i]=w->source.map[i];
 r->active=true;return PP64_OK;
}
enum pp64_status pp96_cancel(struct pp96_reader *r){
 if(!r||!r->active||r->busy)return PP64_INVALID;
 pp96_wipe(r,sizeof *r);return PP64_CANCELLED;
}
enum pp64_status pp96_step(struct pp96_reader *r,pp64_sink sink,void *ctx,bool *done){
 if(!r||!r->active||r->busy||!sink||!sep(done,sizeof *done,r,sizeof *r)||
    !bs_external(r->block,done,sizeof *done))return PP64_INVALID;
 r->busy=true;
 struct sfs64_map map;
 enum pp64_status rc=PP64_OK;
 uint8_t part[BS_SECTOR_BYTES];
 if(r->map_bytes>sizeof r->manifest||
    !sfs64_map_decode(r->manifest,r->map_bytes,r->layout.data_sectors,r->layout.data_start,&map)||
    r->offset>map.file.bytes){rc=PP64_CORRUPT;goto finish;}
 for(unsigned budget=0;budget<PP96_STEP_SECTORS&&r->offset<map.file.bytes;++budget){
  uint64_t left=map.file.bytes-r->offset,local=0;
  size_t wanted=left>sizeof part?sizeof part:(size_t)left,take=0,got=0;
  struct sfs_extent64 extent;
  if(!sfs64_map_chunk(&map,r->offset,wanted,&extent,&local,&take)||local%BS_SECTOR_BYTES){
   rc=PP64_CORRUPT;goto finish;
  }
  if(sfs64_read_window(r->block,r->layout.owner,r->layout.data,extent,local,part,take,&got)!=BS_OK||got!=take){
   rc=PP64_IO;goto finish;
  }
  r->crc=digest(r->crc,part,take);
  if(!sink(ctx,r->offset,part,take)){rc=PP64_CANCELLED;goto finish;}
  r->offset+=take;
 }
 if(r->offset<map.file.bytes){
  pp96_wipe(part,sizeof part);r->busy=false;*done=false;return PP64_OK;
 }
 if(~r->crc!=map.file.checksum)rc=PP64_CORRUPT;
finish:
 pp96_wipe(part,sizeof part);pp96_wipe(r,sizeof *r);
 if(rc==PP64_OK)*done=true;
 return rc;
}

static enum pp64_status writer_begin(struct pp98_writer *r,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,
 struct sfs64_run *previous,size_t rcap,uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *key,
 uint64_t id,uint64_t rev,uint64_t bytes,bool create){
 if(!r||r->active||r->busy||!args(b,l,w,a,cap,current,rcap,key)||
    !expected||id<=1||rev==UINT64_MAX||create!=(rev==0))return PP64_INVALID;
 const void *p[]={r,b,l,w,a,current,previous,key};
 size_t n[]={sizeof *r,sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *current,
             rcap*sizeof *previous,sizeof *key};
 for(unsigned i=0;i<8;++i)for(unsigned j=0;j<i;++j)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<8;++i)if(i!=1&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(!fence_span(hold,l,p,n,8))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 if(expected==UINT64_MAX||pair.inode_epoch==UINT64_MAX||(create&&pair.dir_epoch==UINT64_MAX))return PP64_FULL;
 rc=pp64_prepare(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 if(create){
  if(!pair.id_floor)return PP64_INVALID;
  if(pair.id_floor==UINT64_MAX||w->pair.dir.count>=cap||w->pair.inode.root.files==UINT64_MAX)return PP64_FULL;
  if(id!=pair.id_floor+1)return PP64_INVALID;
  bool parent=key->parent==1;
  for(size_t i=0;i<(size_t)w->pair.dir.count;++i){
   if(a[i].id==id)return PP64_INVALID;
   if(a[i].id==key->parent&&a[i].kind==SD64_DIRECTORY)parent=true;
  }
  if(!parent)return PP64_INVALID;
 }
 rc=check_key(b,l,w,key,id,rev);if(rc!=PP64_OK)return rc;
 size_t nr=0;
 rc=pp130_plan_fenced(b,l,&w->pair,a,cap,current,previous,rcap,expected,hold,bytes,w->plan,PP64_FILE_RUNS,&nr);
 if(rc!=PP64_OK)return rc;
 struct sfs64_file f={id,rev+1,bytes,0};size_t len=sfs64_map_length(nr);
 if(!len||len>sizeof w->manifest||!sfs64_map_encode(w->manifest,len,f,l->data_sectors,l->data_start,w->plan,nr))
  return PP64_CORRUPT;
 pp96_wipe(r,sizeof *r);
 r->block=b;r->layout=*l;r->work=w;r->nodes=a;r->node_cap=cap;r->current=current;r->run_cap=rcap;
 r->pair=pair;r->file=f;r->map_bytes=len;r->run_count=nr;r->crc=UINT32_MAX;r->active=true;
 r->create=create;if(create)r->destination=*key;
 return PP64_OK;
}
enum pp64_status pp130_begin_fenced(struct pp98_writer *r,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,
 struct sfs64_run *previous,size_t rcap,uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *key,
 uint64_t id,uint64_t rev,uint64_t bytes){
 return writer_begin(r,b,l,w,a,cap,current,previous,rcap,expected,hold,key,id,rev,bytes,false);
}
enum pp64_status pp98_begin(struct pp98_writer *r,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,
 struct sfs64_run *previous,size_t rcap,uint64_t expected,const struct sd64_key *key,
 uint64_t id,uint64_t rev,uint64_t bytes){
 return pp130_begin_fenced(r,b,l,w,a,cap,current,previous,rcap,expected,(struct sfs64_inventory){0},key,id,rev,bytes);
}
enum pp64_status pp98_cancel(struct pp98_writer *r){
 if(!r||!r->active||r->busy)return PP64_INVALID;
 pp96_wipe(r,sizeof *r);return PP64_CANCELLED;
}
static bool writer_span(struct pp98_writer *r,const void *p,size_t n){
 return sep(p,n,r,sizeof *r)&&bs_external(r->block,p,n)&&
  sep(p,n,r->work,sizeof *r->work)&&sep(p,n,r->nodes,r->node_cap*sizeof *r->nodes)&&
  sep(p,n,r->current,r->run_cap*sizeof *r->current);
}
static enum pp64_status writer_step(struct pp98_writer *r,pp64_source source,void *ctx,bool *done,unsigned sectors){
 if(!r||!r->active||r->busy||!writer_span(r,done,sizeof *done)||
    (r->file.bytes&&!source))return PP64_INVALID;
 r->busy=true;enum pp64_status rc=PP64_OK;
 struct sfs64_map map;
 uint8_t part[BS_SECTOR_BYTES],check[BS_SECTOR_BYTES];
 if(r->map_bytes>sizeof r->work->manifest||
    !sfs64_map_decode(r->work->manifest,r->map_bytes,r->layout.data_sectors,r->layout.data_start,&map)||
    map.file.id!=r->file.id||map.file.revision!=r->file.revision||
    map.file.bytes!=r->file.bytes||r->offset>r->file.bytes){rc=PP64_CORRUPT;goto end;}
 for(unsigned budget=0;budget<sectors&&r->offset<r->file.bytes;++budget){
  uint64_t left=r->file.bytes-r->offset,local=0;
  size_t wanted=left>sizeof part?sizeof part:(size_t)left,take=0,written=0;
  struct sfs_extent64 extent;
  if(!sfs64_map_chunk(&map,r->offset,wanted,&extent,&local,&take)||local%BS_SECTOR_BYTES){
   rc=PP64_CORRUPT;goto end;
  }
  if(!source(ctx,r->offset,part,take)){rc=PP64_CANCELLED;goto end;}
  if(sfs64_stage_window(r->block,r->layout.owner,r->layout.data,extent,local,part,take,&written)!=BS_OK||
     written!=take||bs_read_sector(r->block,r->layout.owner,r->layout.data,extent.first+local/512,check)!=BS_OK){
   rc=PP64_UNCERTAIN;goto end;
  }
  for(size_t i=0;i<sizeof check;++i)if(check[i]!=(i<take?part[i]:0)){rc=PP64_UNCERTAIN;goto end;}
  r->crc=digest(r->crc,part,take);r->offset+=take;
 }
end:
 pp96_wipe(part,sizeof part);pp96_wipe(check,sizeof check);
 r->busy=false;
 if(rc!=PP64_OK){pp96_wipe(r,sizeof *r);return rc;}
 *done=r->offset==r->file.bytes;return PP64_OK;
}
enum pp64_status pp98_step(struct pp98_writer *r,pp64_source source,void *ctx,bool *done){
 return writer_step(r,source,ctx,done,PP96_STEP_SECTORS);
}
enum pp64_status pp130_read_staged(struct pp98_writer *r,pp64_sink sink,void *ctx){
 if(!r||!r->active||r->busy||!sink||r->offset!=r->file.bytes)return PP64_INVALID;
 r->busy=true;
 struct sfs64_map map;enum pp64_status rc=PP64_CORRUPT;
 uint8_t part[512];uint32_t sum=UINT32_MAX;
 if(r->map_bytes>sizeof r->work->manifest||
    !sfs64_map_decode(r->work->manifest,r->map_bytes,r->layout.data_sectors,r->layout.data_start,&map)||
    map.file.id!=r->file.id||map.file.revision!=r->file.revision||map.file.bytes!=r->file.bytes)goto end;
 for(uint64_t at=0;at<map.file.bytes;){
  struct sfs_extent64 e;uint64_t local;size_t take=0,got=0;
  uint64_t left=map.file.bytes-at;size_t n=left>sizeof part?sizeof part:(size_t)left;
  if(!sfs64_map_chunk(&map,at,n,&e,&local,&take)||!take){rc=PP64_CORRUPT;goto end;}
  if(sfs64_read_window(r->block,r->layout.owner,r->layout.data,e,local,part,take,&got)!=BS_OK||got!=take){
   rc=PP64_IO;goto end;
  }
  sum=digest(sum,part,take);
  if(!sink(ctx,at,part,take)){rc=PP64_CANCELLED;goto end;}
  at+=take;
 }
 rc=sum==r->crc?PP64_OK:PP64_CORRUPT;
end:
 pp96_wipe(part,sizeof part);r->busy=false;return rc;
}
enum pp64_status pp130_checkpoint_inode(struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,struct pp64_pair *out){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs||!expected)return PP64_INVALID;
 const void *p[]={b,l,w,a,runs,out};
 size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,sizeof *out};
 for(unsigned i=0;i<6;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<6;i++)if(i!=0&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 if(expected==UINT64_MAX||pair.inode_epoch==UINT64_MAX)return PP64_FULL;
 rc=pp64_prepare(b,l,&w->pair,a,cap,runs,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 struct ir64_state *inode=&w->pair.inode;
 /* added=true: next() exports every existing map without replacement. */
 struct merge m={.b=b,.l=l,.w=w,.nodes=a,.count=(size_t)w->pair.dir.count,
  .old=inode->root,.added=true,.error=PP64_OK};
 enum ip64_status ir=ir64_publish(inode,&w->pair.iw,runs,rcap,inode->root.files,next,&m);
 if(ir!=IP64_OK)return ir==IP64_CANCELLED&&m.error!=PP64_OK?m.error:ip(ir);
 return pp64_commit(b,l,&w->pair,a,cap,runs,rcap,expected,pair.dir_epoch,inode->root.epoch,out);
}
enum pp64_status pp98_commit(struct pp98_writer *r,struct pp64_pair *out){
 if(!r||!r->active||r->busy||r->offset!=r->file.bytes||
    !writer_span(r,out,sizeof *out))return PP64_INVALID;
 r->busy=true;struct pp64_stream_workspace *w=r->work;
 struct sfs64_file f=r->file;f.checksum=~r->crc;
 enum pp64_status rc=PP64_CORRUPT;
 if(r->run_count>PP64_FILE_RUNS||r->map_bytes!=sfs64_map_length(r->run_count)||
    !sfs64_map_encode(w->manifest,r->map_bytes,f,r->layout.data_sectors,r->layout.data_start,w->plan,r->run_count))
  goto end;
 struct ir64_state *inode=&w->pair.inode;
 struct merge m={.b=r->block,.l=&r->layout,.w=w,.nodes=r->nodes,.count=(size_t)w->pair.dir.count,
  .manifest_len=r->map_bytes,.old=inode->root,.id=f.id,.error=PP64_OK};
 if(r->create&&inode->root.files==UINT64_MAX){rc=PP64_FULL;goto end;}
 enum ip64_status ir=ir64_publish(inode,&w->pair.iw,r->current,r->run_cap,inode->root.files+(r->create?1u:0u),next,&m);
 if(ir!=IP64_OK){rc=ir==IP64_CANCELLED&&m.error!=PP64_OK?m.error:ip(ir);goto end;}
 uint64_t de=r->pair.dir_epoch;
 if(r->create){
  struct dc64_edit e={.op=DC64_CREATE,.entry={r->destination,f.id,SD64_FILE}};
  enum dc64_status dr=dc64_hierarchy_apply(&w->pair.dir,&w->pair.dw,r->nodes,r->node_cap,&e);
  if(dr!=DC64_OK){rc=dc(dr);goto end;}
  de=w->pair.dir.epoch;
 }
 rc=pp64_commit(r->block,&r->layout,&w->pair,r->nodes,r->node_cap,r->current,r->run_cap,
    r->pair.sequence,de,inode->root.epoch,out);
end:
 pp96_wipe(r,sizeof *r);return rc;
}

struct omit {
 struct bs_service *b;const struct pp64_layout *l;struct pp64_stream_workspace *w;
 const struct dc64_node *nodes;size_t count,at;uint64_t id;
 struct ip64_root old;enum pp64_status error;
};
static bool without(void *ctx,uint64_t ordinal,uint8_t *out,size_t cap,size_t *n){
 (void)ordinal;struct omit *m=ctx;
 while(m->at<m->count&&(m->nodes[m->at].kind!=SD64_FILE||m->nodes[m->at].id==m->id))m->at++;
 if(m->at==m->count){m->error=PP64_CORRUPT;return false;}
 uint64_t id=m->nodes[m->at++].id;size_t len=0;
 enum ip64_status rc=ip64_export(m->b,m->l->owner,m->l->inode,&m->old,id,&m->w->source,&len);
 if(rc!=IP64_OK){m->error=ip(rc);return false;}
 if(len>cap){m->error=PP64_FULL;return false;}
 for(size_t i=0;i<len;i++)out[i]=m->w->source.map[i];
 *n=len;return true;
}
enum pp64_status pp64_edit(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,const struct dc64_edit *e,uint64_t rev,struct pp64_pair *out){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs||!expected)return PP64_INVALID;
 const void *p[]={b,l,w,a,runs,e,out};
 size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,sizeof *e,sizeof *out};
 for(unsigned i=0;i<7;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<7;i++)if(i!=0&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(!sd64_key_valid(&e->entry.key)||e->entry.target<=1||
    (e->entry.kind!=SD64_FILE&&e->entry.kind!=SD64_DIRECTORY)||
    (e->op!=DC64_CREATE&&e->op!=DC64_REMOVE&&e->op!=DC64_RENAME)||
    (e->op==DC64_CREATE&&e->entry.kind!=SD64_DIRECTORY)||
    (e->entry.kind==SD64_FILE?!rev:rev!=0)||
    (e->op==DC64_RENAME&&!sd64_key_valid(&e->destination)))return PP64_INVALID;
 struct pp64_pair cur;enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 rc=pp64_prepare(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 if(e->op==DC64_CREATE&&cur.id_floor){
  if(cur.id_floor==UINT64_MAX)return PP64_FULL;
  if(e->entry.target!=cur.id_floor+1)return PP64_INVALID;
 }
 bool deleting=e->op==DC64_REMOVE&&e->entry.kind==SD64_FILE;
 if(expected==UINT64_MAX||cur.dir_epoch==UINT64_MAX||(deleting&&cur.inode_epoch==UINT64_MAX))return PP64_FULL;
 if(e->entry.kind==SD64_FILE){
  rc=check_key(b,l,w,&e->entry.key,e->entry.target,rev);
  if(rc!=PP64_OK)return rc;
 }
 /* Delete a file map from the old, sorted validated node inventory.
  * The old directory and inode remain selected until the paired commit.
  * File remove cannot introduce hierarchy cycles or orphan children. */
 uint64_t ie=cur.inode_epoch;
 if(deleting){
  struct ir64_state *inode=&w->pair.inode;
  if(!inode->root.files)return PP64_CORRUPT;
  struct omit m={.b=b,.l=l,.w=w,.nodes=a,.count=(size_t)w->pair.dir.count,
   .id=e->entry.target,.old=inode->root,.error=PP64_OK};
  enum ip64_status ir=ir64_publish(inode,&w->pair.iw,runs,rcap,inode->root.files-1,without,&m);
  if(ir!=IP64_OK)return ir==IP64_CANCELLED&&m.error!=PP64_OK?m.error:ip(ir);
  ie=inode->root.epoch;
 }
 enum dc64_status dr=dc64_hierarchy_apply(&w->pair.dir,&w->pair.dw,a,cap,e);
 if(dr!=DC64_OK)return dc(dr);
 return pp64_commit(b,l,&w->pair,a,cap,runs,rcap,expected,w->pair.dir.epoch,ie,out);
}

/* Keys stay in sorted order: only the four directory targets change.
 * Both complete trees remain referenced until a separate cleanup commit. */
struct state_swap133 {
 struct dc64_state old;struct dc64_edit_workspace *w;
 const struct sd64_record *rows;unsigned seen;enum dc64_status error;
};
static bool state_swap_next133(void *ctx,uint64_t ordinal,struct sd64_record *out){
 struct state_swap133 *s=ctx;struct sd64_record r;
 s->error=dc64_entry_at(&s->old,ordinal,s->w,&r);
 if(s->error!=DC64_OK)return false;
 for(unsigned i=0;i<4;i++)if(!sd64_compare(&r.key,&s->rows[i].key)){
  if(r.kind!=SD64_DIRECTORY||r.target!=s->rows[i].target||(s->seen&(1u<<i))){s->error=DC64_CORRUPT;return false;}
  r.target=s->rows[i^2u].target;s->seen|=1u<<i;break;
 }
 *out=r;return true;
}
static bool state_key133(const struct sd64_key *k,unsigned i){
 const char *name=(i&1u)?"data":"settings";unsigned n=(i&1u)?4u:8u;
 if(!sd64_key_valid(k)||k->length!=n)return false;
 for(unsigned j=0;j<n;j++)if(k->name[j]!=(uint8_t)name[j])return false;
 return true;
}
enum pp64_status pp133_swap_state(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,uint64_t expected,
 const struct sd64_record rows[4],struct pp64_pair *out){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs||!expected)return PP64_INVALID;
 const void *p[]={b,l,w,a,runs,rows,out};
 size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,4*sizeof *rows,sizeof *out};
 for(unsigned i=0;i<7;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=1;i<7;i++)if(!bs_external(b,p[i],n[i]))return PP64_INVALID;
 uint64_t live=rows[0].key.parent,stage=rows[2].key.parent;
 if(live<=1||stage<=1||live==stage||rows[1].key.parent!=live||rows[3].key.parent!=stage)return PP64_INVALID;
 for(unsigned i=0;i<4;i++){
  if(rows[i].kind!=SD64_DIRECTORY||rows[i].target<=1||rows[i].target==live||rows[i].target==stage||!state_key133(&rows[i].key,i))return PP64_INVALID;
  for(unsigned j=0;j<i;j++)if(rows[i].target==rows[j].target)return PP64_INVALID;
 }
 struct pp64_pair cur;enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 bool child=false;
 for(size_t i=0;i<(size_t)w->pair.dir.count;i++)if(a[i].id==stage&&a[i].kind==SD64_DIRECTORY&&a[i].parent==live)child=true;
 if(!child)return PP64_INVALID;
 for(unsigned i=0;i<4;i++){
  uint64_t id=0;uint8_t kind=0;
  enum sd64_status sr=sd64_lookup(b,l->owner,l->dir,&w->pair.dir.root,&rows[i].key,w->pair.dw.page,&id,&kind);
  if(sr!=SD64_OK)return sr==SD64_IO?PP64_IO:sr==SD64_MISSING?PP64_INVALID:PP64_CORRUPT;
  if(id!=rows[i].target||kind!=SD64_DIRECTORY)return PP64_INVALID;
 }
 if(expected==UINT64_MAX||cur.dir_epoch==UINT64_MAX)return PP64_FULL;
 rc=pp64_prepare(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 struct state_swap133 s={.old=w->pair.dir,.w=&w->pair.dw,.rows=rows,.error=DC64_OK};
 enum dc64_status dr=dc64_publish(&w->pair.dir,&w->pair.dw.publish,s.old.count,state_swap_next133,&s);
 if(dr!=DC64_OK)return dr==DC64_CANCELLED&&s.error!=DC64_OK?dc(s.error):dc(dr);
 if(s.seen!=15u)return PP64_CORRUPT;
 return pp64_commit(b,l,&w->pair,a,cap,runs,rcap,expected,w->pair.dir.epoch,cur.inode_epoch,out);
}

/* The paired mount supplies a sorted, checked graph. Mark removed nodes
 * only in owned scratch; IDs and parent links remain available while
 * classifying descendants. No on-disk record ever uses kind zero. */
static size_t tree_index162(const struct dc64_node *a,size_t n,uint64_t id){
 size_t lo=0,hi=n;
 while(lo<hi){size_t m=lo+(hi-lo)/2;if(a[m].id<id)lo=m+1;else hi=m;}
 return lo<n&&a[lo].id==id?lo:n;
}
struct tree_filter162 {
 struct dc64_state old;struct dc64_edit_workspace *w;
 const struct dc64_node *nodes;size_t count;uint64_t cursor;
 enum dc64_status error;
};
static bool tree_keep162(void *ctx,uint64_t ordinal,struct sd64_record *out){
 (void)ordinal;struct tree_filter162 *f=ctx;
 while(f->cursor<f->old.count){
  struct sd64_record row;
  f->error=dc64_entry_at(&f->old,f->cursor++,f->w,&row);
  if(f->error!=DC64_OK)return false;
  size_t i=tree_index162(f->nodes,f->count,row.target);
  if(i==f->count){f->error=DC64_CORRUPT;return false;}
  if(!f->nodes[i].kind)continue;
  if(f->nodes[i].kind!=row.kind){f->error=DC64_CORRUPT;return false;}
  *out=row;return true;
 }
 f->error=DC64_CORRUPT;return false;
}
enum pp64_status pp162_remove_tree(struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *runs,size_t rcap,
 uint64_t expected,const struct sd64_record *root,struct pp64_pair *out){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *runs||!expected)return PP64_INVALID;
 const void *p[]={b,l,w,a,runs,root,out};
 size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *runs,sizeof *root,sizeof *out};
 for(unsigned i=0;i<7;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<7;i++)if(i!=0&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(root->kind!=SD64_DIRECTORY||root->target<=1||!sd64_key_valid(&root->key))return PP64_INVALID;
 struct pp64_pair cur;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 uint64_t found=0;uint8_t kind=0;
 if(!w->pair.dir.count)return PP64_INVALID;
 enum sd64_status sr=sd64_lookup(b,l->owner,l->dir,&w->pair.dir.root,&root->key,w->pair.dw.page,&found,&kind);
 if(sr!=SD64_OK)return sr==SD64_IO?PP64_IO:sr==SD64_MISSING?PP64_INVALID:PP64_CORRUPT;
 if(found!=root->target||kind!=SD64_DIRECTORY)return PP64_INVALID;
 if(expected==UINT64_MAX||cur.dir_epoch==UINT64_MAX)return PP64_FULL;
 rc=pp64_prepare(b,l,&w->pair,a,cap,runs,rcap,&cur);
 if(rc!=PP64_OK)return rc;
 if(cur.sequence!=expected)return PP64_INVALID;
 size_t count=(size_t)w->pair.dir.count,removed=0,files=0;
 for(size_t i=0;i<count;++i){
  uint64_t id=a[i].id;bool selected=false,finished=false;
  for(size_t depth=0;depth<=count;++depth){
   if(id==root->target){selected=finished=true;break;}
   if(id==1){finished=true;break;}
   size_t j=tree_index162(a,count,id);
   if(j==count)return PP64_CORRUPT;
   id=a[j].parent;
  }
  if(!finished)return PP64_CORRUPT;
  if(selected){if(a[i].kind==SD64_FILE)++files;a[i].kind=0;++removed;}
 }
 if(!removed||files>w->pair.inode.root.files)return PP64_CORRUPT;
 uint64_t ie=cur.inode_epoch;
 if(files){
  if(ie==UINT64_MAX)return PP64_FULL;
  struct ir64_state *inode=&w->pair.inode;
  struct omit m={.b=b,.l=l,.w=w,.nodes=a,.count=count,.old=inode->root,.error=PP64_OK};
  enum ip64_status ir=ir64_publish(inode,&w->pair.iw,runs,rcap,inode->root.files-files,without,&m);
  if(ir!=IP64_OK)return ir==IP64_CANCELLED&&m.error!=PP64_OK?m.error:ip(ir);
  ie=inode->root.epoch;
 }
 struct tree_filter162 f={.old=w->pair.dir,.w=&w->pair.dw,.nodes=a,.count=count,.error=DC64_OK};
 enum dc64_status dr=dc64_publish(&w->pair.dir,&w->pair.dw.publish,count-removed,tree_keep162,&f);
 if(dr!=DC64_OK)return dr==DC64_CANCELLED&&f.error!=DC64_OK?dc(f.error):dc(dr);
 return pp64_commit(b,l,&w->pair,a,cap,runs,rcap,expected,w->pair.dir.epoch,ie,out);
}

struct copy48 {
 struct bs_service *b;const struct pp64_layout *l;
 struct sfs64_map map;uint64_t seen;uint32_t sum;enum pp64_status error;
};
static bool copy48_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct copy48 *c=ctx;
 if(at!=c->seen||at>c->map.file.bytes||n>c->map.file.bytes-at){
  c->error=PP64_CORRUPT;return false;
 }
 size_t done=0;
 while(done<n){
  struct sfs_extent64 e;uint64_t local;size_t take=0,got=0;
  if(!sfs64_map_chunk(&c->map,at+done,n-done,&e,&local,&take)){
   c->error=PP64_CORRUPT;return false;
  }
  if(sfs64_read_window(c->b,c->l->owner,c->l->data,e,local,p+done,take,&got)!=BS_OK||got!=take){
   c->error=PP64_IO;return false;
  }
  done+=take;
 }
 c->sum=digest(c->sum,p,n);c->seen+=n;
 if(c->seen==c->map.file.bytes&&~c->sum!=c->map.file.checksum){
  c->error=PP64_CORRUPT;return false;
 }
 return true;
}
static enum pp64_status copy_begin(struct pp131_copy *c,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *src,uint64_t id,uint64_t rev,uint64_t bytes,
 const struct sd64_key *dst,uint64_t new_id,uint64_t target_rev){
 if(!c||c->writer.active||c->writer.busy||!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *current||
    !expected||id<=1||new_id<=1||new_id==id||!rev)return PP64_INVALID;
 const void *p[]={c,b,l,w,a,current,previous,src,dst};
 size_t n[]={sizeof *c,sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *current,
  rcap*sizeof *previous,sizeof *src,sizeof *dst};
 for(unsigned i=0;i<9;++i)for(unsigned j=0;j<i;++j)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<9;++i)if(i!=1&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(!fence_span(hold,l,p,n,9)||!sd64_key_valid(src)||!sd64_key_valid(dst)||!sd64_compare(src,dst))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected||!pair.id_floor||(!target_rev&&new_id!=pair.id_floor+1))return PP64_INVALID;
 rc=check_key(b,l,w,src,id,rev);if(rc!=PP64_OK)return rc;
 rc=check_key(b,l,w,dst,new_id,target_rev);if(rc!=PP64_OK)return rc;
 size_t len=0;
 enum ip64_status ir=ip64_export(b,l->owner,l->inode,&w->pair.inode.root,id,&w->source,&len);
 if(ir!=IP64_OK)return ip(ir);
 struct sfs64_map map;
 if(len>sizeof c->source_manifest||!sfs64_map_decode(w->source.map,len,l->data_sectors,l->data_start,&map)||
    map.file.id!=id||map.file.revision!=rev||(!map.file.bytes&&map.file.checksum))return PP64_CORRUPT;
 if(map.file.bytes!=bytes)return PP64_INVALID;
 pp96_wipe(c,sizeof *c);c->source_bytes=len;c->source_block=b;c->source_layout=*l;c->replace=target_rev!=0;
 for(size_t i=0;i<len;++i)c->source_manifest[i]=w->source.map[i];
 rc=writer_begin(&c->writer,b,l,w,a,cap,current,previous,rcap,expected,hold,dst,new_id,target_rev,bytes,!target_rev);
 if(rc!=PP64_OK)pp96_wipe(c,sizeof *c);
 return rc;
}
enum pp64_status pp131_copy_begin_fenced(struct pp131_copy *c,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *src,uint64_t id,uint64_t rev,uint64_t bytes,
 const struct sd64_key *dst,uint64_t new_id){
 return copy_begin(c,b,l,w,a,cap,current,previous,rcap,expected,hold,src,id,rev,bytes,dst,new_id,0);
}
enum pp64_status pp131_replace_begin_fenced(struct pp131_copy *c,struct bs_service *b,const struct pp64_layout *l,
 struct pp64_stream_workspace *w,struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *src,uint64_t id,uint64_t rev,uint64_t bytes,
 const struct sd64_key *dst,uint64_t new_id,uint64_t target_rev){
 if(!target_rev)return PP64_INVALID;
 return copy_begin(c,b,l,w,a,cap,current,previous,rcap,expected,hold,src,id,rev,bytes,dst,new_id,target_rev);
}
static enum pp64_status cross_begin(struct pp131_copy *c,struct bs_service *source_block,const struct pp64_layout *source_layout,
 const uint8_t *manifest,size_t len,uint64_t source_id,uint64_t source_revision,
 struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *dst,uint64_t id,uint64_t bytes,uint64_t target_rev){
 if(!c||!source_block||!source_layout||!manifest||c->writer.active||c->writer.busy||
    !len||len>sizeof c->source_manifest||source_id<=1||!source_revision||
    !cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *current)return PP64_INVALID;
 const void *p[]={c,source_layout,manifest,b,l,w,a,current,previous,dst};
 size_t n[]={sizeof *c,sizeof *source_layout,len,sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *current,rcap*sizeof *previous,sizeof *dst};
 for(unsigned i=0;i<10;++i)for(unsigned j=0;j<i;++j)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<10;++i)if(i!=3&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(!fence_span(hold,l,p,n,10))return PP64_INVALID;
 if(source_block==b&&source_layout->data==l->data)return PP64_INVALID;
 if(source_block!=b)for(unsigned i=0;i<10;++i)if(!bs_external(source_block,p[i],n[i]))return PP64_INVALID;
 struct sfs64_map map;
 if(!sfs64_map_decode(manifest,len,source_layout->data_sectors,source_layout->data_start,&map)||
    map.file.id!=source_id||map.file.revision!=source_revision||(!map.file.bytes&&map.file.checksum))return PP64_CORRUPT;
 if(map.file.bytes!=bytes)return PP64_INVALID;
 pp96_wipe(c,sizeof *c);c->source_block=source_block;c->source_layout=*source_layout;
 c->cross=true;c->replace=target_rev!=0;c->source_bytes=len;
 for(size_t i=0;i<len;++i)c->source_manifest[i]=manifest[i];
 enum pp64_status rc=writer_begin(&c->writer,b,l,w,a,cap,current,previous,rcap,expected,hold,dst,id,target_rev,bytes,!target_rev);
 if(rc!=PP64_OK)pp96_wipe(c,sizeof *c);
 return rc;
}
enum pp64_status pp131_cross_begin_fenced(struct pp131_copy *c,struct bs_service *source_block,const struct pp64_layout *source_layout,
 const uint8_t *manifest,size_t len,uint64_t source_id,uint64_t source_revision,
 struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *dst,uint64_t id,uint64_t bytes){
 return cross_begin(c,source_block,source_layout,manifest,len,source_id,source_revision,b,l,w,a,cap,current,previous,rcap,expected,hold,dst,id,bytes,0);
}
enum pp64_status pp131_cross_replace_begin_fenced(struct pp131_copy *c,struct bs_service *source_block,const struct pp64_layout *source_layout,
 const uint8_t *manifest,size_t len,uint64_t source_id,uint64_t source_revision,
 struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *dst,uint64_t id,uint64_t bytes,uint64_t target_rev){
 if(!target_rev)return PP64_INVALID;
 return cross_begin(c,source_block,source_layout,manifest,len,source_id,source_revision,b,l,w,a,cap,current,previous,rcap,expected,hold,dst,id,bytes,target_rev);
}
static bool copy131_map(struct pp131_copy *c,struct sfs64_map *m){
 return c->source_block&&c->source_bytes<=sizeof c->source_manifest&&
  sfs64_map_decode(c->source_manifest,c->source_bytes,c->source_layout.data_sectors,c->source_layout.data_start,m)&&
  m->file.bytes==c->writer.file.bytes&&(c->cross||m->file.id!=c->writer.file.id);
}
enum pp64_status pp131_copy_cancel(struct pp131_copy *c){
 if(!c||!c->writer.active||c->writer.busy||!c->source_block||c->writer.create==c->replace)return PP64_INVALID;
 enum pp64_status rc=pp98_cancel(&c->writer);
 if(rc==PP64_CANCELLED)pp96_wipe(c,sizeof *c);
 return rc;
}
enum pp64_status pp131_copy_step(struct pp131_copy *c,bool *done){
 if(!c||!c->writer.active||c->writer.busy||!c->source_block||c->writer.create==c->replace||
    !sep(done,sizeof *done,c,sizeof *c)||!writer_span(&c->writer,done,sizeof *done))return PP64_INVALID;
 struct copy48 src={.b=c->source_block,.l=&c->source_layout,.seen=c->writer.offset,
  .sum=c->writer.crc,.error=PP64_OK};
 if(!copy131_map(c,&src.map)){(void)pp131_copy_cancel(c);return PP64_CORRUPT;}
 const unsigned budget=c->writer.file.bytes>=PP131_LARGE_FILE_BYTES?PP131_LARGE_STEP_SECTORS:PP96_STEP_SECTORS;
 enum pp64_status rc=writer_step(&c->writer,copy48_source,&src,done,budget);
 if(rc!=PP64_OK&&!c->writer.active){
  pp96_wipe(c,sizeof *c);
  if(rc==PP64_CANCELLED&&src.error!=PP64_OK)return src.error;
 }
 return rc;
}
enum pp64_status pp131_copy_commit(struct pp131_copy *c,struct pp64_pair *out){
 if(!c||!c->writer.active||c->writer.busy||!c->source_block||c->writer.create==c->replace||
    !sep(out,sizeof *out,c,sizeof *c)||!writer_span(&c->writer,out,sizeof *out)||
    c->writer.offset!=c->writer.file.bytes)return PP64_INVALID;
 struct sfs64_map m;
 if(!copy131_map(c,&m)||~c->writer.crc!=m.file.checksum){(void)pp131_copy_cancel(c);return PP64_CORRUPT;}
 enum pp64_status rc=pp98_commit(&c->writer,out);
 if(!c->writer.active)pp96_wipe(c,sizeof *c);
 return rc;
}
enum pp64_status pp130_copy_fenced(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,struct sfs64_inventory hold,const struct sd64_key *src,uint64_t id,uint64_t rev,uint64_t bytes,
 const struct sd64_key *dst,uint64_t new_id,struct pp64_pair *out){
 if(!cap||!rcap||cap>SIZE_MAX/sizeof *a||rcap>SIZE_MAX/sizeof *current||
    !expected||id<=1||new_id<=1||new_id==id||!rev)return PP64_INVALID;
 const void *p[]={b,l,w,a,current,previous,src,dst,out};
 size_t n[]={sizeof *b,sizeof *l,sizeof *w,cap*sizeof *a,rcap*sizeof *current,
  rcap*sizeof *previous,sizeof *src,sizeof *dst,sizeof *out};
 for(unsigned i=0;i<9;i++)for(unsigned j=0;j<i;j++)if(!sep(p[i],n[i],p[j],n[j]))return PP64_INVALID;
 for(unsigned i=0;i<9;i++)if(i!=0&&!bs_external(b,p[i],n[i]))return PP64_INVALID;
 if(!fence_span(hold,l,p,n,9)||!sd64_key_valid(src)||!sd64_key_valid(dst)||!sd64_compare(src,dst))return PP64_INVALID;
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(b,l,&w->pair,a,cap,current,rcap,&pair);
 if(rc!=PP64_OK)return rc;
 if(pair.sequence!=expected)return PP64_INVALID;
 rc=check_key(b,l,w,src,id,rev);if(rc!=PP64_OK)return rc;
 rc=check_key(b,l,w,dst,new_id,0);if(rc!=PP64_OK)return rc;
 size_t len=0;
 enum ip64_status ir=ip64_export(b,l->owner,l->inode,&w->pair.inode.root,id,&w->source,&len);
 if(ir!=IP64_OK)return ip(ir);
 if(len>sizeof w->copy_map)return PP64_CORRUPT;
 for(size_t i=0;i<len;i++)w->copy_map[i]=w->source.map[i];
 struct copy48 c={.b=b,.l=l,.sum=UINT32_MAX,.error=PP64_OK};
 if(!sfs64_map_decode(w->copy_map,len,l->data_sectors,l->data_start,&c.map)||
    c.map.file.id!=id||c.map.file.revision!=rev)return PP64_CORRUPT;
 if(c.map.file.bytes!=bytes)return PP64_INVALID;
 if(!bytes&&c.map.file.checksum!=0)return PP64_CORRUPT;
 /* pp64_put protects the current and previous source extents, verifies
  * every destination sector and only then publishes a new paired root. */
 rc=pp130_put_fenced(b,l,w,a,cap,current,previous,rcap,expected,hold,dst,new_id,0,bytes,
  copy48_source,&c,out);
 return rc==PP64_CANCELLED&&c.error!=PP64_OK?c.error:rc;
}

enum pp64_status pp64_copy(struct bs_service *b,const struct pp64_layout *l,struct pp64_stream_workspace *w,
 struct dc64_node *a,size_t cap,struct sfs64_run *current,struct sfs64_run *previous,size_t rcap,
 uint64_t expected,const struct sd64_key *src,uint64_t id,uint64_t rev,uint64_t bytes,
 const struct sd64_key *dst,uint64_t new_id,struct pp64_pair *out){
 return pp130_copy_fenced(b,l,w,a,cap,current,previous,rcap,expected,(struct sfs64_inventory){0},src,id,rev,bytes,dst,new_id,out);
}
