#include <styleos/style_capsule_133.h>
#include <styleos/stylefs_directory64.h>
#include "monocypher-ed25519.h"

static uint32_t le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint64_t le64(const uint8_t *p){return le32(p)|((uint64_t)le32(p+4)<<32);}
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    unsigned diff=0;for(size_t i=0;i<n;i++)diff|=a[i]^b[i];return diff==0;
}
/* Use the same admission rule as signed native .tea packages: reject
 * noncanonical public-key encodings and low-order Ed25519 points. */
static bool signer_key(const uint8_t key[32]){
    static const uint8_t dummy[64]={1},one[32]={1};
    unsigned top=key[31]&127u;
    if(top==127){unsigned i=30;while(i&&key[i]==255)--i;if(!i&&key[0]>=237)return false;}
    return crypto_eddsa_check_equation(dummy,key,one)!=0;
}
static unsigned header_format(const uint8_t h[SC133_HEADER],uint64_t total){
    unsigned v=le32(h+8);uint64_t footer=v==1?0:SC133_PUBLIC_KEY;
    if((v!=1&&v!=2&&v!=3)||!same(h,(const uint8_t *)(v==1?"STYCAP01":v==2?"STYCAP02":"STYCAP03"),8)||le32(h+12)!=0x8664||
       total<SC133_HEADER+footer||le64(h+24)!=total-SC133_HEADER-footer)return 0;
    return v;
}
static enum sc133_status candidate_key(sc133_read read,void *ctx,uint64_t total,uint8_t out[32],unsigned format){
    uint8_t h[SC133_HEADER],key[32],zero[32]={0};
    if(!read||!out||total<SC133_HEADER+SC133_PUBLIC_KEY)return SC133_INVALID;
    if(!read(ctx,0,h,sizeof h))return SC133_IO;
    if(header_format(h,total)!=format)return SC133_INVALID;
    if(!read(ctx,total-SC133_PUBLIC_KEY,key,sizeof key))return SC133_IO;
    if(same(key,zero,32))return SC133_INVALID;
    if(!signer_key(key))return SC133_AUTH;
    for(unsigned i=0;i<32;i++)out[i]=key[i];
    return SC133_OK;
}
enum sc133_status sc133_candidate_key(sc133_read read,void *ctx,uint64_t total,uint8_t out[32]){return candidate_key(read,ctx,total,out,2);}
enum sc133_status sc133_state_candidate_key(sc133_read read,void *ctx,uint64_t total,uint8_t out[32]){return candidate_key(read,ctx,total,out,3);}
static bool state_target_valid(const struct sc133_state_target *t){
    const uint8_t zero[32]={0};
    return t&&(t->kind==SC133_STATE_CATALOG||t->kind==SC133_STATE_BUILTIN)&&t->schema&&!same(t->identity,zero,32);
}
static bool state_target_same(const struct sc133_state_target *a,const struct sc133_state_target *b){
    return a->kind==b->kind&&a->schema==b->schema&&same(a->identity,b->identity,32);
}
struct cursor {
    sc133_read read;void *ctx;uint64_t at,total;crypto_sha512_ctx sha;
};
static enum sc133_status take(struct cursor *s,uint8_t *p,size_t n){
    if(n>s->total-s->at)return SC133_INVALID;
    if(!s->read(s->ctx,s->at,p,n))return SC133_IO;
    crypto_sha512_update(&s->sha,p,n);s->at+=n;return SC133_OK;
}
/* Path components use the existing StyleFS name extent. No drive names,
 * absolute paths, empty components, dot traversal or control bytes. */
