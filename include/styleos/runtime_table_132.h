#ifndef STYLEOS_RUNTIME_TABLE_132_H
#define STYLEOS_RUNTIME_TABLE_132_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
/* Supervisor-only, serialized, no borrowed record pointer may cross growth
 * or reclamation. Indices never change while records are live. Allocators
 * return disjoint aligned storage, resize in place or refuse atomically. */
struct kr132_allocator {
 void *context;
 void *(*allocate)(void *,size_t);
 void (*release)(void *,void *,size_t);
 bool (*resize)(void *,void *,size_t,size_t);
};
struct kr132_table {struct kr132_allocator allocator;void *data;unsigned capacity;};
static inline bool kr132_enabled(const struct kr132_table *t){return t->allocator.allocate!=0;}
static inline bool kr132_configure(struct kr132_table *t,struct kr132_allocator a){
 if(!t||kr132_enabled(t)||t->data||t->capacity||!a.allocate||!a.release)return false;
 t->allocator=a;return true;
}
static inline void kr132_zero(void *p,size_t n){volatile unsigned char *b=p;while(n--)*b++=0;}
static inline bool kr132_shape(const struct kr132_table *t,size_t width){
 return t&&width&&((t->data!=0)==(t->capacity!=0))&&t->capacity<=INT_MAX&&t->capacity<=SIZE_MAX/width&&
  (!t->data||(kr132_enabled(t)&&t->allocator.release&&
   (uintptr_t)t->data<=UINTPTR_MAX-(size_t)t->capacity*width));
}
static inline void *kr132_grow(struct kr132_table *t,size_t width){
 if(!kr132_enabled(t)||!kr132_shape(t,width))return 0;
 size_t max=SIZE_MAX/width;if(max>INT_MAX)max=INT_MAX;
 unsigned old=t->capacity;if(old>=max)return 0;
 size_t n=old?(old>max/2?max:(size_t)old*2):(max<4?max:4);
 const size_t prior=(size_t)old*width;
 for(;;){
  size_t bytes=n*width;
  if(t->data&&t->allocator.resize&&t->allocator.resize(t->allocator.context,t->data,prior,bytes)){
   kr132_zero((unsigned char*)t->data+prior,bytes-prior);t->capacity=(unsigned)n;
   return (unsigned char*)t->data+prior;
  }
  void *p=t->allocator.allocate(t->allocator.context,bytes);
  if(p){
   kr132_zero(p,bytes);
   for(size_t i=0;i<prior;i++)((unsigned char*)p)[i]=((const unsigned char*)t->data)[i];
   if(t->data)t->allocator.release(t->allocator.context,t->data,prior);
   t->data=p;t->capacity=(unsigned)n;return (unsigned char*)p+prior;
  }
  if(n==old+1)return 0;
  n=old+(n-old)/2;
 }
}
/* Retire unused suffix without shifting stable indices; reclaim everything
 * once the table is empty. Optional shrink failure is not an operation error. */
static inline void kr132_reclaim(struct kr132_table *t,size_t width){
 if(!kr132_enabled(t)||!kr132_shape(t,width)||!t->data)return;
 unsigned last=t->capacity;const unsigned char *p=t->data;
 while(last){size_t i=(size_t)(last-1)*width,j=0;while(j<width&&!p[i+j])++j;if(j!=width)break;--last;}
 if(!last){t->allocator.release(t->allocator.context,t->data,(size_t)t->capacity*width);t->data=0;t->capacity=0;return;}
 if(last<=t->capacity/2&&t->allocator.resize&&
    t->allocator.resize(t->allocator.context,t->data,(size_t)t->capacity*width,(size_t)last*width))t->capacity=last;
}
static inline bool kr132_separate(const struct kr132_table *t,size_t width,const void *p,size_t n){
 if(!kr132_shape(t,width)||!p||n>UINTPTR_MAX-(uintptr_t)p)return false;
 return !t->data||(uintptr_t)p+n<=(uintptr_t)t->data||
  (uintptr_t)t->data+(size_t)t->capacity*width<=(uintptr_t)p;
}
#endif
