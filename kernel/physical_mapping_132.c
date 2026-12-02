#include <styleos/physical_mapping_132.h>
#define P UINT64_C(4096)
#define BIG (UINT64_C(512)*P)
#define VA_LIMIT (UINT64_C(1)<<47)
#define NX (UINT64_C(1)<<63)
#define LINK UINT64_C(3)
#define LEAF (NX|LINK)
#define HUGE (LEAF|128u)
static bool overlap(uint64_t a,uint64_t b,uint64_t c,uint64_t d){return a<d&&c<b;}
static bool span(uintptr_t p,size_t bytes){return p&&bytes&&bytes<=UINTPTR_MAX-p;}
static uint64_t mask(const struct pm132_tables *t){return ((UINT64_C(1)<<t->pa_bits)-1)&~(P-1);}
static bool valid(const struct pm132_tables *t,const struct pm132_mapping *m,size_t n){
 if(!t||!m||!n||(uintptr_t)t%_Alignof(struct pm132_tables)||(uintptr_t)m%_Alignof(struct pm132_mapping)||
    n>SIZE_MAX/sizeof(*m)||!span((uintptr_t)m,n*sizeof(*m))||!span((uintptr_t)t,sizeof(*t))||
    t->pa_bits<32||t->pa_bits>52||!t->capacity||t->capacity>SIZE_MAX/P||
    !t->pa||((uintptr_t)t->table|t->pa)&(P-1)||!span((uintptr_t)t->table,t->capacity*P))return false;
 uint64_t limit=UINT64_C(1)<<t->pa_bits,bytes=t->capacity*P;
 if(t->pa>=limit||bytes>limit-t->pa||overlap((uintptr_t)t->table,(uintptr_t)t->table+bytes,(uintptr_t)t,(uintptr_t)t+sizeof(*t))||
    overlap((uintptr_t)t->table,(uintptr_t)t->table+bytes,(uintptr_t)m,(uintptr_t)m+n*sizeof(*m))||
    overlap((uintptr_t)t,(uintptr_t)t+sizeof(*t),(uintptr_t)m,(uintptr_t)m+n*sizeof(*m)))return false;
 for(size_t i=0;i<n;i++){
  const struct pm132_mapping *v=m+i;
  if(!v->bytes||!v->pa||((v->va|v->pa|v->bytes)&(P-1))||v->va>=VA_LIMIT||v->bytes>VA_LIMIT-v->va||v->pa>=limit||v->bytes>limit-v->pa||
     (i&&m[i-1].va+m[i-1].bytes>v->va)||overlap(v->pa,v->pa+v->bytes,t->pa,t->pa+bytes))return false;
  for(size_t j=0;j<i;j++)if(overlap(v->pa,v->pa+v->bytes,m[j].pa,m[j].pa+m[j].bytes))return false;
 }
 return true;
}
static void zero(uint64_t *p){for(unsigned i=0;i<512;i++)p[i]=0;}
static bool add(struct pm132_tables *t,size_t *used,uint64_t va,uint64_t pa,bool big){
 size_t table=0;
 unsigned bottom=big?2:1;
 for(unsigned level=4;level>bottom;level--){
  uint64_t *e=&t->table[table][(va>>(12+9*(level-1)))&511u];
  if(!*e){if(*used>=t->capacity)return false;size_t next=(*used)++;zero(t->table[next]);*e=(t->pa+next*P)|LINK;table=next;}
  else{uint64_t at=*e&mask(t);if((*e&~mask(t))!=LINK||at<t->pa||(at-t->pa)/P>=*used)return false;table=(size_t)((at-t->pa)/P);}
 }
 uint64_t *e=&t->table[table][(va>>(12+9*(bottom-1)))&511u];if(*e)return false;
 *e=pa|(big?HUGE:LEAF);return true;
}
/* Preorder allocation is intentional: because input VAs are strictly sorted,
 * every table is encountered in increasing allocation order. Audit uses that
 * fact instead of a fixed-size visited bitmap or a recursive unbounded stack. */
static bool audit_tree(const struct pm132_tables *t,const struct pm132_mapping *m,size_t n,size_t table,unsigned level,uint64_t prefix,size_t *next,size_t *range,uint64_t *offset){
 for(unsigned i=0;i<512;i++){
  uint64_t e=t->table[table][i];if(!e)continue;
  uint64_t va=prefix|((uint64_t)i<<(12+9*(level-1)));
  if(level==1||(level==2&&(e&128u))){
   uint64_t bytes=level==2?BIG:P;
   if(*range>=n)return false;
   const struct pm132_mapping *v=m+*range;
   if(*offset>=v->bytes||bytes>v->bytes-*offset||va!=v->va+*offset||((v->pa+*offset)&(bytes-1))||
      (e&~UINT64_C(0x60))!=((v->pa+*offset)|(level==2?HUGE:LEAF)))return false;
   *offset+=bytes;if(*offset==v->bytes){++*range;*offset=0;}
  }else{
   if(level<=1||*next>=t->used||(e&~UINT64_C(0x20))!=((t->pa+*next*P)|LINK))return false;
   size_t child=(*next)++;
   if(!audit_tree(t,m,n,child,level-1,va,next,range,offset))return false;
  }
 }
 return true;
}
bool pm132_map_audit(const struct pm132_tables *t,const struct pm132_mapping *m,size_t n){
 if(!valid(t,m,n)||!t->ready||!t->used||t->used>t->capacity)return false;
 size_t next=1,range=0;uint64_t offset=0;
 return audit_tree(t,m,n,0,4,0,&next,&range,&offset)&&next==t->used&&range==n&&!offset;
}
bool pm132_map_build(struct pm132_tables *t,const struct pm132_mapping *m,size_t n){
 if(!valid(t,m,n)||t->ready)return false;
 size_t used=1;zero(t->table[0]);
 for(size_t i=0;i<n;i++)for(uint64_t off=0;off<m[i].bytes;){
  uint64_t va=m[i].va+off,pa=m[i].pa+off;
  bool big=!((va|pa)&(BIG-1))&&m[i].bytes-off>=BIG;
  if(!add(t,&used,va,pa,big))return false;
  off+=big?BIG:P;
 }
 t->used=used;t->ready=true;
 if(!pm132_map_audit(t,m,n)){t->ready=false;t->used=0;return false;}
 return true;
}
