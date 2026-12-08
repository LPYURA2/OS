#include <styleos/desktop_gop_850.h>
#include <styleos/desktop_root_850.h>
#include <styleos/boot_root_storage_132.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define BASE UINT64_C(0x80000000)
static uint64_t t[4][512];
static unsigned char raw[80];
static struct boot_info b;
static struct boot_memory_map m;
static struct boot_memory_evidence e;
static struct desktop_surface s;
static struct pci794_bar bar;
static struct s842_cache c;
static unsigned count;
static bool read_table(void *p,uint64_t pa,uint16_t i,uint64_t *out){(void)p;if(pa<0x1000||pa>0x4000||(pa&4095)||i>=512)return false;*out=t[pa/4096-1][i];return true;}
static void setle(unsigned char *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(unsigned char)(v>>(8*i));}
static void descriptor(unsigned n,unsigned type,uint64_t start,uint64_t pages,uint64_t attr){unsigned char *p=raw+40*n;memset(p,0,40);setle(p,type,4);setle(p+8,start,8);setle(p+24,pages,8);setle(p+32,attr,8);}
static struct s850_gop_request reset(void){
 memset(t,0,sizeof t);memset(&m,0,sizeof m);memset(raw,0,sizeof raw);
 t[0][0]=0x2003;t[1][2]=0x3003;t[2][0]=BASE|0x83;t[2][1]=(BASE+0x200000)|0x83;
 descriptor(0,2,0x100000,0x7000,8);descriptor(1,11,BASE,0x1000,1);
 b=(struct boot_info){.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof b,.arch=1,.platform=1,.flags=1,.memory_map=(uintptr_t)raw,.memory_map_size=sizeof raw,.descriptor_size=40,.descriptor_version=1};
 m.nr_ram=1;m.ram[0]=(struct boot_range){0x100000,0x7100000};
 e=(struct boot_memory_evidence){.live={{0x200000,0x300000},{0x210000,0x220000},{(uintptr_t)&b,(uintptr_t)&b+sizeof b},{(uintptr_t)raw,(uintptr_t)raw+sizeof raw}},.workspace={0x230000,0x240000},.map=&m};
 s=(struct desktop_surface){BASE,4096000,1280,800,1280,DESKTOP_BGR_BYTES};
 bar=(struct pci794_bar){.base=BASE,.raw_lo=0x80000008,.width=32,.memory=true,.prefetch=true};
 c=(struct s842_cache){.pat=0x0007040600070406,.cap=1,.def=0x806,.count=1,.bits=48,.pairs={{0x80000000,0xffff80000800}}};
 return (struct s850_gop_request){&b,&e,&s,&bar,0xff000008,0,&c,0x1000,read_table,0};
}
#define CHECK(x) do{assert(x);count++;}while(0)
#define REFUSE(...) do{r=reset();__VA_ARGS__;CHECK(!s850_gop_prepare(&r,&o)&&!o.ready&&!o.mapping.bytes);}while(0)