static enum sc133_status path(struct cursor *s,uint64_t n,bool single,uint8_t *copy){
    uint8_t buf[256];unsigned part=0;bool dots=true;
    if(!n||n>s->total-s->at)return SC133_INVALID;
    while(n){
        size_t k=n>sizeof buf?sizeof buf:(size_t)n;
        enum sc133_status rc=take(s,buf,k);if(rc!=SC133_OK)return rc;
        for(size_t i=0;i<k;i++){
            uint8_t c=buf[i];
            if(c=='/'){
                if(single||!part||(dots&&part<=2))return SC133_INVALID;
                part=0;dots=true;continue;
            }
            if(c<32||c==127||c=='\\'||c==':'||part==SD64_NAME)return SC133_INVALID;
            part++;if(c!='.')dots=false;
        }
        if(copy){for(size_t i=0;i<k;i++)copy[i]=buf[i];copy+=k;}
        n-=k;
    }
    return !part||(dots&&part<=2)?SC133_INVALID:SC133_OK;
}
struct inventory {struct sc133_record_review *rows;size_t count;uint8_t *names;size_t bytes;};
static enum sc133_status verify(sc133_read read,void *ctx,uint64_t total,
                               const uint8_t key[32],struct sc133_manifest *out,struct sc133_shape *shape,struct inventory *inventory,struct sc133_state_manifest *state){
    uint8_t h[SC133_HEADER],buf[1024],digest[64],zero[32]={0};
    if(!read||!key||!out||total<SC133_HEADER||same(key,zero,32))return SC133_INVALID;
    if(!read(ctx,0,h,sizeof h))return SC133_IO;
    unsigned format=header_format(h,total);if(!format||(state?format!=3:format==3))return SC133_INVALID;
    if(format!=1){uint8_t embedded[32];if(!read(ctx,total-SC133_PUBLIC_KEY,embedded,sizeof embedded))return SC133_IO;
        if(!same(embedded,key,32))return SC133_AUTH;
        total-=SC133_PUBLIC_KEY;}
    uint64_t count=le64(h+16),bytes=le64(h+24);
    if(!count||(state&&count<2)||count>bytes/SC133_RECORD||(inventory&&(count-(state?1:0))!=inventory->count))return SC133_INVALID;
    if(!signer_key(key)||crypto_ed25519_check(h+SC133_SIGNED,key,h,SC133_SIGNED))return SC133_AUTH;
    struct cursor s={.read=read,.ctx=ctx,.at=SC133_HEADER,.total=total};
    crypto_sha512_init(&s.sha);
    unsigned previous=0;struct sc133_shape info={0};struct sc133_state_target target={0};
    for(uint64_t i=0;i<count;i++){
        enum sc133_status rc=take(&s,buf,SC133_RECORD);if(rc!=SC133_OK)return rc;
        unsigned kind=le32(buf),flags=le32(buf+4);
        uint64_t names=le64(buf+8),data=le64(buf+16);
        if(state&&i==0){
            if(kind!=SC133_STATE_TARGET||flags||names!=6||data!=SC133_STATE_TARGET_BYTES)return SC133_INVALID;
            rc=take(&s,buf,6);if(rc!=SC133_OK)return rc;
            if(!same(buf,(const uint8_t *)"target",6))return SC133_INVALID;
            rc=take(&s,buf,SC133_STATE_TARGET_BYTES);if(rc!=SC133_OK)return rc;
            target.kind=le32(buf);target.schema=le32(buf+4);
            for(unsigned j=0;j<32;j++)target.identity[j]=buf[8+j];
            if(!state_target_valid(&target))return SC133_INVALID;
            continue;
        }
        if(kind<SC133_APP||kind>SC133_DATA||kind<previous||
           (state?kind<SC133_SETTINGS:(i==0?kind!=SC133_APP:kind==SC133_APP))||
           (kind<=SC133_DEPENDENCY?flags||!data:flags>SC133_DIRECTORY||(flags&&data)))return SC133_INVALID;
        previous=kind;
        if(kind<=SC133_DEPENDENCY){info.packages++;if(data>info.package_max)info.package_max=data;}
        else if(kind==SC133_SETTINGS)info.settings++;else info.data++;
        if(names>UINT64_MAX-info.paths)return SC133_INVALID;
        uint8_t *name_copy=0;
        if(inventory){
            if(info.paths>inventory->bytes||names>inventory->bytes-info.paths)return SC133_INVALID;
            inventory->rows[i-(state?1:0)]=(struct sc133_record_review){info.paths,names,data,kind,flags};
            name_copy=inventory->names+(size_t)info.paths;
        }
        info.paths+=names;
        rc=path(&s,names,kind<=SC133_DEPENDENCY,name_copy);if(rc!=SC133_OK)return rc;
        if(data>s.total-s.at)return SC133_INVALID;
        while(data){
            size_t k=data>sizeof buf?sizeof buf:(size_t)data;
            rc=take(&s,buf,k);if(rc!=SC133_OK)return rc;data-=k;
        }
    }
    if(s.at!=total||(inventory&&info.paths!=inventory->bytes))return SC133_INVALID;
    crypto_sha512_final(&s.sha,digest);
    if(!same(digest,h+32,64))return SC133_AUTH;
    struct sc133_manifest m={.records=count,.bytes=bytes,.format=format};
    for(unsigned i=0;i<64;i++)m.digest[i]=digest[i];
    *out=m;if(shape){info.manifest=m;*shape=info;}
    if(state)*state=(struct sc133_state_manifest){m,target,info.settings,info.data,info.paths};
    return SC133_OK;
}
enum sc133_status sc133_verify(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],struct sc133_manifest *out){
 return verify(read,ctx,total,key,out,0,0,0);
}
enum sc133_status sc133_inspect(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],struct sc133_shape *out){
 if(!out)return SC133_INVALID;
 struct sc133_manifest m;return verify(read,ctx,total,key,&m,out,0,0);
}

