#include <styleos/physical_arena_844.h>
#include <styleos/physical_memory_132.h>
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
static void *pm_alloc(void *ctx,size_t n){return pm132_table_allocate(ctx,n);}
static bool pm_resize(void *ctx,void *v,size_t old,size_t n){return pm132_table_resize(ctx,v,old,n);}
static void pm_retire(void *ctx,void *v,size_t n){assert(pm132_table_release(ctx,v,n));}
static void pm_session_tests(void){
 /* Separate supervisor pages: a native arena at full capacity cannot
  * prevent a session table from growing in already admitted kernel RAM. */
 static _Alignas(4096) unsigned char storage[16*4096];
 static struct pm132_page ledger[16];
 static struct pm132 pool;static struct pm132_table_store table;
 static struct pm132_region region={0x100000,16,storage,ledger,sizeof ledger};
 static struct usr_runtime users;static struct pr_table registry;static struct ws_service windows;
 assert(pm132_init(&pool,&region,1)&&pm132_table_start(&table,&pool,0x13270002));
 void *a=pm132_table_allocate(&table,100),*b=pm132_table_allocate(&table,4096);assert(a&&b&&a!=b);
 memset(a,0x31,100);memset(b,0x45,4096);
 assert(!pm132_table_resize(&table,a,100,4097)&&!pm132_table_matches(&table,a,100));
 assert(!pm132_table_release(&table,a,101)&&pm132_table_release(&table,b,4096));
 assert(pm132_table_resize(&table,a,100,4097)&&pm132_table_matches(&table,a,4097));
 for(size_t i=0;i<100;i++)assert(((unsigned char*)a)[i]==0x31);
 for(size_t i=100;i<4097;i++)assert(!((unsigned char*)a)[i]);
 assert(pm132_table_release(&table,a,4097)&&pm132_table_matches(&table,0,0));
 pr_init(&registry);ws_init(&windows);assert(usr_init(&users,&registry,&windows)==USR_OK);
 assert(usr_set_allocator(&users,(struct usr_allocator){&table,pm_alloc,pm_retire,pm_resize})==USR_OK);
 struct s844_lease native;assert(s844_acquire(&arena,0x8461,S844_PAGES,&native));
 uint32_t ids[1025];
 for(unsigned i=0;i<1025;i++)assert(usr_create(&users,i+1,&ids[i])==USR_OK);
 assert(pm132_table_matches(&table,users.sessions,users.session_capacity*sizeof(*users.sessions)));
 assert(usr_select(&users,ids[0])==USR_OK);
 for(unsigned i=1;i<1025;i++)assert(usr_find(&users,ids[i])->account_id==i+1&&usr_close(&users,ids[i])==USR_OK);
 assert(users.selected_session==ids[0]&&usr_lock(&users)==USR_OK&&usr_close(&users,ids[0])==USR_OK);
 struct pm132_stats stats;unsigned used;
 assert(pm132_table_matches(&table,0,0)&&pm132_stats(&pool,&stats)&&!stats.used);
 assert(s844_count(&arena,&used)&&used==S844_PAGES&&s844_release(&arena,native.owner,native));
 for(size_t i=0;i<sizeof storage;i++)assert(!storage[i]);
 puts("PM132 session backing: 1025 records while native pool full, owner isolation, exact resize and all pages reclaimed PASS");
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
 pm_session_tests();
 return 0;
}