static _Alignas(4096) uint64_t original[PG_TABLE_PAGES][512],child_tables[PG_TABLE_PAGES][512],snapshot[PG_TABLE_PAGES][512];
static struct s842_root source;
static struct s850_desktop_root child;
#define LAPIC UINT64_C(0xfee00000)
#define IOAPIC UINT64_C(0xfec00000)
#define DEST UINT64_C(0x220000)
static struct s850_gop_request root_reset(void){
 struct s850_gop_request r=reset();
 struct pg_plan p={.arch=PG_X86,.pa_bits=48,.tables=original,.tables_pa=0x200000,.capacity=PG_TABLE_PAGES,.count=2,.probe=0x400000001000,.maps={{0x200000,0x200000,2*PG_TABLE_BYTES+3*4096,PG_WRITE},{0x400000,0x400000,4096,PG_EXEC}}};
 assert(s842_build(&p,&m,&c,LAPIC,IOAPIC,&source));memcpy(snapshot,original,sizeof original);return r;
}
static uint64_t *leaf(uint64_t va){
 size_t n=0;for(unsigned l=4;l>1;l--){uint64_t entry=child_tables[n][(va>>(12+9*(l-1)))&511];assert(entry&1);n=((entry&UINT64_C(0x000ffffffffff000))-DEST)/4096;assert(n<child.built.used);}
 return &child_tables[n][(va>>12)&511];
}
static void root_tests(void){
 struct s850_gop_request r=root_reset();
 unsigned before=count;
 #define BUILD() s850_desktop_build(&source,&r,child_tables,DEST,&child)
 #define AUDIT() s850_desktop_audit(&source,&r,&child)
 #define RESTORE() do{r=root_reset();assert(BUILD());}while(0)
 #define BAD(...) do{RESTORE();__VA_ARGS__;CHECK(!AUDIT());}while(0)
 CHECK(BUILD()&&child.ready&&child.built.root==DEST&&AUDIT());
 struct pg_plan extended=source.plan;extended.count-=2;
 const uint64_t big=UINT64_C(0x100000000),bytes=66u*1024u*1024u;
 extended.maps[extended.count++]=(struct pg_mapping){big,big,bytes,PG_WRITE|PG_KERNEL_LARGE};
 CHECK(s842_build(&extended,&m,&c,LAPIC,IOAPIC,&source)&&BUILD()&&AUDIT());
 struct pg_lookup at;CHECK(pg_lookup(&child.plan,big+bytes-1,&at)==PG_OK&&at.pa==big+bytes-1&&at.flags==(PG_WRITE|PG_KERNEL_LARGE));
 uint64_t *big_leaf=0;for(size_t t=0;t<child.built.used;t++)for(size_t j=0;j<512;j++)if(child_tables[t][j]==(big|UINT64_C(0x8000000000000083)))big_leaf=&child_tables[t][j];
 CHECK(big_leaf);*big_leaf|=4;CHECK(!AUDIT());
 RESTORE();
 CHECK(!memcmp(original,snapshot,sizeof original)&&s842_audit(&source,&c));
 CHECK(child.plan.count==source.plan.count+1&&child.gop.pages==1000);
 CHECK(*leaf(BASE)==(BASE|UINT64_C(0x800000000000001b)));
 CHECK(*leaf(BASE+4096*999)==((BASE+4096*999)|UINT64_C(0x800000000000001b)));
 CHECK(*leaf(LAPIC)==(LAPIC|UINT64_C(0x800000000000001b))&&*leaf(IOAPIC)==(IOAPIC|UINT64_C(0x800000000000001b)));
 CHECK(*leaf(0x400000)==0x400001&&*leaf(DEST)==(DEST|UINT64_C(0x8000000000000003)));
 *leaf(BASE)|=0x60;child_tables[0][0]|=0x20;CHECK(AUDIT());
 BAD(*leaf(BASE)&=~UINT64_C(0x8000000000000000));
 BAD(*leaf(BASE)|=4);BAD(*leaf(BASE)&=~UINT64_C(16));BAD(*leaf(BASE)^=4096);BAD(*leaf(BASE)=0);
 BAD(*leaf(BASE+4096*999)=0);BAD(*leaf(LAPIC)^=8);BAD(*leaf(0x400000)|=2);
 BAD(child_tables[0][1]=child_tables[0][0]);BAD(child_tables[0][0]|=4);BAD(child_tables[0][0]=0x200003);
 BAD(child_tables[child.built.used][511]=1);BAD(child.built.used--);BAD(child.built.root=0x200000);
 BAD(child.plan.maps[0].flags=0);BAD(child.plan.maps[child.plan.count-1].bytes-=4096);BAD(child.plan.count--);
 BAD(child.gop.cache_bits=0);BAD(child.gop.pat_index=0);BAD(child.gop.pages++);BAD(child.gop.bar_bytes*=2);BAD(child.ready=false);
 BAD(r.mask_lo=0xffe00008);BAD(t[2][1]=0);BAD(original[0][1]=original[0][0]);
 r=root_reset();CHECK(!s850_desktop_build(&source,&r,original,DEST,&child)&&!child.ready&&!memcmp(original,snapshot,sizeof original));
 CHECK(!s850_desktop_build(&source,&r,child_tables,0x200000,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,0x210000,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,0x230000,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,0x400000,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,DEST+1,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,LAPIC,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,BASE,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,NULL,DEST,&child)&&!child.ready);
 CHECK(!s850_desktop_build(NULL,&r,child_tables,DEST,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,NULL,child_tables,DEST,&child)&&!child.ready);
 CHECK(!s850_desktop_build(&source,&r,child_tables,DEST,NULL));
 CHECK(!s850_desktop_build(&source,&r,child_tables,DEST,(struct s850_desktop_root *)child_tables));
 CHECK(!s850_desktop_build(&source,&r,child_tables,DEST,(struct s850_desktop_root *)original)&&!memcmp(original,snapshot,sizeof original));
 CHECK(!s850_desktop_build(&source,&r,child_tables,DEST,(struct s850_desktop_root *)&source)&&s842_audit(&source,&c));
 printf("S850 desktop detached root: %u PASS (host only)\n",count-before);
 #undef BUILD
 #undef AUDIT
 #undef RESTORE
 #undef BAD
}