enum sc133_status sc133_inventory(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],const struct sc133_shape *shape,
 struct sc133_record_review *rows,size_t count,uint8_t *names,size_t bytes){
 if(!shape||!rows||!names||!count||!bytes||count>SIZE_MAX/sizeof *rows||count!=shape->manifest.records||bytes!=shape->paths)return SC133_INVALID;
 struct inventory inventory={rows,count,names,bytes};struct sc133_manifest m;
 enum sc133_status rc=verify(read,ctx,total,key,&m,0,&inventory,0);
 if(rc==SC133_OK&&(m.records!=shape->manifest.records||m.bytes!=shape->manifest.bytes||m.format!=shape->manifest.format||!same(m.digest,shape->manifest.digest,64)))rc=SC133_AUTH;
 if(rc!=SC133_OK){volatile uint8_t *p=(volatile uint8_t *)rows;for(size_t i=0;i<count*sizeof *rows;i++)p[i]=0;p=names;for(size_t i=0;i<bytes;i++)p[i]=0;}
 return rc;
}

enum sc133_status sc133_state_verify(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],struct sc133_state_manifest *out){
    if(!out)return SC133_INVALID;
    struct sc133_manifest m;return verify(read,ctx,total,key,&m,0,0,out);
}
enum sc133_status sc133_state_verify_for(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],const struct sc133_state_target *target,struct sc133_state_manifest *out){
    if(!out||!state_target_valid(target))return SC133_INVALID;
    struct sc133_state_manifest m;enum sc133_status rc=sc133_state_verify(read,ctx,total,key,&m);
    if(rc!=SC133_OK)return rc;
    if(!state_target_same(&m.target,target))return SC133_AUTH;
    *out=m;return SC133_OK;
}

enum sc133_status sc133_state_inventory(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],
 const struct sc133_state_manifest *expected,struct sc133_record_review *rows,size_t count,uint8_t *names,size_t bytes){
    if(!expected||!rows||!names||!count||!bytes||count>SIZE_MAX/sizeof *rows||
       expected->manifest.format!=3||expected->manifest.records<2||count!=expected->manifest.records-1||
       bytes!=expected->paths||!state_target_valid(&expected->target))return SC133_INVALID;
    struct inventory inventory={rows,count,names,bytes};struct sc133_manifest m;struct sc133_state_manifest got;
    enum sc133_status rc=verify(read,ctx,total,key,&m,0,&inventory,&got);
    if(rc==SC133_OK&&(m.records!=expected->manifest.records||m.bytes!=expected->manifest.bytes||
       m.format!=expected->manifest.format||!same(m.digest,expected->manifest.digest,64)||
       !state_target_same(&got.target,&expected->target)||got.settings!=expected->settings||got.data!=expected->data||got.paths!=expected->paths))rc=SC133_AUTH;
    if(rc!=SC133_OK){volatile uint8_t *p=(volatile uint8_t *)rows;for(size_t i=0;i<count*sizeof *rows;i++)p[i]=0;p=names;for(size_t i=0;i<bytes;i++)p[i]=0;}
    return rc;
}

static bool export_name(const struct sc133_entry *e);
/* Re-read exact approved metadata and hash the same bytes supplied to the
 * private provider stage. A valid signature over a different payload is
 * not consent. The provider owns conflict policy and the atomic publication. */
