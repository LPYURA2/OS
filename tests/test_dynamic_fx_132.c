#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/fx_context_849.h>
#include <styleos/physical_memory_132.h>
#define N 65u
#define P 4096u
static void *alloc(void *p,size_t n){return pm132_table_allocate(p,n);}
static void release(void *p,void *v,size_t n){assert(pm132_table_release(p,v,n));}
static bool resize(void *p,void *v,size_t old,size_t n){return pm132_table_resize(p,v,old,n);}
static void audit(struct pm132_table_store *s,const struct s849_bank *b){
 assert(kr132_shape(&b->dynamic,sizeof(struct s849_slot)));
 assert(pm132_table_matches(s,b->dynamic.data,(size_t)b->dynamic.capacity*sizeof(struct s849_slot)));
}
int main(void){
 enum { PAGES=64 };
 unsigned char *mem=aligned_alloc(P,PAGES*P);struct pm132_page *ledger=calloc(PAGES,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={UINT64_C(0x100000000),PAGES,mem,ledger,PAGES*sizeof *ledger};
 struct pm132 pool={0};struct pm132_table_store s={0};struct s849_bank b={0};
 struct s849_caps c={.leaf1_edx=(1u<<0)|(1u<<24)|(1u<<25)|(1u<<26),.mxcsr_mask=0xffbf,.cr0=0x22,.cr4=0x600};
 assert(pm132_init(&pool,&region,1)&&pm132_table_start_shared(&s,&pool,0x500));
 assert(s865_fx_open(&b,&c)&&s849_configure(&b,(struct kr132_allocator){&s,alloc,release,resize}));
 audit(&s,&b);assert(!s849_capacity(&b));
 assert(!s865_fx_bind(&b,10,P,1));
 for(unsigned i=0;i<N;i++){
  uint64_t root=(i+1)*P,gen=i+1;
  assert(s865_fx_bind(&b,i,root,gen));audit(&s,&b);
  struct s849_image img={0};assert(s849_dispatch(&b,i,root,gen,&img));
  assert(!s865_fx_bind(&b,i+1,root+P,gen+1)&&!s849_retire(&b,i,root,gen));
  assert(!s849_suspend(&b,i,root,gen+1,&img));
  for(unsigned j=160;j<416;j++)img.bytes[j]=(uint8_t)(i+j);
  assert(s849_suspend(&b,i,root,gen,&img));
 }
 assert(s849_capacity(&b)>=N);
 for(unsigned i=0;i<N;i++){
  struct s849_image out={0};assert(!s849_dispatch(&b,i,(i+1)*P,N+1,&out));
  assert(!s849_dispatch(&b,i,(i+1)*P,i+1,&s849_slots(&b)[i].image));
  assert(s849_dispatch(&b,i,(i+1)*P,i+1,&out));
  for(unsigned j=160;j<416;j++)assert(out.bytes[j]==(uint8_t)(i+j));
  assert(!s849_suspend(&b,i,(i+1)*P,i+1,&s849_slots(&b)[i].image));
  assert(s849_suspend(&b,i,(i+1)*P,i+1,&out));
 }
 /* Saturate remaining memory; further growth must preserve live contexts,
  * identity and high-water generation. Slack may still admit a record. */
 struct pm132_lease guards[PAGES]={0};unsigned count=0;
 while(count<PAGES&&pm132_acquire(&pool,0x888,1,&guards[count]))++count;
 unsigned n=N;
 for(;;){unsigned cap=s849_capacity(&b);void *data=b.dynamic.data;uint64_t gen=b.last_generation;
  if(!s865_fx_bind(&b,n,(n+1)*P,n+1)){assert(cap==s849_capacity(&b)&&data==b.dynamic.data&&gen==b.last_generation);break;}
  ++n;assert(n<PAGES*P/sizeof(struct s849_slot));
 }
 audit(&s,&b);
 for(unsigned i=0;i<count;i++)assert(pm132_release(&pool,0x888,guards[i]));
 assert(s849_retire(&b,32,33*P,33));assert(!s865_fx_bind(&b,32,33*P,33));
 assert(s865_fx_bind(&b,32,33*P,n+1));struct s849_image out={0};
 assert(!s849_dispatch(&b,32,33*P,33,&out)&&s849_dispatch(&b,32,33*P,n+1,&out));
 for(unsigned j=160;j<416;j++)assert(!out.bytes[j]);
 assert(s849_suspend(&b,32,33*P,n+1,&out));
 for(unsigned i=n;i>0;--i)assert(s849_retire(&b,i-1,i*P,i==33?n+1:i));
 audit(&s,&b);assert(!b.dynamic.data&&!s849_capacity(&b));struct pm132_stats st;
 assert(pm132_stats(&pool,&st)&&!st.used);for(unsigned i=0;i<PAGES*P;i++)assert(!mem[i]);
 free(mem);free(ledger);puts("PM132 dynamic FX: 65 saved contexts, exact identity, stale/alias refusal, OOM atomicity, zero/reclaim PASS (host model)");return 0;
}
