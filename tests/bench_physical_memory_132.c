#define _GNU_SOURCE
#include <styleos/physical_memory_132.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/mman.h>
#include <time.h>
static double now(void){struct timespec t;assert(clock_gettime(CLOCK_MONOTONIC,&t)==0);return t.tv_sec+t.tv_nsec/1e9;}
int main(void){
 enum {N=8,REPEATS=40}; const size_t bytes=(size_t)8<<30,pages=bytes/4096;
 struct pm132_region r[2];struct pm132 p={0};
 for(unsigned i=0;i<2;i++){
  void *v=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);assert(v!=MAP_FAILED);
  struct pm132_page *m=calloc(pages,sizeof(*m));assert(m);
  r[i]=(struct pm132_region){i?UINT64_C(0x400000000):UINT64_C(0x100000),pages,v,m,pages*sizeof *m};
 }
 assert(pm132_init(&p,r,2));struct pm132_table_store stores[N]={0};struct pm132_table_binding b[N];
 for(unsigned i=0;i<N;i++){assert(pm132_table_start_shared(&stores[i],&p,100+i));b[i]=(struct pm132_table_binding){&stores[i],0,0};if(i%2==0){b[i].bytes=8192;b[i].data=pm132_table_allocate(&stores[i],b[i].bytes);assert(b[i].data);}}
 assert(pm132_tables_match(&p,b,N));
 double t=now();for(unsigned i=0;i<REPEATS;i++)assert(pm132_tables_match(&p,b,N));double end=now();
 printf("16 GiB sparse model, 8 owners, %u audits: %.3f ms/audit\n",REPEATS,1000*(end-t)/REPEATS);
 for(unsigned i=0;i<N;i++)if(b[i].data)assert(pm132_table_release(&stores[i],(void*)b[i].data,b[i].bytes));
 for(unsigned i=0;i<2;i++){assert(!munmap(r[i].mapping,bytes));free(r[i].ledger);}
}