enum sc133_status sc133_state_apply_reviewed(sc133_read read,void *source,uint64_t total,const uint8_t key[32],
 const struct sc133_state_target *target,const struct sc133_state_manifest *expected,
 const struct sc133_record_review *rows,size_t count,const uint8_t *names,size_t bytes,bool approved,const struct sc133_state_apply_ops *o){
    if(!approved)return SC133_CANCELLED;
    if(!read||!key||!state_target_valid(target)||!expected||!rows||!count||!names||!bytes||
       count>SIZE_MAX/sizeof *rows||expected->manifest.format!=3||expected->manifest.records<2||
       expected->manifest.records-1!=count||expected->paths!=bytes||!o||!o->begin||!o->record||!o->write||!o->publish||!o->discard)return SC133_INVALID;
    if(!state_target_same(target,&expected->target))return SC133_AUTH;
    if(o->cancelled&&o->cancelled(o->ctx))return SC133_CANCELLED;
    uint8_t h[SC133_HEADER],buf[1024],digest[64];
    if(total<SC133_HEADER+SC133_PUBLIC_KEY)return SC133_INVALID;
    if(!read(source,0,h,sizeof h)||!read(source,total-SC133_PUBLIC_KEY,buf,SC133_PUBLIC_KEY))return SC133_IO;
    if(header_format(h,total)!=3||le64(h+16)!=expected->manifest.records||le64(h+24)!=expected->manifest.bytes||
       !same(h+32,expected->manifest.digest,64)||!same(buf,key,32)||!signer_key(key)||
       crypto_ed25519_check(h+SC133_SIGNED,key,h,SC133_SIGNED))return SC133_AUTH;
    struct cursor cur={.read=read,.ctx=source,.at=SC133_HEADER,.total=total-SC133_PUBLIC_KEY};
    crypto_sha512_init(&cur.sha);
    enum sc133_status rc=take(&cur,buf,SC133_RECORD);
    if(rc!=SC133_OK)return rc;
    if(le32(buf)!=SC133_STATE_TARGET||le32(buf+4)||le64(buf+8)!=6||le64(buf+16)!=SC133_STATE_TARGET_BYTES)return SC133_INVALID;
    rc=take(&cur,buf,6);if(rc!=SC133_OK)return rc;
    if(!same(buf,(const uint8_t *)"target",6))return SC133_INVALID;
    rc=take(&cur,buf,SC133_STATE_TARGET_BYTES);if(rc!=SC133_OK)return rc;
    if(le32(buf)!=target->kind||le32(buf+4)!=target->schema||!same(buf+8,target->identity,32))return SC133_AUTH;
    if(o->cancelled&&o->cancelled(o->ctx))return SC133_CANCELLED;
    if(!o->begin(o->ctx,target)){o->discard(o->ctx);return SC133_IO;}
    size_t names_at=0;uint64_t settings=0,data=0;unsigned previous=0;
    for(size_t i=0;i<count;i++){
        if(o->cancelled&&o->cancelled(o->ctx)){rc=SC133_CANCELLED;goto done;}
        const struct sc133_record_review *r=&rows[i];
        rc=take(&cur,buf,SC133_RECORD);if(rc!=SC133_OK)goto done;
        if(r->name_offset!=names_at||!r->name_bytes||r->name_bytes>bytes-names_at||
           r->kind<SC133_SETTINGS||r->kind>SC133_DATA||r->kind<previous||r->flags>SC133_DIRECTORY||(r->flags&&r->data_bytes)||
           le32(buf)!=r->kind||le32(buf+4)!=r->flags||le64(buf+8)!=r->name_bytes||le64(buf+16)!=r->data_bytes){rc=SC133_AUTH;goto done;}
        previous=r->kind;if(r->kind==SC133_SETTINGS)settings++;else data++;
        const uint8_t *name=names+names_at;
        for(size_t at=0;at<(size_t)r->name_bytes;){
            size_t k=(size_t)r->name_bytes-at;if(k>sizeof buf)k=sizeof buf;
            if(o->cancelled&&o->cancelled(o->ctx)){rc=SC133_CANCELLED;goto done;}
            rc=take(&cur,buf,k);if(rc!=SC133_OK)goto done;
            if(!same(buf,name+at,k)){rc=SC133_AUTH;goto done;}at+=k;
        }
        names_at+=(size_t)r->name_bytes;
        struct sc133_entry e={r->kind,r->flags,name,(size_t)r->name_bytes,r->data_bytes};
        if(!export_name(&e)||r->data_bytes>cur.total-cur.at){rc=SC133_INVALID;goto done;}
        if(!o->record(o->ctx,i,&e)){rc=SC133_IO;goto done;}
        for(uint64_t at=0;at<r->data_bytes;){
            size_t k=r->data_bytes-at>sizeof buf?sizeof buf:(size_t)(r->data_bytes-at);
            if(o->cancelled&&o->cancelled(o->ctx)){rc=SC133_CANCELLED;goto done;}
            rc=take(&cur,buf,k);if(rc!=SC133_OK)goto done;
            if(!o->write(o->ctx,i,at,buf,k)){rc=SC133_IO;goto done;}at+=k;
        }
    }
    if(cur.at!=cur.total||names_at!=bytes||settings!=expected->settings||data!=expected->data){rc=SC133_AUTH;goto done;}
    crypto_sha512_final(&cur.sha,digest);
    if(!same(digest,expected->manifest.digest,64)){rc=SC133_AUTH;goto done;}
    if(o->cancelled&&o->cancelled(o->ctx)){rc=SC133_CANCELLED;goto done;}
    rc=o->publish(o->ctx);
done:
    o->discard(o->ctx);return rc;
}

