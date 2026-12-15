/* Included only in the separately selected post-EBS test profile.
 * Existing safe-root/PCI/DMA guard remains authoritative. No general grant. */
#include <styleos/ata_runtime_48.h>
#ifdef STYLEOS_INSTALLED_STYLEFS
#include <styleos/installed_disk.h>
#include <styleos/installed_update.h>
#include <styleos/update_wizard_130.h>
#include <styleos/trial_watchdog.h>
#include <styleos/desktop_sessions.h>
#include <styleos/pool_generation_130.h>
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include <styleos/initial_setup_132.h>
#include <styleos/native_tea_session_133.h>
#include <styleos/style_capsule_session_133.h>
#include <styleos/style_space_portable_import_133.h>
#include <styleos/style_space_portable_catalog_133.h>
#include <styleos/style_space_portable_provider_133.h>
#include <styleos/style_space_create_133.h>
#include <styleos/style_space_explorer_133.h>
#include <styleos/style_space_wire_133.h>
#endif
enum { S34_OBJECTS=PG130_NODES,S34_RUNS=PG130_RUNS };
#else
enum { S34_OBJECTS=32,S34_RUNS=32 };
#endif
#include <styleos/stylefs_paged_pair64.h>
#define S34_N (UINT64_C(4096)<<21)
#define S34_CAP UINT64_C(512)
#define S34_START (S34_N-S34_CAP)
#define S34_D UINT64_C(66)
#define S34_I UINT64_C(66)
#define S34_F (S34_CAP-2-S34_D-S34_I)
#define S34_BYTES 1041u
#ifdef STYLEOS_LIVE_VOLUME_39
#include <styleos/stylefs_paged_volume64.h>
#include <styleos/desktop_paged_view.h>
#include <styleos/native_tea_stylefs.h>
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
#include <styleos/native_file_85.h>
#include <styleos/explorer_contexts_133.h>
#include "native_executor_865.h"
#include "native_deep_drop.h"
#endif
#include <styleos/native_runtime_865.h>
#ifdef STYLEOS_LIVE_VOLUME_50
#define S34_SERIAL "STYLEOS-SFS50-DATA  "
#define S34_TAG "STYLEOS-SFS50-PRIVATE-V2"
#elif defined(STYLEOS_LIVE_VOLUME_46)
#define S34_SERIAL "STYLEOS-SFS46-DATA  "
#define S34_TAG "STYLEOS-SFS46-PRIVATE-V1"
#elif defined(STYLEOS_LIVE_VOLUME_44)
#define S34_SERIAL "STYLEOS-SFS44-DATA  "
#define S34_TAG "STYLEOS-SFS44-PRIVATE-V1"
#else
#define S34_SERIAL "STYLEOS-SFS39-DATA  "
#define S34_TAG "STYLEOS-SFS39-PRIVATE-V1"
#endif
#elif defined(STYLEOS_OBJECT_GUEST_37)
#include <styleos/stylefs_paged_object64.h>
#define S34_SERIAL "STYLEOS-SFS37-DATA  "
#define S34_TAG "STYLEOS-SFS37-PRIVATE-V1"
#else
#define S34_SERIAL "STYLEOS-SFS34-DATA  "
#define S34_TAG "STYLEOS-SFS34-PRIVATE-V1"
#endif
enum s34_action { S34_IDENT,S34_READ,S34_WRITE,S34_FLUSH,S34_SELECT };
struct s34_guard {
 struct ata857_live *live; struct ata_runtime_48 ata;
 struct {unsigned r;uint8_t v;} seq[13];
 unsigned len,pos,words;enum s34_action action;
 bool issued,tagged,denied;
#if defined(STYLEOS_EXPLORER_DUAL_133) || defined(STYLEOS_CLEAN_INSTALLED_130)
 bool peer;
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
 struct installed_part data,control;
 struct installed_disk admitted;
 bool writable,journal_only,request_only,update_trusted,pool_mode,pool_probe,pool_worker,pool_stage;
 const struct iu_scope *update_scope;
#endif
};
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Live endpoints share one taskfile. The peer pointer is installed only
 * after successful media recognition; optional discovery is separately
 * serialized and always restores the master selection. */
static struct s34_guard *s85_master_guard,*s85_peer_guard;
#endif
static bool s34_deny(struct s34_guard *g){if(g)g->denied=true;return false;}
static bool s34_live(struct s34_guard *g){
 if(!g||g->denied||g->live!=&disk863.s.live||!ata857_live_check(g->live))
  return g?s34_deny(g):false;
 return true;
}
static void s34_add(struct s34_guard *g,unsigned r,uint8_t v){
 g->seq[g->len].r=r;g->seq[g->len++].v=v;
}
static bool s34_begin(struct s34_guard *g,enum s34_action a,uint64_t lba){
 if(g->denied||g->pos!=g->len||(g->issued&&g->words!=(g->action==S34_FLUSH?0u:256u)))return s34_deny(g);
#ifdef STYLEOS_CLEAN_INSTALLED_130
 const struct s34_guard *other=g==s85_master_guard?s85_peer_guard:g==s85_peer_guard?s85_master_guard:0;
 if(other&&(other->ata.busy||other->ata.pending_flush))return s34_deny(g);
 if(a==S34_SELECT){
  if(g->peer||g->ata.busy||g->ata.pending_flush||g->ata.quarantined)return s34_deny(g);
  g->live->ops=0;if(!same_cache(&shell_cache863)||!s34_live(g))return false;
  g->len=g->pos=g->words=0;g->issued=false;g->action=a;
  s34_add(g,8,2);s34_add(g,6,0xe0);return true;
 }
#endif
 if((a==S34_WRITE||a==S34_FLUSH)&&!g->tagged)return s34_deny(g);
#ifdef STYLEOS_INSTALLED_STYLEFS
 if(a==S34_WRITE||a==S34_FLUSH){
  if(!g->writable||g->pool_probe||(g->pool_worker&&!g->pool_stage))return s34_deny(g);
 }
 if(a==S34_READ||a==S34_WRITE){
  if(!g->ata.bound||lba>=g->ata.sectors)return s34_deny(g);
  bool in_data=lba>=g->data.first&&lba-g->data.first<g->data.sectors;
  if(g->pool_probe){
   /* Cold boot authentication reads only GPT, exact CONTROL journal
    * and POOL, never ESP payload or any unowned sector. */
   bool gpt=lba<34||g->ata.sectors-lba<=33;
   bool journal=lba>=g->control.first&&lba-g->control.first<2;
   if(a!=S34_READ||(!gpt&&!journal&&!in_data))return s34_deny(g);
  }else if(g->pool_worker){
   bool gpt=lba<34||g->ata.sectors-lba<=33;
   bool journal=lba>=g->control.first&&lba-g->control.first<2;
   if(!g->pool_mode||!g->tagged||!g->writable||
      (a==S34_READ?(!gpt&&!journal&&!in_data):
       (!g->pool_stage||(!journal&&(!in_data||lba-g->data.first<2)))))return s34_deny(g);
  }else if(g->pool_mode&&(g->update_scope||g->journal_only))return s34_deny(g);
  else if(g->update_scope){
   if(!g->tagged||!g->writable||!iu_scope_allow(g->update_scope,lba,a==S34_WRITE))return s34_deny(g);
  }else if(g->journal_only){
   if(!g->tagged||!g->writable||lba<g->control.first)return s34_deny(g);
   uint64_t offset=lba-g->control.first;
   if(g->request_only?(offset>=3||(a==S34_WRITE&&offset!=2)):offset>=2)return s34_deny(g);
  }else if(!g->data.sectors){
   if(a!=S34_READ||(lba>=34&&g->ata.sectors-lba>33))return s34_deny(g);
  }else if(!in_data||(!g->tagged&&lba-g->data.first>=2)||
           (a==S34_WRITE&&lba-g->data.first<2))return s34_deny(g);
 }
#else
 if(a==S34_WRITE&&!(lba>=S34_START&&lba<S34_N))return s34_deny(g);
 if(a==S34_READ&&lba!=0&&!(lba>=S34_START&&lba<S34_N))return s34_deny(g);
#endif
 if((a==S34_READ||a==S34_WRITE)&&g->ata.bound&&!g->ata.busy&&!g->ata.pending_flush&&!g->ata.quarantined){
  g->live->ops=0;
  if(!same_cache(&shell_cache863)||!s34_live(g))return s34_deny(g);
 }
 g->len=g->pos=g->words=0;g->issued=false;g->action=a;
 uint8_t drive=a==S34_IDENT?0xa0:0xe0;
#if defined(STYLEOS_EXPLORER_DUAL_133) || defined(STYLEOS_CLEAN_INSTALLED_130)
 if(g->peer)drive|=0x10;
#endif
 s34_add(g,8,2);s34_add(g,6,drive);
 if(a==S34_IDENT){for(unsigned i=1;i<=5;i++)s34_add(g,i,0);s34_add(g,7,0xec);}
 else if(a==S34_FLUSH)s34_add(g,7,0xea);
 else{
  s34_add(g,1,0);s34_add(g,2,0);s34_add(g,3,(uint8_t)(lba>>24));
  s34_add(g,4,(uint8_t)(lba>>32));s34_add(g,5,(uint8_t)(lba>>40));
  s34_add(g,1,0);s34_add(g,2,1);s34_add(g,3,(uint8_t)lba);
  s34_add(g,4,(uint8_t)(lba>>8));s34_add(g,5,(uint8_t)(lba>>16));
  s34_add(g,7,a==S34_READ?0x24:0x34);
 }
 return true;
}
static bool s34_status(void *ctx,uint8_t *v){
 struct s34_guard *g=ctx;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* s34_live already performs the full PCI/DMA/CR3 proof. */
 if(!v||!s34_live(g))return false;
 __asm__ volatile("inb %1,%0":"=a"(*v):"Nd"((uint16_t)0x376):"memory");return true;
#else
 return v&&s34_live(g)&&ata857_alt(g->live,v);
#endif
}
static bool s34_reg(void *ctx,unsigned r,uint8_t v){
 struct s34_guard *g=ctx;
 if(!s34_live(g)||g->pos>=g->len||g->seq[g->pos].r!=r||g->seq[g->pos].v!=v)return s34_deny(g);
 uint16_t port=r==8?0x376:(uint16_t)(0x170+r);
 __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port):"memory");
 ++g->pos;if(r==7)g->issued=true;return true;
}
static bool s34_rd(void *ctx,uint16_t *v){
 struct s34_guard *g=ctx;
 if(!v||!s34_live(g)||!g->issued||g->pos!=g->len||g->words>=256||
    (g->action!=S34_IDENT&&g->action!=S34_READ))return s34_deny(g);
 *v=in16(0x170);++g->words;return true;
}
static bool s34_wr(void *ctx,uint16_t v){
 struct s34_guard *g=ctx;
 if(!s34_live(g)||!g->issued||g->pos!=g->len||g->words>=256||g->action!=S34_WRITE||!g->tagged)return s34_deny(g);
 out16(0x170,v);++g->words;return true;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* A complete synchronous sector is one hardware callback. The single CPU
 * executes this burst on the already admitted safe root, IF=0, without any
 * other kernel or user callback and with PCI bus mastering denied. Prove
 * the exact issued command, DRQ, full PCI identity and DMA denial on entry;
 * repeat full platform admission on exit, then normal ATA completion checks.
 * Do not publish a partial read or retry a partial write on any failure. */
static bool s34_sector_ready(struct s34_guard *g,enum s34_action action){
 if(!s34_live(g)||!g->ata.busy||!g->issued||g->pos!=g->len||g->words||g->action!=action||
    (action==S34_WRITE&&(!g->tagged||!g->writable)))return s34_deny(g);
 uint8_t status;__asm__ volatile("inb %1,%0":"=a"(status):"Nd"((uint16_t)0x376):"memory");
 return (status&0xe9u)==0x48u||s34_deny(g); /* DRDY+DRQ, !BSY/DF/ERR */
}
static bool s34_sector_read(void *ctx,uint16_t words[256]){
 struct s34_guard *g=ctx;
 if(!words||!s34_sector_ready(g,S34_READ))return s34_deny(g);
 for(unsigned i=0;i<256;i++)words[i]=in16(0x170);
 g->words=256;return s34_live(g);
}
static bool s34_sector_write(void *ctx,const uint16_t words[256]){
 struct s34_guard *g=ctx;
 if(!words||!s34_sector_ready(g,S34_WRITE))return s34_deny(g);
 for(unsigned i=0;i<256;i++)out16(0x170,words[i]);
 g->words=256;return s34_live(g);
}
#endif
static bool s34_pause(void *ctx){
 struct s34_guard *g=ctx;if(!s34_live(g))return false;
 for(unsigned i=0;i<256;i++)__asm__ volatile("pause":::"memory");
 return true;
}
static const struct ata_runtime_ops_863 s34_ops={{s34_status,s34_reg,s34_rd},s34_wr,s34_pause};
static bool s34_physical_read(void *ctx,uint64_t lba,uint8_t *p){
 struct s34_guard *g=ctx;
 bool ok=g&&s34_begin(g,S34_READ,lba)&&ata48_read(&g->ata,lba,p);
 if(!ok&&g){arch_puts("STYLEOS SFS READ REFUSED");field("lba",lba);field("guard",g->denied);field("ata",g->ata.quarantined);field("read-phase",g->ata.read_phase);field("read-fault",g->ata.read_fault);field("read-status",g->ata.read_status);field("read-polls",g->ata.read_polls);arch_putc('\n');}
 return ok;
}
static bool s34_read(void *ctx,uint64_t lba,uint8_t *p){
 struct s34_guard *g=ctx;
#ifdef STYLEOS_INSTALLED_STYLEFS
 return g&&g->tagged&&lba<g->data.sectors&&s34_physical_read(g,g->data.first+lba,p);
#else
 return g&&g->tagged&&lba<S34_CAP&&s34_physical_read(g,S34_START+lba,p);
#endif
}
static bool s34_write(void *ctx,uint64_t lba,const uint8_t *p){
 struct s34_guard *g=ctx;
#ifdef STYLEOS_INSTALLED_STYLEFS
 if(!g||!g->tagged||!g->writable||lba<2||lba>=g->data.sectors)return false;
 uint64_t physical=g->data.first+lba;
#else
 if(!g||lba>=S34_CAP)return false;
 uint64_t physical=S34_START+lba;
#endif
 return s34_begin(g,S34_WRITE,physical)&&ata48_write(&g->ata,physical,p);
}
static bool s34_flush(void *ctx){
 struct s34_guard *g=ctx;
#ifdef STYLEOS_INSTALLED_STYLEFS
 if(g&&g->update_scope&&!g->update_scope->stage)return false;
#endif
 return g&&s34_begin(g,S34_FLUSH,0)&&ata48_flush(&g->ata);
}


#define S34_ROUND(n) (((n)+4095u)&~(size_t)4095u)
struct s34_work {
 struct pp64_stream_workspace stream;
 struct dc64_node nodes[S34_OBJECTS];
 struct sfs64_run current[S34_RUNS],previous[S34_RUNS];
#ifdef STYLEOS_LIVE_VOLUME_39
 struct pv64_volume volume;
#ifdef STYLEOS_OWNED_SHELL_865
 struct nf85_service native_files;
 struct nf89_queue native_queue;
 struct nf102_service native_streams;
#ifndef STYLEOS_CLEAN_INSTALLED_130
 struct ex112_queue explorer;
#endif
#endif
 struct s34_guard guard;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* Explicit shared-data disk only; metadata backing is allocated from
  * PM132 according to its on-disk geometry, never from an application. */
 struct s34_guard shared_guard;
 struct pv64_volume shared_volume;
 struct pp64_stream_workspace shared_stream;
 struct pg130_scratch shared_scratch;
 struct pv64_geometry shared_geometry;
 uint64_t shared_generation,shared_identity;
 bool shared_probed,shared_valid;
#endif
#ifdef STYLEOS_EXPLORER_DUAL_133
 struct s34_guard peer_guard;
 struct pv64_volume peer_volume;
 struct pp64_stream_workspace peer_stream;
 struct dc64_node peer_nodes[S34_OBJECTS];
 struct sfs64_run peer_current[S34_RUNS],peer_previous[S34_RUNS];
#endif
 uint64_t token;
 unsigned observations;
 struct dp41_view root_view;
#endif
#ifdef STYLEOS_OBJECT_GUEST_37
 struct po64_service object;
#endif
};
static _Alignas(4096) union {
 struct s34_work value;
 uint8_t pages[S34_ROUND(sizeof(struct s34_work))];
} s34_storage;
_Static_assert(sizeof s34_storage%4096==0,"whole pages");
#define s34_work (s34_storage.value)
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* One boot-lifetime primary service workspace, now drawn from the audited
 * shared PM132 bank. Additional window lifecycle admission remains disabled. */
static struct pm132_lease s133_primary_lease;
static struct ex133_context_storage *s133_primary_storage;
static struct ex133_contexts s133_contexts;
#define s133_explorer (s133_primary_storage->queue)
static void s133_retire_contexts(void){
 if(!s133_primary_storage)return;
 struct ex133_context *n=s133_contexts.head;
 while(n){struct ex133_context *next=n->next;
  if(n!=&s133_primary_storage->node&&!n->queue->scope.active&&!native_drop_scope_borrowed(&n->queue->scope)){
   /* The node is the first member of the stable physical allocation. */
   struct ex133_context_storage *s=(struct ex133_context_storage *)n;
   struct pm132_lease lease=s->allocation;
   if(ex133_context_detach(&s133_contexts,n)){
    if(!s132_pool_context_release(&lease))fail("133-context-release");
    arch_puts("STYLEOS EXPLORER133 CONTEXT RETIRED\n");
   }
  }
  n=next;
 }
}
static struct ex112_queue *s133_admit_context(void){
 struct ex112_queue *q=&s133_explorer;
 if(!q->scope.active&&!q->state&&!q->volume_count&&!native_drop_scope_borrowed(&q->scope))return q;
 struct pm132_lease lease={0};struct ex133_context_storage *s=s132_pool_context_acquire(&lease);
 if(!s)return 0;
 s->allocation=lease;
 if(!s132_pool_context_catalog_bind(s)||!ex133_context_attach(&s133_contexts,&s->node,&s->queue)){
  if(!s132_pool_context_release(&lease))fail("133-context-admit-rollback");return 0;
 }
 arch_puts("STYLEOS EXPLORER133 CONTEXT ALLOCATED\n");return &s->queue;
}
#else
static struct ex133_context s133_primary_context={.queue=&s34_work.explorer};
static struct ex133_contexts s133_contexts={.head=&s133_primary_context};
#define s133_explorer (s34_work.explorer)
#endif
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
/* Separate image-owned pages, never borrow the process arena. The mapping
 * is attested with the existing inherited and owned-root proof before use. */
struct s130_legacy_workspace {struct ig_workspace work;struct ig_transfer transfer;};
struct s130_pool_workspace {
 struct pg130_workspace work;struct pc130_control control;
 struct pg130_approval approval;struct po64_row selected;
 uint64_t published_build;bool selected_valid,approved,uncertain;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 uint64_t selected_profile,selected_parent,selected_account,selected_epoch;
 uint32_t selected_session;
#endif
};
static _Alignas(4096) union {
 struct s130_legacy_workspace value;
 struct s130_pool_workspace pool;
 uint8_t pages[S34_ROUND(sizeof(struct s130_legacy_workspace)>sizeof(struct s130_pool_workspace)?
                        sizeof(struct s130_legacy_workspace):sizeof(struct s130_pool_workspace))];
} s130_private;
_Static_assert(sizeof s130_private%4096==0,"update pages");
static bool s130_private_admitted;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Three exact supervisor leases, no borrowed application pointers. */
static bool s130_scratch_ready(const struct pv64_geometry *g){
 struct pg130_workspace *w=&s130_private.pool.work;
 return w->scratch.bytes&&pg130_workspace_matches(w,g)&&
    s132_pool_stylefs_matches(0,w->scratch.nodes,w->scratch.node_cap*sizeof(struct dc64_node))&&
    s132_pool_stylefs_matches(1,w->scratch.runs,w->scratch.run_cap*sizeof(struct sfs64_run))&&
    s132_pool_stylefs_matches(2,w->scratch.previous,w->scratch.run_cap*sizeof(struct sfs64_run));
}
static bool s130_scratch_open(const struct pv64_geometry *g){
 struct pg130_workspace *w=&s130_private.pool.work;
 if(w->scratch.bytes)return s130_scratch_ready(g);
 size_t n,r,b;if(!pg130_scratch_size(g,&n,&r,&b))return false;
 size_t sizes[3]={n*sizeof(struct dc64_node),r*sizeof(struct sfs64_run),r*sizeof(struct sfs64_run)};
 void *parts[3]={0};
 for(unsigned i=0;i<3;i++)if(!(parts[i]=s132_pool_stylefs_allocate(i,sizes[i])))goto rollback;
 if(!pg130_scratch_bind_split(&w->scratch,g,parts[0],sizes[0],parts[1],sizes[1],parts[2],sizes[2])||!s130_scratch_ready(g))goto rollback;
 arch_puts("STYLEOS PM132 STYLEFS SCRATCH");field("nodes",n);field("runs",r);field("bytes",b);arch_putc('\n');
 arch_puts("STYLEOS PM132 STYLEFS SPLIT");field("nodes",(uintptr_t)parts[0]);field("runs",(uintptr_t)parts[1]);field("previous",(uintptr_t)parts[2]);field("node-bytes",sizes[0]);field("run-bytes",sizes[1]);arch_putc('\n');
 return true;
rollback:
 for(unsigned i=0;i<3;i++)if(parts[i]&&!s132_pool_stylefs_release(i,parts[i],sizes[i]))fail("132-stylefs-scratch-release");
 w->scratch=(struct pg130_scratch){0};return false;
}
#define S130_NODES pg130_nodes(&s130_private.pool.work)
#define S130_RUNS pg130_runs(&s130_private.pool.work)
#define S130_PREVIOUS pg130_previous(&s130_private.pool.work)
#define S130_NODE_CAP pg130_node_cap(&s130_private.pool.work)
#define S130_RUN_CAP pg130_run_cap(&s130_private.pool.work)
#else
#define S130_NODES s34_work.nodes
#define S130_RUNS s34_work.current
#define S130_PREVIOUS s34_work.previous
#define S130_NODE_CAP S34_OBJECTS
#define S130_RUN_CAP S34_RUNS
#endif
static uint64_t s130_data_root(void){
 return s34_work.volume.objects.namespace_root?s34_work.volume.objects.namespace_root:1;
}
#endif
static _Noreturn void s34_end(const char *s){
 arch_puts(s);arch_putc('\n');arch_halt();for(;;)__asm__ volatile("hlt");
}
static uint8_t s34_byte(uint64_t i){return (uint8_t)(i*37u+i/512u*91u+13u);}
static bool s34_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;for(size_t i=0;i<n;i++)p[i]=s34_byte(at+i);return true;
}
static bool s34_cancel(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;(void)at;(void)p;(void)n;return false;}
static bool s34_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 uint64_t *seen=ctx;if(*seen!=at)return false;
 for(size_t i=0;i<n;i++)if(p[i]!=s34_byte(at+i))return false;
 *seen+=n;return true;
}
static struct sd64_key s34_key(uint64_t parent,uint8_t name){
 struct sd64_key k={.parent=parent,.length=1};k.name[0]=name;return k;
}
static bool s34_check(struct bs_service *svc,const struct pp64_layout *l){
 struct sd64_key k=s34_key(2,'b');uint64_t seen=0;
 return pp64_get(svc,l,&s34_work.stream,s34_work.nodes,32,s34_work.current,32,4,&k,3,1,s34_sink,&seen)==PP64_OK&&seen==S34_BYTES;
}
#ifdef STYLEOS_OBJECT_GUEST_37
static bool s37_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;for(size_t i=0;i<n;i++)p[i]=s34_byte(at+i)^0xffu;return true;
}
static bool s37_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 uint64_t *seen=ctx;if(*seen!=at)return false;
 for(size_t i=0;i<n;i++)if(p[i]!=(uint8_t)(s34_byte(at+i)^0xffu))return false;
 *seen+=n;return true;
}
static void s37_mount(struct bs_service *svc,const struct pp64_layout *l){
 if(po64_mount_rw(&s34_work.object,svc,l,&s34_work.stream,s34_work.nodes,32,
  s34_work.current,s34_work.previous,32)!=PO64_OK)fail("sfs37-mount");
}
static void s37_read_new(void){
 struct po64_service *s=&s34_work.object;struct sd64_key k=s34_key(2,'b');
 uint64_t t=0,seen=0;
 if(po64_grant(s,101,&k,3,2,&t)!=PO64_OK||
    po64_read(s,202,t,s37_sink,&seen)!=PO64_DENIED||seen||
    po64_read(s,101,t,s37_sink,&seen)!=PO64_OK||seen!=S34_BYTES||
    po64_revoke_owner(s,101)!=PO64_OK||po64_read(s,101,t,s37_sink,&seen)!=PO64_DENIED)fail("sfs37-read-new");
}
static void s37_replace(struct bs_service *svc,const struct pp64_layout *l){
 s37_mount(svc,l);
 struct po64_service *s=&s34_work.object;struct sd64_key k=s34_key(2,'b');
 uint64_t t=0,ro=0,seen=0;
 if(po64_grant(s,202,&k,3,1,&ro)!=PO64_OK||
    po64_grant_access(s,101,&k,3,1,PO64_READ|PO64_WRITE,&t)!=PO64_OK||
    po64_write(s,202,ro,S34_BYTES,s37_source,0)!=PO64_DENIED||
    po64_write(s,202,t,S34_BYTES,s37_source,0)!=PO64_DENIED||
    po64_read(s,101,t,s34_sink,&seen)!=PO64_OK||seen!=S34_BYTES||
    po64_write(s,101,t,S34_BYTES,s34_cancel,0)!=PO64_CANCELLED||
    po64_write(s,101,t,S34_BYTES,s37_source,0)!=PO64_OK||
    po64_read(s,202,ro,s34_sink,&seen)!=PO64_DENIED||
    po64_grant(s,101,&k,3,1,&t)!=PO64_STALE)fail("sfs37-replace");
 s37_read_new();
 if(po64_unmount(s)!=PO64_OK)fail("sfs37-unmount");
}
#endif
#ifdef STYLEOS_LIVE_VOLUME_39
/* Long-lived backend and volume are in the attested writable image, never
 * on the boot stack. Read-only grants; no legacy raw-sector exposure. */
#ifdef STYLEOS_OWNED_SHELL_865
/* Borrow the existing live object service: no second mount, no new grants
 * to blocks and no file capability issued merely because a process exists.
 * Called only at serialized safe-root supervisor/retirement boundaries. */
#ifdef STYLEOS_CLEAN_INSTALLED_130
static bool s85_same_id(const uint8_t a[16],const uint8_t b[16]){
 for(unsigned i=0;i<16;++i)if(a[i]!=b[i])return false;
 return true;
}
static bool s85_master_restore(void){
 struct s34_guard *m=&s34_work.guard;
 return s34_begin(m,S34_SELECT,0)&&ata48_reselect_master(&m->ata);
}
static bool s85_shared_probe(void){
 if(s34_work.shared_probed)return s34_work.shared_valid;
 struct s34_guard *m=&s34_work.guard,*g=&s34_work.shared_guard;
 if(!s865_executor_idle()||disk863.s.block.busy||!m->tagged||!m->pool_mode||
    m->ata.busy||m->ata.pending_flush||m->ata.quarantined||m->denied)return false;
 const struct pg130_boot_context *ctx=installed_pool_boot_context();
 if(!ctx)return false;
 s34_work.shared_probed=true;g->live=m->live;g->peer=true;g->live->ops=0;
 struct installed_shared_disk media;struct pv64_geometry geo;bool redundant=false;
 bool ok=s34_begin(g,S34_IDENT,0)&&ata48_discover_slave(&g->ata,&s34_ops,g)&&
    ata48_enable_sector_io(&g->ata,s34_sector_read,s34_sector_write)&&
    installed_shared_open(s34_physical_read,g,g->ata.sectors,&media)&&
    !s85_same_id(media.id,ctx->disk_id)&&!s85_same_id(media.id,ctx->pool_id)&&
    !s85_same_id(media.part.id,ctx->disk_id)&&!s85_same_id(media.part.id,ctx->pool_id);
 if(ok){g->data=media.part;ok=installed_volume_open(s34_physical_read,g,&g->data,&geo,&redundant)&&redundant;}
 /* Optional or foreign media must not leave the wrong device selected. */
 if(!s85_master_restore())fail("132-shared-master-restore");
 if(!ok||g->denied||g->ata.quarantined){arch_puts("STYLEOS SHARED132 REFUSED OR ABSENT\n");return false;}
 uint64_t id=UINT64_C(14695981039346656037);
 for(unsigned i=0;i<16;++i){id^=media.part.id[i];id*=UINT64_C(1099511628211);}
 s34_work.shared_identity=id?id:1;s34_work.shared_geometry=geo;s34_work.shared_valid=true;
 s85_master_guard=m;s85_peer_guard=g;
 arch_puts("STYLEOS SHARED132 DISCOVERED");field("sectors",g->ata.sectors);field("partition",g->data.sectors);arch_putc('\n');
 return true;
}
static void s85_shared_release_scratch(void){
 struct pg130_scratch *s=&s34_work.shared_scratch;
 if(!s->bytes)return;
 void *parts[3]={s->nodes,s->runs,s->previous};
 size_t sizes[3]={s->node_cap*sizeof *s->nodes,s->run_cap*sizeof *s->runs,s->run_cap*sizeof *s->previous};
 for(unsigned i=0;i<3;++i)if(!s132_pool_stylefs_release(3+i,parts[i],sizes[i]))fail("132-shared-scratch-retire");
 *s=(struct pg130_scratch){0};
}
/* Caller has retired the Explorer scope; the broker and allocator are
 * not reset, and all other system mount grants remain untouched. */
static bool s85_shared_close(void){
 struct pv64_volume *v=&s34_work.shared_volume;struct s34_guard *g=&s34_work.shared_guard;
 if(!s34_work.shared_generation)return !v->attached&&!s34_work.shared_scratch.bytes;
 if(ex133_context_any_scope(&s133_contexts))return false;
 if(!native_drop_file_before_unmount(&v->objects))return false;
 if(g->ata.busy||g->ata.pending_flush||g->denied||g->ata.quarantined||
    v->objects.busy||v->objects.reader||v->objects.writer||v->objects.copy||disk863.s.block.busy)return false;
 if(pv64_close(v)!=PO64_OK||bs_detach(&disk863.s.block,s34_work.shared_generation)!=BS_OK)return false;
 if(!s85_master_restore())return false;
 g->tagged=g->writable=false;s34_work.shared_generation=0;s85_shared_release_scratch();
 arch_puts("STYLEOS SHARED132 RETIRED\n");return true;
}
static bool s85_shared_mount(void){
 struct pv64_volume *v=&s34_work.shared_volume;struct s34_guard *g=&s34_work.shared_guard;
 struct pg130_scratch *s=&s34_work.shared_scratch;const struct pv64_geometry *geo=&s34_work.shared_geometry;
 if(s34_work.shared_generation)return v->attached&&v->objects.active;
 if(!s85_shared_probe()||g->denied||g->ata.quarantined||s->bytes)return false;
 size_t n,r,b;if(!pg130_scratch_size(geo,&n,&r,&b))return false;
 size_t sizes[3]={n*sizeof(struct dc64_node),r*sizeof(struct sfs64_run),r*sizeof(struct sfs64_run)};
 void *parts[3]={0};
 for(unsigned i=0;i<3;++i)if(!(parts[i]=s132_pool_stylefs_allocate(3+i,sizes[i])))goto rollback;
 if(!pg130_scratch_bind_split(s,geo,parts[0],sizes[0],parts[1],sizes[1],parts[2],sizes[2]))goto rollback;
 for(unsigned i=0;i<3;++i)if(!s132_pool_stylefs_matches(3+i,parts[i],sizes[i]))fail("132-shared-scratch-owner");
 const struct bs_backend backend={g,s34_work.shared_identity,g->data.sectors,true,false,s34_read,s34_write,s34_flush};
 g->tagged=g->writable=true;
 uint64_t gen=0;
 if(bs_attach(&disk863.s.block,&backend,&gen)!=BS_OK)goto rollback;
 if(pv64_mount(v,&disk863.s.block,gen,BLOCK_SHELL_OWNER,geo,true,&s34_work.shared_stream,s->nodes,n,s->runs,s->previous,r)!=PO64_OK||!v->objects.pair.id_floor){
  if(pv64_close(v)!=PO64_OK||bs_detach(&disk863.s.block,gen)!=BS_OK||!s85_master_restore())fail("132-shared-mount-retire");
  if(g->denied||g->ata.quarantined)s34_work.shared_valid=false;
  goto rollback;
 }
 s34_work.shared_generation=gen;
 arch_puts("STYLEOS SHARED132 MOUNT");field("generation",gen);field("sectors",g->data.sectors);
 field("scratch",b);field("sequence",v->objects.pair.sequence);arch_putc('\n');return true;
rollback:
 g->tagged=g->writable=false;
 for(unsigned i=0;i<3;++i)if(parts[i]&&!s132_pool_stylefs_release(3+i,parts[i],sizes[i]))fail("132-shared-rollback");
 *s=(struct pg130_scratch){0};return false;
}
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
static struct kr132_allocator s132_file_allocator(unsigned);
static struct nas133_jobs capsule133_jobs;
static struct sp133_exchanges space133_exchanges;
static void capsule133_pump(void);
static void capsule133_import_reconcile(void);
#endif
void s88_native_file_reconcile(void){
#ifdef STYLEOS_CLEAN_INSTALLED_130
 (void)nas133_jobs_reconcile(&capsule133_jobs);
 if(space133_exchanges.head){
  const struct usr_runtime *users=usr_global();const struct usr_session *session=users&&users->ready?usr_find(users,users->selected_session):0;
  const struct po64_service *fs=&s34_work.volume.objects;
  if(!session||session->state!=USR_ACTIVE||(fs->active&&fs->namespace_root&&fs->namespace_account&&fs->namespace_session))
   (void)sp133_exchange_reconcile(&space133_exchanges,fs,users);
 }
 capsule133_import_reconcile();
#endif
 ex133_context_reconcile(&s133_contexts,usr_global());
#ifdef STYLEOS_CLEAN_INSTALLED_130
 s133_retire_contexts();
 if(!ex133_context_any_scope(&s133_contexts)&&s34_work.shared_generation&&!s85_shared_close())fail("132-shared-scope-retire");
#endif
 struct nf85_service *s=&s34_work.native_files;
 struct nf89_queue *q=&s34_work.native_queue;
 if(!s->ready){
  if(!s34_work.volume.attached||!s34_work.volume.objects.active)return;
  const struct usr_runtime *u=usr_global();
  if(!u||!u->ready)return;
  if(nf85_start(s,&s34_work.volume.objects,u)!=PO64_OK)return;
#ifdef STYLEOS_CLEAN_INSTALLED_130
  if(!nf85_configure_grants(s,s132_file_allocator(6)))fail("132-file-grant-table");
#endif
  arch_puts("STYLEOS NATIVE FILE88 READY\n");
 }
 (void)nf85_reconcile(s);
 if(!q->files){
  if(!s34_work.volume.objects.active||nf89_start(q,s)!=PO64_OK)return;
#ifdef STYLEOS_CLEAN_INSTALLED_130
  if(!nf89_configure_requests(q,s132_file_allocator(7)))fail("132-file-request-table");
#endif
  arch_puts("STYLEOS NATIVE FILE90 QUEUE-READY\n");
 }
 if(!s34_work.native_streams.queue){
  if(nf102_start(&s34_work.native_streams,q)!=PO64_OK)return;
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(!capsule133_jobs.fs){
  if(nas133_jobs_start(&capsule133_jobs,&s34_work.volume.objects,usr_global(),
     (struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release})!=PO64_OK)fail("133-capsule-queue-start");
  space133_exchanges.memory=(struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release};
  arch_puts("STYLEOS CAPSULE133 QUEUE-READY\n");
 }
#endif
 (void)nf102_reconcile(&s34_work.native_streams);
 /* Cursor cancellation can release the exclusive object service. */
 (void)nf85_reconcile(s);
}
#ifdef STYLEOS_LIVE_VOLUME_44
static bool s42_load(uint64_t,uint64_t);
#ifdef STYLEOS_INSTALLED_STYLEFS
static void installed_refresh(uint64_t parent,uint64_t first){
 if(s42_load(parent,first))return;
 if(!s42_load(s130_data_root(),0))arch_puts("STYLEFS DIRECTORY UNAVAILABLE\n");
}
#endif
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
static enum po64_status reverse_commit_explorer_move(
    void *, const struct ex178_move_plan *);
static enum po64_status reverse_commit_explorer_barrier(
    void *, struct nf85_owner, struct po64_snapshot, bool *history_disabled);
#endif

/* Only the safe supervisor poll may run one bounded request. No user
 * callback or disk I/O in the trap continuation. A transaction can still
 * block the supervisor on slow I/O; not a preemptible disk worker yet. */
void s90_native_file_pump(void){
 if(!s865_executor_idle())return;
 if(s34_work.native_queue.files){
  struct nf89_queue *q=&s34_work.native_queue;
  uint64_t before=q->read97_id,write_before=q->write99_id;
  bool staged=q->write99_staged;
#ifdef STYLEOS_LIVE_VOLUME_44
  uint64_t sequence=q->files->fs->pair.sequence;
#endif
  /* The Explorer cursor exclusively owns the object workspace until
   * commit/cancel. It must still be pumped while the volume is busy. */
  if (ex133_context_has_cursor(&s133_contexts)) {
      if (!ex133_context_pump(&s133_contexts, true)) {
#ifdef STYLEOS_CLEAN_INSTALLED_130
          /* An unrelated queued edit is not an already admitted cursor. */
          (void)explorer_context_pump_with_reverse(
              &s133_contexts, false, reverse_commit_explorer_move,
              reverse_commit_explorer_barrier, &s34_work.volume);
#else
          (void)ex133_context_pump(&s133_contexts, false);
#endif
      }
  } else {
      (void)nf102_pump(&s34_work.native_streams);
#ifdef STYLEOS_CLEAN_INSTALLED_130
      /* Recoverable delete and the ordinary history barrier are production
       * semantics. Acceptance flags may add observations, never select
       * whether an ordinary delete preserves its data. */
      (void)explorer_context_pump_with_reverse(
          &s133_contexts, false, reverse_commit_explorer_move,
          reverse_commit_explorer_barrier, &s34_work.volume);
#else
      (void)ex133_context_pump(&s133_contexts, false);
#endif
  }
  native_drop_file_pump(&s133_contexts,&s34_work.native_files);
#ifdef STYLEOS_LIVE_VOLUME_44
  /* All old capabilities and Explorer rows expire after a native save.
   * Rebuild the trusted shell view, without changing the app's durable
   * completion receipt if the independent refresh fails. */
  if(q->files->fs->active&&sequence!=q->files->fs->pair.sequence){
#ifdef STYLEOS_INSTALLED_STYLEFS
   installed_refresh(s34_work.root_view.parent,s34_work.root_view.first);
#else
   struct sd64_key k=s34_key(1,'a');
   uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first;
   if(s133_explorer.op==5&&((s133_explorer.state==2&&s133_explorer.result==PO64_OK)||s133_explorer.tree.active)){
    /* Namespace commit is independent of old shell rows/diagnostic file.
     * A missing diagnostic object is not a reason to unmount valid data. */
    s34_work.token=0;
    (void)po64_grant(q->files->fs,101,&k,2,1,&s34_work.token);
    if(!s42_load(parent,first)){
     if(!s42_load(1,0))arch_puts("STYLEOS EXPLORER121 LEGACY VIEW UNAVAILABLE\n");
    }
   }else if(po64_grant(q->files->fs,101,&k,2,1,&s34_work.token)!=PO64_OK||!s42_load(parent,first)){
    (void)pv64_close(&s34_work.volume);
    arch_puts("SFS99 POSTCOMMIT VIEW UNAVAILABLE\n");
   }
#endif
  }
#endif
#if defined(STYLEOS_FILE_PROBE_94)
  if(!write_before&&q->write99_id){
   arch_puts("STYLEOS FILE99 BEGIN");field("request",q->write99_id);arch_putc('\n');
  }else if(write_before&&q->write99_id&&!staged&&q->write99_staged){
   arch_puts("STYLEOS FILE99 STAGED");field("request",write_before);arch_putc('\n');
  }else if(write_before&&!q->write99_id){
   arch_puts("STYLEOS FILE99 END");field("request",write_before);arch_putc('\n');
  }
#else
  (void)write_before;(void)staged;
#endif
#if defined(STYLEOS_FILE_PROBE_92) || defined(STYLEOS_FILE_PROBE_94)
  if(!before&&q->read97_id){
   arch_puts("STYLEOS FILE97 BEGIN");field("request",q->read97_id);arch_putc('\n');
  }else if(before&&!q->read97_id){
   arch_puts("STYLEOS FILE97 END");field("request",before);arch_putc('\n');
  }
#else
  (void)before;
#endif
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 capsule133_pump();
#endif
}
/* Trusted callers only. Queue owns copies; no app VAs or direct syscall. */
enum po64_status s90_native_file_submit(uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t token,enum nf89_op op,const uint8_t *data,size_t bytes,uint64_t *request){
 if(!s865_executor_idle())return PO64_DENIED;
 if(!s34_work.native_queue.files)return PO64_STALE;
 return nf102_submit(&s34_work.native_streams,pid,handle,root,token,op,data,bytes,request);
}
enum po64_status s90_native_file_take(uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t request,uint8_t *out,size_t capacity,size_t *bytes,enum po64_status *result){
 if(!s865_executor_idle())return PO64_DENIED;
 if(!s34_work.native_queue.files)return PO64_STALE;
 return nf89_take(&s34_work.native_queue,pid,handle,root,request,out,capacity,bytes,result);
}
enum po64_status s90_native_file_cancel(uint32_t pid,uint64_t handle,uint64_t root,uint64_t request){
 if(!s865_executor_idle())return PO64_DENIED;
 if(!s34_work.native_queue.files)return PO64_STALE;
 return nf89_cancel(&s34_work.native_queue,pid,handle,root,request);
}
_Static_assert(NF91_MAX==NF85_READ_MAX,"file ABI capacity");
_Static_assert(PO64_END+1==NF91_UNAVAILABLE,"file ABI unavailable");
enum po64_status s95_native_file_wait(uint32_t pid,uint64_t handle,uint64_t root,uint64_t id){
 if(!s34_work.native_queue.files)return PO64_STALE;
 return nf95_wait(&s34_work.native_queue,pid,handle,root,id);
}
#ifdef STYLEOS_INSTALLED_STYLEFS
static enum po64_status draft129_find(struct po64_service *,struct po64_snapshot,uint64_t,const char *,struct po64_row *);
#endif
enum po64_status s113_explorer_offer(uint32_t pid,uint64_t handle,uint64_t root,uint64_t directory){
 if(!s865_executor_idle())return PO64_DENIED;
 s88_native_file_reconcile();
 if(!s34_work.volume.attached||!s34_work.volume.objects.active)return PO64_STALE;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(ex133_context_find(&s133_contexts,pid,handle,root))return PO64_BUSY;
 struct ex112_queue *q=s133_admit_context();if(!q)return PO64_FULL;
#else
 struct ex112_queue *q=&s133_explorer;
 if(q->scope.active||q->state)return PO64_BUSY;
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
 /* Existing trusted launch call uses 1 for the visible volume root.
  * Translate only that supervisor request, not application object IDs. */
 if(directory==1)directory=s130_data_root();
#endif
 enum po64_status rc=ex111_open(&q->scope,&s34_work.volume.objects,usr_global(),pid,handle,root,directory);
 if(rc!=PO64_OK){
#ifdef STYLEOS_CLEAN_INSTALLED_130
  s133_retire_contexts();
#endif
  return rc;
 }
 rc=ex117_bind_volume(q,&s34_work.volume,s34_work.volume.objects.writable?0:s34_work.previous);
#ifdef STYLEOS_EXPLORER_DUAL_133
 if(rc==PO64_OK)rc=ex131_admit_volume(q,&s34_work.peer_volume,0,1,true);
#endif
 #ifdef STYLEOS_INSTALLED_STYLEFS
 /* Authenticated personal scope, when installed by the supervisor.
  * Legacy branch retained until the boot/login transition is complete. */
 if(rc==PO64_OK&&q->scope.fs->namespace_account){
  rc=ex153_bind_state(q,q->scope.fs->namespace_root);
  if(rc==PO64_OK)rc=ex154_bind_places(q,q->scope.fs->namespace_root);
 }else if(rc==PO64_OK&&directory==s130_data_root()){
  const struct usr_session *session=usr_find(q->scope.users,q->scope.owner.session);
  struct po64_row users,profile;
  if(session&&session->account_id==1&&
     draft129_find(q->scope.fs,q->scope.snapshot,directory,"Users",&users)==PO64_OK&&users.entry.kind==SD64_DIRECTORY&&
     draft129_find(q->scope.fs,q->scope.snapshot,users.entry.target,"1",&profile)==PO64_OK&&profile.entry.kind==SD64_DIRECTORY)
   if(ex153_bind_state(q,profile.entry.target)==PO64_OK)(void)ex154_bind_places(q,users.entry.target);
 }
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* The distinct shared-data partition is explicit media opt-in. No other
  * installation's system partitions or accounts are ever admitted here. */
 if(rc==PO64_OK&&q->scope.fs->namespace_account&&s85_shared_mount()){
  enum po64_status peer=ex131_admit_volume(q,&s34_work.shared_volume,0,1,true);
  if(peer!=PO64_OK){ex112_discard(q);s133_retire_contexts();if(!ex133_context_any_scope(&s133_contexts)&&!s85_shared_close())fail("132-shared-offer-retire");return peer;}
 }
#endif
 if(rc!=PO64_OK){ex112_discard(q);
#ifdef STYLEOS_CLEAN_INSTALLED_130
  s133_retire_contexts();
#endif
 }
 return rc;
}
enum po64_status s120_explorer_allow_edit(uint32_t pid,uint64_t handle,uint64_t root){
 if(!s865_executor_idle())return PO64_DENIED;
 struct ex112_queue *q=ex133_context_find(&s133_contexts,pid,handle,root);
 return q?ex119_allow_edit(&q->scope,pid,handle,root):PO64_DENIED;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
bool s133_space_poll_input(uint32_t pid,uint64_t handle,uint64_t root){
 const struct usr_runtime *u=usr_global();if(!u||!space133_exchanges.head)return false;
 struct nas133_live_call owner={pid,handle,root,u->selection_epoch};
 struct sp133_exchange *r=sp133_exchange_find(&space133_exchanges,&s34_work.volume.objects,u,&owner,0);
 return r&&r->phase==SP133_PENDING;
}
#endif
bool s131_explorer_poll_input(uint32_t pid,uint64_t handle,uint64_t root){
 return ex131_poll_input(ex133_context_find(&s133_contexts,pid,handle,root),pid,handle,root);
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Only decode the volume receipt after the authorized take consumed it.
 * Numerical geometry is already visible to this client; no file metadata. */
static uint64_t s87_volume_number(const uint8_t *p,unsigned n){
 uint64_t value=0;for(unsigned i=0;i<n;++i)value|=(uint64_t)p[i]<<(8*i);return value;
}
static struct {unsigned state;struct nf85_owner owner;uint8_t wire[56];struct nas133_ticket ticket;uint64_t epoch,token,index,offset,choice_revision;enum sc133_state_policy policy;bool portable,shown,state_only,detached,workspace;struct sc133_explorer_preview preview;} tea133;
static uint64_t tea133_serial;
static struct sc133_managed_install capsule133_import;
static struct sp133_pi_review workspace133_import;
static uint8_t *workspace133_path;static size_t workspace133_path_cap;
static struct sc133_state_disk_ticket capsule133_state_import;
static struct sc133_explorer_deferred tea133_deferred;
static enum po64_status tea133_request(struct ex112_queue *q,const uint8_t *p){
 struct nf85_owner o=q->scope.owner;
 if(!p||(s87_volume_number(p,4)!=1&&s87_volume_number(p,4)!=2)||s87_volume_number(p+4,4))return PO64_INVALID;
 if(!s865_system_explorer_owner(o.pid,o.session)||q->volume_selected||!q->scope.fs->namespace_account)return PO64_DENIED;
 if(tea133.state||q->state||q->search_poll)return PO64_BUSY;
 const struct usr_runtime *u=usr_global();if(!u||!u->selection_epoch||tea133_serial==UINT64_MAX)return PO64_DENIED;
 tea133.owner=o;tea133.epoch=u->selection_epoch;tea133.token=++tea133_serial;tea133.portable=s87_volume_number(p,4)==2;
 for(unsigned i=0;i<56;i++)tea133.wire[i]=p[i];tea133.state=1;return PO64_OK;
}
static void s87_volume_receipt(uint32_t pid,uint64_t ordinal,const uint8_t *p){
 unsigned version=(unsigned)s87_volume_number(p,4);
 if(ordinal==UINT64_MAX&&version==3){
  arch_puts("STYLEOS S87 CATALOG");field("pid",pid);field("count",s87_volume_number(p+56,4));arch_putc('\n');
 }else if(version==1||version==2){
  arch_puts("STYLEOS S87 VOLUME");field("pid",pid);field("slot",ordinal);
  field("count",version==1?1:s87_volume_number(p+56,4));field("writable",s87_volume_number(p+4,4));
  field("volume",s87_volume_number(p+24,8));field("visible",s87_volume_number(p+32,8));
  field("free",s87_volume_number(p+40,8));field("largest",s87_volume_number(p+48,8));arch_putc('\n');
 }
}
#endif
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#define S91_SPAN(n) prepared
static uint64_t s91_native_file_prepared(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value,uint8_t *prepared){
 (void)slot;
#else
#define S91_SPAN(n) ((uint8_t *)s865_native_data_span(slot,pid,handle,root,address,(size_t)(n)))
uint64_t s91_native_file_call(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value){
#endif
 *value=0;
 if(op>=EX113_ROW&&op<=EX153_STATE){
  struct ex112_queue *q=ex133_context_find(&s133_contexts,pid,handle,root);
  if(!q)return PO64_DENIED;
  if(op==EX135_SEARCH_POLL){if(token||address||size>1)return PO64_INVALID;return ex135_search_poll(q,pid,handle,root,size!=0);}
  if(op==EX131_PAUSE){if(address||size>1)return PO64_INVALID;return ex131_pause(q,pid,handle,root,token,size!=0);}
  if(op==EX131_CANCEL){if(address||size)return PO64_INVALID;return ex131_cancel(q,pid,handle,root,token);}
  if(op==EX131_PROGRESS){
   if(!address||size!=EX131_PROGRESS_BYTES)return PO64_INVALID;
   uint8_t *out=S91_SPAN(size);
   if(!out)return PO64_INVALID;
   return ex131_progress(q,pid,handle,root,token,out,(size_t)size);
  }
  if(op==EX153_STATE){
#ifdef STYLEOS_CLEAN_INSTALLED_130
   if(token==10){if(!address||size!=56)return PO64_INVALID;return tea133_request(q,S91_SPAN(size));}
#endif
   if(token>=7&&token<=9){
    if(!ex111_authorized(&q->scope,pid,handle,root))return PO64_DENIED;
    struct nf85_owner o=q->scope.owner;
    if(token==7){
     if(!address||size!=64)return PO64_INVALID;
     if(q->state||q->search_poll)return PO64_BUSY;
     const uint8_t *packet=S91_SPAN(size);if(!packet)return PO64_INVALID;
     return native_drop_file_request(&q->scope,&s34_work.native_files,o,packet,(size_t)size);
    }
    if(token==8){
     if(!address||size!=32)return PO64_INVALID;
     uint8_t *out=S91_SPAN(size);if(!out)return PO64_INVALID;
     return native_drop_file_take(o,out,(size_t)size);
    }
    if(address||!size)return PO64_INVALID;
    return native_drop_file_cancel(o,size);
   }
   if(token==2){if(address||size)return PO64_INVALID;return ex154_submit_places(q,pid,handle,root,value);}
   if(token==3){
    if(!address||size!=EX120_EDIT_BYTES)return PO64_INVALID;
    const uint8_t *packet=S91_SPAN(size);
    if(!packet)return PO64_INVALID;
    return ex160_submit_lookup(q,pid,handle,root,packet,(size_t)size,value);
   }
   if(token>=4&&token<=6){
    if(token==4?(address||size):(!address||size!=EX161_PATH_BYTES))return PO64_INVALID;
    const uint8_t *packet=token==4?0:S91_SPAN(size);
    if(token!=4&&!packet)return PO64_INVALID;
    return ex161_submit_path(q,pid,handle,root,(unsigned)token,packet,(size_t)size,value);
   }
   if(token>1||(token?(!address||size!=EX153_STATE_BYTES):(address||size)))return PO64_INVALID;
   const uint8_t *packet=token?S91_SPAN(size):0;
   if(token&&!packet)return PO64_INVALID;
   return ex153_submit_state(q,pid,handle,root,token!=0,packet,(size_t)size,value);
  }
  if(op==EX140_PREVIEW){
   if(token||!address||size!=EX140_REQUEST_BYTES)return PO64_INVALID;
   const uint8_t *packet=S91_SPAN(size);
   if(!packet)return PO64_INVALID;
   return ex140_submit_preview(q,pid,handle,root,packet,(size_t)size,value);
  }
  if(op==EX120_EDIT){
   if(token||!address||size!=EX120_EDIT_BYTES)return PO64_INVALID;
   const uint8_t *packet=S91_SPAN(size);
   if(!packet)return PO64_INVALID;
   return ex120_submit_edit(q,pid,handle,root,packet,(size_t)size,value);
  }
  if(op==EX120_REFRESH){
   if(token||address||size)return PO64_INVALID;
   return ex112_submit(q,pid,handle,root,6,0,value);
  }
  if(op==EX131_VOLUME_SELECT&&address&&size==8){
   const uint8_t *packet=S91_SPAN(8);
   if(!packet)return PO64_INVALID;
   return ex156_submit_select(q,pid,handle,root,token,packet,8,value);
  }
  if(op!=EX113_TAKE){
   if(address||size||(op==EX113_UP&&token))return PO64_INVALID;
   return ex112_submit(q,pid,handle,root,op==EX131_VOLUME_SELECT?EX131_VOLUME_SELECT_OP:op==EX127_PAGE?EX127_PAGE_OP:op==EX117_VOLUME?4u:(unsigned)(op-EX113_ROW+1),token,value);
  }
  if((!address)!=(!size)||(size&&size!=EX112_WIRE_BYTES&&size!=EX117_VOLUME_BYTES&&size!=EX120_RECEIPT_BYTES&&size!=EX127_PAGE_BYTES&&size!=EX151_PACKET_BYTES&&size!=EX153_STATE_BYTES&&size!=EX161_PATH_BYTES))return PO64_INVALID;
  uint8_t *out=0;
  if(size){
   out=S91_SPAN(size);
   if(!out)return PO64_INVALID;
  }
#ifdef STYLEOS_CLEAN_INSTALLED_130
  /* Terminal consumed receipts only. No path, text, file contents or password
   * data in the diagnostic serial record. */
  unsigned kind=q->op;uint64_t pending=q->id,ordinal=q->ordinal;
  enum po64_status rc=ex112_take(q,pid,handle,root,token,out,(size_t)size);
  if(pending==token&&pending&&!q->id&&kind==4&&rc==PO64_OK&&out&&size==EX117_VOLUME_BYTES)
   s87_volume_receipt(pid,ordinal,out);
  if(pending==token&&pending&&!q->id&&kind==EX131_VOLUME_SELECT_OP&&rc==PO64_OK){
   arch_puts("STYLEOS SHARED132 SELECT");field("pid",pid);field("slot",q->volume_selected);
   field("generation",q->volume?q->volume->generation:0);arch_putc('\n');
  }
  if(pending==token&&pending&&!q->id&&(kind==2||kind==3||kind==5||kind==EX154_PLACES||
      kind==EX153_STATE_LOAD||kind==EX153_STATE_SAVE||(kind==EX161_PATH&&ordinal==4))){
   arch_puts("STYLEOS SYSTEM EXPLORER RECEIPT");field("pid",pid);field("op",kind);field("status",rc);
   field("directory",q->scope.depth?q->scope.current:0);arch_putc('\n');
  }
  return rc;
#else
  return ex112_take(q,pid,handle,root,token,out,(size_t)size);
#endif
 }
 if(op>=NF102_ROPEN&&op<=NF102_WRESULT){
  if(!s34_work.native_streams.queue)return NF91_UNAVAILABLE;
  uint8_t *packet=0;
  if(op==NF102_RTAKE||op==NF102_WFEED){
   if(!address||size<=NF102_HEADER||size>NF102_PACKET_MAX)return PO64_INVALID;
   packet=S91_SPAN(size);
   if(!packet)return PO64_INVALID;
  }else if(address)return PO64_INVALID;
  return nf102_call(&s34_work.native_streams,pid,handle,root,op,token,packet,size,value);
 }
 if(op==NF93_RECEIVE){
  if(token||address||size)return PO64_INVALID;
  if(!s34_work.native_queue.files)return NF91_UNAVAILABLE;
  return nf93_receive(&s34_work.native_files,pid,handle,root,value);
 }
 if(!token||size>NF91_MAX)return PO64_INVALID;
 if(op==NF91_READ){if(address||!size)return PO64_INVALID;}
 else if(op==NF91_WRITE||op==NF91_TAKE){
  if((!address)!=(!size))return PO64_INVALID;
 }else if(op==NF91_CANCEL){if(address||size)return PO64_INVALID;}
 else return PO64_INVALID;
 uint8_t *alias=0;
 if((op==NF91_WRITE||op==NF91_TAKE)&&size){
  alias=S91_SPAN(size);
  if(!alias)return PO64_INVALID;
 }
 struct nf89_queue *q=&s34_work.native_queue;
 if(!q->files)return NF91_UNAVAILABLE;
 /* Do not use the idle-only public supervisor wrappers here: the
  * executor owns a pending receipt and has authenticated the ticket. */
 if(op==NF91_CANCEL)return nf89_cancel(q,pid,handle,root,token);
 if(op==NF91_TAKE){
  size_t bytes=0;enum po64_status result=PO64_INVALID;
  enum po64_status status=nf89_take(q,pid,handle,root,token,alias,(size_t)size,&bytes,&result);
  if(status==PO64_OK)*value=((uint64_t)bytes<<32)|(uint32_t)result;
  return status;
 }
 return nf102_submit(&s34_work.native_streams,pid,handle,root,token,
  op==NF91_READ?NF89_READ:NF89_WRITE,alias,(size_t)size,value);
}
#undef S91_SPAN
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
/* Existing wire-format bounds, not an application memory quota. Stage a
 * synchronous call while every user CPU is stopped. Validate the complete
 * destination before consuming a terminal receipt; preserve untouched tail. */
static union {
 uint8_t page[EX127_PAGE_BYTES],preview[EX151_PACKET_BYTES],state[EX153_STATE_BYTES];
 uint8_t stream[NF102_PACKET_MAX],path[EX161_PATH_BYTES],volume[EX117_VOLUME_BYTES];
} s91_wire137;
uint64_t s91_native_file_call(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value){
 *value=0;
 if(!address||!size)return s91_native_file_prepared(slot,pid,handle,root,op,token,address,size,value,0);
 if(size>sizeof s91_wire137)return PO64_INVALID;
 bool write=op==EX131_PROGRESS||op==EX113_TAKE||op==NF102_RTAKE||op==NF91_TAKE||(op==EX153_STATE&&token==8);
 uint8_t *wire=(void *)&s91_wire137;
 if(!s865_native_buffer(slot,pid,handle,root,address,0,(size_t)size,write)||
    !s865_native_copy_data(slot,pid,handle,root,address,wire,(size_t)size))return PO64_INVALID;
 uint64_t rc=s91_native_file_prepared(slot,pid,handle,root,op,token,address,size,value,wire);
 if(write&&rc==PO64_OK&&!s865_native_buffer(slot,pid,handle,root,address,wire,(size_t)size,true))fail("137-file-buffer-copy");
 volatile uint8_t *wipe=wire;for(size_t i=0;i<(size_t)size;i++)wipe[i]=0;
 return rc;
}
#endif
/* Trusted picker adapter: caller must establish user approval of exact
 * row and rights. No application call can issue or broaden a grant. */
enum po64_status s93_native_file_offer(uint32_t pid,uint64_t handle,uint64_t root,
 const struct po64_row *row,unsigned rights){
 if(!row||row->entry.kind!=SD64_FILE||!s865_executor_idle())return PO64_DENIED;
 s88_native_file_reconcile();
 if(!s34_work.native_queue.files||!s34_work.volume.objects.active)return PO64_STALE;
 return nf93_offer(&s34_work.native_files,pid,handle,root,&row->entry.key,
  row->entry.target,row->revision,rights);
}
/* Trusted picker/launcher entry, not reachable from application code.
 * Exact row and rights must already be approved by the supervisor;
 * no selection, authorization or raw path lookup occurs here.
 * Synchronous grant validates the exact underlying revision. */
enum po64_status s88_native_file_grant(uint32_t pid,uint64_t handle,uint64_t root,
 const struct po64_row *row,unsigned rights,uint64_t *token){
 if(!row||row->entry.kind!=SD64_FILE||!s865_executor_idle())return PO64_DENIED;
 s88_native_file_reconcile();
 if(!s34_work.native_files.ready||!s34_work.volume.objects.active)return PO64_STALE;
 return nf85_grant_access(&s34_work.native_files,pid,handle,root,&row->entry.key,
                          row->entry.target,row->revision,rights,token);
}
#endif
#if defined(STYLEOS_FILE_PROBE_92) && defined(STYLEOS_OWNED_SHELL_865)
enum po64_status s92_file_probe_grant(uint32_t pid,uint64_t handle,uint64_t root,uint64_t *token){
 const struct po64_row row={.entry={{.parent=3,.length=5,.name={'x','.','t','x','t'}},4,SD64_FILE},.revision=1};
 return s88_native_file_grant(pid,handle,root,&row,PO64_READ,token);
}
#endif
#if defined(STYLEOS_FILE_PROBE_94) && defined(STYLEOS_OWNED_SHELL_865)
enum po64_status s94_file_probe_offer(uint32_t pid,uint64_t handle,uint64_t root){
 const struct po64_row row={.entry={{.parent=3,.length=5,.name={'x','.','t','x','t'}},4,SD64_FILE},.revision=1};
 return s93_native_file_offer(pid,handle,root,&row,PO64_READ|PO64_WRITE);
}
#endif
#if defined(STYLEOS_FILE_PROBE_103) && defined(STYLEOS_OWNED_SHELL_865)
enum po64_status s103_file_probe_offer(uint32_t pid,uint64_t handle,uint64_t root){
 const struct po64_row row={.entry={{.parent=3,.length=5,.name={'z','.','b','i','n'}},7,SD64_FILE},.revision=1};
 return s93_native_file_offer(pid,handle,root,&row,PO64_READ|PO64_WRITE);
}
#endif
#ifndef STYLEOS_INSTALLED_STYLEFS
static void s39_read(void){
 struct po64_service *s=&s34_work.volume.objects;
 if(!s->active||s->busy||(!s34_work.token&&s34_work.observations>=2))return;
 uint64_t seen=0;
 if(po64_read(s,101,s34_work.token,s34_sink,&seen)!=PO64_OK||seen!=S34_BYTES){
  (void)pv64_close(&s34_work.volume);
  arch_puts("SFS39 UNAVAILABLE\n");return;
 }
 if(po64_read(s,202,s34_work.token,s34_sink,&seen)!=PO64_DENIED)fail("sfs39-principal");
 if(s34_work.observations<2){
  ++s34_work.observations;
  arch_puts(s34_work.observations==1?"SFS39 DESKTOP READ PASS\n":"SFS39 INPUT READ PASS\n");
 }
}
#endif
const struct dp41_view *s41_root_view(void){
 return s34_work.volume.objects.active&&s34_work.root_view.valid?&s34_work.root_view:0;
}
static bool s42_load(uint64_t parent,uint64_t first){
 struct dp41_view *v=&s34_work.root_view;
 struct po64_service *s=&s34_work.volume.objects;
 struct po64_snapshot snap;
 v->valid=false;v->count=0;v->more=false;v->selected=0;v->parent=parent;v->first=first;
 if(po64_snapshot(s,&snap)!=PO64_OK)return false;
#ifdef STYLEOS_INSTALLED_STYLEFS
 while(v->count<DP41_ROWS){
  size_t take=DP41_ROWS-v->count,n=0;
  if(take>PO64_PAGE_MAX)take=PO64_PAGE_MAX;
  if(first>UINT64_MAX-v->count||po64_children(s,snap,parent,first+v->count,
     &v->rows[v->count],take,&n)!=PO64_OK)return false;
  v->count+=(unsigned)n;
  if(n<take){v->valid=true;return true;}
 }
 struct po64_row next;
 if(first>UINT64_MAX-DP41_ROWS)return false;
 enum po64_status rc=po64_child_at(s,snap,parent,first+DP41_ROWS,&next);
 v->more=rc==PO64_OK;v->valid=v->more||rc==PO64_END;
 return v->valid;
#else
 for(unsigned i=0;i<=DP41_ROWS;i++){
  struct po64_row row;
  if(first>UINT64_MAX-i)return false;
  enum po64_status rc=po64_child_at(s,snap,parent,first+i,&row);
  if(rc==PO64_END){v->valid=true;return true;}
  if(rc!=PO64_OK)return false;
  if(i==DP41_ROWS){v->more=true;v->valid=true;return true;}
  v->rows[v->count++]=row;
 }
 return false;
#endif
}
static bool s42_page(uint64_t parent,uint64_t first){
 if(s42_load(parent,first))return true;
 (void)pv64_close(&s34_work.volume);
 arch_puts("SFS42 UNAVAILABLE\n");return true;
}
bool s43_text_supported(const struct po64_row *row){
 if(!row||row->entry.kind!=SD64_FILE||row->bytes>64u*1024u)return false;
 unsigned n=row->entry.key.length;
 if(n<4||n>SD64_NAME)return false;
 const uint8_t *p=row->entry.key.name+n-4;
 return p[0]=='.'&&(p[1]|32)=='t'&&(p[2]|32)=='x'&&(p[3]|32)=='t';
}
struct s43_copy {char *out;size_t cap,used;};
static bool s43_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct s43_copy *c=ctx;
 if(at!=c->used||n>c->cap-c->used)return false;
 for(size_t i=0;i<n;i++)c->out[c->used+i]=(char)p[i];
 c->used+=n;return true;
}
bool s43_read_text(const struct po64_row *row,char *out,size_t cap,size_t *bytes){
 if(!s41_root_view()||!out||!bytes||!s43_text_supported(row)||row->bytes>cap)return false;
 struct po64_service *s=&s34_work.volume.objects;
 struct s43_copy copy={out,cap,0};
 uint64_t token=0;
 /* Principal is the trusted diagnostic shell, not an application PID.
  * Do not expose it or the token to user mode. */
 if(po64_grant(s,303,&row->entry.key,row->entry.target,row->revision,&token)!=PO64_OK)return false;
 enum po64_status rc=po64_read(s,303,token,s43_sink,&copy);
 if(s->active&&po64_revoke(s,303,token)!=PO64_OK)return false;
 if(rc!=PO64_OK||copy.used!=row->bytes)return false;
 *bytes=copy.used;return true;
}
/* Separate principal for an explicit, exact-revision package read.
 * Scratch never belongs to Explorer or a user process. */
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static uint8_t *tea_scratch_acquire(size_t n){return s132_pool_package_allocate(n);}
static void tea_scratch_release(uint8_t *p,size_t n){if(!s132_pool_package_release(p,n))fail("132-package-scratch-release");}
#else
static uint8_t s69_package_scratch[NTP105_MAX_PACKAGE];
static uint8_t *tea_scratch_acquire(size_t n){return n&&n<=sizeof s69_package_scratch?s69_package_scratch:0;}
static void tea_scratch_release(uint8_t *p,size_t n){(void)p;(void)n;}
#endif
bool s104_use_tea_file(const struct po64_row *row,const struct ntr104_registry *registry,
 nts104_consumer consumer,void *ctx){
 if(!s41_root_view()||!row||!registry||row->entry.kind!=SD64_FILE||
    !styleos_package_size_valid(row->bytes))return false;
 struct po64_service *s=&s34_work.volume.objects;
 size_t bytes=(size_t)row->bytes;uint8_t *scratch=tea_scratch_acquire(bytes);
 if(!scratch)return false;
 uint64_t token=0;
 if(po64_grant(s,404,&row->entry.key,row->entry.target,row->revision,&token)!=PO64_OK){tea_scratch_release(scratch,bytes);return false;}
 enum ntsfs_status status=nts104_use(s,404,token,bytes,registry,scratch,bytes,consumer,ctx);
 tea_scratch_release(scratch,bytes);
 if(s->active){
  if(po64_revoke(s,404,token)!=PO64_OK)fail("tea104-stylefs-revoke");
 }else (void)pv64_close(&s34_work.volume);
 if(status!=NTSFS_OK)arch_puts("STYLEOS TEA69 STYLEFS REFUSED\n");
 return status==NTSFS_OK;
}
enum po64_status s106_install_tea_file(const struct po64_row *row,const struct ntr104_registry *registry,
 uint64_t apps_parent,unsigned *slot){
 if(!s41_root_view())return PO64_STALE;
 struct po64_service *s=&s34_work.volume.objects;
 uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first;
 if(!row||row->entry.kind!=SD64_FILE||!styleos_package_size_valid(row->bytes))return PO64_INVALID;
 size_t bytes=(size_t)row->bytes;uint8_t *scratch=tea_scratch_acquire(bytes);
 if(!scratch)return PO64_FULL;
 enum po64_status rc=nts106_install(s,registry,406,row,apps_parent,scratch,bytes,slot);
 tea_scratch_release(scratch,bytes);
 if(rc==PO64_OK){
#ifdef STYLEOS_INSTALLED_STYLEFS
  installed_refresh(parent,first);
#else
  struct sd64_key k=s34_key(1,'a');
  if(po64_grant(s,101,&k,2,1,&s34_work.token)!=PO64_OK||!s42_load(parent,first)){
   (void)pv64_close(&s34_work.volume);arch_puts("SFS106 POSTCOMMIT VIEW UNAVAILABLE\n");
  }
#endif
 }else if(!s->active)(void)pv64_close(&s34_work.volume);
 return rc;
}
enum po64_status s106_resolve_tea_file(const struct ntr104_registry *registry,
 unsigned slot,uint64_t apps_parent,struct po64_row *row){
 if(!s41_root_view())return PO64_STALE;
 struct po64_service *s=&s34_work.volume.objects;
 const struct ntr104_record *record=ntr104_at(registry,slot);
 if(!record||!styleos_package_size_valid(record->bytes))return PO64_DENIED;
 size_t bytes=record->bytes;uint8_t *scratch=tea_scratch_acquire(bytes);
 if(!scratch)return PO64_FULL;
 enum po64_status rc=nts106_resolve(s,registry,406,slot,apps_parent,scratch,bytes,row);
 tea_scratch_release(scratch,bytes);
 if(!s->active)(void)pv64_close(&s34_work.volume);
 return rc;
}
bool s69_use_tea_file(const struct po64_row *row,const struct nts_pin *pin,
 ntsfs_consumer consumer,void *ctx){
 if(!s41_root_view()||!row||!pin||row->entry.kind!=SD64_FILE||
    row->bytes!=pin->package_bytes)return false;
 struct po64_service *s=&s34_work.volume.objects;
 if(pin->package_bytes<22||pin->package_bytes>NTP_MAX_PACKAGE)return false;
 uint8_t *scratch=tea_scratch_acquire(NTP_MAX_PACKAGE);if(!scratch)return false;
 uint64_t token=0;
 if(po64_grant(s,404,&row->entry.key,row->entry.target,row->revision,&token)!=PO64_OK){tea_scratch_release(scratch,NTP_MAX_PACKAGE);return false;}
 enum ntsfs_status status=ntsfs_use(s,404,token,pin,scratch,consumer,ctx);
 tea_scratch_release(scratch,NTP_MAX_PACKAGE);
 if(s->active){
  if(po64_revoke(s,404,token)!=PO64_OK)fail("tea69-stylefs-revoke");
 }else (void)pv64_close(&s34_work.volume);
 if(status!=NTSFS_OK)arch_puts("STYLEOS TEA69 STYLEFS REFUSED\n");
 return status==NTSFS_OK;
}
#ifdef STYLEOS_LIVE_VOLUME_44
bool s44_writable(void){
 struct po64_service *s=&s34_work.volume.objects;
 return s41_root_view()&&s->writable&&!s->busy;
}
struct s44_source_ctx {const char *text;size_t bytes;};
static bool s44_source(void *ctx,uint64_t at,uint8_t *out,size_t n){
 const struct s44_source_ctx *c=ctx;
 if(at>c->bytes||n>c->bytes-at)return false;
 for(size_t i=0;i<n;i++)out[i]=(uint8_t)c->text[(size_t)at+i];
 return true;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
static bool reverse_text_boundary(struct po64_snapshot expected);
static bool reverse_text_row_matches(struct po64_service *fs,
                                     struct po64_snapshot at,
                                     const struct po64_row *expected)
{
    struct po64_row current;
    return po159_lookup(fs, at, &expected->entry.key, &current) == PO64_OK &&
           current.entry.kind == SD64_FILE &&
           current.entry.target == expected->entry.target &&
           current.revision == expected->revision &&
           current.bytes == expected->bytes;
}

static void reverse_text_saved(const struct po64_row *row, bool created)
{
    arch_puts("STYLEOS REVERSE201 TEXT SAVE");
    field("created", created);
    field("object", row->entry.target);
    field("revision", row->revision);
    field("bytes", row->bytes);
    arch_putc('\n');
}
#endif
bool s44_save_text(struct po64_row *row,const char *text,size_t bytes){
 if(!s44_writable()||!row||!text||bytes>64u*1024u||
    !s43_text_supported(row)||row->revision==UINT64_MAX)return false;
 struct po64_service *s=&s34_work.volume.objects;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 struct po64_snapshot before, after;
 if(po64_snapshot(s,&before)!=PO64_OK||
    !reverse_text_row_matches(s,before,row)||
    !reverse_text_boundary(before)||
    po64_snapshot(s,&after)!=PO64_OK||
    !reverse_text_row_matches(s,after,row))return false;
#endif
 struct s44_source_ctx source={text,bytes};
 uint64_t token=0;
 if(po64_grant_access(s,303,&row->entry.key,row->entry.target,row->revision,
                     PO64_WRITE,&token)!=PO64_OK)return false;
 enum po64_status rc=po64_write(s,303,token,bytes,s44_source,&source);
 if(rc!=PO64_OK){
  if(s->active)(void)po64_revoke(s,303,token);
  else (void)pv64_close(&s34_work.volume);
  return false;
 }
 /* A durable commit invalidates every old token. Reauthorize the independent
  * diagnostic object and rebuild the Explorer snapshot, never reuse a grant. */
 row->revision++;row->bytes=bytes;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 reverse_text_saved(row,false);
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
 installed_refresh(s34_work.root_view.parent,s34_work.root_view.first);
#else
 struct sd64_key k=s34_key(1,'a');
 uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first;
 if(po64_grant(s,101,&k,2,1,&s34_work.token)!=PO64_OK||
    !s42_load(parent,first)){
  (void)pv64_close(&s34_work.volume);
  arch_puts("SFS44 POSTCOMMIT VIEW UNAVAILABLE\n");
 }
#endif
 return true;
}
#ifdef STYLEOS_INSTALLED_STYLEFS
uint64_t s129_text_mount(void){
 struct po64_service *s=&s34_work.volume.objects;
 return s->active?s->mount_id:0;
}
/* Trusted single installed profile. Resolve actual known directories;
 * no ordinal, object ID or path supplied by an untrusted application. */
static enum po64_status draft129_find(struct po64_service *s,struct po64_snapshot snap,
 uint64_t parent,const char *name,struct po64_row *out){
 size_t len=0;while(name[len])++len;
 if(!len||len>SD64_NAME)return PO64_INVALID;
 for(uint64_t first=0;;){
  struct po64_row rows[PO64_PAGE_MAX];size_t n=0;
  enum po64_status rc=po64_children(s,snap,parent,first,rows,PO64_PAGE_MAX,&n);
  if(rc!=PO64_OK)return rc;
  for(size_t i=0;i<n;i++){
   const struct sd64_key *key=&rows[i].entry.key;
   if(key->length!=len)continue;
   size_t j=0;while(j<len&&key->name[j]==(uint8_t)name[j])++j;
   if(j==len){*out=rows[i];return PO64_OK;}
  }
  if(n<PO64_PAGE_MAX)return PO64_END;
  if(first>UINT64_MAX-n)return PO64_CORRUPT;
  first+=n;
 }
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Only a selection from the trusted shell, resolved under the active profile. */
enum po64_status s133_drop_root_scope(struct ex111_scope *scope,struct dd_endpoint e,unsigned place){
 struct po64_service *fs=&s34_work.volume.objects;
 if(!scope||place>1||!s865_executor_idle()||!fs->namespace_root||!fs->namespace_account||!s132_authenticated_session())return PO64_DENIED;
 uint64_t dir=fs->namespace_root;
 /* Only the already admitted shared-data volume, never a foreign system disk. */
 if(place){if(!s34_work.shared_generation||!s34_work.shared_volume.attached)return PO64_DENIED;fs=&s34_work.shared_volume.objects;dir=1;}
 enum po64_status rc=ex111_open(scope,fs,usr_global(),e.pid,e.generation,e.root,dir);
 if(rc==PO64_OK)rc=ex119_allow_edit(scope,e.pid,e.generation,e.root);
 if(rc!=PO64_OK)ex111_close(scope);
 return rc;
}
#endif
bool s129_new_text(bool note,const char *text,size_t bytes,struct po64_row *out,uint64_t *mount){
 if(!s44_writable()||!text||!out||!mount||bytes>64u*1024u)return false;
 struct po64_service *s=&s34_work.volume.objects;
 struct po64_snapshot snap;struct po64_row row;
 if(po64_snapshot(s,&snap)!=PO64_OK||!s->pair.id_floor||s->pair.id_floor==UINT64_MAX)return false;
 const char *const path[]={"Users","1","Документы"};
 uint64_t parent=s130_data_root();
 unsigned start=s->namespace_account?2:0;
 if(s->namespace_account){
  const struct usr_runtime *u=usr_global();
  const struct usr_session *v=u?usr_find(u,u->selected_session):0;
  if(!v||v->state!=USR_ACTIVE||v->id!=s->namespace_session||v->account_id!=s->namespace_account)return false;
 }
 for(unsigned i=start;i<3;i++){
  if(draft129_find(s,snap,parent,path[i],&row)!=PO64_OK||row.entry.kind!=SD64_DIRECTORY)return false;
  parent=row.entry.target;
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* Revalidate the actual Documents directory after the protected publication.
  * Allocate the name from the fresh id_floor, never the pre-barrier snapshot. */
 struct sd64_key directory_key=row.entry.key;
 if(!reverse_text_boundary(snap)||po64_snapshot(s,&snap)!=PO64_OK||
    !s->pair.id_floor||s->pair.id_floor==UINT64_MAX||
    po159_lookup(s,snap,&directory_key,&row)!=PO64_OK||
    row.entry.kind!=SD64_DIRECTORY||row.entry.target!=parent)return false;
#endif
 /* Automatically chosen names never replace an existing file. Try bounded
  * suffixes if a user has already used the proposed name. */
 struct sd64_key key={.parent=parent};char name[SD64_NAME+1];
 const char *prefix=note?"Заметка-":"Документ-";
 bool vacant=false;
 for(unsigned attempt=0;attempt<32;attempt++){
  uint64_t serial=s->pair.id_floor+1;
  if(serial>UINT64_MAX-attempt)return false;
  serial+=attempt;
  unsigned n=0;while(prefix[n]){name[n]=prefix[n];++n;}
  char digits[20];unsigned used=0;
  do{digits[used++]=(char)('0'+serial%10);serial/=10;}while(serial);
  while(used)name[n++]=digits[--used];
  name[n++]='.';name[n++]='t';name[n++]='x';name[n++]='t';name[n]=0;
  enum po64_status rc=draft129_find(s,snap,parent,name,&row);
  if(rc==PO64_END){
   key.length=(uint16_t)n;for(unsigned i=0;i<n;i++)key.name[i]=(uint8_t)name[i];
   vacant=true;break;
  }
  if(rc!=PO64_OK)return false;
 }
 if(!vacant)return false;
 struct s44_source_ctx source={text,bytes};
 if(po64_create_file(s,snap,&key,bytes,bytes?s44_source:0,bytes?&source:0,&row)!=PO64_OK)return false;
 *out=row;*mount=snap.mount;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 reverse_text_saved(&row,true);
#endif
 installed_refresh(s34_work.root_view.parent,s34_work.root_view.first);
 return true;
}
#endif
#endif
#ifdef STYLEOS_LIVE_VOLUME_46
/* Private diagnostic fixture: IDs 1..4 provisioned; new IDs use the
 * high half and next committed sequence. Not a general rollback-safe allocator. */
static struct {
 unsigned op,n;
 uint64_t parent;
 struct po64_snapshot snap;
 struct po64_row row;
 char name[SD64_NAME+1];
 const char *message;
} s46;
void s46_cancel(void){s46.op=0;s46.n=0;s46.name[0]=0;s46.message=0;}
const char *s46_footer(void){
#ifdef STYLEOS_LIVE_VOLUME_50
 if(s46.op==4)return "Установить одобренное приложение? Enter / Esc";
#endif
 if(s46.op==3)return "Удалить файл? Enter — да, Esc — отмена";
 if(s46.op==1||s46.op==2)return s46.n?s46.name:"Введите имя — Enter / Esc";
#ifdef STYLEOS_LIVE_VOLUME_50
 return s46.message?s46.message:"Ctrl+I — установить / Ctrl+N / Ctrl+R / Del";
#else
 return s46.message?s46.message:"Ctrl+N — создать / Ctrl+R — имя / Del";
#endif
}
static bool s46_begin(unsigned op){
 const struct dp41_view *v=s41_root_view();
 if(!v||!s44_writable())return false;
 s46_cancel();
 if(op!=1&&(!v->count||v->selected>=v->count||
    v->rows[v->selected].entry.kind!=SD64_FILE
#ifndef STYLEOS_INSTALLED_STYLEFS
    ||v->rows[v->selected].entry.target==2
#endif
    )){
  s46.message="Выберите обычный файл";return true;
 }
 if(po64_snapshot(&s34_work.volume.objects,&s46.snap)!=PO64_OK)return false;
 s46.parent=v->parent;
 if(op!=1)s46.row=v->rows[v->selected];
 s46.op=op;
 return true;
}
bool s46_begin_create(void){return s46_begin(1);}
#ifdef STYLEOS_LIVE_VOLUME_50
/* Only the root's separately provisioned Apps directory is accepted.
 * No arbitrary destination from user mode. Contents never establish trust. */
static enum po64_status apps107(struct po64_service *s,struct po64_snapshot snap,uint64_t *id){
 uint64_t root=s->namespace_root?s->namespace_root:1;
 const struct sd64_key key={.parent=root,.length=4,.name="Apps"};
 for(uint64_t i=0;i<s->node_cap;++i){
  struct po64_row row;enum po64_status rc=po64_child_at(s,snap,root,i,&row);
  if(rc!=PO64_OK)return rc;
  int cmp=sd64_compare(&row.entry.key,&key);
  if(!cmp){
   if(row.entry.kind!=SD64_DIRECTORY)return PO64_DENIED;
   *id=row.entry.target;return PO64_OK;
  }
  if(cmp>0)return PO64_END;
 }
 return PO64_END;
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
static enum po64_status s132_start_apps_parent(uint64_t *out){
 struct po64_service *s=&s34_work.volume.objects;struct po64_snapshot snap;
 if(!out||!s132_authenticated_session()||!s->namespace_root)return PO64_DENIED;
 enum po64_status rc=po64_snapshot(s,&snap);return rc==PO64_OK?apps107(s,snap,out):rc;
}
#endif
#endif
static bool s46_commit(uint64_t protected_id){
 struct po64_service *s=&s34_work.volume.objects;
 unsigned op=s46.op;
 enum po64_status rc=PO64_DENIED;
 if(!s44_writable()||s34_work.root_view.parent!=s46.parent||
    (op!=1&&s46.row.entry.target==protected_id)
#ifdef STYLEOS_INSTALLED_STYLEFS
    ||(op!=1&&s129_text_protected(s46.row.entry.target))
#endif
    ){
  s46_cancel();s46.message="Операция запрещена";arch_puts("SFS46 REFUSED\n");return true;
 }
#ifdef STYLEOS_LIVE_VOLUME_50
 if(op==4){
  struct po64_snapshot snap;uint64_t parent=0;unsigned slot=0;
  rc=po64_snapshot(s,&snap);
  if(rc==PO64_OK&&(snap.mount!=s46.snap.mount||snap.sequence!=s46.snap.sequence))rc=PO64_STALE;
  if(rc==PO64_OK)rc=apps107(s,snap,&parent);
  if(rc==PO64_OK)rc=s106_install_approved(&s46.row,parent,&slot);
  s46_cancel();
  if(!s->active)(void)pv64_close(&s34_work.volume);
  s46.message=rc==PO64_OK?"Приложение установлено":"Установка не выполнена";
  arch_puts(rc==PO64_OK?"STYLEOS TEA107 INSTALL PASS\n":"STYLEOS TEA107 INSTALL REFUSED\n");
  return true;
 }
#endif
 struct sd64_key key={.parent=s46.parent,.length=(uint16_t)s46.n};
 for(unsigned i=0;i<s46.n;i++)key.name[i]=(uint8_t)s46.name[i];
 if(op==1){
#ifdef STYLEOS_LIVE_VOLUME_50
  if(sd64_key_valid(&key))rc=po64_create_empty(s,s46.snap,&key,0);
#else
  if(s46.snap.sequence<UINT64_C(0x7fffffffffffffff)&&sd64_key_valid(&key))
   rc=po64_create_empty(s,s46.snap,&key,UINT64_C(0x8000000000000000)|(s46.snap.sequence+1));
#endif
 }else if(op==2&&sd64_key_valid(&key)){
  rc=po64_change_file(s,s46.snap,&s46.row,&key);
 }else if(op==3)rc=po64_change_file(s,s46.snap,&s46.row,0);
 uint64_t parent=s46.parent;
 s46_cancel();
 if(rc!=PO64_OK){
  if(!s->active)(void)pv64_close(&s34_work.volume);
  s46.message="Операция не выполнена";arch_puts("SFS46 REFUSED\n");return true;
 }
#ifdef STYLEOS_INSTALLED_STYLEFS
 installed_refresh(parent,0);
#else
 struct sd64_key diagnostic=s34_key(1,'a');
 if(po64_grant(s,101,&diagnostic,2,1,&s34_work.token)!=PO64_OK||
    !s42_load(parent,0)){
  (void)pv64_close(&s34_work.volume);
  arch_puts("SFS46 POSTCOMMIT VIEW UNAVAILABLE\n");
 }
#endif
 s46.message=op==1?"Файл создан":op==2?"Имя изменено":"Файл удалён";
 arch_puts(op==1?"SFS46 CREATE PASS\n":op==2?"SFS46 RENAME PASS\n":"SFS46 DELETE PASS\n");
 return true;
}
bool s46_input(unsigned key,unsigned mods,uint32_t cp,uint64_t protected_id){
 if(s46.op){
  if(key==0x01){s46_cancel();return true;}
  if(!mods&&(key==0x1c||key==0x11c))return s46_commit(protected_id);
  if(s46.op==3||s46.op==4)return true;
  if(!mods&&key==0x0e){if(s46.n)s46.name[--s46.n]=0;return true;}
  if(!(mods&(DESK_CTRL|DESK_ALT))&&cp>=32&&cp<127&&cp!='/'&&cp!='\\'&&s46.n<SD64_NAME){
   s46.name[s46.n++]=(char)cp;s46.name[s46.n]=0;
  }
  return true;
 }
#ifdef STYLEOS_LIVE_VOLUME_50
 if(mods==DESK_CTRL&&key==0x17){
  if(!s46_begin(4))return false;
  if(s46.op==4)arch_puts("STYLEOS TEA107 INSTALL ARMED\n");
  return true;
 }
#endif
 if(mods==DESK_CTRL&&key==0x31)return s46_begin(1);
 if(mods==DESK_CTRL&&key==0x13)return s46_begin(2);
 if(!mods&&key==0x153)return s46_begin(3);
 return false;
}
#endif
#ifdef STYLEOS_INSTALLED_STYLEFS
/* Opening an exact package selects the source in the trusted modal.
 * No signature check or staging until an explicit wizard action. */
#ifdef STYLEOS_CLEAN_INSTALLED_130
static bool s132_update_actor(struct s130_pool_workspace *,bool select);
#endif
static bool s130_open_preview(const struct po64_row *selected){
 const struct sd64_key *k=&selected->entry.key;
 static const char suffix[]=".supdate";
 if(k->length<sizeof suffix||k->length>SD64_NAME)return false;
 for(unsigned i=0;i<sizeof suffix-1;i++)
  if(k->name[k->length-(sizeof suffix-1)+i]!=(uint8_t)suffix[i])return false;
 struct po64_service *fs=&s34_work.volume.objects;
 struct po64_snapshot snap;struct po64_row folder,exact;
 if(po64_snapshot(fs,&snap)!=PO64_OK||
    draft129_find(fs,snap,s130_data_root(),
#ifdef STYLEOS_CLEAN_INSTALLED_130
                  "Загрузки",
#else
                  "Обновления",
#endif
                  &folder)!=PO64_OK||
    folder.entry.kind!=SD64_DIRECTORY||folder.entry.target!=k->parent||
    s34_work.root_view.parent!=k->parent)return false;
 if(s34_work.guard.pool_mode){
  struct s130_pool_workspace *p=&s130_private.pool;
  const struct pg130_boot_context *ctx=installed_pool_boot_context();
  struct sd64_key display=*k;display.parent=1;
#ifdef STYLEOS_CLEAN_INSTALLED_130
  p->selected_valid=p->approved=false;
  if(!s132_update_actor(p,true)){
   s46.message="Обновление доступно администратору";
   arch_puts("STYLEOS POOL WIZARD USER DENIED\n");return true;
  }
#endif
  bool ok=ctx&&!p->uncertain&&!p->published_build&&s865_executor_idle()&&
          desk_update_open(&display,ctx->build);
  if(ok){p->selected=*selected;p->selected_valid=true;p->approved=false;}
  s46.message=ok?"Открыт мастер обновлений":"Мастер обновлений недоступен";
  if(!ok)arch_puts("STYLEOS POOL WIZARD OPEN REFUSED\n");
  return true;
 }
 char name[SD64_NAME+1];
 for(unsigned i=0;i<k->length;i++)name[i]=(char)k->name[i];
 name[k->length]=0;
 struct sd64_key source=*k;source.parent=1;
 struct iu_view view;
 bool ok=s865_executor_idle()&&
    draft129_find(fs,snap,k->parent,name,&exact)==PO64_OK&&
    exact.entry.kind==SD64_FILE&&exact.entry.target==selected->entry.target&&
    exact.revision==selected->revision&&exact.bytes==selected->bytes&&
    sd64_compare(&exact.entry.key,k)==0&&s130_read_update_view(&view)&&
    desk_update_open(&source,view.state.active_build);
 s46.message=ok?"Открыт мастер обновлений":"Мастер обновлений недоступен";
 if(!ok)arch_puts("STYLEOS AB WIZARD OPEN REFUSED\n");
 return true;
}
#endif
bool s42_select(unsigned row,bool open){
 struct dp41_view *v=&s34_work.root_view;
 if(!s41_root_view()||row>=v->count)return false;
 if(open&&s34_work.volume.objects.busy)return true;
 v->selected=row;
 if(!open)return true;
 if(v->rows[row].entry.kind==SD64_FILE){
#ifdef STYLEOS_INSTALLED_STYLEFS
  if(s130_open_preview(&v->rows[row]))return true;
#endif
  if(s43_text_supported(&v->rows[row]))(void)s43_open_editor(&v->rows[row]);
  else (void)s865_launch_native_file(&v->rows[row]);
  return true;
 }
 if(v->rows[row].entry.kind!=SD64_DIRECTORY)return true;
 uint64_t id=v->rows[row].entry.target;
 bool changed=s42_page(id,0);
 if(v->valid)arch_puts("SFS42 ENTER DIRECTORY\n");
 return changed;
}
bool s42_navigate(unsigned key){
 struct dp41_view *v=&s34_work.root_view;
 if(!s41_root_view())return false;
 if(s34_work.volume.objects.busy&&(key==0x1c||key==0x11c||key==0x0e||key==0x149||key==0x151))return true;
 switch(key){
 case 0x148:if(v->selected)v->selected--;return true;
 case 0x150:if(v->selected+1<v->count)v->selected++;return true;
 case 0x1c:case 0x11c:return s42_select(v->selected,true);
 case 0x0e:
  {uint64_t parent=0;struct po64_snapshot snap;
   struct po64_service *s=&s34_work.volume.objects;
   if(po64_snapshot(s,&snap)!=PO64_OK||po132_directory_parent(s,snap,v->parent,&parent)!=PO64_OK)return false;
   bool changed=s42_page(parent,0);
   if(v->valid)arch_puts("SFS42 UP DIRECTORY\n");
   return changed;}
 case 0x149:if(v->first>=DP41_ROWS)return s42_page(v->parent,v->first-DP41_ROWS);return false;
 case 0x151:if(v->more&&v->first<=UINT64_MAX-DP41_ROWS)return s42_page(v->parent,v->first+DP41_ROWS);return false;
 default:return false;
 }
}
#ifdef STYLEOS_INSTALLED_STYLEFS
/* The probe has read-only physical authority. Non-null deny-only callbacks
 * permit pc130 to assess the redundant journal's structural write eligibility
 * without performing any write. Actual writes are only admitted below after
 * exact cold matching and restricted to the normal guarded POOL backend. */
static bool s130_probe_no_write(void *ctx,uint64_t lba,const uint8_t p[512]){
 (void)ctx;(void)lba;(void)p;return false;
}
static bool s130_probe_no_flush(void *ctx){(void)ctx;return false;}
/* A recovery reset is NOT a remount or an I/O retry. Only a completely
 * retired supervisor with a still-clean ATA transport may use it. If an
 * operation is in doubt or the controller is quarantined, refuse rather
 * than issue a new command. Cold external restart remains necessary then. */
static bool s130_block_retired(const struct bs_service *b){
 if(b->busy)return false;
 for(unsigned i=0;i<bs_device_capacity(b);i++)if(bs_device_at(b,i)->generation)return false;
 for(unsigned i=0;i<bs_grant_capacity(b);i++)if(bs_grant_at(b,i)->token)return false;
 return true;
}
bool s130_wizard_pool_recovery(void){
 const struct s34_guard *g=&s34_work.guard;
 const struct s130_pool_workspace *p=&s130_private.pool;
 return g->pool_mode&&p->uncertain;
}
static bool s130_pool_recovery_retired(void){
 const struct s130_pool_workspace *p=&s130_private.pool;
 const struct pv64_volume *v=&s34_work.volume;
 const struct pv64_volume *w=&p->work.volume;
 return s130_wizard_pool_recovery()&&!v->attached&&!v->objects.active&&
    !v->objects.busy&&!v->objects.reader&&!v->objects.writer&&
    !w->attached&&!w->objects.active&&!w->objects.busy&&!w->objects.reader&&!w->objects.writer&&
    !p->work.writer.active&&s130_block_retired(&disk863.s.block)&&
    s130_block_retired(&p->work.block);
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
extern void desk132_end_profile(void);
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
/* Only Q35 TCG: existing shell fixture attests the board, FADT and live
 * LPC PMBASE must agree. QEMU PM1_CNT SLP_TYP=0 means guest shutdown.
 * No AML evaluation, no generic hardware support, no PCI reprogramming. */
static uint16_t s132_power_port(void){
 if(!shell_fixture863()||!same_cache(&shell_cache863)||!s865_executor_idle())return 0;
 uint32_t old=in32(0xcf8),base=cfg(31,0,0x40),control=cfg(31,0,0x44);out32(0xcf8,old);
 uint16_t port=0;
 if(in32(0xcf8)!=old||!acpi806_q35_power_plan(acpi806_pm1_capture(),base,control,&port))return 0;
 return port;
}
static bool s132_power_ready;
bool s132_power_available(void){return s132_power_ready;}
/* Preflight all native owners before changing any session. Only the
 * signed system Explorer at an exact completed input wait is admitted. */
/* The parked records live in an independently owned PM132 table. Reserve
 * storage before retiring the current profile; reclaim on cancellation or
 * after the exact process is resumed/retired. */
static struct ex132_park *s132_park_records(struct kr132_table *t){return t->data;}
static size_t s132_park_count(struct kr132_table *t){
 size_t n=0;for(unsigned i=0;i<t->capacity;i++)if(s132_park_records(t)[i].owner.pid)++n;
 return n;
}
static void s132_park_receipt(struct kr132_table *t){
 if(t!=s132_pool_park_table())fail("132-park-storage");
 arch_puts("STYLEOS PM132 PARK TABLE");field("capacity",t->capacity);field("used",s132_park_count(t));arch_putc('\n');
}
static bool s132_terminal_apps_ready(const struct usr_runtime *u,bool confirmed){
 const struct nwc_service *n=nwc_global();
 if(!u||!n||!native_accounting()||s46.op)return false;
 struct kr132_table *parks=s132_pool_park_table();if(!parks)return false;
 size_t count=0,locked_count=0,active_scopes=0;
 for(size_t i=0;i<usr_owner_capacity(u);i++){
  const struct usr_owner *o=&usr_owner_records_const(u)[i];if(!o->pid)continue;
  if(!confirmed)return false;
  const struct pr_entry *p=pr_find(pr_global(),o->pid);
  const struct usr_session *s=usr_find(u,o->session_id);
  if(!p||!s||p->scheduler_handle!=o->scheduler_handle||
     !s865_system_explorer_owned(o->pid,o->session_id,false)||
     !s865_input_parked(o->pid,o->scheduler_handle,p->page_root))return false;
  if(s->state==USR_ACTIVE){
   struct ex132_park saved;struct ex112_queue *ex=ex133_context_find(&s133_contexts,o->pid,o->scheduler_handle,p->page_root);
   if(!ex||s->id!=u->selected_session||ex133_context_capture(ex,&saved)!=PO64_OK||saved.owner.pid!=o->pid||
      saved.owner.handle!=o->scheduler_handle||saved.owner.root!=p->page_root||saved.owner.session!=s->id||saved.account!=s->account_id)return false;
   ++active_scopes;
  }else if(s->state==USR_LOCKED){
   unsigned matches=0;
   for(size_t j=0;j<parks->capacity;j++){
    const struct ex132_park *a=&s132_park_records(parks)[j];
    if(a->owner.pid==o->pid&&a->owner.session==s->id&&a->owner.handle==o->scheduler_handle&&
       a->owner.root==p->page_root&&a->account==s->account_id)++matches;
   }
   if(matches!=1)return false;
   ++locked_count;
  }else return false;
  unsigned ports=0;
  for(unsigned j=0;j<nwc_capacity(n);j++)if(nwc_records_const(n)[j].owner_pid==o->pid){
   const struct nwc_port *port=&nwc_records_const(n)[j];
   if(!port->window_id||port->session_id!=o->session_id||port->scheduler_handle!=o->scheduler_handle||port->user_root!=p->page_root)return false;
   ++ports;
  }
  if(ports!=1)return false;
  ++count;
 }
 return locked_count==s132_park_count(parks)&&count==nwc_port_count(n)&&count==pr_snapshot(pr_global(),0,0,true)&&ex133_context_active_count(&s133_contexts)==active_scopes;
}
static void s132_terminal_apps_retire(struct usr_runtime *u){
 /* No input or dispatch between preflight, durable flush and retirement. */
 struct kr132_table *parks=s132_pool_park_table();if(!parks)fail("132-park-storage");
 for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid){
  struct usr_owner o=usr_owner_records_const(u)[i];
  if(s865_native_stop(o.pid,o.scheduler_handle,true)!=PS_OK)fail("132-terminal-app-retire");
  for(size_t j=0;j<parks->capacity;j++)if(s132_park_records(parks)[j].owner.pid==o.pid)
   kr132_zero(&s132_park_records(parks)[j],sizeof(struct ex132_park));
  arch_puts("STYLEOS USER EXPLORER132 TERMINAL");field("pid",o.pid);field("session",o.session_id);arch_putc('\n');
 }
 kr132_reclaim(parks,sizeof(struct ex132_park));s132_park_receipt(parks);
 if(parks->capacity||nwc_port_count(nwc_global())||ex133_context_any_scope(&s133_contexts)||!native_accounting()||!native_audit(0))fail("132-terminal-app-cleanup");
}

#endif
static bool s130_terminal_installed_confirmed(bool allow_parked,bool poweroff){
#ifndef STYLEOS_CLEAN_INSTALLED_130
 (void)allow_parked;if(poweroff)return false;
#endif
 s863_shell_guard();
#ifdef STYLEOS_CLEAN_INSTALLED_130
 uint16_t power_port=poweroff?s132_power_port():0;
 if(poweroff&&!power_port)return false;
#endif
 struct s34_guard *g=&s34_work.guard;
 struct po64_service *fs=&s34_work.volume.objects;
 struct nf89_queue *q=&s34_work.native_queue;
 /* Q35/TCG only: same admitted single-CPU shell and storage platform.
  * A live application or uncommitted I/O must never be interrupted. */
 if(!shell_fixture863()||!same_cache(&shell_cache863)||!s865_executor_idle()||
    desk_sessions_has_unsaved(desk_sessions_global())||
    !g->tagged||!g->writable||g->denied||g->pool_probe||g->pool_worker||g->journal_only||g->update_scope||
    !g->ata.bound||g->ata.busy||g->ata.pending_flush||g->ata.quarantined||
    fs->busy||fs->reader||fs->writer||fs->copy||
    disk863.s.block.busy||s34_work.native_files.busy||q->busy||
    q->read97_id||q->write99_id||ex133_context_busy(&s133_contexts)||
    s34_work.native_streams.write.state!=NF100_IDLE||
    s34_work.native_streams.read.state!=NF101_IDLE)return false;
#ifndef STYLEOS_CLEAN_INSTALLED_130
 if(nwc_port_count(nwc_global())||s133_explorer.scope.active)return false;
#endif
 bool recovery=s130_wizard_pool_recovery();
 if(recovery?!s130_pool_recovery_retired():(!fs->active||!fs->writable))return false;
 for(unsigned i=0;i<nf89_capacity(q);i++)if(nf89_at(q,i)->state==NF89_PENDING)return false;
 if(poweroff&&recovery)return false;
 if(recovery){
  if(nwc_port_count(nwc_global())||ex133_context_any_scope(&s133_contexts))return false;
  for(unsigned i=0;i<nf85_grant_capacity(&s34_work.native_files);i++)if(nf85_grant_at(&s34_work.native_files,i)->token)return false;
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 struct usr_runtime *users=(struct usr_runtime*)usr_global();
 if(!recovery&&(!s132_configured||!native_audit(0)||!native_drop_file_idle()||
    os132_machine_storage_ready_extra(&s34_work.volume,users,allow_parked,s34_work.shared_generation?&s34_work.shared_volume:0)!=PO64_OK||
    !s132_terminal_apps_ready(users,allow_parked)))return false;
#endif
 g->live->ops=0;
 if(!s34_live(g)||!s34_begin(g,S34_FLUSH,0)||!ata48_sync_clean(&g->ata)||
    g->ata.pending_flush||g->ata.quarantined||
    !same_cache(&shell_cache863)||!shell_fixture863())return false;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(poweroff&&s132_power_port()!=power_port)return false;
 if(!recovery){
  s132_terminal_apps_retire(users);
  if(!s85_shared_close())fail("132-terminal-shared-retire");
  if(os132_machine_retire_confirmed(&s34_work.volume,users,allow_parked)!=PO64_OK||!s130_block_retired(&disk863.s.block))fail("132-restart-retire");
  g->tagged=g->writable=false;
 }
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(poweroff){
  /* Preserve only the defined SCI enable bit, not stale sleep type or
   * reserved/control bits. No I/O follows the terminal request. */
  uint16_t sci=in16(power_port)&1u;
  arch_puts("STYLEOS S863 POWEROFF REQUEST Q35\n");
  out16(power_port,(uint16_t)(sci|0x2000u));arch_halt();return false;
 }
#endif
 /* ICH9 RST_CNT in the QEMU Q35 model, not an arbitrary physical
  * hardware port or firmware callback. Guest initiates the actual reset.
  * No further disk I/O if the reset request does not complete. */
 if(recovery)arch_puts("STYLEOS POOL RECOVERY RESTART\n");
 arch_puts("STYLEOS S863 RESET REQUEST Q35\n");
 __asm__ volatile("outb %0,%1"::"a"((uint8_t)0x06),"Nd"((uint16_t)0xcf9):"memory");
 arch_halt();
 return false;
}
bool s130_reboot_installed(void){return s130_terminal_installed_confirmed(false,false);}
#ifdef STYLEOS_CLEAN_INSTALLED_130
static uint64_t s132_generation,s132_sequence;
static struct pv64_geometry s132_geometry;
/* Defaults are obtained from the durable setup record before narrowing
 * the mount. Personal settings can affect presentation, never authorization. */
static struct sp132_preferences s132_defaults;
static struct ac132_gate s132_gate;
static const struct desktop_surface *s132_surface;
static char s132_name[AC132_NAME_MAX+1];static uint32_t s132_name_sid;
static enum ac132_role s132_role;
/* Only the supervisor-authenticated selection can authorize the source.
 * Account, session, profile and selection epoch must all remain unchanged. */
static bool s132_update_actor(struct s130_pool_workspace *p,bool select){
 const struct usr_runtime *u=usr_global();
 struct po64_service *fs=&s34_work.volume.objects;
 uint32_t sid=s132_authenticated_session();
 if(!p||!u||!sid||sid!=s132_name_sid||s132_role!=AC132_ADMIN||
    !fs->namespace_root||!fs->namespace_parent||!fs->namespace_account)return false;
 if(select){p->selected_profile=fs->namespace_root;p->selected_parent=fs->namespace_parent;
  p->selected_account=fs->namespace_account;p->selected_session=sid;p->selected_epoch=u->selection_epoch;return true;}
 return p->selected_profile==fs->namespace_root&&p->selected_parent==fs->namespace_parent&&
        p->selected_account==fs->namespace_account&&p->selected_session==sid&&p->selected_epoch==u->selection_epoch;
}
static uint32_t s132_authenticated_session(void){
 return s132_configured?os132_bound_session(&s34_work.volume.objects,usr_global()):0;
}
const char *s132_profile_name(void){
 uint32_t sid=s132_authenticated_session();return sid&&sid==s132_name_sid?s132_name:0;
}
/* Setup owns input until the durable account is ready; no fabricated locale. */
bool s132_profile_keyboard(bool *russian){
 struct po64_service *fs=&s34_work.volume.objects;
 if(!russian||!s865_executor_idle()||!s132_authenticated_session()||!sp132_valid(&s132_defaults))return false;
 struct sp132_preferences prefs;struct sp132_receipt receipt;
 enum po64_status rc=sp132_profile_read(fs,&prefs,&receipt);
 if(rc==PO64_END)prefs=s132_defaults;
 else if(rc!=PO64_OK)return false;
 *russian=prefs.keyboard==SP132_RU;return true;
}
bool s132_profile_save_keyboard(bool russian){
 struct po64_service *fs=&s34_work.volume.objects;
 if(!s865_executor_idle()||!s132_authenticated_session()||!sp132_valid(&s132_defaults))return false;
 struct sp132_preferences prefs;struct sp132_receipt receipt;
 enum po64_status rc=sp132_profile_read(fs,&prefs,&receipt);
 if(rc==PO64_END)prefs=s132_defaults;
 else if(rc!=PO64_OK)return false;
 prefs.keyboard=russian?SP132_RU:SP132_EN;
 if(sp132_profile_commit(fs,receipt,&prefs)!=PO64_OK)return false;
 /* The new record can change directory ordering. Refresh the shell's
  * existing view without moving it into a different namespace. */
 if(s34_work.root_view.valid&&!s42_load(s34_work.root_view.parent,s34_work.root_view.first))return false;
 return true;
}
static void s132_setup_draw(const struct desktop_surface *s,const char *title,const char *value,const char *hint){
 if(desk_setup_screen_132(s,title,value,hint)!=(size_t)s->width*s->height)fail("132-setup-render");
}
static unsigned s132_setup_key(void){
 for(;;){struct desk_event e={0};if(!desk_input_next(&e)){__asm__ volatile("pause");continue;}
  if(!e.mouse&&e.key==DESK_KEY_LANGUAGE)return e.key;
  if(!e.mouse&&!(e.modifiers&(DESK_CTRL|DESK_ALT)))return e.key|((e.modifiers&DESK_SHIFT)?0x400u:0);
 }
}
/* Only the supervisor consumes lock-screen input. Mouse hit boxes are
 * shared with the renderer; no event reaches the parked desktop. */
enum { S132_LOCK_SWITCH=0x500, S132_LOCK_RESTART=0x501, S132_LOCK_POWEROFF=0x502 };
static unsigned s132_lock_key(const struct desktop_surface *s,struct desk_lock_132 *v,unsigned *buttons){
 for(;;){struct desk_event e={0};if(!desk_input_next(&e)){__asm__ volatile("pause");continue;}
  if(e.mouse){int ox=v->pointer_x,oy=v->pointer_y,x=ox+e.dx,y=oy+e.dy;
   v->pointer_x=x<0?0:x>=(int)s->width?(int)s->width-1:x;
   v->pointer_y=y<0?0:y>=(int)s->height?(int)s->height-1:y;
   (void)desk_lock_move_132(s,v,ox,oy);
   enum desk_welcome_action action=DESK_WELCOME_NONE;
   if((e.buttons&1)&&!(*buttons&1))action=desk_lock_hit_132(s,v->pointer_x,v->pointer_y,v->can_switch,v->can_poweroff);
   *buttons=e.buttons;
   if(action==DESK_WELCOME_ENTER)return 0x1c;
   if(action==DESK_WELCOME_SWITCH)return S132_LOCK_SWITCH;
   if(action==DESK_WELCOME_RESTART)return S132_LOCK_RESTART;
   if(action==DESK_WELCOME_POWEROFF)return S132_LOCK_POWEROFF;
  }else if(e.key==DESK_KEY_LANGUAGE)return e.key;
  else if(!(e.modifiers&(DESK_CTRL|DESK_ALT))){
   if(!e.modifiers&&e.key==0x3c&&v->can_switch)return S132_LOCK_SWITCH;
   return e.key|((e.modifiers&DESK_SHIFT)?0x400u:0);
  }
 }
}
/* Terminal action from the ordinary desktop or chooser. Only an explicit
 * confirmation can close other parked sessions; live owners remain refused. */
bool s132_request_restart(void){
 const struct usr_runtime *u=usr_global();bool parked=false,apps=false;
 if(!s132_surface||!u||!u->ready)return false;
 for(size_t i=0;i<u->session_capacity;i++)if(u->sessions[i].id&&u->sessions[i].id!=u->selected_session){parked=true;break;}
 for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid){apps=true;break;}
 if(parked||apps){
  s132_setup_draw(s132_surface,"Перезагрузка",parked?"Другие сеансы будут завершены":"Приложения будут закрыты","Enter - подтвердить, Esc - отмена");
  arch_puts(parked?"STYLEOS USER VIEW132 PARKED_RESTART\n":"STYLEOS USER VIEW132 APPS_RESTART\n");
  for(;;){unsigned k=s132_setup_key();if(k==1)return false;if(k==0x1c||k==0x11c)break;}
 }
 return s130_terminal_installed_confirmed(parked||apps,false);
}
bool s132_request_poweroff(void){
 const struct usr_runtime *u=usr_global();bool parked=false;
 if(!s132_surface||!u||!u->ready||!s132_power_available()||!s132_power_port())return false;
 for(size_t i=0;i<u->session_capacity;i++)if(u->sessions[i].id&&u->sessions[i].id!=u->selected_session){parked=true;break;}
 if(desk_terminal_screen_132(s132_surface,"Завершение работы",parked?"Другие сеансы будут завершены":"Выключить компьютер?","Enter - подтвердить, Esc - отмена")!=(size_t)s132_surface->width*s132_surface->height)fail("132-power-render");
 arch_puts(parked?"STYLEOS USER VIEW132 PARKED_POWEROFF\n":"STYLEOS USER VIEW132 POWEROFF\n");
 for(;;){unsigned k=s132_setup_key();if(k==1)return false;if(k==0x1c||k==0x11c)break;}
 return s130_terminal_installed_confirmed(true,true);
}
static uint8_t s132_setup_choice(const struct desktop_surface *s,const char *title){
 s132_setup_draw(s,title,"1: RU    2: EN","Нажмите 1 или 2");
 arch_puts("STYLEOS USER VIEW132 CHOICE\n");
 for(;;){unsigned key=s132_setup_key();if(key==2)return SP132_RU;if(key==3)return SP132_EN;}
}
static void s132_setup_field(const struct desktop_surface *s,const char *title,char *value,size_t capacity,bool russian){
 size_t n=0;value[0]=0;bool first=true;
 for(;;){
  s132_setup_draw(s,title,value,russian?"Enter - далее, Alt+Shift - язык":"Enter - далее, Backspace - удалить");
  if(first){arch_puts("STYLEOS USER VIEW132 FIELD\n");first=false;}
  unsigned key=s132_setup_key();
  if(key==0x1c||key==0x11c)return;
  if(key==DESK_KEY_LANGUAGE){russian=!russian;continue;}
  if(key==0x0e){if(n){do{--n;}while(n&&((uint8_t)value[n]&0xc0)==0x80);value[n]=0;}continue;}
  uint8_t bytes[3];size_t count=os132_setup_key_utf8(key,russian,bytes);
  if(count<capacity-n)for(size_t i=0;i<count;i++)value[n++]=(char)bytes[i];
  value[n]=0;
 }
}
/* Only the supervisor owns password input and workspace. No password is
 * passed to the renderer or the desktop event channel. */
static void s132_secret_clear(void *ptr,size_t bytes){volatile unsigned char *p=ptr;while(bytes--)*p++=0;}
static bool s132_random(void *ctx,uint8_t *out,size_t bytes){
 (void)ctx;uint32_t a,b,c,d;__asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1),"2"(0));
 if(!(c&(1u<<30)))return false;
 for(size_t i=0;i<bytes;){uint64_t word=0;unsigned char ok=0;
  for(unsigned attempt=0;attempt<10&&!ok;attempt++)__asm__ volatile("rdrand %0;setc %1":"=r"(word),"=qm"(ok)::"cc");
  if(!ok){s132_secret_clear(out,bytes);return false;}
  for(unsigned j=0;j<8&&i<bytes;j++,i++)out[i]=(uint8_t)(word>>(8*j));
  s132_secret_clear(&word,sizeof word);
 }
 return true;
}
static bool s132_auth_clock(uint64_t *ms){uint64_t ns=desk_pointer_clock();if(!ns)return false;*ms=(ns-1)/1000000u;return true;}
/* Do not cancel an already requested protected operation just because the
 * incremental clock proof is still collecting. Only this explicit action
 * waits; the normal chooser remains immediately available. Escape cancels,
 * no password or account data are published while the clock is unavailable. */
static bool s132_auth_clock_wait(const struct desktop_surface *surface,uint64_t *ms){
 if(s132_auth_clock(ms))return true;
 if(!s863_pointer_pending())return false;
 s132_setup_draw(surface,"Подготовка системных часов","","Esc - отменить");
 arch_puts("STYLEOS USER AUTH132 CLOCK WAIT\n");
 while(s863_pointer_pending()){
  struct desk_event e={0};
  if(desk_input_next(&e)&&!e.mouse&&e.key==1)return false;
  if(s132_auth_clock(ms))return true;
  __asm__ volatile("pause");
 }
 return s132_auth_clock(ms);
}
static void s132_notice(const struct desktop_surface *s,const char *label){
 s132_setup_draw(s,label,"","Enter - продолжить");arch_puts("STYLEOS USER VIEW132 NOTICE\n");for(;;){unsigned k=s132_setup_key();if(k==0x1c||k==0x11c)break;}
}
static bool s132_secret_field(const struct desktop_surface *s,const char *title,uint8_t *value,size_t *length,bool russian,struct desk_lock_132 *lock,unsigned *request){
 size_t n=0;bool overflow=false;s132_secret_clear(value,AC132_PASSWORD_MAX);*length=0;
 bool first=true;unsigned buttons=0;
 for(;;){char mask[25]={0};for(size_t i=0;i<n&&i<24;i++)mask[i]='*';
  if(lock){lock->mask=mask;lock->clock=desk_clock(&lock->hour,&lock->minute);
   if(desk_lock_view_132(s,lock)!=(size_t)s->width*s->height)fail("132-lock-render");}
  else s132_setup_draw(s,title,mask,overflow?"Слишком длинный пароль, Backspace":"Enter - далее, Esc - отмена, Alt+Shift - язык");
  if(first){arch_puts("STYLEOS USER VIEW132 SECRET\n");first=false;}
  unsigned key=lock?s132_lock_key(s,lock,&buttons):s132_setup_key();
  if(lock)lock->mask="";
  if(key==S132_LOCK_SWITCH||key==S132_LOCK_RESTART||key==S132_LOCK_POWEROFF){if(request)*request=key;s132_secret_clear(value,AC132_PASSWORD_MAX);return false;}
  if(key==1){s132_secret_clear(value,AC132_PASSWORD_MAX);return false;}
  if((key==0x1c||key==0x11c)&&n&&!overflow){*length=n;return true;}
  if(key==DESK_KEY_LANGUAGE){russian=!russian;continue;}
  if(key==0x0e){if(overflow){overflow=false;continue;}if(n){do{--n;uint8_t c=value[n];value[n]=0;if((c&0xc0)!=0x80)break;}while(n);}continue;}
  uint8_t bytes[3]={0};size_t add=os132_setup_key_utf8(key,russian,bytes);
  if(add){if(overflow||add>AC132_PASSWORD_MAX-n)overflow=true;
   else for(size_t i=0;i<add;i++)value[n++]=bytes[i];}
  s132_secret_clear(bytes,sizeof bytes);
 }
}
static void s132_setup(const struct desktop_surface *surface,struct po64_service *fs,struct os132_state *state,struct ac132_gate *gate){
 struct sp132_preferences prefs=state->preferences;char name[AC132_NAME_MAX+1]={0};
 const char *chosen=name;bool protected=false;
 if(state->phase==OS132_RESUME){chosen=state->pending.name;protected=state->pending.identity.has_password;}
 else{
  char field[AC132_NAME_MAX+1];
  prefs.language=s132_setup_choice(surface,"Язык системы");
  prefs.keyboard=s132_setup_choice(surface,"Раскладка клавиатуры");
  do{s132_setup_field(surface,"Код региона (2 буквы)",field,sizeof field,false);}while(!os132_setup_region(field,prefs.region));
  do{s132_setup_field(surface,"Смещение UTC (минуты)",field,sizeof field,false);}while(!os132_setup_offset(field,&prefs.utc_offset_minutes));
  do{s132_setup_field(surface,"Имя администратора",name,sizeof name,prefs.keyboard==SP132_RU);}while(!os132_setup_name(name));
 }
 for(;;){
  if(state->phase==OS132_NEW){s132_setup_draw(surface,"Защита учётной записи","1: Без пароля    2: Пароль","Нажмите 1 или 2");
   arch_puts("STYLEOS USER VIEW132 PROTECTION\n");
   for(;;){unsigned k=s132_setup_key();if(k==2||k==3){protected=k==3;break;}}
  }
  uint8_t password[AC132_PASSWORD_MAX]={0},confirm[AC132_PASSWORD_MAX]={0};size_t n=0,nn=0;uint64_t now=0;
  struct ac132_crypto crypto={0};
  if(protected){
   if(!s132_auth_clock_wait(surface,&now)){s132_notice(surface,"Системные часы недоступны");continue;}
   if(!s132_secret_field(surface,"Пароль",password,&n,prefs.keyboard==SP132_RU,0,0))continue;
   if(state->phase==OS132_NEW){bool ok=s132_secret_field(surface,"Повторите пароль",confirm,&nn,prefs.keyboard==SP132_RU,0,0)&&n==nn;
    unsigned diff=0;for(size_t i=0;i<n;i++)diff|=password[i]^confirm[i];s132_secret_clear(confirm,sizeof confirm);
    if(!ok||diff){s132_secret_clear(password,sizeof password);s132_notice(surface,"Пароли не совпадают");continue;}}
   if(!s132_auth_clock_wait(surface,&now)||!s132_pool_crypto_begin(&crypto)){s132_secret_clear(password,sizeof password);s132_notice(surface,"Память авторизации недоступна");continue;}
   crypto.entropy=s132_random;
  }else{
   s132_setup_draw(surface,state->phase==OS132_NEW?"Создать без пароля":"Продолжить настройку",chosen,"Enter - подтвердить");
   arch_puts("STYLEOS USER VIEW132 CONFIRM\n");
   for(;;){unsigned k=s132_setup_key();if(k==0x1c||k==0x11c)break;}
   if(!s132_auth_clock(&now)&&(gate->last_ms||gate->failures)&&!s132_auth_clock_wait(surface,&now)){s132_notice(surface,"Системные часы недоступны");continue;}
  }
  struct ac132_identity created;const struct ac132_login login={chosen,{password,n}};
  enum os132_finish_stage stage=OS132_FINISH_VALIDATE;
  s863_shell_guard();enum po64_status rc=os132_finish_diagnose(fs,state->snapshot,gate,now,protected?&crypto:0,&prefs,&login,&created,&stage);
  s132_secret_clear(password,sizeof password);
  if(protected&&!s132_pool_crypto_end())fail("132-auth-memory-retire");
  arch_puts("STYLEOS USER SETUP132 SUBMIT");field("stage",stage);field("status",rc);arch_putc('\n');
  if(rc==PO64_OK)break;
  if(rc!=PO64_BUSY&&rc!=PO64_DENIED)fail("132-setup-submit");
  if(os132_probe(fs,state)!=PO64_OK||state->phase==OS132_READY)fail("132-setup-reprobe");
  s132_notice(surface,rc==PO64_BUSY?"Авторизация временно недоступна":"Не удалось подтвердить пароль");
 }
 enum po64_status verified=os132_probe(fs,state);
 arch_puts("STYLEOS USER SETUP132 VERIFY");field("status",verified);
 if(verified==PO64_OK)field("phase",state->phase);
 arch_putc('\n');
 if(verified!=PO64_OK||state->phase!=OS132_READY)fail("132-setup-verify");
 arch_puts("STYLEOS FIRST USER132 READY\n");
}
static bool s132_enter_pick(const struct desktop_surface *surface,struct po64_service *fs,struct usr_runtime *u,
 const struct os132_state *state,const struct os132_selection *selection,uint32_t locked,struct desk_lock_132 *lock,unsigned *request){
 bool protected=selection->account.identity.has_password;uint8_t password[AC132_PASSWORD_MAX]={0};size_t n=0;
 uint64_t now=0;struct ac132_crypto crypto={0};uint32_t sid=0;
 if(protected){
  if(!s132_secret_field(surface,"Пароль",password,&n,state->preferences.keyboard==SP132_RU,lock,request))return false;
  if(!s132_auth_clock_wait(surface,&now)||!s132_pool_crypto_begin(&crypto)){s132_secret_clear(password,sizeof password);s132_notice(surface,"Авторизация недоступна");return false;}
 }else if(!s132_auth_clock(&now)&&(s132_gate.last_ms||s132_gate.failures)&&!s132_auth_clock_wait(surface,&now)){s132_notice(surface,"Системные часы недоступны");return false;}
 s863_shell_guard();enum po64_status rc=os132_enter_selected(fs,u,&s132_gate,now,protected?&crypto:0,selection,locked,(struct ac132_secret){password,n},&sid);
 s132_secret_clear(password,sizeof password);
 if(protected&&!s132_pool_crypto_end())fail("132-auth-memory-retire");
 if(rc==PO64_BUSY||rc==PO64_DENIED){
  arch_puts(rc==PO64_BUSY?"STYLEOS USER AUTH132 BUSY\n":"STYLEOS USER AUTH132 DENIED\n");
  s132_notice(surface,rc==PO64_BUSY?"Повторите попытку позже":"Неверный пароль");return false;
 }
 if(rc!=PO64_OK||s132_authenticated_session()!=sid||!s42_load(fs->namespace_root,0)||!native_audit(0))fail("132-login-admission");
 for(size_t i=0;i<sizeof s132_name;i++)s132_name[i]=selection->account.name[i];
 s132_name[sizeof s132_name-1]=0;s132_name_sid=sid;s132_role=selection->account.identity.role;
 arch_puts("STYLEOS AUTHENTICATED PROFILE132 READY\n");
 arch_puts("STYLEOS USER SESSION132");field("account",fs->namespace_account);field("profile",fs->namespace_root);field("session",sid);arch_putc('\n');return true;
}
static void s132_create_user(const struct desktop_surface *surface,struct po64_service *fs,struct usr_runtime *u,
 const struct os132_state *state,const struct os132_selection *selection){
 if(selection->account.identity.role!=AC132_ADMIN){s132_notice(surface,"Выберите администратора");return;}
 bool ru=state->preferences.keyboard==SP132_RU;
 char name[AC132_NAME_MAX+1];s132_setup_field(surface,"Имя нового пользователя",name,sizeof name,ru);
 if(!os132_setup_name(name)){s132_notice(surface,"Недопустимое имя");return;}
 s132_setup_draw(surface,"Тип учётной записи","1: Обычный    2: Администратор","1 / 2, Esc - отмена");
 arch_puts("STYLEOS USER VIEW132 ROLE\n");
 enum ac132_role role=0;for(;;){unsigned k=s132_setup_key();if(k==1)return;if(k==2||k==3){role=k==2?AC132_STANDARD:AC132_ADMIN;break;}}
 s132_setup_draw(surface,"Защита нового пользователя","1: Без пароля    2: Пароль","1 / 2, Esc - отмена");
 arch_puts("STYLEOS USER VIEW132 PROTECTION\n");
 bool protected=false;for(;;){unsigned k=s132_setup_key();if(k==1)return;if(k==2||k==3){protected=k==3;break;}}
 uint8_t password[AC132_PASSWORD_MAX]={0},confirm[AC132_PASSWORD_MAX]={0},admin[AC132_PASSWORD_MAX]={0};size_t n=0,nn=0,na=0;
 struct ac132_crypto crypto={0};bool acquired=false;uint64_t now=0;const char *message="Создание отменено";
 if(protected){
  if(!s132_secret_field(surface,"Новый пароль",password,&n,ru,0,0)||!s132_secret_field(surface,"Повторите пароль",confirm,&nn,ru,0,0))goto done;
  unsigned diff=0;for(size_t i=0;i<n;i++)diff|=password[i]^confirm[i];
  if(n!=nn||diff){message="Пароли не совпадают";goto done;}
 }
 s132_secret_clear(confirm,sizeof confirm);
 if(selection->account.identity.has_password){if(!s132_secret_field(surface,"Пароль администратора",admin,&na,ru,0,0))goto done;}
 else {s132_setup_draw(surface,"Подтвердите создание",selection->account.name,"Enter - подтвердить, Esc - отмена");arch_puts("STYLEOS USER VIEW132 CONFIRM\n");for(;;){unsigned k=s132_setup_key();if(k==1)goto done;if(k==0x1c||k==0x11c)break;}}
 if(!s132_auth_clock(&now)&&(protected||na||s132_gate.last_ms||s132_gate.failures)&&!s132_auth_clock_wait(surface,&now)){message="Системные часы недоступны";goto done;}
 if(protected||na){if(!s132_pool_crypto_begin(&crypto)){message="Память авторизации недоступна";goto done;}acquired=true;crypto.entropy=s132_random;}
 struct ac132_login new_user={name,{password,n}};struct ac132_identity identity;
 enum po64_status rc=os132_create_selected(fs,u,&s132_gate,now,acquired?&crypto:0,selection,(struct ac132_secret){admin,na},&new_user,role,&identity);
 if(rc==PO64_OK)arch_puts("STYLEOS USER CREATE132 OK\n");
 message=rc==PO64_OK?"Пользователь создан":rc==PO64_BUSY?"Повторите попытку позже":"Не удалось создать пользователя";
 if(rc!=PO64_OK&&rc!=PO64_BUSY&&rc!=PO64_DENIED&&rc!=PO64_INVALID&&rc!=PO64_FULL){
  s132_secret_clear(password,sizeof password);s132_secret_clear(admin,sizeof admin);if(acquired&&!s132_pool_crypto_end())fail("132-auth-memory-retire");fail("132-create-user-storage");
 }
 done:s132_secret_clear(password,sizeof password);s132_secret_clear(confirm,sizeof confirm);s132_secret_clear(admin,sizeof admin);
 if(acquired&&!s132_pool_crypto_end())fail("132-auth-memory-retire");
 s132_notice(surface,message);
}
static bool s132_login(const struct desktop_surface *surface,uint32_t locked,bool can_switch){
 bool switched=false;
 if(!s132_configured)fail("132-signed-user-pool-required");
 s132_surface=surface;
 s132_power_ready=s132_power_port()!=0;
 struct pv64_volume *v=&s34_work.volume;struct po64_service *fs=&v->objects;
 struct usr_runtime *u=(struct usr_runtime *)usr_global();
 /* Serialized predesktop supervisor only: keep the larger non-secret
  * chooser snapshot off the bounded freestanding boot stack. */
 static struct os132_state state;
 s863_shell_guard();
 if(!u||!u->ready||u->selected_session||!s865_executor_idle()||!native_audit(0))fail("132-login-supervisor");
 arch_puts("STYLEOS USER CHOOSER132 MOUNT BEGIN\n");
 if(
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    !s130_scratch_ready(&s132_geometry)||s130_private.pool.work.volume.attached||s130_private.pool.work.writer.active||
#endif
    pv64_mount(v,&disk863.s.block,s132_generation,BLOCK_SHELL_OWNER,&s132_geometry,true,
       &s34_work.stream,S130_NODES,S130_NODE_CAP,S130_RUNS,S130_PREVIOUS,S130_RUN_CAP)!=PO64_OK||
    fs->pair.sequence!=s132_sequence)fail("132-login-mount");
 arch_puts("STYLEOS USER CHOOSER132 PROBE BEGIN\n");
 if(os132_probe(fs,&state)!=PO64_OK)fail("132-login-probe");
 arch_puts("STYLEOS USER SETUP132");field("status",PO64_OK);field("phase",state.phase);arch_putc('\n');
 desk_pointer_clock_init();
 arch_puts("STYLEOS USER CHOOSER132 CLOCK INITIALIZED\n");
 if(locked&&state.phase!=OS132_READY)fail("132-lock-state");
 if(state.phase!=OS132_READY)s132_setup(surface,fs,&state,&s132_gate);
 s132_defaults=state.preferences;
 struct os132_selection selection,next;
 arch_puts("STYLEOS USER CHOOSER132 FIRST BEGIN\n");
 if(os132_select_probed(fs,&state,0,&selection)!=PO64_OK)fail("132-login-empty");
 arch_puts("STYLEOS USER CHOOSER132 FIRST READY\n");
 if(locked){
  const struct usr_session *session=usr_find(u,locked);
  if(!session||session->state!=USR_LOCKED)fail("132-lock-session");
  while(selection.account.identity.account_id!=session->account_id){if(selection.ordinal==UINT64_MAX||os132_select_probed(fs,&state,selection.ordinal+1,&selection)!=PO64_OK)fail("132-lock-account");}
  struct desk_lock_132 lock={.name=selection.account.name,.mask="",.password=selection.account.identity.has_password,
   .can_switch=can_switch,.can_poweroff=s132_power_available(),.pointer_x=(int)surface->width/2,.pointer_y=(int)surface->height*3/4};
  unsigned buttons=0;
  for(;;){unsigned request=0;
   if(!lock.password){
    lock.clock=desk_clock(&lock.hour,&lock.minute);
    if(desk_lock_view_132(surface,&lock)!=(size_t)surface->width*surface->height)fail("132-lock-render");
    arch_puts("STYLEOS USER VIEW132 LOCK\n");
    for(;;){unsigned k=s132_lock_key(surface,&lock,&buttons);if(k==0x1c||k==0x11c)break;
     if(k==S132_LOCK_SWITCH||k==S132_LOCK_RESTART||k==S132_LOCK_POWEROFF){request=k;break;}}
   }
   if(!request&&s132_enter_pick(surface,fs,u,&state,&selection,locked,&lock,&request))return false;
   if(request==S132_LOCK_POWEROFF){if(!s132_request_poweroff())s132_notice(surface,"Выключение отменено или недоступно");continue;}
   if(request==S132_LOCK_RESTART){if(!s132_request_restart())s132_notice(surface,"Перезагрузка отменена или недоступна");continue;}
   if(request==S132_LOCK_SWITCH&&can_switch){
    desk132_end_profile();switched=true;
    if(os132_select_probed(fs,&state,0,&selection)!=PO64_OK)fail("132-switch-selection");
    arch_puts("STYLEOS USER LOCK132 SWITCH\n");break;
   }
  }
 }
 struct desk_welcome_132 view={.can_poweroff=s132_power_available(),.pointer_x=(int)surface->width/2,.pointer_y=(int)surface->height*3/4};unsigned buttons=0;
 for(;;){
  view.name=selection.account.name;view.previous=selection.ordinal!=0;
  arch_puts("STYLEOS USER CHOOSER132 NEXT BEGIN\n");
  enum po64_status rc=os132_select_probed(fs,&state,selection.ordinal+1,&next);
  if(rc!=PO64_OK&&rc!=PO64_END)fail("132-login-enumeration");
  arch_puts("STYLEOS USER CHOOSER132 NEXT READY\n");
  view.next=rc==PO64_OK;view.password=selection.account.identity.has_password;view.clock=desk_clock(&view.hour,&view.minute);
  arch_puts("STYLEOS USER CHOOSER132 DRAW BEGIN\n");
  if(desk_welcome_screen_132(surface,&view)!=(size_t)surface->width*surface->height)fail("132-login-render");
  arch_puts("STYLEOS USER VIEW132 WELCOME");field("ordinal",selection.ordinal);arch_putc('\n');
  for(;;){
   struct desk_event event={0};if(!desk_input_next(&event)){__asm__ volatile("pause");continue;}
   enum desk_welcome_action action=DESK_WELCOME_NONE;int old_x=view.pointer_x,old_y=view.pointer_y;
   if(event.mouse){int x=view.pointer_x+event.dx,y=view.pointer_y+event.dy;
    view.pointer_x=x<0?0:x>=(int)surface->width?(int)surface->width-1:x;
    view.pointer_y=y<0?0:y>=(int)surface->height?(int)surface->height-1:y;
    if((event.buttons&1)&&!(buttons&1))action=desk_welcome_hit_132(surface,view.pointer_x,view.pointer_y,view.can_poweroff);buttons=event.buttons;
   }else if(!event.modifiers){
    if(event.key==0x148||event.key==0x14b)action=DESK_WELCOME_PREVIOUS;
    else if(event.key==0x150||event.key==0x14d)action=DESK_WELCOME_NEXT;
    else if(event.key==0x1c||event.key==0x11c)action=DESK_WELCOME_ENTER;
    else if(event.key==0x152)action=DESK_WELCOME_CREATE;
   }
   if(action==DESK_WELCOME_NEXT&&view.next){selection=next;break;}
   if(action==DESK_WELCOME_PREVIOUS&&view.previous){if(os132_select_probed(fs,&state,selection.ordinal-1,&selection)!=PO64_OK)fail("132-login-previous");break;}
   if(action==DESK_WELCOME_POWEROFF){if(!s132_request_poweroff())s132_notice(surface,"Выключение отменено или недоступно");break;}
   if(action==DESK_WELCOME_RESTART){
    s132_setup_draw(surface,"Перезагрузка","Завершить работу и перезагрузить ПК","Enter - подтвердить, Esc - отмена");
    arch_puts("STYLEOS USER VIEW132 RESTART\n");
    for(;;){unsigned k=s132_setup_key();if(k==1)break;if(k==0x1c||k==0x11c){
     if(!s132_request_restart())s132_notice(surface,"Перезагрузка отменена или недоступна");break;
    }}break;
   }
   if(action==DESK_WELCOME_CREATE){s132_create_user(surface,fs,u,&state,&selection);if(os132_probe(fs,&state)!=PO64_OK||state.phase!=OS132_READY||os132_select_probed(fs,&state,0,&selection)!=PO64_OK)fail("132-create-user-refresh");break;}
   if(action==DESK_WELCOME_ENTER){if(s132_enter_pick(surface,fs,u,&state,&selection,0,0,0))return switched;break;}
   if(event.mouse)(void)desk_welcome_move_132(surface,&view,old_x,old_y);
  }
 }
}
/* Called only at a serialized shell boundary, before consuming more input
 * or dispatching a native task. No in-flight file transaction is abandoned.
 * Parked apps keep process/window identity; old mount grants expire. */
/* No mounts or object grants survive parking. Rebind the exact process
 * to its own newly authenticated profile, before native dispatch. */
static void s132_resume_explorer(void){
 struct po64_service *fs=&s34_work.volume.objects;uint32_t sid=s132_authenticated_session();
 struct kr132_table *parks=s132_pool_park_table();if(!parks)fail("132-park-storage");
 for(unsigned i=0;i<parks->capacity;i++){
  struct ex132_park *p=&s132_park_records(parks)[i];
  if(!p->owner.pid||p->owner.session!=sid)continue;
  const struct nf85_owner o=p->owner;
  if(fs->namespace_account!=p->account||fs->namespace_root!=p->profile||
     !s865_system_explorer_owner(o.pid,sid)||!s865_input_parked(o.pid,o.handle,o.root))fail("132-switch-explorer-owner");
  enum po64_status restored=s113_explorer_offer(o.pid,o.handle,o.root,p->profile);
  struct ex112_queue *ex=ex133_context_find(&s133_contexts,o.pid,o.handle,o.root);
  if(restored==PO64_OK){
   if(!ex)fail("133-resume-context");
   if(p->edit_allowed)restored=s120_explorer_allow_edit(o.pid,o.handle,o.root);
   if(restored==PO64_OK)restored=ex133_context_restore(ex,p);
  }
  if(restored!=PO64_OK){
   /* A stale path/media or allocation refusal must not strand the other
    * windows or admit a different directory. Retire only this process. */
   if(ex)ex112_discard(ex);
   if(s865_native_stop(o.pid,o.handle,true)!=PS_OK)fail("132-shared-resume-retire");
   if(p->volume_slot){arch_puts("STYLEOS SHARED132 RESUME STALE");field("pid",o.pid);arch_putc('\n');}
   else{arch_puts("STYLEOS EXPLORER133 RESUME REFUSED");field("pid",o.pid);field("status",restored);arch_putc('\n');}
  }else{
   if(p->volume_slot){arch_puts("STYLEOS SHARED132 RESUME");field("pid",o.pid);field("slot",p->volume_slot);field("generation",ex->volume->generation);arch_putc('\n');}
   arch_puts("STYLEOS USER EXPLORER132 RESUME");field("pid",o.pid);field("session",sid);arch_putc('\n');
  }
  kr132_zero(p,sizeof *p);
 }
 kr132_reclaim(parks,sizeof(struct ex132_park));s132_park_receipt(parks);
}
static bool s87_transition_refused(unsigned stage,enum po64_status status){
 arch_puts("STYLEOS USER TRANSITION132 REFUSED");field("stage",stage);field("status",status);arch_putc('\n');return false;
}
/* Multiple active windows: reserve every park record before the mount or
 * selected session changes. No app runs within this serialized transition. */
static bool s133_multi_transition(bool logout,bool switching,bool clean,bool *changed){
 struct usr_runtime *u=(struct usr_runtime*)usr_global();struct pv64_volume *v=&s34_work.volume;
 struct s34_guard *g=&s34_work.guard;uint32_t sid=s132_authenticated_session();
 struct kr132_table *parks=s132_pool_park_table();size_t count=ex133_context_active_count(&s133_contexts);
 if(!count||!parks||!clean||!native_drop_file_idle()||!s132_terminal_apps_ready(u,true)||
    os132_machine_storage_ready_extra(v,u,true,s34_work.shared_generation?&s34_work.shared_volume:0)!=PO64_OK)return s87_transition_refused(8,PO64_BUSY);
 if(logout){
  if(desk_terminal_screen_132(s132_surface,"Завершение сеанса","Приложения будут закрыты","Enter - подтвердить, Esc - отмена")!=(size_t)s132_surface->width*s132_surface->height)fail("132-logout-render");
  arch_puts("STYLEOS USER VIEW132 APPS_LOGOUT\n");
  for(;;){unsigned k=s132_setup_key();if(k==1){arch_puts("STYLEOS USER LOGOUT132 CANCELLED\n");return false;}if(k==0x1c||k==0x11c)break;}
  if(s132_authenticated_session()!=sid||!s132_terminal_apps_ready(u,true)||
     os132_machine_storage_ready_extra(v,u,true,s34_work.shared_generation?&s34_work.shared_volume:0)!=PO64_OK)return false;
  g->live->ops=0;
  if(!s34_live(g)||!s34_begin(g,S34_FLUSH,0)||!ata48_sync_clean(&g->ata)||g->ata.pending_flush||g->ata.quarantined)return false;
  /* usr owner table may reclaim its suffix: re-resolve each exact owner. */
  for(;;){struct usr_owner o={0};
   for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid&&usr_owner_records_const(u)[i].session_id==sid){o=usr_owner_records_const(u)[i];break;}
   if(!o.pid)break;
   if(s865_native_stop(o.pid,o.scheduler_handle,true)!=PS_OK)fail("133-logout-app-retire");
   arch_puts("STYLEOS USER EXPLORER132 LOGOUT");field("pid",o.pid);field("session",sid);arch_putc('\n');
  }
  if(ex133_context_any_scope(&s133_contexts)||!s85_shared_close()||!native_accounting()||!native_audit(0))fail("133-logout-cleanup");
 }else{
  for(size_t i=0;i<parks->capacity;i++)if(s132_park_records(parks)[i].owner.pid&&s132_park_records(parks)[i].owner.session==sid)fail("133-duplicate-park");
  while((size_t)parks->capacity-s132_park_count(parks)<count){
   if(!kr132_grow(parks,sizeof(struct ex132_park))){kr132_reclaim(parks,sizeof(struct ex132_park));return s87_transition_refused(8,PO64_FULL);}
  }
  size_t slot=0;
  for(struct ex133_context *n=s133_contexts.head;n;n=n->next)if(n->queue->scope.active){
   while(slot<parks->capacity&&s132_park_records(parks)[slot].owner.pid)++slot;
   struct ex132_park saved={0};enum po64_status rc=ex133_context_capture(n->queue,&saved);
   if(rc!=PO64_OK||saved.owner.session!=sid||slot==parks->capacity){
    for(size_t i=0;i<parks->capacity;i++)if(s132_park_records(parks)[i].owner.session==sid)kr132_zero(&s132_park_records(parks)[i],sizeof saved);
    kr132_reclaim(parks,sizeof saved);return s87_transition_refused(7,rc);
   }
   s132_park_records(parks)[slot++]=saved;
  }
 }
 uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first,seq=0;
 uint32_t locked=0;enum po64_status rc=os132_leave(v,u,logout,&seq,&locked);
 if(rc!=PO64_OK){
  for(size_t i=0;i<parks->capacity;i++)if(s132_park_records(parks)[i].owner.session==sid)kr132_zero(&s132_park_records(parks)[i],sizeof(struct ex132_park));
  kr132_reclaim(parks,sizeof(struct ex132_park));if(!s132_authenticated_session())fail("133-session-retire");return s87_transition_refused(9,rc);
 }
 for(struct ex133_context *n=s133_contexts.head;n;n=n->next)ex112_discard(n->queue);
 s133_retire_contexts();if(ex133_context_any_scope(&s133_contexts)||!s85_shared_close())fail("133-session-explorer-retire");
 if(!logout){s132_park_receipt(parks);
  for(size_t i=0;i<parks->capacity;i++)if(s132_park_records(parks)[i].owner.pid&&s132_park_records(parks)[i].owner.session==sid){
   arch_puts("STYLEOS USER EXPLORER132 PARK");field("pid",s132_park_records(parks)[i].owner.pid);field("session",sid);arch_putc('\n');
  }
 }
 (void)nf85_reconcile(&s34_work.native_files);
 s34_work.root_view=(struct dp41_view){0};s46_cancel();s132_sequence=seq;
 if(logout||switching)desk132_end_profile();
 *changed=s132_login(s132_surface,switching?0:locked,true);s132_resume_explorer();
 if(switching||*changed){arch_puts("STYLEOS USER SWITCH132 READY\n");}
 if(!logout&&!switching&&!*changed&&(!(parent&&s42_load(parent,first))&&!s42_load(v->objects.namespace_root,0)))fail("133-lock-view");
 return true;
}
/* Keep a pending terminal action only for the exact accepted owners, until their
 * audited normal retirement. Dispatch remains live while clients save. */
#include <styleos/session_close_133.h>
static bool s133_close_requested;
static struct lc133_pending s133_pending;
static uint64_t s133_close_serial;
unsigned s133_close_call(uint32_t pid,uint64_t gen,uint64_t root,uint64_t request,uint64_t decision,uint64_t length,uint64_t *value){
 if(!value)return LC133_INVALID;
 *value=0;if(length)return LC133_INVALID;
 const struct usr_runtime *u=usr_global();
 if(lc133_poll(&s133_pending,s132_authenticated_session(),u->selection_epoch,pr_global()->next_pid)!=LC133_WAIT)return LC133_STALE;
 enum lc133_reply rc=lc133_reply_close(&s133_pending,pid,gen,root,request,decision,value);
 if(rc==LC133_OK&&request){arch_puts("STYLEOS TEA133 CLOSE ACK");field("pid",pid);field("gen",gen);field("root",root);field("request",request);field("decision",decision);arch_putc('\n');}
 return rc;
}
bool s133_session_close_requested(void){return s133_close_requested;}
void s133_session_close_cancel(void){
 if(!s133_pending.owners)return;
 if(!s132_pool_close_release(s133_pending.owners,s133_pending.count*sizeof(struct lc133_owner)))fail("133-close-release");
 s133_pending=(struct lc133_pending){0};
}
void s133_close_retired(uint32_t pid,uint64_t gen,uint64_t root,bool normal){lc133_retired(&s133_pending,pid,gen,root,normal);}
unsigned s133_session_close_poll(unsigned *action){
 if(!action)return LC133_CANCEL;
 *action=0;
 const struct usr_runtime *u=usr_global();
 enum lc133_result rc=lc133_poll(&s133_pending,s132_authenticated_session(),u->selection_epoch,pr_global()->next_pid);
 if(rc==LC133_WAIT){
  for(size_t i=0;i<s133_pending.count;i++){
   const struct lc133_owner *o=&s133_pending.owners[i];if(o->retired)continue;
   const struct pr_entry *p=pr_find(pr_global(),o->pid);
   if(!p||p->scheduler_handle!=o->generation||p->page_root!=o->root){rc=LC133_CANCEL;break;}
  }
 }
 if(rc==LC133_READY||rc==LC133_CANCEL){
  *action=lc133_resume_action(&s133_pending,rc);s133_session_close_cancel();
  if(rc==LC133_READY&&!*action)rc=LC133_CANCEL;
  if(rc==LC133_READY){arch_puts("STYLEOS USER CLOSE_APPS132 COMPLETE");field("action",*action);arch_putc('\n');}
  else arch_puts("STYLEOS USER CLOSE_APPS132 ABORTED\n");
 }
 return rc;
}
static bool s133_request_ordinary_close(const struct usr_runtime *u,uint32_t sid,enum lc133_action action){
 if(!lc133_action_valid(action)||!u||!sid||!s132_surface||s133_pending.owners)return true;
 size_t count=0;
 for(size_t i=0;i<usr_owner_capacity(u);++i){
  const struct usr_owner *o=&usr_owner_records_const(u)[i];
  if(o->pid&&o->session_id==sid&&!s865_system_explorer_owner(o->pid,sid))++count;
 }
 if(!count)return false;
 const char *title=action==LC133_RESTART?"Перезагрузка":action==LC133_POWEROFF?"Завершение работы":action==LC133_SWITCH?"Смена пользователя":"Завершение сеанса";
 if(desk_terminal_screen_132(s132_surface,title,"Запросить закрытие приложений?","Enter - подтвердить, Esc - отмена")!=(size_t)s132_surface->width*s132_surface->height)fail("133-close-render");
 arch_puts("STYLEOS USER VIEW132 CLOSE_APPS\n");
 for(;;){unsigned k=s132_setup_key();if(k==1){arch_puts("STYLEOS USER CLOSE_APPS132 CANCELLED");field("session",sid);arch_putc('\n');return true;}if(k==0x1c||k==0x11c)break;}
 if(s132_authenticated_session()!=sid||!s865_executor_idle()||!native_audit(0)||count>SIZE_MAX/sizeof(struct lc133_owner)||s133_close_serial==UINT64_MAX)return true;
 struct lc133_owner *owners=s132_pool_close_allocate(count*sizeof(*owners));if(!owners)return true;
 size_t n=0;
 for(size_t i=0;i<usr_owner_capacity(u);++i){
  const struct usr_owner *o=&usr_owner_records_const(u)[i];
  if(!o->pid||o->session_id!=sid||s865_system_explorer_owner(o->pid,sid))continue;
  const struct pr_entry *p=pr_find(pr_global(),o->pid);
  if(n==count||!p||p->scheduler_handle!=o->scheduler_handle){if(!s132_pool_close_release(owners,count*sizeof(*owners)))fail("133-close-release");return true;}
  owners[n++]=(struct lc133_owner){.pid=o->pid,.generation=o->scheduler_handle,.root=p->page_root};
 }
 if(n!=count){if(!s132_pool_close_release(owners,count*sizeof(*owners)))fail("133-close-release");return true;}
 s133_pending=(struct lc133_pending){owners,count,count,sid,pr_global()->next_pid,u->selection_epoch,false,action,++s133_close_serial};
 s133_close_requested=true;
 for(size_t i=0;i<count;i++){
  const struct lc133_owner *o=&owners[i];
  enum nwc_status rc=nwc_request_close_owner((struct nwc_service*)nwc_global(),sid,o->pid,o->generation,o->root);
  if(rc!=NWC_OK)s133_pending.failed=true;
  arch_puts("STYLEOS TEA133 CLOSE REQUEST");field("pid",o->pid);field("session",sid);field("status",rc);arch_putc('\n');
 }
 return true;
}
/* Desktop power actions must use the same cooperative close gate. The
 * existing power functions still recheck durable storage and other sessions. */
bool s133_prepare_power_close(unsigned action){
 s133_close_requested=false;
 if(action!=LC133_RESTART&&action!=LC133_POWEROFF)return true;
 if(action==LC133_POWEROFF&&!s132_power_available())return true;
 uint32_t sid=s132_authenticated_session();
 if(!sid)return false; /* Preserve the existing guarded recovery path. */
 return s133_request_ordinary_close(usr_global(),sid,(enum lc133_action)action);
}
bool s132_session_transition(bool logout,bool switching,bool clean,bool *changed){
 s133_close_requested=false;
 if(!changed||(logout&&switching))return s87_transition_refused(1,PO64_INVALID);*changed=false;
 arch_puts("STYLEOS USER TRANSITION132 REQUEST");field("logout",logout);field("switch",switching);field("clean",clean);arch_putc('\n');
 struct s34_guard *g=&s34_work.guard;struct pv64_volume *v=&s34_work.volume;struct po64_service *fs=&v->objects;
 struct usr_runtime *u=(struct usr_runtime*)usr_global();struct nf89_queue *q=&s34_work.native_queue;struct ex112_queue *ex=&s133_explorer;
 s863_shell_guard();
 if(!s132_surface||!s132_authenticated_session()||!s865_executor_idle()||!native_audit(0)||
    !g->tagged||!g->writable||g->denied||g->pool_worker||g->pool_probe||g->journal_only||g->update_scope||
    g->ata.busy||g->ata.pending_flush||g->ata.quarantined||fs->busy||fs->reader||fs->writer||fs->copy||
    disk863.s.block.busy||s34_work.native_files.busy||q->busy||q->read97_id||q->write99_id||ex133_context_busy(&s133_contexts)||!native_drop_file_idle()||ex->preview_reader.active||
    ex->file.writer.active||ex->cross.active||s34_work.native_streams.write.state!=NF100_IDLE||s34_work.native_streams.read.state!=NF101_IDLE)return s87_transition_refused(2,PO64_BUSY);
 for(unsigned i=0;i<nf89_capacity(q);i++)if(nf89_at(q,i)->state!=NF89_FREE)return s87_transition_refused(3,PO64_BUSY);
 if((logout||switching)&&desk_sessions_has_unsaved(desk_sessions_global()))return s87_transition_refused(4,PO64_BUSY);
 if(s34_work.shared_generation){
  struct s34_guard *peer=&s34_work.shared_guard;
  if(peer->ata.busy||peer->ata.pending_flush||peer->ata.quarantined||peer->denied)return s87_transition_refused(5,PO64_BUSY);
  enum po64_status storage=os132_machine_storage_ready_extra(v,u,true,&s34_work.shared_volume);
  if(storage!=PO64_OK)return s87_transition_refused(6,storage);
 }
 if((logout||switching)&&s133_request_ordinary_close(u,s132_authenticated_session(),logout?LC133_LOGOUT:LC133_SWITCH))return false;
 if(ex133_context_active_count(&s133_contexts)>1||(!ex->scope.active&&ex133_context_any_scope(&s133_contexts)))return s133_multi_transition(logout,switching,clean,changed);
 uint32_t sid=s132_authenticated_session();uint64_t root=fs->namespace_root;
 /* Native system Explorer may remain resident at an exact input wait.
  * Legacy shared state, other apps, clipboard tickets and busy work
  * still require their own transition protocol. */
 bool can_switch=clean&&!s46.op;
 struct kr132_table *parks=s132_pool_park_table();if(!parks)return false;
 struct ex132_park saved={0};unsigned park_slot=parks->capacity;
 if(ex->scope.active){
  const struct nf85_owner o=ex->scope.owner;
  enum po64_status captured=PO64_DENIED;
  if(s865_system_explorer_owner(o.pid,sid)){
   captured=PO64_BUSY;
   if(s865_input_parked(o.pid,o.handle,o.root))captured=ex132_capture(ex,&saved);
  }
  if(captured!=PO64_OK){
   can_switch=false;
   if(switching||ex->volume_selected)return s87_transition_refused(7,captured);
  }else{
   for(unsigned i=0;i<parks->capacity;i++){
    const struct ex132_park *a=&s132_park_records(parks)[i];
    if(a->owner.pid&&a->owner.session==sid)fail("132-duplicate-park");
    if(!a->owner.pid&&park_slot==parks->capacity)park_slot=i;
   }
  }
 }
 for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid&&usr_owner_records_const(u)[i].session_id==sid&&
    (!saved.owner.pid||usr_owner_records_const(u)[i].pid!=saved.owner.pid))can_switch=false;
 if((switching||(ex->scope.active&&ex->volume_selected))&&!can_switch)return s87_transition_refused(8,PO64_BUSY);
 struct ex111_scope scope=ex->scope;struct ex111_path lock_path={0};
 if(scope.active&&(!ex111_authorized(&scope,scope.owner.pid,scope.owner.handle,scope.owner.root)||scope.owner.session!=sid))return false;
 if(scope.active&&!logout&&!can_switch&&ex111_capture_path(&scope,&lock_path)!=PO64_OK)return false;
 /* Sign out retires only this authenticated desktop, never parked peers. */
 if(logout){
  bool own_apps=false;
  for(size_t i=0;i<usr_owner_capacity(u);i++)if(usr_owner_records_const(u)[i].pid&&usr_owner_records_const(u)[i].session_id==sid)own_apps=true;
  if(own_apps){
   if(!can_switch||!saved.owner.pid||!s132_terminal_apps_ready(u,true)||
      os132_machine_storage_ready_extra(v,u,true,s34_work.shared_generation?&s34_work.shared_volume:0)!=PO64_OK)return false;
   if(desk_terminal_screen_132(s132_surface,"Завершение сеанса","Приложения будут закрыты","Enter - подтвердить, Esc - отмена")!=(size_t)s132_surface->width*s132_surface->height)fail("132-logout-render");
   arch_puts("STYLEOS USER VIEW132 APPS_LOGOUT\n");
   for(;;){unsigned k=s132_setup_key();if(k==1){arch_puts("STYLEOS USER LOGOUT132 CANCELLED\n");return false;}if(k==0x1c||k==0x11c)break;}
   /* The modal supervisor does not dispatch applications. Recheck before
    * any irreversible action, then flush before retiring this sole owner. */
   if(s132_authenticated_session()!=sid||!s132_terminal_apps_ready(u,true)||
      os132_machine_storage_ready_extra(v,u,true,s34_work.shared_generation?&s34_work.shared_volume:0)!=PO64_OK)return false;
   g->live->ops=0;
   if(!s34_live(g)||!s34_begin(g,S34_FLUSH,0)||!ata48_sync_clean(&g->ata)||
      g->ata.pending_flush||g->ata.quarantined)return false;
   if(s865_native_stop(saved.owner.pid,saved.owner.handle,true)!=PS_OK||
      ex->scope.active||!s85_shared_close()||!native_accounting()||!native_audit(0))fail("132-logout-app-retire");
   arch_puts("STYLEOS USER EXPLORER132 LOGOUT");field("pid",saved.owner.pid);field("session",sid);arch_putc('\n');
  }
 }
 /* Allocate only for the park operation, before any session state changes.
  * On OOM a lock may still lock the same user; a switch is refused. */
 if(can_switch&&!logout&&saved.owner.pid&&park_slot==parks->capacity){
  if(!kr132_grow(parks,sizeof(struct ex132_park))){if(switching||ex->volume_selected)return false;can_switch=false;if(scope.active&&ex111_capture_path(&scope,&lock_path)!=PO64_OK)return false;}
 }
 uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first;
 uint32_t locked=0;uint64_t seq=0;enum po64_status rc=os132_leave(v,u,logout,&seq,&locked);
 if(rc!=PO64_OK){kr132_reclaim(parks,sizeof(struct ex132_park));if(!s132_authenticated_session())fail("132-session-retire");return s87_transition_refused(9,rc);}
 ex112_discard(ex);if(ex->scope.active||!s85_shared_close())fail("132-session-explorer-retire");
 bool parked=can_switch&&!logout&&saved.owner.pid;
 if(parked){s132_park_records(parks)[park_slot]=saved;s132_park_receipt(parks);
  arch_puts("STYLEOS USER EXPLORER132 PARK");field("pid",saved.owner.pid);field("session",sid);arch_putc('\n');}
 (void)nf85_reconcile(&s34_work.native_files);
 s34_work.root_view=(struct dp41_view){0};s46_cancel();s132_sequence=seq;
 if(logout||switching)desk132_end_profile();
 *changed=s132_login(s132_surface,switching?0:locked,can_switch);
 s132_resume_explorer();
 if(switching||*changed){arch_puts("STYLEOS USER SWITCH132 READY\n");}
 if(!logout&&!switching&&!*changed){
  if(s132_authenticated_session()!=sid||fs->namespace_root!=root)fail("132-lock-wrong-profile");
  if(!(parent&&s42_load(parent,first))&&!s42_load(root,0))fail("132-lock-view");
  if(scope.active&&!parked){
   const struct nf85_owner o=scope.owner;
   if(s113_explorer_offer(o.pid,o.handle,o.root,root)!=PO64_OK||
      (scope.edit_allowed&&s120_explorer_allow_edit(o.pid,o.handle,o.root)!=PO64_OK))fail("132-lock-explorer-rebind");
   if(ex111_restore_path(&ex->scope,&lock_path)!=PO64_OK)fail("132-lock-explorer-path");
  }
 }
 return true;
}
static void workspace133_cancel(void){
 sp133_pi_cancel(&workspace133_import);
 if(workspace133_path)s132_pool_capsule_release(0,workspace133_path,workspace133_path_cap);
 workspace133_path=0;workspace133_path_cap=0;
}
static void tea133_reset(void){workspace133_cancel();tea133_deferred=(struct sc133_explorer_deferred){0};sc133_cancel_state_disk(&capsule133_state_import);sc133_cancel_managed_install(&capsule133_import);for(size_t i=0;i<sizeof tea133;i++)((uint8_t*)&tea133)[i]=0;}
static bool tea133_prepare(struct po64_snapshot *old);
static enum po64_status tea133_rebound(struct po64_snapshot,uint32_t,enum po64_status);
static struct ex112_queue *tea133_owner(void){
 struct nf85_owner o=tea133.owner;
 const struct usr_runtime *u=usr_global();
 return u&&u->selection_epoch==tea133.epoch&&s132_authenticated_session()==o.session&&s865_system_explorer_owner(o.pid,o.session)?ex133_context_find(&s133_contexts,o.pid,o.handle,o.root):0;
}
/* Tracked system Explorer processes, including a process whose window is
 * already gone but whose normal exit has not finished. Other accounts do
 * not write this profile. Missing ownership evidence fails closed. */
static bool tea133_explorers_closed(void){
 const struct usr_runtime *u=usr_global();const struct usr_session *active=u?usr_find(u,u->selected_session):0;
 if(!active||active->state!=USR_ACTIVE)return false;
 unsigned capacity=0;const struct s865_window_launch *live=system_explorer_records(&capacity);
 for(unsigned i=0;i<capacity;i++)if(live[i].pid){
  const struct pr_entry *p=pr_find(pr_global(),live[i].pid);if(!p)continue;
  const struct usr_session *owner=0;
  for(unsigned j=0;j<usr_owner_capacity(u);j++){
   const struct usr_owner *o=&usr_owner_records_const(u)[j];
   if(o->pid==p->pid&&o->scheduler_handle==p->scheduler_handle){owner=usr_find(u,o->session_id);break;}
  }
  if(!owner||owner->account_id==active->account_id)return false;
 }
 return true;
}
static bool tea133_actor_live(void){
 const struct usr_runtime *u=usr_global();return u&&u->selection_epoch==tea133.epoch&&s132_authenticated_session()==tea133.owner.session;
}
static bool capsule133_import_live(void){
 return tea133.state==5&&(tea133.detached?tea133_actor_live():tea133_owner()!=0)&&(tea133.workspace?sp133_pi_live(&s34_work.volume.objects,usr_global(),&workspace133_import):tea133.state_only?sc133_state_disk_live(&s34_work.volume.objects,usr_global(),&capsule133_state_import):sc133_managed_live(&s34_work.volume.objects,usr_global(),&capsule133_import));
}
static void capsule133_import_reconcile(void){if(tea133.state&&(!(tea133.detached?tea133_actor_live():tea133_owner()!=0)||(tea133.state==5&&!capsule133_import_live())||(tea133.state==6&&!sc133_explorer_deferred_live(&s34_work.volume.objects,usr_global(),&tea133_deferred))))tea133_reset();}

/* Immutable review pages: Space name, all windows, exact packages and all
 * data paths. No launch or write during presentation. */
static bool workspace133_page(struct s133_import_page *out){
 const struct sp133_pi_review *t=&workspace133_import;
 const struct sp133_pm_group *g=&t->decoded.group;
 if(!t->destination_reviewed||!workspace133_path)return false;
 uint64_t count=1+g->window_count+g->package_count+g->data_count,index=tea133.index;
 if(index>=count)return false;
 struct s133_import_page p={.workspace=true,.token=tea133.token,.index=index,.offset=tea133.offset,.count=count,.choice_revision=tea133.choice_revision};
 const uint8_t *name=0;size_t n=0;struct sd64_key key;
 if(!index){p.kind=0;p.workspace_target=t->space.kind;name=t->decoded.name.name;n=t->decoded.name.length;}
 else if(--index<g->window_count){
  const struct sp133_pm_window *w=&g->windows[index];p.kind=0;p.workspace_window=true;p.bytes=w->state_bytes;
  if(w->kind==SP133_PM_EXPLORER){
   size_t at=0;
   for(size_t j=0;j<w->state_bytes;){
    size_t len=(size_t)w->state[j]|((size_t)w->state[j+1]<<8);j+=2;
    if(at)workspace133_path[at++]='/';
    for(size_t k=0;k<len;k++)workspace133_path[at++]=w->state[j+k];
    j+=len;
   }
   if(!at)workspace133_path[at++]='/';
   name=workspace133_path;n=at;
  }else{
   key=nac133_package_key(1,g->packages[w->package-1].digest);name=key.name;n=key.length;
  }
 }else if((index-=g->window_count)<g->package_count){
  const struct sp133_pm_package *pkg=&g->packages[index];p.kind=SC133_APP;p.bytes=pkg->bytes;
  p.workspace_package=t->packages[index].installed;p.signed_package=t->packages[index].tea.signed_package;
  for(unsigned j=0;j<32;j++)p.sha[j]=pkg->digest[j];
  key=nac133_package_key(1,pkg->digest);name=key.name;n=key.length;
 }else{
  index-=g->package_count;if(index>=g->data_count)return false;
  const struct sp133_pm_data *v=&g->data[index];
  p.kind=v->area==NAC133_SETTINGS?SC133_SETTINGS:SC133_DATA;p.flags=v->kind==SD64_DIRECTORY;p.bytes=v->bytes;
  p.workspace_target=t->targets[index].kind;
  p.workspace_owner=v->owner;p.workspace_area=v->area;
  if(v->owner){
   if(v->owner>g->package_count)return false;
   for(unsigned j=0;j<32;j++)p.sha[j]=g->packages[v->owner-1].digest[j];
  }
  if(sp133_pc_state_path(g,(size_t)index,workspace133_path,workspace133_path_cap,&n)!=PO64_OK)return false;
  name=workspace133_path;
 }
 if(!name||tea133.offset>=n)return false;
 p.path_bytes=n;p.copied=(unsigned)(n-tea133.offset>32?32:n-tea133.offset);p.last=tea133.index+1==count&&tea133.offset+p.copied==n;
 for(unsigned i=0;i<p.copied;i++)p.path[i]=name[tea133.offset+i];
 *out=p;return true;
}
/* Self-contained SDK schemas only. Any extra exact package must actually
 * have a window in this initial shared contract; explicit dependency
 * manifests and required-file declarations are a later extension. */
static enum po64_status workspace133_closure(void *ctx,const struct sp133_pi_review *t){
 (void)ctx;
 const struct sp133_pm_group *g=&t->decoded.group;
 if(t->space.kind!=SP133_PI_NEW)return PO64_DENIED;
 return sp133_pp_closure(g);
}
bool s133_capsule_import_page(struct s133_import_page *out){
 if(!out||!capsule133_import_live())return false;
 if(tea133.workspace)return workspace133_page(out);
 const struct sc133_state_ticket *s=&capsule133_state_import.state;
 uint64_t count=tea133.state_only?s->manifest.manifest.records-1:capsule133_import.shape.manifest.records;
 const struct sc133_record_review *records=tea133.state_only?s->records:capsule133_import.records;
 const uint8_t *names=tea133.state_only?s->names:capsule133_import.names;
 size_t name_bytes=tea133.state_only?s->name_bytes:capsule133_import.name_bytes;
 if(tea133.index>=count||!records||!names)return false;
 const struct sc133_record_review *r=&records[tea133.index];
 if(tea133.offset>=r->name_bytes||r->name_offset>name_bytes||r->name_bytes>name_bytes-r->name_offset)return false;
 uint64_t left=r->name_bytes-tea133.offset;
 struct s133_import_page p={.token=tea133.token,.index=tea133.index,.offset=tea133.offset,.path_bytes=r->name_bytes,.bytes=r->data_bytes,.count=count,
  .kind=r->kind,.flags=r->flags,.copied=left>32?32:(unsigned)left,.last=tea133.index+1==count&&left<=32,.state_only=tea133.state_only,.policy=tea133.policy,.choice_revision=tea133.choice_revision,.builtin_explorer=tea133.state_only&&sc133_is_explorer_target(&s->manifest.target),.needs_close=!tea133.detached&&tea133.state_only&&sc133_is_explorer_target(&s->manifest.target)};
 if(p.builtin_explorer&&!p.needs_close){p.explorer_preview=true;p.explorer_current=tea133.preview.current;p.explorer_incoming=tea133.preview.incoming;p.explorer_present=tea133.preview.present;}
 for(unsigned i=0;i<p.copied;i++)p.path[i]=names[r->name_offset+tea133.offset+i];
 if(tea133.state_only){for(unsigned i=0;i<32;i++)p.sha[i]=s->manifest.target.identity[i];}
 else if(r->kind<=SC133_DEPENDENCY){if(tea133.index>=capsule133_import.list.count)return false;
  const struct sc133_package_review *app=&capsule133_import.rows[tea133.index];p.signed_package=app->tea.signed_package;
  for(unsigned i=0;i<32;i++)p.sha[i]=app->tea.package_sha[i];}
 *out=p;return true;
}
void s133_capsule_import_presented(uint64_t token,uint64_t index,uint64_t offset,uint64_t choice_revision){
 if(capsule133_import_live()&&token==tea133.token&&index==tea133.index&&offset==tea133.offset&&choice_revision==tea133.choice_revision&&!tea133.shown){
  if(tea133.workspace){
   struct s133_import_page p;if(!workspace133_page(&p))return;
   if(p.kind==SC133_SETTINGS||p.kind==SC133_DATA){
    static const char hex[]="0123456789abcdef";
    arch_puts("STYLEOS SPACE133 IMPORT SCOPE");field("token",token);field("record",index);field("offset",offset);field("owner",p.workspace_owner);field("area",p.workspace_area);arch_puts(" sha256=");
    for(unsigned i=0;i<32;i++){arch_putc(hex[p.sha[i]>>4]);arch_putc(hex[p.sha[i]&15]);}arch_putc('\n');
   }
  }
  tea133.shown=true;arch_puts("STYLEOS CAPSULE133 IMPORT PAGE");field("token",token);field("record",index);field("offset",offset);arch_putc('\n');}
}
/* Mode selection is allowed only after the final inventory page was shown.
 * Changing it retires the presentation acknowledgement; a new frame must
 * actually display the chosen policy before consent can commit. */
void s133_capsule_import_choose(uint64_t token,uint64_t revision,enum sc133_state_policy policy){
 struct s133_import_page p;
 if(!tea133.shown||!s133_capsule_import_page(&p)||!p.state_only||p.needs_close||!p.last||token!=p.token||revision!=p.choice_revision||revision==UINT64_MAX)return;
 if(policy!=SC133_STATE_EXACT&&policy!=SC133_STATE_MERGE&&policy!=SC133_STATE_REPLACE_SELECTED)return;
 if(policy==tea133.policy)return;
 tea133.policy=policy;tea133.choice_revision++;tea133.shown=false;
}
void s133_capsule_import_next(void){
 struct s133_import_page p;if(!tea133.shown||!s133_capsule_import_page(&p)||p.last)return;
 if(p.path_bytes-p.offset>p.copied)tea133.offset+=p.copied;else{tea133.index++;tea133.offset=0;}tea133.shown=false;
}
unsigned s133_tea_view(char *title,size_t capacity){
 capsule133_import_reconcile();if(!tea133.state)return 0;
 if(tea133.state==6&&tea133_explorers_closed()){
  struct po64_snapshot old;
  if(tea133_prepare(&old)){
   struct nas133_job_memory memory={0,s132_pool_capsule_allocate,s132_pool_capsule_release};
   struct pp96_reader *cursor=memory.allocate(memory.ctx,sizeof *cursor);
   enum po64_status rc=PO64_FULL;
   if(cursor){*cursor=(struct pp96_reader){0};rc=sc133_resume_explorer_state(&s34_work.volume.objects,usr_global(),&tea133_deferred,cursor,memory,true,&capsule133_state_import);memory.release(memory.ctx,cursor,sizeof *cursor);}
   if(rc==PO64_OK)rc=sc133_preview_explorer_state_disk(&s34_work.volume.objects,usr_global(),&capsule133_state_import,&tea133.preview);
   if(rc!=PO64_OK)sc133_cancel_state_disk(&capsule133_state_import);
   tea133_deferred=(struct sc133_explorer_deferred){0};tea133.state=rc==PO64_OK?5:4;
   arch_puts("STYLEOS CAPSULE133 EXPLORER FRESH REVIEW");field("status",rc);arch_putc('\n');
  }
 }
 struct ex112_queue *q=tea133_owner();if(!tea133.detached&&!q){tea133_reset();return 0;}
 if(tea133.state==1){
  struct po64_row row;const uint8_t *p=tea133.wire;struct ex111_scope *s=&q->scope;struct nf85_owner o=tea133.owner;
  enum po64_status rc=PO64_STALE;
  if(s865_executor_idle()&&!q->volume_selected&&s->snapshot.mount==s87_volume_number(p+8,8)&&s->snapshot.sequence==s87_volume_number(p+16,8)&&s->current==s87_volume_number(p+24,8)){
   rc=ex111_row(s,o.pid,o.handle,o.root,s87_volume_number(p+32,8),&row);
   if(rc==PO64_OK){
    if(row.entry.target!=s87_volume_number(p+40,8)||row.revision!=s87_volume_number(p+48,8)||row.entry.kind!=SD64_FILE)rc=PO64_INVALID;
    else if(tea133.portable){struct po64_snapshot old;rc=PO64_BUSY;
     if(tea133_prepare(&old)){
      struct nas133_job_memory memory={0,s132_pool_capsule_allocate,s132_pool_capsule_release};
      rc=sp133_pi_prepare(s->fs,usr_global(),&row,&q->preview_reader,memory,sp133_pp_provider,0,0,0,&workspace133_import);
      if(rc==PO64_OK){
       tea133.workspace=true;
       rc=sp133_pi_review_destination(s->fs,usr_global(),&workspace133_import,0,0);
       rc=tea133_rebound(old,o.session,rc);
       if(rc==PO64_OK){
        workspace133_path_cap=workspace133_import.buffers.manifest_bytes;
        workspace133_path=memory.allocate(memory.ctx,workspace133_path_cap);
        if(!workspace133_path)rc=PO64_FULL;
       }
       if(rc!=PO64_OK)workspace133_cancel();
      }else if(rc==PO64_INVALID)rc=sc133_prepare_managed_install(s->fs,usr_global(),&row,&q->preview_reader,memory,0,0,&capsule133_import);
      /* Ordinary v2 remains unchanged. Only format refusal may try v3;
       * never retry an I/O failure, cancellation, stale or uncertain mount. */
      if(rc==PO64_INVALID&&!tea133.workspace){rc=sc133_prepare_state_disk(s->fs,usr_global(),&row,&q->preview_reader,0,memory,0,0,&capsule133_state_import);
       if(rc==PO64_DENIED)rc=sc133_prepare_state_disk(s->fs,usr_global(),&row,&q->preview_reader,&sc133_explorer_target,memory,0,0,&capsule133_state_import);
       tea133.state_only=rc==PO64_OK;}
     }
    }else if(!styleos_package_size_valid(row.bytes))rc=PO64_INVALID;
    else{size_t n=(size_t)row.bytes;uint8_t *scratch=tea_scratch_acquire(n);rc=PO64_FULL;
     if(scratch){rc=nas133_review(s->fs,usr_global(),&row,scratch,n,&tea133.ticket);tea_scratch_release(scratch,n);}}
   }
  }
  tea133.state=rc==PO64_OK?(tea133.portable?5:2):4;arch_puts(tea133.portable?"STYLEOS CAPSULE133 IMPORT REVIEW":"STYLEOS TEA133 REVIEW");field("status",rc);arch_putc('\n');
  if(rc==PO64_OK&&!tea133.portable&&tea133.ticket.review.signed_package)arch_puts("STYLEOS TEA133 SIGNATURE VALID (publisher unverified)\n");
 }
 if(title&&capacity){size_t i=0;while(i+1<capacity&&i<sizeof tea133.ticket.review.title&&tea133.ticket.review.title[i]){title[i]=tea133.ticket.review.title[i];i++;}title[i]=0;}
 return tea133.state;
}
bool s133_tea_state_only(void){return tea133.state_only;}
bool s133_tea_workspace(void){return tea133.workspace;}
bool s133_tea_signed(void){return tea133.state==2&&tea133.ticket.review.signed_package;}
/* All protected catalog access uses the same serialized storage boundary. */
/* Only the dedicated synchronous text-save path may retain dirty drafts.
 * Every other protected operation uses the original clean-desktop gate. */
static bool tea133_prepare_mode(struct po64_snapshot *old,bool text_save){
 struct po64_service *fs=&s34_work.volume.objects;struct s34_guard *g=&s34_work.guard;struct nf89_queue *q=&s34_work.native_queue;
 if(!s132_authenticated_session()||!s865_executor_idle()||!native_audit(0)||!g->tagged||!g->writable||g->denied||g->pool_worker||g->pool_probe||g->journal_only||g->update_scope||
    g->ata.busy||g->ata.pending_flush||g->ata.quarantined||disk863.s.block.busy||s34_work.native_files.busy||q->busy||q->read97_id||q->write99_id||
    ex133_context_busy(&s133_contexts)||!native_drop_file_idle()||s34_work.native_streams.write.state!=NF100_IDLE||s34_work.native_streams.read.state!=NF101_IDLE||
    s46.op||(!text_save&&desk_sessions_has_unsaved(desk_sessions_global()))||po64_snapshot(fs,old)!=PO64_OK)return false;
 for(unsigned i=0;i<nf89_capacity(q);i++)if(nf89_at(q,i)->state!=NF89_FREE)return false;
 for(struct ex133_context *c=s133_contexts.head;c;c=c->next)if(c->queue->scope.active){struct ex132_park park;if(ex133_context_capture(c->queue,&park)!=PO64_OK)return false;}
 return true;
}
static bool tea133_prepare(struct po64_snapshot *old){
 return tea133_prepare_mode(old,false);
}
static enum po64_status tea133_rebound_mode(struct po64_snapshot old,uint32_t sid,enum po64_status rc,bool text_save){
 struct po64_service *fs=&s34_work.volume.objects;
 if(!fs->active){(void)pv64_close(&s34_work.volume);s34_work.root_view.valid=false;return PO64_UNCERTAIN;}
 if(fs->mount_id!=old.mount){
  bool ok=s132_authenticated_session()==sid;
  for(struct ex133_context *c=s133_contexts.head;c&&ok;c=c->next)if(c->queue->scope.active)ok=ex133_catalog_rebind(c->queue,&s34_work.volume,old)==PO64_OK;
  if(ok){
   (void)nf85_reconcile(&s34_work.native_files);
   installed_refresh(s34_work.root_view.parent,s34_work.root_view.first);
   extern bool desk132_storage_rebound(void);
#ifdef STYLEOS_CLEAN_INSTALLED_130
   extern bool desk133_text_save_rebind(uint64_t,bool);
   ok=s34_work.root_view.valid&&(text_save?
      desk133_text_save_rebind(old.mount,true):desk132_storage_rebound());
#else
   (void)text_save;
   ok=s34_work.root_view.valid&&desk132_storage_rebound();
#endif
  }
  if(!ok){(void)pv64_close(&s34_work.volume);s34_work.root_view.valid=false;rc=PO64_UNCERTAIN;}
 }
 return rc;
}
static enum po64_status tea133_rebound(struct po64_snapshot old,uint32_t sid,enum po64_status rc){
 return tea133_rebound_mode(old,sid,rc,false);
}
#include <styleos/style_reverse_volume_175.h>
/* A date may be recorded only under the explicit UTC convention of the
 * isolated Reverse acceptance fixture. The shipping clock still has no
 * admitted UTC convention; unknown dates never authorize expiry. */
static uint64_t reverse_operation_time(void)
{
#ifdef STYLEOS_REVERSE_ACCEPTANCE
    extern bool s132_system_calendar(struct rtc_calendar_132 *);
    struct rtc_calendar_132 calendar;
    uint64_t seconds;

    for (unsigned attempt = 0; attempt < 4096; ++attempt) {
        if (s132_system_calendar(&calendar)) {
            return reverse_calendar_to_utc_seconds(&calendar, true, &seconds)
                ? seconds : 0;
        }
        __asm__ volatile("pause" ::: "memory");
    }
#endif
    return 0;
}

#ifdef STYLEOS_CLEAN_INSTALLED_130
/* This path is synchronous and trusted: no application callback, no draft
 * modification, no grant or ordinary mutation while the private mount is open. */
static __attribute__((noinline)) bool reverse_text_boundary(struct po64_snapshot expected)
{
    struct po64_service *fs = &s34_work.volume.objects;
    struct s34_guard *guard = &s34_work.guard;
    const struct usr_runtime *users = usr_global();
    struct po64_snapshot before, after;
    extern bool desk133_text_save_rebind(uint64_t,bool);
    if (!guard->pool_mode || !s132_configured ||
        !tea133_prepare_mode(&before,true) ||
        before.mount != expected.mount || before.sequence != expected.sequence ||
        !desk133_text_save_rebind(before.mount,false)) {
        return false;
    }

    struct rev175_volume_id volume;
    enum po64_status status = rev175_bind_system(
        fs, before, installed_pool_boot_context(),
        s130_private.pool.control.layout.id, guard->ata.sectors,
        &guard->data, &guard->control, &s132_geometry, s132_generation,
        guard, &volume);
    if (status != PO64_OK) {
        return false;
    }
    struct sp133_catalog_binding binding, restored;
    status = sp133_catalog_bind(fs, users, &binding);
    if (status != PO64_OK) {
        return false;
    }
    bool history_disabled = false;
    status = reverse_scoped_boundary(fs, users, &binding, before, volume,
                                     reverse_operation_time(), &history_disabled);
    status = tea133_rebound_mode(before, binding.session, status, true);
    if (status != PO64_OK ||
        sp133_catalog_bind(fs, users, &restored) != PO64_OK ||
        restored.account != binding.account || restored.profile != binding.profile ||
        restored.session != binding.session || restored.epoch != binding.epoch ||
        po64_snapshot(fs, &after) != PO64_OK ||
        after.mount == before.mount ||
        (history_disabled ? after.sequence != before.sequence : after.sequence <= before.sequence)) {
        return false;
    }
    if (history_disabled) return true;
    arch_puts("STYLEOS REVERSE201 TEXT BARRIER");
    field("profile", binding.profile);
    field("session", binding.session);
    field("before", before.sequence);
    field("after", after.sequence);
    arch_putc('\n');
    return true;
}
#endif
/* Read-only candidate for Management: share the existing protected catalog
 * admission and Explorer rebind, not a second system service or UI route. */
enum po64_status s133_reverse_summary(struct rev175_volume_id *identity,struct rev173_summary *out){
 if(!identity||!out)return PO64_INVALID;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();
 struct s34_guard *g=&s34_work.guard;struct po64_snapshot old;
 if(!g->pool_mode||!s132_configured||!tea133_prepare(&old))return PO64_BUSY;
 struct rev175_volume_id id;enum po64_status rc=rev175_bind_system(fs,old,installed_pool_boot_context(),
  s130_private.pool.control.layout.id,g->ata.sectors,&g->data,&g->control,&s132_geometry,s132_generation,g,&id);
 if(rc!=PO64_OK)return rc;
 struct sp133_catalog_binding binding;rc=sp133_catalog_bind(fs,u,&binding);if(rc!=PO64_OK)return rc;
 struct rev173_summary result;rc=rev175_scoped_summary(fs,u,&binding,old,&result);
 rc=tea133_rebound(old,binding.session,rc);if(rc!=PO64_OK)return rc;
 *identity=id;*out=result;return PO64_OK;
}
/* One admission for the existing Management controller. All reads
 * share the installed storage gate and restore every parked broker. */
static enum po64_status reverse_management_admit(
    struct po64_snapshot *snapshot, struct sp133_catalog_binding *binding,
    struct rev175_volume_id *volume)
{
    struct po64_service *fs = &s34_work.volume.objects;
    struct s34_guard *guard = &s34_work.guard;
    if (!guard->pool_mode || !s132_configured || !tea133_prepare(snapshot)) {
        return PO64_BUSY;
    }
    enum po64_status status = rev175_bind_system(
        fs, *snapshot, installed_pool_boot_context(),
        s130_private.pool.control.layout.id, guard->ata.sectors,
        &guard->data, &guard->control, &s132_geometry, s132_generation,
        guard, volume);
    if (status != PO64_OK) {
        return status;
    }
    return sp133_catalog_bind(fs, usr_global(), binding);
}

/* Installed supervisor boundary for weekly maintenance. The caller must
 * obtain a fresh, admitted UTC sample; a display clock is not sufficient.
 * Reuse the same storage admission and rebind as Management. */
enum po64_status s133_reverse_weekly_maintenance(
    bool trusted_utc, uint64_t now, struct reverse_maintenance_result *out)
{
    if (!out) {
        return PO64_INVALID;
    }
    if (!trusted_utc || !now) {
        return PO64_DENIED;
    }

    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(
        &snapshot, &binding, &volume);
    if (status != PO64_OK) {
        return status;
    }

    struct reverse_maintenance_result result;
    status = reverse_scoped_weekly_step(
        &s34_work.volume.objects, usr_global(), &binding, snapshot,
        volume, trusted_utc, now, &result);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status == PO64_OK) {
        *out = result;
    }
    return status;
}

/* Review captures the history IDs and actual storage usage at the same
 * durable sequence. Each protected read may change the mount identity. */
__attribute__((noinline)) enum po64_status s133_reverse_management_review(
    struct reverse_management_review *out, struct reverse_storage_usage *usage)
{
    if (!out || !usage) {
        return PO64_INVALID;
    }
    struct reverse_management_review result = {0};
    struct po64_snapshot before, current;
    enum po64_status status = reverse_management_admit(
        &before, &result.binding, &result.volume);
    if (status != PO64_OK) {
        return status;
    }
    result.sequence = before.sequence;
    struct rev173_summary summary;
    struct po64_service *fs = &s34_work.volume.objects;
    status = rev175_scoped_summary(fs, usr_global(), &result.binding,
                                   before, &summary);
    status = tea133_rebound(before, result.binding.session, status);
    if (status != PO64_OK) {
        return status;
    }
    result.last_id = summary.last_id;
    result.clear_id = summary.clear_id;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    status = reverse_management_admit(&current, &binding, &volume);
    if (status != PO64_OK) {
        return status;
    }
    if (!reverse_management_review_matches(&result, &binding, volume,
                                           current.sequence)) {
        return PO64_STALE;
    }
    struct reverse_storage_usage storage;
    status = reverse_scoped_storage_usage(fs, usr_global(), &binding,
                                          current, volume, &storage);
    status = tea133_rebound(current, binding.session, status);
    if (status != PO64_OK) {
        return status;
    }
    if (storage.clear_id != result.clear_id ||
        storage.history_entries != summary.count) {
        return PO64_STALE;
    }
    *out = result;
    *usage = storage;
    return PO64_OK;
}

enum po64_status s133_reverse_management_policy(
    const struct reverse_management_review *review, enum reverse_retention_mode *out)
{
    if (!review || !out) return PO64_INVALID;
    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(&snapshot, &binding, &volume);
    if (status != PO64_OK) return status;
    if (!reverse_management_review_matches(review, &binding, volume,
                                           snapshot.sequence)) return PO64_STALE;
    enum reverse_retention_mode mode;
    status = reverse_scoped_retention_get(&s34_work.volume.objects,
        usr_global(), &binding, snapshot, &mode);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status == PO64_OK) *out = mode;
    return status;
}

enum po64_status s133_reverse_management_set_policy(
    const struct reverse_management_review *review,
    enum reverse_retention_mode expected, enum reverse_retention_mode desired,
    bool confirmed)
{
    if (!review || !reverse_retention_valid(expected) ||
        !reverse_retention_valid(desired)) return PO64_INVALID;
    if (!confirmed) return PO64_CANCELLED;
    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(&snapshot, &binding, &volume);
    if (status != PO64_OK) return status;
    if (!reverse_management_review_matches(review, &binding, volume,
                                           snapshot.sequence)) return PO64_STALE;
    status = reverse_scoped_retention_set(&s34_work.volume.objects,
        usr_global(), &binding, snapshot, expected, desired, true);
    return tea133_rebound(snapshot, binding.session, status);
}

__attribute__((noinline)) enum po64_status s133_reverse_management_entry(
    const struct reverse_management_review *review, uint64_t newest_offset,
    struct reverse_history_display *out)
{
    if (!review || !out) {
        return PO64_INVALID;
    }
    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(
        &snapshot, &binding, &volume);
    if (status != PO64_OK) {
        return status;
    }
    if (!reverse_management_review_matches(review, &binding, volume,
                                           snapshot.sequence)) {
        return PO64_STALE;
    }
    struct reverse_history_display entry;
    status = reverse_scoped_history_display(&s34_work.volume.objects,
        usr_global(), &binding, snapshot, volume, review->last_id,
        review->clear_id, newest_offset, &entry);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status == PO64_OK) {
        *out = entry;
    }
    return status;
}

/* Undo the exact latest supported file action from an authenticated review.
 * Readback and mutation are synchronous in the same supervisor turn; no
 * application scheduling or queue pumping between them. The second admission
 * checks that the original durable sequence, volume and session still match. */
enum po64_status s133_reverse_management_restore(
    const struct reverse_management_review *review, uint64_t expected_id)
{
    if (!review || !expected_id || expected_id <= review->clear_id ||
        expected_id > review->last_id) return PO64_INVALID;

    struct reverse_history_display entry;
    enum po64_status status = s133_reverse_management_entry(
        review, review->last_id - expected_id, &entry);
    if (status != PO64_OK) return status;
    if (entry.id != expected_id || !reverse_history_can_undo(&entry))
        return PO64_DENIED;

    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    status = reverse_management_admit(&snapshot, &binding, &volume);
    if (status != PO64_OK) return status;
    if (!reverse_management_review_matches(review, &binding, volume,
                                           snapshot.sequence)) return PO64_STALE;
    /* The existing protected undo checks current policy, latest ID, exact
     * object/revision and absent destination BEFORE publishing an intent. */
    status = rev177_scoped_undo(&s34_work.volume.objects, usr_global(),
                               &binding, snapshot, volume, expected_id);
    return tea133_rebound(snapshot, binding.session, status);
}

/* A global request owns one supervisor turn. Do not select an arbitrary
 * older operation, and do not route through the acceptance-only helper. */
__attribute__((noinline)) enum po64_status s133_reverse_global_undo(void)
{
    struct reverse_management_review review = {0};
    struct po64_snapshot snapshot;
    enum po64_status status = reverse_management_admit(
        &snapshot, &review.binding, &review.volume);
    if (status != PO64_OK) return status;
    review.sequence = snapshot.sequence;
    struct rev173_summary summary;
    status = rev175_scoped_summary(&s34_work.volume.objects, usr_global(),
                                    &review.binding, snapshot, &summary);
    status = tea133_rebound(snapshot, review.binding.session, status);
    if (status != PO64_OK) return status;
    if (summary.pending.id) return PO64_BUSY;
    if (!summary.latest.id) return summary.barrier_id ? PO64_DENIED : PO64_END;
    review.last_id = summary.last_id;
    review.clear_id = summary.clear_id;
    return s133_reverse_management_restore(&review, summary.latest.id);
}

/* The shell passes only the name displayed in its confirmed review.
 * Derive the parent from the authenticated deletion record, never the UI.
 * Each protected read must rebind the restricted mount before admission. */
enum po64_status s133_reverse_management_recover_as(
    const struct reverse_management_review *review, uint64_t expected_id,
    const uint8_t *name, uint16_t length)
{
    if (!review || !name || !length || length > REVERSE_RECOVERY_NAME_MAX ||
        !expected_id || expected_id <= review->clear_id ||
        expected_id > review->last_id) return PO64_INVALID;
    struct reverse_history_display display;
    enum po64_status status = s133_reverse_management_entry(
        review, review->last_id - expected_id, &display);
    if (status != PO64_OK) return status;
    if (display.id != expected_id || display.kind != REVERSE_DISPLAY_DELETE ||
        display.retained_state != REVERSE_RETAINED_NAME_CONFLICT ||
        display.recovery_length != length) return PO64_STALE;
    for (uint16_t i = 0; i < length; ++i)
        if (name[i] != display.recovery_name[i]) return PO64_STALE;

    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    status = reverse_management_admit(&snapshot, &binding, &volume);
    if (status != PO64_OK) return status;
    if (!reverse_management_review_matches(review, &binding, volume,
                                           snapshot.sequence)) return PO64_STALE;
    struct reverse_history_entry entry;
    status = reverse_scoped_history_entry(&s34_work.volume.objects, usr_global(),
        &binding, snapshot, volume, review->last_id, review->clear_id,
        review->last_id - expected_id, &entry);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status != PO64_OK) return status;
    if (entry.record.id != expected_id || entry.record.phase != REV169_COMMITTED)
        return PO64_STALE;
    struct sd64_key destination = {.parent = entry.record.before.parent,
                                   .length = length};
    for (uint16_t i = 0; i < length; ++i) destination.name[i] = name[i];

    status = reverse_management_admit(&snapshot, &binding, &volume);
    if (status != PO64_OK) return status;
    status = reverse_reviewed_recover_as(&s34_work.volume.objects, usr_global(),
        &binding, snapshot, volume, review, expected_id, &destination, true);
    return tea133_rebound(snapshot, binding.session, status);
}

/* Explicit controller actions only. These are not scheduled by the
 * desktop loop; cancellation never enters the storage gate. */
__attribute__((noinline)) enum po64_status s133_reverse_management_clear(
    const struct reverse_management_review *review, bool confirmed, uint64_t *out)
{
    if (!review || !out) {
        return PO64_INVALID;
    }
    if (!confirmed) {
        return PO64_CANCELLED;
    }
    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(
        &snapshot, &binding, &volume);
    if (status != PO64_OK) {
        return status;
    }
    uint64_t clear_id;
    status = reverse_reviewed_clear(&s34_work.volume.objects, usr_global(),
        &binding, snapshot, volume, review, true, &clear_id);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status == PO64_OK) {
        *out = clear_id;
    }
    return status;
}

__attribute__((noinline)) enum po64_status s133_reverse_management_clear_step(
    const struct reverse_management_review *review, uint64_t *out)
{
    if (!review || !out) {
        return PO64_INVALID;
    }
    struct po64_snapshot snapshot;
    struct sp133_catalog_binding binding;
    struct rev175_volume_id volume;
    enum po64_status status = reverse_management_admit(
        &snapshot, &binding, &volume);
    if (status != PO64_OK) {
        return status;
    }
    uint64_t payload_bytes;
    status = reverse_reviewed_clear_step(&s34_work.volume.objects, usr_global(),
        &binding, snapshot, volume, review, &payload_bytes);
    status = tea133_rebound(snapshot, binding.session, status);
    if (status == PO64_OK) {
        *out = payload_bytes;
    }
    return status;
}

/* Both Explorer callbacks share the existing installed
 * storage admission. They are entered only with an exact parked request;
 * no application execution or queue pumping is permitted until rebound. */
struct reverse_explorer_admission {
    struct po64_snapshot snapshot;
    struct rev175_volume_id volume;
    struct sp133_catalog_binding binding;
};

static enum po64_status reverse_admit_explorer_action(
    void *context, struct nf85_owner actor, struct po64_snapshot expected,
    struct reverse_explorer_admission *admission)
{
    if (context != &s34_work.volume || !admission) {
        return PO64_INVALID;
    }

    struct po64_service *fs = &s34_work.volume.objects;
    struct s34_guard *guard = &s34_work.guard;
    struct po64_snapshot current;
    if (!guard->pool_mode || !s132_configured ||
        !tea133_prepare(&current)) {
        return PO64_BUSY;
    }
    if (current.mount != expected.mount ||
        current.sequence != expected.sequence) {
        return PO64_STALE;
    }

    struct ex112_queue *owner = ex133_context_find(
        &s133_contexts, actor.pid, actor.handle, actor.root);
    if (!owner || owner->state || !owner->id || owner->op != 5 ||
        owner->scope.fs != fs || owner->volume_selected ||
        owner->scope.owner.session != actor.session ||
        owner->scope.snapshot.mount != expected.mount ||
        owner->scope.snapshot.sequence != expected.sequence ||
        !owner->scope.edit_allowed ||
        !s865_system_explorer_owner(actor.pid, actor.session)) {
        return PO64_DENIED;
    }

    struct reverse_explorer_admission result = {.snapshot = current};
    enum po64_status status = rev175_bind_system(
        fs, current, installed_pool_boot_context(),
        s130_private.pool.control.layout.id, guard->ata.sectors,
        &guard->data, &guard->control, &s132_geometry, s132_generation,
        guard, &result.volume);
    if (status != PO64_OK) {
        return status;
    }
    status = sp133_catalog_bind(fs, usr_global(), &result.binding);
    if (status != PO64_OK) {
        return status;
    }
    if (result.binding.session != actor.session ||
        result.binding.profile != owner->scope.directory_root) {
        return PO64_DENIED;
    }
    *admission = result;
    return PO64_OK;
}

/* Move and retained-delete callback: only the reviewed operation is executed by
 * the protected gate. Every remount must restore the restricted profile. */
static __attribute__((unused,noinline)) enum po64_status
reverse_commit_explorer_move(void *context, const struct ex178_move_plan *plan)
{
    if (!plan) {
        return PO64_INVALID;
    }
    struct reverse_explorer_admission admission;
    enum po64_status status = reverse_admit_explorer_action(
        context, plan->owner, plan->at, &admission);
    if (status != PO64_OK) {
        return status;
    }
    const uint64_t created_at = reverse_operation_time();
    if (plan->retain_file) {
        status = reverse_scoped_retain_file_at(
            &s34_work.volume.objects, usr_global(), &admission.binding,
            admission.snapshot, admission.volume, &plan->source, created_at);
    } else {
        status = reverse_scoped_move_at(
            &s34_work.volume.objects, usr_global(), &admission.binding,
            admission.snapshot, admission.volume, &plan->source,
            &plan->destination, created_at);
    }
    status = tea133_rebound(admission.snapshot, admission.binding.session,
                            status);
    /* Report the completed production operation, without names or contents. */
    if (status == PO64_OK) {
        arch_puts(plan->retain_file ? "STYLEOS REVERSE208 DELETE" :
                                      "STYLEOS REVERSE195 MOVE");
        field("pid", plan->owner.pid);
        field("profile", admission.binding.profile);
        field("session", admission.binding.session);
        field("object", plan->source.entry.target);
        field("parent", plan->retain_file ? plan->source.entry.key.parent :
                                           plan->destination.parent);
        field("before", admission.snapshot.sequence);
        field("after", s34_work.volume.objects.pair.sequence);
        arch_putc('\n');
    }
    return status;
}

/* This callback publishes history only. The queue dispatcher rechecks
 * the rebound scope before the ordinary editor can run. In particular,
 * BUSY, FULL or UNCERTAIN cannot authorize an unjournaled mutation. */
static __attribute__((unused,noinline)) enum po64_status
reverse_commit_explorer_barrier(void *context, struct nf85_owner actor,
                               struct po64_snapshot expected, bool *history_disabled)
{
    struct reverse_explorer_admission admission;
    enum po64_status status = reverse_admit_explorer_action(
        context, actor, expected, &admission);
    if (status != PO64_OK) {
        return status;
    }
    bool disabled = false;
    status = reverse_scoped_boundary(
        &s34_work.volume.objects, usr_global(), &admission.binding,
        admission.snapshot, admission.volume, reverse_operation_time(), &disabled);
    status = tea133_rebound(admission.snapshot, admission.binding.session,
                            status);
    if (status == PO64_OK) *history_disabled = disabled;
    if (status == PO64_OK && !disabled) {
        arch_puts("STYLEOS REVERSE194 BARRIER");
        field("pid", actor.pid);
        field("profile", admission.binding.profile);
        field("session", actor.session);
        field("before", admission.snapshot.sequence);
        field("after", s34_work.volume.objects.pair.sequence);
        arch_putc('\n');
    }
    return status;
}

/* Trusted shell controller candidate. Exact last reviewed ID only; not
 * invoked by any UI/hotkey until all ordinary file routes are fenced. */
enum po64_status s133_reverse_undo(uint64_t expected){
 if(!expected)return PO64_INVALID;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();
 struct s34_guard *g=&s34_work.guard;struct po64_snapshot old;
 if(!g->pool_mode||!s132_configured||!tea133_prepare(&old))return PO64_BUSY;
 struct rev175_volume_id id;enum po64_status rc=rev175_bind_system(fs,old,installed_pool_boot_context(),
  s130_private.pool.control.layout.id,g->ata.sectors,&g->data,&g->control,&s132_geometry,s132_generation,g,&id);
 if(rc!=PO64_OK)return rc;
 struct sp133_catalog_binding binding;rc=sp133_catalog_bind(fs,u,&binding);if(rc!=PO64_OK)return rc;
 rc=rev177_scoped_undo(fs,u,&binding,old,id,expected);
 return tea133_rebound(old,binding.session,rc);
}
#ifdef STYLEOS_REVERSE_ACCEPTANCE
/* CI-only check of one actual installed weekly step. The host checks
 * which receipt is expected for its disposable clock and disk fixture.
 * The next Management review must use the newly restricted mount. */
void reverse_acceptance_weekly_step(enum reverse_retention_mode mode)
{
    struct po64_service *fs = &s34_work.volume.objects;
    struct po64_snapshot before, after;
    struct sp133_catalog_binding actor, restored;
    const struct usr_runtime *users = usr_global();
    struct reverse_maintenance_result result = {
        .retired_through = UINT64_MAX,
        .reclaimed_bytes = UINT64_MAX,
        .boundary_published = true,
    };
    const uint64_t now = reverse_operation_time();
    if (!now || po64_snapshot(fs, &before) != PO64_OK ||
        sp133_catalog_bind(fs, users, &actor) != PO64_OK) {
        arch_puts("STYLEOS REVERSE238 FAIL WEEKLY ADMISSION\n");
        return;
    }
    const enum po64_status expected = mode == REVERSE_RETENTION_WEEK
        ? PO64_END : PO64_DENIED;
    const enum po64_status status = s133_reverse_weekly_maintenance(
        true, now, &result);
    const bool changed = mode == REVERSE_RETENTION_WEEK && status == PO64_OK;
    if ((!changed && status != expected) ||
        po64_snapshot(fs, &after) != PO64_OK ||
        sp133_catalog_bind(fs, users, &restored) != PO64_OK ||
        actor.account != restored.account || actor.profile != restored.profile ||
        actor.session != restored.session || actor.epoch != restored.epoch ||
        before.mount == after.mount ||
        (changed ? after.sequence <= before.sequence : after.sequence != before.sequence) ||
        (changed ? (!result.retired_through ||
                    (result.boundary_published && result.reclaimed_bytes))
                 : (result.retired_through != UINT64_MAX ||
                    result.reclaimed_bytes != UINT64_MAX || !result.boundary_published))) {
        arch_puts("STYLEOS REVERSE238 FAIL WEEKLY IDLE");
        field("mode", mode);
        field("status", status);
        arch_putc('\n');
        return;
    }
    if (changed) {
        arch_puts("STYLEOS REVERSE239 WEEKLY STEP");
        field("through", result.retired_through);
        field("bytes", result.reclaimed_bytes);
        field("published", result.boundary_published);
        field("before", before.sequence);
        field("after", after.sequence);
        arch_putc('\n');
        return;
    }
    arch_puts("STYLEOS REVERSE238 WEEKLY IDLE");
    field("mode", mode);
    field("status", status);
    field("before", before.sequence);
    field("after", after.sequence);
    arch_putc('\n');
}

/* The installed adapter must reject missing clock authority before opening
 * the protected storage gate. Check the actual mounted snapshot and output. */
static bool reverse_acceptance_clock_refusal(void)
{
    struct po64_service *fs = &s34_work.volume.objects;
    struct po64_snapshot before, after;
    struct reverse_maintenance_result result = {
        .retired_through = UINT64_MAX,
        .reclaimed_bytes = UINT64_MAX,
        .boundary_published = true,
    };
    if (po64_snapshot(fs, &before) != PO64_OK ||
        s133_reverse_weekly_maintenance(false, 1, &result) != PO64_DENIED ||
        s133_reverse_weekly_maintenance(true, 0, &result) != PO64_DENIED ||
        s133_reverse_weekly_maintenance(false, 0, 0) != PO64_INVALID ||
        po64_snapshot(fs, &after) != PO64_OK ||
        before.mount != after.mount || before.sequence != after.sequence ||
        result.retired_through != UINT64_MAX ||
        result.reclaimed_bytes != UINT64_MAX || !result.boundary_published) {
        return false;
    }
    arch_puts("STYLEOS REVERSE235 CLOCK REFUSAL\n");
    return true;
}

/* CI-only evidence from the existing installed calendar service.
 * The host explicitly selects UTC and checks the converted timestamp.
 * This observation does not authorize any journal mutation. */
static bool reverse_acceptance_calendar(void)
{
    const uint64_t seconds = reverse_operation_time();
    if (!seconds) {
        return false;
    }
    arch_puts("STYLEOS REVERSE236 CALENDAR");
    field("utc", seconds);
    arch_putc('\n');
    return true;
}

/* CI-only trusted shell action. Never expose a raw history ID or a
 * mutation capability to applications. Read the protected latest record
 * and use exactly that ID through the ordinary candidate undo entry. */
void reverse_acceptance_undo(void)
{
    if (!reverse_acceptance_clock_refusal()) {
        arch_puts("STYLEOS REVERSE235 CLOCK REFUSAL FAILED\n");
        return;
    }
    if (!reverse_acceptance_calendar()) {
        arch_puts("STYLEOS REVERSE236 CALENDAR FAILED\n");
        return;
    }
    struct rev175_volume_id volume;
    struct rev173_summary before;
    enum po64_status status = s133_reverse_summary(&volume, &before);
    if (status != PO64_OK) {
        arch_puts("STYLEOS REVERSE196 SUMMARY FAILED");
        field("status", status);
        arch_putc('\n');
        return;
    }
    arch_puts("STYLEOS REVERSE196 SUMMARY");
    field("latest", before.latest.id);
    field("barrier", before.barrier_id);
    field("pending", before.pending.id);
    field("profile", before.latest.profile);
    field("object", before.latest.object);
    field("bytes", before.latest.bytes);
    arch_putc('\n');
    if (!before.latest.id || before.pending.id ||
        before.latest.volume_hi != volume.hi ||
        before.latest.volume_lo != volume.lo) {
        arch_puts("STYLEOS REVERSE196 NO UNDO\n");
        return;
    }
    /* Report the persisted record date separately from the legacy grammar. */
    arch_puts("STYLEOS REVERSE237 DATED");
    field("id", before.latest.id);
    field("created", before.latest.created_at);
    arch_putc('\n');
    status = s133_reverse_undo(before.latest.id);
    arch_puts("STYLEOS REVERSE196 UNDO");
    field("id", before.latest.id);
    field("status", status);
    arch_putc('\n');
    if (status != PO64_OK) {
        return;
    }
    struct rev173_summary after;
    struct rev175_volume_id reopened;
    status = s133_reverse_summary(&reopened, &after);
    arch_puts("STYLEOS REVERSE196 AFTER");
    field("status", status);
    if (status == PO64_OK) {
        field("latest", after.latest.id);
        field("barrier", after.barrier_id);
        field("pending", after.pending.id);
        field("last", after.last_id);
        field("same_volume", reopened.hi == volume.hi &&
                             reopened.lo == volume.lo);
    }
    arch_putc('\n');
}
#endif
#include <styleos/style_space_restore_133.h>
#include <styleos/style_space_mixed_restore_133.h>
#include <styleos/style_space_batch_133.h>
#include <styleos/style_space_membership_133.h>
#include <styleos/style_space_portable_build_133.h>
#include <styleos/style_space_portable_provider_133.h>
#include <styleos/style_space_portable_catalog_export_133.h>
/* Catalog page authority is separate from the create selection. A read-only
 * page holds exact rows and sequence, never a caller-controlled path. */
static struct {struct sp133_catalog_binding binding;uint64_t sequence;struct po64_row rows[PO64_PAGE_MAX];size_t count;} space133_saved;
static void space133_saved_activity(const struct sp133_catalog_binding *,uint64_t,struct s133_space_saved *);
struct space133_page_query {size_t first,cap,count;struct po64_row rows[PO64_PAGE_MAX];};
static enum po64_status space133_list_query(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct space133_page_query *p=ctx;return sp133_catalog_list(fs,u,b,s,p->first,p->rows,p->cap,&p->count);
}
enum po64_status s133_space_saved_page(size_t first,struct s133_space_saved *out,size_t cap,size_t *count,bool *more){
 space133_saved.count=0;
 if(!out||!count||!more||!cap||cap>=PO64_PAGE_MAX||first>SIZE_MAX-cap)return PO64_INVALID;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();struct po64_snapshot old;
 if(!tea133_prepare(&old))return PO64_BUSY;
 struct sp133_catalog_binding b;enum po64_status rc=sp133_catalog_bind(fs,u,&b);if(rc!=PO64_OK)return rc;
 struct space133_page_query q={.first=first,.cap=cap+1};
 rc=sp133_catalog_scoped_query(fs,u,&b,old.sequence,space133_list_query,&q);rc=tea133_rebound(old,b.session,rc);if(rc!=PO64_OK)return rc;
 *more=q.count>cap;*count=*more?cap:q.count;
 for(size_t i=0;i<*count;i++){space133_saved.rows[i]=q.rows[i];out[i]=(struct s133_space_saved){0};
  for(size_t j=0;j<q.rows[i].entry.key.length;j++)out[i].name[j]=(char)q.rows[i].entry.key.name[j];
  space133_saved_activity(&b,q.rows[i].entry.target,&out[i]);}
 space133_saved.binding=b;space133_saved.sequence=old.sequence;space133_saved.count=*count;return PO64_OK;
}
struct space133_read_query {struct po64_row row;struct sp133_restore_bytes bytes;};
static enum po64_status space133_read_saved(struct po64_service *fs,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct space133_read_query *q=ctx;return sp133_catalog_read(fs,u,b,s,&q->row,sp133_restore_sink,&q->bytes);
}
/* Trusted shell wizard. Keep lifetime tokens, not ordinal-only authority. */
static struct {struct nwc_task *tasks,*chosen;size_t count;struct sp133_selection selection;} space133;
static struct sp133_member_group *space133_groups;
static struct {struct sp133_member_group *group;struct sp133_batch batch;
 struct sp133_catalog_binding binding;uint64_t object;uint32_t focus;
 struct sp133_mixed_item *layout;size_t layout_bytes;
} space133_restore_pending;
static struct {struct sp133_batch batch;struct nwc_task *members;size_t count;
 struct sp133_catalog_binding binding;struct po64_row row;uint64_t sequence;
 uint32_t raised,focus;size_t name_bytes;uint8_t name[SD64_NAME];bool update,close;
} space133_capture_pending;
bool s133_space_capture_pending(void){return space133_capture_pending.members!=0;}
static void space133_capture_cancel(void){
 sp133_batch_cancel(&space133_capture_pending.batch);
 if(space133_capture_pending.members)s132_pool_capsule_release(0,space133_capture_pending.members,space133_capture_pending.count*sizeof(struct nwc_task));
 space133_capture_pending.members=0;space133_capture_pending.count=0;
}
static enum po64_status space133_package_preflight(void *,const struct nas133_entry *);
static enum po64_status space133_launch_package(const struct nas133_entry *,struct ws_bounds,struct s865_window_launch *);
extern uint64_t s863_pointer_read(void);
static struct sp133_member_group *space133_group_new(size_t count){
 if(!count||count>(SIZE_MAX-sizeof(struct sp133_member_group))/(2*sizeof(struct nwc_task)))return 0;
 size_t bytes=sizeof(struct sp133_member_group)+2*count*sizeof(struct nwc_task);
 struct sp133_member_group *g=s132_pool_capsule_allocate(0,bytes);if(!g)return 0;
 *g=(struct sp133_member_group){.items=(struct nwc_task *)(g+1),.capacity=count};
 g->visibility.saved=g->items+count;g->visibility.capacity=count;return g;
}
static void space133_group_free(struct sp133_member_group *g){if(g)s132_pool_capsule_release(0,g,sizeof *g+2*g->capacity*sizeof *g->items);}
void s133_space_members_tick(void){
 struct sp133_member_group **link=&space133_groups;
 while(*link){struct sp133_member_group *g=*link;sp133_member_refresh(nwc_global(),g);
  if(!g->count){*link=g->next;space133_group_free(g);continue;}
  if(g->visibility.count&&!g->closing&&s132_authenticated_session()==g->session){
   struct sp133_catalog_binding b={g->account,g->profile,usr_global()->selection_epoch,g->session};uint32_t ignored=0;
   (void)sp133_background_resume((struct nwc_service *)nwc_global(),g,&b,false,&ignored);
  }
  link=&g->next;}
}
static void space133_saved_activity(const struct sp133_catalog_binding *b,uint64_t object,struct s133_space_saved *out){
 s133_space_members_tick();
 for(struct sp133_member_group *g=space133_groups;g;g=g->next)if(sp133_member_bound(g,b,object)){out->active=true;out->closing=g->closing;out->background=g->visibility.count!=0&&!g->closing;return;}
}
static bool space133_member(const struct nwc_task *t){
 for(struct sp133_member_group *g=space133_groups;g;g=g->next)if(sp133_member_contains(g,t))return true;
 return false;
}
static void space133_group_publish(struct sp133_member_group *g,const struct sp133_catalog_binding *b,uint64_t object,size_t count){
 g->object=object;g->account=b->account;g->profile=b->profile;g->session=b->session;g->count=count;g->next=space133_groups;space133_groups=g;
}
/* Compare live supervisor-owned windows to the immutable restored plan.
 * Only publish a restored group after all exact owners, positions, sizes,
 * minimized flags and requested focus agree. No screenshot approximation. */
static void space133_layout_receipt(const char *phase,size_t index,uint32_t window,struct ws_bounds v,uint32_t flags){
 arch_puts(phase);field("index",index);field("window",window);
 field("x",(uint64_t)(int64_t)v.x);field("y",(uint64_t)(int64_t)v.y);
 field("width",v.width);field("height",v.height);field("flags",flags);arch_putc('\n');
}
static void space133_saved_layout(const uint32_t *order,const struct sp133_capture_window *w,size_t count){
 for(size_t i=0;i<count;i++)space133_layout_receipt("STYLEOS SPACE133 SAVED LAYOUT",i,order[i],
  (struct ws_bounds){w[i].x,w[i].y,w[i].width,w[i].height},w[i].flags);
}
static enum po64_status space133_restored_layout(const struct nwc_service *n,const struct nwc_task *tasks,
 const struct sp133_mixed_item *items,size_t count,uint32_t focus){
 if(!n||!tasks||!items||!count)return PO64_INVALID;
 size_t ordered=0;
 for(unsigned slot=0;slot<ws_capacity(n->windows);slot++){
  uint32_t id=ws_records_const(n->windows)[slot].id;
  for(size_t j=0;j<count;j++)if(id==tasks[j].window_id){
   if(j!=ordered++)return PO64_STALE;
   break;
  }
 }
 if(ordered!=count)return PO64_STALE;
 for(size_t i=0;i<count;i++){
  const struct sp133_restore_item *v=&items[i].view;
  struct nwc_task live;const struct ws_window *w=ws_find(n->windows,tasks[i].window_id);
  if(!w||!nwc_task_lookup(n,tasks[i].window_id,&live)||!sp133_same_owner(&tasks[i],&live)||
     w->bounds.x!=v->bounds.x||w->bounds.y!=v->bounds.y||w->bounds.width!=v->bounds.width||w->bounds.height!=v->bounds.height||
     live.minimized!=((v->flags&SP133_MINIMIZED)!=0)||((focus==live.window_id)!=((v->flags&SP133_FOCUSED)!=0)))return PO64_STALE;
 }
 for(size_t i=0;i<count;i++){
  const struct ws_window *w=ws_find(n->windows,tasks[i].window_id);
  uint32_t flags=(w->minimized?SP133_MINIMIZED:0)|(focus==w->id?SP133_FOCUSED:0);
  space133_layout_receipt("STYLEOS SPACE133 RESTORED LAYOUT",i,w->id,w->bounds,flags);
 }
 return PO64_OK;
}
static void space133_restore_layout_free(void){
 if(space133_restore_pending.layout)s132_pool_capsule_release(0,space133_restore_pending.layout,space133_restore_pending.layout_bytes);
 space133_restore_pending.layout=0;space133_restore_pending.layout_bytes=0;
}
/* Only exact freshly admitted members of an uncommitted restore may be
 * retired on cancellation. Existing groups and unrelated apps are untouched. */
static enum po64_status space133_restore_abort(enum po64_status rc){
 struct sp133_member_group *g=space133_restore_pending.group;
 sp133_batch_cancel(&space133_restore_pending.batch);
 if(g){while(g->count){const struct nwc_task *t=&g->items[--g->count];const struct pr_entry *p=pr_find(pr_global(),t->pid);
  if(p&&p->scheduler_handle==t->generation&&p->page_root==t->root&&pr_is_live(pr_global(),t->pid)&&s865_native_stop(t->pid,t->generation,true)!=PS_OK)rc=PO64_UNCERTAIN;}
  space133_group_free(g);s88_native_file_reconcile();sample69_reconcile();}
 space133_restore_pending.group=0;space133_restore_layout_free();return rc;
}
bool s133_space_restore_pending(void){return space133_restore_pending.group!=0;}
enum po64_status s133_space_restore_poll(uint32_t *focus){
 struct sp133_member_group *g=space133_restore_pending.group;
 if(!focus||!g)return PO64_STALE;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();
 struct sp133_catalog_binding b=space133_restore_pending.binding,current;
 enum po64_status rc=PO64_STALE;uint64_t now=s863_pointer_read();
 if(now&&sp133_catalog_bind(fs,u,&current)==PO64_OK&&current.account==b.account&&current.profile==b.profile&&current.session==b.session&&current.epoch==b.epoch)
  rc=sp133_batch_poll(&space133_restore_pending.batch,fs,u,now);
 if(rc==PO64_BUSY)return rc;
 struct nwc_service *n=(struct nwc_service *)nwc_global();
 for(size_t i=0;rc==PO64_OK&&i<g->count;i++){
  struct nwc_task t;if(!nwc_task_lookup(n,g->items[i].window_id,&t)||!sp133_same_owner(&g->items[i],&t)){rc=PO64_STALE;break;}
  if(t.minimized!=g->items[i].minimized&&nwc_task_set_minimized(n,&t,g->items[i].minimized)!=NWC_OK)rc=PO64_STALE;
 }
 size_t count=g->count;
 if(rc==PO64_OK)rc=space133_restored_layout(n,g->items,space133_restore_pending.layout,count,space133_restore_pending.focus);
 if(rc==PO64_OK){sp133_batch_cancel(&space133_restore_pending.batch);*focus=space133_restore_pending.focus;
  space133_group_publish(g,&b,space133_restore_pending.object,count);space133_restore_pending.group=0;space133_restore_layout_free();
 }else rc=space133_restore_abort(rc);
 arch_puts("STYLEOS SPACE133 RESTORE");field("status",rc);field("windows",count);arch_putc('\n');return rc;
}
void s133_space_cancel(void){
 space133_capture_cancel();
 if(s133_space_restore_pending()){
  enum po64_status rc=space133_restore_abort(PO64_CANCELLED);arch_puts("STYLEOS SPACE133 RESTORE CANCEL");field("status",rc);arch_putc('\n');}
 space133_saved.count=0;
 if(space133.tasks)s132_pool_capsule_release(0,space133.tasks,space133.count*sizeof *space133.tasks);
 if(space133.chosen)s132_pool_capsule_release(0,space133.chosen,space133.count*sizeof *space133.chosen);
 space133.count=0;space133.tasks=space133.chosen=0;space133.selection=(struct sp133_selection){0};
}
static struct ex112_queue *space133_queue(const struct nwc_task *t){
 return t&&s865_system_explorer_owner(t->pid,t->session_id)?ex133_context_find(&s133_contexts,t->pid,t->generation,t->root):0;
}
static bool space133_package_owner(const struct nwc_task *t){
 struct nas133_entry e;const struct usr_runtime *u=usr_global();
 if(!t||!u)return false;
 const struct nas133_live_call c={t->pid,t->generation,t->root,u->selection_epoch};
 return nas133_live_entry(&s34_work.volume.objects,u,&c,&e);
}
static bool space133_supported(const struct nwc_task *t){return space133_queue(t)||space133_package_owner(t);}
bool s133_space_begin(void){
 s133_space_cancel();s133_space_members_tick();const struct nwc_service *n=nwc_global();
 if(!s132_authenticated_session()||!s865_executor_idle())return false;
 size_t count=nwc_task_snapshot(n,0,0);if(count>SIZE_MAX/sizeof(struct nwc_task))return false;
 space133.count=count;
 if(count){space133.tasks=s132_pool_capsule_allocate(0,count*sizeof *space133.tasks);space133.chosen=s132_pool_capsule_allocate(0,count*sizeof *space133.chosen);
  if(!space133.tasks||!space133.chosen||nwc_task_snapshot(n,space133.tasks,count)!=count){s133_space_cancel();return false;}}
 if(sp133_selection_begin(n,&space133.selection,space133.chosen,count)!=PO64_OK){s133_space_cancel();return false;}return true;
}
bool s133_space_page(size_t first,struct s133_space_row *rows,size_t cap,size_t *total,size_t *selected){
 const struct nwc_service *n=nwc_global();if(!rows||!total||!selected||!sp133_selection_current(n,&space133.selection))return false;
 *total=space133.count;*selected=space133.selection.count;
 for(size_t i=0;i<cap;i++){
  rows[i]=(struct s133_space_row){0};if(first>=space133.count||i>=space133.count-first)continue;
  const struct nwc_task *t=&space133.tasks[first+i];struct nwc_task live;rows[i].window=t->window_id;
  if(!nwc_task_lookup(n,t->window_id,&live)||!sp133_same_owner(t,&live))continue;
  const struct ws_window *w=ws_find(n->windows,t->window_id);if(!w)continue;
  for(size_t j=0;j<sizeof rows[i].title-1&&w->title[j];j++)rows[i].title[j]=w->title[j];
  rows[i].cooperative=space133_package_owner(t);rows[i].supported=space133_supported(t)&&!space133_member(t);rows[i].minimized=live.minimized;
  for(size_t j=0;j<space133.selection.count;j++)if(sp133_same_owner(t,&space133.chosen[j]))rows[i].selected=true;
 }return true;
}
enum po64_status s133_space_toggle(size_t index){
 if(index>=space133.count||!space133_supported(&space133.tasks[index])||space133_member(&space133.tasks[index]))return PO64_DENIED;
 return sp133_selection_toggle(nwc_global(),&space133.selection,&space133.tasks[index]);
}
bool s133_space_quick_live(void){
 const struct nwc_service *n=nwc_global();
 if(!space133.selection.count||!sp133_selection_current(n,&space133.selection))return false;
 for(size_t i=0;i<space133.selection.count;i++){
  const struct nwc_task *t=&space133.chosen[i];struct nwc_task live;
  if(!nwc_task_lookup(n,t->window_id,&live)||!sp133_same_owner(t,&live)||!space133_supported(t)||space133_member(t))return false;
 }return true;
}
bool s133_space_task_selected(const struct nwc_task *t){
 if(!t||!sp133_selection_current(nwc_global(),&space133.selection))return false;
 struct nwc_task live;
 if(!nwc_task_lookup(nwc_global(),t->window_id,&live)||!sp133_same_owner(t,&live))return false;
 for(size_t i=0;i<space133.selection.count;i++)if(sp133_same_owner(t,&space133.chosen[i]))return true;
 return false;
}
enum po64_status s133_space_task_toggle(const struct nwc_task *t){
 if(!t)return PO64_INVALID;
 for(size_t i=0;i<space133.count;i++)if(sp133_same_owner(t,&space133.tasks[i]))return s133_space_toggle(i);
 return PO64_STALE;
}
struct space133_provider {struct sp133_explorer_state *states;size_t used,count;const struct sp133_member_group *group;};
static enum po64_status space133_capture(void *ctx,const struct nwc_task *t,struct sp133_live_state *out){
 struct space133_provider *p=ctx;struct ex112_queue *q=space133_queue(t);
 if(!q||p->used>=p->count||(p->group?!sp133_member_contains(p->group,t):space133_member(t)))return PO64_DENIED;
 return sp133_explorer_capture(q,t,&p->states[p->used++],out);
}
static enum po64_status space133_save_now(const uint8_t *name,size_t bytes,uint32_t raised,uint32_t focus,const struct sp133_batch *batch){
 const struct nwc_service *n=nwc_global();size_t count=space133.selection.count;
 if(!count||!sp133_selection_current(n,&space133.selection))return PO64_STALE;
 if(count>SIZE_MAX/sizeof(struct sp133_capture_window)||count>SIZE_MAX/sizeof(struct sp133_explorer_state)||count>SIZE_MAX/sizeof(uint32_t))return PO64_FULL;
 size_t wb=count*sizeof(struct sp133_capture_window),sb=count*sizeof(struct sp133_explorer_state),ob=count*sizeof(uint32_t);
 struct sp133_member_group *group=space133_group_new(count);
 struct sp133_capture_window *windows=s132_pool_capsule_allocate(0,wb);
 struct sp133_explorer_state *states=s132_pool_capsule_allocate(0,sb);uint32_t *order=s132_pool_capsule_allocate(0,ob);
 enum po64_status rc=PO64_FULL;
 if(group&&windows&&states&&order){
  /* Match the compositor's back-to-front order, including its raised window. */
  size_t used=0;bool top=false;
  for(unsigned i=0;i<ws_capacity(n->windows);i++){uint32_t id=ws_records_const(n->windows)[i].id;
   for(size_t j=0;j<count;j++)if(id==space133.chosen[j].window_id){if(id==raised)top=true;else if(used<count)order[used++]=id;break;}}
  if(top&&used<count)order[used++]=raised;
  struct po64_snapshot old;struct sp133_create_request request={0};struct space133_provider provider={states,0,count,0};
  if(used!=count)rc=PO64_STALE;
  else if(!tea133_prepare(&old))rc=PO64_BUSY;
  else{struct sp133_batch_provider mixed={batch,&s34_work.volume.objects,usr_global(),space133_capture,&provider};
   rc=batch?sp133_batch_prepare_create(&mixed,&s34_work.volume.objects,n,&space133.selection,order,count,focus,windows,count,name,bytes,&request):
    sp133_create_prepare(&s34_work.volume.objects,n,&space133.selection,order,count,focus,space133_capture,&provider,windows,count,name,bytes,&request);
   if(rc==PO64_OK){uint32_t sid=space133.selection.session;struct sp133_catalog_binding binding=request.binding;struct po64_row saved={0};
    for(size_t i=0;i<count;i++)for(size_t j=0;j<count;j++)if(order[i]==space133.chosen[j].window_id){group->items[i]=space133.chosen[j];break;}
    rc=sp133_create_scoped_commit_row(&s34_work.volume.objects,usr_global(),&request,true,&saved);
    rc=tea133_rebound(old,sid,rc);
    if(rc==PO64_OK){space133_saved_layout(order,windows,count);space133_group_publish(group,&binding,saved.entry.target,count);group=0;}}}
 }
 space133_group_free(group);if(order)s132_pool_capsule_release(0,order,ob);if(states)s132_pool_capsule_release(0,states,sb);if(windows)s132_pool_capsule_release(0,windows,wb);
 arch_puts("STYLEOS SPACE133 CREATE");field("status",rc);arch_putc('\n');return rc;
}
/* Reviewed catalog row; visibility only, no disk write and no app dispatch. */
enum po64_status s133_space_background(size_t index,uint32_t *focus,uint32_t *raised){
 if(!focus||!raised||index>=space133_saved.count)return PO64_STALE;
 struct po64_row row=space133_saved.rows[index];struct sp133_catalog_binding b=space133_saved.binding;uint64_t sequence=space133_saved.sequence;
 space133_saved.count=0;struct po64_snapshot old;
 if(!tea133_prepare(&old))return PO64_BUSY;
 if(old.sequence!=sequence)return PO64_STALE;
 struct sp133_catalog_binding current;
 if(sp133_catalog_bind(&s34_work.volume.objects,usr_global(),&current)!=PO64_OK||current.account!=b.account||current.profile!=b.profile||current.session!=b.session||current.epoch!=b.epoch)return PO64_STALE;
 s133_space_members_tick();
 for(struct sp133_member_group *g=space133_groups;g;g=g->next)if(sp133_member_bound(g,&b,row.entry.target)){
  enum po64_status rc=sp133_member_visibility((struct nwc_service *)nwc_global(),g,&b,row.entry.target,&g->visibility,true);
  if(rc==PO64_OK||rc==PO64_UNCERTAIN){
   for(size_t i=0;i<g->count;i++){
    struct nwc_task live;if(!nwc_task_lookup(nwc_global(),g->items[i].window_id,&live)||!sp133_same_owner(&g->items[i],&live)||!live.minimized)continue;
    if(*focus==live.window_id)*focus=0;
    if(*raised==live.window_id)*raised=0;
   }
  }
  arch_puts("STYLEOS SPACE133 BACKGROUND");field("status",rc);field("windows",g->count);arch_putc('\n');return rc;
 }
 return PO64_STALE;
}
/* Save the current exact live members; optionally submit normal Alt-F4.
 * No untrusted app executes during capture/remount/rebind. Save-only never
 * submits close requests. Save-and-close OK means queued, not exited. */
static enum po64_status space133_save_current_now(struct po64_row row,struct sp133_catalog_binding b,uint64_t sequence,uint32_t raised,uint32_t focus,bool close,const struct sp133_batch *batch){
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 if(old.sequence!=sequence)return PO64_STALE;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();struct sp133_catalog_binding current;
 if(sp133_catalog_bind(fs,u,&current)!=PO64_OK||current.account!=b.account||current.profile!=b.profile||current.session!=b.session||current.epoch!=b.epoch)return PO64_STALE;
 s133_space_members_tick();struct sp133_member_group *g=space133_groups;
 while(g&&!sp133_member_bound(g,&b,row.entry.target))g=g->next;
 if(!g||g->closing||!g->count)return PO64_BUSY;
 size_t count=g->count;
 if(count>SIZE_MAX/sizeof(struct sp133_capture_window)||count>SIZE_MAX/sizeof(struct sp133_explorer_state)||count>SIZE_MAX/sizeof(uint32_t))return PO64_FULL;
 size_t wb=count*sizeof(struct sp133_capture_window),sb=count*sizeof(struct sp133_explorer_state),ob=count*sizeof(uint32_t);
 struct sp133_capture_window *windows=s132_pool_capsule_allocate(0,wb);struct sp133_explorer_state *states=s132_pool_capsule_allocate(0,sb);uint32_t *order=s132_pool_capsule_allocate(0,ob);
 struct nwc_service *n=(struct nwc_service *)nwc_global();enum po64_status rc=PO64_FULL;
 if(windows&&states&&order){
  size_t used=0;bool top=false;
  for(unsigned i=0;i<ws_capacity(n->windows);i++){uint32_t id=ws_records_const(n->windows)[i].id;
   for(size_t j=0;j<count;j++)if(id==g->items[j].window_id){if(id==raised)top=true;else if(used<count)order[used++]=id;break;}}
  if(top&&used<count)order[used++]=raised;
  struct sp133_selection selection={.session=b.session,.epoch=b.epoch,.items=g->items,.count=count,.capacity=g->capacity};
  struct space133_provider provider={states,0,count,g};
  struct sp133_batch_provider mixed={batch,fs,u,space133_capture,&provider};
  rc=used==count?sp133_live_collect(n,&selection,order,count,g->visibility.count?0:focus,batch?sp133_batch_capture_provider:space133_capture,batch?(void *)&mixed:(void *)&provider,windows,count):PO64_STALE;
  if(rc==PO64_OK&&!sp133_background_capture_flags(g,order,windows,count))rc=PO64_STALE;
  if(rc==PO64_OK){rc=sp133_catalog_scoped_update(fs,u,&b,sequence,&row,windows,count);rc=tea133_rebound(old,b.session,rc);}
  if(rc==PO64_OK)space133_saved_layout(order,windows,count);
  if(rc==PO64_OK&&close){rc=sp133_member_request_close(n,g,&b,row.entry.target);if(g->closing)g->visibility.count=0;}
 }
 if(order)s132_pool_capsule_release(0,order,ob);if(states)s132_pool_capsule_release(0,states,sb);if(windows)s132_pool_capsule_release(0,windows,wb);
 arch_puts(close?"STYLEOS SPACE133 SAVE CLOSE REQUEST":"STYLEOS SPACE133 SAVE CURRENT");field("status",rc);field("windows",count);arch_putc('\n');return rc;
}
/* Keep only exact lifetimes during the cooperative wait. No filesystem
 * transaction is held open while an application prepares its response. */
static enum po64_status space133_capture_start(const struct nwc_task *items,size_t count,
 struct sp133_catalog_binding binding,uint64_t sequence,const struct po64_row *row,
 const uint8_t *name,size_t bytes,uint32_t raised,uint32_t focus,bool close){
 if(!items||!count||s133_space_capture_pending()||s133_space_restore_pending()||count>SIZE_MAX/sizeof(struct sp133_batch_spec)||count>SIZE_MAX/sizeof(struct nwc_task))return PO64_INVALID;
 if(!row&&(!name||!bytes||bytes>SD64_NAME))return PO64_INVALID;
 const struct nwc_service *n=nwc_global();size_t external=0;
 for(size_t i=0;i<count;i++){
  struct nwc_task live;if(!nwc_task_lookup(n,items[i].window_id,&live)||!sp133_same_owner(&items[i],&live))return PO64_STALE;
  if(space133_package_owner(&live))external++;else if(!space133_queue(&live))return PO64_DENIED;
 }
 if(!external)return PO64_END;
 size_t sb=external*sizeof(struct sp133_batch_spec),mb=count*sizeof(struct nwc_task);
 struct sp133_batch_spec *spec=s132_pool_capsule_allocate(0,sb);struct nwc_task *members=s132_pool_capsule_allocate(0,mb);
 enum po64_status rc=PO64_FULL;
 if(spec&&members){size_t used=0;
  for(size_t i=0;i<count;i++){members[i]=items[i];if(space133_package_owner(&items[i]))spec[used++]=(struct sp133_batch_spec){.owner={items[i].pid,items[i].generation,items[i].root,binding.epoch}};}
  uint64_t now=s863_pointer_read();
  rc=now&&used==external?sp133_batch_begin(&space133_capture_pending.batch,&space133_exchanges,&s34_work.volume.objects,usr_global(),SP133_CAPTURE,spec,used,now,UINT64_C(30000000000)):PO64_BUSY;
  if(rc==PO64_OK){space133_capture_pending.members=members;members=0;space133_capture_pending.count=count;
   space133_capture_pending.binding=binding;space133_capture_pending.sequence=sequence;space133_capture_pending.update=row!=0;
   if(row)space133_capture_pending.row=*row;else for(size_t i=0;i<bytes;i++)space133_capture_pending.name[i]=name[i];
   space133_capture_pending.name_bytes=bytes;space133_capture_pending.raised=raised;space133_capture_pending.focus=focus;space133_capture_pending.close=close;rc=PO64_BUSY;}
 }
 if(spec)s132_pool_capsule_release(0,spec,sb);if(members)s132_pool_capsule_release(0,members,mb);return rc;
}
static bool space133_capture_same(const struct nwc_task *items,size_t count){
 if(count!=space133_capture_pending.count||!items)return false;
 for(size_t i=0;i<count;i++)if(!sp133_same_owner(&items[i],&space133_capture_pending.members[i]))return false;
 return true;
}
enum po64_status s133_space_capture_poll(void){
 if(!s133_space_capture_pending())return PO64_STALE;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();
 struct sp133_catalog_binding b=space133_capture_pending.binding,current;
 enum po64_status rc=PO64_STALE;uint64_t now=s863_pointer_read();
 if(now&&sp133_catalog_bind(fs,u,&current)==PO64_OK&&current.account==b.account&&current.profile==b.profile&&current.session==b.session&&current.epoch==b.epoch)
  rc=sp133_batch_poll(&space133_capture_pending.batch,fs,u,now);
 if(rc==PO64_BUSY)return rc;
 if(rc==PO64_OK){
  if(space133_capture_pending.update){
   s133_space_members_tick();struct sp133_member_group *g=space133_groups;
   while(g&&!sp133_member_bound(g,&b,space133_capture_pending.row.entry.target))g=g->next;
   rc=g&&!g->closing&&space133_capture_same(g->items,g->count)?space133_save_current_now(space133_capture_pending.row,b,space133_capture_pending.sequence,space133_capture_pending.raised,space133_capture_pending.focus,space133_capture_pending.close,&space133_capture_pending.batch):PO64_STALE;
  }else rc=sp133_selection_current(nwc_global(),&space133.selection)&&space133_capture_same(space133.selection.items,space133.selection.count)?space133_save_now(space133_capture_pending.name,space133_capture_pending.name_bytes,space133_capture_pending.raised,space133_capture_pending.focus,&space133_capture_pending.batch):PO64_STALE;
 }
 space133_capture_cancel();arch_puts("STYLEOS SPACE133 CAPTURE RESULT");field("status",rc);arch_putc('\n');return rc;
}
enum po64_status s133_space_save(const uint8_t *name,size_t bytes,uint32_t raised,uint32_t focus){
 if(!space133.selection.count||!sp133_selection_current(nwc_global(),&space133.selection))return PO64_STALE;
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 struct sp133_catalog_binding b;enum po64_status rc=sp133_catalog_bind(&s34_work.volume.objects,usr_global(),&b);if(rc!=PO64_OK)return rc;
 rc=space133_capture_start(space133.selection.items,space133.selection.count,b,old.sequence,0,name,bytes,raised,focus,false);
 if(rc==PO64_END)rc=space133_save_now(name,bytes,raised,focus,0);
 if(!s133_space_capture_pending())s133_space_cancel();return rc;
}
static enum po64_status space133_save_current(size_t index,uint32_t raised,uint32_t focus,bool close){
 if(index>=space133_saved.count)return PO64_STALE;
 struct po64_row row=space133_saved.rows[index];struct sp133_catalog_binding b=space133_saved.binding;uint64_t sequence=space133_saved.sequence;space133_saved.count=0;
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 if(old.sequence!=sequence)return PO64_STALE;
 struct sp133_catalog_binding current;if(sp133_catalog_bind(&s34_work.volume.objects,usr_global(),&current)!=PO64_OK||current.account!=b.account||current.profile!=b.profile||current.session!=b.session||current.epoch!=b.epoch)return PO64_STALE;
 s133_space_members_tick();struct sp133_member_group *g=space133_groups;
 while(g&&!sp133_member_bound(g,&b,row.entry.target))g=g->next;
 if(!g||g->closing||!g->count)return PO64_BUSY;
 enum po64_status rc=space133_capture_start(g->items,g->count,b,sequence,&row,0,0,raised,focus,close);
 return rc==PO64_END?space133_save_current_now(row,b,sequence,raised,focus,close,0):rc;
}
enum po64_status s133_space_save_current(size_t index,uint32_t raised,uint32_t focus){return space133_save_current(index,raised,focus,false);}
enum po64_status s133_space_save_close(size_t index,uint32_t raised,uint32_t focus){return space133_save_current(index,raised,focus,true);}
/* Restore only after complete validation and a fresh normal process admission.
 * Until this synchronous command returns, no new app has been dispatched.
 * Roll back only our own newly admitted processes on any failure. */
enum po64_status s133_space_restore(size_t index,uint32_t *focus){
 if(!focus||index>=space133_saved.count)return PO64_STALE;
 struct po64_row row=space133_saved.rows[index];struct sp133_catalog_binding b=space133_saved.binding;uint64_t sequence=space133_saved.sequence;
 space133_saved.count=0;
 if(row.bytes>SIZE_MAX||row.bytes<SP133_HEADER)return PO64_INVALID;
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 if(old.sequence!=sequence)return PO64_STALE;
 struct po64_service *fs=&s34_work.volume.objects;const struct usr_runtime *u=usr_global();
 struct sp133_catalog_binding current;
 if(sp133_catalog_bind(fs,u,&current)!=PO64_OK||current.account!=b.account||current.profile!=b.profile||current.session!=b.session||current.epoch!=b.epoch)return PO64_STALE;
 s133_space_members_tick();
 for(struct sp133_member_group *g=space133_groups;g;g=g->next)if(sp133_member_bound(g,&b,row.entry.target)){
  if(g->visibility.count){
   enum po64_status rc=sp133_background_resume((struct nwc_service *)nwc_global(),g,&b,true,focus);
   arch_puts("STYLEOS SPACE133 FOREGROUND");field("status",rc);field("windows",g->count);arch_putc('\n');return rc;
  }
  enum po64_status rc=sp133_member_activate((struct nwc_service *)nwc_global(),g,&b,row.entry.target,focus);
  if(rc!=PO64_END)return rc;
 }
 struct space133_read_query q={.row=row,.bytes={.bytes=(size_t)row.bytes}};
 q.bytes.data=s132_pool_capsule_allocate(0,q.bytes.bytes);if(!q.bytes.data)return PO64_FULL;
 enum po64_status rc=sp133_catalog_scoped_query(fs,u,&b,sequence,space133_read_saved,&q);rc=tea133_rebound(old,b.session,rc);
 struct sp133_manifest m={0};size_t count=0,used=0,ib=0,sb=0,external=0;uint32_t target=0;
 struct sp133_mixed_item *items=0;struct sp133_batch_spec *spec=0;struct nwc_task *tasks=0;struct sp133_member_group *group=0;struct nwc_service *n=(struct nwc_service *)nwc_global();
 if(rc==PO64_OK){if(q.bytes.received!=q.bytes.bytes)rc=PO64_CORRUPT;else rc=sp133_verify(sp133_restore_reader,&q.bytes,q.bytes.bytes,&m);}
 if(rc==PO64_OK){if(!m.count||m.count>SIZE_MAX/sizeof *items||m.count>SIZE_MAX/sizeof *spec)rc=PO64_FULL;
  else{ib=(size_t)m.count*sizeof *items;items=s132_pool_capsule_allocate(0,ib);group=space133_group_new((size_t)m.count);tasks=group?group->items:0;
   rc=items&&tasks?sp133_mixed_restore_plan(fs,u,&q.bytes,items,(size_t)m.count,&count,space133_package_preflight,0):PO64_FULL;}}
 if(rc==PO64_OK){for(size_t i=0;i<count;i++)if(items[i].view.provider)external++;
  if(external){sb=external*sizeof *spec;spec=s132_pool_capsule_allocate(0,sb);if(!spec)rc=PO64_FULL;}}
 size_t members=0;
 for(size_t i=0;rc==PO64_OK&&i<count;i++){
  if(s132_authenticated_session()!=b.session||u->selection_epoch!=b.epoch){rc=PO64_STALE;break;}
  const struct sp133_restore_item *v=&items[i].view;struct s865_window_launch receipt={0};
  if(v->provider)rc=space133_launch_package(&items[i].package,v->bounds,&receipt);
  else if(!s865_launch_system_explorer_restored(v->bounds,&receipt))rc=PO64_FULL;
  if(rc!=PO64_OK)break;
  const struct pr_entry *owner=pr_find(pr_global(),receipt.pid);
  if(!owner||!owner->scheduler_handle||!receipt.window){rc=PO64_UNCERTAIN;break;}
  tasks[used++]=(struct nwc_task){.window_id=receipt.window,.pid=receipt.pid,.generation=owner->scheduler_handle,.root=owner->page_root,.session_id=b.session,.minimized=(v->flags&SP133_MINIMIZED)!=0};
  struct nwc_task t;if(!nwc_task_lookup(n,receipt.window,&t)||!sp133_same_owner(&tasks[used-1],&t)){rc=PO64_STALE;break;}
  if(v->provider){spec[members++]=(struct sp133_batch_spec){.owner={t.pid,t.generation,t.root,b.epoch},.package=&items[i].identity,.schema=v->schema,.state=v->state,.bytes=v->state_bytes};}
  else rc=sp133_explorer_restore(space133_queue(&t),v->schema,v->state,v->state_bytes);
  if(rc==PO64_OK&&!external&&(v->flags&SP133_MINIMIZED)&&nwc_task_set_minimized(n,&t,true)!=NWC_OK)rc=PO64_STALE;
  if(rc==PO64_OK&&(v->flags&SP133_FOCUSED))target=receipt.window;
 }
 if(rc==PO64_OK&&external){
  uint64_t now=s863_pointer_read();
  rc=now&&members==external?sp133_batch_begin(&space133_restore_pending.batch,&space133_exchanges,fs,u,SP133_APPLY,spec,members,now,UINT64_C(30000000000)):PO64_BUSY;
  if(rc==PO64_OK){group->count=used;space133_restore_pending.group=group;space133_restore_pending.binding=b;
   space133_restore_pending.object=row.entry.target;space133_restore_pending.focus=target;
   space133_restore_pending.layout=items;space133_restore_pending.layout_bytes=ib;items=0;group=0;rc=PO64_BUSY;}
 }
 if(group&&rc==PO64_OK)rc=space133_restored_layout(n,tasks,items,count,target);
 if(group){if(rc!=PO64_OK){while(used){const struct nwc_task *t=&tasks[--used];if(s865_native_stop(t->pid,t->generation,true)!=PS_OK)rc=PO64_UNCERTAIN;}s88_native_file_reconcile();sample69_reconcile();}
  else{*focus=target;space133_group_publish(group,&b,row.entry.target,used);group=0;}}
 space133_group_free(group);if(spec)s132_pool_capsule_release(0,spec,sb);if(items)s132_pool_capsule_release(0,items,ib);s132_pool_capsule_release(0,q.bytes.data,q.bytes.bytes);
 if(s133_space_restore_pending())return PO64_BUSY;
 arch_puts("STYLEOS SPACE133 RESTORE");field("status",rc);field("windows",count);arch_putc('\n');return rc;
}
/* All Capsule data jobs use the same exclusive remount/rebind as ordinary
 * package installation. Only the safe poll executes storage IO. These
 * entry points are supervisor-only; the wire continuation below is separate. */
struct capsule133_gate {struct po64_snapshot old;uint32_t sid;};
static bool capsule133_gate_begin(void *ctx){
 struct capsule133_gate *g=ctx;g->sid=s132_authenticated_session();
 return g->sid&&tea133_prepare(&g->old);
}
static enum po64_status capsule133_gate_finish(void *ctx,enum po64_status rc){
 struct capsule133_gate *g=ctx;return tea133_rebound(g->old,g->sid,rc);
}
/* The trusted selection/review UI will call this bridge, not the private
 * filesystem codec directly. Reuse the installed storage boundary, actual
 * hardware entropy and the existing resource-sized package allocator. */
enum po64_status s133_capsule_export_selected(struct po64_snapshot reviewed,const struct sd64_key *dest,
 const struct nas133_entry *apps,size_t count,const struct sc133_export_file *files,size_t file_count,
 bool approved,bool (*cancel)(void *),void *authority,struct po64_row *out){
 if(!approved)return PO64_DENIED;
 if(!dest||!sd64_key_valid(dest)||!out||!apps||!count||(file_count&&!files))return PO64_INVALID;
 struct sc133_export_measurement m;
 enum po64_status rc=sc133_export_measure(apps,count,files,file_count,true,&m);
 if(rc!=PO64_OK)return rc;
 if(m.package_scratch>SIZE_MAX||!styleos_package_size_valid(m.package_scratch))return PO64_INVALID;
 struct capsule133_gate g={0};
 if(!capsule133_gate_begin(&g))return PO64_BUSY;
 if(g.old.mount!=reviewed.mount||g.old.sequence!=reviewed.sequence)return PO64_STALE;
 if(cancel&&cancel(authority))return PO64_CANCELLED;
 size_t n=(size_t)m.package_scratch;uint8_t *scratch=tea_scratch_acquire(n);
 if(!scratch)return PO64_FULL;
 struct po64_row published;
 rc=sc133_export_disk_portable(&s34_work.volume.objects,usr_global(),g.old,dest,apps,count,files,file_count,
    (struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release},s132_random,0,
    cancel,authority,scratch,n,true,&published);
 tea_scratch_release(scratch,n);
 rc=capsule133_gate_finish(&g,rc);
 if(rc==PO64_OK)*out=published;
 return rc;
}
/* Supervisor-only state export. Reuse the same quiesce/rebind boundary;
 * no executable package scratch and no raw protected mount exposed to UI. */
static enum po64_status s133_capsule_export_state_selected(struct po64_snapshot reviewed,const struct sd64_key *dest,
 const struct nas133_entry *app,const struct sc133_export_file *files,size_t count,bool (*cancel)(void *),void *authority,struct po64_row *out){
 struct capsule133_gate g={0};if(!capsule133_gate_begin(&g))return PO64_BUSY;
 if(g.old.mount!=reviewed.mount||g.old.sequence!=reviewed.sequence)return PO64_STALE;
 enum po64_status rc=sc133_export_state_disk(&s34_work.volume.objects,usr_global(),g.old,dest,app,files,count,
    (struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release},s132_random,0,cancel,authority,true,out);
 return capsule133_gate_finish(&g,rc);
}
static enum po64_status s133_capsule_state_page(const struct nas133_entry *app,enum nac133_area area,
 const uint8_t *path,size_t length,uint64_t first,struct po64_row *rows,size_t cap,size_t *count){
 struct capsule133_gate g={0};if(!capsule133_gate_begin(&g))return PO64_BUSY;
 enum po64_status rc=nas133_state_export_page(&s34_work.volume.objects,usr_global(),app,area,path,length,first,rows,cap,count);
 return capsule133_gate_finish(&g,rc);
}
static void capsule133_pump(void){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return;
 struct capsule133_gate g={0};(void)nas133_jobs_pump(&capsule133_jobs,capsule133_gate_begin,capsule133_gate_finish,&g);
}
enum po64_status s133_capsule_submit(const struct nas133_live_call *caller,enum nas133_job_op op,
 enum nac133_area area,const uint8_t *path,size_t length,uint64_t offset,uint64_t id,uint64_t revision,
 const uint8_t *data,size_t bytes,uint64_t *request){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return PO64_DENIED;
 return nas133_job_submit(&capsule133_jobs,caller,op,area,path,length,offset,id,revision,data,bytes,request);
}
enum po64_status s133_capsule_review(uint64_t *id,struct nas133_job_info *out){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return PO64_DENIED;
 return nas133_job_next_review(&capsule133_jobs,id,out);
}
enum po64_status s133_capsule_decide(uint64_t id,bool approve){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return PO64_DENIED;
 return nas133_job_decide(&capsule133_jobs,id,approve);
}
enum po64_status s133_capsule_take(const struct nas133_live_call *caller,uint64_t id,uint8_t *out,size_t cap,
 struct nac133_data_version *version,enum po64_status *status){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return PO64_DENIED;
 return nas133_job_take(&capsule133_jobs,caller,id,out,cap,version,status);
}
enum po64_status s133_capsule_cancel(const struct nas133_live_call *caller,uint64_t id){
 if(!s865_executor_idle()||!capsule133_jobs.fs)return PO64_DENIED;
 return nas133_job_cancel(&capsule133_jobs,caller,id);
}
#include "../../sdk/native/include/styleos/capsule_wire_v1.h"
_Static_assert((int)STY_CAP_OK==(int)PO64_OK&&(int)STY_CAP_END==(int)PO64_END,"Capsule status ABI");
/* Only the authenticated executor continuation calls this. All users are
 * quiesced; preflight every span before taking a receipt. The safe pump,
 * never this continuation, performs storage IO. */
uint64_t s133_capsule_wire_call(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value){
 *value=0;
 const struct usr_runtime *u=usr_global();struct usr_package_identity pkg;struct usr_principal principal;
 if(!capsule133_jobs.fs)return STY_CAP_UNAVAILABLE;
 if(!u||usr_resolve_package(u,pid,handle,root,&pkg,&principal)!=USR_OK)return PO64_DENIED;
 struct nas133_live_call caller={pid,handle,root,u->selection_epoch};
 if(op==STY_CAPSULE_CANCEL)return token&&!address&&!size?nas133_job_cancel(&capsule133_jobs,&caller,token):PO64_INVALID;
 if(op==STY_CAPSULE_READ||op==STY_CAPSULE_WRITE){
  struct sty_capsule_request req;
  if(token||size!=sizeof req||!sty_capsule_span(address,size)||
     !s865_native_copy_data(slot,pid,handle,root,address,&req,sizeof req)||!sty_capsule_request_valid(op,&req))return PO64_INVALID;
  bool write=op==STY_CAPSULE_WRITE;size_t len=(size_t)req.path_bytes,n=write?(size_t)req.bytes:0;
  if(!s865_native_buffer(slot,pid,handle,root,req.path,0,len,false)||
     (n&&!s865_native_buffer(slot,pid,handle,root,req.data,0,n,false)))return PO64_INVALID;
  uint8_t *scratch=s132_pool_capsule_allocate(0,len+n);if(!scratch)return PO64_FULL;
  enum po64_status rc=PO64_INVALID;
  if(s865_native_copy_data(slot,pid,handle,root,req.path,scratch,len)&&
     (!n||s865_native_copy_data(slot,pid,handle,root,req.data,scratch+len,n)))
   rc=nas133_job_submit(&capsule133_jobs,&caller,write?NAS133_JOB_WRITE:NAS133_JOB_READ,
    (enum nac133_area)req.area,scratch,len,req.offset,req.id,req.revision,write?scratch+len:0,(size_t)req.bytes,value);
  s132_pool_capsule_release(0,scratch,len+n);return rc;
 }
 if(op==STY_CAPSULE_TAKE){
  if(!sty_capsule_take_valid(token,address,size)||!s865_native_buffer(slot,pid,handle,root,address,0,(size_t)size,true))return PO64_INVALID;
  size_t cap=(size_t)size-sizeof(struct sty_capsule_receipt);
  uint8_t *scratch=cap?s132_pool_capsule_allocate(0,cap):0;if(cap&&!scratch)return PO64_FULL;
  struct nac133_data_version version={0};enum po64_status result=PO64_INVALID;
  enum po64_status rc=nas133_job_take(&capsule133_jobs,&caller,token,scratch,cap,&version,&result);
  if(rc==PO64_OK){
   struct sty_capsule_receipt receipt={(uint64_t)result,version.id,version.revision,version.bytes,version.copied};
   if(version.copied>cap||!s865_native_buffer(slot,pid,handle,root,address,&receipt,sizeof receipt,true)||
      (version.copied&&!s865_native_buffer(slot,pid,handle,root,address+sizeof receipt,scratch,version.copied,true)))fail("133-capsule-receipt-copy");
   *value=sizeof receipt+version.copied;
   arch_puts("STYLEOS CAPSULE133 WIRE TAKE");field("pid",pid);field("gen",handle);field("root",root);field("request",token);field("status",result);field("bytes",version.copied);arch_putc('\n');
  }
  if(scratch)s132_pool_capsule_release(0,scratch,cap);return rc;
 }
 return PO64_INVALID;
}
/* Application-facing continuation; only the trusted Space coordinator can
 * begin a request. Reuse the native private-buffer service for every copy. */
struct space133_wire_actor {unsigned slot;struct nas133_live_call owner;};
static bool space133_wire_access(void *context,uint64_t address,void *buffer,size_t bytes,bool write){
 const struct space133_wire_actor *a=context;
 return s865_native_buffer(a->slot,a->owner.pid,a->owner.handle,a->owner.root,address,buffer,bytes,write);
}
uint64_t s133_space_wire_call(unsigned slot,uint32_t pid,uint64_t handle,uint64_t root,
 uint64_t op,uint64_t token,uint64_t address,uint64_t size,uint64_t *value){
 *value=0;const struct usr_runtime *u=usr_global();
 if(!capsule133_jobs.fs||!space133_exchanges.memory.allocate)return STY_SPACE_UNAVAILABLE;
 if(!u||!u->ready)return PO64_DENIED;
 struct space133_wire_actor a={slot,{pid,handle,root,u->selection_epoch}};
 return sp133_wire_call(&space133_exchanges,&s34_work.volume.objects,u,&a.owner,
  (struct sp133_wire_memory){&a,space133_wire_access},op,token,address,size,value);
}
void s133_tea_decide(bool accept){
 if(tea133.state==5){
  if(!accept){tea133_reset();arch_puts("STYLEOS CAPSULE133 IMPORT CANCEL\n");return;}
  struct s133_import_page p;if(!tea133.shown||!s133_capsule_import_page(&p)||!p.last)return;
  if(p.needs_close){
   if(tea133_serial==UINT64_MAX)return;
   enum po64_status rc=sc133_defer_explorer_state(&s34_work.volume.objects,usr_global(),&capsule133_state_import,&tea133_deferred);
   if(rc==PO64_OK){tea133.detached=true;tea133.state=6;tea133.token=++tea133_serial;tea133.index=tea133.offset=tea133.choice_revision=0;tea133.policy=SC133_STATE_EXACT;tea133.shown=false;}
   else{sc133_cancel_state_disk(&capsule133_state_import);tea133.state=4;}
   return;
  }
  struct po64_snapshot old;enum po64_status rc=PO64_BUSY;
  if(tea133_prepare(&old)){
   if(p.workspace){
    struct sp133_pi_result result;
    struct sd64_key name=workspace133_import.decoded.name;
    rc=sp133_pi_restore_new(&s34_work.volume.objects,usr_global(),&workspace133_import,&name,
       workspace133_closure,sp133_pp_localize,0,true,0,0,&result);
    arch_puts("STYLEOS SPACE133 CAPSULE IMPORT");field("status",rc);field("created",result.created);field("installed",result.installed);field("published",result.published);arch_putc('\n');
   }else if(p.builtin_explorer)rc=sc133_commit_explorer_state_disk(&s34_work.volume.objects,usr_global(),&capsule133_state_import,tea133.policy,true,tea133_explorers_closed(),0,0);
   else rc=tea133.state_only?sc133_commit_state_disk_policy(&s34_work.volume.objects,usr_global(),&capsule133_state_import,tea133.policy,true,0,0):sc133_commit_managed_install(&s34_work.volume.objects,usr_global(),&capsule133_import,true,0,0);
   rc=tea133_rebound(old,tea133.owner.session,rc);
  }
  workspace133_cancel();sc133_cancel_state_disk(&capsule133_state_import);sc133_cancel_managed_install(&capsule133_import);tea133.state=rc==PO64_OK?3:4;
  arch_puts("STYLEOS CAPSULE133 IMPORT COMMIT");field("status",rc);arch_putc('\n');return;
 }
 if(tea133.state!=2||!accept){if(tea133.state==2)arch_puts("STYLEOS TEA133 CANCEL\n");tea133_reset();return;}
 enum po64_status rc=PO64_BUSY;struct po64_snapshot old;
 if(tea133_owner()&&tea133_prepare(&old)){
  struct po64_service *fs=&s34_work.volume.objects;
  size_t n=(size_t)tea133.ticket.source.bytes;uint8_t *scratch=tea_scratch_acquire(n);rc=PO64_FULL;
  if(scratch){rc=nas133_install(fs,usr_global(),&tea133.ticket,!tea133.ticket.review.signed_package,true,scratch,n);tea_scratch_release(scratch,n);}
  rc=tea133_rebound(old,tea133.owner.session,rc);
 }
 tea133.state=rc==PO64_OK?3:4;arch_puts("STYLEOS TEA133 INSTALL");field("status",rc);arch_putc('\n');
}
/* The shell receives only a copied identity and reviewed title. The original
 * package is never kept in a menu cache, nor admitted by a filename. */
static enum po64_status s133_catalog_page(uint64_t ordinal,struct start132_app *out,size_t cap,size_t *count,bool *more){
 if(!count||!more||(cap&&!out))return PO64_INVALID;
 *count=0;*more=false;
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 struct po64_service *fs=&s34_work.volume.objects;uint32_t sid=s132_authenticated_session();
 enum po64_status rc=nas133_page(fs,usr_global(),ordinal,out,cap,count,more,tea_scratch_acquire,tea_scratch_release);
 rc=tea133_rebound(old,sid,rc);
 if(rc!=PO64_OK){*count=0;*more=false;return rc;}
 for(size_t i=0;i<*count;i++){
  arch_puts("STYLEOS TEA133 CATALOG ENTRY");field("ordinal",ordinal+i);field("session",sid);arch_putc('\n');
 }
 return rc;
}
/* Review all package records before any mixed-space admission. Ordinary
 * catalog launch and mixed restore share the same exact package loader. */
static enum po64_status space133_package_load(const struct nas133_entry *e,uint8_t *scratch,size_t n,struct nta133_review *review,size_t *bytes){
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 uint32_t sid=s132_authenticated_session();if(sid!=e->actor.session)return PO64_STALE;
 enum po64_status rc=nas133_load(&s34_work.volume.objects,usr_global(),e,scratch,n,review,bytes);
 return tea133_rebound(old,sid,rc);
}
static enum po64_status space133_package_preflight(void *context,const struct nas133_entry *e){
 (void)context;size_t n=(size_t)e->bytes,bytes=0;uint8_t *scratch=tea_scratch_acquire(n);if(!scratch)return PO64_FULL;
 struct nta133_review review;enum po64_status rc=space133_package_load(e,scratch,n,&review,&bytes);
 if(rc==PO64_OK&&bytes!=n)rc=PO64_CORRUPT;
 tea_scratch_release(scratch,n);return rc;
}
static enum po64_status space133_launch_package(const struct nas133_entry *e,struct ws_bounds bounds,struct s865_window_launch *receipt){
 if(!e||!receipt||!styleos_package_size_valid(e->bytes))return PO64_INVALID;
 size_t n=(size_t)e->bytes,bytes=0;uint8_t *scratch=tea_scratch_acquire(n);if(!scratch)return PO64_FULL;
 struct nta133_review review;enum po64_status rc=space133_package_load(e,scratch,n,&review,&bytes);
 struct ntp105_view v;struct s865_window_launch out={0};uint32_t sid=e->actor.session;
 if(rc==PO64_OK){if(bytes!=n||s132_authenticated_session()!=sid||review.payload_offset>=n||ntp105_inspect(scratch+review.payload_offset,n-review.payload_offset,&v)!=NTP_OK)rc=PO64_STALE;
  else{const size_t payload=n-review.payload_offset;
   const struct nts_pin pin={review.payload_sha,review.elf_sha,v.manifest,v.manifest_bytes,(uint32_t)payload};
   if(s865_native_launch_tea(scratch+review.payload_offset,payload,&pin,sid,review.title,bounds,&out)!=PS_OK)rc=PO64_FULL;
   else{const struct pr_entry *p=pr_find(pr_global(),out.pid);
    if(!p||!p->scheduler_handle||!p->page_root)fail("133-catalog-launch-owner");
    uint64_t gen=p->scheduler_handle,root=p->page_root;
    if(usr_record_package((struct usr_runtime *)usr_global(),out.pid,gen,root,review.package_sha,bytes)!=USR_OK){
     if(s865_native_stop(out.pid,gen,true)!=PS_OK)fail("133-catalog-package-rollback");rc=PO64_DENIED;
    }else{
     arch_puts("STYLEOS TEA133 PACKAGE OWNER");field("pid",out.pid);field("gen",gen);field("root",root);arch_putc('\n');
     static const char hex[]="0123456789abcdef";
     arch_puts("STYLEOS TEA133 PACKAGE IDENTITY");field("pid",out.pid);field("gen",gen);field("root",root);field("bytes",e->bytes);arch_puts(" sha256=");
     for(unsigned i=0;i<32;i++){arch_putc(hex[e->sha[i]>>4]);arch_putc(hex[e->sha[i]&15]);}arch_putc('\n');
     if(!sample69_publish_receipt(out))fail("133-catalog-launch-receipt");
     *receipt=out;
     arch_puts("STYLEOS TEA133 CATALOG LAUNCH");field("pid",out.pid);field("session",sid);arch_putc('\n');
    }
   }
  }
 }
 tea_scratch_release(scratch,n);return rc;
}
static bool s133_catalog_launch(const struct start132_app *entry){
 if(!entry||!entry->local||!styleos_package_size_valid(entry->bytes))return false;
 struct nas133_entry e={.actor={entry->account,entry->profile,entry->epoch,entry->session},.bytes=entry->bytes};
 for(unsigned i=0;i<32;i++)e.sha[i]=entry->digest[i];
 struct s865_window_launch out={0};return space133_launch_package(&e,(struct ws_bounds){100,80,640,400},&out)==PO64_OK;
}
static bool s133_catalog_remove(const struct start132_app *entry){
 if(!entry||!entry->local||!styleos_package_size_valid(entry->bytes))return false;
 struct po64_snapshot old;if(!tea133_prepare(&old))return false;
 uint32_t sid=s132_authenticated_session();
 if(sid!=entry->session)return false;
 struct nas133_entry e={.actor={entry->account,entry->profile,entry->epoch,entry->session},.bytes=entry->bytes};
 for(unsigned i=0;i<32;i++)e.sha[i]=entry->digest[i];
 enum po64_status rc=nas133_remove(&s34_work.volume.objects,usr_global(),&e,true);
 rc=tea133_rebound(old,sid,rc);
 arch_puts("STYLEOS TEA133 REMOVE");field("status",rc);field("session",sid);arch_putc('\n');
 return rc==PO64_OK;
}
/* Native Capsule export wizard. Every selection belongs to a private,
 * immutable snapshot and local actor. A viewport is not a storage quota.
 * Nothing is exported before the exact destination and each record were
 * presented, and the final one-shot local approval was received. */
struct ce133_app {struct ce133_app *next;struct nas133_entry entry;char title[64];};
struct ce133_file {struct ce133_file *next;struct po64_row row;enum nac133_area area;size_t n;uint8_t path[];};
struct ce133_dir {struct ce133_dir *up;struct po64_row row;size_t n;uint8_t path[];};
static struct {
 uint64_t token,revision,first,review,offset;unsigned screen;bool shown,state_only,builtin_explorer,workspace;
 struct sp133_pb space;struct sp133_pb_inventory space_inventory;struct sp133_pm_group space_group;
 uint8_t *space_path;size_t space_path_cap;
 struct nas133_binding actor;struct po64_snapshot snapshot;
 struct ce133_app *apps;struct ce133_file *files;struct ce133_dir *dir;
 struct sd64_key dest,name_draft;struct ce133_dir *destdir;
 struct s133_export_view view;
} ce133;
static uint64_t ce133_serial;
static struct po64_service *ce133_fs(void){return &s34_work.volume.objects;}
static void ce133_free_dir(struct ce133_dir **root){while(*root){struct ce133_dir *p=*root;*root=p->up;s132_pool_capsule_release(0,p,sizeof *p+p->n);}}
static void ce133_free_files(struct ce133_file **head){while(*head){struct ce133_file *p=*head;*head=p->next;s132_pool_capsule_release(0,p,sizeof *p+p->n);}}
static void ce133_reset(void){sp133_pb_inventory_cancel(&ce133.space_inventory);sp133_pb_cancel(&ce133.space);if(ce133.space_path)s132_pool_capsule_release(0,ce133.space_path,ce133.space_path_cap);while(ce133.apps){struct ce133_app *p=ce133.apps;ce133.apps=p->next;s132_pool_capsule_release(0,p,sizeof *p);}ce133_free_files(&ce133.files);ce133_free_dir(&ce133.dir);ce133_free_dir(&ce133.destdir);for(size_t i=0;i<sizeof ce133;i++)((uint8_t*)&ce133)[i]=0;}
static bool ce133_session(void){const struct usr_runtime *u=usr_global();const struct usr_session *s=u?usr_find(u,u->selected_session):0;
 return s&&s->state==USR_ACTIVE&&s->account_id==ce133.actor.account&&s->id==ce133.actor.session&&u->selection_epoch==ce133.actor.epoch;}
static bool ce133_actor(void){struct po64_service *fs=ce133_fs();return ce133_session()&&fs->namespace_root==ce133.actor.profile&&fs->namespace_account==ce133.actor.account&&fs->namespace_session==ce133.actor.session;}
static bool ce133_live(void){return ce133.token&&ce133_actor()&&po64_snapshot_available(ce133_fs(),ce133.snapshot);}
static void ce133_bump(void){if(ce133.revision==UINT64_MAX){ce133_reset();return;}ce133.revision++;ce133.shown=false;}
static uint64_t ce133_parent(void){return ce133.dir?ce133.dir->row.entry.target:ce133.actor.profile;}
static bool ce133_equal(const uint8_t *a,const uint8_t *b,size_t n){for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;return true;}
static struct ce133_app *ce133_find_app(const uint8_t *sha){for(struct ce133_app *a=ce133.apps;a;a=a->next)if(ce133_equal(a->entry.sha,sha,32))return a;return 0;}
static bool ce133_add_app(const struct start132_app *a){if(!a||!a->local||a->account!=ce133.actor.account||a->profile!=ce133.actor.profile||a->epoch!=ce133.actor.epoch||a->session!=ce133.actor.session||!styleos_package_size_valid(a->bytes)||ce133_find_app(a->digest))return false;
 struct ce133_app *p=s132_pool_capsule_allocate(0,sizeof *p);if(!p)return false;*p=(struct ce133_app){.entry={.actor=ce133.actor,.bytes=a->bytes}};for(unsigned i=0;i<32;i++)p->entry.sha[i]=a->digest[i];for(unsigned i=0;i<sizeof p->title;i++)p->title[i]=a->title[i];p->title[sizeof p->title-1]=0;
 struct ce133_app **tail=&ce133.apps;while(*tail)tail=&(*tail)->next;*tail=p;return true;}
static void ce133_name(char *out,size_t cap,const uint8_t *src,size_t n){size_t i=0;while(i+1<cap&&i<n){out[i]=(char)src[i];i++;}out[i]=0;}
static size_t ce133_path_size(const struct ce133_dir *parent,const struct po64_row *row){size_t n=parent?parent->n:0;return n>SIZE_MAX-row->entry.key.length-1?0:n+(n?1:0)+row->entry.key.length;}
static void ce133_path(uint8_t *out,const struct ce133_dir *parent,const struct po64_row *row){size_t n=parent?parent->n:0;for(size_t i=0;i<n;i++)out[i]=parent->path[i];if(n)out[n++]='/';for(size_t i=0;i<row->entry.key.length;i++)out[n+i]=row->entry.key.name[i];}
static struct ce133_file *ce133_find_file(enum nac133_area area,const struct po64_row *r){for(struct ce133_file *p=ce133.files;p;p=p->next)if(p->area==area&&p->row.entry.target==r->entry.target&&p->row.revision==r->revision&&sd64_compare(&p->row.entry.key,&r->entry.key)==0)return p;return 0;}
static struct ce133_file *ce133_new_file(enum nac133_area area,const struct po64_row *r,const struct ce133_dir *parent){size_t n=ce133_path_size(parent,r);if(!n||n>SIZE_MAX-sizeof(struct ce133_file))return 0;struct ce133_file *p=s132_pool_capsule_allocate(0,sizeof *p+n);if(!p)return 0;*p=(struct ce133_file){.row=*r,.area=area,.n=n};ce133_path(p->path,parent,r);if(!nac133_data_path_valid(p->path,n)){s132_pool_capsule_release(0,p,sizeof *p+n);return 0;}return p;}
static bool ce133_toggle_file(enum nac133_area area,const struct po64_row *r){struct ce133_file *p=ce133_find_file(area,r);if(p){struct ce133_file **q=&ce133.files;while(*q){struct ce133_file *f=*q;bool remove=f==p||(f->area==area&&f->n>p->n&&f->path[p->n]=='/'&&ce133_equal(f->path,p->path,p->n));if(remove&&f!=p){*q=f->next;s132_pool_capsule_release(0,f,sizeof *f+f->n);}else q=&f->next;}
 q=&ce133.files;while(*q!=p)q=&(*q)->next;*q=p->next;s132_pool_capsule_release(0,p,sizeof *p+p->n);return true;}
 /* Explicit selected row plus only the required ancestor directory records;
  * do not recursively include other children or collect private state. */
 struct ce133_file *new=ce133_new_file(area,r,ce133.dir);if(!new)return false;
 for(struct ce133_dir *d=ce133.dir;d;d=d->up)if(!ce133_find_file(area,&d->row)){struct ce133_file *f=ce133_new_file(area,&d->row,d->up);if(!f){ce133_free_files(&new);return false;}f->next=new;new=f;}
 struct ce133_file **tail=&ce133.files;while(*tail)tail=&(*tail)->next;*tail=new;return true;}
static bool ce133_enter(const struct po64_row *r){if(r->entry.kind!=SD64_DIRECTORY)return false;size_t n=ce133_path_size(ce133.dir,r);if(!n||n>SIZE_MAX-sizeof(struct ce133_dir))return false;struct ce133_dir *p=s132_pool_capsule_allocate(0,sizeof *p+n);if(!p)return false;*p=(struct ce133_dir){.up=ce133.dir,.row=*r,.n=n};ce133_path(p->path,ce133.dir,r);if(!nac133_data_path_valid(p->path,n)){s132_pool_capsule_release(0,p,sizeof *p+n);return false;}ce133.dir=p;ce133.first=0;return true;}
static void ce133_pop(void){if(ce133.dir){struct ce133_dir *p=ce133.dir;ce133.dir=p->up;s132_pool_capsule_release(0,p,sizeof *p+p->n);}ce133.first=0;}
static void ce133_counts(struct s133_export_view *v){if(ce133.workspace){v->apps=ce133.space.group.window_count;v->workspace_packages=ce133.space.group.package_count;for(struct ce133_file *p=ce133.files;p;p=p->next)if(p->row.entry.kind==SD64_FILE)v->data++;return;}if(ce133.builtin_explorer){v->apps=1;v->settings=1;return;}for(struct ce133_app *p=ce133.apps;p;p=p->next)v->apps++;for(struct ce133_file *p=ce133.files;p;p=p->next){if(p->area==NAC133_SETTINGS)v->settings++;else v->data++;}}
static struct po64_row ce133_rows[6];static struct start132_app ce133_catalog[5];
static enum po64_status ce133_listing(struct s133_export_view *v){
 size_t n=0;if(ce133.screen==CE133_DEPS){bool more=false;enum po64_status rc=s133_catalog_page(ce133.first,ce133_catalog,5,&n,&more);struct po64_snapshot now;
  if(rc!=PO64_OK||!ce133_actor()||po64_snapshot(ce133_fs(),&now)!=PO64_OK||now.sequence!=ce133.snapshot.sequence)return rc==PO64_OK?PO64_STALE:rc;
  ce133.snapshot=now;v->more=more;for(size_t i=0;i<n;i++){struct start132_app *a=&ce133_catalog[i];ce133_name(v->rows[i].name,sizeof v->rows[i].name,(const uint8_t*)a->title,sizeof a->title);v->rows[i].selected=ce133_find_app(a->digest)!=0;v->rows[i].primary=ce133.apps&&ce133_equal(ce133.apps->entry.sha,a->digest,32);v->rows[i].bytes=a->bytes;}
 }else{enum po64_status rc;
  if(ce133.state_only&&ce133.screen!=CE133_DEST){struct po64_snapshot now;
   rc=s133_capsule_state_page(&ce133.apps->entry,ce133.screen==CE133_SETTINGS?NAC133_SETTINGS:NAC133_DATA,
     ce133.dir?ce133.dir->path:0,ce133.dir?ce133.dir->n:0,ce133.first,ce133_rows,6,&n);
   if(!ce133_actor()||po64_snapshot(ce133_fs(),&now)!=PO64_OK||now.sequence!=ce133.snapshot.sequence)return PO64_STALE;
   ce133.snapshot=now;
  }else rc=po134_visible_children(ce133_fs(),ce133.snapshot,ce133_parent(),ce133.first,ce133_rows,6,&n);
  if(rc!=PO64_OK)return rc;v->more=n>5;if(n>5)n=5;
  if(ce133.dir)ce133_name(v->location,sizeof v->location,ce133.dir->path,ce133.dir->n);v->up=ce133.dir!=0;
  for(size_t i=0;i<n;i++){const struct po64_row *r=&ce133_rows[i];ce133_name(v->rows[i].name,sizeof v->rows[i].name,r->entry.key.name,r->entry.key.length);v->rows[i].folder=r->entry.kind==SD64_DIRECTORY;v->rows[i].bytes=r->bytes;
   if(ce133.screen!=CE133_DEST)v->rows[i].selected=ce133_find_file(ce133.screen==CE133_SETTINGS?NAC133_SETTINGS:NAC133_DATA,r)!=0;}
 }v->count=(unsigned)n;v->previous=ce133.first!=0;return PO64_OK;
}

/* Production route for Explorer and any package declaring portable logical
 * state through the shared SDK. No fallback drops unsupported windows. */
struct ce133_required_refs {
 struct sp133_pb_file_ref *rows;size_t count,capacity;
 struct sp133_pb_scoped_ref *scoped;size_t scoped_count,scoped_capacity;uint64_t owner;
};
static enum po64_status ce133_required_ref(void *ctx,unsigned area,const uint8_t *path,size_t bytes){
 struct ce133_required_refs *r=ctx;
 if(area){
  if(r->scoped_count==SIZE_MAX||(r->scoped&&r->scoped_count>=r->scoped_capacity))return PO64_FULL;
  if(r->scoped)r->scoped[r->scoped_count]=(struct sp133_pb_scoped_ref){r->owner,area,path,bytes};
  r->scoped_count++;return PO64_OK;
 }
 if(r->count==SIZE_MAX||(r->rows&&r->count>=r->capacity))return PO64_FULL;
 if(r->rows)r->rows[r->count]=(struct sp133_pb_file_ref){path,bytes};
 r->count++;return PO64_OK;
}
static enum po64_status ce133_required_windows(struct ce133_required_refs *r){
 for(size_t i=0;i<ce133.space.group.window_count;i++){
  const struct sp133_pm_window *w=&ce133.space.group.windows[i];if(w->kind!=SP133_PM_PACKAGE)continue;
  r->owner=w->package;
  enum po64_status rc=sp133_pp_refs(w->schema,w->state,w->state_bytes,ce133_required_ref,r);
  if(rc!=PO64_OK)return rc;
 }
 return PO64_OK;
}
static void ce133_workspace_stage(unsigned stage,enum po64_status rc){arch_puts("STYLEOS SPACE133 CAPSULE PREPARE");field("stage",stage);field("status",rc);arch_putc('\n');}
static enum po64_status ce133_workspace_review(void){
 struct nas133_job_memory m={0,s132_pool_capsule_allocate,s132_pool_capsule_release};
 size_t count=0,cap=0;
 for(struct ce133_file *p=ce133.files;p;p=p->next)if(p->row.entry.kind==SD64_FILE){
  if(count==SIZE_MAX||p->n>(SIZE_MAX-2)/2||p->n*2+2>SIZE_MAX-cap)return PO64_FULL;
  count++;cap+=p->n*2+2;
 }
 struct ce133_required_refs required={.count=count};
 enum po64_status measured=ce133_required_windows(&required);ce133_workspace_stage(1,measured);if(measured!=PO64_OK)return measured;
 count=required.count;size_t scoped_count=required.scoped_count;
 if(count>SIZE_MAX/sizeof(struct sp133_pb_file_ref)||scoped_count>SIZE_MAX/sizeof(struct sp133_pb_scoped_ref))return PO64_FULL;
 size_t rb=count*sizeof(struct sp133_pb_file_ref),sb=scoped_count*sizeof(struct sp133_pb_scoped_ref);
 struct sp133_pb_file_ref *refs=rb?m.allocate(m.ctx,rb):0;
 uint8_t *bytes=cap?m.allocate(m.ctx,cap):0;
 struct sp133_pb_scoped_ref *scoped=sb?m.allocate(m.ctx,sb):0;
 struct sp133_pb_inventory protected={0};
 enum po64_status rc=PO64_FULL;
 if((rb&&!refs)||(cap&&!bytes)||(sb&&!scoped))goto done;
 size_t i=0,at=0;
 for(struct ce133_file *p=ce133.files;p;p=p->next)if(p->row.entry.kind==SD64_FILE){
  size_t begin=at;
  for(size_t j=0;j<p->n;){
   size_t end=j;while(end<p->n&&p->path[end]!='/')end++;
   size_t n=end-j;if(!n||n>SD64_NAME){rc=PO64_INVALID;goto done;}
   bytes[at++]=(uint8_t)n;bytes[at++]=(uint8_t)(n>>8);
   for(size_t k=j;k<end;k++)bytes[at++]=p->path[k];
   j=end+1;
  }
  refs[i++]=(struct sp133_pb_file_ref){bytes+begin,at-begin};
 }
 required=(struct ce133_required_refs){.rows=refs,.count=i,.capacity=count,.scoped=scoped,.scoped_capacity=scoped_count};
 rc=ce133_required_windows(&required);ce133_workspace_stage(2,rc);if(rc!=PO64_OK)goto done;
 if(required.count!=count||required.scoped_count!=scoped_count){rc=PO64_STALE;goto done;}
 sp133_pb_inventory_cancel(&ce133.space_inventory);
 ce133.space_group=(struct sp133_pm_group){0};
 if(ce133.space_path){m.release(m.ctx,ce133.space_path,ce133.space_path_cap);ce133.space_path=0;ce133.space_path_cap=0;}
 if(scoped_count){
  struct po64_snapshot old;
  if(!tea133_prepare(&old)){rc=PO64_BUSY;goto done;}
  if(old.sequence!=ce133.space.sequence){rc=PO64_STALE;goto done;}
  rc=sp133_pb_protected_refs(ce133_fs(),usr_global(),&ce133.space,scoped,scoped_count,&protected);
  rc=tea133_rebound(old,ce133.actor.session,rc);ce133_workspace_stage(3,rc);
  if(po64_snapshot(ce133_fs(),&ce133.snapshot)!=PO64_OK){rc=PO64_STALE;goto done;}
  if(rc!=PO64_OK)goto done;
 }
 rc=sp133_pb_group_refs(ce133_fs(),usr_global(),&ce133.space,protected.rows,protected.count,refs,count,sp133_pp_provider,0,0,0,&ce133.space_inventory,&ce133.space_group);
 ce133_workspace_stage(4,rc);if(rc!=PO64_OK)goto done;
 size_t max=SD64_NAME;
 for(size_t j=0;j<ce133.space_group.window_count;j++)if(ce133.space_group.windows[j].kind==SP133_PM_EXPLORER&&ce133.space_group.windows[j].state_bytes>max)max=ce133.space_group.windows[j].state_bytes;
 for(size_t j=0;j<ce133.space_group.data_count;j++){
  size_t need=0;
  for(size_t k=j;;){
   const struct sp133_pm_data *row=&ce133.space_group.data[k];size_t n=(size_t)row->name_bytes+(k==j?0u:1u);
   if(n>SIZE_MAX-need){rc=PO64_FULL;goto done;}
   need+=n;if(!row->parent)break;k=(size_t)row->parent-1;
  }
  if(ce133.space_group.data[j].owner){if(need>SIZE_MAX-65){rc=PO64_FULL;goto done;}need+=65;}
  if(need>max)max=need;
 }
 ce133.space_path=m.allocate(m.ctx,max);
 if(!ce133.space_path){rc=PO64_FULL;goto done;}
 ce133.space_path_cap=max;
done:
 ce133_workspace_stage(5,rc);
 if(refs)m.release(m.ctx,refs,rb);if(bytes)m.release(m.ctx,bytes,cap);if(scoped)m.release(m.ctx,scoped,sb);
 sp133_pb_inventory_cancel(&protected);
 if(rc!=PO64_OK){sp133_pb_inventory_cancel(&ce133.space_inventory);ce133.space_group=(struct sp133_pm_group){0};}
 return rc;
}
static bool ce133_workspace_record(uint64_t index,struct s133_export_view *v,const uint8_t **name,size_t *n){
 const struct sp133_pm_group *g=&ce133.space_group;
 if(index<g->window_count){
  const struct sp133_pm_window *w=&g->windows[index];
  if(!ce133.space_path)return false;
  if(w->kind==SP133_PM_PACKAGE){
   if(!w->package||w->package>g->package_count)return false;
   struct sd64_key k=nac133_package_key(1,g->packages[w->package-1].digest);
   if(k.length>ce133.space_path_cap)return false;
   for(size_t i=0;i<k.length;i++)ce133.space_path[i]=k.name[i];
   *name=ce133.space_path;*n=k.length;v->kind=SC133_DATA;v->bytes=w->state_bytes;
   ce133_name(v->record_title,sizeof v->record_title,(const uint8_t*)"Состояние окна приложения",sizeof("Состояние окна приложения")-1);return true;
  }
  if(w->kind!=SP133_PM_EXPLORER)return false;
  size_t out=0;
  for(size_t at=0;at<w->state_bytes;){
   size_t len=(size_t)w->state[at]|((size_t)w->state[at+1]<<8);at+=2;
   if(out){if(out>=ce133.space_path_cap)return false;ce133.space_path[out++]='/';}
   if(len>ce133.space_path_cap-out||len>w->state_bytes-at)return false;
   for(size_t j=0;j<len;j++)ce133.space_path[out++]=w->state[at+j];at+=len;
  }
  if(!out)ce133.space_path[out++]='/';
  *name=ce133.space_path;*n=out;v->kind=SC133_DATA;v->directory=true;v->bytes=w->state_bytes;
  ce133_name(v->record_title,sizeof v->record_title,(const uint8_t*)"Окно Проводника",sizeof("Окно Проводника")-1);return true;
 }
 index-=g->window_count;
 if(index<g->package_count){
  struct sd64_key k=nac133_package_key(1,g->packages[index].digest);
  if(!ce133.space_path||k.length>ce133.space_path_cap)return false;
  for(size_t i=0;i<k.length;i++)ce133.space_path[i]=k.name[i];
  *name=ce133.space_path;*n=k.length;v->kind=SC133_APP;v->bytes=g->packages[index].bytes;return true;
 }
 index-=g->package_count;
 if(index>=g->data_count)return false;
 const struct sp133_pm_data *row=&g->data[index];
 if(sp133_pc_state_path(g,(size_t)index,ce133.space_path,ce133.space_path_cap,n)!=PO64_OK)return false;
 *name=ce133.space_path;v->kind=row->area==NAC133_SETTINGS?SC133_SETTINGS:SC133_DATA;v->directory=row->kind==SD64_DIRECTORY;v->bytes=row->bytes;
 if(row->owner){const uint8_t *sha=g->packages[row->owner-1].digest;static const char hex[]="0123456789abcdef";
  if(ce133.space_path_cap<65||*n>ce133.space_path_cap-65)return false;
  for(size_t i=*n;i;i--)ce133.space_path[i+64]=ce133.space_path[i-1];
  for(unsigned i=0;i<32;i++){ce133.space_path[i*2]=hex[sha[i]>>4];ce133.space_path[i*2+1]=hex[sha[i]&15];}
  ce133.space_path[64]='/';*n+=65;}
 return true;
}
static bool ce133_review_row(struct s133_export_view *v){uint64_t i=ce133.review;const uint8_t *name=0;size_t n=0;struct sd64_key k;
 if(!i){v->kind=0;name=ce133.dest.name;n=ce133.dest.length;/* Destination directory path precedes filename, as separate exact record. */}
 else if(i==1){v->kind=0;static const uint8_t root[]="/";name=ce133.destdir?ce133.destdir->path:root;n=ce133.destdir?ce133.destdir->n:1;}
 else if(ce133.workspace){if(!ce133_workspace_record(i-2,v,&name,&n))return false;}
 else if(ce133.builtin_explorer){
  static const uint8_t pref[]="appearance.flags";
  if(i==2){v->kind=SC133_STATE_TARGET;name=sc133_explorer_target.identity;n=sizeof("org.styleos.explorer")-1;ce133_name(v->record_title,sizeof v->record_title,(const uint8_t*)"Проводник",sizeof("Проводник")-1);}
  else if(i==3){v->kind=SC133_SETTINGS;name=pref;n=sizeof pref-1;v->bytes=4;}
 }
 else{uint64_t j=i-2;for(struct ce133_app *a=ce133.apps;a;a=a->next){if(!j){v->kind=ce133.state_only?SC133_STATE_TARGET:a==ce133.apps?SC133_APP:SC133_DEPENDENCY;ce133_name(v->record_title,sizeof v->record_title,(const uint8_t*)a->title,sizeof a->title);k=nac133_package_key(1,a->entry.sha);name=k.name;n=ce133.state_only?64:k.length;v->bytes=ce133.state_only?0:a->entry.bytes;break;}j--;}
  if(!name)for(int area=NAC133_SETTINGS;area<=NAC133_DATA&&!name;area++)for(struct ce133_file *f=ce133.files;f;f=f->next)if(f->area==area){if(!j){v->kind=area==NAC133_SETTINGS?SC133_SETTINGS:SC133_DATA;v->directory=f->row.entry.kind==SD64_DIRECTORY;name=f->path;n=f->n;v->bytes=f->row.bytes;break;}j--;}}
 if(!name||ce133.offset>=n)return false;v->review_index=i;v->offset=ce133.offset;v->path_bytes=n;v->copied=(unsigned)(n-ce133.offset>32?32:n-ce133.offset);for(unsigned j=0;j<v->copied;j++)v->path[j]=name[ce133.offset+j];
 v->review_count=ce133.workspace?2+ce133.space_group.window_count+ce133.space_group.package_count+ce133.space_group.data_count:2+v->apps+v->settings+v->data;v->last=i+1==v->review_count&&v->offset+v->copied==n;return true;}
static void ce133_build_view(void){struct s133_export_view *v=&ce133.view;for(size_t i=0;i<sizeof *v;i++)((uint8_t*)v)[i]=0;v->token=ce133.token;v->revision=ce133.revision;v->screen=ce133.screen;v->state_only=ce133.state_only;v->builtin_explorer=ce133.builtin_explorer;v->workspace=ce133.workspace;if(!ce133.token)return;
 if(ce133.workspace)ce133_name(v->title,sizeof v->title,ce133.space.source.entry.key.name,ce133.space.source.entry.key.length);
 else if(ce133.builtin_explorer)ce133_name(v->title,sizeof v->title,(const uint8_t*)"Проводник",sizeof("Проводник")-1);
 else if(ce133.apps)ce133_name(v->title,sizeof v->title,(const uint8_t*)ce133.apps->title,sizeof ce133.apps->title);
 ce133_counts(v);ce133_name(v->filename,sizeof v->filename,ce133.dest.name,ce133.dest.length);if(ce133.screen==CE133_NAME)ce133_name(v->name_edit,sizeof v->name_edit,ce133.name_draft.name,ce133.name_draft.length);if(ce133.destdir)ce133_name(v->destination,sizeof v->destination,ce133.destdir->path,ce133.destdir->n);
 if(ce133.screen>=CE133_SETTINGS&&ce133.screen<=CE133_DEST){enum po64_status rc=ce133_listing(v);if(rc!=PO64_OK){v->status=rc;v->count=0;v->previous=v->more=v->up=false;}}
 else if(ce133.screen==CE133_REVIEW&&!ce133_review_row(v))v->status=PO64_INVALID;
}
static void ce133_default_dest(void){const char prefix[]="Capsule-",suffix[]=".capsule",hex[]="0123456789abcdef";ce133.dest=(struct sd64_key){.parent=ce133.actor.profile};for(unsigned i=0;i<sizeof prefix-1;i++)ce133.dest.name[ce133.dest.length++]=(uint8_t)prefix[i];for(unsigned i=0;!ce133.workspace&&i<8;i++){unsigned c=ce133.builtin_explorer?sc133_explorer_target.identity[i]:ce133.apps->entry.sha[i];ce133.dest.name[ce133.dest.length++]=(uint8_t)hex[c>>4];ce133.dest.name[ce133.dest.length++]=(uint8_t)hex[c&15];}ce133.dest.name[ce133.dest.length++]='-';uint64_t id=ce133.token;char digits[20];unsigned count=0;do{digits[count++]=(char)('0'+id%10);id/=10;}while(id);while(count)ce133.dest.name[ce133.dest.length++]=(uint8_t)digits[--count];for(unsigned i=0;i<sizeof suffix-1;i++)ce133.dest.name[ce133.dest.length++]=(uint8_t)suffix[i];}
bool s133_export_ui_begin(const struct start132_app *app){if(!app||!app->local||ce133.token||ce133_serial==UINT64_MAX||!s865_executor_idle())return false;
 ce133.actor=(struct nas133_binding){app->account,app->profile,app->epoch,app->session};if(!ce133_actor()||po64_snapshot(ce133_fs(),&ce133.snapshot)!=PO64_OK||!ce133_add_app(app)){ce133_reset();return false;}
 ce133.token=++ce133_serial;ce133.revision=1;ce133.screen=CE133_SUMMARY;ce133_default_dest();ce133_build_view();return true;}
/* One entry point for all trusted application selections. The catalog
 * stores admitted package identity, not the source of installation. A
 * built-in without a portable-state provider must refuse, never synthesize
 * an empty package or grant access to arbitrary system files. */
enum s133_capsule_begin_result s133_export_ui_begin_target(const struct s133_capsule_target *target){
 if(!target)return S133_CAPSULE_REJECTED;
 if(target->kind==S133_CAPSULE_CATALOG){
  if(target->builtin||!target->catalog.local)return S133_CAPSULE_REJECTED;
  return s133_export_ui_begin(&target->catalog)?S133_CAPSULE_OPENED:S133_CAPSULE_REJECTED;
 }
 if(target->kind==S133_CAPSULE_BUILTIN){
  if(target->catalog.local||target->catalog.id||target->catalog.bytes)return S133_CAPSULE_REJECTED;
  switch(target->builtin){
   case S133_CAPSULE_EXPLORER:{
    if(ce133.token||ce133_serial==UINT64_MAX||!s865_executor_idle())return S133_CAPSULE_REJECTED;
    const struct usr_runtime *u=usr_global();const struct usr_session *session=u?usr_find(u,u->selected_session):0;
    if(!session||session->state!=USR_ACTIVE)return S133_CAPSULE_REJECTED;
    ce133.actor=(struct nas133_binding){session->account_id,ce133_fs()->namespace_root,u->selection_epoch,session->id};
    if(!ce133_actor()||po64_snapshot(ce133_fs(),&ce133.snapshot)!=PO64_OK){ce133_reset();return S133_CAPSULE_REJECTED;}
    ce133.builtin_explorer=true;ce133.state_only=true;ce133.token=++ce133_serial;ce133.revision=1;ce133.screen=CE133_SUMMARY;ce133_default_dest();ce133_build_view();return S133_CAPSULE_OPENED;
   }
   case S133_CAPSULE_EDITOR:case S133_CAPSULE_NOTES:case S133_CAPSULE_TASKS:return S133_CAPSULE_UNSUPPORTED;
   default:return S133_CAPSULE_REJECTED;
  }
 }
 return S133_CAPSULE_REJECTED;
}

/* Selection is a displayed saved-catalog row, not a caller-supplied path.
 * Capture the exact row before closing the Space dialog. */
enum po64_status s133_export_ui_begin_space(size_t index){
 if(ce133.token||ce133_serial==UINT64_MAX||index>=space133_saved.count||!s865_executor_idle())return PO64_BUSY;
 struct po64_row row=space133_saved.rows[index];struct sp133_catalog_binding actor=space133_saved.binding;
 struct po64_snapshot old;if(!tea133_prepare(&old))return PO64_BUSY;
 if(old.sequence!=space133_saved.sequence)return PO64_STALE;
 struct nas133_job_memory m={0,s132_pool_capsule_allocate,s132_pool_capsule_release};
 enum po64_status rc=sp133_pb_prepare(ce133_fs(),usr_global(),&actor,old.sequence,&row,0,0,m,sp133_pp_convert,0,0,0,&ce133.space);
 rc=tea133_rebound(old,actor.session,rc);
 if(rc!=PO64_OK){ce133_reset();return rc;}
 ce133.actor=(struct nas133_binding){actor.account,actor.profile,actor.epoch,actor.session};
 if(!ce133_actor()||po64_snapshot(ce133_fs(),&ce133.snapshot)!=PO64_OK||!sp133_pb_live(ce133_fs(),usr_global(),&ce133.space)){ce133_reset();return PO64_STALE;}
 ce133.workspace=true;ce133.token=++ce133_serial;ce133.revision=1;ce133.screen=CE133_SUMMARY;
 ce133_default_dest();ce133_build_view();return PO64_OK;
}
bool s133_export_ui_view(struct s133_export_view *out){if(!out||!ce133.token)return false;if(!ce133_session()||(ce133.screen!=CE133_RESULT&&!ce133_live())){ce133_reset();return false;}*out=ce133.view;return true;}
void s133_export_ui_cancel(void){ce133_reset();}
void s133_export_ui_presented(uint64_t token,uint64_t revision){if(ce133_live()&&ce133.token==token&&ce133.revision==revision&&ce133.screen==CE133_REVIEW&&ce133.view.status==PO64_OK&&!ce133.shown){
 ce133.shown=true;arch_puts("STYLEOS CAPSULE133 EXPORT PAGE");field("token",token);field("record",ce133.view.review_index);field("offset",ce133.view.offset);arch_putc('\n');
 if(ce133.workspace){arch_puts("STYLEOS SPACE133 CAPSULE EXPORT REVIEW");field("token",token);field("record",ce133.view.review_index);field("offset",ce133.view.offset);field("count",ce133.view.review_count);field("last",ce133.view.last);arch_putc('\n');}
 }}
/* Diagnostic receipt contains the exact name digest, not personal path text. */
static void ce133_destination_receipt(const char *stage,const struct sd64_key *key){
 uint8_t digest[64];static const char hex[]="0123456789abcdef";
 crypto_sha512(digest,key->name,key->length);
 arch_puts(stage);field("parent",key->parent);field("length",key->length);arch_puts(" sha512=");
 for(unsigned i=0;i<sizeof digest;i++){arch_putc(hex[digest[i]>>4]);arch_putc(hex[digest[i]&15]);}
 arch_putc('\n');
}
static enum po64_status ce133_commit(bool (*cancel)(void *),void *authority){struct s133_export_view *v=&ce133.view;if(!ce133.shown||!v->last||v->status!=PO64_OK||!ce133_live())return PO64_DENIED;
 if(ce133.workspace){
  struct capsule133_gate g={0};if(!capsule133_gate_begin(&g))return PO64_BUSY;
  if(g.old.mount!=ce133.snapshot.mount||g.old.sequence!=ce133.snapshot.sequence||!sp133_pb_live(ce133_fs(),usr_global(),&ce133.space))return PO64_STALE;
  struct po64_row published;
  enum po64_status rc=sp133_pce_export_managed(ce133_fs(),usr_global(),g.old,&ce133.dest,&ce133.space.actor,&ce133.space.source,
   &ce133.space_group,sp133_pp_review,0,sp133_pp_provider,0,(struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release},s132_random,0,cancel,authority,true,&published);
  rc=capsule133_gate_finish(&g,rc);
  if(rc!=PO64_OK)return rc;
  /* Confirm the exact reviewed file is visible again on the rebound
   * profile mount. A mismatch after publication is uncertain, not success
   * or permission to retry a potentially completed write. */
  struct po64_snapshot now;struct po64_row row;
  if(po64_snapshot(ce133_fs(),&now)!=PO64_OK||
     po159_lookup(ce133_fs(),now,&ce133.dest,&row)!=PO64_OK||
     row.entry.kind!=SD64_FILE||row.entry.target!=published.entry.target||
     row.revision!=published.revision||row.bytes!=published.bytes||
     sd64_compare(&row.entry.key,&published.entry.key)!=0)return PO64_UNCERTAIN;
  ce133_destination_receipt("STYLEOS SPACE133 CAPSULE PUBLISHED",&row.entry.key);
  arch_puts("STYLEOS SPACE133 CAPSULE PUBLISHED ROW");field("id",row.entry.target);field("revision",row.revision);field("bytes",row.bytes);field("sequence",now.sequence);arch_putc('\n');
  return PO64_OK;
 }
 if(ce133.builtin_explorer){struct capsule133_gate g={0};if(!capsule133_gate_begin(&g))return PO64_BUSY;
  if(g.old.mount!=ce133.snapshot.mount||g.old.sequence!=ce133.snapshot.sequence)return PO64_STALE;
  struct po64_row published;enum po64_status rc=sc133_export_explorer_disk(ce133_fs(),usr_global(),g.old,&ce133.dest,
   (struct nas133_job_memory){0,s132_pool_capsule_allocate,s132_pool_capsule_release},s132_random,0,cancel,authority,true,&published);
  return capsule133_gate_finish(&g,rc);
 }
 if(v->apps>SIZE_MAX/sizeof(struct nas133_entry)||v->settings>SIZE_MAX-v->data||v->settings+v->data>SIZE_MAX/sizeof(struct sc133_export_file))return PO64_FULL;
 size_t an=(size_t)v->apps,fn=(size_t)(v->settings+v->data),ab=an*sizeof(struct nas133_entry),fb=fn*sizeof(struct sc133_export_file);struct nas133_entry *a=s132_pool_capsule_allocate(0,ab);struct sc133_export_file *f=fn?s132_pool_capsule_allocate(0,fb):0;enum po64_status rc=PO64_FULL;
 if(a&&(!fn||f)){size_t i=0;for(struct ce133_app *p=ce133.apps;p;p=p->next)a[i++]=p->entry;i=0;for(int area=NAC133_SETTINGS;area<=NAC133_DATA;area++)for(struct ce133_file *p=ce133.files;p;p=p->next)if(p->area==area)f[i++]=(struct sc133_export_file){p->area,p->row,p->path,p->n};struct po64_row out;
  rc=ce133.state_only?s133_capsule_export_state_selected(ce133.snapshot,&ce133.dest,a,f,fn,cancel,authority,&out):s133_capsule_export_selected(ce133.snapshot,&ce133.dest,a,an,f,fn,true,cancel,authority,&out);}
 if(a)s132_pool_capsule_release(0,a,ab);if(f)s132_pool_capsule_release(0,f,fb);return rc;}
/* The filename editor accepts Unicode scalar input, not a path or a raw key.
 * The extension is fixed; the only size limit is StyleFS's actual name field. */
static const uint8_t ce133_suffix[]=".capsule";
static bool ce133_name_append(struct sd64_key *draft,uint32_t cp){
 uint8_t bytes[4];unsigned n=0;
 if(cp<32||cp==127||(cp>=0x80&&cp<=0x9f)||cp=='/'||cp=='\\'||(cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff)return false;
 if(cp<0x80){bytes[0]=(uint8_t)cp;n=1;}
 else if(cp<0x800){bytes[0]=(uint8_t)(0xc0|(cp>>6));bytes[1]=(uint8_t)(0x80|(cp&63));n=2;}
 else if(cp<0x10000){bytes[0]=(uint8_t)(0xe0|(cp>>12));bytes[1]=(uint8_t)(0x80|((cp>>6)&63));bytes[2]=(uint8_t)(0x80|(cp&63));n=3;}
 else {bytes[0]=(uint8_t)(0xf0|(cp>>18));bytes[1]=(uint8_t)(0x80|((cp>>12)&63));bytes[2]=(uint8_t)(0x80|((cp>>6)&63));bytes[3]=(uint8_t)(0x80|(cp&63));n=4;}
 if(draft->length>SD64_NAME-(sizeof ce133_suffix-1)-n)return false;
 for(unsigned i=0;i<n;i++)draft->name[draft->length++]=bytes[i];return true;
}
static bool ce133_name_erase(struct sd64_key *draft){if(!draft->length)return false;unsigned i=draft->length-1;
 while(i&&(draft->name[i]&0xc0)==0x80)i--;while(draft->length>i)draft->name[--draft->length]=0;return true;}
static bool ce133_name_finish(const struct sd64_key *draft,struct sd64_key *out){
 if(!draft->length||draft->length>SD64_NAME-(sizeof ce133_suffix-1)||draft->name[0]==' '||draft->name[draft->length-1]==' '||draft->name[draft->length-1]=='.')return false;
 struct sd64_key k=*draft;for(unsigned i=0;i<sizeof ce133_suffix-1;i++)k.name[k.length++]=ce133_suffix[i];
 if(!sd64_key_valid(&k)||po134_stage_name(&k))return false;*out=k;return true;
}
static enum po64_status ce133_destination_available(const struct sd64_key *key){struct po64_row existing;
 enum po64_status rc=po159_lookup(ce133_fs(),ce133.snapshot,key,&existing);return rc==PO64_END?PO64_OK:rc==PO64_OK?PO64_DENIED:rc;}
/* Commands address only copied, current UI rows. No caller-supplied path,
 * app identity, raw pointer, approval flag or filesystem grant. */
void s133_export_ui_action(uint64_t token,uint64_t revision,unsigned action,unsigned index,bool (*cancel)(void *),void *authority){if(!ce133.token||token!=ce133.token||revision!=ce133.revision)return;
 if(action==CE133_CANCEL){ce133_reset();return;}if(ce133.screen==CE133_RESULT)return;if(!ce133_live()){ce133_reset();return;}
 bool changed=false;enum po64_status error=PO64_OK;
 if(ce133.screen==CE133_SUMMARY){if(action==CE133_TOGGLE&&index==0&&!ce133.builtin_explorer&&!ce133.workspace){
   /* The two sources have different authority and path roots. Never carry
    * a previous mode's selections into the new mode. */
   ce133.state_only=!ce133.state_only;while(ce133.apps->next){struct ce133_app *p=ce133.apps->next;ce133.apps->next=p->next;s132_pool_capsule_release(0,p,sizeof *p);}
   ce133_free_files(&ce133.files);changed=true;
  }else if(action==CE133_OPEN&&index==CE133_NAME){ce133.name_draft=ce133.dest;for(unsigned i=0;i<sizeof ce133_suffix-1;i++)ce133.name_draft.name[--ce133.name_draft.length]=0;ce133.screen=CE133_NAME;changed=true;}else if(action==CE133_OPEN&&index>=CE133_SETTINGS&&index<=CE133_DEST&&(!ce133.state_only||index!=CE133_DEPS)&&(!ce133.builtin_explorer||index==CE133_DEST)&&(!ce133.workspace||index==CE133_DATA||index==CE133_DEST)){ce133.screen=index;ce133.first=0;ce133_free_dir(&ce133.dir);changed=true;}
  else if(action==CE133_ADVANCE){if(ce133.state_only&&!ce133.files&&!ce133.builtin_explorer)error=PO64_INVALID;else if((error=ce133_destination_available(&ce133.dest))==PO64_OK&&(!ce133.workspace||(error=ce133_workspace_review())==PO64_OK)){ce133.screen=CE133_REVIEW;ce133.review=ce133.offset=0;changed=true;}}}
 else if(ce133.screen==CE133_NAME){
  if(action==CE133_BACK){ce133.screen=CE133_SUMMARY;changed=true;}
  else if(action==CE133_NAME_INPUT){changed=ce133_name_append(&ce133.name_draft,index);if(!changed)error=PO64_INVALID;}
  else if(action==CE133_NAME_ERASE){changed=ce133_name_erase(&ce133.name_draft);}
  else if(action==CE133_NAME_CLEAR){while(ce133.name_draft.length)ce133.name_draft.name[--ce133.name_draft.length]=0;changed=true;}
  if(ce133.workspace&&changed&&(action==CE133_NAME_INPUT||action==CE133_NAME_ERASE||action==CE133_NAME_CLEAR))
   ce133_destination_receipt("STYLEOS SPACE133 CAPSULE NAME DRAFT",&ce133.name_draft);
  else if(action==CE133_ADVANCE){struct sd64_key candidate;if(!ce133_name_finish(&ce133.name_draft,&candidate))error=PO64_INVALID;
   else if((error=ce133_destination_available(&candidate))==PO64_OK){ce133.dest=candidate;ce133.screen=CE133_SUMMARY;changed=true;
    if(ce133.workspace)ce133_destination_receipt("STYLEOS SPACE133 CAPSULE NAME ACCEPTED",&ce133.dest);}}
 }
 else if(ce133.screen==CE133_REVIEW){if(action==CE133_BACK){ce133.screen=CE133_SUMMARY;changed=true;}
  else if(action==CE133_ADVANCE&&ce133.shown){if(ce133.view.last){enum po64_status rc=ce133_commit(cancel,authority);ce133.screen=CE133_RESULT;ce133_bump();ce133_build_view();ce133.view.status=rc;arch_puts("STYLEOS CAPSULE133 USER EXPORT");field("status",rc);arch_putc('\n');return;}if(ce133.view.offset+ce133.view.copied<ce133.view.path_bytes)ce133.offset+=ce133.view.copied;else{ce133.review++;ce133.offset=0;}changed=true;}}
 else if(action==CE133_BACK){ce133_free_dir(&ce133.dir);ce133.screen=CE133_SUMMARY;changed=true;}
 else if(action==CE133_ADVANCE&&ce133.screen==CE133_DEST&&ce133.view.status==PO64_OK){ce133_free_dir(&ce133.destdir);ce133.destdir=ce133.dir;ce133.dest.parent=ce133_parent();ce133.dir=0;ce133.screen=CE133_SUMMARY;changed=true;}
 else if(ce133.view.status==PO64_OK){if(action==CE133_PREVIOUS&&ce133.view.previous){ce133.first=ce133.first>=5?ce133.first-5:0;changed=true;}
  else if(action==CE133_NEXT&&ce133.view.more&&ce133.first<=UINT64_MAX-5){ce133.first+=5;changed=true;}
  else if(action==CE133_UP&&ce133.view.up){ce133_pop();changed=true;}
  else if(index<ce133.view.count){if(ce133.screen==CE133_DEPS&&action==CE133_TOGGLE){struct ce133_app *p=ce133_find_app(ce133_catalog[index].digest);if(p&&p!=ce133.apps){struct ce133_app **q=&ce133.apps;while(*q!=p)q=&(*q)->next;*q=p->next;s132_pool_capsule_release(0,p,sizeof *p);changed=true;}else if(!p){changed=ce133_add_app(&ce133_catalog[index]);if(!changed)error=PO64_FULL;}}
   else if(ce133.screen!=CE133_DEPS&&action==CE133_OPEN&&ce133_rows[index].entry.kind==SD64_DIRECTORY){changed=ce133_enter(&ce133_rows[index]);if(!changed)error=PO64_FULL;}
   else if((ce133.screen==CE133_SETTINGS||ce133.screen==CE133_DATA)&&action==CE133_TOGGLE&&(!ce133.workspace||ce133_rows[index].entry.kind==SD64_FILE)){changed=ce133_toggle_file(ce133.screen==CE133_SETTINGS?NAC133_SETTINGS:NAC133_DATA,&ce133_rows[index]);if(!changed)error=PO64_FULL;}}}
 if(changed||error!=PO64_OK){ce133_bump();ce133_build_view();if(error!=PO64_OK)ce133.view.status=error;}
 if(ce133.workspace){arch_puts("STYLEOS SPACE133 CAPSULE ACTION");field("action",action);field("screen",ce133.screen);field("status",ce133.view.status);field("record",ce133.view.review_index);field("offset",ce133.view.offset);arch_putc('\n');}
}

bool s132_rebind_text(const struct po64_row *row,uint64_t *mount){
 struct po64_service *fs=&s34_work.volume.objects;struct po64_snapshot snap;struct po64_row now;
 if(!row||!mount||!s132_authenticated_session()||po64_snapshot(fs,&snap)!=PO64_OK||
    po159_lookup(fs,snap,&row->entry.key,&now)!=PO64_OK||now.entry.target!=row->entry.target||now.revision!=row->revision||now.entry.kind!=SD64_FILE)return false;
 *mount=snap.mount;return true;
}
#endif
static bool s130_pool_admit(struct s34_guard *g,struct bs_service *svc,
                           const struct pg130_boot_context *context){
 if(!s130_private_admitted||!context||installed_boot_context()||installed_trial_ticket()||
    context->disk_sectors!=g->ata.sectors){arch_puts("STYLEOS POOL ADMISSION CONTEXT REFUSED\n");return false;}
 struct installed_pool_disk pool;
 if(!installed_pool_open(s34_physical_read,g,g->ata.sectors,&pool)||!pool.redundant){arch_puts("STYLEOS POOL ADMISSION GPT REFUSED\n");return false;}
 g->data=pool.part[IP130_POOL];g->control=pool.part[IP130_CONTROL];
 g->pool_mode=g->pool_probe=true;
 struct pc130_control *control=&s130_private.pool.control;
 struct iu_io probe={g,s34_physical_read,s130_probe_no_write,s130_probe_no_flush};
 bool ok=pc130_open(control,&probe,g->ata.sectors,false);
 if(!ok)arch_puts("STYLEOS POOL ADMISSION CONTROL REFUSED\n");
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
 if(ok&&!(ok=s130_scratch_open(&control->geometry)))arch_puts("STYLEOS POOL ADMISSION SCRATCH REFUSED\n");
#endif
 if(ok){enum pg130_match_result detail=pg130_running_match_detail(&s130_private.pool.work,control,g->ata.sectors,context,context->fs_sequence);
  ok=detail==PG130_MATCH_OK;
  if(!ok){arch_puts("STYLEOS POOL ADMISSION RECEIPT REFUSED");field("reason",detail);arch_putc('\n');}}
 g->pool_probe=false;
 if(!ok||g->denied)return false;
 struct pv64_geometry geometry=control->geometry;
 uint64_t identity=UINT64_C(14695981039346656037),gen=0;
 for(unsigned i=0;i<16;++i){identity^=g->data.id[i];identity*=UINT64_C(1099511628211);}
 g->writable=g->tagged=true;
 const struct bs_backend backend={g,identity?identity:1,g->data.sectors,true,false,s34_read,s34_write,s34_flush};
 if(bs_attach(svc,&backend,&gen)!=BS_OK)return false;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 /* Every signed installed phase uses the same trusted predesktop gate.
  * Defer account inspection to its exclusive mount in s132_login rather
  * than scan the same store twice. Signed context verification above is
  * unchanged. No object mount, profile or desktop is admitted here. */
 s132_geometry=geometry;s132_generation=gen;s132_sequence=context->fs_sequence;s132_configured=true;
 arch_puts("STYLEOS USER POOL132 VERIFIED\n");
 return true;
#else
 enum po64_status mounted=pv130_mount_subtree(&s34_work.volume,svc,gen,BLOCK_SHELL_OWNER,&geometry,
    &s34_work.stream,s34_work.nodes,S34_OBJECTS,s34_work.current,s34_work.previous,
    S34_RUNS,(struct sfs64_inventory){0},3);
 ok=mounted==PO64_OK&&s34_work.volume.objects.pair.sequence==context->fs_sequence&&
    s34_work.volume.objects.namespace_root==3&&s42_load(3,0);
 if(!ok){
  (void)pv64_close(&s34_work.volume);(void)bs_detach(svc,gen);return false;
 }
 arch_puts("STYLEOS POOL DATA READY");field("root",3);field("build",context->build);arch_putc('\n');
 arch_puts("STYLEFS INSTALLED DATA");field("first",g->data.first);field("sectors",g->data.sectors);
 field("disk-sectors",g->ata.sectors);field("writable",g->writable);
 field("id-floor",s34_work.volume.objects.pair.id_floor);field("sequence",s34_work.volume.objects.pair.sequence);arch_putc('\n');
 return true;
#endif
}
#ifdef STYLEOS_CLEAN_INSTALLED_130
static void *s132_storage_alloc(void *ctx,size_t n){return s132_pool_table_allocate((unsigned)(uintptr_t)ctx,n);}
static void s132_storage_free(void *ctx,void *p,size_t n){if(!s132_pool_table_release((unsigned)(uintptr_t)ctx,p,n))fail("132-table-release");}
static bool s132_storage_resize(void *ctx,void *p,size_t old,size_t n){return s132_pool_table_resize((unsigned)(uintptr_t)ctx,p,old,n);}
static struct kr132_allocator s132_file_allocator(unsigned kind){return (struct kr132_allocator){(void*)(uintptr_t)kind,s132_storage_alloc,s132_storage_free,s132_storage_resize};}
static struct bs_allocator s132_storage(unsigned kind){return (struct bs_allocator){(void*)(uintptr_t)kind,s132_storage_alloc,s132_storage_free,s132_storage_resize};}
#endif
static void s39_admit(void){
 struct s34_guard *g=&s34_work.guard;
 struct bs_service *svc=&disk863.s.block;
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(s133_primary_storage||!(s133_primary_storage=s132_pool_context_acquire(&s133_primary_lease))||
    !ex133_context_attach(&s133_contexts,&s133_primary_storage->node,&s133_explorer))fail("133-explorer-context-start");
 if(bs_set_allocators(svc,s132_storage(1),s132_storage(2))!=BS_OK||
    !s132_pool_context_catalog_bind(s133_primary_storage)||
    !po64_configure_handles(&s34_work.volume.objects,s132_file_allocator(4))||
    !po64_configure_handles(&s34_work.shared_volume.objects,s132_file_allocator(5)))fail("132-table-start");
#endif
 struct installed_disk installed;
 struct pv64_geometry geometry;
 bool redundant=false;
 g->live=&disk863.s.live;
 arch_puts("STYLEFS INSTALL IDENTIFY BEGIN\n");
 if(!s34_begin(g,S34_IDENT,0)||!ata48_discover(&g->ata,&s34_ops,g)){
  arch_puts("STYLEFS INSTALL REFUSE device");field("denied",g->denied);
  field("ata-quarantined",g->ata.quarantined);field("words",g->words);arch_putc('\n');return;
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 if(!ata48_enable_sector_io(&g->ata,s34_sector_read,s34_sector_write))fail("132-sector-io-bind");
 arch_puts("STYLEOS ATA48 SECTOR IO READY\n");
#endif
 arch_puts("STYLEFS INSTALL GPT BEGIN");field("disk-sectors",g->ata.sectors);arch_putc('\n');
 const struct pg130_boot_context *pool=installed_pool_boot_context();
 if(pool){
  if(!s130_pool_admit(g,svc,pool)){
   g->writable=g->tagged=false;arch_puts("STYLEOS POOL DATA REFUSED\n");
  }
  return; /* No fallback to a legacy or unrestricted mount. */
 }
#ifdef STYLEOS_CLEAN_INSTALLED_130
 arch_puts("STYLEOS POOL DATA REFUSED missing signed pool context\n");
 return;
#endif
 if(!installed_disk_open(s34_physical_read,g,g->ata.sectors,&installed)){
  arch_puts("STYLEFS INSTALL REFUSE partition table\n");return;
 }
 g->data=installed.part[INST_DATA];g->control=installed.part[INST_CONTROL];g->admitted=installed;
 arch_puts("STYLEFS INSTALL GEOMETRY BEGIN\n");
 if(!installed_volume_open(s34_physical_read,g,&g->data,&geometry,&redundant)){
  arch_puts("STYLEFS INSTALL REFUSE geometry\n");return;
 }
 uint64_t identity=UINT64_C(14695981039346656037),gen=0;
 for(unsigned i=0;i<16;++i){identity^=g->data.id[i];identity*=UINT64_C(1099511628211);}
 /* The broker also issues a fresh, non-reusable attachment generation. */
 g->writable=installed.redundant&&redundant;g->tagged=true;
 const struct bs_backend backend={g,identity?identity:1,g->data.sectors,g->writable,false,
                                  s34_read,g->writable?s34_write:0,g->writable?s34_flush:0};
 if(bs_attach(svc,&backend,&gen)!=BS_OK){arch_puts("STYLEFS INSTALL REFUSE attach\n");return;}
 arch_puts("STYLEFS INSTALL MOUNT BEGIN\n");
 enum po64_status mounted=pv64_mount(&s34_work.volume,svc,gen,BLOCK_SHELL_OWNER,&geometry,g->writable,&s34_work.stream,
    s34_work.nodes,S34_OBJECTS,s34_work.current,g->writable?s34_work.previous:0,S34_RUNS);
 bool floor_ok=mounted==PO64_OK&&s34_work.volume.objects.pair.id_floor;
 bool root_ok=floor_ok&&s42_load(1,0);
 if(!root_ok){
  /* Keep the original fail-closed path. Record which admission boundary
   * actually failed before retiring the broker and volume. No retry. */
  arch_puts("STYLEFS INSTALL METADATA DIAG");
  field("mount",mounted);field("id-floor",s34_work.volume.objects.pair.id_floor);
  field("sequence",s34_work.volume.objects.pair.sequence);field("root",root_ok);
  field("denied",g->denied);field("ata-busy",g->ata.busy);
  field("ata-quarantined",g->ata.quarantined);field("ata-pending-flush",g->ata.pending_flush);
  arch_putc('\n');
  enum po64_status closed=pv64_close(&s34_work.volume);
  enum bs_status detached=bs_detach(svc,gen);
  arch_puts("STYLEFS INSTALL METADATA RETIRE");field("close",closed);field("detach",detached);arch_putc('\n');
  g->writable=false;g->tagged=false;arch_puts("STYLEFS INSTALL REFUSE metadata\n");return;
 }
 arch_puts("STYLEFS INSTALLED DATA");field("first",g->data.first);field("sectors",g->data.sectors);
 field("disk-sectors",g->ata.sectors);field("writable",g->writable);
 field("id-floor",s34_work.volume.objects.pair.id_floor);field("sequence",s34_work.volume.objects.pair.sequence);arch_putc('\n');
}
/* Only this post-EBS health boundary can enable the two-sector selector
 * window. All ordinary block grants remain partition-relative DATA grants. */
static bool s130_jread(void *ctx,uint64_t lba,uint8_t out[512]){
 struct s34_guard *g=ctx;
 return g&&g->journal_only&&s34_physical_read(g,lba,out);
}
static bool s130_jwrite(void *ctx,uint64_t lba,const uint8_t in[512]){
 struct s34_guard *g=ctx;
 return g&&g->journal_only&&s34_begin(g,S34_WRITE,lba)&&ata48_write(&g->ata,lba,in);
}
static bool s130_jflush(void *ctx){
 struct s34_guard *g=ctx;
 return g&&g->journal_only&&s34_flush(g);
}
bool s130_queue_update(const struct iu_import_request *request){
 struct s34_guard *g=&s34_work.guard;
 /* Trusted caller after explicit user approval only; not a syscall. */
 s863_shell_guard();
 if(!request||!g->writable||!g->tagged||g->denied||g->journal_only||
    !g->admitted.redundant||!s34_work.volume.objects.active||
    !s34_work.native_files.ready)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=g->request_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_request_submit(&j,request);
 g->request_only=g->journal_only=false;
 return ok;
}
/* Status/cancel for the future trusted update interface; no user syscall.
 * Read access is limited to the selector and mailbox; cancel only mailbox. */
enum iu_request_result s130_update_status(struct iu_import_request *out){
 struct s34_guard *g=&s34_work.guard;
 s863_shell_guard();
 if(!out||!g->writable||!g->tagged||g->denied||g->journal_only||
    !g->admitted.redundant||!s34_work.volume.objects.active||
    !s34_work.native_files.ready)return IU_REQ_INVALID;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=g->request_only=true;
 enum iu_request_result result=iu_open(&j,&g->admitted,&io)?
     iu_request_peek(&j,out):IU_REQ_IO;
 g->request_only=g->journal_only=false;
 return result;
}
bool s130_cancel_update(void){
 struct s34_guard *g=&s34_work.guard;
 s863_shell_guard();
 if(!g->writable||!g->tagged||g->denied||g->journal_only||
    !g->admitted.redundant||!s34_work.volume.objects.active||
    !s34_work.native_files.ready)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=g->request_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_request_cancel(&j);
 g->request_only=g->journal_only=false;
 return ok;
}
bool s130_read_update_view(struct iu_view *out){
 struct s34_guard *g=&s34_work.guard;
 s863_shell_guard();
 if(!out||!g->writable||!g->tagged||g->denied||g->journal_only||
    !g->admitted.redundant||!s34_work.volume.objects.active||
    !s34_work.native_files.ready)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=g->request_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_view_read(&j,out);
 g->request_only=g->journal_only=false;
 return ok;
}
/* The key is supplied by the already trusted installed loader, not a
 * selected file, download server, .tea or writable data partition.
 * Verify boot provenance against the physical disk before using it. */
static bool s130_context_ready(void){
 const struct iu_boot_context *context=installed_boot_context();
 struct s34_guard *g=&s34_work.guard;
 if(!context||!g->writable||!g->tagged||g->denied||g->journal_only||
    !g->admitted.redundant||!s34_work.volume.objects.active)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_context_match(&j,context);
 g->journal_only=false;
 if(ok)g->update_trusted=true;
 return ok;
}
/* No user address, syscall or application callback reaches this bridge.
 * The installed-volume broker is idle and the shell runs with IF=0.
 * Private scope exists only for the duration of the trusted invocation. */
static bool s130_runtime_read(void *ctx,uint64_t lba,uint8_t out[512]){
 struct s34_guard *g=ctx;
 return g&&g->update_scope&&s34_physical_read(g,lba,out);
}
static bool s130_runtime_write(void *ctx,uint64_t lba,const uint8_t in[512]){
 struct s34_guard *g=ctx;
 return g&&g->update_scope&&g->update_scope->stage&&
        s34_begin(g,S34_WRITE,lba)&&ata48_write(&g->ata,lba,in);
}
static bool s130_runtime_flush(void *ctx){
 struct s34_guard *g=ctx;
 return g&&g->update_scope&&g->update_scope->stage&&s34_flush(g);
}
static bool s130_scope_begin(struct s34_guard *g,struct iu_scope *scope,bool stage){
 s863_shell_guard();
 const struct iu_boot_context *context=installed_boot_context();
 if(!context||!s865_executor_idle()||!g->update_trusted||!g->writable||!g->tagged||g->denied||
    g->journal_only||g->update_scope||g->ata.busy||g->ata.pending_flush||g->ata.quarantined||
    !g->admitted.redundant||!s34_work.volume.objects.active||
    s34_work.volume.objects.busy||!s34_work.native_files.ready||
    s34_work.native_files.busy||s34_work.native_queue.busy)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=g->request_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_scope_open(&j,context,g->ata.sectors,stage,scope);
 g->request_only=g->journal_only=false;
 if(ok)g->update_scope=scope;
 return ok;
}
bool s130_wizard_size(struct ig_workspace *work,const struct sd64_key *name,
                       size_t budget,size_t *out){
 struct s34_guard *g=&s34_work.guard;struct iu_scope scope;
 if(!s130_scope_begin(g,&scope,false))return false;
 const struct iu_io io={g,s130_runtime_read,s130_runtime_write,s130_runtime_flush};
 bool ok=ig_import_size(work,&io,g->ata.sectors,name,budget,out);
 g->update_scope=0;
 return ok;
}
bool s130_wizard_verify(struct uw_state *state,struct ig_workspace *work,
                         const struct sd64_key *name,uint8_t *scratch,size_t capacity){
 struct s34_guard *g=&s34_work.guard;struct iu_scope scope;
 if(!s130_scope_begin(g,&scope,false))return false;
 const struct iu_io io={g,s130_runtime_read,s130_runtime_write,s130_runtime_flush};
 bool ok=uw_verify(state,work,&io,g->ata.sectors,name,installed_boot_context()->public_key,scratch,capacity);
 g->update_scope=0;
 return ok;
}
bool s130_wizard_prepare(struct uw_state *state,struct ig_workspace *work,
                          uint8_t *scratch,size_t capacity,ig_observe observer,void *context){
 struct s34_guard *g=&s34_work.guard;struct iu_scope scope;
 if(!s130_scope_begin(g,&scope,true))return false;
 const struct iu_io io={g,s130_runtime_read,s130_runtime_write,s130_runtime_flush};
 bool ok=uw_prepare(state,work,&io,g->ata.sectors,installed_boot_context()->public_key,
                    scratch,capacity,observer,context);
 g->update_scope=0;
 return ok;
}
/* Startup checks the admitted private workspaces and transfer window only.
 * No source or disk I/O. Static zero initialization occurs once at boot. */
static bool s130_private_start(void){
 s863_shell_guard();
 if(!s130_private_admitted)return false;
 struct ig_workspace *w=&s130_private.value.work;
 struct ig_transfer *t=&s130_private.value.transfer;
 if(w->poisoned||w->volume.attached||t->input.poisoned||t->input.volume.attached||
    t->reader.active||t->reader.busy||t->used||t->taken||t->received||t->consumed||t->done)return false;
 for(size_t i=0;i<sizeof t->window;i++)if(t->window[i])return false;
 return true;
}
static bool s130_private_available;
bool s130_wizard_pool_mode(void){return s34_work.guard.pool_mode;}
static bool s130_pool_equal(const uint8_t *a,const uint8_t *b,size_t n){
 for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
 return true;
}
static bool s130_pool_same_row(const struct po64_row *a,const struct po64_row *b){
 return a->entry.kind==SD64_FILE&&b->entry.kind==SD64_FILE&&
    a->entry.target==b->entry.target&&a->revision==b->revision&&a->bytes==b->bytes&&
    sd64_compare(&a->entry.key,&b->entry.key)==0;
}
static bool s130_pool_read(void *ctx,uint64_t lba,uint8_t out[512]){
 struct s34_guard *g=ctx;
 return g&&g->pool_worker&&s34_physical_read(g,lba,out);
}
static bool s130_pool_write(void *ctx,uint64_t lba,const uint8_t in[512]){
 struct s34_guard *g=ctx;
 return g&&g->pool_worker&&g->pool_stage&&s34_begin(g,S34_WRITE,lba)&&ata48_write(&g->ata,lba,in);
}
static bool s130_pool_flush(void *ctx){
 struct s34_guard *g=ctx;
 return g&&g->pool_worker&&g->pool_stage&&s34_flush(g);
}
/* Retire the only Data mount before opening PG130. Never reset broker
 * serials, do not stop applications on the owner's behalf. */
static bool s130_pool_suspend(uint64_t *sequence){
 struct s34_guard *g=&s34_work.guard;
 struct s130_pool_workspace *p=&s130_private.pool;
 struct pv64_volume *v=&s34_work.volume;
 struct nf89_queue *q=&s34_work.native_queue;
 if(!sequence||!s130_private_admitted||!g->pool_mode||p->uncertain||p->published_build||
    !s865_executor_idle()||nwc_port_count(nwc_global())||
    desk_sessions_has_unsaved(desk_sessions_global())||
    !g->tagged||!g->writable||g->denied||g->pool_probe||g->pool_worker||
    g->journal_only||g->update_scope||g->ata.busy||g->ata.pending_flush||g->ata.quarantined||
    !v->attached||!v->objects.active||!v->objects.writable||
#ifdef STYLEOS_CLEAN_INSTALLED_130
    !s132_update_actor(p,false)||os132_machine_ready(v,usr_global())!=PO64_OK||
#else
    v->objects.namespace_root!=3||
#endif
    v->objects.busy||v->objects.reader||v->objects.writer||disk863.s.block.busy||
    s34_work.native_files.busy||q->busy||q->read97_id||q->write99_id||
    s34_work.native_streams.write.state!=NF100_IDLE||
    s34_work.native_streams.read.state!=NF101_IDLE||ex133_context_any_scope(&s133_contexts)||
    ex133_context_busy(&s133_contexts))return false;
 for(unsigned i=0;i<nf89_capacity(q);i++)if(nf89_at(q,i)->state!=NF89_FREE)return false;
 (void)nf85_reconcile(&s34_work.native_files);
 for(unsigned i=0;i<nf85_grant_capacity(&s34_work.native_files);i++)if(nf85_grant_at(&s34_work.native_files,i)->token)return false;
 *sequence=v->objects.pair.sequence;
 uint64_t generation=v->generation;
 s34_work.root_view.valid=false;
 if(pv64_close(v)!=PO64_OK||bs_detach(&disk863.s.block,generation)!=BS_OK){
  p->uncertain=true;return false;
 }
 g->pool_worker=true;return true;
}
static bool s130_pool_control_open(void){
 struct s34_guard *g=&s34_work.guard;
 struct pc130_control *c=&s130_private.pool.control;
 const struct pg130_boot_context *ctx=installed_pool_boot_context();
 const struct iu_io io={g,s130_pool_read,s130_pool_write,s130_pool_flush};
 if(!ctx||!g->pool_worker||!pc130_open(c,&io,g->ata.sectors,false)||
    !c->writable||!c->hold.writable||c->hold.state.phase!=UR130_FREE
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    ||!s130_scratch_ready(&c->geometry)
#endif
    )return false;
 const struct installed_part *data=&c->layout.part[IP130_POOL],*control=&c->layout.part[IP130_CONTROL];
 return g->ata.sectors==ctx->disk_sectors&&data->first==g->data.first&&data->sectors==g->data.sectors&&
     control->first==g->control.first&&control->sectors==g->control.sectors&&
     s130_pool_equal(c->layout.id,ctx->disk_id,16)&&s130_pool_equal(data->id,ctx->pool_id,16)&&
     s130_pool_equal(control->id,ctx->control_id,16);
}
/* Only a proved FREE journal, exact sequence and retired private mount
 * may hand ordinary Data access back to the shell. */
static bool s130_pool_resume(uint64_t sequence){
 struct s34_guard *g=&s34_work.guard;
 struct s130_pool_workspace *p=&s130_private.pool;
 struct pc130_control *c=&p->control;
 struct pv64_volume *v=&s34_work.volume;
 g->pool_worker=g->pool_stage=false;
 if(!sequence||g->denied||g->ata.busy||g->ata.pending_flush||g->ata.quarantined||
    !c->writable||!c->hold.writable||c->hold.state.phase!=UR130_FREE||
    p->work.volume.attached||p->work.volume.objects.active||p->work.writer.active||
    p->work.block.busy){p->uncertain=true;return false;}
 uint64_t identity=UINT64_C(14695981039346656037),gen=0;
 for(unsigned i=0;i<16;++i){identity^=g->data.id[i];identity*=UINT64_C(1099511628211);}
 const struct bs_backend backend={g,identity?identity:1,g->data.sectors,true,false,s34_read,s34_write,s34_flush};
 if(bs_attach(&disk863.s.block,&backend,&gen)!=BS_OK){p->uncertain=true;return false;}
 #ifdef STYLEOS_CLEAN_INSTALLED_130
 /* Reattach under the original authenticated session. Never publish an
  * unrestricted Data mount to the desktop, even after a refused preview. */
 const struct usr_runtime *u=usr_global();
 const struct usr_session *actor=usr_find(u,p->selected_session);
 bool ok=u&&actor&&u->selected_session==p->selected_session&&u->selection_epoch==p->selected_epoch&&
    actor->state==USR_ACTIVE&&actor->account_id==p->selected_account&&
    pv64_mount(v,&disk863.s.block,gen,BLOCK_SHELL_OWNER,&c->geometry,true,&s34_work.stream,
       S130_NODES,S130_NODE_CAP,S130_RUNS,S130_PREVIOUS,S130_RUN_CAP)==PO64_OK&&
    v->objects.pair.sequence==sequence&&
    po132_restrict_profile(&v->objects,p->selected_profile,p->selected_parent,p->selected_account,p->selected_session)==PO64_OK&&
    s132_update_actor(p,false);
 if(ok){s132_generation=gen;s132_sequence=sequence;}
#else
 bool ok=pv130_mount_subtree(v,&disk863.s.block,gen,BLOCK_SHELL_OWNER,&c->geometry,
      &s34_work.stream,S130_NODES,S130_NODE_CAP,S130_RUNS,S130_PREVIOUS,
      S130_RUN_CAP,(struct sfs64_inventory){0},3)==PO64_OK&&v->objects.pair.sequence==sequence;
#endif
 if(ok){
  uint64_t parent=s34_work.root_view.parent,first=s34_work.root_view.first;
  installed_refresh(parent,first);ok=s34_work.root_view.valid;
#ifdef STYLEOS_CLEAN_INSTALLED_130
  if(ok){extern bool desk132_storage_rebound(void);ok=desk132_storage_rebound();}
#endif
 }
 if(!ok){
  (void)pv64_close(v);(void)bs_detach(&disk863.s.block,gen);p->uncertain=true;
 }
 return ok;
}
static bool s130_pool_verify(struct uw_state *state,const struct sd64_key *display){
 struct s130_pool_workspace *p=&s130_private.pool;
 const struct pg130_boot_context *ctx=installed_pool_boot_context();
 if(!state||!display||!ctx||!p->selected_valid||state->screen!=UW_SOURCE||
    !state->single_pool||display->parent!=1||
    display->length!=p->selected.entry.key.length||
    !s130_pool_equal(display->name,p->selected.entry.key.name,display->length))return false;
 p->approved=false;
 uint64_t sequence=0;
 if(!s130_pool_suspend(&sequence))return false;
 bool opened=s130_pool_control_open()&&
     pg130_running_match(&p->work,&p->control,s34_work.guard.ata.sectors,ctx,sequence);
 bool ok=opened&&
#ifdef STYLEOS_CLEAN_INSTALLED_130
     pg132_preview_profile(&p->work,&p->control,ctx->public_key,p->selected_profile,&p->selected.entry.key,&p->approval)&&
#else
     pg130_preview_data(&p->work,&p->control,ctx->public_key,&p->selected.entry.key,&p->approval)&&
#endif
     p->approval.sequence==sequence&&p->approval.active.build==ctx->build&&
     s130_pool_equal(p->approval.active.digest,ctx->digest,64)&&
     s130_pool_same_row(&p->approval.source,&p->selected);
 /* Preview has no write authority. A bad package alone must not disable
  * healthy Data. A failed control open is not authority to remount. */
 if(!opened||!s130_pool_resume(sequence)){
  s34_work.guard.pool_worker=s34_work.guard.pool_stage=false;
  p->uncertain=true;return false;
 }
 if(!ok)return false;
 state->active_build=p->approval.active.build;
 state->selected=(struct iu_import_request){.name=*display,.build=p->approval.candidate.build,
                                            .bytes=p->approval.source.bytes};
 for(unsigned i=0;i<64;i++)state->selected.digest[i]=p->approval.candidate.digest[i];
 state->screen=UW_VERIFY;p->approved=true;return true;
}
struct s130_pool_observation {struct uw_state *state;ig_observe observer;void *context;};
static void s130_pool_observe(void *opaque,enum pg130_boundary boundary,const struct pg130_report *report){
 (void)report;struct s130_pool_observation *o=opaque;enum ig_progress phase;
 switch(boundary){
 case PG130_HELD:
  o->state->completed=IG_VERIFIED;
  if(o->observer)o->observer(o->context,IG_VERIFIED);
  phase=IG_RESERVED;break;
 case PG130_STAGED:phase=IG_WRITTEN;break;
 case PG130_ACCEPTED:phase=IG_READBACK;break;
 case PG130_RELEASED:phase=IG_PUBLISHED;break;
 default:return;
 }
 o->state->completed=phase;
 arch_puts("STYLEOS POOL WIZARD DURABLE");field("phase",phase);arch_putc('\n');
 if(o->observer)o->observer(o->context,phase);
}
static bool s130_pool_prepare(struct uw_state *state,ig_observe observer,void *context){
 struct s130_pool_workspace *p=&s130_private.pool;
 struct s34_guard *g=&s34_work.guard;
 const struct pg130_boot_context *ctx=installed_pool_boot_context();
 if(!ctx||!state||!state->single_pool||state->screen!=UW_CHANGES||!p->approved||
    state->active_build!=p->approval.active.build||state->selected.build!=p->approval.candidate.build||
    state->selected.bytes!=p->approval.source.bytes||
    !s130_pool_equal(state->selected.digest,p->approval.candidate.digest,64)||
#ifdef STYLEOS_CLEAN_INSTALLED_130
    p->approval.profile!=p->selected_profile||
#endif
    s34_work.volume.objects.pair.sequence!=p->approval.sequence)return false;
 uint64_t sequence=0;
 if(!s130_pool_suspend(&sequence))return false;
 p->approved=false;
 if(sequence!=p->approval.sequence||!s130_pool_control_open()||
    !pg130_running_match(&p->work,&p->control,g->ata.sectors,ctx,sequence)){
  g->pool_worker=g->pool_stage=false;p->uncertain=true;return false;
 }
 state->screen=UW_PROGRESS;state->completed=0;
 g->pool_stage=true;
 struct pg130_report report;struct s130_pool_observation o={state,observer,context};
 bool ok=pg130_install_data(&p->work,&p->control,ctx->public_key,&p->approval,&report,s130_pool_observe,&o)&&
     report.new_build==state->selected.build&&report.phase==UR130_FREE&&
     state->completed==IG_PUBLISHED&&sequence<=UINT64_MAX-2;
 g->pool_stage=false;
 if(!ok){
  /* A capacity/authentication refusal before publication need not disable
   * Data, but only a cold proof of the unchanged running generation,
   * sequence and redundant FREE journal is sufficient. */
  if(s130_pool_control_open()&&pg130_running_match(&p->work,&p->control,g->ata.sectors,ctx,sequence)&&
     s130_pool_resume(sequence)){
   arch_puts("STYLEOS POOL UPDATE REFUSED CLEAN\n");return false;
  }
  g->pool_worker=g->pool_stage=false;p->uncertain=true;
  arch_puts("STYLEOS POOL UPDATE RECOVERY REQUIRED\n");return false;
 }
 if(!s130_pool_control_open()||!s130_pool_resume(sequence+2)){
  g->pool_worker=g->pool_stage=false;p->uncertain=true;
  arch_puts("STYLEOS POOL UPDATE RECOVERY REQUIRED\n");return false;
 }
 p->published_build=report.new_build;state->screen=UW_READY;
 arch_puts("STYLEOS POOL WIZARD PUBLISHED\n");return true;
}
bool s130_wizard_pool_ready(uint64_t build){
 struct s130_pool_workspace *p=&s130_private.pool;
 return s34_work.guard.pool_mode&&!p->uncertain&&build&&p->published_build==build&&
        s34_work.volume.objects.active&&p->control.hold.state.phase==UR130_FREE;
}
bool s130_private_verify(struct uw_state *state,const struct sd64_key *name){
 s863_shell_guard();
 if(s34_work.guard.pool_mode)return s130_pool_verify(state,name);
 struct ig_workspace *work=&s130_private.value.work;
 struct ig_transfer *t=&s130_private.value.transfer;
 if(!s130_private_available||!state||state->screen!=UW_SOURCE||work->poisoned||t->input.poisoned)return false;
 struct s34_guard *g=&s34_work.guard;struct iu_scope scope;
 if(!s130_scope_begin(g,&scope,false))return false;
 const struct iu_io io={g,s130_runtime_read,s130_runtime_write,s130_runtime_flush};
 /* Actual inactive slot capacity is still checked by import_row.
  * No RAM-sized artificial source limit. */
 bool ok=uw_verify_stream(state,work,&io,g->ata.sectors,name,
                          installed_boot_context()->public_key,SIZE_MAX);
 g->update_scope=0;
 if(!ok&&state->screen==UW_SOURCE){state->failure=UW_VERIFY_FAILED;state->screen=UW_FAILED;}
 return ok;
}
bool s130_private_prepare(struct uw_state *state,ig_observe observer,void *context){
 s863_shell_guard();
 if(s34_work.guard.pool_mode)return s130_pool_prepare(state,observer,context);
 struct ig_workspace *work=&s130_private.value.work;
 struct ig_transfer *t=&s130_private.value.transfer;
 if(!s130_private_available||!state||state->screen!=UW_CHANGES||
    work->poisoned||t->input.poisoned)return false;
 struct s34_guard *g=&s34_work.guard;struct iu_scope scope;
 if(!s130_scope_begin(g,&scope,true))return false;
 const struct iu_io io={g,s130_runtime_read,s130_runtime_write,s130_runtime_flush};
 bool ok=uw_prepare_stream(state,work,t,&io,g->ata.sectors,
                           installed_boot_context()->public_key,observer,context);
 g->update_scope=0;
 if(work->volume.attached||t->input.volume.attached||t->reader.active)
  fail("130-stream-retire");
 for(size_t i=0;i<sizeof t->window;i++)if(t->window[i])fail("130-stream-wipe");
 if(!ok&&state->screen==UW_CHANGES){state->failure=UW_PREPARE_FAILED;state->screen=UW_FAILED;}
 if(ok)arch_puts("STYLEOS AB STREAM STAGED\n");
 return ok;
}
static bool s130_confirm(void){
 const struct iu_boot_ticket *ticket=installed_trial_ticket();
 if(!ticket)return true; /* direct/active boot: no journal writes */
 struct s34_guard *g=&s34_work.guard;
 if(!g->writable||!g->tagged||g->denied||!g->admitted.redundant||
    !s34_work.volume.objects.active||!s34_work.native_files.ready)return false;
 struct iu_io io={g,s130_jread,s130_jwrite,s130_jflush};
 struct iu_journal j;
 g->journal_only=true;
 bool ok=iu_open(&j,&g->admitted,&io)&&iu_confirm_ticket(&j,ticket);
 g->journal_only=false;
 if(ok){
  enum tw_result stopped=tw_disarm();
  if(stopped==TW_REFUSED){arch_puts("STYLEOS AB PCI WATCHDOG DISARM REFUSED\n");arch_halt();}
  if(stopped==TW_OK)arch_puts("STYLEOS AB PCI WATCHDOG DISARMED\n");
 }
 arch_puts(ok?"STYLEOS AB ACCEPTED\n":"STYLEOS AB ACCEPT REFUSED\n");
 return ok;
}
#else
static void s39_admit(void){
 struct s34_guard *g=&s34_work.guard;
 g->live=&disk863.s.live;uint8_t buf[512];uint64_t gen=0;
 if(!s34_begin(g,S34_IDENT,0)||!ata48_bind(&g->ata,&s34_ops,g,S34_SERIAL,S34_N)){
  arch_puts("SFS39 REFUSE identity\n");return;
 }
 if(!s34_begin(g,S34_READ,0)||!ata48_read(&g->ata,0,buf)){arch_puts("SFS39 REFUSE tag-read\n");return;}
 static const char tag[]=S34_TAG;
 for(unsigned i=0;i<512;i++)if(buf[i]!=(i<sizeof(tag)-1?(uint8_t)tag[i]:0)){
  arch_puts("SFS39 REFUSE tag\n");return;
 }
 g->tagged=true;
 struct bs_service *svc=&disk863.s.block;
#ifdef STYLEOS_LIVE_VOLUME_44
 const bool writable=true;
 const struct bs_backend backend={g,UINT64_C(0x701080862844),S34_CAP,true,false,s34_read,s34_write,s34_flush};
#else
 const bool writable=false;
 const struct bs_backend backend={g,UINT64_C(0x701080862839),S34_CAP,false,false,s34_read,0,0};
#endif
 const struct pv64_geometry geometry={0,S34_CAP,S34_D,S34_I,1};
 if(bs_attach(svc,&backend,&gen)!=BS_OK){arch_puts("SFS39 REFUSE attach\n");return;}
 if(pv64_mount(&s34_work.volume,svc,gen,BLOCK_SHELL_OWNER,&geometry,writable,&s34_work.stream,
    s34_work.nodes,32,s34_work.current,writable?s34_work.previous:0,32)!=PO64_OK){
  (void)bs_detach(svc,gen);arch_puts("SFS39 REFUSE metadata\n");return;
 }
#ifdef STYLEOS_LIVE_VOLUME_50
 if(!s34_work.volume.objects.pair.id_floor){
  (void)pv64_close(&s34_work.volume);(void)bs_detach(svc,gen);arch_puts("SFS39 REFUSE metadata\n");return;
 }
#endif
 struct sd64_key k=s34_key(1,'a');
 if(po64_grant(&s34_work.volume.objects,101,&k,2,1,&s34_work.token)!=PO64_OK){
  (void)pv64_close(&s34_work.volume);(void)bs_detach(svc,gen);arch_puts("SFS39 REFUSE object\n");return;
 }
 if(!s42_load(1,0)){
  (void)pv64_close(&s34_work.volume);(void)bs_detach(svc,gen);
  arch_puts("SFS39 REFUSE directory\n");return;
 }
#ifdef STYLEOS_EXPLORER_DUAL_133
 /* Same pre-attested controller and exclusive supervisor PIO callbacks.
  * The peer is explicitly selected only in this isolated test profile.
  * A refused peer is terminal here, never a fallback to an unknown disk. */
 struct s34_guard *peer=&s34_work.peer_guard;
 peer->live=&disk863.s.live;peer->peer=true;
 if(!s34_begin(peer,S34_IDENT,0)||!ata48_bind_slave(&peer->ata,&s34_ops,peer,"STYLEOS-SFS50-PEER  ",S34_N))
  fail("133-peer-identity");
 if(!s34_begin(peer,S34_READ,0)||!ata48_read(&peer->ata,0,buf))fail("133-peer-tag-read");
 static const char peer_tag[]="STYLEOS-SFS50-PEER-V1";
 for(unsigned i=0;i<512;++i)if(buf[i]!=(i<sizeof peer_tag-1?(uint8_t)peer_tag[i]:0))fail("133-peer-tag");
 peer->tagged=true;
 const struct bs_backend peer_backend={peer,UINT64_C(0x701080862850),S34_CAP,true,false,s34_read,s34_write,s34_flush};
 uint64_t peer_gen=0;
 if(bs_attach(svc,&peer_backend,&peer_gen)!=BS_OK||
    pv64_mount(&s34_work.peer_volume,svc,peer_gen,BLOCK_SHELL_OWNER,&geometry,true,&s34_work.peer_stream,
     s34_work.peer_nodes,S34_OBJECTS,s34_work.peer_current,s34_work.peer_previous,S34_RUNS)!=PO64_OK||
    !s34_work.peer_volume.objects.pair.id_floor)fail("133-peer-mount");
 arch_puts("STYLEOS EXPLORER133 PEER MOUNT");field("generation",peer_gen);field("sectors",peer->ata.sectors);
 field("sequence",s34_work.peer_volume.objects.pair.sequence);arch_putc('\n');
#endif
 arch_puts("SFS39 MOUNT PASS\n");
}
#endif
#endif
static _Noreturn void s34_run(void){
 s863_shell_guard();
 struct s34_guard g={.live=&disk863.s.live};
 uint8_t buf[512];uint64_t gen=0;
 if(!s34_begin(&g,S34_IDENT,0)||!ata48_bind(&g.ata,&s34_ops,&g,S34_SERIAL,S34_N))s34_end("SFS34 REFUSE identity");
 if(!s34_begin(&g,S34_READ,0)||!ata48_read(&g.ata,0,buf))fail("sfs34-tag-read");
 static const char tag[]=S34_TAG;
 for(unsigned i=0;i<512;i++)if(buf[i]!=(i<sizeof(tag)-1?(uint8_t)tag[i]:0))s34_end("SFS34 REFUSE tag");
 g.tagged=true;
 struct bs_service *svc=&disk863.s.block;
 const struct bs_backend backend={&g,UINT64_C(0x701080862834),S34_CAP,true,false,s34_read,s34_write,s34_flush};
 struct pp64_layout l={.owner=BLOCK_SHELL_OWNER,.dir_sectors=S34_D,.inode_sectors=S34_I,.data_sectors=S34_F,.data_start=1};
 if(bs_attach(svc,&backend,&gen)!=BS_OK||
    bs_grant_range(svc,gen,l.owner,0,2,3,&l.receipt)!=BS_OK||
    bs_grant_range(svc,gen,l.owner,2,S34_D,3,&l.dir)!=BS_OK||
    bs_grant_range(svc,gen,l.owner,2+S34_D,S34_I,3,&l.inode)!=BS_OK||
    bs_grant_range(svc,gen,l.owner,2+S34_D+S34_I,S34_F,3,&l.data)!=BS_OK)fail("sfs34-grants");
 unsigned ops=g.live->ops;
 if(bs_read_sector(svc,l.owner+1,l.data,0,buf)!=BS_DENIED||
    bs_write_sector(svc,l.owner,l.data,S34_F,buf)!=BS_RANGE||g.live->ops!=ops)fail("sfs34-denials");
 struct pp64_pair pair;
 enum pp64_status rc=pp64_mount(svc,&l,&s34_work.stream.pair,s34_work.nodes,32,s34_work.current,32,&pair);
 if(rc==PP64_CORRUPT)s34_end("SFS34 REFUSE metadata");
 if(rc!=PP64_OK)fail("sfs34-mount");
#ifdef STYLEOS_OBJECT_GUEST_37
 if(pair.sequence==5){
  s37_mount(svc,&l);s37_read_new();
  if(po64_unmount(&s34_work.object)!=PO64_OK)fail("sfs37-cold-unmount");
  s34_end("SFS34 OBJECT COLD PASS");
 }
#else
 if(pair.sequence==4&&s34_check(svc,&l))s34_end("SFS34 COLD PASS");
#endif
 if(pair.sequence!=1||s34_work.stream.pair.dir.count||s34_work.stream.pair.inode.root.files) s34_end("SFS34 REFUSE nonblank");
 struct dc64_edit e={.op=DC64_CREATE,.entry={s34_key(1,'d'),2,SD64_DIRECTORY}};
 if(pp64_edit(svc,&l,&s34_work.stream,s34_work.nodes,32,s34_work.current,32,1,&e,0,&pair)!=PP64_OK)fail("sfs34-mkdir");
 struct sd64_key k=s34_key(2,'a');
 if(pp64_put(svc,&l,&s34_work.stream,s34_work.nodes,32,s34_work.current,s34_work.previous,32,2,&k,3,0,S34_BYTES,s34_cancel,0,&pair)!=PP64_CANCELLED)fail("sfs34-cancel");
 if(pp64_put(svc,&l,&s34_work.stream,s34_work.nodes,32,s34_work.current,s34_work.previous,32,2,&k,3,0,S34_BYTES,s34_source,0,&pair)!=PP64_OK)fail("sfs34-put");
 e=(struct dc64_edit){.op=DC64_RENAME,.entry={k,3,SD64_FILE},.destination=s34_key(2,'b')};
 if(pp64_edit(svc,&l,&s34_work.stream,s34_work.nodes,32,s34_work.current,32,3,&e,1,&pair)!=PP64_OK||!s34_check(svc,&l))fail("sfs34-rename-read");
#ifdef STYLEOS_OBJECT_GUEST_37
 s37_replace(svc,&l);s863_shell_guard();s34_end("SFS34 OBJECT WRITE PASS");
#else
 s863_shell_guard();s34_end("SFS34 WRITE PASS");
#endif
}
