/* Native SMP on the installed path: one BSP supervisor, concurrent user
 * execution on independently owned roots. All APs join before registry/FP
 * commit or any broker runs. No firmware, device, logging or allocator
 * operation on APs; the ordinary one-CPU path remains unchanged. */
struct wave132_job {
 struct ps_ticket t; unsigned dispatch; size_t lane;
 uint32_t hardware_cpu;uint64_t tid;bool sibling;
 struct up_context ctx; struct s846_extent extent;
 struct s849_image fp;
 struct s847_raw frame;
 uint64_t frame_va,cr2,flags,before,resident,begin,end;
 uint32_t mask;
 enum rt865_frame_kind kind;
 struct ap132_work_ticket mail;
};
static struct ps_lane *wave_lanes132;
static struct wave132_job *wave_jobs132;
static size_t wave_cpus132;
static uint16_t wave_kernel_ss132;
static _Alignas(16) struct gate848 wave_drain_idt132[256];
static _Atomic unsigned wave_ready132,wave_go132;
static bool wave_open132(void){
 size_t n=s132_pool_cpu_count();if(n<=1)return n==1;
 if(n>SIZE_MAX/sizeof(struct ps_lane)||n>SIZE_MAX/sizeof(struct wave132_job))return false;
 size_t a=n*sizeof(struct ps_lane),b=n*sizeof(struct wave132_job);
 if(a>SIZE_MAX-15)return false;
 a=(a+15)&~(size_t)15;
 if(b>SIZE_MAX-a)return false;
 void *p=s132_pool_wave_allocate(a+b);if(!p)return false;
 wave_lanes132=p;wave_jobs132=(void *)((uint8_t*)p+a);wave_cpus132=n;
 for(size_t i=0;i<n;i++)if(!s132_pool_cpu_id(i,&wave_lanes132[i].cpu_id))return false;
 for(size_t i=0;i<256;i++)wave_drain_idt132[i]=idt848[i];
 uint64_t h=(uintptr_t)s132_cpu_drain_entry;
 wave_drain_idt132[V]=(struct gate848){(uint16_t)h,native_original.cs,0,0x8e,(uint16_t)(h>>16),(uint32_t)(h>>32),0};
 return true;
}
static bool timer_idle132(void){return rd848(0x320)==(BIT|V)&&!rd848(0x380)&&!rd848(0x390)&&!pending848(0x100)&&!pending848(0x200)&&!rd848(0x80);}
/* GS still names this exact CPU record. The real local APIC timer is
 * stopped and any pending vector is delivered on a separate immutable IDT.
 * Nothing in this routine references the global serialized trap receipt. */