/* Export only to an unpublished staging object. The first header write is
 * last: neither an interrupted stream nor a failed signature is a package. */
static void put_le(uint8_t *p,uint64_t x,unsigned n){
    for(unsigned i=0;i<n;i++){p[i]=(uint8_t)x;x>>=8;}
}
static bool export_name(const struct sc133_entry *e){
    if(!e->name||!e->name_bytes)return false;
    unsigned part=0;bool dots=true;
    for(size_t i=0;i<e->name_bytes;i++){
        uint8_t c=e->name[i];
        if(c=='/'){
            if(e->kind<=SC133_DEPENDENCY||!part||(dots&&part<=2))return false;
            part=0;dots=true;continue;
        }
        if(c<32||c==127||c==92||c==':'||part==SD64_NAME)return false;
        part++;if(c!='.')dots=false;
    }
    return part&&!(dots&&part<=2);
}
static bool stopped(const struct sc133_export_ops *o){
    return o->cancelled&&o->cancelled(o->authority);
}
static enum sc133_status emit(const struct sc133_export_ops *o,crypto_sha512_ctx *sha,
                             uint64_t *at,const uint8_t *p,size_t n){
    if(stopped(o))return SC133_CANCELLED;
    if(n>UINT64_MAX-*at)return SC133_INVALID;
    if(!o->write(o->stage,*at,p,n))return SC133_IO;
    crypto_sha512_update(sha,p,n);*at+=n;return SC133_OK;
}
struct export_stream {const struct sc133_export_ops *ops;crypto_sha512_ctx *sha;uint64_t *at,seen,bytes;enum sc133_status rc;};
static bool stream_emit(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct export_stream *s=ctx;
 if(s->rc!=SC133_OK)return false;
 if(at!=s->seen||at>s->bytes||n>s->bytes-at||!p||!n){s->rc=SC133_INVALID;return false;}
 /* Bound writes to the original streaming transport's chunk size. */
 for(size_t done=0;done<n;){size_t k=n-done>1024?1024:n-done;
  s->rc=emit(s->ops,s->sha,s->at,p+done,k);if(s->rc!=SC133_OK)return false;done+=k;}
 s->seen+=n;return true;
}
static enum sc133_status export_impl(const struct sc133_export_ops *o,sc133_stream stream,uint64_t count,
                               const uint8_t key[32],struct sc133_manifest *out,bool portable,
                               const struct sc133_state_target *target,struct sc133_state_manifest *state){
    uint8_t h[SC133_HEADER]={0},buf[1024],zero[32]={0};
    if(!o||!o->describe||(!o->data&&!stream)||!o->write||!o->readback||!o->sign||!count||!key||!out||same(key,zero,32))return SC133_INVALID;
    crypto_sha512_ctx sha;crypto_sha512_init(&sha);
    uint64_t at=SC133_HEADER;unsigned previous=0;
    unsigned format=target?3:portable?2:1;
    if(target){
        if(!portable||!state||!state_target_valid(target)||count==UINT64_MAX)return SC133_INVALID;
        put_le(buf,SC133_STATE_TARGET,4);put_le(buf+4,0,4);put_le(buf+8,6,8);put_le(buf+16,SC133_STATE_TARGET_BYTES,8);
        enum sc133_status rc=emit(o,&sha,&at,buf,SC133_RECORD);if(rc!=SC133_OK)return rc;
        rc=emit(o,&sha,&at,(const uint8_t *)"target",6);if(rc!=SC133_OK)return rc;
        put_le(buf,target->kind,4);put_le(buf+4,target->schema,4);
        for(unsigned j=0;j<32;j++)buf[8+j]=target->identity[j];
        rc=emit(o,&sha,&at,buf,SC133_STATE_TARGET_BYTES);if(rc!=SC133_OK)return rc;
    }
    for(uint64_t i=0;i<count;i++){
        if(stopped(o))return SC133_CANCELLED;
        struct sc133_entry e={0};
        if(!o->describe(o->source,i,&e))return SC133_IO;
        if(e.kind<SC133_APP||e.kind>SC133_DATA||e.kind<previous||
           (target?e.kind<SC133_SETTINGS:(i==0?e.kind!=SC133_APP:e.kind==SC133_APP))||
           (e.kind<=SC133_DEPENDENCY?e.flags||!e.data_bytes:e.flags>SC133_DIRECTORY||(e.flags&&e.data_bytes))||
           !export_name(&e)||UINT64_MAX-at<SC133_RECORD||
           e.name_bytes>UINT64_MAX-at-SC133_RECORD||
           e.data_bytes>UINT64_MAX-at-SC133_RECORD-e.name_bytes)return SC133_INVALID;
        previous=e.kind;
        put_le(buf,e.kind,4);put_le(buf+4,e.flags,4);put_le(buf+8,e.name_bytes,8);put_le(buf+16,e.data_bytes,8);
        enum sc133_status rc=emit(o,&sha,&at,buf,SC133_RECORD);if(rc!=SC133_OK)return rc;
        for(size_t n=0;n<e.name_bytes;){
            size_t k=e.name_bytes-n>sizeof buf?sizeof buf:e.name_bytes-n;
            rc=emit(o,&sha,&at,e.name+n,k);if(rc!=SC133_OK)return rc;n+=k;
        }
        if(stream){
            struct export_stream s={.ops=o,.sha=&sha,.at=&at,.bytes=e.data_bytes};
            bool ok=stream(o->source,i,stream_emit,&s);
            if(s.rc!=SC133_OK)return s.rc;
            if(stopped(o))return SC133_CANCELLED;
            if(!ok||s.seen!=s.bytes)return SC133_IO;
        }else for(uint64_t n=0;n<e.data_bytes;){
            if(stopped(o))return SC133_CANCELLED;
            size_t k=e.data_bytes-n>sizeof buf?sizeof buf:(size_t)(e.data_bytes-n);
            if(!o->data(o->source,i,n,buf,k))return SC133_IO;
            rc=emit(o,&sha,&at,buf,k);if(rc!=SC133_OK)return rc;n+=k;
        }
    }
    if(stopped(o))return SC133_CANCELLED;
    for(unsigned i=0;i<8;i++)h[i]=(uint8_t)(format==3?"STYCAP03":portable?"STYCAP02":"STYCAP01")[i];
    uint64_t records=count+(target?1:0);
    put_le(h+8,format,4);put_le(h+12,0x8664,4);put_le(h+16,records,8);put_le(h+24,at-SC133_HEADER,8);
    crypto_sha512_final(&sha,h+32);
    if(!o->sign(o->authority,h,h+SC133_SIGNED))return SC133_AUTH;
    if(stopped(o))return SC133_CANCELLED;
    if(portable){if(at>UINT64_MAX-SC133_PUBLIC_KEY)return SC133_INVALID;
        if(!o->write(o->stage,at,key,SC133_PUBLIC_KEY))return SC133_IO;}
    if(!o->write(o->stage,0,h,sizeof h))return SC133_IO;
    struct sc133_manifest m={0};
    struct sc133_state_manifest sm={0};enum sc133_status rc;
    if(target){rc=sc133_state_verify_for(o->readback,o->stage,at+SC133_PUBLIC_KEY,key,target,&sm);if(rc==SC133_OK)m=sm.manifest;}
    else rc=sc133_verify(o->readback,o->stage,at+(portable?SC133_PUBLIC_KEY:0),key,&m);
    if(rc!=SC133_OK)return rc;
    if(stopped(o))return SC133_CANCELLED;
    if(m.records!=records||m.bytes!=at-SC133_HEADER||m.format!=format||!same(m.digest,h+32,64))return SC133_AUTH;
    *out=m;if(target)*state=sm;return SC133_OK;
}
enum sc133_status sc133_export(const struct sc133_export_ops *o,uint64_t count,const uint8_t key[32],struct sc133_manifest *out){return export_impl(o,0,count,key,out,false,0,0);}
enum sc133_status sc133_export_stream(const struct sc133_export_ops *o,sc133_stream stream,uint64_t count,const uint8_t key[32],struct sc133_manifest *out){
 if(!stream)return SC133_INVALID;
 return export_impl(o,stream,count,key,out,false,0,0);
}
enum sc133_status sc133_export_stream_portable(const struct sc133_export_ops *o,sc133_stream stream,uint64_t count,const uint8_t key[32],struct sc133_manifest *out){
 if(!stream)return SC133_INVALID;
 return export_impl(o,stream,count,key,out,true,0,0);
}
enum sc133_status sc133_state_export_stream(const struct sc133_export_ops *o,sc133_stream stream,uint64_t count,const struct sc133_state_target *target,const uint8_t key[32],struct sc133_state_manifest *out){
    if(!stream||!out||!state_target_valid(target))return SC133_INVALID;
    struct sc133_manifest m;return export_impl(o,stream,count,key,&m,true,target,out);
}

