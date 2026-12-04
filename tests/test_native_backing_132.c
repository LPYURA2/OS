#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/native_backing_132.h>
#define P 4096u
#define N 65u
static struct pm132_region make(uint64_t pa,size_t pages){
 void *m=aligned_alloc(P,pages*P);struct pm132_page *l=calloc(pages,sizeof *l);assert(m&&l);memset(m,0,pages*P);
 return (struct pm132_region){pa,pages,m,l,pages*sizeof *l};
}
static void clean(struct pm132_region r){for(size_t i=0;i<r.pages*P;i++)assert(!((unsigned char*)r.mapping)[i]);free(r.mapping);free(r.ledger);}
int main(void){
 /* Real PM132 allocation, synthetic admitted ranges; second region is >4 GiB. */
 struct pm132_region r[]={make(0x100000,1200),make(UINT64_C(0x100000000),1600)},m=make(0x80000000,16);
 struct pm132 p={0},meta={0};struct nb132_bank b={0};
 assert(pm132_init(&p,r,2)&&pm132_init(&meta,&m,1));
 assert(!nb132_init(&b,&p,&p,10,11));
 assert(nb132_init(&b,&p,&meta,10,11)&&nb132_audit(&b));
 struct nb132_pair v[N],out={{.pa=123},{0}};
 assert(!nb132_reserve(&b,1,3,&out)&&out.image.pa==123);
 /* Block all metadata to force rollback of both acquired physical leases. */
 struct pm132_lease hold;struct pm132_stats st;
 assert(pm132_acquire(&meta,99,16,&hold));
 assert(!nb132_reserve(&b,0,3,&out)&&out.image.pa==123&&!b.capacity);
 assert(pm132_stats(&p,&st)&&!st.used&&nb132_audit(&b));assert(pm132_release(&meta,99,hold));
 /* Force failure of second backing allocation, after first succeeds. */
 struct pm132_lease h[2];assert(pm132_acquire(&p,99,1197,&h[0])&&pm132_acquire(&p,99,1600,&h[1]));
 assert(!nb132_reserve(&b,0,3,&out)&&out.image.pa==123&&!b.capacity);
 assert(pm132_stats(&p,&st)&&st.used==2797&&nb132_audit(&b));
 for(unsigned i=0;i<2;i++)assert(pm132_release(&p,99,h[i]));
 unsigned high=0;struct pm132_lease adjacent={0};
 for(unsigned i=0;i<N;i++){
  assert(nb132_reserve(&b,i,3,&v[i])&&nb132_audit(&b));
  assert(v[i].image.pages==3&&v[i].tables.pages==PG_TABLE_PAGES);
  if(v[i].image.pa>=UINT64_C(0x100000000)||v[i].tables.pa>=UINT64_C(0x100000000))++high;
  assert(nb132_get(&b,i,&out)&&out.image.generation==v[i].image.generation&&out.tables.generation==v[i].tables.generation);
  /* At capacity 4 the metadata consumes one page. Occupy the next page
   * so subsequent growth must relocate, not just resize in place. */
  if(i==3)assert(pm132_acquire(&meta,99,1,&adjacent));
 }
 assert(pm132_release(&meta,99,adjacent));
 assert(high&&b.capacity>=N);assert(pm132_stats(&p,&st)&&st.used==N*(3+PG_TABLE_PAGES));
 assert(!nb132_get(&b,0,(struct nb132_pair*)b.leases));
 assert(!nb132_retire(&b,32,v[31]));
 struct nb132_pair bad=v[32];bad.tables.generation++;assert(!nb132_retire(&b,32,bad));
 struct pm132_lease orphan;assert(pm132_acquire(&p,10,1,&orphan));assert(!nb132_audit(&b));assert(pm132_release(&p,10,orphan));
 struct pm132_lease prior=b.leases[2];b.leases[2]=b.leases[0];assert(!nb132_audit(&b));b.leases[2]=prior;
 /* Write data to both leases in their host mappings, then retire and reuse. */
 for(unsigned i=0;i<N;i++)for(unsigned j=0;j<2;j++){
  struct pm132_lease l=j?v[i].tables:v[i].image;
  for(unsigned k=0;k<2;k++)if(l.pa>=r[k].pa&&l.pa-r[k].pa<r[k].pages*P)
   memset((unsigned char*)r[k].mapping+(l.pa-r[k].pa),0xA5,l.pages*P);
 }
 assert(nb132_retire(&b,32,v[32]));struct nb132_pair fresh;assert(nb132_reserve(&b,32,3,&fresh));
 assert(!nb132_retire(&b,32,v[32]));v[32]=fresh;
 for(unsigned i=N;i>0;i--)assert(nb132_retire(&b,i-1,v[i-1]));
 assert(nb132_audit(&b)&&!b.capacity&&!b.leases);
 assert(pm132_stats(&p,&st)&&!st.used&&pm132_stats(&meta,&st)&&!st.used);
 clean(r[0]);clean(r[1]);clean(m);
 printf("PM132 native backing: %u pairs, %u above 4 GiB, OOM rollback, orphan/stale refusal, full scrub/reclaim PASS (host model)\n",N,high);
}
