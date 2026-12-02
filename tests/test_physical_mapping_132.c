#include <styleos/physical_mapping_132.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define P UINT64_C(4096)
#define B (UINT64_C(512)*P)
#define NX (UINT64_C(1)<<63)
static _Alignas(4096) uint64_t tables[128][512];
static struct pm132_tables setup(size_t n){return (struct pm132_tables){tables,0x100000,n,0,48,false};}
static uint64_t *entry(struct pm132_tables *t,uint64_t va,unsigned target){size_t table=0;for(unsigned l=4;l>target;l--){uint64_t e=t->table[table][(va>>(12+9*(l-1)))&511u];assert((e&0xfff)==3);table=(size_t)(((e&UINT64_C(0x0000fffffffff000))-t->pa)/P);}return &t->table[table][(va>>(12+9*(target-1)))&511u];}
int main(void){
 /* 4 GiB total over two physical regions including an address above 4 GiB,
  * represented in a distinct supervisor virtual span. No data RAM is touched. */
 struct pm132_mapping m[]={{0x4000000000,0x200000,UINT64_C(2)<<30},{0x4100000000,UINT64_C(0x100000000),UINT64_C(2)<<30}};
 struct pm132_tables t=setup(128);assert(pm132_map_build(&t,m,2)&&pm132_map_audit(&t,m,2));
 assert(t.used==6);size_t large=t.used;
 uint64_t *p=entry(&t,m[0].va,2),old=*p;assert(old==(m[0].pa|NX|0x83));
 *p|=0x60;assert(pm132_map_audit(&t,m,2));*p=old|4;assert(!pm132_map_audit(&t,m,2));*p=old&~NX;assert(!pm132_map_audit(&t,m,2));*p=old|8;assert(!pm132_map_audit(&t,m,2));*p=old+B;assert(!pm132_map_audit(&t,m,2));*p=old;
 uint64_t *gap=entry(&t,m[0].va+(UINT64_C(2)<<30)-B,2);old=*gap;*gap=0;assert(!pm132_map_audit(&t,m,2));*gap=old;
 uint64_t *link=entry(&t,m[0].va,3);old=*link;*link=t.pa|3;assert(!pm132_map_audit(&t,m,2));*link=old;
 assert(pm132_map_audit(&t,m,2));assert(!pm132_map_build(&t,m,2));
 t=setup(5);assert(!pm132_map_build(&t,m,2)&&!t.ready&&!t.used);
 t=setup(128);struct pm132_mapping edges[]={{0x6000001000,0x2001000,2*B},{0x6000600000,0x3000000,B}};
 assert(pm132_map_build(&t,edges,2)&&pm132_map_audit(&t,edges,2));
 assert(*entry(&t,edges[0].va,1)==(edges[0].pa|NX|3));
 assert(*entry(&t,edges[0].va+B-P,2)==((edges[0].pa+B-P)|NX|0x83));
 assert(*entry(&t,edges[0].va+2*B-P,1)==((edges[0].pa+2*B-P)|NX|3));
 uint64_t *extra=entry(&t,edges[0].va-P,1);assert(!*extra);*extra=NX|0x123003;assert(!pm132_map_audit(&t,edges,2));*extra=0;
 t=setup(128);edges[1].pa=edges[0].pa;assert(!pm132_map_build(&t,edges,2));edges[1].pa=0x3000000;edges[1].va=edges[0].va;assert(!pm132_map_build(&t,edges,2));
 /* More than old 16 maps and 32 tables, separated by 2 MiB holes. */
 struct pm132_mapping many[64];for(unsigned i=0;i<64;i++)many[i]=(struct pm132_mapping){0x7000000000+i*B,0x80000000+i*B,P};
 t=setup(128);assert(pm132_map_build(&t,many,64)&&pm132_map_audit(&t,many,64)&&t.used>32);
 printf("PM132 MAP: 4 GiB, %zu table pages; 64 disjoint ranges, %zu tables; mixed leaves and malicious PTE refusal PASS\n",large,t.used);
 return 0;
}
