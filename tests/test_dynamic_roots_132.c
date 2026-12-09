#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/native_root_132.h>
#include <styleos/runtime_bank_862.h>
#include <styleos/fx_context_849.h>
#include <styleos/native_app_image_75.h>
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/native_vm_134.h>
#include <styleos/native_pool_owners_132.h>
#endif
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
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* The VM2 image uses actual detached memory, not a raised v1 constant.
 * Both code and initial stack exceed the old 16 MiB boundary. A separate
 * header-only test verifies a >4 GiB BSS without pretending to allocate it. */
static void vm2_layout(void){
 const unsigned pages=4352; /* 17 MiB */
 const uint64_t cv=UINT64_C(0x180000000),dv=UINT64_C(0x2000000000);
 const uint64_t sv=S846_USER_END-P-(uint64_t)pages*P;
 fixture();elf[7]=NAI75_VM2_OSABI;elf[8]=NAI75_VM2_ABIVERSION;
 wr(elf+24,cv,8);wr(elf+64+16,cv,8);wr(elf+64+40,pages*P,8);
 wr(elf+120+16,dv,8);wr(elf+120+40,(UINT64_C(1)<<32)+P,8);
 nte_sha256(elf,sizeof elf,digest);struct nai75_layout l={0};
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&l)==NTE_OK);
 assert(l.data_mem==(UINT64_C(1)<<32)+P&&l.data_pages==1048577&&l.stack_va==sv);
 /* Verify exact guard separation, canonical addresses, total receipt width. */
 wr(elf+120+16,cv+pages*P,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&l)==NTE_RIGHTS);
 wr(elf+120+16,S846_USER_END,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&l)==NTE_RIGHTS);
 wr(elf+120+16,dv,8);wr(elf+120+40,(uint64_t)UINT32_MAX*P,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&l)==NTE_RIGHTS);
 wr(elf+120+40,P,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&l)==NTE_OK);
 struct s846_extent e=nai75_extent(&l);assert(s846_code(e)==cv&&s846_data(e)==dv&&s846_stack(e)==sv);
 struct pm132_region memory_region=make(UINT64_C(0x800000000),12288),metadata=make(UINT64_C(0x2000000),512);
 struct pm132 p={0},m={0};struct nb132_bank backing={0};struct nr132_bank bank={0};
 assert(pm132_init(&p,&memory_region,1)&&pm132_init(&m,&metadata,1)&&nb132_init(&backing,&p,&m,41,42));
 struct pg_plan plan={.arch=PG_X86,.pa_bits=48,.tables=safe_tables,.tables_pa=0x200000,.capacity=PG_TABLE_PAGES,.count=5,.probe=PG_PROBE,
  .maps={{0x200000,0x200000,0x63000,PG_WRITE},{0x400000,0x400000,P,PG_EXEC},
   {UINT64_C(0x800000000),UINT64_C(0x800000000),12288*P,PG_WRITE|PG_KERNEL_LARGE},
   {0x2000000,0x2000000,512*P,PG_WRITE|PG_KERNEL_LARGE},{0x3000000,0x3000000,16*P,PG_WRITE}}};
 struct boot_memory_map memory={.ram={{0x100000,0x8000000}},.nr_ram=1};
 struct s842_cache c={.pat=0x0007040600070406,.cap=1,.def=0x806,.count=1,.bits=48,.pairs={{0x80000000,0xffff80000800}}};
 struct s846_guard g={{0x260000,0x261000,0x262000}};
 assert(s842_build(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(nr132_bank_open(&bank,&backing,43));
 struct vm134_bank vm={0};assert(vm134_open(&vm,&p,51,52,53,54));backing.vm=&vm;
 struct s846_extent bad=e;bad.code_va=0x400000;assert(!nr132_bank_create(&bank,&safe,&c,0,bad,&g));
 bad=e;bad.data_va=S846_IST;assert(!nr132_bank_create(&bank,&safe,&c,0,bad,&g));
 assert(nr132_bank_create(&bank,&safe,&c,0,e,&g));struct nr132_root image={0};
 assert(nr132_bank_read(&bank,&safe,&c,0,&g,&image));
 assert(nai75_stage_pm132(&backing,0,image.backing,elf,sizeof elf,digest,pages,&l)==NTE_OK);
 assert(image.backing.image.pages==2*pages+1);
 uint64_t pa=image.backing.image.pa;
 assert(*leaf(&image,cv+(pages-1)*P)==((pa+(pages-1)*P)|5));
 assert(*leaf(&image,dv)==((pa+pages*P)|7|NX));
 assert(*leaf(&image,sv+(pages-1)*P)==((pa+2*pages*P)|7|NX));
 assert(absent(&image,cv-P)&&absent(&image,cv+pages*P)&&absent(&image,dv-P)&&absent(&image,dv+P));
 assert(absent(&image,sv-P)&&absent(&image,sv+pages*P)&&absent(&image,pa));
 static struct pr_table pr;static struct ws_service ws;static struct dpr_service d;static struct rt862_bank b;
 struct pm132_table_store stores[3]={0};for(unsigned i=0;i<3;i++)assert(pm132_table_start_shared(&stores[i],&m,44+i));
 pr_init(&pr);ws_init(&ws);uint64_t sr=safe.built.root;assert(dpr_start(&d,&pr,&ws,sr)==DPR_OK&&rt862_bank_open(&b,&d,sr,0x5b,0x63));
 assert(kr132_configure(&pr.dynamic_processes,allocator(&stores[0]))&&ps_configure(&d.dispatcher,allocator(&stores[1]))&&rt862_bank_configure(&b,&d,allocator(&stores[2])));
 struct up_context init={.pc=cv,.sp=sv+pages*P,.status=2,.cs=0x5b,.ss=0x63};uint32_t pid=0;
 struct up_context wrong=init;wrong.sp=S846_STACK+P;
 assert(rt132_bank_admit_image(&b,&d,sr,0,&safe,&c,&backing,&g,&image,elf,sizeof elf,digest,"VM2",&wrong,&pid)==PS_EVIDENCE);
 assert(rt132_bank_admit_image(&b,&d,sr,0,&safe,&c,&backing,&g,&image,elf,sizeof elf,digest,"VM2",&init,&pid)==PS_OK);
 assert(s846_same_extent(rt862_extent(&b,0),e));
 uint64_t gen=image.backing.image.generation,child=image.root.built.root;unsigned slot;uint32_t active;
 assert(dpr_dispatch(&d,&slot,&active)==PS_OK&&slot==0&&active==pid);
 struct rt862_selection t={0,d.dispatcher.dispatches,pid,gen,child,sr};struct up_context entered={0};
 assert(rt862_bank_enter(&b,&d,&t,sr,&entered)&&entered.pc==cv&&entered.sp==sv+pages*P);
 struct rt860_tick tick={.slot=0,.dispatch=t.dispatch,.pid=pid,.handle=gen,.child_root=child,.safe_root=sr,
  .frame_va=S846_IST+P-16-sizeof(struct s847_raw),.vector=0x50,.isr=1,.eoi=1,.safe_flags=2,
  .frame={.rip=cv+(pages-1)*P,.rsp=sv+P,.cs=entered.cs,.ss=entered.ss,.rflags=entered.status,.vector=0x50}};
 assert(rt862_bank_tick(&b,&d,&t,sr,&tick)==PS_OK);
 uint64_t heap=0;assert(vm134_allocate(&vm,&image.root.plan,gen,33*P,&heap)==VM134_OK&&heap);
 assert(vm134_resident(&vm,child,gen)==33*P&&nr132_bank_audit(&bank,&safe,&c,&g));
 assert(!nr132_bank_retire(&bank,&safe,&c,0,&g,image.backing,child));
 assert(vm134_protect(&vm,&image.root.plan,gen,heap,false)==VM134_OK&&nr132_bank_audit(&bank,&safe,&c,&g));
 assert(vm134_release(&vm,&image.root.plan,gen,heap+P)==VM134_INVALID);
 assert(vm134_release(&vm,&image.root.plan,gen,heap)==VM134_OK&&!vm.capacity&&nr132_bank_audit(&bank,&safe,&c,&g));
 puts("VM2 runtime: stable process root with audited supplementary heap, protect, interior refusal, retire pin and exact reclaim PASS");
 assert(rt865_bank_stop_ready(&b,&d,sr,0,pid,gen,child,true)==PS_OK&&rt862_bank_release(&b,&d,sr,0,pid,gen,child)==PS_OK);
 assert(nr132_bank_retire(&bank,&safe,&c,0,&g,image.backing,child));
 struct pm132_stats st;assert(pm132_stats(&p,&st)&&!st.used&&pm132_stats(&m,&st)&&!st.used);clean(memory_region);clean(metadata);
 puts("VM2: real detached 17 MiB RX and 17 MiB stack at independently chosen VAs, >4 GiB BSS header, guards, foreign supervisor refusal, context/tick and reclaim PASS (host model)");
}
/* Fragmented backing and stable root tests. The data allocation must span
 * multiple physical runs, while hardware receives contiguous virtual pages. */
static _Alignas(4096) uint64_t extra_base[2][4][512];
static uint64_t *vm_test_leaf(struct vm134_bank *b,const struct pg_plan *p,uint64_t va){
 uint64_t *t=p->tables[0];
 for(unsigned level=4;level>1;level--){
  uint64_t e=t[(va>>(12+9*(level-1)))&511u];if(!e)return 0;
  uint64_t pa=e&UINT64_C(0x000ffffffffff000);t=0;
  for(size_t j=0;j<b->pool->count;j++){
   const struct pm132_region *r=b->pool->regions+j;
   if(pa>=r->pa&&(pa-r->pa)/P<r->pages)t=(void *)((uint8_t*)r->mapping+(pa-r->pa));
  }
  assert(t);
 }
 return t+((va>>12)&511u);
}
static void vm_fragmented(void){
 struct pm132_region r[]={make(0x2000000,512),make(0x4000000,512),make(0x8000000,512)};
 struct pm132 p={0};struct vm134_bank b={0};assert(pm132_init(&p,r,3));
 /* Reproduce installed ordering: StyleFS holds all six workspaces before
  * opening native VM. The old owner overlaps and must be refused. */
 struct pm132_table_store storage[PM132_STYLEFS_OWNER_COUNT]={0};
 unsigned char *workspace[PM132_STYLEFS_OWNER_COUNT]={0};
 for(unsigned i=0;i<PM132_STYLEFS_OWNER_COUNT;i++){
  assert(pm132_table_start_shared(&storage[i],&p,PM132_STYLEFS_OWNER_BASE+i));
  workspace[i]=pm132_table_allocate(&storage[i],P);assert(workspace[i]);workspace[i][0]=(unsigned char)(i+1);
 }
 struct vm134_bank rejected={0};
 assert(!vm134_open(&rejected,&p,PM132_STYLEFS_OWNER_BASE,PM132_VM_METADATA_OWNER,PM132_VM_RECEIPTS_OWNER,PM132_VM_SCRATCH_OWNER));
 assert(vm134_open(&b,&p,PM132_VM_OWNER,PM132_VM_METADATA_OWNER,PM132_VM_RECEIPTS_OWNER,PM132_VM_SCRATCH_OWNER));
 assert(vm134_exclude(&b,(struct boot_range){UINT64_C(1)<<39,(UINT64_C(1)<<39)+P}));
 struct pg_plan a={.arch=PG_X86,.pa_bits=48,.tables=extra_base[0],.tables_pa=0x100000,.capacity=4,.count=1,.probe=PG_PROBE,.maps={{0x200000,0x200000,P,PG_EXEC}}};
 struct pg_plan peer=a;peer.tables=extra_base[1];peer.tables_pa=0x110000;
 assert(pg_build_sized(&a).error==PG_OK&&pg_build_sized(&peer).error==PG_OK);
 uint64_t av=0,bv=0,other=0,out=999,mask[4];struct pm132_stats st;
 assert(vm134_allocate(&b,&a,7,700*P-1,&av)==VM134_OK&&av>=(UINT64_C(2)<<39));
 assert(vm134_resident(&b,a.tables_pa,7)==700*P&&vm134_root_check(&b,&a,7,mask));
 assert(!vm_test_leaf(&b,&a,av-P)||!*vm_test_leaf(&b,&a,av-P));
 assert(!vm_test_leaf(&b,&a,av+700*P)||!*vm_test_leaf(&b,&a,av+700*P));
 uint64_t first=*vm_test_leaf(&b,&a,av),last=*vm_test_leaf(&b,&a,av+699*P);
 assert((first&7)==7&&(last&7)==7&&(first&NX)&&(last&NX));
 assert((last&UINT64_C(0x000ffffffffff000))!=(first&UINT64_C(0x000ffffffffff000))+699*P);
 size_t edge=0;for(size_t i=0;i<b.capacity;i++)if(b.rows[i].root==a.tables_pa&&b.rows[i].base==av&&b.rows[i].va==av)edge=(size_t)b.leases[i].pages*P;
 assert(edge&&edge<700*P);
 uint8_t wire[32],readback[32];for(unsigned i=0;i<sizeof wire;i++)wire[i]=(uint8_t)(i+1);
 assert(vm134_buffer(&b,&a,7,av+edge-16,wire,sizeof wire,true));
 assert(vm134_buffer(&b,&a,7,av+edge-16,readback,sizeof readback,false)&&!memcmp(wire,readback,sizeof wire));
 memset(readback,0xa5,sizeof readback);
 assert(!vm134_buffer(&b,&peer,8,av+edge-16,readback,sizeof readback,false)&&readback[0]==0xa5);
 assert(!vm134_buffer(&b,&a,7,av+700*P-16,wire,sizeof wire,true));
 assert(vm134_buffer(&b,&a,7,av+700*P-16,readback,16,false)&&readback[0]==0);
 assert(vm134_protect(&b,&a,7,av,false)==VM134_OK);
 assert(!vm134_buffer(&b,&a,7,av+edge-16,wire,sizeof wire,true)&&vm134_buffer(&b,&a,7,av+edge-16,readback,sizeof readback,false)&&!memcmp(wire,readback,sizeof wire));
 assert(vm134_protect(&b,&a,7,av,true)==VM134_OK);
 puts("VM2 broker buffer: fragmented cross-run copy, foreign and guard denial, read-only protection and atomic preflight PASS");
 assert(!vm_test_leaf(&b,&peer,av)||!*vm_test_leaf(&b,&peer,av));
 assert(vm134_release(&b,&peer,8,av)==VM134_INVALID);
 assert(vm134_allocate(&b,&peer,8,400*P,&bv)==VM134_OK&&vm134_root_check(&b,&peer,8,mask));
 assert(*vm_test_leaf(&b,&peer,bv)!=first);
 assert(vm134_allocate(&b,&a,7,3*P,&other)==VM134_OK&&other>=av+702*P);
 assert(vm134_allocate(&b,&a,7,1024*P,&out)==VM134_NO_MEMORY&&out==999&&vm134_audit(&b));
 /* No spare physical pages: free/protect are in-place and need no allocation. */
 struct pm132_lease held[16]={0};size_t n=0;
 while(pm132_stats(&p,&st)&&st.free){assert(n<16&&st.largest_run<=UINT32_MAX);assert(pm132_acquire(&p,65,(uint32_t)st.largest_run,&held[n++]));}
 assert(!st.free&&vm134_protect(&b,&a,7,av,false)==VM134_OK&&(*vm_test_leaf(&b,&a,av)&7)==5);
 assert(vm134_protect(&b,&a,7,av,true)==VM134_OK&&(*vm_test_leaf(&b,&a,av)&7)==7);
 assert(vm134_release(&b,&a,7,av)==VM134_OK&&vm134_present(&b,a.tables_pa,7)&&vm134_root_check(&b,&a,7,mask)&&vm134_root_check(&b,&peer,8,mask));
 assert((*vm_test_leaf(&b,&a,other)&7)==7&&vm134_resident(&b,a.tables_pa,7)==3*P);
 assert(vm134_release(&b,&a,7,other)==VM134_OK&&!vm134_present(&b,a.tables_pa,7));
 assert(!vm_test_leaf(&b,&a,av)||!*vm_test_leaf(&b,&a,av));
 assert(vm134_release(&b,&a,7,av)==VM134_INVALID&&vm134_clear(&b,&peer,8)==VM134_OK&&!b.capacity);
 for(size_t i=0;i<n;i++)assert(pm132_release(&p,65,held[i]));
 /* Reserve far more virtual space than physical RAM and grow the committed
  * prefix in place. No physical leaf exists before commit or beyond it. */
 uint64_t res=0,neighbor=0,empty=0,large=UINT64_C(8)<<30;
 assert(vm134_reserve(&b,&a,7,large,&res)==VM134_OK&&res);
 assert(!vm134_resident(&b,a.tables_pa,7)&&vm134_present(&b,a.tables_pa,7)&&vm134_root_check(&b,&a,7,mask));
 assert(!vm_test_leaf(&b,&a,res)||!*vm_test_leaf(&b,&a,res));
 assert(vm134_reserve(&b,&a,7,2*P,&neighbor)==VM134_OK&&neighbor>=res+large+2*P);
 assert(vm134_commit(&b,&peer,8,res,P)==VM134_INVALID&&vm134_commit(&b,&a,7,res+P,P)==VM134_INVALID);
 assert(vm134_commit(&b,&a,7,res,large+P)==VM134_INVALID);
 assert(vm134_protect(&b,&a,7,res,false)==VM134_OK&&vm134_commit(&b,&a,7,res,P)==VM134_OK);
 uint64_t original=*vm_test_leaf(&b,&a,res);assert((original&7)==5&&(original&NX));
 uint64_t pa=original&UINT64_C(0x000ffffffffff000);uint64_t *sentinel=0;
 for(size_t j=0;j<p.count;j++)if(pa>=p.regions[j].pa&&(pa-p.regions[j].pa)/P<p.regions[j].pages)sentinel=(void *)((uint8_t*)p.regions[j].mapping+(pa-p.regions[j].pa));
 assert(sentinel&&!*sentinel);*sentinel=UINT64_C(0x12345678);
 assert(vm134_commit(&b,&a,7,res,700*P)==VM134_OK&&*vm_test_leaf(&b,&a,res)==original&&*sentinel==UINT64_C(0x12345678));
 assert((*vm_test_leaf(&b,&a,res+699*P)&7)==5&&(!vm_test_leaf(&b,&a,res+700*P)||!*vm_test_leaf(&b,&a,res+700*P)));
 assert(vm134_commit(&b,&a,7,res,P)==VM134_OK&&vm134_resident(&b,a.tables_pa,7)==700*P);
 assert(vm134_commit(&b,&a,7,res,large)==VM134_NO_MEMORY&&*vm_test_leaf(&b,&a,res)==original&&*sentinel==UINT64_C(0x12345678));
 assert(vm134_reserve(&b,&peer,8,large,&empty)==VM134_OK&&vm134_clear(&b,&peer,8)==VM134_OK);
 assert(vm134_protect(&b,&a,7,res,true)==VM134_OK&&(*vm_test_leaf(&b,&a,res)&7)==7);
 assert(vm134_release(&b,&a,7,neighbor)==VM134_OK&&vm134_release(&b,&a,7,res)==VM134_OK&&!b.capacity);
 puts("VM2 reserve/commit: 8 GiB address-only reserve, stable physical prefix, inherited protection, guard/unmapped tail, OOM/foreign refusal and full reclaim PASS");
 for(unsigned i=0;i<PM132_STYLEFS_OWNER_COUNT;i++){
  assert(workspace[i][0]==i+1&&pm132_table_matches(&storage[i],workspace[i],P));
  assert(pm132_table_release(&storage[i],workspace[i],P));
 }
 puts("VM2 installed owner ranges: live StyleFS workspaces, old collision refused, VM coexistence and unchanged data PASS");
 assert(pm132_stats(&p,&st)&&!st.used);for(unsigned i=0;i<3;i++)clean(r[i]);
 puts("VM2 runtime: fragmented 700-page region, distinct roots, guards, NX/RW/RO, OOM rollback and no-allocation release under full pool PASS");
}
#endif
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
 struct s846_extent extent={.code=1,.data=1,.stack=1};struct nb132_pair v[N];unsigned high=0;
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
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 struct s849_bank parallel_fp={0};struct s849_image slices[8];
 assert(s865_fx_open(&parallel_fp,&caps)&&s849_configure(&parallel_fp,allocator(&stores[3])));
 assert(s849_smp_bind(&parallel_fp,&dispatcher.dispatcher));
#endif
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
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  assert(s865_fx_bind(&parallel_fp,i,roots[i].root.built.root,v[i].image.generation));
#endif
  if(i<8){assert(rt132_smp_next(&contexts,&dispatcher,i,&tickets[i],&smp_saved[i])==PS_OK&&tickets[i].pid==ids[i]);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
   assert(s849_smp_dispatch(&parallel_fp,tickets[i],&slices[i]));
   assert(!s849_smp_dispatch(&parallel_fp,tickets[i],&slices[i]));
   slices[i].bytes[160]=(uint8_t)(i+1);
#endif
  }
  else for(unsigned j=0;j<8;j++){
   struct pr_entry p;assert(pr_copy(&registry,tickets[j].pid,&p)&&p.state==PR_RUNNING);
   assert(lanes[j].active.serial==tickets[j].serial&&lanes[j].active.user_root==tickets[j].user_root);
  }
 }
 assert(rt862_capacity(&contexts)>=N);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* FP record growth occurred while eight tickets were active. The exact
  * receipts, not pointers into the moving table, own the captured images. */
 assert(s849_capacity(&parallel_fp)>=N&&!s849_smp_unbind(&parallel_fp));
 for(unsigned i=0;i<8;i++){
  struct ps_ticket bad=tickets[i];bad.cpu_id=(i+1)%8;
  assert(!s849_smp_suspend(&parallel_fp,bad,&slices[i]));
  assert(!s849_smp_retire(&parallel_fp,tickets[i].slot,tickets[i].user_root,tickets[i].handle));
  assert(!s849_dispatch(&parallel_fp,tickets[i].slot,tickets[i].user_root,tickets[i].handle,&slices[i]));
  assert(s849_smp_suspend(&parallel_fp,tickets[i],&slices[i]));
  assert(!s849_smp_suspend(&parallel_fp,tickets[i],&slices[i]));
  assert(!s849_smp_dispatch(&parallel_fp,tickets[i],&slices[i]));
  struct s847_raw f={.rip=smp_saved[i].pc,.rsp=smp_saved[i].sp,.cs=smp_saved[i].cs,.ss=smp_saved[i].ss,.rflags=smp_saved[i].status,.vector=0x50};
  f.gpr[14]=tickets[i].slot+1;
  assert(rt132_smp_return(&contexts,&dispatcher,i,tickets[i],sr,2,&f,s132_ist_base(i)+P-16-sizeof f,0,true,RT865_WAIT_NONE,0,0,0)==PS_OK);
 }
 /* All are READY; the next sequence is round-robin. Dispatch each once,
  * including original contexts after migration to other CPUs. */
 for(unsigned i=0;i<N;i++){
  unsigned cpu=(i+1)%8;struct ps_ticket t;struct up_context ctx;struct s849_image img={0};
  assert(rt132_smp_next(&contexts,&dispatcher,cpu,&t,&ctx)==PS_OK);
  assert(s849_smp_dispatch(&parallel_fp,t,&img));
  assert(img.bytes[160]==(t.slot<8?t.slot+1:0));
  if(t.slot<8)assert(!s849_smp_suspend(&parallel_fp,tickets[t.slot],&img));
  assert(s849_smp_suspend(&parallel_fp,t,&img));
  struct s847_raw f={.rip=ctx.pc,.rsp=ctx.sp,.cs=ctx.cs,.ss=ctx.ss,.rflags=ctx.status,.vector=128};f.gpr[0]=2;
  assert(rt132_smp_return(&contexts,&dispatcher,cpu,t,sr,2,&f,s132_ist_base(cpu)+P-16-sizeof f,0,false,RT865_WAIT_NONE,0,0,0)==PS_OK);
  assert(s849_smp_retire(&parallel_fp,t.slot,t.user_root,t.handle));
  assert(rt132_smp_release(&contexts,&dispatcher,t)==PS_OK);
 }
 assert(!s849_capacity(&parallel_fp)&&s849_smp_unbind(&parallel_fp));
 puts("PM132 SMP FP bank: 8 simultaneous tickets, 65 independently saved contexts, online growth, replay/foreign CPU refusal and full reclaim PASS (host model)");
