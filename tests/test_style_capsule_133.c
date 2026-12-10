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
    free(f.p);puts("CAPSULE133 signed streaming envelope, 131073 bytes, empty data, signature, corruption, traversal, record shape, IO and unchanged output PASS");
}
