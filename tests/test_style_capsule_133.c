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
    free(f.p);puts("CAPSULE133 signed streaming envelope, 131073 bytes, empty data, signature, corruption, traversal, record shape, IO and unchanged output PASS");
}