#else
 for(unsigned i=0;i<N;i++){
  unsigned cpu=i%8;struct ps_ticket t;struct up_context ctx;
  if(i<8){t=tickets[i];ctx=smp_saved[i];}
  else {assert(rt132_smp_next(&contexts,&dispatcher,cpu,&t,&ctx)==PS_OK);}
  assert(ctx.gpr[14]==t.slot+1);
  struct s847_raw f={.rip=ctx.pc,.rsp=ctx.sp,.cs=ctx.cs,.ss=ctx.ss,.rflags=ctx.status,.vector=128};f.gpr[0]=2;
  assert(rt132_smp_return(&contexts,&dispatcher,cpu,t,sr,2,&f,s132_ist_base(cpu)+P-16-sizeof f,0,false,RT865_WAIT_NONE,0,0,0)==PS_OK);
  assert(rt132_smp_release(&contexts,&dispatcher,t)==PS_OK);
 }
#endif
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
 struct nr132_root vacant={0};assert(!nr132_build(&safe,&c,&bank,64,(struct s846_extent){.code=2,.data=1,.stack=1},&g,&vacant)&&!vacant.root.ready);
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
 assert(nr132_build(&safe,&c,&bank,0,(struct s846_extent){.code=2,.data=2,.stack=2},&g,&wide_root));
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
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 /* Map 600 pages in each segment across multiple PTs; exact boundary
  * checks are derived from ABI guards and loader field widths. */
 const unsigned pages=600;
 _Static_assert(STYLEOS_RUNTIME_CODE_PAGES*P==S846_STACK-S846_CODE-P,"code guard");
 _Static_assert(STYLEOS_RUNTIME_STACK_PAGES*P==S846_DATA-S846_STACK-P,"stack guard");
 fixture();wr(elf+64+40,pages*P,8);wr(elf+64+56+40,pages*P,8);nte_sha256(elf,sizeof elf,digest);
 struct nai75_layout full_layout={0};
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&full_layout)==NTE_OK&&full_layout.total_pages==3*pages);
 assert(nai75_inspect(elf,sizeof elf,digest,STYLEOS_RUNTIME_STACK_PAGES+1,&full_layout)==NTE_ARGUMENT);
 assert(nai75_inspect(elf,sizeof elf,digest,0,&full_layout)==NTE_OK&&full_layout.stack_pages==STYLEOS_RUNTIME_DEFAULT_STACK_PAGES);
 wr(elf+56,3,2);wr(elf+176,0x6474e551u,4);wr(elf+180,6,4);wr(elf+216,pages*P,8);wr(elf+224,P,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,0,&full_layout)==NTE_OK&&full_layout.stack_pages==pages);
 assert(nai75_inspect(elf,sizeof elf,digest,pages-1,&full_layout)==NTE_RIGHTS);
 wr(elf+180,7,4);nte_sha256(elf,sizeof elf,digest);assert(nai75_inspect(elf,sizeof elf,digest,0,&full_layout)==NTE_RIGHTS);
 wr(elf+180,6,4);wr(elf+216,(STYLEOS_RUNTIME_STACK_PAGES+1ull)*P,8);nte_sha256(elf,sizeof elf,digest);assert(nai75_inspect(elf,sizeof elf,digest,0,&full_layout)==NTE_RIGHTS);
 wr(elf+56,2,2);
 wr(elf+64+56+40,(STYLEOS_RUNTIME_DATA_PAGES+1ull)*P,8);nte_sha256(elf,sizeof elf,digest);
 assert(nai75_inspect(elf,sizeof elf,digest,pages,&full_layout)==NTE_RIGHTS);
 wr(elf+64+56+40,pages*P,8);nte_sha256(elf,sizeof elf,digest);
 struct nr132_bank large_records={0};assert(nr132_bank_open(&large_records,&bank,32));
 assert(!nr132_bank_create(&large_records,&safe,&c,0,(struct s846_extent){.code=STYLEOS_RUNTIME_CODE_PAGES+1,.data=1,.stack=1},&g));
 assert(nr132_bank_create(&large_records,&safe,&c,0,(struct s846_extent){.code=pages,.data=pages,.stack=pages},&g));
 struct nr132_root full={0};assert(nr132_bank_read(&large_records,&safe,&c,0,&g,&full));
 assert(full.backing.image.pages==3*pages);
 assert(nai75_stage_pm132(&bank,0,full.backing,elf,sizeof elf,digest,pages,&full_layout)==NTE_OK);
 uint8_t *full_alias=nb132_image_alias(&bank,0,full.backing);assert(full_alias);
 for(size_t j=0;j<3*pages*P;j++){
  uint8_t expect=j<16?0x90:(j>=pages*P&&j<pages*P+16)?0x5a:0;
  assert(full_alias[j]==expect);
 }
 assert(*leaf(&full,S846_CODE+(pages-1)*P)==((full.backing.image.pa+(pages-1)*P)|5));
 assert(*leaf(&full,S846_DATA+(pages-1)*P)==((full.backing.image.pa+(2*pages-1)*P)|7|NX));
 assert(*leaf(&full,S846_STACK+(pages-1)*P)==((full.backing.image.pa+(3*pages-1)*P)|7|NX));
 assert(absent(&full,S846_CODE+pages*P)&&absent(&full,S846_DATA+pages*P)&&absent(&full,S846_STACK+pages*P)&&absent(&full,S846_STACK-P));
 assert(absent(&full,full.backing.image.pa)&&absent(&full,full.backing.tables.pa));
 struct up_context expanded={.pc=S846_CODE,.sp=S846_STACK+pages*P,.status=2,.cs=0x5b,.ss=0x63};
 uint32_t full_pid=0;uint64_t full_root=full.root.built.root,full_gen=full.backing.image.generation;
 assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,0,&safe,&c,&bank,&g,&full,elf,sizeof elf,digest,"Full extent",&expanded,&full_pid)==PS_OK);
 unsigned slot;uint32_t active_pid;assert(dpr_dispatch(&dispatcher,&slot,&active_pid)==PS_OK&&slot==0&&active_pid==full_pid);
 struct rt862_selection t={0,dispatcher.dispatcher.dispatches,full_pid,full_gen,full_root,sr};
 struct up_context entered={0};assert(rt862_bank_enter(&contexts,&dispatcher,&t,sr,&entered));
 assert(entered.sp==S846_STACK+pages*P);
 struct rt860_tick tick={.slot=0,.dispatch=t.dispatch,.pid=full_pid,.handle=full_gen,.child_root=full_root,.safe_root=sr,
  .frame_va=S846_IST+P-16-sizeof(struct s847_raw),.vector=0x50,.isr=1,.eoi=1,.safe_flags=2,
  .frame={.rip=S846_CODE+(pages-1)*P,.rsp=entered.sp,.cs=entered.cs,.ss=entered.ss,.rflags=entered.status,.vector=0x50}};
 assert(rt862_bank_tick(&contexts,&dispatcher,&t,sr,&tick)==PS_OK);
 assert(rt865_bank_stop_ready(&contexts,&dispatcher,sr,0,full_pid,full_gen,full_root,true)==PS_OK);
 assert(rt862_bank_release(&contexts,&dispatcher,sr,0,full_pid,full_gen,full_root)==PS_OK);
 assert(nr132_bank_retire(&large_records,&safe,&c,0,&g,full.backing,full_root));
 struct pm132_stats extent_stats;assert(pm132_stats(&p,&extent_stats)&&!extent_stats.used);
 assert(pm132_stats(&meta,&extent_stats)&&!extent_stats.used);
 puts("PM132 native ABI geometry: 1800 exact pages across multiple PTs, RX/RW/NX and guards, optional stack request, dispatch/tick and reclaim PASS (host model)");
 /* Dedicated package source from the ordinary private pool, not accepted
  * as an output or as an unrelated allocation. Stage and admit from an
  * interior ELF span while allocations and full audits occur. */
 struct pm132_table_store packages={0},other={0};
 assert(pm132_table_start_shared(&packages,&p,33)&&pm132_table_start_shared(&other,&p,34));
 bank.image_source=&packages;
 size_t n=sizeof elf+64;uint8_t *pkg=pm132_table_allocate(&packages,n),*peer=pm132_table_allocate(&other,n);
 assert(pkg&&peer);fixture();memcpy(pkg+32,elf,sizeof elf);
 assert(nb132_image_source(&bank,pkg+32,sizeof elf)&&!nb132_external(&bank,pkg+32,sizeof elf,1));
 assert(!nb132_image_source(&bank,pkg+n-1,2)&&!nb132_image_source(&bank,pkg+n,1)&&!nb132_image_source(&bank,peer,n));
 assert(nr132_bank_create(&large_records,&safe,&c,0,(struct s846_extent){.code=1,.data=1,.stack=STYLEOS_RUNTIME_DEFAULT_STACK_PAGES},&g));
 full=(struct nr132_root){0};assert(nr132_bank_read(&large_records,&safe,&c,0,&g,&full));
 assert(nai75_stage_pm132(&bank,0,full.backing,pkg+32,sizeof elf,digest,0,&full_layout)==NTE_OK);
 expanded.sp=S846_STACK+STYLEOS_RUNTIME_DEFAULT_STACK_PAGES*P;full_pid=0;
 assert(rt132_bank_admit_image(&contexts,&dispatcher,sr,0,&safe,&c,&bank,&g,&full,pkg+32,sizeof elf,digest,"Package source",&expanded,&full_pid)==PS_OK);
 assert(pm132_table_release(&packages,pkg,n)&&!nb132_image_source(&bank,pkg+32,sizeof elf));
 assert(pm132_table_release(&other,peer,n));
 assert(rt865_bank_stop_ready(&contexts,&dispatcher,sr,0,full_pid,full.backing.image.generation,full.root.built.root,true)==PS_OK);
 assert(rt862_bank_release(&contexts,&dispatcher,sr,0,full_pid,full.backing.image.generation,full.root.built.root)==PS_OK);
 assert(nr132_bank_retire(&large_records,&safe,&c,0,&g,full.backing,full.root.built.root));
 assert(pm132_stats(&p,&extent_stats)&&!extent_stats.used);bank.image_source=0;
 puts("PM132 shared package source: exact owner/interior ELF, output/foreign/stale/bounds denial, launch admission and full reclaim PASS (host model)");
