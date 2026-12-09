#include <styleos/fx_context_849.h>
#define BIT(n) (UINT64_C(1)<<(n))
static bool region(const void *p,size_t n,size_t a){return p&&!((uintptr_t)p%a)&&n<=UINTPTR_MAX-(uintptr_t)p;}
static bool separate(const void *a,size_t n,const void *b,size_t m){return (uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a;}
static uint32_t get32(const uint8_t *b){return (uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);}
static void put32(uint8_t *b,uint32_t x){for(unsigned i=0;i<4;i++)b[i]=(uint8_t)(x>>(8*i));}
static uint32_t effective_mask(uint32_t reported){return reported?(reported&UINT32_C(0xffff)):S849_MXCSR_FALLBACK;}
static bool mask_ok(uint32_t x){return x&&!(x&~UINT32_C(0xffff))&&(x&0x1f80)==0x1f80;}
static bool root_ok(uint64_t r){return r&&!(r&0xfff)&&!(r>>52);}
static void zero(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
bool s849_admit(const struct s849_caps *c,uint32_t *out){
 if(!region(c,sizeof *c,_Alignof(struct s849_caps))||!region(out,sizeof *out,_Alignof(uint32_t))||!separate(c,sizeof *c,out,sizeof *out))return false;
 /* x87, FXSR, SSE, SSE2; CR0.MP/NE on, EM/TS off; CR4.OSFXSR and OSXMMEXCPT on. Reject OSXSAVE (untracked state). CPUID XSAVE support alone is fine. */
 const uint32_t need=(1u<<0)|(1u<<24)|(1u<<25)|(1u<<26);
 if((c->leaf1_edx&need)!=need||(c->cr0&(BIT(1)|BIT(5)))!=(BIT(1)|BIT(5))||(c->cr0&(BIT(2)|BIT(3)))||(c->cr4&(BIT(9)|BIT(10)))!=(BIT(9)|BIT(10))||(c->cr4&BIT(18))||(c->leaf1_ecx&(1u<<27)))return false;
 uint32_t mask=effective_mask(c->mxcsr_mask);if(!mask_ok(mask))return false;*out=mask;return true;
}
bool s849_image_valid(const struct s849_image *i,uint32_t mask){
 if(!region(i,sizeof *i,_Alignof(struct s849_image))||!mask_ok(mask))return false;
 /* MXCSR_MASK is evidence from FXSAVE, not a permission grant. */
 uint32_t reported=get32(i->bytes+28);if(effective_mask(reported)!=mask)return false;
 return !(get32(i->bytes+24)&~mask);
}
bool s849_arch_equal(const struct s849_image *a,const struct s849_image *b,uint32_t mask){
 if(!s849_image_valid(a,mask)||!s849_image_valid(b,mask))return false;
 const uint8_t *x=a->bytes,*y=b->bytes;
 for(unsigned i=0;i<5;i++)if(x[i]!=y[i])return false;
 if(get32(x+24)!=get32(y+24)||get32(x+28)!=get32(y+28))return false;
 unsigned top=(x[3]>>3)&7u;
 for(unsigned i=0;i<8;i++)if(x[4]&(1u<<((top+i)&7u)))
  for(unsigned j=0;j<10;j++)if(x[32+16*i+j]!=y[32+16*i+j])return false;
 for(unsigned i=160;i<416;i++)if(x[i]!=y[i])return false;
 return true;
}
static void clean_image(struct s849_image *i,uint32_t mask){zero(i,sizeof *i);i->bytes[0]=0x7f;i->bytes[1]=3;put32(i->bytes+24,0x1f80);put32(i->bytes+28,mask);}
bool s849_image_reset(struct s849_image *i,uint32_t mask){
 if(!region(i,sizeof *i,_Alignof(struct s849_image))||!mask_ok(mask))return false;
 clean_image(i,mask);return true;
}
static bool bank_ok(const struct s849_bank *b){
 if(!region(b,sizeof *b,_Alignof(struct s849_bank))||!b->admitted||!mask_ok(b->mxcsr_mask)||
    !kr132_shape(&b->dynamic,sizeof(struct s849_slot))||b->active< -1)return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b->smp&&(b->active!=-1||!kr132_enabled(&b->dynamic)))return false;
#endif
 const unsigned cap=s849_capacity(b);const struct s849_slot *slots=s849_slots_const(b);
 if(b->active>=0&&(unsigned)b->active>=cap)return false;
 if(cap&&(!region(slots,(size_t)cap*sizeof *slots,_Alignof(struct s849_slot))||
    (kr132_enabled(&b->dynamic)&&!separate(b,sizeof *b,slots,(size_t)cap*sizeof *slots))))return false;
 for(unsigned i=0;i<cap;i++){
  if(slots[i].live){
   if(!root_ok(slots[i].root)||!slots[i].generation||(kr132_enabled(&b->dynamic)&&slots[i].generation>b->last_generation)||!s849_image_valid(&slots[i].image,b->mxcsr_mask))return false;
   for(unsigned j=0;j<i;j++)if(slots[j].live&&(slots[i].root==slots[j].root||(kr132_enabled(&b->dynamic)&&slots[i].generation==slots[j].generation)))return false;
  }else if(slots[i].root||slots[i].generation)return false;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
  if(!slots[i].live||!b->smp){
   if(slots[i].active_serial||slots[i].last_serial||slots[i].active_cpu)return false;
  }else{
   if((!slots[i].active_serial&&slots[i].active_cpu)||
      (slots[i].active_serial&&slots[i].active_serial!=slots[i].last_serial))return false;
   if(slots[i].active_serial)for(unsigned j=0;j<i;j++)if(slots[j].active_serial&&
      (slots[j].active_cpu==slots[i].active_cpu||slots[j].active_serial==slots[i].active_serial))return false;
  }
#endif
 }
 return b->active<0||slots[b->active].live;
}
bool s849_configure(struct s849_bank *b,struct kr132_allocator a){
 if(!bank_ok(b)||b->active!=-1||b->last_generation||kr132_enabled(&b->dynamic))return false;
 for(unsigned i=0;i<s849_capacity(b);i++)if(s849_slots_const(b)[i].live)return false;
 return kr132_configure(&b->dynamic,a);
}
#if (defined(STYLEOS_TEST_WIDE_FX_864) || defined(STYLEOS_OWNED_SHELL_865))
bool s865_fx_open(struct s849_bank *b,const struct s849_caps *c){
 uint32_t mask;
 if(!region(b,sizeof *b,_Alignof(struct s849_bank))||!region(c,sizeof *c,_Alignof(struct s849_caps))||
    !separate(b,sizeof *b,c,sizeof *c)||b->admitted||!s849_admit(c,&mask))return false;
 zero(b,sizeof *b);b->active=-1;b->mxcsr_mask=mask;b->admitted=true;
 return true;
}
bool s865_fx_bind(struct s849_bank *b,unsigned id,uint64_t root,uint64_t generation){
 if(!bank_ok(b)||b->active!=-1||!root_ok(root)||!generation||generation<=b->last_generation)return false;
 unsigned cap=s849_capacity(b);const struct s849_slot *slots=s849_slots_const(b);
 if(id>cap||(id<cap&&slots[id].live)||(id==cap&&!kr132_enabled(&b->dynamic)))return false;
 for(unsigned i=0;i<cap;i++)if(slots[i].live&&(slots[i].root==root||slots[i].generation==generation))return false;
 /* The native allocator assigns the first vacant slot. Grow only at the
  * end, never allocate an arbitrarily distant sparse index on request. */
 if(id==cap&&!kr132_grow(&b->dynamic,sizeof(struct s849_slot)))return false;
 struct s849_slot *slot=&s849_slots(b)[id];
 clean_image(&slot->image,b->mxcsr_mask);
 slot->root=root;slot->generation=generation;slot->live=true;
 b->last_generation=generation;return true;
}
bool s849_init_set(struct s849_bank *b,const struct s849_caps *c,
 const uint64_t roots[S849_SLOT_COUNT],const uint64_t generations[S849_SLOT_COUNT]){
 uint32_t mask;
 const size_t n=S849_SLOT_COUNT*sizeof(uint64_t);
 if(!region(b,sizeof *b,_Alignof(struct s849_bank))||!region(c,sizeof *c,_Alignof(struct s849_caps))||
    !region(roots,n,_Alignof(uint64_t))||!region(generations,n,_Alignof(uint64_t))||
    !separate(b,sizeof *b,c,sizeof *c)||!separate(b,sizeof *b,roots,n)||
    !separate(b,sizeof *b,generations,n)||!separate(roots,n,generations,n)||
    !separate(c,sizeof *c,roots,n)||!separate(c,sizeof *c,generations,n)||
    b->admitted||sizeof b->slot/sizeof b->slot[0]!=S849_SLOT_COUNT||!s849_admit(c,&mask))return false;
 for(unsigned i=0;i<S849_SLOT_COUNT;i++){
  if(!root_ok(roots[i])||!generations[i])return false;
  for(unsigned j=0;j<i;j++)if(roots[i]==roots[j]||generations[i]==generations[j])return false;
 }
 zero(b,sizeof *b);b->active=-1;b->mxcsr_mask=mask;
 for(unsigned i=0;i<S849_SLOT_COUNT;i++){
  clean_image(&b->slot[i].image,mask);b->slot[i].root=roots[i];
  b->slot[i].generation=generations[i];b->slot[i].live=true;
  if(generations[i]>b->last_generation)b->last_generation=generations[i];
 }
 b->admitted=true;return true;
}
#else
bool s849_init(struct s849_bank *b,const struct s849_caps *c,uint64_t a,uint64_t z){
 uint32_t mask;if(!region(b,sizeof *b,_Alignof(struct s849_bank))||!region(c,sizeof *c,_Alignof(struct s849_caps))||!separate(b,sizeof *b,c,sizeof *c)||!root_ok(a)||!root_ok(z)||a==z||!s849_admit(c,&mask))return false;
 /* Caller owns a fresh, inactive object. Refuse reinitialization of live bank. */
 if(b->admitted)return false;
 zero(b,sizeof *b);b->active=-1;b->mxcsr_mask=mask;b->slot[0].root=a;b->slot[1].root=z;
 for(unsigned i=0;i<2;i++){clean_image(&b->slot[i].image,mask);b->slot[i].generation=1;b->slot[i].live=true;}b->admitted=true;return true;
}
#endif
static bool match(const struct s849_bank *b,unsigned id,uint64_t root,uint64_t gen){
 if(!bank_ok(b)||id>=s849_capacity(b))return false;
 const struct s849_slot *s=&s849_slots_const(b)[id];return s->live&&s->root==root&&s->generation==gen;
}
bool s849_dispatch(struct s849_bank *b,unsigned id,uint64_t root,uint64_t gen,struct s849_image *out){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b&&b->smp)return false;
#endif
 if(!match(b,id,root,gen)||b->active!=-1||!region(out,sizeof *out,_Alignof(struct s849_image))||!separate(b,sizeof *b,out,sizeof *out)||!kr132_separate(&b->dynamic,sizeof(struct s849_slot),out,sizeof *out))return false;
 *out=s849_slots_const(b)[id].image;b->active=(int)id;return true;
}
bool s849_suspend(struct s849_bank *b,unsigned id,uint64_t root,uint64_t gen,const struct s849_image *in){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b&&b->smp)return false;
#endif
 if(!match(b,id,root,gen)||b->active!=(int)id||!s849_image_valid(in,b->mxcsr_mask)||!separate(b,sizeof *b,in,sizeof *in)||!kr132_separate(&b->dynamic,sizeof(struct s849_slot),in,sizeof *in))return false;
 s849_slots(b)[id].image=*in;b->active=-1;return true;
}
bool s849_retire(struct s849_bank *b,unsigned id,uint64_t root,uint64_t gen){
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(b&&b->smp)return false;
#endif
 if(!match(b,id,root,gen)||b->active!=-1)return false;
 zero(&s849_slots(b)[id],sizeof(struct s849_slot));kr132_reclaim(&b->dynamic,sizeof(struct s849_slot));return true;
}

