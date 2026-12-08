#define _GNU_SOURCE
#include <styleos/native_backing_132.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define P 4096u
#define N 8u
#define ROUNDS 64u
static struct pm132 pool;
static struct pm132_region regions[2];
static uint64_t marks[2];
static pthread_barrier_t barrier;
struct worker {unsigned id;struct pm132_table_store store;struct nb132_bank bank;};
static void sync_workers(void){int e=pthread_barrier_wait(&barrier);assert(!e||e==PTHREAD_BARRIER_SERIAL_THREAD);}
static unsigned char *payload(struct pm132_lease l){
 for(size_t i=0;i<2;i++)if(l.pa>=regions[i].pa&&l.pa-regions[i].pa<regions[i].pages*P)
  return (unsigned char*)regions[i].mapping+(size_t)(l.pa-regions[i].pa);
 abort();
}
static void zeroed(const unsigned char *p,size_t n){for(size_t i=0;i<n;i++)assert(!p[i]);}
static void *worker(void *opaque){
 struct worker *w=opaque;uint32_t owner=100+w->id,table=200+w->id,bank=300+w->id,meta=400+w->id;
 unsigned char value=(unsigned char)(w->id+1);
 assert(pm132_table_start_shared(&w->store,&pool,table));
 assert(nb132_init_shared(&w->bank,&pool,bank,meta));
 for(unsigned k=0;k<ROUNDS;k++){
  struct pm132_lease l={0};struct nb132_pair v={0},copy={0};
  assert(pm132_acquire_region(&pool,w->id%2,owner,3,&l));
  unsigned char *mem=payload(l);zeroed(mem,3*P);memset(mem,value,3*P);
  unsigned char *records=pm132_table_allocate(&w->store,2*P);assert(records);zeroed(records,2*P);memset(records,value,2*P);
  assert(nb132_reserve_sized(&w->bank,0,3,5,&v));
  unsigned char *image=nb132_image_alias(&w->bank,0,v);assert(image==payload(v.image));zeroed(image,3*P);memset(image,value,3*P);
  sync_workers(); /* all leases live simultaneously, no API gate held */
  struct pm132_stats st;
  assert(pm132_stats(&pool,&st)&&st.used==N*(3+2+3+5+1)&&st.free+st.used==st.total);
  assert(pm132_owner_matches(&pool,owner,&l,1)&&pm132_table_matches(&w->store,records,2*P));
  assert(nb132_get(&w->bank,0,&copy)&&copy.image.generation==v.image.generation&&copy.tables.generation==v.tables.generation);
  for(size_t i=0;i<3*P;i++)assert(mem[i]==value&&image[i]==value);
  for(size_t i=0;i<2*P;i++)assert(records[i]==value);
  sync_workers();
  struct pm132_lease stale=l;assert(pm132_resize(&pool,owner,&l,1)&&!pm132_live(&pool,stale)&&pm132_live(&pool,l));
  assert(!pm132_release(&pool,owner+N,l));
  assert(pm132_table_resize(&w->store,records,2*P,P-1)&&records[P-2]==value&&records[P-1]==0);
  assert(pm132_table_release(&w->store,records,P-1));
  assert(nb132_retire(&w->bank,0,v)&&!nb132_retire(&w->bank,0,v));
  assert(pm132_release(&pool,owner,l)&&!pm132_release(&pool,owner,l));
  sync_workers();
  assert(pm132_stats(&pool,&st)&&!st.used&&st.total==st.free);
  sync_workers();
 }
 return 0;
}
int main(void){
 for(unsigned mode=0;mode<2;mode++){
  pool=(struct pm132){0};
  for(unsigned i=0;i<2;i++){
   size_t pages=128;void *mem=aligned_alloc(P,pages*P);struct pm132_page *ledger=malloc(pages*sizeof *ledger);assert(mem&&ledger);
   memset(mem,0xa5,pages*P);memset(ledger,0x55,pages*sizeof *ledger);
   regions[i]=(struct pm132_region){i?UINT64_C(0x100000000):UINT64_C(0x100000),pages,mem,ledger,pages*sizeof *ledger};
  }
  assert(mode?pm132_init_lazy_many(&pool,regions,2,marks):pm132_init(&pool,regions,2));
  assert(!pthread_barrier_init(&barrier,0,N));
  pthread_t ids[N];struct worker workers[N]={0};
  for(unsigned i=0;i<N;i++){workers[i].id=i;assert(!pthread_create(&ids[i],0,worker,&workers[i]));}
  for(unsigned i=0;i<N;i++){assert(!pthread_join(ids[i],0));assert(nb132_audit(&workers[i].bank)&&pm132_table_matches(&workers[i].store,0,0));}
  assert(!pthread_barrier_destroy(&barrier));
  struct pm132_stats st;assert(pm132_stats(&pool,&st)&&st.used==0&&st.free==256);
  for(unsigned i=0;i<2;i++){
   size_t touched=(size_t)(mode?marks[i]:regions[i].pages);
   if(mode)zeroed(regions[i].mapping,touched*P);
   zeroed((unsigned char*)regions[i].ledger,touched*sizeof(struct pm132_page));
   free(regions[i].mapping);free(regions[i].ledger);
  }
  printf("PM132 SMP transactions: %s, %u native workers, %u rounds, shared pools/table/bank, resize/stale/refusal/scrub/reclaim PASS\n",mode?"lazy":"eager",N,ROUNDS);
 }
}