#endif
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
 /* More ordinary mappings than the historic inline array can hold. The
  * PE/guard coverage in the first two entries is borrowed, not copied. */
 struct pg_mapping ordinary[65];ordinary[0]=plan.maps[0];ordinary[1]=plan.maps[1];
 for(size_t i=2;i<65;i++){
  uint64_t pa=UINT64_C(0x4000000)+2*i*P;
  ordinary[i]=(struct pg_mapping){pa,pa,P,PG_WRITE};
 }
 /* Seven actual CPU-local IST triples in the same supervisor vector. */
 for(size_t lane=1;lane<8;lane++)for(size_t k=0;k<3;k++){
  size_t i=2+3*(lane-1)+k;ordinary[i].va=S846_IST+lane*9*P+k*3*P;
 }
 plan.maps[0]=plan.maps[2];plan.count=1;
 plan.ordinary_prefix=ordinary;plan.ordinary_count=65;
 assert(s842_build_sized(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));
 assert(nr132_bank_create(&same_pool,&safe,&c,0,extent,&g));
 assert(nr132_bank_read(&same_pool,&safe,&c,0,&g,&copy));
 assert(copy.root.plan.ordinary_prefix==ordinary&&copy.root.plan.ordinary_count==65);
 /* The same predicate used by installed FX binding and executor admission. */
 assert(pg_plan_writable_identity(&copy.root.plan,ordinary[0].va,ordinary[0].bytes));
 assert(!pg_plan_writable_identity(&copy.root.plan,ordinary[1].va,P));
 assert(pg_plan_writable_identity(&copy.root.plan,ordinary[64].va+32,512));
 assert(!pg_plan_writable_identity(&copy.root.plan,ordinary[64].va+P-32,64));
 assert(!pg_plan_writable_identity(&copy.root.plan,ordinary[64].va+P,1));
 assert(!pg_plan_writable_identity(&copy.root.plan,r[0].pa,P));
 assert(!pg_plan_writable_identity(&safe.plan,prefix[0].va,P));
 assert(!pg_plan_writable_identity(&copy.root.plan,UINT64_MAX-8,16));
 assert(!pg_plan_writable_identity(&copy.root.plan,ordinary[0].va,0));
 struct pg_plan inline_only={.count=1,.maps={{0x1000,0x1000,P,PG_WRITE}}};
 assert(pg_plan_writable_identity(&inline_only,0x1000,P));
 inline_only.maps[0].pa=0x2000;assert(!pg_plan_writable_identity(&inline_only,0x1000,P));
 puts("PM132 FX/executor shared identity admission: ordinary prefix, inline, private/alias/execute/hole/overflow denial PASS");
 for(size_t i=2;i<65;i++){
  assert(*leaf(&copy,ordinary[i].va)==(ordinary[i].pa|3|NX));
  assert(absent(&copy,ordinary[i].va+P));
 }
 for(size_t lane=1;lane<8;lane++)for(size_t k=0;k<3;k++){
  size_t i=2+3*(lane-1)+k;
  assert(absent(&copy,ordinary[i].va-P)&&absent(&copy,ordinary[i].pa));
 }
 assert(absent(&copy,r[0].pa)&&absent(&copy,r[1].pa));
 ordinary[64].flags=PG_EXEC;assert(!nr132_bank_audit(&same_pool,&safe,&c,&g));ordinary[64].flags=PG_WRITE;
 assert(nr132_bank_audit(&same_pool,&safe,&c,&g));
 assert(nr132_bank_retire(&same_pool,&safe,&c,0,&g,copy.backing,copy.root.built.root));
 assert(!same_pool.capacity&&!shared.capacity&&pm132_stats(&p,&st)&&!st.used);
 uint64_t old_va=ordinary[2].va;
 ordinary[2].va+=P;assert(!s842_build_sized(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));ordinary[2].va=old_va;
 ordinary[64].va=old_va+P;assert(!s842_build_sized(&plan,&memory,&c,0xfee00000,0xfec00000,&safe));ordinary[64].va=ordinary[64].pa;
 puts("PM132 AP IST: seven triples shared by child/safe roots, supervisor NX, no physical alias, unmapped guards, shifted/guard mappings refused PASS (host model)");
 plan.ordinary_count=SIZE_MAX;assert(!pg_plan_count(&plan));plan.ordinary_count=65;
 struct pg_mapping *aliased=(void*)plan.tables;plan.ordinary_prefix=aliased;
 assert(pg_build_sized(&plan).error==PG_CONTEXT);plan.ordinary_prefix=ordinary;
 puts("PM132 ordinary supervisor vector: 65 entries, W^X, hole/peer protection, mutation/alias/overflow refusal, exact reclaim PASS (host model)");
#endif
 clean(r[0]);clean(r[1]);clean(m);
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 vm2_layout();vm_fragmented();
#endif
 printf("PM132 detached roots: %u exact roots, %u with backing above 4 GiB, cross-root and stale denial, W^X, guards, full reclaim PASS (host model)\n",N,high);
}