/* Separate workspace envelope, sharing the capsule primitives and trust
 * boundary without admitting new magic through the old installer. */
static bool workspace_header(const uint8_t h[SC133_HEADER],uint64_t total){
    if(total<SC133_HEADER+SC133_PUBLIC_KEY||!same(h,(const uint8_t *)"STYCAP04",8)||
       le32(h+8)!=4||le32(h+12)!=0x8664)return false;
    uint64_t manifest=le64(h+16),body=le64(h+24);
    return manifest&&manifest<=body&&body==total-SC133_HEADER-SC133_PUBLIC_KEY;
}
enum sc133_status sc133_workspace_candidate_key(sc133_read read,void *ctx,uint64_t total,uint8_t out[32]){
    uint8_t h[SC133_HEADER],key[32],zero[32]={0};
    if(!read||!out||total<SC133_HEADER+SC133_PUBLIC_KEY)return SC133_INVALID;
    if(!read(ctx,0,h,sizeof h))return SC133_IO;
    if(!workspace_header(h,total))return SC133_INVALID;
    if(!read(ctx,total-SC133_PUBLIC_KEY,key,sizeof key))return SC133_IO;
    if(same(key,zero,32))return SC133_INVALID;
    if(!signer_key(key))return SC133_AUTH;
    for(unsigned i=0;i<32;i++)out[i]=key[i];
    return SC133_OK;
}
enum sc133_status sc133_workspace_verify(sc133_read read,void *ctx,uint64_t total,const uint8_t key[32],struct sc133_workspace_manifest *out){
    uint8_t h[SC133_HEADER],buf[1024],digest[64],zero[32]={0};
    if(!read||!key||!out||total<SC133_HEADER+SC133_PUBLIC_KEY||same(key,zero,32))return SC133_INVALID;
    if(!read(ctx,0,h,sizeof h))return SC133_IO;
    if(!workspace_header(h,total))return SC133_INVALID;
    if(!read(ctx,total-SC133_PUBLIC_KEY,buf,SC133_PUBLIC_KEY))return SC133_IO;
    if(!same(buf,key,32)||!signer_key(key)||crypto_ed25519_check(h+SC133_SIGNED,key,h,SC133_SIGNED))return SC133_AUTH;
    struct cursor cur={.read=read,.ctx=ctx,.at=SC133_HEADER,.total=total-SC133_PUBLIC_KEY};
    crypto_sha512_init(&cur.sha);
    while(cur.at<cur.total){
        size_t n=cur.total-cur.at>sizeof buf?sizeof buf:(size_t)(cur.total-cur.at);
        enum sc133_status rc=take(&cur,buf,n);if(rc!=SC133_OK)return rc;
    }
    crypto_sha512_final(&cur.sha,digest);
    if(!same(digest,h+32,64))return SC133_AUTH;
    struct sc133_workspace_manifest m={.manifest_bytes=le64(h+16),.body_bytes=le64(h+24)};
    for(unsigned i=0;i<64;i++)m.digest[i]=digest[i];
    *out=m;return SC133_OK;
}
static bool workspace_stopped(const struct sc133_workspace_ops *o){return o->cancelled&&o->cancelled(o->authority);}
struct workspace_emit {
 const struct sc133_workspace_ops *ops;crypto_sha512_ctx sha;uint64_t at,body;enum sc133_status error;
};
static bool workspace_emit_body(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct workspace_emit *e=ctx;
 if(e->error!=SC133_OK)return false;
 if(workspace_stopped(e->ops)){e->error=SC133_CANCELLED;return false;}
 if(at!=e->at||at>e->body||n>e->body-at||(!p&&n)){e->error=SC133_INVALID;return false;}
 for(size_t done=0;done<n;){
  size_t k=n-done>1024?1024:n-done;
  if(workspace_stopped(e->ops)){e->error=SC133_CANCELLED;return false;}
  if(!e->ops->write(e->ops->stage,SC133_HEADER+e->at,p+done,k)){e->error=SC133_IO;return false;}
  crypto_sha512_update(&e->sha,p+done,k);e->at+=k;done+=k;
 }
 return true;
}
static enum sc133_status workspace_export_impl(const struct sc133_workspace_ops *o,sc133_workspace_stream stream,
 uint64_t manifest,uint64_t body,const uint8_t key[32],struct sc133_workspace_manifest *out){
    uint8_t h[SC133_HEADER]={0},buf[1024],zero[32]={0};
    if(!o||(!stream&&!o->body)||!o->write||!o->readback||!o->sign||!key||!out||
       !manifest||manifest>body||body>UINT64_MAX-SC133_HEADER-SC133_PUBLIC_KEY||same(key,zero,32))return SC133_INVALID;
    if(!signer_key(key))return SC133_AUTH;
    if(workspace_stopped(o))return SC133_CANCELLED;
    struct workspace_emit e={.ops=o,.body=body,.error=SC133_OK};crypto_sha512_init(&e.sha);
    if(stream){
        bool ok=stream(o->source,workspace_emit_body,&e);
        if(e.error!=SC133_OK)return e.error;
        if(!ok)return workspace_stopped(o)?SC133_CANCELLED:SC133_IO;
    }else for(uint64_t at=0;at<body;){
        if(workspace_stopped(o))return SC133_CANCELLED;
        size_t n=body-at>sizeof buf?sizeof buf:(size_t)(body-at);
        if(!o->body(o->source,at,buf,n))return SC133_IO;
        if(!workspace_emit_body(&e,at,buf,n))return e.error;
        at+=n;
    }
    if(e.at!=body)return SC133_INVALID;
    if(workspace_stopped(o))return SC133_CANCELLED;
    for(unsigned i=0;i<8;i++)h[i]=(uint8_t)"STYCAP04"[i];
    put_le(h+8,4,4);put_le(h+12,0x8664,4);put_le(h+16,manifest,8);put_le(h+24,body,8);
    crypto_sha512_final(&e.sha,h+32);
    if(!o->sign(o->authority,h,h+SC133_SIGNED))return SC133_AUTH;
    if(workspace_stopped(o))return SC133_CANCELLED;
    if(!o->write(o->stage,SC133_HEADER+body,key,SC133_PUBLIC_KEY)||!o->write(o->stage,0,h,sizeof h))return SC133_IO;
    struct sc133_workspace_manifest m;
    enum sc133_status rc=sc133_workspace_verify(o->readback,o->stage,SC133_HEADER+body+SC133_PUBLIC_KEY,key,&m);
    if(rc!=SC133_OK)return rc;
    if(workspace_stopped(o))return SC133_CANCELLED;
    if(m.manifest_bytes!=manifest||m.body_bytes!=body||!same(m.digest,h+32,64))return SC133_AUTH;
    *out=m;return SC133_OK;
}

enum sc133_status sc133_workspace_export(const struct sc133_workspace_ops *o,uint64_t manifest,uint64_t body,
 const uint8_t key[32],struct sc133_workspace_manifest *out){
 return workspace_export_impl(o,0,manifest,body,key,out);
}
enum sc133_status sc133_workspace_export_stream(const struct sc133_workspace_ops *o,sc133_workspace_stream stream,
 uint64_t manifest,uint64_t body,const uint8_t key[32],struct sc133_workspace_manifest *out){
 if(!stream)return SC133_INVALID;
 return workspace_export_impl(o,stream,manifest,body,key,out);
}
