#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/native_root_132.h>
#include <styleos/runtime_bank_862.h>
#include <styleos/fx_context_849.h>
#include <styleos/native_app_image_75.h>
#define N 65u
#define P UINT64_C(4096)
#define NX (UINT64_C(1)<<63)
static _Alignas(4096) uint64_t safe_tables[PG_TABLE_PAGES][512];
static struct nr132_root roots[N];
static struct s842_root safe;
static struct pr_table registry;
static struct ws_service windows;
static struct dpr_service dispatcher;
static struct rt862_bank contexts;
static struct s849_bank fp;
static void *alloc(void *p,size_t n){return pm132_table_allocate(p,n);}
static void release(void *p,void *v,size_t n){assert(pm132_table_release(p,v,n));}
static bool resize(void *p,void *v,size_t a,size_t b){return pm132_table_resize(p,v,a,b);}
static struct kr132_allocator allocator(struct pm132_table_store *p){return (struct kr132_allocator){p,alloc,release,resize};}

static struct pm132_region make(uint64_t pa,size_t pages){
 void *m=aligned_alloc(P,pages*P);struct pm132_page *l=calloc(pages,sizeof *l);assert(m&&l);memset(m,0,pages*P);
 return (struct pm132_region){pa,pages,m,l,pages*sizeof *l};
}
static void clean(struct pm132_region r){for(size_t i=0;i<r.pages*P;i++)assert(!((unsigned char*)r.mapping)[i]);free(r.mapping);free(r.ledger);}
static uint64_t *leaf(struct nr132_root *r,uint64_t va){
 size_t t=0;for(unsigned i=0;i<3;i++){
  uint64_t e=r->root.plan.tables[t][(va>>(39-9*i))&511u];if(!(e&1))return 0;
  uint64_t pa=e&UINT64_C(0x000ffffffffff000);assert(pa>=r->root.plan.tables_pa);
  t=(size_t)((pa-r->root.plan.tables_pa)/P);assert(t<r->root.built.used);
 }
 return &r->root.plan.tables[t][(va>>12)&511u];
}
static uint8_t elf[3*NTE_PAGE],digest[32];
static void wr(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(i*8));}
static void ph(unsigned i,unsigned flags,uint64_t off,uint64_t va){
 uint8_t *p=elf+64+i*56;wr(p,1,4);wr(p+4,flags,4);wr(p+8,off,8);wr(p+16,va,8);
 wr(p+32,16,8);wr(p+40,64,8);wr(p+48,NTE_PAGE,8);
}
static void fixture(void){
 memset(elf,0,sizeof elf);memcpy(elf,"\177ELF\2\1\1",7);
 wr(elf+16,2,2);wr(elf+18,62,2);wr(elf+20,1,4);wr(elf+24,S846_CODE,8);wr(elf+32,64,8);
 wr(elf+52,64,2);wr(elf+54,56,2);wr(elf+56,2,2);
 ph(0,5,NTE_PAGE,S846_CODE);ph(1,6,2*NTE_PAGE,S846_DATA);
 memset(elf+NTE_PAGE,0x90,16);memset(elf+2*NTE_PAGE,0x5a,16);nte_sha256(elf,sizeof elf,digest);
}
static bool absent(struct nr132_root *r,uint64_t va){uint64_t *e=leaf(r,va);return !e||!*e;}
int main(void){
 struct pm132_region r[]={make(0x800000,1024),make(UINT64_C(0x100000000),2048)},m=make(0x2000000,512);
 struct pm132 p={0},meta={0};uint64_t marks[2];struct nb132_bank bank={0};assert(pm132_init_lazy_many(&p,r,2,marks)&&pm132_init(&meta,&m,1)&&nb132_init(&bank,&p,&meta,10,11));
 struct pg_plan plan={.arch=PG_X86,.pa_bits=48,.tables=safe_tables,.tables_pa=0x200000,.capacity=PG_TABLE_PAGES,.count=6,.probe=PG_PROBE,
  .maps={{0x200000,0x200000,0x63000,PG_WRITE},{0x400000,0x400000,P,PG_EXEC},
   {0x800000,0x800000,1024*P,PG_WRITE|PG_KERNEL_LARGE},{UINT64_C(0x100000000),UINT64_C(0x100000000),2048*P,PG_WRITE|PG_KERNEL_LARGE},
   {0x2000000,0x2000000,512*P,PG_WRITE|PG_KERNEL_LARGE},{0x3000000,0x3000000,16*P,PG_WRITE}}};
 struct boot_memory_map memory={.ram={{0x100000,0x8000000}},.nr_ram=1};
 struct s842_cache c={.pat=0x0007040600070406,.cap=1,.def=0x806,.count=1,.bits=48,.pairs={{0x80000000,0xffff80000800}}};
 struct s846_guard g={{0x260000,0x261000,0x262000}};
 struct s846_extent extent={1,1,1};struct nb132_pair v[N];unsigned high=0;
 assert(s842_build(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 fixture();struct nai75_layout loaded={0};
 for(unsigned i=0;i<N;i++){
  assert(nb132_reserve(&bank,i,3,&v[i]));
  assert(nai75_stage_pm132(&bank,i,v[i],elf,sizeof elf,digest,1,&loaded)==NTE_OK);
  assert(loaded.entry==S846_CODE&&loaded.total_pages==3);
  uint8_t *image=nb132_image_alias(&bank,i,v[i]);assert(image);
  assert(!memcmp(image,elf+P,16)&&!memcmp(image+P,elf+2*P,16));
  for(size_t k=16;k<P;k++)assert(!image[k]);
  for(size_t k=P+16;k<3*P;k++)assert(!image[k]);
  if(v[i].image.pa>=UINT64_C(0x100000000)||v[i].tables.pa>=UINT64_C(0x100000000))++high;
  assert(nr132_build(&safe,&c,&bank,i,extent,&g,&roots[i]));
  assert(!nr132_build(&safe,&c,&bank,i,extent,&g,&roots[i]));
 }
 assert(high&&bank.capacity>=N);
 uint8_t *last=nb132_image_alias(&bank,64,v[64]);assert(last);
 uint8_t before[3*NTE_PAGE];memcpy(before,last,sizeof before);
 struct nai75_layout sentinel={.entry=999};loaded=sentinel;
 digest[0]^=1;
 assert(nai75_stage_pm132(&bank,64,v[64],elf,sizeof elf,digest,1,&loaded)==NTE_HASH);
 digest[0]^=1;
 assert(nai75_stage_pm132(&bank,64,v[64],elf,sizeof elf,digest,2,&loaded)==NTE_BOUNDS);
 assert(nai75_stage_pm132(&bank,64,v[63],elf,sizeof elf,digest,1,&loaded)==NTE_ARGUMENT);
 assert(nai75_stage_pm132(&bank,64,v[64],elf,sizeof elf,digest,1,(struct nai75_layout*)last)==NTE_ARGUMENT);
 assert(!memcmp(before,last,sizeof before)&&!memcmp(&loaded,&sentinel,sizeof loaded));
 puts("PM132 detached ELF staging: 65 verified images, peer/stale/alias and bad hash/size denial PASS (host model)");
 /* Use the actual constructed roots (not arbitrary root numbers) in the
  * already prepared dynamic context/scheduler/FP models. This does not
  * load a .tea, switch CR3 or execute a user instruction. */
 struct pm132_table_store stores[4]={0};
 for(unsigned i=0;i<4;i++)assert(pm132_table_start_shared(&stores[i],&meta,20+i));
 pr_init(&registry);ws_init(&windows);
 uint64_t sr=safe.built.root;
 assert(dpr_start(&dispatcher,&registry,&windows,sr)==DPR_OK);
 assert(rt862_bank_open(&contexts,&dispatcher,sr,0x5b,0x63));
 assert(kr132_configure(&registry.dynamic_processes,allocator(&stores[0])));
 assert(ps_configure(&dispatcher.dispatcher,allocator(&stores[1])));
 assert(rt862_bank_configure(&contexts,&dispatcher,allocator(&stores[2])));
 struct s849_caps caps={.leaf1_edx=(1u<<0)|(1u<<24)|(1u<<25)|(1u<<26),.mxcsr_mask=0xffbf,.cr0=0x22,.cr4=0x600};
 assert(s865_fx_open(&fp,&caps)&&s849_configure(&fp,allocator(&stores[3])));
 uint32_t ids[N];
 for(unsigned i=0;i<N;i++){
  uint64_t root=roots[i].root.built.root,gen=v[i].image.generation;
  assert(nr132_audit(&safe,&c,&bank,i,&g,&roots[i]));
  assert(s865_fx_bind(&fp,i,root,gen));
  struct up_context initial={.pc=S846_CODE,.sp=S846_STACK+P,.status=2,.cs=0x5b,.ss=0x63};initial.gpr[0]=100+i;
  uint32_t rejected=999;
  if(i==32){
   assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i-1],elf,sizeof elf,digest,"App",&initial,&rejected)==PS_EVIDENCE&&rejected==999);
   uint8_t *staged=nb132_image_alias(&bank,i,v[i]);assert(staged);staged[16]=1;
   assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"App",&initial,&rejected)==PS_EVIDENCE&&rejected==999);
   staged[16]=0;
   digest[0]^=1;
   assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"App",&initial,&rejected)==PS_EVIDENCE&&rejected==999);
   digest[0]^=1;
  }
  assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"App",&initial,&ids[i])==PS_OK);
 }
 for(unsigned round=0;round<2;round++)for(unsigned i=0;i<N;i++){
  unsigned slot;uint32_t pid;assert(dpr_dispatch(&dispatcher,&slot,&pid)==PS_OK&&slot==i&&pid==ids[i]);
  uint64_t root=roots[i].root.built.root,gen=v[i].image.generation;
  struct rt862_selection t={slot,dispatcher.dispatcher.dispatches,pid,gen,root,sr};
  struct up_context out={0};struct s849_image img={0};
  assert(nr132_audit(&safe,&c,&bank,i,&g,&roots[i])&&rt862_bank_enter(&contexts,&dispatcher,&t,sr,&out));
  assert(out.gpr[0]==100+i+round&&s849_dispatch(&fp,i,root,gen,&img));
  if(round)assert(img.bytes[160]==i+1);
  img.bytes[160]=(uint8_t)(i+1);assert(s849_suspend(&fp,i,root,gen,&img));
  struct rt860_tick tick={.slot=i,.dispatch=t.dispatch,.pid=pid,.handle=gen,.child_root=root,.safe_root=sr,
   .frame_va=S846_IST+P-16-sizeof(struct s847_raw),.vector=0x50,.isr=1,.eoi=1,.safe_flags=2,
   .frame={.rip=out.pc,.rsp=out.sp,.cs=out.cs,.ss=out.ss,.rflags=out.status,.vector=0x50}};
  for(unsigned j=0;j<15;j++)tick.frame.gpr[j]=out.gpr[j];
  tick.frame.gpr[0]++;assert(rt862_bank_tick(&contexts,&dispatcher,&t,sr,&tick)==PS_OK);
 }
 for(unsigned i=N;i>0;i--){unsigned j=i-1;uint64_t root=roots[j].root.built.root,gen=v[j].image.generation;
  assert(rt865_bank_stop_ready(&contexts,&dispatcher,sr,j,ids[j],gen,root,true)==PS_OK);
  assert(s849_retire(&fp,j,root,gen));
  assert(rt862_bank_release(&contexts,&dispatcher,sr,j,ids[j],gen,root)==PS_OK);
 }
 assert(!rt862_capacity(&contexts)&&!ps_capacity(&dispatcher.dispatcher)&&!pr_capacity(&registry)&&!s849_capacity(&fp));
 for(unsigned i=0;i<4;i++)assert(pm132_table_matches(&stores[i],0,0));
 puts("PM132 joined host model: verified staged ELF + exact constructed roots + integer/FP/scheduler identity, 130 modeled ticks and complete context reclaim PASS");
