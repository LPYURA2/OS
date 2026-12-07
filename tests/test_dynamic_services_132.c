#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/physical_memory_132.h>
#include <styleos/native_runtime_865.h>
#include <styleos/native_window_channel.h>
#include <styleos/process_api.h>
#include <styleos/native_desktop_bridge.h>
#include <styleos/explorer_queue_112.h>
#define N 65u
#define P 4096u
static void *alloc(void *p,size_t n){return pm132_table_allocate(p,n);}
static void release(void *p,void *v,size_t n){assert(pm132_table_release(p,v,n));}
static bool resize(void *p,void *v,size_t old,size_t n){return pm132_table_resize(p,v,old,n);}
static struct kr132_allocator allocator(struct pm132_table_store *s){return (struct kr132_allocator){s,alloc,release,resize};}
static void verify(struct pm132 *pool,struct pm132_table_store store[6],struct kr132_table *tables[6],const size_t widths[6]){
 struct pm132_table_binding b[6];
 for(unsigned i=0;i<6;i++){
  assert(kr132_shape(tables[i],widths[i]));
  b[i]=(struct pm132_table_binding){&store[i],tables[i]->data,tables[i]->capacity*widths[i]};
 }
 assert(pm132_tables_match(pool,b,6));
 struct pm132_table_binding saved=b[0];b[0].bytes++;
 assert(!pm132_tables_match(pool,b,6));b[0]=saved;
 saved=b[1];b[1]=b[0];assert(!pm132_tables_match(pool,b,6));b[1]=saved;
}
int main(void){
 /* One shared physical ledger; independently owned metadata, no fixed number
  * of entries. Physical addresses and dispatch are host fixtures only. */
 const size_t pages=1800,bytes=pages*P;
 unsigned char *mem=aligned_alloc(P,bytes);struct pm132_page *ledger=calloc(pages,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={UINT64_C(0x100000000),pages,mem,ledger,pages*sizeof *ledger};
 struct pm132 pool={0};struct pm132_table_store store[6]={0};
 assert(pm132_init(&pool,&region,1));
 struct pr_table p;struct ws_service w;struct usr_runtime u={0};struct nwc_service n={0};
 pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK&&nwc_start(&n,&p,&u,&w)==NWC_OK);
 struct kr132_table parks={0};
 struct kr132_table *tables[]={&p.dynamic_processes,&w.dynamic_windows,&u.dynamic_owners,&n.dynamic_ports,&parks,&n.dynamic_input};
 const size_t widths[]={sizeof(struct pr_entry),sizeof(struct ws_window),sizeof(struct usr_owner),sizeof(struct nwc_port),sizeof(struct ex132_park),sizeof(struct nwc_pending)};
 for(unsigned i=0;i<6;i++)assert(pm132_table_start_shared(&store[i],&pool,0x500+i)&&kr132_configure(tables[i],allocator(&store[i])));
 verify(&pool,store,tables,widths);
 /* Same typed backing and allocator as installed parked Explorer metadata.
  * Exercise stable indices, growth and reclamation independently of mounts. */
 for(unsigned i=0;i<N;i++){
  if(i==parks.capacity)assert(kr132_grow(&parks,sizeof(struct ex132_park)));
  struct ex132_park *p=parks.data;
  p[i]=(struct ex132_park){.owner={.pid=i+1,.session=i+1,.handle=i+2,.root=(i+2)*P},.profile=i+10,.account=i+20,.path={.root=i+10,.current=i+10,.depth=1}};
  for(unsigned j=0;j<=i;j++)assert(p[j].owner.pid==j+1&&p[j].path.root==j+10);
 }
 verify(&pool,store,tables,widths);
 for(unsigned i=N;i>0;--i){struct ex132_park *p=parks.data;kr132_zero(&p[i-1],sizeof *p);kr132_reclaim(&parks,sizeof *p);}
 assert(!parks.data&&!parks.capacity);verify(&pool,store,tables,widths);
 puts("PM132 parked Explorer metadata: 65 typed records, stable indices and full reclaim PASS (host model)");
 struct pm132_table_store live_store={0};struct kr132_table live={0};
 assert(pm132_table_start_shared(&live_store,&pool,0x510)&&kr132_configure(&live,allocator(&live_store)));
 for(unsigned i=0;i<N;i++){
  if(i==live.capacity)assert(kr132_grow(&live,sizeof(struct s865_window_launch)));
  struct s865_window_launch *a=live.data;
  a[i]=(struct s865_window_launch){i+1,100+i};
  for(unsigned j=0;j<=i;j++)assert(a[j].pid==j+1&&a[j].window==100+j);
 }
 assert(pm132_table_matches(&live_store,live.data,(size_t)live.capacity*sizeof(struct s865_window_launch)));
 for(unsigned i=N;i>0;i--){
  struct s865_window_launch *a=live.data;kr132_zero(&a[i-1],sizeof *a);
  kr132_reclaim(&live,sizeof *a);
 }
 assert(!live.data&&!live.capacity&&pm132_table_matches(&live_store,0,0));
 puts("PM132 installed Explorer lifetime storage: 65 typed records, growth and full reclaim PASS (host model)");
 uint32_t sid[2],pid[N],win[N];assert(usr_create(&u,100,&sid[0])==USR_OK&&usr_create(&u,200,&sid[1])==USR_OK);
 for(unsigned i=0;i<N;i++){
  unsigned user=i>=40;assert(usr_select(&u,sid[user])==USR_OK);
  struct pr_admission a={PR_NATIVE_USER,0,i+1,(i+2)*P,3*P,"App"};
  assert(pr_admit(&p,&a,&pid[i])==PR_OK&&pid[i]==i+1);
  assert(usr_bind(&u,sid[user],pid[i],i+1)==USR_OK);
  assert(ws_open_app(&w,&p,pid[i],"App",(struct ws_bounds){0,0,320,200},&win[i])==WS_OK);
  assert(nwc_claim(&n,pid[i],i+1,(i+2)*P,win[i])==NWC_OK);
  uint32_t tile=0x123456;
  assert(nwc_publish_tile(&n,pid[i],i+1,(i+2)*P,win[i],&tile,1,1)==NWC_OK);
  verify(&pool,store,tables,widths);
 }
 assert(pr_snapshot(&p,0,0,true)==N&&ws_snapshot(&w,0,0)==N&&nwc_port_count(&n)==N);
 assert(pr_capacity(&p)>=N&&ws_capacity(&w)>=N&&usr_owner_capacity(&u)>=N&&nwc_capacity(&n)>=N);
 assert(usr_visible_windows(&u,0,0)==25&&nwc_task_snapshot(&n,0,0)==25);
 assert(nwc_send_key(&n,win[0],1,0,true)==NWC_DENIED);
 assert(nwc_send_key(&n,win[64],1,0,true)==NWC_OK);
 struct nwc_event event;assert(nwc_receive(&n,pid[64],65,66*P,win[64],&event)==NWC_OK&&event.window_id==win[64]);
 assert(nwc_receive(&n,pid[64],1,66*P,win[64],&event)==NWC_DENIED);
 assert(usr_select(&u,sid[0])==USR_OK&&usr_visible_windows(&u,0,0)==40&&nwc_task_snapshot(&n,0,0)==40);
 /* Real input API: interleave two queues, force relocation, preserve every
  * key in FIFO order, reject orphan/cyclic records, and scrub on switch. */
 for(unsigned i=0;i<257;i++){
  assert(nwc_post_keyboard(&n,win[0],i+1,0,0)==NWC_OK);
  assert(nwc_post_keyboard(&n,win[1],i+1,0,0)==NWC_OK);
 }
 assert(nwc_input_audit(&n)&&n.dynamic_input.capacity>=506);verify(&pool,store,tables,widths);
 struct nwc_pending *pending=n.dynamic_input.data;unsigned next=pending[0].next;
 pending[0].next=1;assert(!nwc_input_audit(&n));pending[0].next=next;assert(nwc_input_audit(&n));
 for(unsigned i=0;i<257;i++){
  assert(nwc_receive(&n,pid[1],2,3*P,win[1],&event)==NWC_OK&&event.code==i+1&&event.sequence==i+1);
  assert(nwc_receive(&n,pid[0],1,2*P,win[0],&event)==NWC_OK&&event.code==i+1&&event.sequence==i+1);
 }
 assert(nwc_input_audit(&n)&&!n.dynamic_input.capacity);verify(&pool,store,tables,widths);
 for(unsigned i=0;i<65;i++)assert(nwc_send_key(&n,win[0],i+1,0,true)==NWC_OK);
 assert(usr_select(&u,sid[1])==USR_OK);nwc_reconcile(&n);
 assert(!n.dynamic_input.capacity&&nwc_input_audit(&n)&&nwc_receive(&n,pid[0],1,2*P,win[0],&event)==NWC_DENIED);
 assert(usr_select(&u,sid[0])==USR_OK&&nwc_receive(&n,pid[0],1,2*P,win[0],&event)==NWC_EMPTY);
 puts("PM132 input FIFO: 514 interleaved events, order, cycle refusal, session scrub and full reclaim PASS");
 struct nwc_task page[8],token={0};
 assert(nwc_task_page(&n,32,page,8)==40&&page[0].window_id==win[32]&&page[7].window_id==win[39]);
 assert(ndb_task_get(&n,win[39],&token)&&ndb_task_current(&n,&token));
 assert(!ndb_task_get(&n,win[64],&token)&&token.window_id==win[39]);
 assert(ndb_hit(&n,800,540,0,0)==win[39]);
 assert(ndb_hit_top(&n,800,540,win[0],0,0)==win[0]);
 struct ndb_input input={.focus=win[0]};
 assert(ndb_cycle_focus(&n,&input,800,540)&&input.focus==win[39]);
 assert(ndb_cycle_focus(&n,&input,800,540)&&input.focus==win[38]);
 assert(ndb_route_key(&n,&input,800,540,0x1e,0,false));
 assert(nwc_receive(&n,pid[38],39,40*P,win[38],&event)==NWC_OK&&event.code==0x1e);
 assert(nwc_task_set_minimized(&n,&token,true)==NWC_OK&&!ndb_task_current(&n,&token));
 assert(ndb_hit(&n,800,540,0,0)==win[38]);
 assert(ndb_task_get(&n,win[39],&token)&&token.minimized);
 assert(nwc_task_set_minimized(&n,&token,false)==NWC_OK);
 puts("Dynamic desktop: direct hit/focus, page beyond 32, minimize and foreign-session denial PASS (host)");
 struct pa_request q={.version=PA_VERSION,.order=PI_BY_PID,.descending=1};struct pa_row rows[8];struct pa_reply reply;
 assert(pa_read_supervisor(&p,&w,&q,rows,8,&reply)==PA_TRUNCATED&&reply.total==N&&reply.returned==8&&rows[0].pid==65&&rows[7].pid==58);
 uint64_t sum=0;unsigned seen=0;
 for(unsigned offset=0;offset<N;offset+=8){
  enum pa_status s=pa_read_supervisor_page(&p,&w,&q,offset,rows,8,&reply,&sum);
  unsigned wanted=N-offset<8?N-offset:8;
  assert(s==(offset+wanted<N?PA_TRUNCATED:PA_OK)&&reply.total==N&&reply.returned==wanted&&sum==N*3u*P);
  for(unsigned j=0;j<wanted;j++){assert(rows[j].pid==N-offset-j);++seen;}
 }
 assert(seen==N&&pa_read_supervisor_page(&p,&w,&q,999,rows,8,&reply,&sum)==PA_OK&&reply.returned==0&&sum==N*3u*P);
 q.search[0]='6';q.search[1]='5';assert(pa_read_supervisor(&p,&w,&q,rows,8,&reply)==PA_OK&&reply.matched==1&&rows[0].pid==65);
 assert(pa_read_supervisor_page(&p,&w,&q,0,rows,8,&reply,&sum)==PA_OK&&reply.returned==1&&rows[0].pid==65&&sum==N*3u*P);
 assert(pa_read_supervisor_page(&p,&w,&q,1,rows,8,&reply,&sum)==PA_OK&&reply.returned==0);
 puts("PM132 process panel paging: 65 real registry rows, all pages, exact aggregate RAM and filtered empty suffix PASS (host model)");
 /* The backing of all four stores remains disjoint from broker outputs. */
 for(unsigned i=0;i<3;i++)assert(!usr_storage_separate(&u,tables[i]->data,1));
 /* No duplicate process handles or stale owner identities. */
 struct pr_admission dup={PR_NATIVE_USER,0,1,100*P,0,"dup"};uint32_t untouched=123;
 assert(pr_admit(&p,&dup,&untouched)==PR_CONFLICT&&untouched==123);
 /* Exhaust free physical pages; an attempted growth must keep old storage,
  * identities and exact receipts. Force registry growth until refusal. */
 struct pm132_stats stats;assert(pm132_stats(&pool,&stats));struct pm132_lease guards[1800]={0};unsigned count=0;
 while(pm132_acquire(&pool,0x888,1,&guards[count]))++count;
 for(unsigned i=0;i<NWC_EVENTS;i++)assert(nwc_send_key(&n,win[0],i+1,0,true)==NWC_OK);
 uint32_t seq=nwc_records_const(&n)[0].next_sequence;
 assert(nwc_send_key(&n,win[0],99,0,true)==NWC_FULL&&nwc_records_const(&n)[0].next_sequence==seq&&
        !n.dynamic_input.capacity&&nwc_input_audit(&n));
 for(unsigned i=0;i<NWC_EVENTS;i++)assert(nwc_receive(&n,pid[0],1,2*P,win[0],&event)==NWC_OK&&event.code==i+1);
 assert(nwc_receive(&n,pid[0],1,2*P,win[0],&event)==NWC_EMPTY);
 /* Slack in the last allocated page may admit additional records even
  * when the ledger has no free pages. Keep going until a real page is needed. */
 unsigned extra_count=0;
 for(;;){
  struct pr_admission extra={PR_KERNEL_TASK,0,1000+extra_count,0,0,"Extra"};
  void *old=p.dynamic_processes.data;unsigned cap=pr_capacity(&p);
  uint32_t next=p.next_pid;uint64_t serial=p.change_serial;untouched=123;
  enum pr_status rc=pr_admit(&p,&extra,&untouched);
  if(rc==PR_FULL){assert(untouched==123&&p.next_pid==next&&p.change_serial==serial&&p.dynamic_processes.data==old&&pr_capacity(&p)==cap);break;}
  assert(rc==PR_OK&&untouched==N+extra_count+1&&extra_count<pages*P/sizeof(struct pr_entry));++extra_count;
 }
 verify(&pool,store,tables,widths);
 for(unsigned i=0;i<count;i++)assert(pm132_release(&pool,0x888,guards[i]));
 for(unsigned i=0;i<65;i++)assert(nwc_send_key(&n,win[0],i+1,0,true)==NWC_OK);
 assert(nwc_input_audit(&n)&&n.dynamic_input.capacity);
 puts("PM132 input FIFO: atomic physical OOM refusal and pending input retirement PASS");
 for(unsigned i=0;i<extra_count;i++){uint32_t id=N+i+1;assert(pr_transition(&p,id,1000+i,PR_EXITED)==PR_OK&&pr_reap(&p,id,1000+i)==PR_OK);}
 for(unsigned i=0;i<N;i++){
  assert(pr_transition(&p,pid[i],i+1,PR_EXITED)==PR_OK);
  (void)usr_reconcile(&u);(void)nwc_reconcile(&n);assert(pr_reap(&p,pid[i],i+1)==PR_OK);
  assert(!pr_find(&p,pid[i])&&!ws_find(&w,win[i]));
 }
 verify(&pool,store,tables,widths);
 for(unsigned i=0;i<6;i++)assert(!tables[i]->data&&!tables[i]->capacity);
 assert(pm132_stats(&pool,&stats)&&stats.used==0);
 for(size_t i=0;i<bytes;i++)assert(!mem[i]);
 free(mem);free(ledger);
 puts("PM132 dynamic services: 65 process records / windows / owners / IPC channels, two profiles, sorted truncation, OOM atomicity, exact ownership and full scrub/reclaim PASS (host model)");
 return 0;
}
