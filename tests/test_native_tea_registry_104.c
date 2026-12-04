#include <styleos/native_tea_registry_104.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
#include <stdlib.h>
#include <styleos/physical_memory_132.h>
static void *allocate(void *ctx,size_t n){return pm132_table_allocate(ctx,n);}
static bool resize(void *ctx,void *p,size_t old,size_t n){return pm132_table_resize(ctx,p,old,n);}
static void release(void *ctx,void *p,size_t n){assert(pm132_table_release(ctx,p,n));}
#endif
static struct ntr104_registry registry;
static uint8_t pkg[2][NTP105_MAX_PACKAGE],elf[2][NTP105_MAX_ELF],manifest[2][4096],sha[2][32],eh[2][32];
static size_t readfile(const char *path,uint8_t *buf,size_t cap){
 FILE *f=fopen(path,"rb");assert(f);size_t n=fread(buf,1,cap,f);
 assert(n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));return n;
}
int main(int argc,char **argv){
 assert(argc==7);
 struct nts_pin pins[2];
 for(unsigned i=0;i<2;++i){
  size_t n=readfile(argv[1+i*3],pkg[i],sizeof pkg[i]),m=readfile(argv[2+i*3],manifest[i],sizeof manifest[i]);
  size_t e=readfile(argv[3+i*3],elf[i],sizeof elf[i]);
  nte_sha256(pkg[i],n,sha[i]);nte_sha256(elf[i],e,eh[i]);
  pins[i]=(struct nts_pin){sha[i],eh[i],manifest[i],m,(uint32_t)n};
 }
 assert(pins[1].package_bytes>NTP_MAX_PACKAGE);
 struct ntp_payload large={0};
 assert(ntp_open(pkg[1],pins[1].package_bytes,sha[1],eh[1],manifest[1],pins[1].manifest_bytes,&large)==NTP_BOUNDS);
 assert(!large.elf&&!large.elf_bytes);
 assert(ntp105_open(pkg[1],pins[1].package_bytes,sha[1],eh[1],manifest[1],pins[1].manifest_bytes,&large)==NTP_OK);
 assert(large.elf_bytes==20480&&large.elf[12288+0x1ff8]==0xde&&large.elf[12288+0x1ffb]==0x10);
 assert(ntp105_open(pkg[1],NTP105_MAX_PACKAGE+1,sha[1],eh[1],manifest[1],pins[1].manifest_bytes,&large)==NTP_BOUNDS);
 assert(large.elf_bytes==20480);
 unsigned slot=99;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 enum { PAGES=180 };
 void *mem=aligned_alloc(4096,PAGES*4096u);struct pm132_page *ledger=calloc(PAGES,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={0x100000000ull,PAGES,mem,ledger,PAGES*sizeof *ledger};
 struct pm132 pool={0};struct pm132_table_store store={0};
 assert(pm132_init(&pool,&region,1)&&pm132_table_start_shared(&store,&pool,31));
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_INVALID);
 assert(ntr104_configure(&registry,(struct kr132_allocator){&store,allocate,release,resize}));
#endif
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_UNAPPROVED&&slot==99);
 assert(ntr104_register(&registry,&pins[0],"",false,&slot)==NTR104_INVALID&&slot==99);
 assert(ntr104_register(&registry,&pins[0],"First",false,&slot)==NTR104_OK&&slot==0);
 assert(ntr104_register(&registry,&pins[0],"Alias",true,&slot)==NTR104_DUPLICATE&&slot==0);
 assert(ntr104_match(&registry,pkg[1],pins[1].package_bytes,&slot)==NTR104_UNAPPROVED&&slot==0);
 assert(ntr104_register(&registry,&pins[1],"Second",true,&slot)==NTR104_OK&&slot==1);
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_OK&&slot==0);
 assert(ntr104_match(&registry,pkg[1],pins[1].package_bytes,&slot)==NTR104_OK&&slot==1);
 struct nts_pin p;
 assert(ntr104_pin(&registry,1,&p)&&p.package_sha!=pins[1].package_sha&&p.manifest!=pins[1].manifest);
 memset(sha[1],0,32);memset(eh[1],0,32);memset(manifest[1],0,sizeof manifest[1]);
 assert(ntr104_match(&registry,pkg[1],pins[1].package_bytes,&slot)==NTR104_OK&&slot==1);
 assert(ntr104_at(&registry,1)->wait_input&&!ntr104_at(&registry,0)->wait_input);
 pkg[0][0]^=1;
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_UNAPPROVED&&slot==1);
 uint8_t badhash[32];nte_sha256(pkg[0],pins[0].package_bytes,badhash);
 struct nts_pin bad=pins[0];bad.package_sha=badhash;
 assert(ntr104_register(&registry,&bad,"Malformed approved bytes",false,&slot)==NTR104_OK&&slot==2);
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_PACKAGE&&slot==2);
 pkg[0][0]^=1;
 badhash[0]^=1;
 assert(ntr104_register(&registry,&bad,"Fourth",false,&slot)==NTR104_OK&&slot==3);
 badhash[1]^=1;