static void guarded_tests(void){
 struct s850_gop_request r=root_reset();struct s846_guard g={{0x240000,0x241000,0x242000}};unsigned before=count;
 #define GBUILD() s850_desktop_build_guarded(&source,&r,&g,child_tables,DEST,&child)
 #define GAUDIT() s850_desktop_audit_guarded(&source,&r,&g,&child)
 #define GRESET() do{r=root_reset();g=(struct s846_guard){{0x240000,0x241000,0x242000}};}while(0)
 #define GBAD(...) do{GRESET();assert(GBUILD());__VA_ARGS__;CHECK(!GAUDIT());}while(0)
 #define GREFUSE(...) do{GRESET();__VA_ARGS__;CHECK(!GBUILD()&&!child.ready&&!memcmp(original,snapshot,sizeof original));}while(0)
 CHECK(GBUILD()&&GAUDIT()&&!s850_desktop_audit(&source,&r,&child));
 CHECK(child.plan.count==source.plan.count+4&&!memcmp(original,snapshot,sizeof original));
 for(unsigned i=0;i<3;i++){
  uint64_t v=S846_IST+3*i*4096;
  CHECK(*leaf(v)==(g.pa[i]|UINT64_C(0x8000000000000003)));
  CHECK(*leaf(v-4096)==0&&*leaf(v+4096)==0);
  CHECK(*leaf(g.pa[i])==*leaf(v));
 }
 CHECK(*leaf(BASE)==(BASE|UINT64_C(0x800000000000001b)));
 GBAD(*leaf(S846_IST-4096)=*leaf(S846_IST));GBAD(*leaf(S846_IST+4096)=*leaf(S846_IST));
 GBAD(*leaf(S846_IST+3*4096)|=4);GBAD(*leaf(S846_IST+6*4096)&=~UINT64_C(0x8000000000000000));
 GBAD(*leaf(S846_IST)^=8);GBAD(*leaf(S846_IST)^=4096);GBAD(*leaf(S846_IST)=0);
 GBAD(g.pa[0]=g.pa[1]);GBAD(g.pa[2]=0x243000);GBAD(child.plan.maps[child.plan.count-1].flags=PG_EXEC);
 GBAD(child.plan.maps[child.plan.count-1].va+=4096);GBAD(child_tables[0][128]|=4);
 GREFUSE(g.pa[0]=g.pa[1]);GREFUSE(g.pa[0]++);GREFUSE(g.pa[0]=0);
 GREFUSE(g.pa[0]=0x200000);GREFUSE(g.pa[0]=DEST);GREFUSE(g.pa[0]=BASE);
 GREFUSE(g.pa[0]=0x400000);GREFUSE(g.pa[0]=0x243000);GREFUSE(g.pa[0]=LAPIC);
 GREFUSE(e.live.image.end=0x242000);GREFUSE(e.workspace=(struct boot_range){0x240000,0x241000});
 GREFUSE(m.nr_candidates=1;m.candidates[0]=(struct boot_range){0x241000,0x242000});
 GRESET();CHECK(!s850_desktop_build_guarded(&source,&r,(const struct s846_guard *)child_tables,child_tables,DEST,&child));
 GRESET();CHECK(!s850_desktop_build_guarded(&source,&r,(const struct s846_guard *)&child,child_tables,DEST,&child));
 printf("S850 guarded IST composition: %u PASS (host only)\n",count-before);
 #undef GBUILD
 #undef GAUDIT
 #undef GRESET
 #undef GBAD
 #undef GREFUSE
}

