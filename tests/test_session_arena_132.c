#include <styleos/physical_arena_844.h>
#include <styleos/user_session_runtime.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(4096) unsigned char memory[S844_BYTES];
static struct s844_arena arena;
static struct usr_runtime u;
static struct pr_table p;
static struct ws_service w;
static void *alloc(void *ctx,size_t n){return s844_session_allocate(ctx,n);}
static void retire(void *ctx,void *v,size_t n){assert(s844_session_release(ctx,v,n));}
static bool matched(void){return u.sessions==u.inline_sessions?s844_session_matches(&arena,0,0):s844_session_matches(&arena,u.sessions,u.session_capacity*sizeof(*u.sessions));}
int main(void){
 assert(s844_init(&arena,(uintptr_t)memory));
 pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK);
 assert(usr_set_allocator(&u,(struct usr_allocator){&arena,alloc,retire})==USR_OK&&matched());
 struct s844_lease native;assert(s844_acquire(&arena,0x8461,S844_PAGES,&native));
 uint32_t ids[1025];for(unsigned i=0;i<4;i++)assert(usr_create(&u,i+1,&ids[i])==USR_OK);
 uint32_t sentinel=99;assert(usr_create(&u,5,&sentinel)==USR_FULL&&sentinel==99&&u.next_session==5&&matched());
 assert(s844_release(&arena,native.owner,native));
 assert(s844_acquire(&arena,0x8461,44,&native));memset((void *)(uintptr_t)native.pa,0x6b,44*4096);
 assert(usr_select(&u,ids[0])==USR_OK);
 for(unsigned i=4;i<1025;i++){assert(usr_create(&u,i+1,&ids[i])==USR_OK);assert(matched());}
 unsigned native_used=0,all_used=0;assert(s844_native_count(&arena,&native_used)&&native_used==44);
 assert(s844_count(&arena,&all_used)&&all_used>native_used);
 assert(u.selected_session==ids[0]&&usr_find(&u,ids[0])->state==USR_ACTIVE);
 for(unsigned i=0;i<1025;i++)assert(usr_find(&u,ids[i])->account_id==i+1);
 assert(usr_lock(&u)==USR_OK);
 for(unsigned i=0;i<1025;i++)assert(usr_close(&u,ids[i])==USR_OK&&matched());
 assert(u.sessions==u.inline_sessions&&s844_count(&arena,&all_used)&&all_used==44);
 for(size_t i=0;i<44*4096;i++)assert(memory[i]==0x6b);
 assert(s844_release(&arena,native.owner,native));
 assert(s844_count(&arena,&all_used)&&!all_used);
 for(size_t i=0;i<sizeof memory;i++)assert(!memory[i]);
 puts("SESSION ARENA: 1025 session records, OOM, native page isolation, exact ledger, all pages reclaimed PASS");
 return 0;
}
