#include <styleos/physical_arena_844.h>
#include <styleos/physical_memory_132.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static _Alignas(4096) unsigned char memory[S844_BYTES];
static struct s844_arena arena;
static unsigned checks;
#define CHECK(x) do{assert(x);checks++;}while(0)
static void same_refusal(uint32_t owner,struct s844_lease v){
 struct s844_arena before=arena;unsigned char snapshot[S844_BYTES];
 memcpy(snapshot,memory,sizeof memory);CHECK(!s844_release(&arena,owner,v));
 CHECK(!memcmp(&before,&arena,sizeof arena));CHECK(!memcmp(snapshot,memory,sizeof memory));
}
static void descriptor(unsigned char *p,unsigned type,uint64_t base,uint64_t count,uint64_t flags){
 memset(p,0,48);p[0]=(unsigned char)type;
 const uint64_t v[]={base,0,count,flags};
 for(unsigned i=0;i<4;i++)for(unsigned j=0;j<8;j++)p[8+i*8+j]=(unsigned char)(v[i]>>(j*8));
}
int main(void){
 uint64_t base=(uintptr_t)memory;struct s844_lease a,b,c,out={0};unsigned n;
 memset(memory,0xa5,sizeof memory);CHECK(!s844_init(&arena,base+1));
 CHECK(s844_init(&arena,base));CHECK(!s844_init(&arena,base));
 CHECK(s844_acquire(&arena,1,4,&a));CHECK(a.pa==base&&a.generation==1&&a.pages==4);
 for(size_t i=0;i<4*4096u;i++)CHECK(memory[i]==0);
 CHECK(memory[4*4096u]==0xa5);
 CHECK(s844_acquire(&arena,2,12,&b));CHECK(b.pa==base+4*4096u&&b.generation==2);
 CHECK(s844_count(&arena,&n)&&n==16);CHECK(!s844_acquire(&arena,3,1,&out));
 CHECK(!s844_acquire(&arena,0,1,&out));CHECK(!s844_acquire(&arena,3,17,&out));
 memset(memory,0x7b,sizeof memory);
 same_refusal(2,a);struct s844_lease bad=a;bad.pages=3;same_refusal(1,bad);
 bad=a;bad.pa+=4096;same_refusal(1,bad);
 CHECK(s844_release(&arena,1,a));CHECK(memory[0]==0&&memory[4*4096u]==0x7b);
 same_refusal(1,a);
 CHECK(s844_acquire(&arena,1,4,&c));CHECK(c.pa==a.pa&&c.generation==3);same_refusal(1,a);
 CHECK(s844_release(&arena,1,c));CHECK(s844_release(&arena,2,b));
 CHECK(s844_count(&arena,&n)&&n==0);
 CHECK(!s844_acquire(&arena,1,1,(void*)memory));CHECK(!s844_acquire(&arena,1,1,&arena.slots[0]));
 arena.next=UINT64_MAX;CHECK(!s844_acquire(&arena,1,1,&out));
 /* Exercise fragmented first-fit and refusal with no side effects.
  * Eight free pages separated by live pages cannot form a two-page run. */
 struct s844_arena frag={0};
 struct s844_lease leases[S844_PAGES],fresh,old;
 CHECK(s844_init(&frag,base));
 for(unsigned i=0;i<S844_PAGES;i++){
  CHECK(s844_acquire(&frag,i+1,1,&leases[i]));
  CHECK(leases[i].pa==base+(uint64_t)i*4096u&&leases[i].generation==i+1);
  memset(memory+i*4096u,0x40+i,4096);
 }
 for(unsigned i=0;i<S844_PAGES;i+=2)CHECK(s844_release(&frag,i+1,leases[i]));
 CHECK(s844_count(&frag,&n)&&n==8);
 struct s844_arena before=frag;
 static unsigned char snapshot[S844_BYTES];
 memcpy(snapshot,memory,sizeof memory);
 fresh=(struct s844_lease){0x1234,0x5678,99,3};old=fresh;
 CHECK(!s844_acquire(&frag,99,2,&fresh));
 CHECK(!memcmp(&before,&frag,sizeof frag)&&!memcmp(&old,&fresh,sizeof fresh));
 CHECK(!memcmp(snapshot,memory,sizeof memory));
 _Alignas(8) unsigned char unaligned[sizeof(struct s844_arena)+8];
 memset(unaligned,0,sizeof unaligned);
 CHECK(!s844_init((struct s844_arena *)(void *)(unaligned+1),base));
 CHECK(!s844_count((struct s844_arena *)(void *)(unaligned+1),&n));
 CHECK(!s844_count(&frag,(unsigned *)(void *)(unaligned+1)));
 CHECK(!s844_acquire(&frag,99,1,(struct s844_lease *)(void *)(unaligned+1)));
 for(unsigned i=0;i<S844_PAGES;i+=2){
  CHECK(s844_acquire(&frag,99,1,&fresh));
  CHECK(fresh.pa==leases[i].pa&&fresh.generation==17+i/2);
  CHECK(!s844_release(&frag,i+1,leases[i]));
  CHECK(memory[i*4096u]==0&&memory[(i+1)*4096u]==0x40+i+1);
  leases[i]=fresh;
 }
 CHECK(s844_count(&frag,&n)&&n==16);
 for(unsigned i=0;i<S844_PAGES;i++)CHECK(s844_release(&frag,leases[i].owner,leases[i]));
 CHECK(s844_count(&frag,&n)&&n==0);
 for(size_t i=0;i<sizeof memory;i++)CHECK(memory[i]==0);
 /* Corrupted metadata must not permit any allocation. */
 CHECK(s844_acquire(&frag,1,2,&fresh));frag.slots[1]=fresh;
 before=frag;old=out;
 CHECK(!s844_acquire(&frag,2,1,&out));
 CHECK(!s844_release(&frag,1,fresh));
 CHECK(!memcmp(&before,&frag,sizeof frag)&&!memcmp(&old,&out,sizeof out));
 unsigned char raw[96];struct boot_range r={0x200000,0x210000},d={0};uint64_t attr=0;
 descriptor(raw,2,0x200000,16,8);descriptor(raw+48,7,0x300000,1,8);
 struct boot_memory_map map={.reserved={{0x200000,0x210000}},.nr_reserved=1};
 struct boot_info boot={.magic=STYLEOS_BOOT_MAGIC,.version=1,.size=sizeof boot,.arch=STYLEOS_ARCH_X86_64,
 .platform=STYLEOS_PLATFORM_UEFI,.flags=STYLEOS_BOOT_EXITED_SERVICES,.memory_map=(uintptr_t)raw,
 .memory_map_size=96,.descriptor_size=48,.descriptor_version=1};
 struct boot_memory_evidence ev={.live={{0x100000,0x110000},{0x102000,0x104000},{0x104000,0x104100},{(uintptr_t)raw,(uintptr_t)raw+sizeof raw}},
 .workspace={0x105000,0x106000},.map=&map};
 CHECK(s844_efi_proof(&ev,&boot,r,&d,&attr)&&d.start==r.start&&d.end==r.end&&attr==8);
 raw[0]=7;CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));raw[0]=2;
 raw[32]=0;CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));raw[32]=8;
 map.nr_candidates=1;map.candidates[0]=r;CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));map.nr_candidates=0;
 map.nr_reserved=0;CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));map.nr_reserved=1;
 descriptor(raw+48,2,0x201000,1,8);CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));
 descriptor(raw+48,7,0x300000,1,8);ev.workspace=r;CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));
 /* Larger explicitly reserved range above 4 GiB; old fixed arena contract
  * stays unchanged. A diagnostic candidate alone is never admitted. */
 ev.workspace=(struct boot_range){0x105000,0x106000};
 r=(struct boot_range){UINT64_C(0x100000000),UINT64_C(0x180000000)};
 descriptor(raw,2,r.start,(r.end-r.start)/4096,8);map.reserved[0]=r;
 CHECK(pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr)&&d.start==r.start&&d.end==r.end&&attr==8);
 CHECK(!s844_efi_proof(&ev,&boot,r,&d,&attr));
 struct boot_range saved=d;
 descriptor(raw,7,r.start,(r.end-r.start)/4096,8);
 CHECK(!pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr)&&d.start==saved.start&&d.end==saved.end);
 descriptor(raw,2,r.start,(r.end-r.start)/4096,UINT64_C(0x8000000000000008));
 CHECK(!pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr));
 descriptor(raw,2,r.start,(r.end-r.start)/4096,8);map.nr_candidates=1;map.candidates[0]=r;
 CHECK(!pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr));map.nr_candidates=0;
 CHECK(!pm132_efi_reserved_proof(&ev,&boot,(struct boot_range){r.start+1,r.end},&d,&attr));
 /* A large raw map does not broaden a single exact LoaderData receipt. */
 const size_t many=513;unsigned char *large=calloc(many,48);CHECK(large!=NULL);
 for(size_t i=0;i<many-1;i++)descriptor(large+i*48,7,0x200000+i*4096,1,8);
 descriptor(large+(many-1)*48,2,r.start,(r.end-r.start)/4096,8);
 boot.memory_map=(uintptr_t)large;boot.memory_map_size=many*48;
 ev.live.source=(struct boot_range){(uintptr_t)large,(uintptr_t)large+many*48};
 CHECK(pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr)&&d.start==r.start&&d.end==r.end&&attr==8);
 descriptor(large+48,7,r.start,1,8);CHECK(!pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr));
 descriptor(large+48,7,0x201000,1,8);
 descriptor(large+(many-1)*48,7,r.start,(r.end-r.start)/4096,8);
 CHECK(!pm132_efi_reserved_proof(&ev,&boot,r,&d,&attr));free(large);
 printf("S844 physical arena host assertions: %u PASS\n",checks);return 0;
}
