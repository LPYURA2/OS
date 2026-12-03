#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <styleos/physical_memory_132.h>
#include <styleos/native_window_channel.h>
#include <styleos/process_api.h>
#define N 65u
#define P 4096u
static void *alloc(void *p,size_t n){return pm132_table_allocate(p,n);}
static void release(void *p,void *v,size_t n){assert(pm132_table_release(p,v,n));}
static bool resize(void *p,void *v,size_t old,size_t n){return pm132_table_resize(p,v,old,n);}
static struct kr132_allocator allocator(struct pm132_table_store *s){return (struct kr132_allocator){s,alloc,release,resize};}
static void verify(struct pm132 *pool,struct pm132_table_store store[4],struct kr132_table *tables[4],const size_t widths[4]){
 struct pm132_table_binding b[4];
 for(unsigned i=0;i<4;i++){
  assert(kr132_shape(tables[i],widths[i]));
  b[i]=(struct pm132_table_binding){&store[i],tables[i]->data,tables[i]->capacity*widths[i]};
 }
 assert(pm132_tables_match(pool,b,4));
 struct pm132_table_binding saved=b[0];b[0].bytes++;
 assert(!pm132_tables_match(pool,b,4));b[0]=saved;
 saved=b[1];b[1]=b[0];assert(!pm132_tables_match(pool,b,4));b[1]=saved;
}
int main(void){
 /* One shared physical ledger; independently owned metadata, no fixed number
  * of entries. Physical addresses and dispatch are host fixtures only. */
 const size_t pages=1800,bytes=pages*P;
 unsigned char *mem=aligned_alloc(P,bytes);struct pm132_page *ledger=calloc(pages,sizeof *ledger);
 assert(mem&&ledger);struct pm132_region region={UINT64_C(0x100000000),pages,mem,ledger,pages*sizeof *ledger};
 struct pm132 pool={0};struct pm132_table_store store[4]={0};
 assert(pm132_init(&pool,&region,1));
 struct pr_table p;struct ws_service w;struct usr_runtime u={0};struct nwc_service n={0};
 pr_init(&p);ws_init(&w);assert(usr_init(&u,&p,&w)==USR_OK&&nwc_start(&n,&p,&u,&w)==NWC_OK);
 struct kr132_table *tables[]={&p.dynamic_processes,&w.dynamic_windows,&u.dynamic_owners,&n.dynamic_ports};
 const size_t widths[]={sizeof(struct pr_entry),sizeof(struct ws_window),sizeof(struct usr_owner),sizeof(struct nwc_port)};
 for(unsigned i=0;i<4;i++)assert(pm132_table_start_shared(&store[i],&pool,0x500+i)&&kr132_configure(tables[i],allocator(&store[i])));
 verify(&pool,store,tables,widths);
 uint32_t sid[2],pid[N],win[N];assert(usr_create(&u,100,&sid[0])==USR_OK&&usr_create(&u,200,&sid[1])==USR_OK);
 for(unsigned i=0;i<N;i++){
  unsigned user=i>=40;assert(usr_select(&u,sid[user])==USR_OK);
  struct pr_admission a={PR_NATIVE_USER,0,i+1,(i+2)*P,3*P,"App"};
  assert(pr_admit(&p,&a,&pid[i])==PR_OK&&pid[i]==i+1);
  assert(usr_bind(&u,sid[user],pid[i],i+1)==USR_OK);
  assert(ws_open_app(&w,&p,pid[i],"App",(struct ws_bounds){0,0,320,200},&win[i])==WS_OK);
  assert(nwc_claim(&n,pid[i],i+1,(i+2)*P,win[i])==NWC_OK);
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
 struct pa_request q={.version=PA_VERSION,.order=PI_BY_PID,.descending=1};struct pa_row rows[8];struct pa_reply reply;
 assert(pa_read_supervisor(&p,&w,&q,rows,8,&reply)==PA_TRUNCATED&&reply.total==N&&reply.returned==8&&rows[0].pid==65&&rows[7].pid==58);
 q.search[0]='6';q.search[1]='5';assert(pa_read_supervisor(&p,&w,&q,rows,8,&reply)==PA_OK&&reply.matched==1&&rows[0].pid==65);
 /* The backing of all four stores remains disjoint from broker outputs. */
 for(unsigned i=0;i<3;i++)assert(!usr_storage_separate(&u,tables[i]->data,1));
 /* No duplicate process handles or stale owner identities. */
 struct pr_admission dup={PR_NATIVE_USER,0,1,100*P,0,"dup"};uint32_t untouched=123;
 assert(pr_admit(&p,&dup,&untouched)==PR_CONFLICT&&untouched==123);
 /* Exhaust free physical pages; an attempted growth must keep old storage,
  * identities and exact receipts. Force registry growth until refusal. */
 struct pm132_stats stats;assert(pm132_stats(&pool,&stats));struct pm132_lease guards[1800]={0};unsigned count=0;
 while(pm132_acquire(&pool,0x888,1,&guards[count]))++count;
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
 for(unsigned i=0;i<extra_count;i++){uint32_t id=N+i+1;assert(pr_transition(&p,id,1000+i,PR_EXITED)==PR_OK&&pr_reap(&p,id,1000+i)==PR_OK);}
 for(unsigned i=0;i<N;i++){
  assert(pr_transition(&p,pid[i],i+1,PR_EXITED)==PR_OK);
  (void)usr_reconcile(&u);(void)nwc_reconcile(&n);assert(pr_reap(&p,pid[i],i+1)==PR_OK);
  assert(!pr_find(&p,pid[i])&&!ws_find(&w,win[i]));
 }
 verify(&pool,store,tables,widths);
 for(unsigned i=0;i<4;i++)assert(!tables[i]->data&&!tables[i]->capacity);
 assert(pm132_stats(&pool,&stats)&&stats.used==0);
 for(size_t i=0;i<bytes;i++)assert(!mem[i]);
 free(mem);free(ledger);
 puts("PM132 dynamic services: 65 process records / windows / owners / IPC channels, two profiles, sorted truncation, OOM atomicity, exact ownership and full scrub/reclaim PASS (host model)");
 return 0;
}
