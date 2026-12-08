#define _GNU_SOURCE
#include <styleos/physical_memory_132.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
static _Alignas(4096) unsigned char small[16*4096],other[8*4096];
static struct pm132_page meta[16],meta2[8];
static void small_tests(void){
 struct pm132 a={0};struct pm132_region r[]={{0x100000,16,small,meta,sizeof meta},{0x100000000,8,other,meta2,sizeof meta2}};
 memset(meta,0x55,sizeof meta);r[1].pa=r[0].pa;assert(!pm132_init(&a,r,2)&&!a.ready&&meta[0].owner==0x55555555);r[1].pa=0x100000000;
 r[1].mapping=small;assert(!pm132_init(&a,r,2)&&!a.ready);r[1].mapping=other;
 r[1].ledger=meta;assert(!pm132_init(&a,r,2)&&!a.ready);r[1].ledger=meta2;
 r[1].ledger_bytes=1;assert(!pm132_init(&a,r,2)&&!a.ready);r[1].ledger_bytes=sizeof meta2;
 memset(small,0xa5,sizeof small);memset(other,0x5a,sizeof other);
 assert(pm132_init(&a,r,2));assert(!pm132_init(&a,r,2));
 struct pm132_stats s;assert(pm132_stats(&a,&s)&&s.total==24&&s.free==24&&s.largest_run==16);
 struct pm132_lease l,m,out={123,456,7,8};
 assert(!pm132_acquire(&a,1,17,&out)&&out.pa==123&&a.next==1);
 assert(!pm132_acquire(&a,1,1,(void*)small)&&a.used==0);
 assert(pm132_acquire(&a,1,16,&l)&&l.pa==r[0].pa&&pm132_live(&a,l));
 assert(pm132_acquire(&a,2,8,&m)&&m.pa==r[1].pa&&pm132_live(&a,m));
 assert(pm132_stats(&a,&s)&&s.used==24&&s.free==0);
 for(size_t i=0;i<sizeof small;i++)assert(!small[i]);
 for(size_t i=0;i<sizeof other;i++)assert(!other[i]);
 memset(small,0x77,sizeof small);memset(other,0x99,sizeof other);
 struct pm132_lease bad=l;bad.pages--;assert(!pm132_release(&a,1,bad)&&small[0]==0x77);
 bad=l;bad.pa+=4096;bad.pages--;assert(!pm132_release(&a,1,bad)&&small[0]==0x77);
 assert(!pm132_release(&a,2,l)&&small[0]==0x77);
 meta[1].generation++;assert(!pm132_release(&a,1,l)&&!pm132_stats(&a,&s));meta[1].generation--;
 assert(pm132_release(&a,1,l)&&!pm132_live(&a,l));
 assert(pm132_acquire(&a,1,16,&bad)&&bad.generation!=l.generation&&bad.pa==l.pa&&!pm132_release(&a,1,l));
 assert(other[0]==0x99&&pm132_release(&a,1,bad)&&pm132_release(&a,2,m));
 assert(pm132_stats(&a,&s)&&s.free==24&&s.used==0);
 struct pm132_lease one[24];for(unsigned i=0;i<24;i++)assert(pm132_acquire(&a,i+1,1,&one[i]));
 for(unsigned i=0;i<24;i+=2)assert(pm132_release(&a,i+1,one[i]));
 assert(pm132_stats(&a,&s)&&s.free==12&&s.largest_run==1&&!pm132_acquire(&a,1,2,&out));
 for(unsigned i=1;i<24;i+=2)assert(pm132_release(&a,i+1,one[i]));
 a.next=UINT32_MAX;assert(pm132_acquire(&a,1,1,&l)&&pm132_acquire(&a,1,1,&m)&&m.generation==UINT64_C(4294967296));
 assert(pm132_release(&a,1,l)&&pm132_release(&a,1,m));
 a.next=UINT64_MAX;assert(!pm132_acquire(&a,1,1,&out)&&a.used==0);
 puts("PM132: disjoint ranges, invalid admission, exact leases, stale/double/foreign refusal, fragmentation, generation boundary PASS");
}
static void large_tests(void){
 /* Sparse host mappings: model 4 GiB total admitted pages across a physical
  * hole, without claiming physical RAM or touching all 4 GiB. */
 const size_t bytes=(size_t)2<<30,pages=bytes/4096;
 struct pm132_region r[2];struct pm132 a={0};
 for(unsigned i=0;i<2;i++){
  void *v=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);assert(v!=MAP_FAILED);
  struct pm132_page *m=calloc(pages,sizeof(*m));assert(m);
  r[i]=(struct pm132_region){i?UINT64_C(0x100000000):UINT64_C(0x100000),pages,v,m,pages*sizeof(*m)};
 }
 assert(pm132_init(&a,r,2));struct pm132_stats s;assert(pm132_stats(&a,&s)&&s.total==1048576&&s.free==s.total&&s.largest_run==pages);
 struct pm132_lease l;assert(pm132_acquire(&a,1,16384,&l)&&l.pages==16384); /* 64 MiB Argon2 scratch-sized allocation */
 assert(pm132_stats(&a,&s)&&s.used==16384&&s.free==1032192);
 unsigned char *v=r[0].mapping;assert(v[0]==0&&v[64*1024*1024-1]==0);v[0]=42;v[64*1024*1024-1]=43;
 assert(pm132_release(&a,1,l)&&!v[0]&&!v[64*1024*1024-1]);
 assert(pm132_stats(&a,&s)&&s.free==1048576&&s.used==0);
 for(unsigned i=0;i<2;i++){assert(!munmap(r[i].mapping,bytes));free(r[i].ledger);}
 printf("PM132: 4 GiB sparse host mapping, %llu pages, 64 MiB allocation and scrub/release PASS\n",(unsigned long long)s.total);
}
static void resize_tests(void){
 struct pm132 a={0};struct pm132_region r={0x100000,16,small,meta,sizeof meta};
 assert(pm132_init(&a,&r,1));struct pm132_lease l,block;
 assert(pm132_acquire(&a,11,2,&l)&&pm132_acquire(&a,12,2,&block));
 memset(small,0x55,8192);struct pm132_lease old=l;
 assert(!pm132_resize(&a,11,&l,3)&&l.generation==old.generation&&l.pages==2&&small[8191]==0x55);
 assert(!pm132_resize(&a,12,&l,1)&&pm132_live(&a,l));
 assert(pm132_release(&a,12,block)&&pm132_resize(&a,11,&l,8));
 assert(l.pa==old.pa&&l.generation!=old.generation&&!pm132_live(&a,old));
 for(size_t i=0;i<8192;i++)assert(small[i]==0x55);
 for(size_t i=8192;i<32768;i++)assert(!small[i]);
 memset(small+4096,0x99,28672);old=l;
 assert(pm132_resize(&a,11,&l,1)&&!pm132_live(&a,old)&&small[0]==0x55);
 for(size_t i=4096;i<32768;i++)assert(!small[i]);
 struct pm132_stats s;assert(pm132_stats(&a,&s)&&s.used==1&&s.free==15);
 assert(pm132_release(&a,11,l)&&pm132_stats(&a,&s)&&s.used==0);
 puts("PM132 resize: exact owner, atomic refusal, stale receipt, data preservation, scrub and reclaim PASS");
}
static void owner_tests(void){
 /* 65 independently acquired page-table-sized runs, a sparse receipt set,
  * other pool clients, OOM, stale copies and exact reclamation. Host model. */
 enum { N=65, PAGES=32, TOTAL=N*PAGES+1, OWNER=0x13270006 };
 size_t bytes=(size_t)TOTAL*4096;unsigned char *v=aligned_alloc(4096,bytes);
 struct pm132_page *m=calloc(TOTAL,sizeof *m);assert(v&&m);
 struct pm132_region r={UINT64_C(0x100000000),TOTAL,v,m,TOTAL*sizeof *m};
 struct pm132 a={0};struct pm132_lease ls[N+2]={0},other={0},out={0};
 assert(pm132_init(&a,&r,1)&&pm132_owner_matches(&a,OWNER,0,0));
 assert(pm132_acquire(&a,0x13270002,1,&other));
 for(size_t i=0;i<N;i++)assert(pm132_acquire(&a,OWNER,PAGES,&ls[i]));
 assert(pm132_owner_matches(&a,OWNER,ls,N+2));
 assert(!pm132_owner_matches(&a,OWNER,ls,N-1)&&!pm132_owner_matches(&a,OWNER,0,0));
 assert(!pm132_owner_matches(&a,OWNER,0,N)&&!pm132_owner_matches(&a,OWNER,ls,0));
 ls[N]=ls[0];assert(!pm132_owner_matches(&a,OWNER,ls,N+2));
 ls[N]=other;assert(!pm132_owner_matches(&a,OWNER,ls,N+2));
 ls[N]=(struct pm132_lease){.pa=4096};assert(!pm132_owner_matches(&a,OWNER,ls,N+2));
 ls[N]=(struct pm132_lease){0};
 assert(!pm132_acquire(&a,OWNER,1,&out)&&!out.generation);
 struct pm132_lease old=ls[10];size_t at=(size_t)(old.pa-r.pa);
 memset(v+at,0x7d,PAGES*4096);v[0]=0x42;
 assert(pm132_release(&a,OWNER,old));ls[10]=(struct pm132_lease){0};
 assert(pm132_owner_matches(&a,OWNER,ls,N+2));
 for(size_t i=0;i<PAGES*4096;i++)assert(!v[at+i]);
 assert(v[0]==0x42&&pm132_acquire(&a,OWNER,PAGES,&ls[N+1]));
 assert(ls[N+1].pa==old.pa&&ls[N+1].generation!=old.generation);
 ls[10]=old;assert(!pm132_owner_matches(&a,OWNER,ls,N+2));ls[10]=(struct pm132_lease){0};
 assert(pm132_owner_matches(&a,OWNER,ls,N+2));
 for(size_t i=0;i<N+2;i++)if(ls[i].generation){assert(pm132_release(&a,OWNER,ls[i]));ls[i]=(struct pm132_lease){0};}
 struct pm132_stats s;assert(pm132_owner_matches(&a,OWNER,ls,N+2)&&pm132_stats(&a,&s)&&s.used==1&&v[0]==0x42);
 assert(pm132_release(&a,other.owner,other)&&pm132_stats(&a,&s)&&!s.used);
 free(m);free(v);puts("PM132 owner inventory: 65 table-sized leases, sparse, foreign/stale/duplicate/orphan/OOM refusal, scrub and reclaim PASS (host)");
}
static void group_tests(void){
 /* 16 GiB sparse host model; only the 64 MiB ledger and allocated pages
  * are touched. No firmware ownership or hardware mapping is implied. */
 enum {N=8};const size_t bytes=(size_t)8<<30,pages=bytes/4096;
 struct pm132_region r[2];struct pm132 p={0};
 for(unsigned i=0;i<2;i++){
  void *v=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);assert(v!=MAP_FAILED);
  struct pm132_page *m=calloc(pages,sizeof *m);assert(m);
  r[i]=(struct pm132_region){i?UINT64_C(0x400000000):UINT64_C(0x100000),pages,v,m,pages*sizeof *m};
 }
 assert(pm132_init(&p,r,2));struct pm132_stats st;
 assert(pm132_stats(&p,&st)&&st.total==UINT64_C(4194304));
 struct pm132_table_store stores[N]={0};struct pm132_table_binding b[N];
 for(unsigned i=0;i<N;i++){
  assert(pm132_table_start_shared(&stores[i],&p,100+i));
  b[i]=(struct pm132_table_binding){&stores[i],0,0};
  if(i%2==0){b[i].bytes=4097+i;b[i].data=pm132_table_allocate(&stores[i],b[i].bytes);assert(b[i].data);}
 }
 struct pm132_lease unrelated,extra,out={.pa=123};
 assert(pm132_acquire(&p,200,2,&unrelated)&&pm132_tables_match(&p,b,N));
 /* An unrelated owner's corrupt continuation must still reject the group. */
 size_t pos=(unrelated.pa-r[0].pa)/4096;
 ++r[0].ledger[pos+1].generation;assert(!pm132_tables_match(&p,b,N));--r[0].ledger[pos+1].generation;
 /* Orphan for an empty or occupied represented store, including valid
  * additional pages whose receipt is not in the group. */
 for(unsigned i=0;i<2;i++){
  assert(pm132_acquire(&p,100+i,1,&extra)&&!pm132_tables_match(&p,b,N));
  assert(pm132_release(&p,100+i,extra)&&pm132_tables_match(&p,b,N));
 }
 struct pm132_table_binding old=b[1];b[1]=b[0];assert(!pm132_tables_match(&p,b,N));b[1]=old;
 assert(!pm132_tables_match(&p,(struct pm132_table_binding *)b[0].data,N));
 /* A free-run candidate found early must not hide a malformed free page
  * in the last region, and refusal must not change any output/data. */
 uint64_t before=p.next,used=p.used;unsigned char *last=(unsigned char*)r[0].mapping+(pos+2)*4096;*last=0x5a;
 r[1].ledger[pages-1].owner=999;
 assert(!pm132_tables_match(&p,b,N)&&!pm132_acquire(&p,201,1,&out)&&out.pa==123&&p.next==before&&p.used==used&&*last==0x5a);
 r[1].ledger[pages-1].owner=0;
 assert(pm132_acquire(&p,201,1,&out)&&out.pa==unrelated.pa+2*4096&&!*last);
 assert(pm132_release(&p,201,out)&&pm132_release(&p,200,unrelated));
 for(unsigned i=0;i<N;i++)if(b[i].data){assert(pm132_table_release(&stores[i],(void*)b[i].data,b[i].bytes));b[i].data=0;b[i].bytes=0;}
 assert(pm132_tables_match(&p,b,N)&&pm132_stats(&p,&st)&&!st.used);
 for(unsigned i=0;i<2;i++){assert(!munmap(r[i].mapping,bytes));free(r[i].ledger);}
 puts("PM132: 16 GiB sparse host model, eight shared owners, exact receipts, late corruption/atomic first-fit and reclaim PASS");
}
static void receipt_tests(void){
 enum {N=65,PAGES=128};size_t bytes=PAGES*4096u;
 unsigned char *v=aligned_alloc(4096,bytes);struct pm132_page *m=calloc(PAGES,sizeof *m);assert(v&&m);
 struct pm132_region r={UINT64_C(0x100000000),PAGES,v,m,PAGES*sizeof *m};
 struct pm132 a={0};struct pm132_table_store store={0},foreign={0};
 assert(pm132_init(&a,&r,1)&&pm132_table_start_shared(&store,&a,11)&&pm132_table_start_shared(&foreign,&a,12));
 struct pm132_lease *ls=pm132_table_allocate(&store,N*sizeof *ls);assert(ls);
 for(unsigned i=0;i<N;i++){struct pm132_lease l;assert(pm132_acquire(&a,13,1,&l));ls[i]=l;}
 assert(!pm132_owner_matches(&a,13,ls,N)); /* external rule unchanged */
 assert(pm132_owner_matches_table(&a,13,&store,ls,N));
 assert(!pm132_owner_matches_table(&a,11,&store,ls,N));
 assert(!pm132_owner_matches_table(&a,13,&foreign,ls,N));
 assert(!pm132_owner_matches_table(&a,13,&store,ls+1,N-1));
 assert(!pm132_owner_matches_table(&a,13,&store,ls,N-1));
 struct pm132_lease prior=ls[1];ls[1]=ls[0];assert(!pm132_owner_matches_table(&a,13,&store,ls,N));ls[1]=prior;
 ++ls[64].generation;assert(!pm132_owner_matches_table(&a,13,&store,ls,N));--ls[64].generation;
 struct pm132_lease orphan;assert(pm132_acquire(&a,13,1,&orphan));
 assert(!pm132_owner_matches_table(&a,13,&store,ls,N));assert(pm132_release(&a,13,orphan));
 /* A second valid lease for the receipt owner makes its storage ambiguous. */
 assert(pm132_acquire(&a,11,1,&orphan));assert(!pm132_owner_matches_table(&a,13,&store,ls,N));assert(pm132_release(&a,11,orphan));
 for(unsigned i=0;i<N;i++){assert(pm132_release(&a,13,ls[i]));ls[i]=(struct pm132_lease){0};}
 assert(pm132_owner_matches_table(&a,13,&store,ls,N));assert(pm132_table_release(&store,ls,N*sizeof *ls));
 struct pm132_stats st;assert(pm132_owner_matches_table(&a,13,&store,0,0)&&pm132_stats(&a,&st)&&!st.used);
 free(v);free(m);puts("PM132 owned receipt table: 65 same-pool leases, exact owner/size, alias/stale/duplicate/orphan denial and full reclaim PASS");
}
static void lazy_tests(void){
 const size_t bytes=(size_t)16<<30,pages=bytes/4096,mb=pages*sizeof(struct pm132_page);
 void *v=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
 /* PROT_NONE for unused ledger pages: accidental reads of uninitialized
  * metadata will fail the test, not just change a performance counter. */
 struct pm132_page *m=mmap(NULL,mb,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
 assert(v!=MAP_FAILED&&m!=MAP_FAILED);
 struct pm132_region r={UINT64_C(0x100000000),pages,v,m,mb};
 struct pm132 a={0};struct pm132_stats st;
 assert(pm132_init_lazy(&a,&r)&&a.initialized==0);
 assert(pm132_stats(&a,&st)&&st.total==pages&&st.free==pages&&st.largest_run==pages);
 assert(!pm132_acquire(&a,1,1,(void*)((unsigned char*)v+bytes-4096)));
 assert(!pm132_acquire(&a,1,1,(void*)((unsigned char*)m+mb-4096)));
 assert(!pm132_live(&a,(struct pm132_lease){r.pa,1,1,1}));
 assert(!mprotect(m,4096,PROT_READ|PROT_WRITE));memset(m,0xa5,4096);
 struct pm132_lease l,b,old,invalid={.pa=123};
 assert(pm132_acquire(&a,1,3,&l)&&a.initialized==3);
 assert(m[3].owner==UINT32_C(0xa5a5a5a5));
 assert(pm132_acquire(&a,2,2,&b)&&a.initialized==5&&b.pa==r.pa+3*4096);
 assert(!pm132_resize(&a,1,&l,4)&&a.initialized==5);
 assert(pm132_release(&a,2,b));old=l;
 assert(pm132_resize(&a,1,&l,8)&&a.initialized==8&&!pm132_live(&a,old));
 assert(pm132_stats(&a,&st)&&st.used==8&&st.largest_run==pages-8);
 assert(pm132_owner_matches(&a,1,&l,1));
 /* Initialized free corruption remains fail-closed, including after a
  * release and before an allocation that would extend the prefix. */
 assert(pm132_resize(&a,1,&l,2)&&a.initialized==8);m[7].owner=9;
 assert(!pm132_stats(&a,&st)&&!pm132_acquire(&a,2,9,&invalid)&&invalid.pa==123&&a.initialized==8);
 m[7].owner=0;assert(pm132_release(&a,1,l));
 assert(pm132_acquire(&a,2,65,&b)&&a.initialized==65&&b.pa==r.pa);
 assert(pm132_release(&a,2,b)&&pm132_stats(&a,&st)&&!st.used&&st.free==pages&&st.largest_run==pages&&a.initialized==65);
 assert(m[65].owner==UINT32_C(0xa5a5a5a5));
 assert(!munmap(m,mb)&&!munmap(v,bytes));
 puts("PM132 lazy 16 GiB: untouched metadata inaccessible, exact first-fit/resize, external alias refusal, initialized corruption denial, 65-page high water PASS");
}
static void lazy_multi_tests(void){
 enum {N=3};const size_t pages[]={16,4096,4096};
 struct pm132_region r[N];uint64_t marks[N]={9,9,9};struct pm132 pool={0};struct pm132_stats st;
 for(unsigned i=0;i<N;i++){
  size_t data=pages[i]*4096,meta=pages[i]*sizeof(struct pm132_page),rounded=(meta+4095)&~(size_t)4095;
  void *v=mmap(NULL,data,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
  void *m=mmap(NULL,rounded,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
  assert(v!=MAP_FAILED&&m!=MAP_FAILED);
  r[i]=(struct pm132_region){UINT64_C(0x100000000)*(i+1),pages[i],v,m,meta};
 }
 assert(!pm132_init_lazy_many(&pool,r,N,r[0].mapping)&&!pool.ready);
 assert(!pm132_init_lazy_many(&pool,r,N,(uint64_t*)r[1].ledger)&&!pool.ready);
 assert(pm132_init_lazy_many(&pool,r,N,marks)&&!marks[0]&&!marks[1]&&!marks[2]);
 assert(pm132_stats(&pool,&st)&&st.total==8208&&st.free==8208&&!pool.initialized);
 for(unsigned i=0;i<N;i++)assert(!mprotect(r[i].ledger,4096,PROT_READ|PROT_WRITE));
 struct pm132_lease l,b,c,save={123,456,7,8};
 assert(!pm132_acquire(&pool,7,1,(void*)marks));
 assert(pm132_acquire(&pool,7,16,&l)&&l.pa==r[0].pa&&marks[0]==16);
 assert(pm132_acquire(&pool,8,2,&b)&&b.pa==r[1].pa&&marks[1]==2&&!marks[2]);
 assert(pm132_acquire_region(&pool,2,9,3,&c)&&c.pa==r[2].pa&&marks[2]==3&&pool.initialized==21);
 assert(!pm132_acquire_region(&pool,3,7,1,&save)&&save.pa==123);
 assert(pm132_resize(&pool,9,&c,5)&&marks[2]==5&&pool.initialized==23);
 assert(pm132_release(&pool,7,l)&&pm132_release(&pool,8,b)&&pm132_release(&pool,9,c));
 r[2].ledger[4].owner=9;
 assert(!pm132_acquire(&pool,7,1,&save)&&save.pa==123&&!pm132_stats(&pool,&st));
 r[2].ledger[4].owner=0;marks[1]++;assert(!pm132_stats(&pool,&st));marks[1]--;
 assert(pm132_stats(&pool,&st)&&st.used==0&&st.free==8208&&st.largest_run==4096);
 assert(pm132_acquire_region(&pool,2,7,1,&l)&&l.pa==r[2].pa&&pm132_release(&pool,7,l));
 for(unsigned i=0;i<N;i++){
  assert(!munmap(r[i].mapping,pages[i]*4096));
  assert(!munmap(r[i].ledger,(r[i].ledger_bytes+4095)&~(size_t)4095));
 }
 puts("PM132 fragmented lazy pool: three independent high-water marks, untouched ledger protection, exact placement, cross-region corruption refusal and reclaim PASS");
}
static void batch_release_tests(void){
 struct pm132 p={0};struct pm132_region r[]={{0x100000,16,small,meta,sizeof meta},{0x200000,8,other,meta2,sizeof meta2}};
 struct pm132_lease v[2],bad[2],fresh;struct pm132_stats st;
 assert(pm132_init(&p,r,2)&&pm132_acquire_region(&p,0,9,4,v)&&pm132_acquire_region(&p,1,9,1,v+1));
 memset(small,0x55,4*4096);memset(other,0x66,4096);bad[0]=v[0];bad[1]=v[1];++bad[1].generation;
 assert(!pm132_release_many(&p,9,bad,2)&&small[0]==0x55&&other[0]==0x66&&pm132_live(&p,v[0])&&pm132_live(&p,v[1]));
 bad[1]=bad[0];assert(!pm132_release_many(&p,9,bad,2));
 assert(!pm132_release_many(&p,10,v,2)&&!pm132_release_many(&p,9,v,0)&&!pm132_release_many(&p,9,(void*)small,2));
 meta2[7].owner=9;assert(!pm132_release_many(&p,9,v,2)&&small[0]==0x55&&other[0]==0x66);meta2[7].owner=0;
 assert(pm132_release_many(&p,9,v,2)&&!pm132_live(&p,v[0])&&!pm132_live(&p,v[1])&&pm132_stats(&p,&st)&&!st.used);
 for(size_t i=0;i<4*4096;i++)assert(!small[i]);
 for(size_t i=0;i<4096;i++)assert(!other[i]);
 assert(pm132_acquire_region(&p,0,10,4,&fresh)&&fresh.pa==v[0].pa&&fresh.generation>v[0].generation);
 assert(!pm132_release_many(&p,9,v,2)&&pm132_live(&p,fresh)&&pm132_release(&p,10,fresh));
 puts("PM132 batch retire: all-or-none validation, two regions, scrub, stale generation and reuse PASS");
}
int main(void){batch_release_tests();small_tests();large_tests();resize_tests();owner_tests();group_tests();receipt_tests();lazy_tests();lazy_multi_tests();return 0;}
