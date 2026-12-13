#include <styleos/style_capsule_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fixture {uint8_t *p;size_t n;uint64_t fail;};
static bool read_at(void *ctx,uint64_t at,uint8_t *p,size_t n){
    struct fixture *f=ctx;
    if(at>f->n||n>f->n-at||at>=f->fail||n>1024)return false;
    memcpy(p,f->p+(size_t)at,n);return true;
}
static void put(uint8_t *p,uint64_t n,unsigned size){for(unsigned i=0;i<size;i++){p[i]=(uint8_t)n;n>>=8;}}
static size_t add(uint8_t *p,unsigned kind,unsigned flags,const char *name,size_t n){
    size_t names=strlen(name);put(p,kind,4);put(p+4,flags,4);put(p+8,names,8);put(p+16,n,8);
    memcpy(p+SC133_RECORD,name,names);
    for(size_t i=0;i<n;i++)p[SC133_RECORD+names+i]=(uint8_t)(i*37u+(i>>8));
    return SC133_RECORD+names+n;
}
static void sign(uint8_t *p,size_t n,uint64_t count,const uint8_t sk[64]){
    memcpy(p,"STYCAP01",8);put(p+8,1,4);put(p+12,0x8664,4);put(p+16,count,8);put(p+24,n-SC133_HEADER,8);
    crypto_sha512(p+32,p+SC133_HEADER,n-SC133_HEADER);crypto_ed25519_sign(p+SC133_SIGNED,sk,p,SC133_SIGNED);
}
struct export_fixture { struct fixture stage; uint8_t sk[64]; unsigned writes; bool bad_name, bad_read, bad_sign, corrupt, cancel; };
static bool describe(void *ctx,uint64_t i,struct sc133_entry *e){
    struct export_fixture *f=ctx;
    static const char *names[]={"App.tea","Support.tea","prefs","prefs/config","files/media.bin","empty"};
    static const uint32_t kinds[]={SC133_APP,SC133_DEPENDENCY,SC133_SETTINGS,SC133_SETTINGS,SC133_DATA,SC133_DATA};
    static const uint64_t sizes[]={1234,700,0,5,131073,0};
    if(i>=6)return false;
    const char *name=f->bad_name&&i==4?"../escape":names[i];
    *e=(struct sc133_entry){kinds[i],i==2?SC133_DIRECTORY:0,(const uint8_t *)name,strlen(name),sizes[i]};return true;
}
static bool source_data(void *ctx,uint64_t i,uint64_t at,uint8_t *p,size_t n){
    struct export_fixture *f=ctx;
    if(n>1024||(f->bad_read&&i==4))return false;
    for(size_t j=0;j<n;j++)p[j]=(uint8_t)((at+j)*37u+((at+j)>>8));
    return true;
}
static bool stage_write(void *ctx,uint64_t at,const uint8_t *p,size_t n){
    struct export_fixture *f=ctx;f->writes++;
    if(at>=f->stage.fail||at>f->stage.n||n>f->stage.n-at||n>1024)return false;
    memcpy(f->stage.p+(size_t)at,p,n);
    if(!at&&f->corrupt)f->stage.p[SC133_HEADER+SC133_RECORD+7]^=1;
    return true;
}
static bool stage_read(void *ctx,uint64_t at,uint8_t *p,size_t n){return read_at(&((struct export_fixture *)ctx)->stage,at,p,n);}
static bool authority_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){
    struct export_fixture *f=ctx;if(f->bad_sign)return false;crypto_ed25519_sign(sig,f->sk,h,SC133_SIGNED);return true;
}
static bool cancelled(void *ctx){struct export_fixture *f=ctx;return f->cancel&&f->writes>8;}
static void export_test(const uint8_t sk[64],const uint8_t pk[32]){
    struct export_fixture f={.stage={calloc(1,140000),140000,UINT64_MAX}};assert(f.stage.p);memcpy(f.sk,sk,64);
    struct sc133_export_ops o={&f,&f,&f,describe,source_data,stage_write,stage_read,authority_sign,cancelled};
    struct sc133_manifest m={0};assert(sc133_export(&o,6,pk,&m)==SC133_OK);assert(m.records==6);
    struct sc133_manifest saved=m,again={0};assert(sc133_verify(stage_read,&f,m.bytes+SC133_HEADER,pk,&again)==SC133_OK);
    assert(!memcmp(&saved,&again,sizeof saved));
    uint8_t *expected=calloc(1,140000);assert(expected);size_t at=SC133_HEADER;
    at+=add(expected+at,SC133_APP,0,"App.tea",1234);at+=add(expected+at,SC133_DEPENDENCY,0,"Support.tea",700);
    at+=add(expected+at,SC133_SETTINGS,SC133_DIRECTORY,"prefs",0);at+=add(expected+at,SC133_SETTINGS,0,"prefs/config",5);
    at+=add(expected+at,SC133_DATA,0,"files/media.bin",131073);at+=add(expected+at,SC133_DATA,0,"empty",0);
    sign(expected,at,6,sk);assert(at==m.bytes+SC133_HEADER&&!memcmp(expected,f.stage.p,at));free(expected);
    memset(f.stage.p,0,f.stage.n);f.bad_name=true;assert(sc133_export(&o,6,pk,&m)==SC133_INVALID);assert(!f.stage.p[0]);f.bad_name=false;
    f.bad_read=true;assert(sc133_export(&o,6,pk,&m)==SC133_IO);assert(!f.stage.p[0]);f.bad_read=false;
    f.stage.fail=4096;assert(sc133_export(&o,6,pk,&m)==SC133_IO);assert(!f.stage.p[0]);f.stage.fail=UINT64_MAX;
    f.bad_sign=true;assert(sc133_export(&o,6,pk,&m)==SC133_AUTH);assert(!f.stage.p[0]);f.bad_sign=false;
    f.writes=0;f.cancel=true;assert(sc133_export(&o,6,pk,&m)==SC133_CANCELLED);assert(!f.stage.p[0]);f.cancel=false;
    f.corrupt=true;assert(sc133_export(&o,6,pk,&m)==SC133_AUTH);assert(!memcmp(&saved,&m,sizeof m));
    free(f.stage.p);puts("CAPSULE133 streaming export, independent exact envelope, source/write/sign failures, cancel and readback corruption PASS");
}
/* Same bounded transport for built-in or catalog portable state; no binary
 * record, no installation origin, no target match by display title. */
