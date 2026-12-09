/* Common context bank, serialized supervisor transactions, concurrent CPL3.
 * The scheduler lock alone does not protect this bank or the brokers. */
static bool smp_bank_shape(const struct rt862_bank *b,const struct dpr_service *d){
 if(!layout(b,d,0,0,1,0,0,1)||!kr132_enabled(&b->dynamic_slots)||!kr132_enabled(&d->dispatcher.dynamic_slots)||
    b->safe!=d->dispatcher.safe_root||d->dispatcher.current!=-1||!d->dispatcher.lanes||!d->dispatcher.lane_count)return false;
 return root(b->safe);
}
static bool smp_bank_span(const struct rt862_bank *b,const struct dpr_service *d,const void *p,size_t n,size_t a){
 return layout(b,d,p,n,a,0,0,1)&&d->dispatcher.lane_count<=SIZE_MAX/sizeof(struct ps_lane)&&
 apart(p,n,d->dispatcher.lanes,d->dispatcher.lane_count*sizeof(struct ps_lane));
}
static struct rt862_bank_slot *smp_bank_owner(struct rt862_bank *b,struct dpr_service *d,struct ps_ticket t,enum pr_state state){
 if(!smp_bank_shape(b,d)||!t.serial||t.slot>=rt862_capacity(b)||t.slot>=ps_capacity(&d->dispatcher))return 0;
 struct rt862_bank_slot *c=&rt862_records(b)[t.slot];const struct ps_slot *s=ps_slot_const(&d->dispatcher,t.slot);struct pr_entry p;
 if(!t.pid||c->pid!=t.pid||c->handle!=t.handle||c->root!=t.user_root||s->pid!=t.pid||s->handle!=t.handle||s->user_root!=t.user_root||
    !pr_copy(d->dispatcher.registry,t.pid,&p)||p.state!=state||p.type!=PR_NATIVE_USER||p.scheduler_handle!=t.handle||p.page_root!=t.user_root)return 0;
 if(state==PR_WAITING){if(s->wait_serial!=t.serial||s->wait_cpu!=t.cpu_id||!c->wait.kind||!wait_token_valid(c->wait.kind,c->wait.token))return 0;}
 else if(s->wait_serial||s->wait_cpu||c->wait.kind||c->wait.token)return 0;
 return c;
}
static enum ps_status wave_bind(struct rt862_bank *b,struct dpr_service *d,struct ps_lane *lanes,size_t n,bool wave){
 if(!n||!s132_ist_base(n-1)||n>SIZE_MAX/sizeof *lanes||!layout(b,d,lanes,n*sizeof *lanes,_Alignof(struct ps_lane),0,0,1)||!binding(b,d)||
    !kr132_enabled(&b->dynamic_slots)||d->dispatcher.lanes)return PS_EVIDENCE;
 return wave?ps_smp_wave_bind(&d->dispatcher,lanes,n):ps_smp_bind(&d->dispatcher,lanes,n);
}
enum ps_status rt132_smp_bind(struct rt862_bank *b,struct dpr_service *d,struct ps_lane *lanes,size_t n){return wave_bind(b,d,lanes,n,false);}
enum ps_status rt132_smp_wave_bind(struct rt862_bank *b,struct dpr_service *d,struct ps_lane *lanes,size_t n){return wave_bind(b,d,lanes,n,true);}
enum ps_status rt132_smp_admit_context(struct rt862_bank *b,struct dpr_service *d,uint64_t live,
 unsigned slot,uint64_t handle,uint64_t child,const char *name,struct s846_extent e,const struct up_context *initial,uint32_t *pid){
 if(!smp_bank_shape(b,d)||live!=b->safe||!handle||!root(child)||child==live||!name||
    !smp_bank_span(b,d,pid,sizeof *pid,_Alignof(uint32_t))||
    !smp_bank_span(b,d,initial,sizeof *initial,_Alignof(struct up_context))||
    !apart(pid,sizeof *pid,initial,sizeof *initial)||!slot_admissible(b,d,slot)||
    !zero(rt862_slot_const(b,slot),sizeof(struct rt862_bank_slot))||
    initial->status!=2||!context(b,initial,e))return PS_EVIDENCE;
 /* Both allocator tables can relocate. Copy everything that will survive
  * the transaction before allocating; only stable scalar IDs cross it. */
 char label[PR_LABEL_BYTES]={0};unsigned i=0;
 for(;i<sizeof label&&name[i];i++)label[i]=name[i];
 if(!i||i==sizeof label)return PS_ARGUMENT;
 const struct up_context proposed=*initial;
 bool grew=slot==rt862_capacity(b);
 if(grew&&!kr132_grow(&b->dynamic_slots,sizeof(struct rt862_bank_slot)))return PS_FULL;
 uint32_t assigned=0;
 enum ps_status rc=ps_smp_register_at(&d->dispatcher,slot,handle,child,0,label,&assigned);
 if(rc!=PS_OK){if(grew)kr132_reclaim(&b->dynamic_slots,sizeof(struct rt862_bank_slot));return rc;}
 /* External supervisor gate covers the registry and context publication.
  * No other CPU can select this READY record until the context is saved. */
 rt862_records(b)[slot]=(struct rt862_bank_slot){.pid=assigned,.handle=handle,.root=child,.extent=e,.context=proposed};
 *pid=assigned;return PS_OK;
}
enum ps_status rt132_smp_next(struct rt862_bank *b,struct dpr_service *d,uint32_t cpu,struct ps_ticket *out,struct up_context *ctx){
 if(!smp_bank_shape(b,d)||!smp_bank_span(b,d,out,sizeof *out,_Alignof(struct ps_ticket))||
    !smp_bank_span(b,d,ctx,sizeof *ctx,_Alignof(struct up_context))||!apart(out,sizeof *out,ctx,sizeof *ctx))return PS_EVIDENCE;
 /* Preflight every READY context before any scheduler mutation. */
 for(unsigned i=0;i<ps_capacity(&d->dispatcher);i++){
  const struct ps_slot *s=ps_slot_const(&d->dispatcher,i);if(!s->pid)continue;
  struct pr_entry p;if(!pr_copy(d->dispatcher.registry,s->pid,&p))return PS_EVIDENCE;
  if(p.state!=PR_READY)continue;
  if(i>=rt862_capacity(b))return PS_EVIDENCE;
  const struct rt862_bank_slot *c=rt862_slot_const(b,i);
  if(c->pid!=s->pid||c->handle!=s->handle||c->root!=s->user_root||c->wait.kind||c->wait.token||!context(b,&c->context,rt862_exec_extent(b,i)))return PS_EVIDENCE;
 }
 struct ps_ticket t;enum ps_status rc=ps_smp_next(&d->dispatcher,cpu,&t);if(rc!=PS_OK)return rc;
 *ctx=rt862_slot_const(b,t.slot)->context;ctx->status|=IF;*out=t;return PS_OK;
}
enum ps_status rt132_smp_return(struct rt862_bank *b,struct dpr_service *d,uint32_t cpu,struct ps_ticket t,
 uint64_t safe,uint64_t flags,const struct s847_raw *f,uint64_t va,uint64_t cr2,bool timer,enum rt865_wait_kind wait,uint64_t token,uint64_t result,uint64_t value){
 struct rt862_bank_slot *c=smp_bank_owner(b,d,t,PR_RUNNING);
 if(!c||safe!=b->safe||cpu!=t.cpu_id||!smp_bank_span(b,d,f,sizeof *f,_Alignof(struct s847_raw))||
    (flags&~UINT64_C(0x8d7))||!(flags&2)||!wait_token_valid(wait,token)||timer!=(f->vector==0x50))return PS_EVIDENCE;
 size_t lane=0;
 while(lane<d->dispatcher.lane_count&&d->dispatcher.lanes[lane].cpu_id!=cpu)++lane;
 if(lane==d->dispatcher.lane_count)return PS_EVIDENCE;
 enum rt865_frame_kind kind=s132_classify_cpu_frame(f,va,cr2,t.user_root,safe,b->cs,b->ss,timer,rt862_exec_extent(b,t.slot),lane);
 if(kind==RT865_INVALID||(wait&&kind!=RT865_SYSCALL))return PS_EVIDENCE;
 struct up_context saved={0};
 if(kind==RT865_TICK||kind==RT865_SYSCALL){
  saved=(struct up_context){.pc=f->rip,.sp=f->rsp,.status=f->rflags&~IF,.cs=f->cs,.ss=f->ss};
  for(unsigned i=0;i<15;i++)saved.gpr[i]=f->gpr[i];
  if(!context(b,&saved,rt862_exec_extent(b,t.slot)))return PS_EVIDENCE;
  if(kind==RT865_SYSCALL){saved.gpr[0]=result;saved.gpr[3]=value;}
 }
 enum ps_status rc;
 if(wait)rc=ps_smp_park(&d->dispatcher,cpu,t,t.user_root,safe);
 else if(kind==RT865_TICK)rc=ps_smp_tick(&d->dispatcher,cpu,t,t.user_root,safe);
 else rc=ps_smp_accept(&d->dispatcher,cpu,t,t.user_root,safe,kind==RT865_SYSCALL?PS_YIELD:kind==RT865_TERMINAL&&f->vector==128?PS_EXIT:PS_FAULT);
 if(rc!=PS_OK)return rc;
 c->context=saved;c->wait=(struct rt865_wait){wait,token};
 if(kind==RT865_TERMINAL||kind==RT865_USER_FAULT)ws_reap_dead_owners(d->windows,d->dispatcher.registry);
 return PS_OK;
}
enum ps_status rt132_smp_wake(struct rt862_bank *b,struct dpr_service *d,struct ps_ticket t,enum rt865_wait_kind kind,uint64_t token,uint64_t result,uint64_t value,bool stop){
 struct rt862_bank_slot *c=smp_bank_owner(b,d,t,PR_WAITING);
 if(!c||!kind||c->wait.kind!=(uint64_t)kind||c->wait.token!=token)return PS_EVIDENCE;
 enum ps_status rc=stop?ps_smp_stop_waiting(&d->dispatcher,t):ps_smp_wake(&d->dispatcher,t);if(rc!=PS_OK)return rc;
 c->wait=(struct rt865_wait){0};
 if(stop){c->context=(struct up_context){0};ws_reap_dead_owners(d->windows,d->dispatcher.registry);}
 else{c->context.gpr[0]=result;c->context.gpr[3]=value;}
 return PS_OK;
}
enum ps_status rt132_smp_release(struct rt862_bank *b,struct dpr_service *d,struct ps_ticket t){
 struct rt862_bank_slot *c=smp_bank_owner(b,d,t,PR_EXITED);if(!c)c=smp_bank_owner(b,d,t,PR_FAULTED);
 if(!c||!zero(&c->context,sizeof c->context))return PS_EVIDENCE;
 for(unsigned i=0;i<ws_capacity(d->windows);i++)if(ws_records_const(d->windows)[i].id&&ws_records_const(d->windows)[i].owner_pid==t.pid)return PS_STATE;
 enum ps_status rc=ps_smp_reap_root(&d->dispatcher,(struct ps_admitted){t.slot,t.pid},t.handle,t.user_root);if(rc!=PS_OK)return rc;
 kr132_zero(c,sizeof *c);kr132_reclaim(&b->dynamic_slots,sizeof *c);return PS_OK;
}