/* Geometry, not a larger fixed image array, supplies the backing. 40 GiB
 * of synthetic supervisor RAM crosses more than 32 table pages. */
static void sized_roots(void){
 struct s850_gop_request r=reset();
 struct pg_plan p={.arch=PG_X86,.pa_bits=48,.tables_pa=0x200000,.count=3,.probe=PG_PROBE,
  .maps={{0x200000,0x200000,0x200000,PG_WRITE},{0x400000,0x400000,4096,PG_EXEC},
   {UINT64_C(0x100000000),UINT64_C(0x100000000),UINT64_C(40)<<30,PG_WRITE|PG_KERNEL_LARGE}}};
 struct pg_plan shape=p;
 shape.maps[shape.count++]=(struct pg_mapping){LAPIC,LAPIC,4096,PG_WRITE};
 shape.maps[shape.count++]=(struct pg_mapping){IOAPIC,IOAPIC,4096,PG_WRITE};
 size_t n=pg_x64_table_demand(&shape);CHECK(n>PG_TABLE_PAGES);
 p.capacity=n;p.tables=aligned_alloc(PG_PAGE,n*PG_PAGE);assert(p.tables);
 CHECK(!s842_build(&p,&m,&c,LAPIC,IOAPIC,&source));
 CHECK(s842_build_sized(&p,&m,&c,LAPIC,IOAPIC,&source)&&source.built.used==n&&s842_audit(&source,&c));
 struct s850_gop_plan gp;CHECK(s850_gop_prepare(&r,&gp));
 shape=source.plan;shape.maps[shape.count++]=gp.mapping;
 struct s846_guard g={{0x2d0000,0x2d1000,0x2d2000}};
 for(unsigned i=0;i<3;i++)shape.maps[shape.count++]=(struct pg_mapping){S846_IST+3*i*4096,g.pa[i],4096,PG_WRITE};
 size_t d=pg_x64_table_demand(&shape);CHECK(d>n);
 uint64_t (*storage)[512]=aligned_alloc(PG_PAGE,d*PG_PAGE);assert(storage);
 const uint64_t pa=0x250000;
 CHECK(!s850_desktop_build_guarded_sized(&source,&r,&g,storage,pa,d-1,&child)&&!child.ready);
 CHECK(!s850_desktop_build_guarded_sized(&source,&r,&g,storage,0x200000,d,&child)&&!child.ready);
 CHECK(s850_desktop_build_guarded_sized(&source,&r,&g,storage,pa,d,&child)&&child.built.used==d&&s850_desktop_audit_guarded(&source,&r,&g,&child));
 /* Tamper with a non-leaf link beyond the old bitmap width. */
 uint64_t *link=0;
 for(size_t t=0;t<d;t++)for(size_t j=0;j<512;j++)if(storage[t][j]==(pa+33*PG_PAGE+3))link=&storage[t][j];
 CHECK(link!=0);uint64_t saved=*link;*link=pa+32*PG_PAGE+3;
 CHECK(!s850_desktop_audit_guarded(&source,&r,&g,&child));*link=saved;
 CHECK(s850_desktop_audit_guarded(&source,&r,&g,&child));
 *link=pa+3;CHECK(!s850_desktop_audit_guarded(&source,&r,&g,&child));*link=saved;
 storage[0][511]=storage[0][0];CHECK(!s850_desktop_audit_guarded(&source,&r,&g,&child));storage[0][511]=0;
 CHECK(s850_desktop_audit_guarded(&source,&r,&g,&child));
 printf("S842/S850 exact sized roots: %zu / %zu pages PASS (40 GiB model, alias/cycle/extra rejection)\n",n,d);
 /* Actual installed backing policy: take exact nonoverlapping slices from
  * the supervisor-only reservation, excluding those pages from PM132. */
 struct pm132_boot_layout layout={0};
 struct boot_range claim={p.maps[2].pa,p.maps[2].pa+p.maps[2].bytes};
 CHECK(!pm132_boot_layout(claim,n,d,(claim.end-claim.start)/PG_PAGE,&layout));
 CHECK(!pm132_boot_layout(claim,SIZE_MAX,d,1,&layout));
 CHECK(!pm132_boot_layout(claim,0,d,1,&layout));
 CHECK(!pm132_boot_layout((struct boot_range){claim.start+1,claim.end},n,d,1,&layout));
 CHECK(pm132_boot_layout(claim,n,d,1,&layout)&&layout.usable.start==claim.start&&layout.usable.end==layout.apic.start&&
    layout.apic.end==layout.desktop.start&&layout.desktop.end==claim.end&&
    layout.apic.end-layout.apic.start==n*PG_PAGE&&layout.desktop.end-layout.desktop.start==d*PG_PAGE);
 p.tables_pa=layout.apic.start;
 CHECK(s842_build_sized(&p,&m,&c,LAPIC,IOAPIC,&source)&&source.pool_tables&&source.built.used==n);
 source.pool_tables=false;CHECK(!s842_audit(&source,&c));source.pool_tables=true;
 CHECK(!s850_desktop_build_guarded_sized(&source,&r,&g,storage,layout.apic.start,d,&child));
 CHECK(!s850_desktop_build_guarded_sized(&source,&r,&g,storage,layout.desktop.start+PG_PAGE,d,&child));
 CHECK(s850_desktop_build_guarded_sized(&source,&r,&g,storage,layout.desktop.start,d,&child)&&child.built.used==d&&s850_desktop_audit_guarded(&source,&r,&g,&child));
 struct pg_lookup at={0};
 CHECK(pg_lookup(&child.plan,layout.desktop.start,&at)==PG_CAPACITY);
 CHECK(pg_lookup_sized(&child.plan,layout.apic.start,&at)==PG_OK&&at.pa==layout.apic.start&&at.flags==(PG_WRITE|PG_KERNEL_LARGE));
 CHECK(pg_lookup_sized(&child.plan,layout.desktop.end-1,&at)==PG_OK&&at.pa==layout.desktop.end-1&&at.flags==(PG_WRITE|PG_KERNEL_LARGE));
 CHECK(pg_lookup_sized(&child.plan,S846_IST,&at)==PG_OK&&at.pa==g.pa[0]&&at.flags==PG_WRITE);
 CHECK(pg_lookup_sized(&child.plan,S846_IST-PG_PAGE,&at)==PG_RANGE);
 printf("PM132 supervisor-only exact boot table slices: %zu + %zu pages PASS; large mapping, sized lookup, IST guards\n",n,d);
 free(storage);free(p.tables);
}