#ifdef STYLEOS_INTEGRATED_RUNTIME_864
 /* Actual staged-ELF admission during active dispatch tickets (host model). */
 struct ps_lane lanes[8]={0};struct ps_ticket tickets[8];struct up_context smp_saved[8];
 for(unsigned i=0;i<8;i++)lanes[i].cpu_id=i;
 assert(rt132_smp_bind(&contexts,&dispatcher,lanes,8)==PS_OK);
 for(unsigned i=0;i<N;i++){
  struct up_context initial={.pc=S846_CODE,.sp=S846_STACK+P,.status=2,.cs=0x5b,.ss=0x63};initial.gpr[14]=i+1;
  uint32_t rejected=999;
  if(i==32){
   assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i-1],elf,sizeof elf,digest,"Peer",&initial,&rejected)==PS_EVIDENCE&&rejected==999);
   initial.sp+=P;assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"Bad stack",&initial,&rejected)==PS_EVIDENCE&&rejected==999);initial.sp-=P;
   digest[0]^=1;assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"Bad digest",&initial,&rejected)==PS_EVIDENCE&&rejected==999);digest[0]^=1;
   assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"Alias",&initial,&lanes[0].cpu_id)==PS_EVIDENCE&&lanes[0].cpu_id==0);
  }
  assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,i,&safe,&c,&bank,&g,&roots[i],elf,sizeof elf,digest,"Online",&initial,&ids[i])==PS_OK);
  if(i<8){assert(rt132_smp_next(&contexts,&dispatcher,i,&tickets[i],&smp_saved[i])==PS_OK&&tickets[i].pid==ids[i]);}
  else for(unsigned j=0;j<8;j++){
   struct pr_entry p;assert(pr_copy(&registry,tickets[j].pid,&p)&&p.state==PR_RUNNING);
   assert(lanes[j].active.serial==tickets[j].serial&&lanes[j].active.user_root==tickets[j].user_root);
  }
 }
 assert(rt862_capacity(&contexts)>=N);
 for(unsigned i=0;i<N;i++){
  unsigned cpu=i%8;struct ps_ticket t;struct up_context ctx;
  if(i<8){t=tickets[i];ctx=smp_saved[i];}
  else {assert(rt132_smp_next(&contexts,&dispatcher,cpu,&t,&ctx)==PS_OK);}
  assert(ctx.gpr[14]==t.slot+1);
  struct s847_raw f={.rip=ctx.pc,.rsp=ctx.sp,.cs=ctx.cs,.ss=ctx.ss,.rflags=ctx.status,.vector=128};f.gpr[0]=2;
  assert(rt132_smp_return(&contexts,&dispatcher,cpu,t,sr,2,&f,S846_IST+P-16-sizeof f,0,false,RT865_WAIT_NONE,0,0,0)==PS_OK);
  assert(rt132_smp_release(&contexts,&dispatcher,t)==PS_OK);
 }
 assert(ps_smp_unbind(&dispatcher.dispatcher)==PS_OK&&!rt862_capacity(&contexts)&&!ps_capacity(&dispatcher.dispatcher)&&!pr_capacity(&registry));
 for(unsigned i=0;i<4;i++)assert(pm132_table_matches(&stores[i],0,0));
 puts("PM132 SMP bank: 65 staged ELF admissions (57 while eight dispatch tickets active), exact context identity, peer/stack/hash/roster alias refusal, allocator reclaim PASS (host model)");