static bool state_describe(void *ctx,uint64_t i,struct sc133_entry *e){return i<4&&describe(ctx,i+2,e);}
static bool source_stream(void *ctx,uint64_t i,sc133_sink sink,void *out){
    struct sc133_entry e;uint8_t buf[1024];if(!describe(ctx,i,&e))return false;
    for(uint64_t at=0;at<e.data_bytes;){size_t n=e.data_bytes-at>sizeof buf?sizeof buf:(size_t)(e.data_bytes-at);
        if(!source_data(ctx,i,at,buf,n)||!sink(out,at,buf,n))return false;
        at+=n;
    }return true;
}
static bool state_stream(void *ctx,uint64_t i,sc133_sink sink,void *out){return i<4&&source_stream(ctx,i+2,sink,out);}
static void sign_state(uint8_t *p,size_t n,uint64_t count,const uint8_t sk[64],const uint8_t pk[32]){
    assert(n>=SC133_HEADER+SC133_PUBLIC_KEY);size_t payload=n-SC133_HEADER-SC133_PUBLIC_KEY;
    memcpy(p,"STYCAP03",8);put(p+8,3,4);put(p+12,0x8664,4);put(p+16,count,8);put(p+24,payload,8);
    crypto_sha512(p+32,p+SC133_HEADER,payload);crypto_ed25519_sign(p+SC133_SIGNED,sk,p,SC133_SIGNED);memcpy(p+n-SC133_PUBLIC_KEY,pk,32);
}
struct apply_fixture {
    unsigned begins,records,writes,publishes,discards;uint64_t next,seen;
    bool active,conflict,cancel,fail_begin,bad_bytes;enum sc133_status publish_result;
};
static bool apply_begin(void *ctx,const struct sc133_state_target *t){
    struct apply_fixture *f=ctx;assert(!f->active&&t->schema);f->begins++;f->active=true;return !f->fail_begin;
}
static bool apply_record(void *ctx,uint64_t i,const struct sc133_entry *e){
    struct apply_fixture *f=ctx;assert(f->active&&i==f->records);f->records++;f->next=0;
    const char *names[]={"prefs","prefs/config","files/media.bin","empty"};
    assert(i<4&&e->name_bytes==strlen(names[i])&&!memcmp(e->name,names[i],e->name_bytes));
    return !f->conflict;
}
static bool apply_write(void *ctx,uint64_t i,uint64_t at,const uint8_t *p,size_t n){
    struct apply_fixture *f=ctx;assert(f->active&&i+1==f->records&&at==f->next&&n<=1024);
    /* Real provider would stage these exact bytes, never live state. */
    for(size_t j=0;j<n;j++)if(p[j]!=(uint8_t)((at+j)*37u+((at+j)>>8)))f->bad_bytes=true;
    f->next+=n;f->seen+=n;f->writes++;return true;
}
static enum sc133_status apply_publish(void *ctx){
    struct apply_fixture *f=ctx;assert(f->active&&f->records==4&&f->seen==131078&&!f->bad_bytes);f->publishes++;return f->publish_result;
}
static void apply_discard(void *ctx){struct apply_fixture *f=ctx;assert(f->active);f->active=false;f->discards++;}
static bool apply_cancel(void *ctx){struct apply_fixture *f=ctx;return f->cancel&&f->writes>8;}
struct apply_source {struct export_fixture *f;bool mid_fail;};
static bool apply_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
    struct apply_source *s=ctx;if(s->mid_fail&&at>=4096&&at<8192)return false;return stage_read(s->f,at,p,n);
}
static void apply_test(struct export_fixture *f,size_t n,const uint8_t pk[32],const struct sc133_state_target *t,const struct sc133_state_manifest *m){
    struct sc133_record_review rows[4];uint8_t names[sizeof("prefsprefs/configfiles/media.binempty")-1];
    assert(sc133_state_inventory(stage_read,f,n,pk,m,rows,4,names,sizeof names)==SC133_OK);
    struct apply_source source={f,false};struct apply_fixture a={0};struct sc133_state_apply_ops ops={&a,apply_begin,apply_record,apply_write,apply_publish,apply_discard,apply_cancel};
#define APPLY(approval,target) sc133_state_apply_reviewed(apply_read,&source,n,pk,target,m,rows,4,names,sizeof names,approval,&ops)
    assert(APPLY(false,t)==SC133_CANCELLED&&!a.begins);
    struct sc133_state_target wrong=*t;wrong.schema++;
    assert(APPLY(true,&wrong)==SC133_AUTH&&!a.begins);
    assert(APPLY(true,t)==SC133_OK&&a.begins==1&&a.publishes==1&&a.discards==1&&!a.active);
    a=(struct apply_fixture){.conflict=true};assert(APPLY(true,t)==SC133_IO&&!a.publishes&&a.discards==1);
    a=(struct apply_fixture){.fail_begin=true};assert(APPLY(true,t)==SC133_IO&&!a.publishes&&a.discards==1);
    a=(struct apply_fixture){.cancel=true};assert(APPLY(true,t)==SC133_CANCELLED&&a.writes>8&&!a.publishes&&a.discards==1);
    a=(struct apply_fixture){.publish_result=SC133_IO};assert(APPLY(true,t)==SC133_IO&&a.publishes==1&&a.discards==1);
    a=(struct apply_fixture){0};f->stage.fail=4096;
    /* The footer read precedes begin; use a reader failure before stage. */
    assert(APPLY(true,t)==SC133_IO&&!a.begins);f->stage.fail=UINT64_MAX;
    source.mid_fail=true;assert(APPLY(true,t)==SC133_IO&&a.writes&&!a.publishes&&a.discards==1);source.mid_fail=false;
    a=(struct apply_fixture){0};size_t last_data=n-SC133_PUBLIC_KEY-SC133_RECORD-5-1;
    f->stage.p[last_data]^=1;assert(APPLY(true,t)==SC133_AUTH&&a.writes>8&&!a.publishes&&a.discards==1);
    a=(struct apply_fixture){0};sign_state(f->stage.p,n,5,f->sk,pk);assert(APPLY(true,t)==SC133_AUTH&&!a.begins);
    f->stage.p[last_data]^=1;sign_state(f->stage.p,n,5,f->sk,pk);
    a=(struct apply_fixture){0};names[0]^=1;assert(APPLY(true,t)==SC133_AUTH&&!a.records&&!a.publishes&&a.discards==1);names[0]^=1;
    a=(struct apply_fixture){0};rows[3].data_bytes=1;assert(APPLY(true,t)==SC133_AUTH&&!a.publishes&&a.discards==1);
#undef APPLY
    puts("CAPSULE133 reviewed state apply: exact target/records, bounded writes, conflict/cancel/tamper, single atomic publication gate, stage disposal PASS");
}
static void state_test(const uint8_t sk[64],const uint8_t pk[32]){
    struct export_fixture f={.stage={calloc(1,140000),140000,UINT64_MAX}};assert(f.stage.p);memcpy(f.sk,sk,64);
    struct sc133_export_ops o={&f,&f,&f,state_describe,0,stage_write,stage_read,authority_sign,cancelled};
    struct sc133_state_target t={.kind=SC133_STATE_BUILTIN,.schema=7,.identity={0x42,0x89}};
    struct sc133_state_manifest m={0},checked={0};
    assert(sc133_state_export_stream(&o,state_stream,4,&t,pk,&m)==SC133_OK);
    assert(m.manifest.format==3&&m.manifest.records==5&&m.settings==2&&m.data==2);
    size_t n=(size_t)m.manifest.bytes+SC133_HEADER+SC133_PUBLIC_KEY;
    uint8_t *expected=calloc(1,140000);assert(expected);size_t at=SC133_HEADER;
    at+=add(expected+at,SC133_STATE_TARGET,0,"target",SC133_STATE_TARGET_BYTES);
    size_t identity=SC133_HEADER+SC133_RECORD+6;put(expected+identity,t.kind,4);put(expected+identity+4,t.schema,4);memcpy(expected+identity+8,t.identity,32);
    size_t first_state=at;
    at+=add(expected+at,SC133_SETTINGS,SC133_DIRECTORY,"prefs",0);at+=add(expected+at,SC133_SETTINGS,0,"prefs/config",5);
    at+=add(expected+at,SC133_DATA,0,"files/media.bin",131073);at+=add(expected+at,SC133_DATA,0,"empty",0);
    at+=SC133_PUBLIC_KEY;sign_state(expected,at,5,sk,pk);assert(at==n&&!memcmp(expected,f.stage.p,n));
    uint8_t key[32]={0};assert(sc133_state_candidate_key(stage_read,&f,n,key)==SC133_OK&&!memcmp(key,pk,32));
    struct sc133_manifest full={0};struct sc133_shape shape={0};
    assert(sc133_candidate_key(stage_read,&f,n,key)==SC133_INVALID);
    assert(sc133_verify(stage_read,&f,n,pk,&full)==SC133_INVALID);
    assert(sc133_inspect(stage_read,&f,n,pk,&shape)==SC133_INVALID);
    assert(sc133_state_verify_for(stage_read,&f,n,pk,&t,&checked)==SC133_OK&&!memcmp(&checked.target,&t,sizeof t));
    struct sc133_record_review state_rows[4];uint8_t state_names[sizeof("prefsprefs/configfiles/media.binempty")-1];
    assert(checked.paths==sizeof state_names);
    assert(sc133_state_inventory(stage_read,&f,n,pk,&checked,state_rows,4,state_names,sizeof state_names)==SC133_OK);
    assert(!memcmp(state_names,"prefsprefs/configfiles/media.binempty",sizeof state_names));
    assert(state_rows[0].kind==SC133_SETTINGS&&state_rows[0].flags==SC133_DIRECTORY&&state_rows[2].kind==SC133_DATA&&state_rows[2].data_bytes==131073);
    apply_test(&f,n,pk,&t,&checked);
    struct sc133_state_manifest wrong_review=checked;wrong_review.target.identity[1]^=1;
    assert(sc133_state_inventory(stage_read,&f,n,pk,&wrong_review,state_rows,4,state_names,sizeof state_names)==SC133_AUTH);
    for(size_t j=0;j<sizeof state_rows;j++)assert(!((uint8_t*)state_rows)[j]);
    for(size_t j=0;j<sizeof state_names;j++)assert(!state_names[j]);
    f.stage.p[n-SC133_PUBLIC_KEY-1]^=1;assert(sc133_state_inventory(stage_read,&f,n,pk,&checked,state_rows,4,state_names,sizeof state_names)==SC133_AUTH);f.stage.p[n-SC133_PUBLIC_KEY-1]^=1;
    for(size_t j=0;j<sizeof state_rows;j++)assert(!((uint8_t*)state_rows)[j]);
    for(size_t j=0;j<sizeof state_names;j++)assert(!state_names[j]);
    struct sc133_state_manifest saved=checked;
    struct sc133_state_target wrong=t;wrong.schema++;
    assert(sc133_state_verify_for(stage_read,&f,n,pk,&wrong,&checked)==SC133_AUTH&&!memcmp(&saved,&checked,sizeof checked));
    wrong=t;wrong.identity[31]^=1;assert(sc133_state_verify_for(stage_read,&f,n,pk,&wrong,&checked)==SC133_AUTH&&!memcmp(&saved,&checked,sizeof checked));
    wrong=t;wrong.kind=SC133_STATE_CATALOG;assert(sc133_state_verify_for(stage_read,&f,n,pk,&wrong,&checked)==SC133_AUTH);
    f.stage.p[n-SC133_PUBLIC_KEY-1]^=1;assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_AUTH&&!memcmp(&saved,&checked,sizeof checked));f.stage.p[n-SC133_PUBLIC_KEY-1]^=1;
    f.stage.fail=4096;assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_IO&&!memcmp(&saved,&checked,sizeof checked));f.stage.fail=UINT64_MAX;
    /* Even a valid fresh signature cannot make an invalid identity or an
     * executable record part of a state-only capsule. */
    put(f.stage.p+identity+4,0,4);sign_state(f.stage.p,n,5,sk,pk);assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_INVALID);
    memcpy(f.stage.p,expected,n);memset(f.stage.p+identity+8,0,32);sign_state(f.stage.p,n,5,sk,pk);assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_INVALID);
    memcpy(f.stage.p,expected,n);put(f.stage.p+first_state,SC133_APP,4);sign_state(f.stage.p,n,5,sk,pk);assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_INVALID);
    memcpy(f.stage.p,expected,n);f.stage.p[SC133_HEADER+SC133_RECORD]='x';sign_state(f.stage.p,n,5,sk,pk);assert(sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_INVALID);
    assert(!memcmp(&saved,&checked,sizeof checked));
    /* Native catalog target is not a separate transport or a whitelist. */
    t.kind=SC133_STATE_CATALOG;t.identity[31]=0xee;t.schema=1;
    memset(f.stage.p,0,f.stage.n);assert(sc133_state_export_stream(&o,state_stream,4,&t,pk,&m)==SC133_OK);
    n=(size_t)m.manifest.bytes+SC133_HEADER+SC133_PUBLIC_KEY;
    assert(sc133_state_verify_for(stage_read,&f,n,pk,&t,&checked)==SC133_OK);
    apply_test(&f,n,pk,&t,&checked);
    saved=m;wrong=t;wrong.schema=0;
    assert(sc133_state_export_stream(&o,state_stream,4,&wrong,pk,&m)==SC133_INVALID&&!memcmp(&saved,&m,sizeof m));
    assert(sc133_state_export_stream(&o,state_stream,0,&t,pk,&m)==SC133_INVALID);
    assert(sc133_state_export_stream(&o,state_stream,UINT64_MAX,&t,pk,&m)==SC133_INVALID);
    memset(f.stage.p,0,f.stage.n);f.bad_name=true;assert(sc133_state_export_stream(&o,state_stream,4,&t,pk,&m)==SC133_INVALID&&!f.stage.p[0]);f.bad_name=false;
    f.writes=0;f.cancel=true;assert(sc133_state_export_stream(&o,state_stream,4,&t,pk,&m)==SC133_CANCELLED&&!f.stage.p[0]);f.cancel=false;
    o.describe=describe;assert(sc133_state_export_stream(&o,source_stream,6,&t,pk,&m)==SC133_INVALID&&!f.stage.p[0]);
    /* Existing v2 package path still works and state path rejects it. */
    assert(sc133_export_stream_portable(&o,source_stream,6,pk,&full)==SC133_OK);
    n=(size_t)full.bytes+SC133_HEADER+SC133_PUBLIC_KEY;assert(sc133_candidate_key(stage_read,&f,n,key)==SC133_OK);
    assert(sc133_verify(stage_read,&f,n,pk,&full)==SC133_OK&&full.format==2);
    assert(sc133_state_candidate_key(stage_read,&f,n,key)==SC133_INVALID&&sc133_state_verify(stage_read,&f,n,pk,&checked)==SC133_INVALID);
    free(expected);free(f.stage.p);puts("CAPSULE133 state-only v3: independent exact envelope, built-in/catalog identity and schema, bounded payload, tamper/IO/cancel, executable refusal, v1/v2 separation PASS");
}
static void workspace_test(const uint8_t sk[64],const uint8_t pk[32]){
    const size_t body=131073,manifest=1537,total=SC133_HEADER+body+SC133_PUBLIC_KEY;
    struct fixture source={calloc(1,body),body,UINT64_MAX};assert(source.p);
    for(size_t i=0;i<body;i++)source.p[i]=(uint8_t)(i*31u+(i>>7));
    struct export_fixture f={.stage={calloc(1,total),total,UINT64_MAX}};assert(f.stage.p);memcpy(f.sk,sk,64);
    struct sc133_workspace_ops o={.source=&source,.stage=&f,.authority=&f,.body=read_at,
        .write=stage_write,.readback=stage_read,.sign=authority_sign,.cancelled=cancelled};
    struct sc133_workspace_manifest m={0},again={0};
    assert(sc133_workspace_export(&o,manifest,body,pk,&m)==SC133_OK);
    assert(m.manifest_bytes==manifest&&m.body_bytes==body);
    assert(!memcmp(f.stage.p,"STYCAP04",8)&&!memcmp(f.stage.p+SC133_HEADER,source.p,body));
    uint8_t expected[SC133_HEADER]={0},candidate[32];
    memcpy(expected,"STYCAP04",8);put(expected+8,4,4);put(expected+12,0x8664,4);
    put(expected+16,manifest,8);put(expected+24,body,8);crypto_sha512(expected+32,source.p,body);
    crypto_ed25519_sign(expected+SC133_SIGNED,sk,expected,SC133_SIGNED);
    assert(!memcmp(expected,f.stage.p,sizeof expected)&&!memcmp(pk,f.stage.p+total-SC133_PUBLIC_KEY,32));
    assert(sc133_workspace_candidate_key(stage_read,&f,total,candidate)==SC133_OK&&!memcmp(candidate,pk,32));
    assert(sc133_workspace_verify(stage_read,&f,total,pk,&again)==SC133_OK&&!memcmp(&m,&again,sizeof m));
    struct sc133_manifest old;struct sc133_state_manifest state;
    assert(sc133_verify(stage_read,&f,total,pk,&old)==SC133_INVALID);
    assert(sc133_candidate_key(stage_read,&f,total,candidate)==SC133_INVALID);
    assert(sc133_state_verify(stage_read,&f,total,pk,&state)==SC133_INVALID);
    assert(sc133_state_candidate_key(stage_read,&f,total,candidate)==SC133_INVALID);
    const size_t changed[]={16,SC133_SIGNED,SC133_HEADER+5,SC133_HEADER+manifest+9,total-1};
    for(size_t i=0;i<sizeof changed/sizeof changed[0];i++){
        f.stage.p[changed[i]]^=1;assert(sc133_workspace_verify(stage_read,&f,total,pk,&again)!=SC133_OK);
        assert(!memcmp(&m,&again,sizeof m));f.stage.p[changed[i]]^=1;
    }
    assert(sc133_workspace_verify(stage_read,&f,total-1,pk,&again)==SC133_INVALID);
    f.stage.fail=4096;assert(sc133_workspace_verify(stage_read,&f,total,pk,&again)==SC133_IO);f.stage.fail=UINT64_MAX;
    memset(f.stage.p,0,total);
    assert(sc133_workspace_export(&o,0,body,pk,&again)==SC133_INVALID&&!f.stage.p[0]);
    assert(sc133_workspace_export(&o,body+1,body,pk,&again)==SC133_INVALID&&!f.stage.p[0]);
    assert(sc133_workspace_export(&o,1,UINT64_MAX,pk,&again)==SC133_INVALID&&!f.stage.p[0]);
    source.fail=4096;assert(sc133_workspace_export(&o,manifest,body,pk,&again)==SC133_IO&&!f.stage.p[0]);source.fail=UINT64_MAX;
    f.stage.fail=4096;assert(sc133_workspace_export(&o,manifest,body,pk,&again)==SC133_IO&&!f.stage.p[0]);f.stage.fail=UINT64_MAX;
    f.bad_sign=true;assert(sc133_workspace_export(&o,manifest,body,pk,&again)==SC133_AUTH&&!f.stage.p[0]);f.bad_sign=false;
    f.writes=0;f.cancel=true;assert(sc133_workspace_export(&o,manifest,body,pk,&again)==SC133_CANCELLED&&!f.stage.p[0]);f.cancel=false;
    f.corrupt=true;assert(sc133_workspace_export(&o,manifest,body,pk,&again)==SC133_AUTH&&!memcmp(&m,&again,sizeof m));
    free(source.p);free(f.stage.p);
    puts("CAPSULE133 workspace v4: exact signed manifest and payload envelope, bounded streaming, legacy separation, tamper, IO, cancel and readback PASS");
}
int main(void){
    uint8_t seed[32]={1},sk[64],pk[32],other[32]={2};crypto_ed25519_key_pair(sk,pk,seed);
    struct fixture f={calloc(1,140000),0,UINT64_MAX};assert(f.p);
    size_t at=SC133_HEADER;
    at+=add(f.p+at,SC133_APP,0,"App.tea",1234);
    at+=add(f.p+at,SC133_DEPENDENCY,0,"Support.tea",700);
    at+=add(f.p+at,SC133_SETTINGS,SC133_DIRECTORY,"prefs",0);
    at+=add(f.p+at,SC133_SETTINGS,0,"prefs/config",5);
    size_t last=at;
    at+=add(f.p+at,SC133_DATA,0,"files/media.bin",131073);
    f.n=at;sign(f.p,at,5,sk);
    struct sc133_manifest m={0};assert(sc133_verify(read_at,&f,at,pk,&m)==SC133_OK);
    assert(m.records==5&&m.bytes==at-SC133_HEADER);
    struct sc133_shape shape={0};assert(sc133_inspect(read_at,&f,at,pk,&shape)==SC133_OK);
    assert(shape.packages==2&&shape.package_max==1234&&shape.settings==2&&shape.data==1&&shape.paths==strlen("App.teaSupport.teaprefsprefs/configfiles/media.bin"));
    struct sc133_record_review rows[5];uint8_t names[sizeof("App.teaSupport.teaprefsprefs/configfiles/media.bin")-1];
    assert(sc133_inventory(read_at,&f,at,pk,&shape,rows,5,names,sizeof names)==SC133_OK);
    assert(!memcmp(names,"App.teaSupport.teaprefsprefs/configfiles/media.bin",sizeof names));
    assert(rows[0].kind==SC133_APP&&rows[1].kind==SC133_DEPENDENCY&&rows[2].flags==SC133_DIRECTORY&&rows[4].data_bytes==131073);
    assert(rows[4].name_bytes==sizeof("files/media.bin")-1&&!memcmp(names+rows[4].name_offset,"files/media.bin",rows[4].name_bytes));
    f.p[at-1]^=1;assert(sc133_inventory(read_at,&f,at,pk,&shape,rows,5,names,sizeof names)==SC133_AUTH);f.p[at-1]^=1;
    for(size_t i=0;i<sizeof rows;i++)assert(!((uint8_t *)rows)[i]);
    for(size_t i=0;i<sizeof names;i++)assert(!names[i]);
    struct sc133_shape wrong=shape;wrong.manifest.digest[0]^=1;
    assert(sc133_inventory(read_at,&f,at,pk,&wrong,rows,5,names,sizeof names)==SC133_AUTH);
    f.fail=4096;assert(sc133_inventory(read_at,&f,at,pk,&shape,rows,5,names,sizeof names)==SC133_IO);f.fail=UINT64_MAX;
    for(size_t i=0;i<sizeof rows;i++)assert(!((uint8_t *)rows)[i]);
    for(size_t i=0;i<sizeof names;i++)assert(!names[i]);
    puts("CAPSULE133 exact authenticated inventory: ordered names, directory metadata, bound digest, no partial review on tamper/IO PASS");
    struct sc133_shape original=shape;
    f.p[at-1]^=1;assert(sc133_inspect(read_at,&f,at,pk,&shape)==SC133_AUTH&&!memcmp(&shape,&original,sizeof shape));f.p[at-1]^=1;
    puts("CAPSULE133 authenticated sizing: multiple packages, maximum package rather than archive, separate settings/data counts, unchanged output on tamper PASS");
    struct sc133_manifest saved=m;
    assert(sc133_verify(read_at,&f,at,other,&m)==SC133_AUTH);
    assert(sc133_verify(read_at,&f,at-1,pk,&m)==SC133_INVALID);
    f.p[at-1]^=1;assert(sc133_verify(read_at,&f,at,pk,&m)==SC133_AUTH);f.p[at-1]^=1;
    f.fail=4096;assert(sc133_verify(read_at,&f,at,pk,&m)==SC133_IO);f.fail=UINT64_MAX;
    const char *bad[]={"../escape","/absolute","x//y","x/./y","x/../y","x/","C:drive","a\\b","."};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){
        f.n=last+add(f.p+last,SC133_DATA,0,bad[i],0);sign(f.p,f.n,5,sk);
        assert(sc133_verify(read_at,&f,f.n,pk,&m)==SC133_INVALID);
    }
    f.n=last+add(f.p+last,SC133_APP,0,"Duplicate.tea",1);sign(f.p,f.n,5,sk);
    assert(sc133_verify(read_at,&f,f.n,pk,&m)==SC133_INVALID);
    f.n=last+add(f.p+last,SC133_DATA,SC133_DIRECTORY,"folder",1);sign(f.p,f.n,5,sk);
    assert(sc133_verify(read_at,&f,f.n,pk,&m)==SC133_INVALID);
    f.n=last+add(f.p+last,SC133_DATA,0,"empty",0);sign(f.p,f.n,4,sk);
    assert(sc133_verify(read_at,&f,f.n,pk,&m)==SC133_INVALID);
    assert(!memcmp(&saved,&m,sizeof m));
    sign(f.p,f.n,5,sk);assert(sc133_verify(read_at,&f,f.n,pk,&m)==SC133_OK);
    export_test(sk,pk);
    state_test(sk,pk);
    workspace_test(sk,pk);
    free(f.p);puts("CAPSULE133 signed streaming envelope, 131073 bytes, empty data, signature, corruption, traversal, record shape, IO and unchanged output PASS");
}