#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static void fragmented_roots(void){
 struct s850_gop_request r=reset();
 struct pg_mapping v[129];
 for(size_t i=0;i<129;i++){
  uint64_t pa=UINT64_C(0x100000000)+i*UINT64_C(0x40000000);
  v[i]=(struct pg_mapping){pa,pa,PG_LARGE_PAGE,PG_WRITE|PG_KERNEL_LARGE};
 }
 struct pg_plan p={.arch=PG_X86,.pa_bits=48,.count=2,.probe=PG_PROBE,.large_prefix=v,.large_count=129,
   .maps={{0x200000,0x200000,0x200000,PG_WRITE},{0x400000,0x400000,PG_PAGE,PG_EXEC}}};
 struct pg_plan shape=p;
 shape.maps[shape.count++]=(struct pg_mapping){LAPIC,LAPIC,PG_PAGE,PG_WRITE};
 shape.maps[shape.count++]=(struct pg_mapping){IOAPIC,IOAPIC,PG_PAGE,PG_WRITE};
 size_t n=pg_x64_table_demand(&shape);CHECK(n>129);
 p.capacity=n;p.tables_pa=0x200000;p.tables=aligned_alloc(PG_PAGE,n*PG_PAGE);assert(p.tables);
 CHECK(s842_build_sized(&p,&m,&c,LAPIC,IOAPIC,&source)&&source.built.used==n&&s842_audit(&source,&c));
 struct s850_gop_plan gp;CHECK(s850_gop_prepare(&r,&gp));
 shape=source.plan;shape.maps[shape.count++]=gp.mapping;
 struct s846_guard g={{0x2d0000,0x2d1000,0x2d2000}};
 for(unsigned i=0;i<3;i++)shape.maps[shape.count++]=(struct pg_mapping){S846_IST+3*i*PG_PAGE,g.pa[i],PG_PAGE,PG_WRITE};
 size_t d=pg_x64_table_demand(&shape);CHECK(d>n);
 uint64_t (*storage)[512]=aligned_alloc(PG_PAGE,d*PG_PAGE);assert(storage);
 /* Use disjoint slices of one supervisor-only claim. The first large range
  * is exactly 2 MiB and has room for both roots. */
 p.tables_pa=v[0].pa;
 CHECK(s842_build_sized(&p,&m,&c,LAPIC,IOAPIC,&source)&&source.pool_tables&&source.built.used==n);
 uint64_t dest=v[0].pa+n*PG_PAGE;
 CHECK(s850_desktop_build_guarded_sized(&source,&r,&g,storage,dest,d,&child)&&child.built.used==d);
 CHECK(pg_plan_count(&child.plan)==129+8&&s850_desktop_audit_guarded(&source,&r,&g,&child));
 for(size_t i=0;i<129;i++){
  struct pg_lookup at;CHECK(pg_lookup_sized(&child.plan,v[i].va,&at)==PG_OK&&at.pa==v[i].pa&&at.flags==v[i].flags);
  CHECK(pg_lookup_sized(&child.plan,v[i].va+v[i].bytes,&at)==PG_RANGE);
 }
 /* Mutating the borrowed list cannot silently grant access, or drop one
  * mapping. Both audits must disagree with the actual detached tree. */
 struct pg_mapping saved=v[128];v[128].flags=PG_WRITE;
 CHECK(!s842_audit(&source,&c)&&!s850_desktop_audit_guarded(&source,&r,&g,&child));v[128]=saved;
 v[128]=v[127];CHECK(!s842_audit(&source,&c));v[128]=saved;
 --child.plan.large_count;CHECK(!s850_desktop_audit_guarded(&source,&r,&g,&child));++child.plan.large_count;
 CHECK(s850_desktop_audit_guarded(&source,&r,&g,&child));
 free(storage);free(p.tables);
 printf("S842/S850 fragmented supervisor roots: 129 large regions, exact %zu/%zu table pages, mutation/overlap/omission refusal PASS\n",n,d);
}
#endif