static bool wave_timer_return132(struct s132_cpu_entry *e){
 if(root848()!=e->safe_root||(flags848()&0x200)||rd848(0x320)!=V||rd848(0x380)!=COUNT)return false;
 if(e->frame.vector==V){
  if(rd848(0x390)||rd848(0x120)!=BIT||!timer_only865(0x100)||pending848(0x200))return false;
  wr848(0x320,BIT|V);wr848(0x380,0);wr848(0xb0,0);
 }else{
  if(pending848(0x100)||!timer_only865(0x200)||rd848(0x390)>COUNT)return false;
  wr848(0x320,BIT|V);wr848(0x380,0);
  if(rd848(0x390)||rd848(0x380)||pending848(0x100)||!timer_only865(0x200))return false;
  if(rd848(0x220)&BIT){
   struct desc848 d={sizeof wave_drain_idt132-1,(uintptr_t)wave_drain_idt132};
   e->drain_lapic=lapic848;
   __asm__ volatile("lidt %0"::"m"(d):"memory");
   for(unsigned attempt=0;attempt<256&&!e->drain_seen;attempt++)s132_cpu_drain_wait();
   __asm__ volatile("lidt %0"::"m"(native_d):"memory");
   if(e->drain_seen!=1)return false;
  }
 }
 return timer_idle132();
}
static void wave_run132(size_t lane,void *opaque){
 struct wave132_job *j=opaque;uint32_t cpu;
 if(!j||lane!=j->lane||!s132_pool_cpu_id(lane,&cpu)||j->hardware_cpu!=cpu||root848()!=bank862.safe||(flags848()&0x200))fail848("132-wave-origin");
 if(lane){
  /* Native kernel stack/data selector is identical to the BSP's admitted GDT. */
  struct ap_slice132 ap={&j->ctx,&native_g,&native_d,j->t.user_root,bank862.safe,native_original.cr0,native_original.cr4,native_original.cs,wave_kernel_ss132,native_original.tr};
  prepare_ap132(lane,&ap);
 }else __asm__ volatile("lgdt %0;lidt %1"::"m"(native_g),"m"(native_d):"memory");
 struct s132_cpu_entry *e=lane?(void *)(uintptr_t)s132_ap_entry_address(lane):&bsp_entry132;
 if(!e||e->self||e->saved_sp||e->receipt||!timer_idle132())fail848("132-wave-entry-busy");
 *e=(struct s132_cpu_entry){.self=(uintptr_t)e,.safe_root=bank862.safe,.child_root=j->t.user_root,.ist_base=s132_ist_base(lane),.context=j->ctx,.user_fp=j->fp};
 const uint64_t old_gs=entry_msr132(0xc0000101u),old_kernel_gs=entry_msr132(0xc0000102u);
 entry_write_msr132(0xc0000101u,(uintptr_t)e);entry_write_msr132(0xc0000102u,0);
 if(lane)atomic_fetch_add_explicit(&wave_ready132,1,memory_order_release);
 while(!atomic_load_explicit(&wave_go132,memory_order_acquire))__asm__ volatile("pause");
 wr848(0x320,V);wr848(0x380,COUNT);
 s132_cpu_enter(e);
 if(entry_msr132(0xc0000101u)!=(uintptr_t)e||root848()!=e->safe_root||(flags848()&0x200)||e->self!=(uintptr_t)e||e->safe_root!=bank862.safe||e->child_root!=j->t.user_root||e->saved_sp||e->receipt!=1||e->observed_root!=j->t.user_root||e->ist_base!=s132_ist_base(lane)||!e->enter_tsc||e->return_tsc<=e->enter_tsc)fail848("132-wave-return");
 j->kind=s132_classify_cpu_frame(&e->frame,e->frame_va,e->cr2,e->observed_root,e->safe_root,bank862.cs,bank862.ss,e->frame.vector==V,j->extent,lane);
 if(j->kind==RT865_INVALID||!wave_timer_return132(e))fail848("132-wave-timer-frame");
 struct s849_image check;
 __asm__ volatile("fxsave64 %0":"=m"(check)::"memory");
 if(!s849_arch_equal(&check,&e->kernel_fp,j->mask))fail848("132-wave-kernel-fp");
 entry_write_msr132(0xc0000101u,old_gs);entry_write_msr132(0xc0000102u,old_kernel_gs);
 if(entry_msr132(0xc0000101u)!=old_gs||entry_msr132(0xc0000102u)!=old_kernel_gs)fail848("132-wave-gs");
 j->frame=e->frame;j->frame_va=e->frame_va;j->cr2=e->cr2;j->fp=e->user_fp;j->begin=e->enter_tsc;j->end=e->return_tsc;
 if(!lane)__asm__ volatile("lidt %0;lgdt %1"::"m"(native_i0),"m"(native_g0):"memory");
 j->flags=flags848();
 volatile uint8_t *wipe=(void *)e;for(size_t i=0;i<sizeof *e;i++)wipe[i]=0;
}
static bool wave_poll132(bool (*audit)(void *),bool (*retire)(void *,unsigned,uint64_t,uint64_t),void *opaque){
 if(wave_cpus132<2)return false;
 struct ps_dispatcher *d=&runtime860->dispatcher;
 unsigned ready=0;
 for(unsigned i=0;i<ps_capacity(d);i++){
  const struct ps_slot *s=ps_slot_const(d,i);if(!s->pid)continue;
  S865_PROCESS_READ(p,d->registry,s->pid);if(!p)fail848("132-wave-owner");
  if(p->state==PR_READY){
   if(++ready==2)break;
   struct th132_owner o={s->pid,s->user_root,s->handle};
   for(unsigned k=0;k<threads132.records.capacity;k++){
    const struct th132_record *r=&th132_rows(&threads132)[k];
    if(th132_same(r->owner,o)&&!r->active&&!r->done&&!r->wait.kind){++ready;break;}
   }
   if(ready>=2)break;
  }
 }
 if(ready<2)return false; /* ordinary single-runnable path still migrates across CPUs */
 if(!s132_ap_wave_idle()||!audit(opaque)||rt132_smp_wave_bind(&bank862,runtime860,wave_lanes132,wave_cpus132)!=PS_OK||!s132_fx_wave_bind(d))fail848("132-wave-bind");
 size_t n=0,ap_count=0;const size_t first=d->dispatches%wave_cpus132;
 const uint32_t mask=s132_fx_wave_mask();if(!mask)fail848("132-wave-mask");
 for(size_t k=0;k<wave_cpus132;k++){
  struct wave132_job *j=&wave_jobs132[k];*j=(struct wave132_job){0};
  j->lane=(first+k)%wave_cpus132;j->hardware_cpu=wave_lanes132[j->lane].cpu_id;
  enum ps_status rc=rt132_smp_next(&bank862,runtime860,wave_lanes132[j->lane].cpu_id,&j->t,&j->ctx);
  if(rc==PS_EMPTY)break;
  if(rc!=PS_OK||!s132_fx_wave_dispatch(j->t,&j->fp))fail848("132-wave-select");
  j->dispatch=d->dispatches;j->mask=mask;j->extent=rt862_exec_extent(&bank862,j->t.slot);
  S865_PROCESS_READ(p,d->registry,j->t.pid);
  if(!p||p->state!=PR_RUNNING||p->scheduler_handle!=j->t.handle||p->page_root!=j->t.user_root)fail848("132-wave-selected-owner");
  j->before=p->cpu_ticks;j->resident=p->resident_bytes;
  const struct th132_record *r=th132_active(&threads132,(struct th132_owner){j->t.pid,j->t.user_root,j->t.handle});
  if(r){if(r->done||r->wait.kind)fail848("132-wave-thread-carrier");j->tid=r->id;}
  ++n;
  if(j->lane)++ap_count;
 }
 /* First choose different processes, then fill unused lanes with distinct
  * siblings. The carrier ticket pins the shared root until all jobs join;
  * additional jobs have their own lane and exact thread ID, not forged
  * scheduler tickets or independent root ownership. */
 const size_t primary=n;
 for(size_t i=0;i<primary&&n<wave_cpus132;i++){
  const struct wave132_job *carrier=&wave_jobs132[i];
  struct th132_owner o={carrier->t.pid,carrier->t.user_root,carrier->t.handle};
  if(!th132_active(&threads132,o))continue;
  for(unsigned k=0;k<threads132.records.capacity&&n<wave_cpus132;k++){
   const struct th132_record *r=&th132_rows(&threads132)[k];
   if(!th132_same(r->owner,o)||r->active||r->done||r->wait.kind)continue;
   struct s846_extent actual=th132_extent(r,rt862_extent(&bank862,carrier->t.slot));
   if(!s846_extent_valid(actual)||!s849_image_valid(&r->fp,mask)||r->ctx.cs!=bank862.cs||r->ctx.ss!=bank862.ss||
      r->ctx.pc<s846_code(carrier->extent)||r->ctx.pc>=s846_code(carrier->extent)+carrier->extent.code*S846_PAGE||
      r->ctx.sp<=s846_stack(actual)||r->ctx.sp>s846_stack(actual)+actual.stack*S846_PAGE||
      !(r->ctx.status&2)||(r->ctx.status&~UINT64_C(0x8d7)))fail848("132-wave-thread-context");
   struct wave132_job *j=&wave_jobs132[n];*j=(struct wave132_job){0};
   j->t=carrier->t;j->dispatch=carrier->dispatch;j->lane=(first+n)%wave_cpus132;
   j->hardware_cpu=wave_lanes132[j->lane].cpu_id;j->sibling=true;j->tid=r->id;
   j->ctx=r->ctx;j->ctx.status|=0x200;j->fp=r->fp;j->extent=actual;j->mask=mask;
   if(j->lane)++ap_count;++n;
  }
 }
 if(n<2||!primary)fail848("132-wave-count");
 __asm__ volatile("mov %%ss,%0":"=r"(wave_kernel_ss132));
 atomic_store_explicit(&wave_ready132,0,memory_order_relaxed);atomic_store_explicit(&wave_go132,0,memory_order_relaxed);
 struct wave132_job *bsp=0;
 for(size_t i=0;i<n;i++){
  struct wave132_job *j=&wave_jobs132[i];
  if(j->lane){if(!s132_ap_submit(j->lane,wave_run132,j,&j->mail))fail848("132-wave-submit");}
  else bsp=j;
 }
 if(!s132_ap_wait_ready(&wave_ready132,(unsigned)ap_count))fail848("132-wave-ready-timeout");
 atomic_store_explicit(&wave_go132,1,memory_order_release);
 if(bsp)wave_run132(0,bsp);
 for(size_t i=0;i<n;i++)if(wave_jobs132[i].lane&&!s132_ap_join(wave_jobs132[i].mail))fail848("132-wave-join");
 if(!s132_ap_wave_idle()||!timer_idle132()||!audit(opaque))fail848("132-wave-quiescence");
 /* No live CPU can access a user root now. Commit all exact FP and integer
  * receipts, then unbind before calling the existing serialized brokers. */
 for(size_t i=primary;i<n;i++){
  struct wave132_job *j=&wave_jobs132[i];
  struct th132_record *r=th132_find(&threads132,(struct th132_owner){j->t.pid,j->t.user_root,j->t.handle},j->tid);
  if(!ps_smp_ticket_live(d,j->t)||!r||r->active||r->done||r->wait.kind||!s849_image_valid(&j->fp,mask))fail848("132-wave-sibling-receipt");
 }
 for(size_t i=0;i<primary;i++){
  struct wave132_job *j=&wave_jobs132[i];
  if(!ps_smp_ticket_live(d,j->t)||!s132_fx_wave_suspend(j->t,&j->fp))fail848("132-wave-fp-commit");
  uint64_t result=UC772_BAD,value=j->frame.gpr[3];
  if(j->kind==RT865_SYSCALL){
   if(j->frame.gpr[0]==S847_CALL_YIELD)result=0;
   else if(j->frame.gpr[0]==S847_CALL_RANGE){size_t off=0;result=uc772_plan(j->t.user_root,j->t.user_root,s846_data(j->extent),j->frame.gpr[1],j->frame.gpr[2],&off);}
  }
  if(rt132_smp_return(&bank862,runtime860,j->t.cpu_id,j->t,bank862.safe,j->flags,&j->frame,j->frame_va,j->cr2,j->frame.vector==V,RT865_WAIT_NONE,0,result,value)!=PS_OK)fail848("132-wave-context-commit");
 }
 if(!s132_fx_wave_unbind()||ps_smp_unbind(d)!=PS_OK||!audit(opaque))fail848("132-wave-unbind");
 if(primary>1){arch_puts("STYLEOS PM132 NATIVE WAVE");fld848("count",primary);fld848("first",wave_jobs132[0].dispatch);arch_putc('\n');}
 for(size_t i=0;i<primary;i++){
  struct wave132_job *j=&wave_jobs132[i];
  if(primary>1){arch_puts("STYLEOS PM132 WAVE RETURN");fld848("lane",j->lane);fld848("pid",j->t.pid);fld848("dispatch",j->dispatch);fld848("vector",j->frame.vector);fld848("begin",j->begin);fld848("end",j->end);arch_putc('\n');}
  if(j->lane){arch_puts("STYLEOS PM132 AP NATIVE RETURN");fld848("lane",j->lane);fld848("pid",j->t.pid);fld848("dispatch",j->dispatch);fld848("vector",j->frame.vector);fld848("frame",j->frame_va);arch_putc('\n');}
  if(j->dispatch==1){arch_puts("STYLEOS PM132 CPU-LOCAL ENTRY SAFE RETURN\nSTYLEOS PM132 SAFE RETURN OWNER VERIFIED\nSTYLEOS PM132 FX SAFE COMMIT VERIFIED\n");}
  const struct rt862_selection ticket={j->t.slot,j->dispatch,j->t.pid,j->t.handle,j->t.user_root,bank862.safe};
  enum pr_state state=j->kind==RT865_USER_FAULT?PR_FAULTED:j->kind==RT865_TERMINAL?(j->frame.vector==128?PR_EXITED:PR_FAULTED):PR_READY;
  S865_PROCESS_READ(before,d->registry,ticket.pid);
  if(!before||before->scheduler_handle!=ticket.handle||before->page_root!=ticket.child_root||before->state!=state||before->cpu_ticks!=j->before+(j->kind==RT865_TICK)||before->resident_bytes!=j->resident)fail848("132-wave-broker-owner");
  size_t siblings=0;uint64_t extra_ticks=0;
  for(size_t k=primary;k<n;k++)if(wave_jobs132[k].t.pid==j->t.pid)++siblings;
  if(siblings){
   arch_puts("STYLEOS PM132 THREAD WAVE");fld848("pid",j->t.pid);fld848("dispatch",j->dispatch);fld848("count",siblings+1);arch_putc('\n');
   for(size_t k=0;k<n;k++)if(wave_jobs132[k].t.pid==j->t.pid){
    const struct wave132_job *w=&wave_jobs132[k];arch_puts("STYLEOS PM132 THREAD RETURN");fld848("lane",w->lane);fld848("tid",w->tid);fld848("vector",w->frame.vector);fld848("begin",w->begin);fld848("end",w->end);arch_putc('\n');
   }
  }
  /* A fatal event in any sibling is process-wide. Do not execute pending
   * broker requests from a dying address space. All APs are already idle. */
  if(state==PR_READY)for(size_t k=primary;k<n;k++){
   struct wave132_job *w=&wave_jobs132[k];if(w->t.pid!=j->t.pid)continue;
   if(w->kind==RT865_TERMINAL||w->kind==RT865_USER_FAULT){
    if(rt132_bank_thread_terminal_extent(&bank862,runtime860,bank862.safe,ticket.slot,ticket.pid,ticket.handle,ticket.child_root,&w->frame,w->frame_va,w->cr2,w->lane,w->extent)!=PS_OK)fail848("132-wave-sibling-terminal");
    state=w->kind==RT865_TERMINAL&&w->frame.vector==128?PR_EXITED:PR_FAULTED;break;
   }
  }
  if(state==PR_READY){
   thread_batch132=siblings!=0;
   pending860=j->frame;frame860=j->frame_va;cr2862=j->cr2;receipt860=true;
   state=commit_brokers865(&ticket,j->kind,state);
   receipt860=false;frame860=0;cr2862=0;
   if(siblings){
    if(state!=PR_READY)fail848("132-wave-thread-batch-state");
    for(size_t k=primary;k<n;k++){
     struct wave132_job *w=&wave_jobs132[k];if(w->t.pid!=j->t.pid)continue;
     struct up_context *ctx=&rt862_records(&bank862)[ticket.slot].context;
     if(!s132_fx_thread_select(&threads132,thread_owner132(&ticket),ticket.slot,w->tid,ctx,&w->fp))fail848("132-wave-thread-select");
     *ctx=(struct up_context){.pc=w->frame.rip,.sp=w->frame.rsp,.status=w->frame.rflags&~UINT64_C(0x200),.cs=w->frame.cs,.ss=w->frame.ss};
     for(unsigned z=0;z<15;z++)ctx->gpr[z]=w->frame.gpr[z];
     thread_apply_extent132(&ticket);
     if(w->kind==RT865_SYSCALL){
      uint64_t result=UC772_BAD;
      if(w->frame.gpr[0]==S847_CALL_YIELD)result=0;
      else if(w->frame.gpr[0]==S847_CALL_RANGE){size_t off=0;result=uc772_plan(ticket.child_root,ticket.child_root,s846_data(w->extent),w->frame.gpr[1],w->frame.gpr[2],&off);}
      ctx->gpr[0]=result;
     }
     if(w->kind==RT865_TICK)++extra_ticks;
     pending860=w->frame;frame860=w->frame_va;cr2862=w->cr2;receipt860=true;
     if(commit_brokers865(&ticket,w->kind,PR_READY)!=PR_READY)fail848("132-wave-thread-broker");
     receipt860=false;frame860=0;cr2862=0;
    }
    if(extra_ticks&&pr_account(d->registry,ticket.pid,ticket.handle,extra_ticks,s865_vm_resident(ticket.slot,ticket.child_root,ticket.handle))!=PR_OK)fail848("132-wave-thread-account");
    thread_batch132=false;state=thread_turn132(&ticket);
   }
  }
  volatile uint8_t *wipe=(void *)&pending860;for(size_t z=0;z<sizeof pending860;z++)wipe[z]=0;
  S865_PROCESS_READ(after,d->registry,ticket.pid);
  if(!after||after->state!=state||after->cpu_ticks!=j->before+(j->kind==RT865_TICK)+extra_ticks||after->resident_bytes!=s865_vm_resident(ticket.slot,ticket.child_root,ticket.handle))fail848("132-wave-broker-state");
  if(state==PR_EXITED||state==PR_FAULTED){
   (void)usr_reconcile((struct usr_runtime *)usr_global());(void)nwc_reconcile((struct nwc_service *)nwc_global());native_drop_reconcile();
#ifdef STYLEOS_LIVE_VOLUME_39
   s88_native_file_reconcile();
#endif
   retire865_identity(&ticket,audit,retire,opaque);
  }
  volatile uint8_t *clean=(void *)j;for(size_t z=0;z<sizeof *j;z++)clean[z]=0;
 }
 for(size_t i=primary;i<n;i++){volatile uint8_t *clean=(void *)&wave_jobs132[i];for(size_t z=0;z<sizeof wave_jobs132[i];z++)clean[z]=0;}
 if(!s865_executor_idle()||!audit(opaque))fail848("132-wave-poll-return");
 return true;
}
