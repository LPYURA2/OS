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
static bool resize(void *ctx,void *v,size_t old,size_t n){return s844_session_resize(ctx,v,old,n);}
static void retire(void *ctx,void *v,size_t n){assert(s844_session_release(ctx,v,n));}
static bool matched(void){return u.sessions==u.inline_sessions?s844_session_matches(&arena,0,0):s844_session_matches(&arena,u.sessions,u.session_capacity*sizeof(*u.sessions));}
static void tight_memory(void){
 /* One table page plus one extra free page. No full replacement will fit
  * once the table occupies both. Growth must use the existing allocation. */
 struct s844_lease blocker;
 void *scratch=s844_session_allocate(&arena,4096);assert(scratch);
 assert(s844_acquire(&arena,0x8462,1,&blocker));
 memset(scratch,0x37,4096);memset((void *)(uintptr_t)blocker.pa,0x6a,4096);
 assert(!s844_session_resize(&arena,scratch,4096,4097));
 assert(!s844_session_resize(&arena,scratch,4095,1024));
 for(size_t i=0;i<4096;i++)assert(((unsigned char*)scratch)[i]==0x37);
 assert(s844_session_resize(&arena,scratch,4096,100));
 for(size_t i=100;i<4096;i++)assert(!((unsigned char*)scratch)[i]);
 assert(s844_session_resize(&arena,scratch,100,4096));
 for(size_t i=0;i<100;i++)assert(((unsigned char*)scratch)[i]==0x37);
 for(size_t i=0;i<4096;i++)assert(((unsigned char*)(uintptr_t)blocker.pa)[i]==0x6a);
 assert(s844_session_release(&arena,scratch,4096)&&s844_release(&arena,blocker.owner,blocker));
 struct s844_lease tail;
 /* Reserve the first pages for the table by allocating a temporary span. */
 assert(s844_acquire(&arena,0x8462,2,&blocker));
 assert(s844_acquire(&arena,0x8463,S844_PAGES-2,&tail));
 assert(s844_release(&arena,blocker.owner,blocker));
 const size_t count=8192/sizeof(struct usr_session);
 uint32_t ids[8192/sizeof(struct usr_session)];
 for(size_t i=0;i<count;i++)assert(usr_create(&u,i+1,&ids[i])==USR_OK&&matched());
 assert(u.session_capacity==count);uint32_t sentinel=99;
 assert(usr_create(&u,count+1,&sentinel)==USR_FULL&&sentinel==99&&matched());
 assert(usr_select(&u,ids[count-1])==USR_OK);
 for(size_t i=0;i<count-5;i++)assert(usr_close(&u,ids[i])==USR_OK&&matched());
 unsigned used;assert(s844_count(&arena,&used)&&used==S844_PAGES-1);
 assert(usr_find(&u,ids[count-1])->state==USR_ACTIVE);
 assert(usr_lock(&u)==USR_OK);
 for(size_t i=count-5;i<count;i++)assert(usr_close(&u,ids[i])==USR_OK&&matched());
 assert(s844_release(&arena,tail.owner,tail));
 assert(s844_count(&arena,&used)&&used==0);
 puts("SESSION ARENA: exact arena-backed capacity, in-place resize, early page reclamation PASS");
}
static void relocation(void){
 const size_t count=4096/sizeof(struct usr_session);
 uint32_t ids[4096/sizeof(struct usr_session)+1];
 for(size_t i=0;i<5;i++)assert(usr_create(&u,i+1,&ids[i])==USR_OK&&matched());
 void *old=u.sessions;struct s844_lease blocker;
 assert(s844_acquire(&arena,0x8462,1,&blocker));
 memset((void *)(uintptr_t)blocker.pa,0x5c,4096);
 assert(usr_select(&u,ids[0])==USR_OK);
 for(size_t i=5;i<=count;i++)assert(usr_create(&u,i+1,&ids[i])==USR_OK&&matched());
 assert(u.sessions!=old&&usr_find(&u,ids[0])->state==USR_ACTIVE);
 for(size_t i=0;i<=count;i++)assert(usr_find(&u,ids[i])->account_id==i+1);
 for(size_t i=0;i<4096;i++)assert(!((unsigned char*)old)[i]&&((unsigned char*)(uintptr_t)blocker.pa)[i]==0x5c);
 assert(usr_lock(&u)==USR_OK);
 for(size_t i=0;i<=count;i++)assert(usr_close(&u,ids[i])==USR_OK&&matched());
 assert(s844_session_matches(&arena,0,0)&&s844_release(&arena,blocker.owner,blocker));
 puts("SESSION ARENA: obstructed grow, safe relocation, preserved active session PASS");
}
int main(void){
 assert(s844_init(&arena,(uintptr_t)memory));
 pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK);
 assert(usr_set_allocator(&u,(struct usr_allocator){&arena,alloc,retire,resize})==USR_OK&&matched());
 tight_memory();
 relocation();
 /* Original scale test, with no remaining sessions. */
 struct s844_lease native;assert(s844_acquire(&arena,0x8461,S844_PAGES,&native));
 uint32_t ids[1025];for(unsigned i=0;i<4;i++)assert(usr_create(&u,i+1,&ids[i])==USR_OK);
 uint32_t sentinel=99;uint32_t next=u.next_session;assert(usr_create(&u,5,&sentinel)==USR_FULL&&sentinel==99&&u.next_session==next&&matched());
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