#ifdef STYLEOS_DYNAMIC_RUNTIME_132
 for(unsigned i=4;i<65;i++){
  memset(badhash,0,32);badhash[0]=0xfa;badhash[1]=(uint8_t)i;
  assert(ntr104_register(&registry,&bad,"Approved test pin",false,&slot)==NTR104_OK&&slot==i);
 }
 assert(ntr104_capacity(&registry)>=65&&ntr104_at(&registry,64));
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,&slot)==NTR104_OK&&slot==0);
 assert(ntr104_match(&registry,pkg[1],pins[1].package_bytes,&slot)==NTR104_OK&&slot==1);
 assert(ntr104_pin(&registry,64,&p)&&!ntr104_external(&registry,p.manifest,p.manifest_bytes));
 assert(ntr104_register(&registry,&p,"Aliased",false,&slot)==NTR104_INVALID&&slot==1);
 struct pm132_stats stats;assert(pm132_stats(&pool,&stats));
 unsigned next=65;
 for(;;){
  memset(badhash,0,32);badhash[0]=0xfb;badhash[1]=(uint8_t)next;badhash[2]=(uint8_t)(next>>8);
  unsigned cap=ntr104_capacity(&registry);slot=999;
  enum ntr104_status rc=ntr104_register(&registry,&bad,"Extra",false,&slot);
  if(rc==NTR104_FULL){assert(slot==999&&ntr104_capacity(&registry)==cap);break;}
  assert(rc==NTR104_OK&&slot==next++);
 }
 assert(next>65&&pm132_table_matches(&store,registry.dynamic.data,(size_t)registry.dynamic.capacity*sizeof(struct ntr104_record)));
 assert(ntr104_match(&registry,pkg[1],pins[1].package_bytes,&slot)==NTR104_OK&&slot==1);
 kr132_zero(registry.dynamic.data,(size_t)registry.dynamic.capacity*sizeof(struct ntr104_record));
 kr132_reclaim(&registry.dynamic,sizeof(struct ntr104_record));
 assert(pm132_stats(&pool,&stats)&&!stats.used&&pm132_table_matches(&store,0,0));
 free(mem);free(ledger);
 puts("TEA132 dynamic approvals: 65+ pins, exact lookup, alias denial, physical OOM atomicity and full reclaim PASS");
#else
 assert(ntr104_register(&registry,&bad,"Overflow",false,&slot)==NTR104_FULL&&slot==3);
#endif
 assert(ntr104_match(&registry,pkg[0],pins[0].package_bytes,(unsigned *)&registry)==NTR104_INVALID);
 puts("TEA105 registry PASS: expanded package, immutable pins, content lookup, malformed and full refusal");
 return 0;
}