#endif
 for(unsigned i=0;i<N;i++){
  struct nr132_root *a=&roots[i];assert(nr132_audit(&safe,&c,&bank,i,&g,a));
  assert(*leaf(a,S846_CODE)==(v[i].image.pa|5));
  assert(*leaf(a,S846_DATA)==((v[i].image.pa+P)|7|NX));
  assert(*leaf(a,S846_STACK)==((v[i].image.pa+2*P)|7|NX));
  assert(absent(a,S846_STACK-P)&&absent(a,S846_STACK+P));
  for(unsigned j=0;j<3;j++){assert(*leaf(a,S846_IST+j*3*P)==(g.pa[j]|3|NX));assert(absent(a,S846_IST+j*3*P-P));}
  for(unsigned j=0;j<N;j++)assert(absent(a,v[j].image.pa)&&absent(a,v[j].tables.pa));
  assert(absent(a,m.pa));
 }
 struct nr132_root *a=&roots[64];uint64_t *e=leaf(a,S846_DATA),old=*e;
 *e=v[0].image.pa|7|NX;assert(!nr132_audit(&safe,&c,&bank,64,&g,a));*e=old;
 *e&=~NX;assert(!nr132_audit(&safe,&c,&bank,64,&g,a));*e=old;
 ++a->backing.tables.generation;assert(!nr132_audit(&safe,&c,&bank,64,&g,a));--a->backing.tables.generation;
 assert(!nr132_audit(&safe,&c,&bank,63,&g,a));
 plan.count=4;assert(s842_build(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(!nr132_audit(&safe,&c,&bank,64,&g,a));
 plan.count=6;assert(s842_build(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(nr132_audit(&safe,&c,&bank,64,&g,a));
 struct nr132_root vacant={0};assert(!nr132_build(&safe,&c,&bank,64,(struct s846_extent){2,1,1},&g,&vacant)&&!vacant.root.ready);
 assert(!nr132_build(&safe,&c,&bank,64,extent,&g,(struct nr132_root*)a->root.plan.tables));
 assert(nb132_retire(&bank,64,v[64])&& !nr132_audit(&safe,&c,&bank,64,&g,a));
 struct nb132_pair stale=v[64];
 assert(nb132_reserve(&bank,64,3,&v[64]));assert(!nr132_audit(&safe,&c,&bank,64,&g,a));
 assert(nai75_stage_pm132(&bank,64,stale,elf,sizeof elf,digest,1,&loaded)==NTE_ARGUMENT);
 assert(nai75_stage_pm132(&bank,64,v[64],elf,sizeof elf,digest,1,&loaded)==NTE_OK);
 memset(a,0,sizeof *a);assert(nr132_build(&safe,&c,&bank,64,extent,&g,a));
 for(unsigned i=N;i>0;i--)assert(nb132_retire(&bank,i-1,v[i-1]));
 /* Expanded image: two code/data/stack pages, not the historical triple.
  * The admitted entry uses exact ELF sizes and the actual stack extent. */
 fixture();wr(elf+64+40,P+1,8);wr(elf+64+56+40,P+1,8);nte_sha256(elf,sizeof elf,digest);
 struct nb132_pair wide;struct nr132_root wide_root={0};
 assert(nb132_reserve(&bank,0,6,&wide));
 assert(nai75_stage_pm132(&bank,0,wide,elf,sizeof elf,digest,2,&loaded)==NTE_OK&&loaded.total_pages==6);
 assert(nr132_build(&safe,&c,&bank,0,(struct s846_extent){2,2,2},&g,&wide_root));
 uint64_t wide_pa=wide_root.root.built.root,wide_gen=wide.image.generation;
 assert(s865_fx_bind(&fp,0,wide_pa,wide_gen));
 struct up_context initial={.pc=S846_CODE,.sp=S846_STACK+P,.status=2,.cs=0x5b,.ss=0x63};uint32_t wide_pid=999;
 assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,0,&safe,&c,&bank,&g,&wide_root,elf,sizeof elf,digest,"Wide",&initial,&wide_pid)==PS_EVIDENCE&&wide_pid==999);
 initial.sp=S846_STACK+2*P;
 assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,0,&safe,&c,&bank,&g,&wide_root,elf,sizeof elf,digest,"Wide",&initial,&wide_pid)==PS_OK);
 struct s846_extent actual=rt862_extent(&contexts,0);assert(actual.code==2&&actual.data==2&&actual.stack==2);
 assert(rt865_bank_stop_ready(&contexts,&dispatcher,sr,0,wide_pid,wide_gen,wide_pa,true)==PS_OK);
 assert(s849_retire(&fp,0,wide_pa,wide_gen)&&rt862_bank_release(&contexts,&dispatcher,sr,0,wide_pid,wide_gen,wide_pa)==PS_OK);
 assert(nb132_retire(&bank,0,wide));
 puts("PM132 expanded ELF: exact six-page admission, wrong initial stack denied, full reclaim PASS");
 /* Root records now occupy a distinct owner store inside the existing
  * metadata pool. No static roots[] array is used by this lifecycle. */
 struct nr132_bank records={0};assert(nr132_bank_open(&records,&bank,31));
 assert(!nr132_bank_open(&records,&bank,31));
 for(unsigned i=0;i<N;i++){
  assert(nr132_bank_create(&records,&safe,&c,i,extent,&g));
  struct nr132_root copy={0};
  assert(nr132_bank_read(&records,&safe,&c,i,&g,&copy));
  assert(copy.root.ready&&copy.backing.image.pages==3&&copy.root.built.root==copy.backing.tables.pa);
 }
 assert(records.capacity>=N&&nr132_bank_audit(&records,&safe,&c,&g));
 struct nr132_root first={0},last_copy={0},unchanged={0};
 assert(nr132_bank_read(&records,&safe,&c,0,&g,&first)&&nr132_bank_read(&records,&safe,&c,64,&g,&last_copy));
 assert(!nr132_bank_read(&records,&safe,&c,64,&g,&records.records[64]));
 assert(!nr132_bank_create(&records,&safe,&c,64,extent,&g));
 assert(!nr132_bank_retire(&records,&safe,&c,64,&g,first.backing,last_copy.root.built.root));
 ++records.records[64].backing.image.generation;
 assert(!nr132_bank_read(&records,&safe,&c,64,&g,&unchanged)&&!unchanged.root.ready);
 --records.records[64].backing.image.generation;
 assert(nr132_bank_retire(&records,&safe,&c,64,&g,last_copy.backing,last_copy.root.built.root));
 assert(nr132_bank_create(&records,&safe,&c,64,extent,&g));
 assert(!nr132_bank_retire(&records,&safe,&c,64,&g,last_copy.backing,last_copy.root.built.root));
 for(unsigned i=N;i>0;i--){
  struct nr132_root copy={0};assert(nr132_bank_read(&records,&safe,&c,i-1,&g,&copy));
  assert(nr132_bank_retire(&records,&safe,&c,i-1,&g,copy.backing,copy.root.built.root));
 }
 assert(!records.capacity&&!records.records&&nr132_bank_audit(&records,&safe,&c,&g)&&pm132_table_matches(&records.store,0,0));
 puts("PM132 root record store: 65 dynamic records, exact pairs, alias/stale refusal, stable slots and full reclaim PASS (host model)");
 struct pm132_stats st;assert(nb132_audit(&bank)&&!bank.capacity&&pm132_stats(&p,&st)&&!st.used&&pm132_stats(&meta,&st)&&!st.used);
 /* The same real allocator can own both records and image/table pages.
  * No artificial partition between metadata and backing is required. */
 struct nb132_bank shared={0};struct nr132_bank same_pool={0};
 assert(!nb132_init_shared(&shared,&p,40,40));
 assert(nb132_init_shared(&shared,&p,40,41));
 assert(!nb132_exclude(&shared,(struct boot_range){0x800000,0x810000}));
 assert(nb132_exclude(&shared,(struct boot_range){0x3000000,0x3010000}));
 assert(!nr132_bank_open(&same_pool,&shared,40));
 assert(nr132_bank_open(&same_pool,&shared,42));
 for(unsigned i=0;i<N;i++){
  assert(nr132_bank_create(&same_pool,&safe,&c,i,extent,&g));
  struct nr132_root r={0};assert(nr132_bank_read(&same_pool,&safe,&c,i,&g,&r));
  assert(r.backing.tables.pages==r.root.built.used&&r.backing.tables.pages<PG_TABLE_PAGES);
  assert(absent(&r,0x3000000));
 }
 assert(nr132_bank_audit(&same_pool,&safe,&c,&g));
 struct nr132_root copy={0};assert(nr132_bank_read(&same_pool,&safe,&c,64,&g,&copy));
 assert(!nb132_get(&shared,64,(struct nb132_pair*)shared.leases));
 struct pm132_lease orphan;assert(pm132_acquire(&p,40,1,&orphan));
 assert(!nb132_audit(&shared)&&!nr132_bank_audit(&same_pool,&safe,&c,&g));
 assert(pm132_release(&p,40,orphan));
 for(unsigned i=N;i>0;i--){
  assert(nr132_bank_read(&same_pool,&safe,&c,i-1,&g,&copy));
  assert(nr132_bank_retire(&same_pool,&safe,&c,i-1,&g,copy.backing,copy.root.built.root));
 }
 assert(!same_pool.capacity&&!shared.capacity&&pm132_stats(&p,&st)&&!st.used);
 puts("PM132 same-pool native backing: 65 exact-sized roots, retired arena excluded, independent record and image owners, orphan/alias refusal, full reclaim PASS (host model)");
 /* Larger supervisor 4 KiB mapping creates a genuine >32-page child.
  * PM132 must allocate its exact geometry and reclaim it without an image cap. */
 plan.maps[plan.count++]=(struct pg_mapping){UINT64_C(0x200000000),UINT64_C(0x200000000),UINT64_C(64)<<20,PG_WRITE};
 struct pg_plan shape=plan;
 shape.maps[shape.count++]=(struct pg_mapping){0xfee00000,0xfee00000,P,PG_WRITE};
 shape.maps[shape.count++]=(struct pg_mapping){0xfec00000,0xfec00000,P,PG_WRITE};
 plan.capacity=pg_x64_table_demand(&shape);assert(plan.capacity>PG_TABLE_PAGES);
 plan.tables=aligned_alloc(P,plan.capacity*P);assert(plan.tables);
 assert(s842_build_sized(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(nr132_bank_create(&same_pool,&safe,&c,0,extent,&g));
 assert(nr132_bank_read(&same_pool,&safe,&c,0,&g,&copy));
 size_t table_count=copy.root.built.used;
 assert(table_count>PG_TABLE_PAGES&&table_count==copy.backing.tables.pages);
 assert(absent(&copy,r[0].pa)&&absent(&copy,r[1].pa));
 uint64_t *link=0,(*tt)[512]=copy.root.plan.tables;
 uint64_t base=copy.root.plan.tables_pa;
 for(size_t t=0;t<table_count;t++)for(size_t j=0;j<512;j++)if(tt[t][j]==(base+33*P+3))link=&tt[t][j];
 assert(link);uint64_t saved=*link;*link=base+32*P+3;
 assert(!nr132_bank_audit(&same_pool,&safe,&c,&g));*link=saved;
 assert(nr132_bank_audit(&same_pool,&safe,&c,&g));
 assert(nr132_bank_retire(&same_pool,&safe,&c,0,&g,copy.backing,copy.root.built.root));
 assert(!same_pool.capacity&&!shared.capacity&&pm132_stats(&p,&st)&&!st.used);
 printf("PM132 exact child above legacy table capacity: %zu pages, alias denial and full reclaim PASS (host model)\n",table_count);
 free(plan.tables);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 struct pg_mapping prefix[129];
 for(size_t i=0;i<3;i++)prefix[i]=plan.maps[2+i];
 for(size_t i=3;i<129;i++){
  uint64_t pa=UINT64_C(0x140000000)+i*2*PG_LARGE_PAGE;
  prefix[i]=(struct pg_mapping){pa,pa,PG_LARGE_PAGE,PG_WRITE|PG_KERNEL_LARGE};
 }
 plan.tables=safe_tables;plan.capacity=PG_TABLE_PAGES;plan.count=3;
 plan.maps[2]=plan.maps[5];plan.large_prefix=prefix;plan.large_count=129;
 assert(s842_build_sized(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(nr132_bank_create(&same_pool,&safe,&c,0,extent,&g));
 assert(nr132_bank_read(&same_pool,&safe,&c,0,&g,&copy));
 assert(!copy.root.plan.large_prefix&&!copy.root.plan.large_count);
 for(size_t i=0;i<129;i++)assert(absent(&copy,prefix[i].va));
 same_pool.records[0].root.plan.large_prefix=prefix;same_pool.records[0].root.plan.large_count=129;
 assert(!nr132_bank_audit(&same_pool,&safe,&c,&g));
 same_pool.records[0].root.plan.large_prefix=0;same_pool.records[0].root.plan.large_count=0;
 assert(nr132_bank_retire(&same_pool,&safe,&c,0,&g,copy.backing,copy.root.built.root));
 assert(!same_pool.capacity&&!shared.capacity&&pm132_stats(&p,&st)&&!st.used);
 puts("PM132 child root excludes all 129 supervisor prefix mappings, injected prefix refused, full reclaim PASS (host model)");
#endif
 clean(r[0]);clean(r[1]);clean(m);
 printf("PM132 detached roots: %u exact roots, %u with backing above 4 GiB, cross-root and stale denial, W^X, guards, full reclaim PASS (host model)\n",N,high);
}