#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* The external gate serializes bank and scheduler transactions. The roster
 * and dispatcher are pinned for the binding lifetime, never user pointers. */
static bool smp_fx_ready(const struct s849_bank *b){
 return bank_ok(b)&&b->smp&&b->smp->lanes&&b->smp->lane_count&&
     b->smp->current==-1&&b->smp->lane_count<=SIZE_MAX/sizeof(struct ps_lane);
}
static bool smp_fx_span(const struct s849_bank *b,const void *p,size_t bytes,size_t alignment){
 const struct ps_dispatcher *d=b->smp;
 return region(p,bytes,alignment)&&separate(b,sizeof *b,p,bytes)&&
  separate(d,sizeof *d,p,bytes)&&separate(d->lanes,d->lane_count*sizeof(struct ps_lane),p,bytes)&&
  d->registry&&separate(d->registry,sizeof *d->registry,p,bytes)&&
  kr132_separate(&d->registry->dynamic_processes,sizeof(struct pr_entry),p,bytes)&&
  kr132_separate(&d->dynamic_slots,sizeof(struct ps_slot),p,bytes)&&
  kr132_separate(&b->dynamic,sizeof(struct s849_slot),p,bytes);
}
bool s849_smp_bind(struct s849_bank *b,struct ps_dispatcher *d){
 if(!bank_ok(b)||b->smp||b->active!=-1||!kr132_enabled(&b->dynamic)||
    !region(d,sizeof *d,_Alignof(struct ps_dispatcher))||!separate(b,sizeof *b,d,sizeof *d)||
    !kr132_separate(&b->dynamic,sizeof(struct s849_slot),d,sizeof *d)||
    !d->lanes||!d->lane_count||d->lane_count>SIZE_MAX/sizeof(struct ps_lane)||d->current!=-1)return false;
 if(!region(d->lanes,d->lane_count*sizeof(struct ps_lane),_Alignof(struct ps_lane))||
    !separate(b,sizeof *b,d->lanes,d->lane_count*sizeof(struct ps_lane))||
    !kr132_separate(&b->dynamic,sizeof(struct s849_slot),d->lanes,d->lane_count*sizeof(struct ps_lane)))return false;
 for(size_t i=0;i<d->lane_count;i++)if(d->lanes[i].active.serial)return false;
 b->smp=d;return true;
}
bool s849_smp_dispatch(struct s849_bank *b,struct ps_ticket t,struct s849_image *out){
 if(!smp_fx_ready(b)||!match(b,t.slot,t.user_root,t.handle)||!ps_smp_ticket_live(b->smp,t)||
    !smp_fx_span(b,out,sizeof *out,_Alignof(struct s849_image)))return false;
 struct s849_slot *s=&s849_slots(b)[t.slot];
 if(s->active_serial||t.serial<=s->last_serial)return false;
 for(unsigned i=0;i<s849_capacity(b);i++)if(s849_slots_const(b)[i].active_serial&&
    s849_slots_const(b)[i].active_cpu==t.cpu_id)return false;
 *out=s->image;s->active_serial=s->last_serial=t.serial;s->active_cpu=t.cpu_id;return true;
}
bool s849_smp_suspend(struct s849_bank *b,struct ps_ticket t,const struct s849_image *in){
 if(!smp_fx_ready(b)||!match(b,t.slot,t.user_root,t.handle)||!ps_smp_ticket_live(b->smp,t)||
    !smp_fx_span(b,in,sizeof *in,_Alignof(struct s849_image))||!s849_image_valid(in,b->mxcsr_mask))return false;
 struct s849_slot *s=&s849_slots(b)[t.slot];
 if(s->active_serial!=t.serial||s->active_cpu!=t.cpu_id)return false;
 s->image=*in;s->active_serial=0;s->active_cpu=0;return true;
}
bool s849_smp_retire(struct s849_bank *b,unsigned id,uint64_t root,uint64_t gen){
 if(!smp_fx_ready(b)||!match(b,id,root,gen)||s849_slots_const(b)[id].active_serial)return false;
 const struct ps_dispatcher *d=b->smp;
 for(size_t i=0;i<d->lane_count;i++)if(d->lanes[i].active.serial&&
    (d->lanes[i].active.slot==id||d->lanes[i].active.user_root==root))return false;
 const struct ps_slot *s=ps_slot_const(d,id);
 if(s->pid){
  struct pr_entry p;
  if(s->handle!=gen||s->user_root!=root||!pr_copy(d->registry,s->pid,&p)||
     p.scheduler_handle!=gen||p.page_root!=root||(p.state!=PR_EXITED&&p.state!=PR_FAULTED))return false;
 }
 zero(&s849_slots(b)[id],sizeof(struct s849_slot));kr132_reclaim(&b->dynamic,sizeof(struct s849_slot));return true;
}
bool s849_smp_unbind(struct s849_bank *b){
 if(!smp_fx_ready(b))return false;
 for(unsigned i=0;i<s849_capacity(b);i++)if(s849_slots_const(b)[i].live)return false;
 b->smp=0;return true;
}
bool s849_smp_wave_unbind(struct s849_bank *b){
 if(!smp_fx_ready(b)||!b->smp->wave)return false;
 for(size_t i=0;i<b->smp->lane_count;i++)if(b->smp->lanes[i].active.serial)return false;
 for(unsigned i=0;i<s849_capacity(b);i++)if(s849_slots_const(b)[i].active_serial||s849_slots_const(b)[i].active_cpu)return false;
 for(unsigned i=0;i<s849_capacity(b);i++)s849_slots(b)[i].last_serial=0;
 b->smp=0;return true;
}

#endif