int main(void){struct s850_gop_request r=reset();struct s850_gop_plan o;
 CHECK(s850_gop_prepare(&r,&o)&&o.ready&&o.pages==1000&&o.mapping.va==BASE&&o.mapping.pa==BASE&&o.mapping.bytes==4096000&&o.mapping.flags==PG_WRITE&&o.cache_bits==24&&o.pat_index==3&&o.bar_bytes==16777216);
 r=reset();b.memory_map_size=40;e.live.source.end=e.live.source.start+40;CHECK(s850_gop_prepare(&r,&o));
 REFUSE(s.base+=4);REFUSE(s.bytes--);REFUSE(s.width=319);REFUSE(s.stride=1279);REFUSE(s.height=799;s.bytes=4u*s.stride*s.height);REFUSE(s.format=2);
 REFUSE(r.mask_lo=0xffe00008);REFUSE(r.mask_hi=1);REFUSE(bar.memory=false);REFUSE(bar.base+=4096);REFUSE(bar.raw_lo^=8);REFUSE(bar.raw_lo^=0x1000000);REFUSE(bar.prefetch=false);REFUSE(s.bytes=0x2000000);
 REFUSE(m.nr_ram=2;m.ram[1]=(struct boot_range){BASE+0x300000,BASE+0x301000});
 REFUSE(m.nr_candidates=1;m.candidates[0]=(struct boot_range){BASE,BASE+4096});
 REFUSE(e.workspace=(struct boot_range){BASE+0x300000,BASE+0x301000});
 REFUSE(m.nr_reserved=1;m.reserved[0]=(struct boot_range){9,8});
 REFUSE(b.flags=0);REFUSE(b.descriptor_size=39);REFUSE(b.memory_map_size=41);REFUSE(e.live.source.end--);REFUSE(e.live.handoff.start++);
 REFUSE(descriptor(1,7,BASE,0x1000,8));REFUSE(descriptor(1,11,BASE,0x1000,UINT64_C(1)<<63));REFUSE(descriptor(1,11,BASE,0,1));REFUSE(descriptor(1,11,0x200000,1,1));
 REFUSE(c.def=6);REFUSE(c.count=0);REFUSE(c.pairs[0].base|=6);REFUSE(c.pat=0x0606060606060606);REFUSE(c.pat=0x0207040600070406);REFUSE(c.bits=35);REFUSE(c.pairs[0].mask^=0x200000000);REFUSE(c.pairs[0].base|=0x1000000);REFUSE(c.pairs[0].mask|=1);
 REFUSE(t[2][1]=0);REFUSE(t[2][1]=(BASE+0x400000)|0x83);REFUSE(t[2][1]|=8);REFUSE(t[0][0]=0x9003);REFUSE(r.inherited_cr3=0);REFUSE(r.read_entry=NULL);
 r=reset();const size_t large_count=513;unsigned char *large=calloc(large_count,40);CHECK(large!=NULL);
 memcpy(large,raw,40);
 for(size_t i=1;i<large_count-1;i++){
  unsigned char *p=large+40*i;setle(p,2,4);setle(p+8,UINT64_C(0x100000000)+i*4096,8);setle(p+24,1,8);setle(p+32,8,8);
 }
 memcpy(large+40*(large_count-1),raw+40,40);
 b.memory_map=(uintptr_t)large;b.memory_map_size=large_count*40;
 e.live.source=(struct boot_range){b.memory_map,b.memory_map+b.memory_map_size};
 CHECK(s850_gop_prepare(&r,&o)&&o.ready);
 setle(large+40,7,4);setle(large+48,BASE,8);CHECK(!s850_gop_prepare(&r,&o)&&!o.ready);free(large);
 CHECK(!s850_gop_prepare(NULL,&o)&&!o.ready);CHECK(!s850_gop_prepare(&r,NULL));
 printf("S850 GOP detached mapping proposal: %u PASS (host only)\n",count);root_tests();guarded_tests();sized_roots();
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 fragmented_roots();
#endif
 printf("S850 combined: %u PASS\n",count);return 0;}
