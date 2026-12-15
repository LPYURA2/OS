#include <styleos/style_reverse_133.h>
#include <styleos/style_reverse_journal_169.h>
#include <styleos/style_reverse_store_170.h>
#include <styleos/style_reverse_transaction_171.h>
#include <styleos/style_reverse_history_173.h>
#include <styleos/style_reverse_volume_175.h>
#include <styleos/native_tea_catalog_133.h>
#include <styleos/native_tea_session_133.h>
#include <styleos/style_space_package_133.h>
#include <styleos/style_space_portable_catalog_133.h>
#include <styleos/style_space_portable_build_133.h>
#include <styleos/style_space_portable_provider_133.h>
#include <styleos/style_space_portable_catalog_export_133.h>
#include <styleos/style_space_portable_import_133.h>
#include <styleos/style_space_wire_133.h>
#include <styleos/style_space_batch_133.h>
#include <styleos/style_space_mixed_restore_133.h>
#include <styleos/style_capsule_session_133.h>
#include <styleos/style_capsule_fs_133.h>
#include <styleos/profile_session_132.h>
#include <styleos/explorer_contexts_133.h>
#include <styleos/capsule_pool_133.h>
#include "monocypher-ed25519.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>
/* Host fixture geometry only. Keep the original small-volume regression,
 * and exercise the complete combined workload on a separate larger disk.
 * Neither geometry changes an installed StyleFS limit. */
enum {
    small_metadata_sectors = 2 + 16 * 8,
    small_data_sectors = 4096,
    combined_metadata_sectors = 2 + 32 * 8,
    combined_data_sectors = 8192,
    fixture_max_sectors = 2 + 2 * combined_metadata_sectors +
                          combined_data_sectors
};
static uint64_t D = small_metadata_sectors;
static uint64_t I = small_metadata_sectors;
static uint64_t F = small_data_sectors;
static uint64_t N = 2 + 2 * small_metadata_sectors + small_data_sectors;
static uint8_t disk[fixture_max_sectors][512];
static uint8_t durable[fixture_max_sectors][512];

static void select_combined_geometry(void)
{
    D = combined_metadata_sectors;
    I = combined_metadata_sectors;
    F = combined_data_sectors;
    N = 2 + D + I + F;
}
struct space_wire_fixture {uint8_t bytes[131256];bool reject_write;};
static bool space_wire_access(void *ctx,uint64_t at,void *buffer,size_t n,bool write){
 struct space_wire_fixture *v=ctx;
 if(!at||at>sizeof v->bytes||n>sizeof v->bytes-at)return false;
 if(buffer){if(write&&v->reject_write)return false;if(write)memcpy(v->bytes+at,buffer,n);else memcpy(buffer,v->bytes+at,n);}
 return true;
}
static struct bs_service b;static struct pp64_layout l;
static struct pp64_stream_workspace w;
static struct dc64_node nodes[128];
static struct sfs64_run current[128],previous[128];
static struct pp64_pair pair;
static unsigned writes,fail,reads,flushes,fail_flush;
static bool rd(void *c,uint64_t n,uint8_t *p){(void)c;if(n>=N)return false;++reads;memcpy(p,disk[n],512);return true;}
static bool wr(void *c,uint64_t n,const uint8_t *p){(void)c;assert(n<N);if(++writes==fail)return false;memcpy(disk[n],p,512);return true;}
static bool fl(void *c){(void)c;if(++flushes==fail_flush)return false;memcpy(durable,disk,sizeof disk);return true;}
static void attach(void){
 memset(&b,0,sizeof b);uint64_t g;
 struct bs_backend be={0,1,N,true,false,rd,wr,fl};assert(bs_attach(&b,&be,&g)==BS_OK);
 l=(struct pp64_layout){.owner=7,.dir_sectors=D,.inode_sectors=I,.data_sectors=F,.data_start=1};
 assert(bs_grant_range(&b,g,7,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&b,g,7,2,D,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D,I,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&b,g,7,2+D+I,F,3,&l.data)==BS_OK);
}
static void reopen(void){
 memcpy(disk,durable,sizeof disk);writes=fail=flushes=fail_flush=0;attach();
 assert(pp64_mount(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);
}
static struct pv64_volume volume;
#define fs (volume.objects)
static uint8_t pkg[NTP105_MAX_PACKAGE],scratch[NTP105_MAX_PACKAGE];static size_t bytes;
static struct po64_snapshot snap(void){struct po64_snapshot s;assert(po64_snapshot(&fs,&s)==PO64_OK);return s;}
static struct sd64_key key(uint64_t parent,const char *name){struct sd64_key k={.parent=parent,.length=(uint16_t)strlen(name)};memcpy(k.name,name,k.length);return k;}
static struct po64_row find(const struct sd64_key *k){struct po64_row r;assert(po159_lookup(&fs,snap(),k,&r)==PO64_OK);return r;}
static uint64_t mkdir(uint64_t p,const char *name){struct sd64_key k=key(p,name);assert(po64_mkdir(&fs,snap(),&k,0)==PO64_OK);return find(&k).entry.target;}
static void mount(void){assert(po64_mount_rw(&fs,&b,&l,&w,nodes,128,current,previous,128)==PO64_OK);}
static void cold(void){if(fs.active)assert(po64_unmount(&fs)==PO64_OK);reopen();mount();}
static bool read_pkg(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>bytes||n>bytes-at)return false;memcpy(p,pkg+at,n);return true;}
static void zeroed(void){for(size_t i=0;i<bytes;i++)assert(!scratch[i]);}
static unsigned acquires,releases,refuse;
static uint8_t *page_acquire(size_t n){assert(n<=sizeof scratch);++acquires;return acquires==refuse?0:scratch;}
static void page_release(uint8_t *p,size_t n){assert(p==scratch);for(size_t i=0;i<n;i++)assert(!p[i]);++releases;}
static uint8_t capsule[2*NTP105_MAX_PACKAGE+4096],primary[NTP105_MAX_PACKAGE],capsule_key[32],capsule_secret[64];
static size_t capsule_n,primary_n;static unsigned capsule_pass;static bool capsule_mutate,capsule_stop,capsule_last;
static void put(uint8_t *p,uint64_t v,unsigned n){while(n--){*p++=(uint8_t)v;v>>=8;}}
static void append(unsigned kind,const char *name,const uint8_t *data,size_t n){size_t len=strlen(name);assert(capsule_n+24+len+n<=sizeof capsule);
 uint8_t *p=capsule+capsule_n;put(p,kind,4);put(p+4,0,4);put(p+8,len,8);put(p+16,n,8);memcpy(p+24,name,len);memcpy(p+24+len,data,n);capsule_n+=24+len+n;}
static void resign_capsule(void){crypto_sha512(capsule+32,capsule+SC133_HEADER,capsule_n-SC133_HEADER);crypto_ed25519_sign(capsule+96,capsule_secret,capsule,96);}
static void capsule_fixture(bool duplicate){
 capsule_n=SC133_HEADER;append(SC133_APP,"app.tea",primary,primary_n);
 append(SC133_DEPENDENCY,"dep.tea",duplicate?primary:pkg,duplicate?primary_n:bytes);
 append(SC133_SETTINGS,"settings.ini",(const uint8_t *)"graphite",8);
 size_t dir_at=capsule_n;append(SC133_SETTINGS,"prefs",(const uint8_t *)"",0);put(capsule+dir_at+4,SC133_DIRECTORY,4);
 append(SC133_SETTINGS,"prefs/active",(const uint8_t *)"original",8);append(SC133_DATA,"document.txt",(const uint8_t *)"owner data",10);
 memcpy(capsule,"STYCAP01",8);put(capsule+8,1,4);put(capsule+12,0x8664,4);put(capsule+16,6,8);put(capsule+24,capsule_n-SC133_HEADER,8);resign_capsule();
}
static bool read_capsule(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>capsule_n||n>capsule_n-at||n>1024)return false;
 if(at==SC133_HEADER)capsule_pass++;
 memcpy(p,capsule+at,n);if(capsule_pass>=2&&at+n==capsule_n){capsule_last=true;if(capsule_mutate)p[n-1]^=1;}return true;}
static bool cancel_capsule(void *ctx){(void)ctx;return capsule_stop&&capsule_last;}
static struct sc133_restore_ticket ct;static struct sc133_package_review cr[2];static struct sc133_package_list cl;
static enum po64_status prepare_capsule(struct usr_runtime *u){capsule_pass=0;capsule_last=false;
 return sc133_prepare_install(&fs,u,read_capsule,0,capsule_n,capsule_key,scratch,sizeof scratch,cr,2,&cl,cancel_capsule,0,&ct);}
static enum po64_status commit_capsule(struct usr_runtime *u,bool consent){capsule_pass=0;capsule_last=false;
 return sc133_commit_install(&fs,u,&ct,read_capsule,0,scratch,sizeof scratch,consent,cancel_capsule,0);}
static void expect_empty(struct usr_runtime *u){struct nas133_entry e={0};assert(nas133_entry_at(&fs,u,0,&e)==PO64_END&&!e.actor.session);}
struct exact {const uint8_t *p;size_t n,seen;};
static bool check_data(void *ctx,uint64_t at,const uint8_t *p,size_t n){struct exact *e=ctx;assert(at==e->seen&&at<=e->n&&n<=e->n-at&&!memcmp(p,e->p+at,n));e->seen+=n;return true;}
static void exact_file(uint64_t parent,const char *name,const uint8_t *data,size_t n){struct sd64_key k=key(parent,name);struct po64_row row=find(&k);struct exact e={data,n,0};assert(row.bytes==n&&po132_read_record(&fs,snap(),&row,check_data,&e)==PO64_OK&&e.seen==n);}
static bool read_plain_dependency(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;size_t len=bytes-NTA133_SIGNED_HEADER;
 if(at>len||n>len-at)return false;
 memcpy(p,pkg+NTA133_SIGNED_HEADER+at,n);return true;}
#define DR(e,area,path,off,buf,n,allow,out) nas133_data_read(&fs,u,e,area,(const uint8_t *)path,sizeof(path)-1,off,buf,n,allow,out)
#define DW(e,area,path,id,rev,buf,n,allow) nas133_data_write(&fs,u,e,area,(const uint8_t *)path,sizeof(path)-1,id,rev,(const uint8_t *)buf,n,allow)
static void capsule_data_test(struct usr_runtime *u,const struct nas133_entry *ae,const struct nas133_entry *de){
 uint8_t out[16];struct nac133_data_version v={0},before={0};
 memset(out,0xa5,sizeof out);assert(DR(ae,NAC133_SETTINGS,"settings.ini",0,out,sizeof out,false,&v)==PO64_DENIED&&!v.id);
 for(size_t i=0;i<sizeof out;i++)assert(!out[i]);
 assert(DR(de,NAC133_DATA,"document.txt",0,out,sizeof out,true,&v)==PO64_DENIED&&!v.id);
 assert(DW(de,NAC133_DATA,"intruder",0,0,"x",1,true)==PO64_DENIED);
 assert(DR(ae,NAC133_SETTINGS,"settings.ini",2,out,3,true,&v)==PO64_OK&&v.id&&v.revision&&v.bytes==8&&v.copied==3&&!memcmp(out,"aph",3));
 before=v;assert(DR(ae,NAC133_SETTINGS,"settings.ini",8,out,sizeof out,true,&v)==PO64_OK&&v.copied==0);
 for(size_t i=0;i<sizeof out;i++)assert(!out[i]);
 assert(DR(ae,NAC133_SETTINGS,"settings.ini",9,out,sizeof out,true,&v)==PO64_INVALID&&v.id==before.id&&v.revision==before.revision&&v.copied==0);
 assert(DR(ae,NAC133_DATA,"../primary",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_DATA,"/document.txt",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_DATA,"document.txt/",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_SETTINGS,"prefs/../settings.ini",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_SETTINGS,"prefs//active",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_SETTINGS,"prefs\\active",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DR(ae,NAC133_SETTINGS,"prefs:active",0,out,sizeof out,true,&v)==PO64_INVALID);
 assert(DW(ae,NAC133_DATA,".style-copy-0000000000000001",0,0,"x",1,true)==PO64_INVALID);
 assert(DR(ae,NAC133_SETTINGS,"prefs/active",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"original",8));
 before=v;
 assert(DW(ae,NAC133_SETTINGS,"prefs/active",v.id,v.revision,"updated",7,false)==PO64_DENIED);
 assert(DW(ae,NAC133_SETTINGS,"prefs/active",0,0,"updated",7,true)==PO64_DENIED);
 assert(DW(ae,NAC133_SETTINGS,"prefs/active",v.id+1,v.revision,"updated",7,true)==PO64_STALE);
 assert(DW(ae,NAC133_SETTINGS,"prefs/active",v.id,v.revision,"updated",7,true)==PO64_OK);
 assert(DW(ae,NAC133_SETTINGS,"prefs/active",before.id,before.revision,"stale",5,true)==PO64_STALE);
 assert(DR(ae,NAC133_SETTINGS,"prefs/active",0,out,sizeof out,true,&v)==PO64_OK&&v.id==before.id&&v.revision!=before.revision&&v.copied==7&&!memcmp(out,"updated",7));
 assert(DW(ae,NAC133_DATA,"new.txt",0,0,"new data",8,true)==PO64_OK);
 assert(DW(ae,NAC133_DATA,"empty.txt",0,0,0,0,true)==PO64_OK);
 assert(DR(ae,NAC133_DATA,"empty.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.bytes==0&&v.copied==0);
 assert(DR(ae,NAC133_DATA,"new.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.bytes==8&&v.copied==8&&!memcmp(out,"new data",8));
 static uint8_t large[9001];for(size_t i=0;i<sizeof large;i++)large[i]=(uint8_t)(i*17u+13u);
 assert(DW(ae,NAC133_DATA,"large.bin",0,0,large,sizeof large,true)==PO64_OK);
 assert(DR(ae,NAC133_DATA,"large.bin",4090,out,sizeof out,true,&v)==PO64_OK&&v.bytes==sizeof large&&v.copied==sizeof out&&!memcmp(out,large+4090,sizeof out));
 assert(DR(ae,NAC133_DATA,"large.bin",8998,out,sizeof out,true,&v)==PO64_OK&&v.copied==3&&!memcmp(out,large+8998,3));
 for(size_t i=3;i<sizeof out;i++)assert(!out[i]);
 assert(DR(ae,NAC133_DATA,"document.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.bytes==10&&!memcmp(out,"owner data",10));
 assert(DW(ae,NAC133_DATA,"missing/child",0,0,"x",1,true)==PO64_END);
 assert(DW(ae,NAC133_SETTINGS,"prefs",0,0,"x",1,true)==PO64_DENIED);
 puts("CAPSULE133 protected primary data: separate approval, relative paths, nested reads, ranges, exact revision replacement, new/empty files, dependency refusal and preserved other files PASS");
}
enum { JOB_PAGES=128 };
static _Alignas(4096) uint8_t job_memory[JOB_PAGES*BOOT_MEMORY_PAGE];
static struct pm132_page job_marks[JOB_PAGES];
static struct pm132_region job_region={0x100000,JOB_PAGES,job_memory,job_marks,sizeof job_marks};
static struct pm132 job_pool;
static struct ex133_context_bank job_bank;
struct job_test_memory {size_t active,allocations,releases;bool refuse;};
static void job_pool_test_start(void){
 assert(!job_bank.capacity);
 if(!job_pool.ready)assert(pm132_init(&job_pool,&job_region,1)&&ex133_bank_start(&job_bank,&job_pool,0x13300001,0x13300002,0));
 assert(cap133_pool_audit(&job_bank));
 void *a=cap133_pool_allocate(&job_bank,17),*b=cap133_pool_allocate(&job_bank,9001);
 assert(a&&b&&a!=b&&cap133_pool_audit(&job_bank));
 memset(a,0x55,17);memset(b,0x7e,9001);
 assert(!cap133_pool_release(&job_bank,a,18)&&!cap133_pool_release(&job_bank,(uint8_t *)a+1,17));
 assert(!cap133_pool_allocate(&job_bank,SIZE_MAX));
 struct pm132_stats st;assert(pm132_stats(&job_pool,&st));
 struct pm132_lease hog={0};assert(pm132_acquire(&job_pool,0x13300003,(uint32_t)st.free,&hog));
 assert(!cap133_pool_allocate(&job_bank,1)&&cap133_pool_audit(&job_bank));
 assert(pm132_release(&job_pool,hog.owner,hog)&&cap133_pool_release(&job_bank,a,17)&&!cap133_pool_release(&job_bank,a,17));
 assert(cap133_pool_release(&job_bank,b,9001)&&!job_bank.capacity&&cap133_pool_audit(&job_bank));
 assert(pm132_stats(&job_pool,&st)&&!st.used);
 puts("CAPSULE133 kernel pool adapter: distinct owner/metadata, exact size, multi-page, exhaustion, bad pointer/size refusal, full retirement PASS");
}
static void *job_alloc(void *ctx,size_t n){struct job_test_memory *m=ctx;if(m->refuse)return 0;void *p=cap133_pool_allocate(&job_bank,n);if(p){m->active++;m->allocations++;}return p;}
static void job_release(void *ctx,void *p,size_t n){struct job_test_memory *m=ctx;for(size_t i=0;i<n;i++)assert(!((uint8_t *)p)[i]);assert(m->active);m->active--;m->releases++;assert(cap133_pool_release(&job_bank,p,n));}
struct job_test_gate {bool blocked,broken;unsigned starts,finishes;struct po64_snapshot old;};
static bool job_gate(void *ctx){struct job_test_gate *g=ctx;if(g->blocked)return false;g->starts++;return po64_snapshot(&fs,&g->old)==PO64_OK;}
static enum po64_status job_rebound(void *ctx,enum po64_status rc){struct job_test_gate *g=ctx;g->finishes++;return g->broken?PO64_UNCERTAIN:rc;}
static void queued_data_test(struct usr_runtime *u,struct nas133_live_call *call,const struct nas133_live_call *dep){
 job_pool_test_start();
 struct job_test_memory m={0};struct job_test_gate g={0};struct nas133_jobs q={0};
 struct nas133_job_info info;struct nac133_data_version v={0};enum po64_status result=PO64_IO;
 uint8_t out[32],path[]="queued.txt",input[]="queued",doc[]="document.txt";uint64_t id=0,other=0,last;
 assert(nas133_jobs_start(&q,&fs,u,(struct nas133_job_memory){&m,job_alloc,job_release})==PO64_OK);
 unsigned before_r=reads,before_w=writes;
 assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,(const uint8_t *)"../escape",9,0,0,0,input,6,&id)==PO64_INVALID&&!id);
 m.refuse=true;assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,path,10,0,0,0,input,6,&id)==PO64_FULL&&!id);m.refuse=false;
 assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,path,10,0,0,0,input,6,&id)==PO64_OK);
 last=id;path[0]='X';input[0]='X';
 assert(nas133_job_decide(&q,id,true)==PO64_BUSY);
 assert(!nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 assert(nas133_job_next_review(&q,&other,&info)==PO64_OK&&other==id&&info.caller.pid==call->pid&&info.bytes==6&&!memcmp(info.path,"queued.txt",10)&&!memcmp(info.input,"queued",6));
 assert(nas133_job_decide(&q,id,true)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_BUSY);
 assert(nas133_job_cancel(&q,dep,id)==PO64_DENIED);
 assert(nas133_job_take(&q,dep,id,out,sizeof out,&v,&result)==PO64_DENIED);
 assert(nas133_job_take(&q,call,id,out,sizeof out,&v,&result)==PO64_BUSY);
 g.blocked=true;assert(!nas133_jobs_pump(&q,job_gate,job_rebound,&g));g.blocked=false;
 assert(reads==before_r&&writes==before_w&&!g.starts&&!g.finishes);
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g)&&g.starts==1&&g.finishes==1);
 assert(nas133_job_cancel(&q,call,id)==PO64_BUSY);
 assert(nas133_job_take(&q,call,id,0,0,&v,&result)==PO64_OK&&result==PO64_OK&&!v.copied&&!m.active);
 assert(nas133_job_take(&q,call,id,0,0,&v,&result)==PO64_DENIED);
 assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,(const uint8_t *)"queued.txt",10,0,0,0,0,sizeof out,&id)==PO64_OK&&id>last);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK);
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 before_r=reads;before_w=writes;
 assert(nas133_job_take(&q,call,id,out,1,&v,&result)==PO64_FULL);
 assert(nas133_job_take(&q,call,id,out,sizeof out,&v,&result)==PO64_OK&&result==PO64_OK&&v.copied==6&&!memcmp(out,"queued",6));
 assert(reads==before_r&&writes==before_w&&!m.active);
 /* Multiple pending requests: approved jobs can run while other jobs are
  * awaiting consent. Completed reads expire after a later remount. */
 assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,doc,12,0,0,0,0,sizeof out,&id)==PO64_OK);
 assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,doc,12,0,0,0,0,sizeof out,&other)==PO64_OK&&other>id);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK);
 assert(nas133_job_review(&q,other,&info)==PO64_OK&&nas133_job_decide(&q,other,true)==PO64_OK);
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g)&&nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 memset(out,0xa5,sizeof out);assert(nas133_job_take(&q,call,id,out,sizeof out,&v,&result)==PO64_OK&&result==PO64_STALE&&!v.copied&&out[0]==0xa5);
 assert(nas133_job_take(&q,call,other,out,sizeof out,&v,&result)==PO64_OK&&result==PO64_OK&&v.copied==10&&!memcmp(out,"owner data",10));
 /* Decline, cancel and an unauthorized dependency may never write. */
 before_w=writes;before_r=reads;
 assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,(const uint8_t *)"declined",8,0,0,0,input,6,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,false)==PO64_OK);
 assert(nas133_job_take(&q,call,id,0,0,&v,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,(const uint8_t *)"cancelled",9,0,0,0,input,6,&id)==PO64_OK);
 assert(nas133_job_cancel(&q,call,id)==PO64_OK&&nas133_job_take(&q,call,id,0,0,&v,&result)==PO64_OK&&result==PO64_CANCELLED);
 assert(writes==before_w&&reads==before_r&&!m.active);
 assert(nas133_job_submit(&q,dep,NAS133_JOB_READ,NAC133_DATA,doc,12,0,0,0,0,sizeof out,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK&&nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 assert(nas133_job_take(&q,dep,id,out,sizeof out,&v,&result)==PO64_OK&&result==PO64_DENIED&&!v.copied);
 /* A failed rebind never exposes read output, nor reports a write as
  * safely cancelled after its possible durable publication. */
 assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,doc,12,0,0,0,0,sizeof out,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK);g.broken=true;
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g)&&nas133_job_take(&q,call,id,out,sizeof out,&v,&result)==PO64_OK&&result==PO64_UNCERTAIN&&!v.copied);g.broken=false;
 /* A successful durable write is not reported as cancelled after a failed
  * normal-context rebind. It is never executed twice. */
 assert(nas133_job_submit(&q,call,NAS133_JOB_WRITE,NAC133_DATA,(const uint8_t *)"uncertain.txt",13,0,0,0,(const uint8_t *)"durable",7,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK);g.broken=true;
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g)&&!nas133_jobs_pump(&q,job_gate,job_rebound,&g));g.broken=false;
 assert(nas133_job_take(&q,call,id,0,0,&v,&result)==PO64_OK&&result==PO64_UNCERTAIN);
 assert(nas133_live_data_read(&fs,u,call,NAC133_DATA,(const uint8_t *)"uncertain.txt",13,0,out,sizeof out,true,&v)==PO64_OK&&v.copied==7&&!memcmp(out,"durable",7));
 /* A whole request is resource-sized, not restricted to the legacy 4 KiB
  * file transport window. The existing broker still verifies the file. */
 uint8_t large[9001];assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,(const uint8_t *)"large.bin",9,0,0,0,0,sizeof large,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK&&nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 assert(nas133_job_take(&q,call,id,large,sizeof large,&v,&result)==PO64_OK&&result==PO64_OK&&v.copied==sizeof large);
 for(size_t i=0;i<sizeof large;i++)assert(large[i]==(uint8_t)(i*17u+13u));
 /* No fixed request-count quota; real allocation failures are explicit. */
 for(unsigned i=0;i<65;i++)assert(nas133_job_submit(&q,call,NAS133_JOB_READ,NAC133_DATA,doc,12,0,0,0,0,1,&id)==PO64_OK);
 assert(m.active==65&&usr_lock(u)==USR_OK&&nas133_jobs_reconcile(&q)==65&&!m.active);
 assert(usr_select(u,info.app.actor.session)==USR_OK);call->epoch=u->selection_epoch;
 assert(nas133_job_take(&q,call,id,out,sizeof out,&v,&result)==PO64_DENIED);
 assert(m.allocations==m.releases&&g.starts==g.finishes&&!q.head);
 struct pm132_stats stats;assert(pm132_stats(&job_pool,&stats)&&!stats.used&&!job_bank.capacity&&cap133_pool_audit(&job_bank));
 assert(nas133_job_next_review(&q,&other,&info)==PO64_END);
 puts("CAPSULE133 deferred private IO: exact copied request/review, no submit/take disk IO, busy gate, cancellation, FIFO, stale read, dependency denial, rebind refusal, durable uncertain receipt, 9001-byte read, 65 requests and epoch retirement PASS");
}
static struct nwc_service batch_channel;
struct batch_snapshot {struct po64_row row;struct sp133_restore_bytes bytes;};
static enum po64_status batch_read(struct po64_service *v,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 struct batch_snapshot *r=ctx;return sp133_catalog_read(v,u,b,s,&r->row,sp133_restore_sink,&r->bytes);
}
static enum po64_status batch_delete(struct po64_service *v,const struct usr_runtime *u,const struct sp133_catalog_binding *b,struct po64_snapshot s,void *ctx){
 return sp133_catalog_change(v,u,b,s,ctx,0,0,true);
}
struct batch_review_fixture {const struct usr_runtime *users;size_t calls,refuse;};
static enum po64_status batch_package_review(void *ctx,const struct nas133_entry *e){
 struct batch_review_fixture *r=ctx;if(++r->calls==r->refuse)return PO64_DENIED;
 struct nta133_review review;size_t n=0;enum po64_status rc=nas133_load(&fs,r->users,e,scratch,sizeof scratch,&review,&n);
 return rc==PO64_OK&&n!=e->bytes?PO64_CORRUPT:rc;
}
struct pc_fixture {unsigned calls;};
static enum po64_status pc_convert(void *ctx,const struct sp133_pm_group *g,const struct sp133_pm_package *p,
 const struct sp133_pm_window *v,uint64_t schema,const uint8_t *local,size_t bytes){
 struct pc_fixture *f=ctx;f->calls++;
 return p==&g->packages[v->package-1]&&schema==v->schema&&bytes==v->state_bytes&&!memcmp(local,v->state,bytes)?PO64_OK:PO64_DENIED;
}
struct pce_test_stage {uint8_t *bytes;size_t size;unsigned writes,signs;bool cancel;uint8_t secret[64];};
static bool pce_test_write(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct pce_test_stage *t=ctx;if(at>t->size||n>t->size-at||n>1024)return false;
 memcpy(t->bytes+(size_t)at,p,n);t->writes++;return true;
}
static bool pce_test_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct pce_test_stage *t=ctx;if(at>t->size||n>t->size-at||n>1024)return false;
 memcpy(p,t->bytes+(size_t)at,n);return true;
}
static bool pce_test_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){
 struct pce_test_stage *t=ctx;t->signs++;crypto_ed25519_sign(sig,t->secret,h,SC133_SIGNED);return true;
}
static bool pce_test_cancel(void *ctx){struct pce_test_stage *t=ctx;return t->cancel&&t->writes>2;}
static enum po64_status pce_test_provider(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *v){
 (void)ctx;
 return p==&g->packages[v->package-1]&&((v->schema==3&&v->state_bytes==6)||(v->schema==7&&v->state_bytes==5))?PO64_OK:PO64_DENIED;
}
struct pce_disk_control {unsigned entropy_calls,stop_after;};
static bool pce_disk_entropy(void *ctx,uint8_t *p,size_t n){
 struct pce_disk_control *c=ctx;c->entropy_calls++;
 if(n!=32)return false;
 memset(p,0,n);p[0]=71;return true;
}
static bool pce_disk_cancel(void *ctx){
 struct pce_disk_control *c=ctx;return c->stop_after&&writes>=c->stop_after;
}
static enum po64_status pi_test_closure(void *ctx,const struct sp133_pi_review *t){
 (void)ctx;
 /* Fixture contains only its known independent package identities;
  * production dependency discovery is not exercised by this callback. */
 return t->decoded.group.package_count&&t->decoded.group.window_count==2?PO64_OK:PO64_DENIED;
}
static enum po64_status pi_test_localize(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w,uint64_t *schema,const uint8_t **state,size_t *bytes){
 if(pce_test_provider(ctx,g,p,w)!=PO64_OK)return PO64_DENIED;
 *schema=w->schema;*state=w->state;*bytes=w->state_bytes;return PO64_OK;
}
static FILE *workspace_carrier;static size_t workspace_carrier_bytes;
static bool workspace_carrier_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;
 return workspace_carrier&&at<=workspace_carrier_bytes&&n<=workspace_carrier_bytes-at&&
  at<=LONG_MAX&&!fseek(workspace_carrier,(long)at,SEEK_SET)&&fread(p,1,n,workspace_carrier)==n;
}
static void portable_catalog_export_test(struct usr_runtime *u,const struct sp133_catalog_binding *actor,
 uint64_t sequence,const struct po64_row *receipt,const struct sp133_pm_group *g,struct sp133_pc_buffers *buf){
 struct sd64_key name=receipt->entry.key;name.parent=1;
 struct sp133_px_sizes size;assert(sp133_px_measure(g,&name,pce_test_provider,0,&size)==PO64_OK);
 struct pce_test_stage t={.size=(size_t)(SC133_HEADER+size.body+SC133_PUBLIC_KEY)};
 t.bytes=calloc(1,t.size);assert(t.bytes);uint8_t seed[32]={71},pk[32];crypto_ed25519_key_pair(t.secret,pk,seed);
 uint8_t *manifest=malloc(size.manifest),*review_bytes=malloc(size.manifest);assert(manifest&&review_bytes);
 struct sp133_pm_package rp[2];struct sp133_pm_data rd[3];struct sp133_pm_window rw[2];
 struct sp133_pw_buffers review={review_bytes,size.manifest,rp,g->package_count,rd,g->data_count,rw,g->window_count};
 struct sc133_export_stage stage={&t,&t,pce_test_write,pce_test_read,pce_test_sign,pce_test_cancel};
 struct pc_fixture f={0};struct sc133_workspace_manifest result={0};unsigned before=writes;
 #define PCE(allow) sp133_pce_export(&fs,u,actor,sequence,receipt,g,buf,pc_convert,&f,pce_test_provider,0,&stage,pk,manifest,size.manifest,&review,allow,&result)
 buf->local.received=0;assert(PCE(false)==PO64_DENIED&&!t.writes&&!t.signs&&!f.calls&&writes==before);
 assert(PCE(true)==PO64_OK&&t.signs==1&&f.calls==2&&writes==before&&fs.namespace_root==actor->profile);
 assert(result.body_bytes==size.body&&result.manifest_bytes==size.manifest&&!memcmp(t.bytes,"STYCAP04",8));
 assert(!memcmp(t.bytes+SC133_HEADER,"STYPGM02",8)&&rd[2].owner==g->data[2].owner&&rd[2].area==NAC133_SETTINGS);
 assert(!memcmp(t.bytes+SC133_HEADER+size.body-7,"updated",7));
 struct sc133_workspace_manifest saved=result;
 t.cancel=true;t.writes=t.signs=0;buf->local.received=0;memset(t.bytes,0,t.size);
 assert(PCE(true)==PO64_CANCELLED&&!t.signs&&!t.bytes[0]&&writes==before&&!memcmp(&saved,&result,sizeof result));
 t.cancel=false;t.writes=0;buf->local.received=0;
 assert(PCE(true)==PO64_OK&&t.signs==1&&writes==before);
 #undef PCE
 /* Use the actual disk Capsule stage and atomic ordinary file publication.
  * The earlier independently verified memory result is the exact oracle. */
 struct sd64_key dest=key(actor->profile,"Workspace-test.capsule");
 struct pce_disk_control control={0};struct job_test_memory mem={0};
 struct nas133_job_memory memory={&mem,job_alloc,job_release};struct po64_row published={0},absent;
 #define PCE_DISK(allow) sp133_pce_export_disk(&fs,u,snap(),&dest,actor,receipt,g,buf,pc_convert,&f,pce_test_provider,0,manifest,size.manifest,&review,memory,pce_disk_entropy,&control,pce_disk_cancel,&control,allow,&published)
 buf->local.received=0;
 assert(PCE_DISK(false)==PO64_DENIED&&!control.entropy_calls&&!published.entry.target&&writes==before);
 mem.refuse=true;
 assert(PCE_DISK(true)==PO64_FULL&&!control.entropy_calls&&!mem.active&&writes==before);mem.refuse=false;
 control.stop_after=writes+3;
 assert(PCE_DISK(true)==PO64_CANCELLED&&!published.entry.target&&!mem.active);
 assert(po159_lookup(&fs,snap(),&dest,&absent)==PO64_END);
 control.stop_after=0;buf->local.received=0;
 /* The managed route needs no caller-built manifest or review scratch.
  * Keep the existing raw exporter refusal tests above unchanged. */
 #define PCE_MANAGED(allow) sp133_pce_export_managed(&fs,u,snap(),&dest,actor,receipt,g,pc_convert,&f,pce_test_provider,0,memory,pce_disk_entropy,&control,pce_disk_cancel,&control,allow,&published)
 unsigned managed_before=writes,entropy_before=control.entropy_calls;
 assert(PCE_MANAGED(false)==PO64_DENIED&&!mem.active&&writes==managed_before&&control.entropy_calls==entropy_before);
 mem.refuse=true;
 assert(PCE_MANAGED(true)==PO64_FULL&&!mem.active&&writes==managed_before&&control.entropy_calls==entropy_before);
 mem.refuse=false;
 assert(PCE_MANAGED(true)==PO64_OK&&published.bytes==t.size&&published.revision==1&&!mem.active&&mem.allocations==mem.releases);
 #undef PCE_MANAGED
 before=writes;
 assert(PCE_DISK(true)==PO64_DENIED&&writes==before&&!mem.active&&mem.allocations==mem.releases);
 #undef PCE_DISK
 uint64_t parent=fs.namespace_parent;uint8_t *disk_bytes=malloc(t.size);assert(disk_bytes);
 cold();assert(po132_restrict_profile(&fs,actor->profile,parent,actor->account,actor->session)==PO64_OK);
 struct po64_row actual=find(&dest);assert(actual.entry.target==published.entry.target&&actual.bytes==published.bytes);
 struct sp133_restore_bytes disk_copy={disk_bytes,t.size,0};uint64_t token=0;
 assert(po64_grant(&fs,77,&dest,actual.entry.target,actual.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,sp133_restore_sink,&disk_copy)==PO64_OK&&po64_revoke(&fs,77,token)==PO64_OK);
 assert(disk_copy.received==t.size&&!memcmp(disk_bytes,t.bytes,t.size));
 struct sc133_workspace_manifest verified;uint8_t candidate[32];
 assert(sc133_workspace_candidate_key(sp133_restore_reader,&disk_copy,t.size,candidate)==SC133_OK&&!memcmp(candidate,pk,32));
 assert(sc133_workspace_verify(sp133_restore_reader,&disk_copy,t.size,candidate,&verified)==SC133_OK&&!memcmp(&saved,&verified,sizeof verified));
 /* Ordinary-file read-only review: actual native package metadata,
  * existing profile file and unresolved protected state destinations. */
 struct sp133_pi_review incoming={0};struct pp96_reader cursor={0};
 unsigned review_before=writes;struct po64_row stale=actual;stale.revision++;
 assert(sp133_pi_prepare(&fs,u,&stale,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_STALE&&!mem.active&&!incoming.pending);
 mem.refuse=true;
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_FULL&&!mem.active&&!incoming.pending);
 mem.refuse=false;t.cancel=true;
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,pce_test_cancel,&t,&incoming)==PO64_CANCELLED&&!mem.active&&!incoming.pending);
 t.cancel=false;
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 assert(sp133_pi_live(&fs,u,&incoming)&&incoming.pending&&!memcmp(incoming.key,pk,32)&&writes==review_before);
 assert(incoming.decoded.group.window_count==2&&incoming.decoded.group.package_count==g->package_count);
 assert(incoming.targets[0].kind==SP133_PI_EXISTING&&incoming.targets[1].kind==SP133_PI_PROTECTED_PENDING&&incoming.targets[2].kind==SP133_PI_PROTECTED_PENDING);
 for(size_t i=0;i<g->package_count;i++)assert(!memcmp(incoming.packages[i].tea.package_sha,g->packages[i].digest,32)&&incoming.packages[i].tea.title[0]);
 /* Protected destination review on the same saved workspace: exact
  * installed packages, actual settings and existing Space name. */
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_OK);
 assert(incoming.destination_reviewed&&sp133_pi_live(&fs,u,&incoming)&&writes==review_before);
 assert(incoming.space.kind==SP133_PI_EXISTING&&incoming.space.existing.entry.target==receipt->entry.target);
 for(size_t i=0;i<g->package_count;i++)assert(incoming.packages[i].installed==SP133_PI_PACKAGE_EXACT);
 assert(incoming.targets[0].kind==SP133_PI_EXISTING&&incoming.targets[1].kind==SP133_PI_EXISTING&&incoming.targets[2].kind==SP133_PI_EXISTING);
 assert(incoming.targets[2].existing.bytes==7&&incoming.targets[2].existing.entry.key.parent==incoming.targets[1].existing.entry.target);
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_BUSY&&writes==review_before);
 sp133_pi_cancel(&incoming);assert(!mem.active);
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 mem.refuse=true;
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_FULL&&!incoming.pending&&!mem.active&&writes==review_before);
 mem.refuse=false;
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_OK);
 puts("SPACE133 destination review: exact installed packages, protected settings, Space name conflict, read-only and resource refusal PASS");
 struct sp133_pi_result imported={0};struct sd64_key imported_name=key(1,"Imported-workspace");
 assert(sp133_pi_restore_exact(&fs,u,&incoming,&imported_name,pi_test_closure,pi_test_localize,0,false,0,0,&imported)==PO64_DENIED);
 assert(!imported.published&&!imported.created&&!mem.active&&writes==review_before);
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_OK);
 assert(sp133_pi_restore_exact(&fs,u,&incoming,&name,pi_test_closure,pi_test_localize,0,true,0,0,&imported)==PO64_DENIED);
 assert(!imported.published&&!imported.created&&!mem.active&&writes==review_before);
 /* Remove only our test profile file, then restore it from the real
  * capsule and save a new independent Space under explicit new name. */
 struct sd64_key restored_key=key(actor->profile,"Workspace-test.txt");struct po64_row original=find(&restored_key);
 assert(po64_change_file(&fs,snap(),&original,0)==PO64_OK);
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 assert(sp133_pi_review_destination(&fs,u,&incoming,0,0)==PO64_OK&&incoming.targets[0].kind==SP133_PI_NEW);
 assert(sp133_pi_restore_exact(&fs,u,&incoming,&imported_name,pi_test_closure,pi_test_localize,0,true,0,0,&imported)==PO64_OK);
 assert(imported.published&&imported.created==1&&imported.reused==2&&!mem.active);
 struct po64_row recreated=find(&restored_key);assert(recreated.entry.target!=original.entry.target&&recreated.bytes==5);
 struct batch_snapshot restored={.row=imported.space,.bytes={manifest,size.manifest,0}};
 /* Local envelope is smaller than the portable manifest in this fixture. */
 assert(imported.space.bytes<=size.manifest);restored.bytes.bytes=(size_t)imported.space.bytes;
 assert(sp133_catalog_scoped_query(&fs,u,actor,snap().sequence,batch_read,&restored)==PO64_OK);
 struct sp133_manifest local_manifest;
 assert(sp133_verify(sp133_restore_reader,&restored.bytes,restored.bytes.bytes,&local_manifest)==PO64_OK&&local_manifest.count==2);
 for(size_t i=0;i<2;i++){
  struct sp133_window w;
  assert(sp133_window_at(sp133_restore_reader,&restored.bytes,restored.bytes.bytes,i,&w)==PO64_OK);
  assert(w.flags==g->windows[i].flags&&w.x==g->windows[i].x&&w.schema==g->windows[i].schema&&w.state_bytes==g->windows[i].state_bytes);
  assert(!memcmp(restored.bytes.data+w.state_at,g->windows[i].state,(size_t)w.state_bytes));
 }
 assert(sp133_catalog_scoped_query(&fs,u,actor,snap().sequence,batch_delete,&imported.space)==PO64_OK);
 assert(sp133_pi_prepare(&fs,u,&actual,&cursor,memory,pce_test_provider,0,0,0,&incoming)==PO64_OK);
 assert(po64_change_file(&fs,snap(),&actual,0)==PO64_OK&&!sp133_pi_live(&fs,u,&incoming));
 puts("SPACE133 exact reuse import: consent/name conflict refusal, new profile file and independent saved Space, exact package/settings reuse PASS");
 sp133_pi_cancel(&incoming);assert(!incoming.pending&&!mem.active&&mem.allocations==mem.releases);
 puts("SPACE133 import review: ordinary disk capsule, actual native package admission review, profile conflict, protected pending, resource/cancel/stale retirement PASS");
 assert(!workspace_carrier);workspace_carrier=tmpfile();assert(workspace_carrier);
 workspace_carrier_bytes=t.size;assert(fwrite(disk_bytes,1,t.size,workspace_carrier)==t.size&&!fflush(workspace_carrier));
 free(disk_bytes);
 puts("SPACE133 disk capsule: actual installed packages/settings/profile file, exact ordinary file after cold remount, consent/allocation/cancel/no overwrite PASS");
 free(manifest);free(review_bytes);free(t.bytes);
 puts("SPACE133 catalog export: saved real Space, installed tea bytes, profile file and protected settings, signed stage/readback, consent/cancel PASS");
}
static enum po64_status pb_test_convert(void *ctx,const struct sp133_pm_package *p,uint64_t schema,
 const uint8_t *state,size_t bytes,uint64_t *portable_schema,const uint8_t **portable,size_t *n){
 unsigned *calls=ctx;(*calls)++;
 if(!p->bytes||!((schema==3&&bytes==6)||(schema==7&&bytes==5)))return PO64_DENIED;
 *portable_schema=schema;*portable=state;*n=bytes;return PO64_OK;
}
static void portable_catalog_review_test(struct usr_runtime *u,const struct sp133_catalog_binding *binding,
 const struct po64_row *receipt,struct sp133_restore_bytes *local){
 struct sp133_pm_package packages[2]={0};struct sp133_pm_window windows[2]={0};
 for(size_t i=0;i<2;i++){
  struct sp133_window w;assert(sp133_window_at(sp133_restore_reader,local,local->bytes,i,&w)==PO64_OK);
  struct nas133_entry e;assert(sp133_package_decode(local->data+w.id_at,(size_t)w.id_bytes,(struct nas133_binding){0},&e));
  memcpy(packages[i].digest,e.sha,32);packages[i].bytes=e.bytes;
  windows[i]=(struct sp133_pm_window){.kind=SP133_PM_PACKAGE,.flags=w.flags,.x=w.x,.y=w.y,.width=w.width,.height=w.height,
    .package=i+1,.schema=w.schema,.state=local->data+w.state_at,.state_bytes=(size_t)w.state_bytes};
 }
 size_t count=2;int cmp=memcmp(packages[0].digest,packages[1].digest,32);
 if(cmp>0){struct sp133_pm_package p=packages[0];packages[0]=packages[1];packages[1]=p;windows[0].package=2;windows[1].package=1;}
 if(!cmp){assert(packages[0].bytes==packages[1].bytes);count=1;windows[1].package=1;}
 struct sd64_key file=key(binding->profile,"Workspace-test.txt");struct po64_row file_row;
 assert(po64_create_file(&fs,snap(),&file,5,read_pkg,0,&file_row)==PO64_OK);
 struct sp133_pm_data data={.kind=SD64_FILE,.name_bytes=18,.name="Workspace-test.txt",.bytes=5};
 crypto_sha512(data.digest,pkg,5);
 struct sp133_pm_group g={SP133_PM_VERSION,packages,count,&data,1,windows,2};
 /* Same public contract for independently admitted exact packages; no
  * digest or title registry. Local-only schemas must fail closed. */
 struct sp133_pm_window declared[2]={windows[0],windows[1]};
 struct sp133_pm_group portable=g;portable.windows=declared;
 assert(sp133_pm_review(&portable,sp133_pp_provider,0)==PO64_DENIED);
 for(size_t i=0;i<2;i++){
  const uint8_t *state=0;size_t bytes=0;uint64_t schema=0;
  const struct sp133_pm_package *p=&packages[declared[i].package-1];
  assert(sp133_pp_convert(0,p,declared[i].schema,declared[i].state,declared[i].state_bytes,&schema,&state,&bytes)==PO64_DENIED);
  declared[i].schema=sty_space_portable_schema(declared[i].schema);
  assert(sty_space_portable_schema_valid(declared[i].schema));
  assert(sp133_pp_convert(0,p,declared[i].schema,declared[i].state,declared[i].state_bytes,&schema,&state,&bytes)==PO64_OK);
  assert(sp133_pp_review(0,&portable,p,&declared[i],schema,state,bytes)==PO64_OK);
  assert(sp133_pp_review(0,&portable,p,&declared[i],schema^1,state,bytes)==PO64_STALE);
  assert(sp133_pp_localize(0,&portable,p,&declared[i],&schema,&state,&bytes)==PO64_OK);
  assert(schema==declared[i].schema&&state==declared[i].state&&bytes==declared[i].state_bytes);
 }
 assert(sp133_pm_review(&portable,sp133_pp_provider,0)==PO64_OK);
 assert(!sty_space_portable_schema(0)&&!sty_space_portable_schema(STY_SPACE_PORTABLE_FLAG)&&!sty_space_portable_schema_valid(STY_SPACE_PORTABLE_FLAG));
 /* A declared profile reference is required in the actual group, not
  * merely in app bytes. Unknown path, malformed record and missing row
  * must refuse before any import or publication. */
 uint8_t ref_state[]={ 'S','T','Y','R','E','F','0','1',1,0,0,0,20,0,0,0,18,0,
  'W','o','r','k','s','p','a','c','e','-','t','e','s','t','.','t','x','t',0x42 };
 struct sp133_pm_window ref_window=declared[0];
 ref_window.schema=sty_space_portable_refs_schema(1);ref_window.state=ref_state;ref_window.state_bytes=sizeof ref_state;
 struct sp133_pm_group refs_group=portable;refs_group.windows=&ref_window;refs_group.window_count=1;
 assert(sp133_pm_review(&refs_group,sp133_pp_provider,0)==PO64_OK);
 struct sty_space_refs ref_cursor;const uint8_t *ref_path,*ref_payload;size_t ref_bytes,payload_bytes;
 assert(sty_space_refs_begin(ref_state,sizeof ref_state,&ref_cursor));
 assert(sty_space_refs_next(&ref_cursor,&ref_path,&ref_bytes)&&ref_bytes==20);
 assert(sty_space_refs_payload(&ref_cursor,&ref_payload,&payload_bytes)&&payload_bytes==1&&*ref_payload==0x42);
 refs_group.data_count=0;assert(sp133_pm_review(&refs_group,sp133_pp_provider,0)==PO64_DENIED);refs_group.data_count=1;
 ref_state[18]='X';assert(sp133_pm_review(&refs_group,sp133_pp_provider,0)==PO64_DENIED);ref_state[18]='W';
 ref_state[12]=255;assert(sp133_pm_review(&refs_group,sp133_pp_provider,0)==PO64_INVALID);ref_state[12]=20;
 assert(sp133_pm_review(&refs_group,sp133_pp_provider,0)==PO64_OK);
 puts("SPACE133 shared portable SDK schema and required profile file envelope: exact inventory, malformed and missing reference refusal PASS");
 /* An explicit additional package must match both digest and size.
  * Duplicate declarations share one canonical package record. */
 uint8_t dep_state[97]={'S','T','Y','R','E','F','0','3',0,0,0,0,2,0,0,0};
 for(size_t k=0;k<2;k++){
  memcpy(dep_state+16+40*k,packages[0].digest,32);
  for(unsigned j=0;j<8;j++)dep_state[48+40*k+j]=(uint8_t)(packages[0].bytes>>(8*j));
 }
 dep_state[96]=0x42;
 struct sp133_pm_window dep_window=declared[0];dep_window.package=1;
 dep_window.schema=sty_space_portable_refs_schema(1);dep_window.state=dep_state;dep_window.state_bytes=sizeof dep_state;
 struct sp133_pm_group dep_group=portable;dep_group.windows=&dep_window;dep_group.window_count=1;dep_group.package_count=1;
 assert(sp133_pm_review(&dep_group,sp133_pp_provider,0)==PO64_OK);
 assert(sty_space_refs_begin(dep_state,sizeof dep_state,&ref_cursor)&&ref_cursor.dependency_count==2);
 assert(sty_space_refs_payload(&ref_cursor,&ref_payload,&payload_bytes)&&payload_bytes==1&&*ref_payload==0x42);
 size_t dep_measured=0;
 assert(sp133_pp_dependencies(dep_window.schema,dep_state,sizeof dep_state,sp133_pb_measure_dependency,&dep_measured)==PO64_OK&&dep_measured==2);
 struct sp133_pm_package dep_rows[2]={0};struct sp133_pb dep_builder={.packages=dep_rows,.package_cap=2};
 assert(sp133_pp_dependencies(dep_window.schema,dep_state,sizeof dep_state,sp133_pb_insert_dependency,&dep_builder)==PO64_OK);
 assert(dep_builder.group.package_count==1&&!memcmp(dep_rows[0].digest,packages[0].digest,32)&&dep_rows[0].bytes==packages[0].bytes);
 dep_state[56]^=1;assert(sp133_pm_review(&dep_group,sp133_pp_provider,0)==PO64_DENIED);dep_state[56]^=1;
 dep_state[88]^=1;assert(sp133_pm_review(&dep_group,sp133_pp_provider,0)!=PO64_OK);dep_state[88]^=1;
 dep_state[12]=3;assert(!sty_space_refs_begin(dep_state,sizeof dep_state,&ref_cursor));
 assert(sp133_pm_review(&dep_group,sp133_pp_provider,0)==PO64_INVALID);dep_state[12]=2;
 assert(sp133_pm_review(&dep_group,sp133_pp_provider,0)==PO64_OK);
 assert(sp133_pp_closure(&dep_group)==PO64_OK);
 struct sp133_pm_package extra_packages[2]={0};
 extra_packages[0]=packages[0];extra_packages[1]=packages[0];
 memset(extra_packages[0].digest,0,32);extra_packages[0].digest[31]=1;
 memset(extra_packages[1].digest,0,32);extra_packages[1].digest[31]=2;
 dep_group.packages=extra_packages;dep_group.package_count=2;
 for(size_t k=0;k<2;k++)memcpy(dep_state+16+40*k,extra_packages[0].digest,32);
 assert(sp133_pp_closure(&dep_group)==PO64_DENIED);
 for(size_t k=0;k<2;k++)memcpy(dep_state+16+40*k,extra_packages[1].digest,32);
 assert(sp133_pp_closure(&dep_group)==PO64_OK);
 puts("SPACE133 explicit dependency SDK: exact package inventory, deduplication, malformed and missing dependency refusal PASS");
 uint8_t saved[1024];struct po64_row actual[1];struct sp133_pc_buffers buf={.local={saved,local->bytes,0},
   .package=scratch,.package_cap=sizeof scratch,.rows=actual,.row_count=1};
 struct sp133_pc_reviewed result={0};struct pc_fixture f={0};uint64_t sequence=snap().sequence;unsigned before=writes;
 assert(local->bytes<=sizeof saved);
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_OK);
 assert(f.calls==2&&writes==before&&result.sequence==sequence&&result.name.length==receipt->entry.key.length);
 assert(actual[0].entry.target==file_row.entry.target&&actual[0].revision==file_row.revision&&fs.namespace_root==binding->profile);
 assert(!memcmp(saved,local->data,local->bytes));
 struct sp133_pc_reviewed old=result;
 struct po64_row stale=*receipt;stale.revision++;buf.local.received=0;f.calls=0;
 assert(sp133_pc_review(&fs,u,binding,sequence,&stale,&g,&buf,pc_convert,&f,&result)==PO64_STALE&&!f.calls);
 buf.local.received=0;data.digest[0]^=1;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_STALE&&!f.calls);data.digest[0]^=1;
 buf.local.received=0;struct sp133_catalog_binding wrong=*binding;wrong.epoch++;
 assert(sp133_pc_review(&fs,u,&wrong,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_STALE&&!f.calls);
 buf.local.received=0;windows[1].x++;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_DENIED&&!f.calls);windows[1].x--;
 assert(writes==before&&!memcmp(&old,&result,sizeof result)&&fs.namespace_root==binding->profile);
 /* Real protected settings for the primary package from the batch;
  * choose its ordinal by the original first window. */
 struct sp133_pm_data scoped[3]={data,
  {.kind=SD64_DIRECTORY,.name_bytes=5,.name="prefs",.owner=windows[0].package,.area=NAC133_SETTINGS},
  {.parent=2,.kind=SD64_FILE,.name_bytes=6,.name="active",.bytes=7,.owner=windows[0].package,.area=NAC133_SETTINGS}};
 crypto_sha512(scoped[2].digest,(const uint8_t *)"updated",7);
 struct po64_row selected[3];uint8_t path[64];buf.rows=selected;buf.row_count=3;buf.path=path;buf.path_cap=sizeof path;
 buf.local.received=0;g.version=SP133_PM_VERSION_SCOPED;g.data=scoped;g.data_count=3;f.calls=0;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_OK&&f.calls==2&&writes==before);
 assert(selected[2].bytes==7&&selected[2].entry.key.parent==selected[1].entry.target);
 buf.local.received=0;f.calls=0;scoped[2].area=NAC133_DATA;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_INVALID&&!f.calls);
 scoped[2].area=NAC133_SETTINGS;scoped[2].digest[0]^=1;buf.local.received=0;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&result)==PO64_STALE&&!f.calls&&writes==before);
 scoped[2].digest[0]^=1;
 /* Derive the actual export composition from the protected saved row,
  * not the independent expected fixture arrays. One explicit dependency
  * duplicates an actual window package and must not add another copy. */
 struct job_test_memory build_mem={0};struct nas133_job_memory build_memory={&build_mem,job_alloc,job_release};
 struct sp133_pb builder={0};unsigned conversions=0;
 build_mem.refuse=true;
 assert(sp133_pb_prepare(&fs,u,binding,sequence,receipt,0,0,build_memory,pb_test_convert,&conversions,0,0,&builder)==PO64_FULL);
 assert(!build_mem.active&&!builder.prepared&&!conversions);build_mem.refuse=false;
 assert(sp133_pb_prepare(&fs,u,binding,sequence,receipt,0,0,build_memory,0,0,0,0,&builder)==PO64_DENIED&&!build_mem.active&&!builder.prepared);
 struct sp133_pm_package wrong_dep=packages[0];wrong_dep.bytes=wrong_dep.bytes==4097?4098:4097;
 assert(sp133_pb_prepare(&fs,u,binding,sequence,receipt,&wrong_dep,1,build_memory,pb_test_convert,&conversions,0,0,&builder)==PO64_INVALID);
 assert(!build_mem.active&&!builder.prepared&&!conversions);
 assert(sp133_pb_prepare(&fs,u,binding,sequence,receipt,packages,1,build_memory,pb_test_convert,&conversions,0,0,&builder)==PO64_OK);
 assert(sp133_pb_live(&fs,u,&builder)&&conversions==2&&builder.group.package_count==count&&builder.group.window_count==2&&writes==before);
 struct sp133_pm_group automatic;
 struct sp133_pb_inventory inventory={0};
 const uint8_t prefs_path[]={5,0,'p','r','e','f','s',6,0,'a','c','t','i','v','e'};
 struct sp133_pb_scoped_ref required_setting={windows[0].package,NAC133_SETTINGS,prefs_path,sizeof prefs_path};
 assert(sp133_pb_protected_refs(&fs,u,&builder,&required_setting,1,&inventory)==PO64_OK);
 assert(inventory.count==2&&inventory.rows[0].owner==windows[0].package&&inventory.rows[0].area==NAC133_SETTINGS);
 assert(inventory.rows[1].parent==1&&inventory.rows[1].bytes==7&&!memcmp(inventory.rows[1].digest,scoped[2].digest,64));
 assert(writes==before&&fs.namespace_root==binding->profile);sp133_pb_inventory_cancel(&inventory);
 required_setting.owner=0;assert(sp133_pb_protected_refs(&fs,u,&builder,&required_setting,1,&inventory)==PO64_INVALID&&!inventory.rows);
 required_setting.owner=windows[0].package;
 uint8_t own_state[]={'S','T','Y','R','E','F','0','2',1,0,0,0,1,0,0,0,15,0,0,0,5,0,'p','r','e','f','s',6,0,'a','c','t','i','v','e'};
 struct sp133_pm_window own_window=windows[0];own_window.schema=sty_space_portable_refs_schema(1);own_window.state=own_state;own_window.state_bytes=sizeof own_state;
 struct sp133_pm_group own_group=g;own_group.windows=&own_window;own_group.window_count=1;
 assert(sp133_pm_review(&own_group,sp133_pp_provider,0)==PO64_OK);
 own_state[12]=2;assert(sp133_pm_review(&own_group,sp133_pp_provider,0)==PO64_DENIED);
 own_state[12]=3;assert(sp133_pm_review(&own_group,sp133_pp_provider,0)==PO64_INVALID);
 own_state[12]=1;assert(sp133_pm_review(&own_group,sp133_pp_provider,0)==PO64_OK);
 puts("SPACE133 required scoped settings: exact owner, nested protected file digest and area refusal PASS");
 /* Shared Explorer path prefixes, canonical insertions before selected
  * rows, and preservation of existing package-owned parent references. */
 const uint8_t ab[]={1,0,'A',1,0,'B'},ac[]={1,0,'A',1,0,'C'},a_path[]={1,0,'A'};
 struct sp133_pm_window explorer[3]={
  {.kind=SP133_PM_EXPLORER,.schema=1,.width=1,.height=1,.state=ab,.state_bytes=sizeof ab},
  {.kind=SP133_PM_EXPLORER,.schema=1,.width=1,.height=1,.state=ac,.state_bytes=sizeof ac},
  {.kind=SP133_PM_EXPLORER,.schema=1,.width=1,.height=1,.state=a_path,.state_bytes=sizeof a_path}};
 struct sp133_pm_group synthetic=builder.group;
 synthetic.windows=explorer;synthetic.window_count=3;
 assert(sp133_pb_inventory_build(&synthetic,scoped,3,build_memory,0,0,&inventory)==PO64_OK);
 assert(inventory.count==6&&inventory.rows[0].name[0]=='A'&&inventory.rows[1].kind==SD64_FILE);
 assert(inventory.rows[2].name[0]=='B'&&inventory.rows[2].parent==1&&inventory.rows[3].name[0]=='C'&&inventory.rows[3].parent==1);
 assert(inventory.rows[4].owner==scoped[1].owner&&inventory.rows[5].parent==5&&!memcmp(inventory.rows[5].digest,scoped[2].digest,64));
 synthetic.data=inventory.rows;synthetic.data_count=inventory.count;
 assert(sp133_pm_review(&synthetic,0,0)==PO64_OK);
 sp133_pb_inventory_cancel(&inventory);
 struct sp133_pm_data blocked={.kind=SD64_FILE,.name_bytes=1,.name="A"};
 assert(sp133_pb_inventory_build(&synthetic,&blocked,1,build_memory,0,0,&inventory)==PO64_DENIED&&!inventory.rows&&!inventory.memory.allocate);
 build_mem.refuse=true;
 assert(sp133_pb_inventory_build(&synthetic,scoped,3,build_memory,0,0,&inventory)==PO64_FULL&&!inventory.rows&&!inventory.memory.allocate);
 build_mem.refuse=false;
 /* Build the actual profile file row from the provider's portable path,
  * not from precomputed fixture metadata. Repeated references deduplicate. */
 const uint8_t file_path[]={18,0,'W','o','r','k','s','p','a','c','e','-','t','e','s','t','.','t','x','t'};
 const uint8_t absent[]={1,0,'Z'};
 const struct sp133_pb_file_ref refs[2]={{file_path,sizeof file_path},{file_path,sizeof file_path}};
 const struct sp133_pb_file_ref missing={absent,sizeof absent};
 struct sp133_pm_data protected_only[2]={scoped[1],scoped[2]};
 protected_only[1].parent=1;
 assert(sp133_pb_group_refs(&fs,u,&builder,protected_only,2,&missing,1,pce_test_provider,0,0,0,&inventory,&automatic)!=PO64_OK);
 assert(!inventory.rows&&!inventory.memory.allocate&&writes==before);
 assert(sp133_pb_group_refs(&fs,u,&builder,scoped,3,refs,2,pce_test_provider,0,0,0,&inventory,&automatic)==PO64_OK);
 assert(automatic.data_count==3&&writes==before);
 sp133_pb_inventory_cancel(&inventory);
 /* The scoped mount must remain intact and the temporary grant must be
  * retired: the next ordinary protected catalog gate must succeed. */
 struct sp133_pc_reviewed after_refs={0};
 buf.local.received=0;f.calls=0;
 assert(sp133_pc_review(&fs,u,binding,sequence,receipt,&g,&buf,pc_convert,&f,&after_refs)==PO64_OK);
 assert(f.calls==2&&writes==before&&fs.namespace_root==binding->profile);
 assert(sp133_pb_group_refs(&fs,u,&builder,protected_only,2,refs,2,pce_test_provider,0,0,0,&inventory,&automatic)==PO64_OK);
 assert(automatic.data_count==3&&automatic.data[0].bytes==5&&automatic.data[2].parent==2);
 assert(!memcmp(automatic.data[0].digest,data.digest,64)&&writes==before);

 for(size_t i=0;i<count;i++)assert(!memcmp(automatic.packages[i].digest,packages[i].digest,32)&&automatic.packages[i].bytes==packages[i].bytes);
 for(size_t i=0;i<2;i++){
  const struct sp133_pm_window *v=&automatic.windows[i];assert(v->package==windows[i].package&&v->flags==windows[i].flags&&v->x==windows[i].x&&v->schema==windows[i].schema&&v->state_bytes==windows[i].state_bytes);
  assert(!memcmp(v->state,windows[i].state,v->state_bytes));
 }
 portable_catalog_export_test(u,binding,sequence,receipt,&automatic,&buf);
 assert(!sp133_pb_live(&fs,u,&builder));sp133_pb_inventory_cancel(&inventory);sp133_pb_cancel(&builder);
 assert(!build_mem.active&&build_mem.allocations==build_mem.releases);
 puts("SPACE133 automatic composition: exact saved catalog row, ordered windows, canonical unique package inventory, explicit portable conversion, export and retirement PASS");
 file_row=find(&file);assert(po64_change_file(&fs,snap(),&file_row,0)==PO64_OK);
 puts("SPACE133 scoped catalog: actual protected nested settings, package owner/area and digest refusal PASS");
 puts("SPACE133 portable catalog: protected saved row, actual installed packages and selected profile file, exact digest/revision, stale/foreign/geometry refusal PASS");
}
static void batch_roundtrip(struct nwc_service *channel,struct usr_runtime *u,struct sp133_exchanges *x,const struct nas133_live_call *a,const struct nas133_live_call *d){
 struct sp133_batch b={0};struct sp133_batch_spec spec[2]={{.owner=*a},{.owner=*d}};
 struct sp133_exchange_info info;struct sp133_live_state state={0};uint64_t unrelated=0;
 assert(sp133_exchange_begin(x,&fs,u,d,SP133_CAPTURE,0,0,0,0,&unrelated)==PO64_OK);
 assert(sp133_batch_begin(&b,x,&fs,u,SP133_CAPTURE,spec,2,100,10)==PO64_BUSY&&!b.members&&x->head&&x->head->id==unrelated&&!x->head->next);
 assert(sp133_exchange_cancel(x,unrelated));
 assert(sp133_batch_begin(&b,x,&fs,u,SP133_CAPTURE,spec,2,100,10)==PO64_OK);
 assert(sp133_batch_poll(&b,&fs,u,109)==PO64_BUSY&&sp133_batch_state(&b,&fs,u,0,&state)==PO64_BUSY&&!state.identity);
 assert(sp133_batch_poll(&b,&fs,u,110)==PO64_CANCELLED&&!b.members&&!x->head);
 assert(sp133_batch_begin(&b,x,&fs,u,SP133_CAPTURE,spec,2,200,10)==PO64_OK);
 assert(sp133_exchange_query(x,&fs,u,a,&info)==PO64_OK&&sp133_exchange_submit(x,&fs,u,a,info.id,1,(const uint8_t *)"draft",5)==PO64_OK);
 assert(sp133_exchange_query(x,&fs,u,d,&info)==PO64_OK&&sp133_exchange_reply(x,&fs,u,d,info.id,false)==PO64_OK);
 unsigned before=writes;assert(sp133_batch_poll(&b,&fs,u,201)==PO64_CANCELLED&&!x->head&&!b.members&&writes==before);
 /* Real window registry and protected Space catalog, not a byte-only mock. */
 struct nwc_service *ipc=channel;
 uint32_t first=0,second=0;
 assert(ws_open_app(u->windows,u->processes,a->pid,"Draft",(struct ws_bounds){10,20,400,300},&first)==WS_OK&&nwc_claim(ipc,a->pid,a->handle,a->root,first)==NWC_OK);
 assert(ws_open_app(u->windows,u->processes,d->pid,"Project",(struct ws_bounds){450,40,420,320},&second)==WS_OK&&nwc_claim(ipc,d->pid,d->handle,d->root,second)==NWC_OK);
 assert(ws_set_minimized(u->windows,d->pid,second,true)==WS_OK);
 struct nwc_task tasks[2];assert(nwc_task_lookup(ipc,first,&tasks[0])&&nwc_task_lookup(ipc,second,&tasks[1]));
 struct sp133_selection selection={u->selected_session,u->selection_epoch,tasks,2,2};uint32_t order[2]={first,second};
 struct sp133_capture_window windows[2];struct sp133_create_request req={0};
 struct sp133_batch_provider provider={&b,&fs,u,0,0};
 static const uint8_t name[]="batch-test",one[]={0,7,0xff,19,0,42},two[]={5,4,3,2,1};
 assert(sp133_batch_begin(&b,x,&fs,u,SP133_CAPTURE,spec,2,300,10)==PO64_OK);
 assert(sp133_exchange_query(x,&fs,u,a,&info)==PO64_OK&&sp133_exchange_submit(x,&fs,u,a,info.id,3,one,sizeof one)==PO64_OK);
 assert(sp133_batch_poll(&b,&fs,u,301)==PO64_BUSY);
 assert(sp133_batch_prepare_create(&provider,&fs,ipc,&selection,order,2,first,windows,2,name,sizeof name-1,&req)==PO64_BUSY&&!req.ready&&writes==before);
 assert(sp133_exchange_query(x,&fs,u,d,&info)==PO64_OK&&sp133_exchange_submit(x,&fs,u,d,info.id,7,two,sizeof two)==PO64_OK);
 assert(sp133_batch_poll(&b,&fs,u,302)==PO64_OK);
 selection.count=1;assert(sp133_batch_prepare_create(&provider,&fs,ipc,&selection,order,1,first,windows,2,name,sizeof name-1,&req)==PO64_STALE&&!req.ready);selection.count=2;
 assert(sp133_batch_prepare_create(&provider,&fs,ipc,&selection,order,2,first,windows,2,name,sizeof name-1,&req)==PO64_OK&&req.ready);
 assert(windows[0].flags==SP133_FOCUSED&&windows[1].flags==SP133_MINIMIZED&&writes==before);
 struct po64_row receipt={0};assert(sp133_create_scoped_commit_row(&fs,u,&req,true,&receipt)==PO64_OK&&receipt.entry.target&&!req.ready);
 sp133_batch_cancel(&b);assert(!b.members&&!x->head);
 assert(ws_close_app(u->windows,a->pid,first)==WS_OK&&ws_close_app(u->windows,d->pid,second)==WS_OK);(void)nwc_reconcile(ipc);
 /* Reload the actual durable disk and re-restrict the authenticated profile. */
 uint64_t parent=fs.namespace_parent,profile=fs.namespace_root,account=fs.namespace_account;uint32_t sid=u->selected_session;
 cold();assert(po132_restrict_profile(&fs,profile,parent,account,sid)==PO64_OK);
 struct sp133_catalog_binding binding;assert(sp133_catalog_bind(&fs,u,&binding)==PO64_OK);
 uint8_t envelope[1024];struct batch_snapshot read={.row=receipt,.bytes={envelope,(size_t)receipt.bytes,0}};assert(receipt.bytes<=sizeof envelope);
 assert(sp133_catalog_scoped_query(&fs,u,&binding,snap().sequence,batch_read,&read)==PO64_OK&&read.bytes.received==read.bytes.bytes);
 struct sp133_manifest manifest;assert(sp133_verify(sp133_restore_reader,&read.bytes,read.bytes.bytes,&manifest)==PO64_OK&&manifest.count==2);
 portable_catalog_review_test(u,&binding,&receipt,&read.bytes);
 struct sp133_mixed_item plan[2];size_t planned=99;struct batch_review_fixture reviewer={u,0,2};
 assert(sp133_mixed_restore_plan(&fs,u,&read.bytes,plan,2,&planned,batch_package_review,&reviewer)==PO64_DENIED&&planned==99&&reviewer.calls==2);
 reviewer.calls=reviewer.refuse=0;
 assert(sp133_mixed_restore_plan(&fs,u,&read.bytes,plan,1,&planned,batch_package_review,&reviewer)==PO64_FULL&&!reviewer.calls&&planned==99);
 assert(sp133_mixed_restore_plan(&fs,u,&read.bytes,plan,2,&planned,batch_package_review,&reviewer)==PO64_OK&&planned==2&&reviewer.calls==2);
 struct sp133_batch_spec apply[2]={0};struct sp133_package_id identity[2];uint32_t newpid[2];
 for(size_t i=0;i<2;i++){
  struct sp133_window w;assert(sp133_window_at(sp133_restore_reader,&read.bytes,read.bytes.bytes,i,&w)==PO64_OK&&w.id_bytes==sizeof identity[i].bytes);
  assert(plan[i].view.provider==1&&plan[i].view.state==envelope+w.state_at&&plan[i].view.schema==w.schema&&plan[i].view.flags==w.flags);
  identity[i]=plan[i].identity;assert(!memcmp(identity[i].bytes,envelope+w.id_at,sizeof identity[i].bytes));
  struct nas133_binding actor={account,profile,u->selection_epoch,sid};struct nas133_entry e;struct nta133_review review;size_t n=0;
  assert(sp133_package_decode(identity[i].bytes,sizeof identity[i].bytes,actor,&e));
  assert(sp133_package_review(&fs,u,actor,identity[i].bytes,sizeof identity[i].bytes,scratch,sizeof scratch,&review,&n)==PO64_OK&&n==e.bytes);
  struct pr_admission admission={PR_NATIVE_USER,0,500+i,0x60000+4096*i,4096,"Restored batch member"};
  assert(pr_admit(u->processes,&admission,&newpid[i])==PR_OK&&usr_bind(u,sid,newpid[i],admission.scheduler_handle)==USR_OK&&usr_record_package(u,newpid[i],admission.scheduler_handle,admission.page_root,e.sha,e.bytes)==USR_OK);
  apply[i]=(struct sp133_batch_spec){.owner={newpid[i],admission.scheduler_handle,admission.page_root,u->selection_epoch},.package=&identity[i],.schema=w.schema,.state=envelope+w.state_at,.bytes=(size_t)w.state_bytes};
  assert(w.flags==(i?SP133_MINIMIZED:SP133_FOCUSED)&&w.x==(i?450:10)&&w.schema==(i?7u:3u));
 }
 assert(sp133_batch_begin(&b,x,&fs,u,SP133_APPLY,apply,2,400,10)==PO64_OK);
 for(size_t i=0;i<2;i++){
  uint8_t restored[16];const struct nas133_live_call *c=&apply[i].owner;
  assert(sp133_exchange_query(x,&fs,u,c,&info)==PO64_OK&&info.schema==apply[i].schema);
  assert(sp133_exchange_read(x,&fs,u,c,info.id,0,restored,info.bytes)==PO64_OK&&info.bytes==(i?sizeof two:sizeof one)&&!memcmp(restored,i?two:one,info.bytes));
  assert(sp133_exchange_reply(x,&fs,u,c,info.id,true)==PO64_OK);
  assert(sp133_batch_poll(&b,&fs,u,401+i)==(i?PO64_OK:PO64_BUSY));
 }
 sp133_batch_cancel(&b);assert(!x->head);
 for(size_t i=0;i<2;i++)assert(pr_transition(u->processes,newpid[i],apply[i].owner.handle,PR_EXITED)==PR_OK);
 (void)usr_reconcile(u);for(size_t i=0;i<2;i++)assert(pr_reap(u->processes,newpid[i],apply[i].owner.handle)==PR_OK);
 assert(sp133_catalog_scoped_query(&fs,u,&binding,snap().sequence,batch_delete,&receipt)==PO64_OK);
 puts("SPACE133 batch: whole group, timeout/refusal/partial-start rollback, protected catalog cold read and fresh package apply PASS");
}
static void live_data_test(struct usr_runtime *u,const struct nas133_entry *ae,const struct nas133_entry *de){
 uint32_t sid=u->selected_session,app=0,dep=0,child=0;uint64_t epoch=u->selection_epoch;
 struct pr_admission spec={PR_NATIVE_USER,0,410,0x51000,4096,"Unknown external"};
 assert(pr_admit(u->processes,&spec,&app)==PR_OK&&usr_bind(u,sid,app,410)==USR_OK);
 struct nas133_live_call call={app,410,0x51000,epoch};
 struct usr_package_identity identity;struct usr_principal who;
 uint8_t out[16];struct nac133_data_version v={0};
 #define LR(c,allow) nas133_live_data_read(&fs,u,c,NAC133_DATA,(const uint8_t *)"document.txt",12,0,out,sizeof out,allow,&v)
 #define LW(c,allow) nas133_live_data_write(&fs,u,c,NAC133_DATA,(const uint8_t *)"live.txt",8,0,0,(const uint8_t *)"live",4,allow)
 assert(LR(&call,true)==PO64_DENIED&&!v.id);
 struct sp133_package_id checkpoint={0},other_checkpoint={0};struct sp133_live_state state={0};
 static const uint8_t checkpoint_data[]={0,7,0xff,19,0,42};
 assert(sp133_package_capture(&fs,u,&call,3,checkpoint_data,sizeof checkpoint_data,&checkpoint,&state)==PO64_DENIED&&!state.identity);
 assert(usr_record_package(u,app,410,0x52000,ae->sha,ae->bytes)==USR_DENIED);
 assert(usr_record_package(u,app,410,0x51000,ae->sha,ae->bytes)==USR_OK);
 assert(usr_record_package(u,app,410,0x51000,de->sha,de->bytes)==USR_BUSY);
 assert(usr_resolve_package(u,app,410,0x51000,&identity,&who)==USR_OK&&identity.bytes==ae->bytes&&!memcmp(identity.sha,ae->sha,32)&&who.session_id==sid);
 unsigned checkpoint_writes=writes;struct po64_snapshot checkpoint_snapshot=snap();
 assert(sp133_package_capture(&fs,u,&call,0,checkpoint_data,sizeof checkpoint_data,&checkpoint,&state)==PO64_INVALID&&!state.identity);
 assert(sp133_package_capture(&fs,u,&call,3,checkpoint_data,sizeof checkpoint_data,&checkpoint,&state)==PO64_OK);
 assert(state.identity==checkpoint.bytes&&state.identity_bytes==SP133_PACKAGE_ID_BYTES&&state.schema==3&&state.state==checkpoint_data&&state.state_bytes==sizeof checkpoint_data);
 assert(writes==checkpoint_writes&&po64_snapshot_available(&fs,checkpoint_snapshot));
 struct nas133_entry decoded={0};assert(sp133_package_decode(state.identity,state.identity_bytes,ae->actor,&decoded)&&decoded.bytes==ae->bytes&&!memcmp(decoded.sha,ae->sha,32));
 struct nta133_review reviewed;size_t reviewed_bytes=0;
 assert(sp133_package_review(&fs,u,ae->actor,checkpoint.bytes,sizeof checkpoint.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)==PO64_OK);
 assert(reviewed_bytes==ae->bytes&&!memcmp(reviewed.package_sha,ae->sha,32)&&writes==checkpoint_writes);
 struct sp133_package_id bad=checkpoint;bad.bytes[4]='A';reviewed_bytes=123;
 assert(sp133_package_review(&fs,u,ae->actor,bad.bytes,sizeof bad.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)==PO64_INVALID&&reviewed_bytes==123);
 bad=checkpoint;bad.bytes[4]=bad.bytes[4]=='0'?'1':'0';
 assert(sp133_package_review(&fs,u,ae->actor,bad.bytes,sizeof bad.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)!=PO64_OK&&reviewed_bytes==123);
 struct nas133_entry wrong_size=*ae;wrong_size.bytes++;assert(sp133_package_encode(&wrong_size,&bad));
 assert(sp133_package_review(&fs,u,ae->actor,bad.bytes,sizeof bad.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)!=PO64_OK&&reviewed_bytes==123);
 struct nas133_binding wrong_actor=ae->actor;wrong_actor.account++;
 assert(sp133_package_review(&fs,u,wrong_actor,checkpoint.bytes,sizeof checkpoint.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)!=PO64_OK&&reviewed_bytes==123);
 assert(writes==checkpoint_writes);
 memset(out,0xa5,sizeof out);assert(LR(&call,false)==PO64_DENIED&&!v.id);for(size_t i=0;i<sizeof out;i++)assert(!out[i]);
 assert(LW(&call,false)==PO64_DENIED);
 assert(LR(&call,true)==PO64_OK&&v.bytes==10&&!memcmp(out,"owner data",10));assert(LW(&call,true)==PO64_OK);
 struct nas133_live_call forged=call;forged.root+=4096;assert(LR(&forged,true)==PO64_DENIED);forged=call;forged.handle++;assert(LR(&forged,true)==PO64_DENIED);
 spec.scheduler_handle=411;spec.page_root=0x52000;assert(pr_admit(u->processes,&spec,&dep)==PR_OK&&usr_bind(u,sid,dep,411)==USR_OK);
 assert(usr_record_package(u,dep,411,0x52000,de->sha,de->bytes)==USR_OK);
 struct nas133_live_call d={dep,411,0x52000,epoch};assert(LR(&d,true)==PO64_DENIED&&LW(&d,true)==PO64_DENIED);
 assert(sp133_package_capture(&fs,u,&d,9,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_OK);
 assert(memcmp(checkpoint.bytes,other_checkpoint.bytes,sizeof checkpoint.bytes)&&sp133_package_decode(state.identity,state.identity_bytes,de->actor,&decoded)&&!memcmp(decoded.sha,de->sha,32)&&state.schema==9);
 assert(sp133_package_capture(&fs,u,&forged,3,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_DENIED);
 spec.parent_pid=app;spec.scheduler_handle=412;spec.page_root=0x53000;assert(pr_admit(u->processes,&spec,&child)==PR_OK&&usr_bind(u,sid,child,412)==USR_OK);
 struct nas133_live_call c={child,412,0x53000,epoch};assert(LR(&c,true)==PO64_DENIED);
 assert(sp133_package_capture(&fs,u,&c,3,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_DENIED);
 assert(usr_lock(u)==USR_OK);assert(LR(&call,true)==PO64_DENIED);assert(usr_select(u,sid)==USR_OK);
 assert(LR(&call,true)==PO64_DENIED);
 assert(sp133_package_capture(&fs,u,&call,3,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_DENIED);
 assert(sp133_package_review(&fs,u,ae->actor,checkpoint.bytes,sizeof checkpoint.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)!=PO64_OK);
 call.epoch=u->selection_epoch;assert(LR(&call,true)==PO64_OK);
 struct nas133_binding fresh=ae->actor;fresh.epoch=call.epoch;
 assert(sp133_package_review(&fs,u,fresh,checkpoint.bytes,sizeof checkpoint.bytes,scratch,sizeof scratch,&reviewed,&reviewed_bytes)==PO64_OK&&reviewed_bytes==ae->bytes);
 assert(sp133_package_capture(&fs,u,&call,3,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_OK&&!memcmp(checkpoint.bytes,other_checkpoint.bytes,sizeof checkpoint.bytes));
 d.epoch=call.epoch;queued_data_test(u,&call,&d);d.epoch=call.epoch;
 job_pool_test_start();struct job_test_memory xm={0};struct sp133_exchanges x={.memory={&xm,job_alloc,job_release}};
 uint64_t save=0,peer=0,restore=0;struct sp133_exchange_info info={0};struct sp133_live_state result={0};
 static uint8_t payload[131073];for(size_t i=0;i<sizeof payload;i++)payload[i]=(uint8_t)(i*13u+5u);
 unsigned exchange_writes=writes,exchange_reads=reads;
 assert(sp133_exchange_begin(&x,&fs,u,&call,SP133_CAPTURE,0,0,0,0,&save)==PO64_OK&&save);
 assert(sp133_exchange_begin(&x,&fs,u,&call,SP133_CAPTURE,0,0,0,0,&peer)==PO64_BUSY&&!peer);
 assert(sp133_exchange_begin(&x,&fs,u,&d,SP133_CAPTURE,0,0,0,0,&peer)==PO64_OK&&peer!=save);
 assert(sp133_exchange_submit(&x,&fs,u,&call,save,3,payload,sizeof payload)==PO64_STALE);
 assert(sp133_exchange_query(&x,&fs,u,&call,&info)==PO64_OK&&info.id==save&&info.mode==SP133_CAPTURE);
 assert(sp133_exchange_submit(&x,&fs,u,&d,save,3,payload,sizeof payload)==PO64_STALE);
 assert(sp133_exchange_result(&x,&fs,u,&call,save,&result)==PO64_BUSY&&!result.identity);
 xm.refuse=true;assert(sp133_exchange_submit(&x,&fs,u,&call,save,3,payload,sizeof payload)==PO64_FULL);xm.refuse=false;
 assert(sp133_exchange_submit(&x,&fs,u,&call,save,3,payload,sizeof payload)==PO64_OK);
 assert(sp133_exchange_submit(&x,&fs,u,&call,save,3,payload,sizeof payload)==PO64_STALE);
 payload[0]^=0xff;assert(sp133_exchange_result(&x,&fs,u,&call,save,&result)==PO64_OK&&result.schema==3&&result.state_bytes==sizeof payload&&result.state[0]==5);
 assert(sp133_exchange_query(&x,&fs,u,&d,&info)==PO64_OK&&info.id==peer);
 assert(sp133_exchange_reply(&x,&fs,u,&d,peer,true)==PO64_INVALID);
 assert(sp133_exchange_reply(&x,&fs,u,&d,peer,false)==PO64_OK&&sp133_exchange_result(&x,&fs,u,&d,peer,&state)==PO64_CANCELLED);
 assert(sp133_exchange_cancel(&x,peer));
 struct sp133_package_id exact;memcpy(exact.bytes,result.identity,sizeof exact.bytes);
 assert(sp133_exchange_begin(&x,&fs,u,&d,SP133_APPLY,&exact,3,result.state,result.state_bytes,&restore)==PO64_DENIED&&!restore);
 /* Fresh admission of the same installed package, with no inherited state. */
 uint32_t next=0;struct pr_admission next_spec={PR_NATIVE_USER,0,419,0x59000,4096,"Restored package"};
 assert(pr_admit(u->processes,&next_spec,&next)==PR_OK&&usr_bind(u,sid,next,419)==USR_OK&&usr_record_package(u,next,419,0x59000,ae->sha,ae->bytes)==USR_OK);
 struct nas133_live_call fresh_call={next,419,0x59000,u->selection_epoch};
 assert(sp133_exchange_begin(&x,&fs,u,&fresh_call,SP133_APPLY,&exact,3,result.state,result.state_bytes,&restore)==PO64_OK&&restore>save);
 assert(sp133_exchange_cancel(&x,save));
 assert(sp133_exchange_query(&x,&fs,u,&fresh_call,&info)==PO64_OK&&info.id==restore&&info.schema==3&&info.bytes==sizeof payload&&info.mode==SP133_APPLY);
 assert(sp133_exchange_reply(&x,&fs,u,&fresh_call,restore,true)==PO64_INVALID);
 assert(sp133_exchange_read(&x,&fs,u,&call,restore,0,payload,1)==PO64_STALE);
 assert(sp133_exchange_read(&x,&fs,u,&fresh_call,restore,1,payload,1)==PO64_INVALID);
 assert(sp133_exchange_read(&x,&fs,u,&fresh_call,restore,0,payload,65536)==PO64_OK);
 assert(sp133_exchange_read(&x,&fs,u,&fresh_call,restore,65536,payload+65536,sizeof payload-65536)==PO64_OK);
 for(size_t i=0;i<sizeof payload;i++)assert(payload[i]==(uint8_t)(i*13u+5u));
 assert(sp133_exchange_reply(&x,&fs,u,&fresh_call,restore,true)==PO64_OK&&sp133_exchange_result(&x,&fs,u,&fresh_call,restore,&result)==PO64_OK);
 assert(sp133_exchange_cancel(&x,restore)&&!sp133_exchange_cancel(&x,restore));
 /* Exercise the same wire adapter used by the installed continuation, with
  * a bounded mock private buffer and the real catalog/owner registry. */
 static struct space_wire_fixture wire;struct sp133_wire_memory wm={&wire,space_wire_access};
 uint64_t wire_id=0,value=0;struct sty_space_info wi;struct sty_space_transfer wt={STY_SPACE_VERSION,7,128,sizeof payload};
 assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_QUERY,0,1,sizeof wi,&value)==PO64_STALE&&!value);
 assert(sp133_exchange_begin(&x,&fs,u,&call,SP133_CAPTURE,0,0,0,0,&wire_id)==PO64_OK);
 memcpy(wire.bytes+64,&wt,sizeof wt);memcpy(wire.bytes+128,payload,sizeof payload);
 assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_SUBMIT,wire_id,64,sizeof wt,&value)==PO64_STALE&&!value);
 wire.reject_write=true;assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_QUERY,0,1,sizeof wi,&value)==PO64_INVALID&&!value);wire.reject_write=false;
 assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_SUBMIT,wire_id,64,sizeof wt,&value)==PO64_STALE);
 assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_QUERY,0,1,sizeof wi,&value)==PO64_OK&&value==wire_id);
 memcpy(&wi,wire.bytes+1,sizeof wi);assert(sty_space_info_valid(&wi)&&wi.request==wire_id&&wi.mode==STY_SPACE_CAPTURE);
 assert(sp133_wire_call(&x,&fs,u,&d,wm,STY_SPACE_SUBMIT,wire_id,64,sizeof wt,&value)==PO64_STALE);
 wt.address=UINT64_MAX;memcpy(wire.bytes+64,&wt,sizeof wt);assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_SUBMIT,wire_id,64,sizeof wt,&value)==PO64_INVALID);
 wt.address=128;memcpy(wire.bytes+64,&wt,sizeof wt);assert(sp133_wire_call(&x,&fs,u,&call,wm,STY_SPACE_SUBMIT,wire_id,64,sizeof wt,&value)==PO64_OK&&value==sizeof payload);
 assert(sp133_exchange_result(&x,&fs,u,&call,wire_id,&result)==PO64_OK&&result.schema==7&&!memcmp(result.state,payload,sizeof payload));
 assert(sp133_exchange_begin(&x,&fs,u,&fresh_call,SP133_APPLY,&exact,7,result.state,result.state_bytes,&restore)==PO64_OK);
 assert(sp133_exchange_cancel(&x,wire_id));
 assert(sp133_wire_call(&x,&fs,u,&fresh_call,wm,STY_SPACE_QUERY,0,1,sizeof wi,&value)==PO64_OK&&value==restore);
 memcpy(&wi,wire.bytes+1,sizeof wi);assert(sty_space_info_valid(&wi)&&wi.mode==STY_SPACE_APPLY&&wi.schema==7&&wi.bytes==sizeof payload);
 assert(sp133_wire_call(&x,&fs,u,&fresh_call,wm,STY_SPACE_REPLY,restore,1,0,&value)==PO64_INVALID);
 memset(wire.bytes+128,0,sizeof payload);wt.position=0;memcpy(wire.bytes+64,&wt,sizeof wt);
 wire.reject_write=true;assert(sp133_wire_call(&x,&fs,u,&fresh_call,wm,STY_SPACE_READ,restore,64,sizeof wt,&value)==PO64_INVALID&&!value);wire.reject_write=false;
 assert(sp133_wire_call(&x,&fs,u,&fresh_call,wm,STY_SPACE_READ,restore,64,sizeof wt,&value)==PO64_OK&&value==sizeof payload&&!memcmp(wire.bytes+128,payload,sizeof payload));
 assert(sp133_wire_call(&x,&fs,u,&fresh_call,wm,STY_SPACE_REPLY,restore,1,0,&value)==PO64_OK&&sp133_exchange_result(&x,&fs,u,&fresh_call,restore,&result)==PO64_OK);
 assert(sp133_exchange_cancel(&x,restore));
 puts("SPACE133 wire adapter: exact request, real catalog owners, private copy, retry after copy refusal and complete apply PASS");
 assert(sp133_exchange_begin(&x,&fs,u,&fresh_call,SP133_CAPTURE,0,0,0,0,&restore)==PO64_OK);
 assert(sp133_exchange_query(&x,&fs,u,&fresh_call,&info)==PO64_OK&&sp133_exchange_submit(&x,&fs,u,&fresh_call,restore,1,0,0)==PO64_OK);
 assert(pr_transition(u->processes,next,419,PR_EXITED)==PR_OK&&sp133_exchange_reconcile(&x,&fs,u)==1);
 (void)usr_reconcile(u);assert(pr_reap(u->processes,next,419)==PR_OK);
 assert(sp133_exchange_begin(&x,&fs,u,&call,SP133_CAPTURE,0,0,0,0,&save)==PO64_OK);
 assert(usr_lock(u)==USR_OK&&sp133_exchange_reconcile(&x,&fs,u)==1&&!x.head&&!xm.active&&xm.allocations==xm.releases);
 assert(usr_select(u,sid)==USR_OK);call.epoch=d.epoch=u->selection_epoch;
 assert(!job_bank.capacity&&cap133_pool_audit(&job_bank)&&writes==exchange_writes&&reads==exchange_reads);
 batch_roundtrip(&batch_channel,u,&x,&call,&d);assert(!x.head&&!xm.active&&xm.allocations==xm.releases&&!job_bank.capacity&&cap133_pool_audit(&job_bank));
 puts("SPACE133 logical state exchange: exact owner, private 131073-byte capture and apply, refusal, replay, stale epoch, retirement, allocation failure and cleanup PASS");
 assert(pr_transition(u->processes,child,412,PR_EXITED)==PR_OK&&pr_transition(u->processes,dep,411,PR_EXITED)==PR_OK&&pr_transition(u->processes,app,410,PR_EXITED)==PR_OK);
 assert(LR(&call,true)==PO64_DENIED);
 assert(sp133_package_capture(&fs,u,&call,3,checkpoint_data,sizeof checkpoint_data,&other_checkpoint,&state)==PO64_DENIED);
 (void)usr_reconcile(u);
 assert(pr_reap(u->processes,child,412)==PR_OK&&pr_reap(u->processes,dep,411)==PR_OK&&pr_reap(u->processes,app,410)==PR_OK);
 #undef LR
 #undef LW
 puts("SPACE133 installed package checkpoint binding: distinct exact packages, schema and opaque bytes, read-only verified review, invalid identity/size/actor/epoch and child/retired owner refusal PASS");
 puts("CAPSULE133 verified live package association: exact PID/handle/root/epoch, no child inheritance, immutable digest, separate approval, real data read/write, dependency and retired caller refusal PASS");
}
static enum po64_status queued_failed_write(struct usr_runtime *u,const struct nas133_entry *ae,struct nac133_data_version old){
 uint32_t pid=0,sid=u->selected_session;struct pr_admission spec={PR_NATIVE_USER,0,413,0x54000,4096,"External fault test"};
 assert(pr_admit(u->processes,&spec,&pid)==PR_OK&&usr_bind(u,sid,pid,413)==USR_OK&&usr_record_package(u,pid,413,0x54000,ae->sha,ae->bytes)==USR_OK);
 struct nas133_live_call call={pid,413,0x54000,u->selection_epoch};
 job_pool_test_start();
 struct job_test_memory m={0};struct job_test_gate g={0};struct nas133_jobs q={0};
 struct nas133_job_info info;struct nac133_data_version v={0};enum po64_status rc=PO64_OK;uint64_t id=0;
 assert(nas133_jobs_start(&q,&fs,u,(struct nas133_job_memory){&m,job_alloc,job_release})==PO64_OK);
 assert(nas133_job_submit(&q,&call,NAS133_JOB_WRITE,NAC133_SETTINGS,(const uint8_t *)"prefs/active",12,0,old.id,old.revision,(const uint8_t *)"bad",3,&id)==PO64_OK);
 assert(nas133_job_review(&q,id,&info)==PO64_OK&&nas133_job_decide(&q,id,true)==PO64_OK);
 fail=writes+1;
 assert(nas133_jobs_pump(&q,job_gate,job_rebound,&g)&&!nas133_jobs_pump(&q,job_gate,job_rebound,&g));
 assert(nas133_job_take(&q,&call,id,0,0,&v,&rc)==PO64_OK&&(rc==PO64_IO||rc==PO64_UNCERTAIN)&&!m.active);
 assert(pr_transition(u->processes,pid,413,PR_EXITED)==PR_OK);(void)usr_reconcile(u);assert(pr_reap(u->processes,pid,413)==PR_OK);
 puts("CAPSULE133 queued write failure: terminal failure/uncertain receipt, no retry, released private allocation PASS");return rc;
}
static uint8_t exported[2*NTP105_MAX_PACKAGE+20000],selected_data[9001];
static size_t exported_n;static bool export_stop,export_fail;static unsigned signatures;
static struct sd64_key exported_key;
static struct sc133_manifest exported_manifest;
static uint8_t exported_primary_sha[32],exported_dependency_sha[32];
static bool export_stage_write(void *ctx,uint64_t off,const uint8_t *p,size_t n){(void)ctx;
 if(export_fail||off>sizeof exported||n>sizeof exported-off)return false;
 memcpy(exported+off,p,n);if(off+n>exported_n)exported_n=(size_t)(off+n);return true;
}
static bool export_stage_read(void *ctx,uint64_t off,uint8_t *p,size_t n){(void)ctx;
 if(off>exported_n||n>exported_n-off)return false;
 memcpy(p,exported+off,n);return true;
}
static bool export_stage_sign(void *ctx,const uint8_t h[SC133_SIGNED],uint8_t sig[64]){(void)ctx;signatures++;crypto_ed25519_sign(sig,capsule_secret,h,SC133_SIGNED);return true;}
static bool export_stage_cancel(void *ctx){(void)ctx;return export_stop;}
static uint8_t portable_archive[NTP105_MAX_PACKAGE+4096],portable_public[32];
static size_t portable_n;static struct sd64_key portable_key;static struct sc133_manifest portable_manifest;
static bool portable_stage_write(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;
 if(export_fail||at>sizeof portable_archive||n>sizeof portable_archive-at)return false;
 memcpy(portable_archive+at,p,n);if(at+n>portable_n)portable_n=(size_t)(at+n);return true;
}
static bool portable_stage_read(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;
 if(at>portable_n||n>portable_n-at)return false;
 memcpy(p,portable_archive+at,n);return true;
}
struct entropy_fixture {unsigned calls;bool fail,zero;};
static bool test_entropy(void *ctx,uint8_t *out,size_t n){struct entropy_fixture *e=ctx;assert(n==32);e->calls++;
 memset(out,e->zero?0:e->calls,n);return !e->fail;
}
static void portable_export_test(struct usr_runtime *u,const struct nas133_entry *app,const struct sc133_export_file *pref){
 struct sc133_export_stage stage={0,0,portable_stage_write,portable_stage_read,0,export_stage_cancel};
 struct entropy_fixture entropy={0};struct sc133_manifest m={0};uint8_t pk[32]={0},old[32];unsigned before=writes;
 #define PORT(yes) sc133_export_installed_portable(&fs,u,snap(),app,1,pref,1,&stage,test_entropy,&entropy,scratch,sizeof scratch,yes,&m,pk)
 assert(PORT(false)==PO64_DENIED&&!entropy.calls&&!portable_n&&!m.records);
 entropy.fail=true;assert(PORT(true)==PO64_BUSY&&entropy.calls==1&&!portable_n&&!m.records);entropy.fail=false;
 entropy.zero=true;assert(PORT(true)==PO64_BUSY&&!portable_n&&!m.records);entropy.zero=false;
 export_stop=true;assert(PORT(true)==PO64_CANCELLED&&!portable_n&&!m.records);export_stop=false;
 struct sc133_export_measurement measure={0};
 assert(sc133_export_measure(app,1,pref,1,true,&measure)==PO64_OK&&measure.records==2&&measure.package_scratch==app->bytes);
 struct sc133_export_file huge=*pref;huge.row.bytes=UINT64_MAX;struct sc133_export_measurement sentinel=measure;
 assert(sc133_export_measure(app,1,&huge,1,true,&sentinel)==PO64_FULL&&!memcmp(&sentinel,&measure,sizeof measure));
 huge=*pref;huge.row.bytes=UINT64_C(1)<<34;
 assert(sc133_export_measure(app,1,&huge,1,true,&sentinel)==PO64_OK&&sentinel.package_scratch==app->bytes&&sentinel.archive_bytes>huge.row.bytes);
 huge.row.entry.key.length=0;sentinel=measure;
 assert(sc133_export_measure(app,1,&huge,1,true,&sentinel)==PO64_INVALID&&!memcmp(&sentinel,&measure,sizeof measure));
 assert(PORT(true)==PO64_OK&&m.format==2&&m.records==2&&portable_n==SC133_HEADER+m.bytes+SC133_PUBLIC_KEY);
 assert(measure.archive_bytes==portable_n&&measure.payload_bytes==m.bytes);
 memcpy(old,pk,32);portable_n=0;assert(PORT(true)==PO64_OK&&memcmp(old,pk,32));
 assert(writes==before);memcpy(portable_public,pk,32);portable_manifest=m;
 assert(sc133_candidate_key(portable_stage_read,0,portable_n,old)==SC133_OK&&!memcmp(old,pk,32));
 assert(sc133_verify(portable_stage_read,0,portable_n,pk,&m)==SC133_OK);
 uint8_t wrong[32]={1};assert(sc133_verify(portable_stage_read,0,portable_n,wrong,&m)==SC133_AUTH);
 portable_archive[portable_n-1]^=1;assert(sc133_verify(portable_stage_read,0,portable_n,pk,&m)==SC133_AUTH);portable_archive[portable_n-1]^=1;
 portable_archive[SC133_HEADER+SC133_RECORD]^=1;assert(sc133_verify(portable_stage_read,0,portable_n,pk,&m)==SC133_AUTH);portable_archive[SC133_HEADER+SC133_RECORD]^=1;
 assert(sc133_candidate_key(portable_stage_read,0,portable_n-1,old)==SC133_INVALID);
 /* The untrusted embedded key is never admitted if it is low-order. */
 memcpy(portable_archive+portable_n-32,wrong,32);
 assert(sc133_candidate_key(portable_stage_read,0,portable_n,old)==SC133_AUTH);
 assert(sc133_verify(portable_stage_read,0,portable_n,wrong,&m)==SC133_AUTH);
 memcpy(portable_archive+portable_n-32,pk,32);
 portable_key=key(app->actor.profile,"OneFile.capsule");struct po64_row published={0};
 assert(sc133_publish_exact(&fs,snap(),&portable_key,portable_stage_read,0,portable_n,pk,&portable_manifest,0,0,&published)==PO64_OK&&published.bytes==portable_n);
 #undef PORT
 puts("CAPSULE133 portable v2 export: no external signer, entropy refusal, fresh one-use keys, embedded public key, wrong pin and tamper refusal, exact atomic publication PASS");
}
static bool read_selected(void *ctx,uint64_t off,uint8_t *p,size_t n){const uint8_t *v=ctx;memcpy(p,v+off,n);return true;}
/* Independent host file models removable-media bytes. No external key or
 * object IDs are sent to the receiving installation. */
static FILE *transfer_file;static uint64_t transfer_bytes,transfer_seen;
static bool transfer_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 (void)ctx;if(at!=transfer_seen||n>transfer_bytes-at)return false;
 if(fwrite(p,1,n,transfer_file)!=n)return false;
 transfer_seen+=n;return true;
}
static bool transfer_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;return at<=transfer_bytes&&n<=transfer_bytes-at&&at<=LONG_MAX&&
  !fseek(transfer_file,(long)at,SEEK_SET)&&fread(p,1,n,transfer_file)==n;
}
static unsigned transfer_stop_after;
static bool transfer_cancel(void *ctx){(void)ctx;return export_stop||(transfer_stop_after&&writes>=transfer_stop_after);}
/* Small test transport only; production never buffers the whole archive. */
static uint8_t state_archive[16384];static size_t state_archive_n;
static bool state_archive_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;
 if(at!=state_archive_n||n>sizeof state_archive-state_archive_n)return false;
 memcpy(state_archive+at,p,n);state_archive_n+=n;return true;
}
static bool state_archive_read(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;
 if(at>state_archive_n||n>state_archive_n-at)return false;
 memcpy(p,state_archive+at,n);return true;
}
static void state_disk_export_test(struct usr_runtime *u,const struct nas133_entry *app,const char *name,const char *value){
 struct sc133_export_file files[2]={{.area=NAC133_SETTINGS,.path=(const uint8_t *)"prefs",.path_bytes=5},
  {.area=NAC133_SETTINGS,.path=(const uint8_t *)"prefs/frame.ini",.path_bytes=15}};
 struct po64_row denied={0},published={0},absent;
 assert(nas133_state_export_row(&fs,u,app,NAC133_SETTINGS,(const uint8_t *)"../secret",9,&denied)==PO64_INVALID&&!denied.entry.target);
 assert(nas133_state_export_row(&fs,u,app,NAC133_SETTINGS,(const uint8_t *)"missing",7,&denied)!=PO64_OK&&!denied.entry.target);
 struct nas133_entry foreign=*app;foreign.actor.account++;
 assert(nas133_state_export_row(&fs,u,&foreign,NAC133_SETTINGS,files[0].path,files[0].path_bytes,&denied)==PO64_DENIED&&!denied.entry.target);
 for(size_t i=0;i<2;i++)assert(nas133_state_export_row(&fs,u,app,files[i].area,files[i].path,files[i].path_bytes,&files[i].row)==PO64_OK);
 assert(files[0].row.entry.kind==SD64_DIRECTORY&&files[1].row.entry.kind==SD64_FILE&&files[1].row.bytes==strlen(value));
 struct sd64_key path=key(app->actor.profile,name);struct entropy_fixture entropy={0};
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 #define STATE_EXPORT(yes) sc133_export_state_disk(&fs,u,snap(),&path,app,files,2,memory,test_entropy,&entropy,transfer_cancel,0,yes,&published)
 unsigned before=writes;
 assert(STATE_EXPORT(false)==PO64_DENIED&&!entropy.calls&&writes==before&&!published.entry.target);
 mem.refuse=true;assert(STATE_EXPORT(true)==PO64_FULL&&!mem.active&&writes==before);mem.refuse=false;
 entropy.fail=true;assert(STATE_EXPORT(true)==PO64_BUSY&&!mem.active&&writes==before);entropy.fail=false;
 export_stop=true;assert(STATE_EXPORT(true)==PO64_CANCELLED&&!mem.active&&writes==before);export_stop=false;
 files[1].row.revision++;assert(STATE_EXPORT(true)==PO64_STALE&&!mem.active&&writes==before);files[1].row.revision--;
 files[1].row.entry.key.parent++;assert(STATE_EXPORT(true)==PO64_STALE&&!mem.active&&writes==before);files[1].row.entry.key.parent--;
 assert(sc133_export_state_disk(&fs,u,snap(),&path,app,files+1,1,memory,test_entropy,&entropy,0,0,true,&published)==PO64_INVALID&&writes==before);
 transfer_stop_after=writes+1;assert(STATE_EXPORT(true)==PO64_CANCELLED&&!published.entry.target&&!mem.active);transfer_stop_after=0;
 assert(po159_lookup(&fs,snap(),&path,&absent)==PO64_END);
 assert(STATE_EXPORT(true)==PO64_OK&&published.bytes==SC133_HEADER+SC133_PUBLIC_KEY+SC133_RECORD+6+SC133_STATE_TARGET_BYTES+2*SC133_RECORD+20+strlen(value));
 before=writes;assert(STATE_EXPORT(true)==PO64_DENIED&&writes==before);
 assert(!mem.active&&mem.allocations==mem.releases&&cap133_pool_audit(&job_bank));
 #undef STATE_EXPORT
 state_archive_n=0;uint64_t token;
 assert(po64_grant(&fs,77,&path,published.entry.target,published.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,state_archive_sink,0)==PO64_OK&&state_archive_n==published.bytes&&po64_revoke(&fs,77,token)==PO64_OK);
 uint8_t pk[32],names[20];struct sc133_state_manifest m;struct sc133_record_review records[2];struct sc133_manifest old;
 struct sc133_state_target target={SC133_STATE_CATALOG,1,{0}};memcpy(target.identity,app->sha,32);
 assert(sc133_state_candidate_key(state_archive_read,0,state_archive_n,pk)==SC133_OK);
 assert(sc133_state_verify_for(state_archive_read,0,state_archive_n,pk,&target,&m)==SC133_OK&&m.manifest.records==3&&m.settings==2&&!m.data&&m.paths==20);
 assert(sc133_state_inventory(state_archive_read,0,state_archive_n,pk,&m,records,2,names,sizeof names)==SC133_OK);
 assert(records[0].flags==SC133_DIRECTORY&&records[0].data_bytes==0&&records[1].data_bytes==strlen(value)&&!memcmp(names,"prefsprefs/frame.ini",20));
 assert(!memcmp(state_archive+state_archive_n-SC133_PUBLIC_KEY-strlen(value),value,strlen(value)));
 assert(sc133_verify(state_archive_read,0,state_archive_n,pk,&old)!=SC133_OK);
 printf("CAPSULE133 state-only disk export %s: exact selected paths, %zu bytes, protected source, consent/stale/foreign/entropy/allocator/cancel/no-overwrite, no executable PASS\n",name,state_archive_n);
}
static void full_disk_export(struct usr_runtime *u,const struct nas133_entry *apps,const struct sc133_export_file *files){
 struct sd64_key path=key(apps[0].actor.profile,"FullTransfer.capsule");
 struct entropy_fixture entropy={0};struct po64_row published={0},absent;
 struct sc133_export_measurement m;
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 assert(sc133_export_measure(apps,2,files,8,true,&m)==PO64_OK);
 #define DISK_EXPORT(allow) sc133_export_disk_portable(&fs,u,snap(),&path,apps,2,files,8,memory,test_entropy,&entropy,transfer_cancel,0,scratch,sizeof scratch,allow,&published)
 unsigned before=writes;
 assert(DISK_EXPORT(false)==PO64_DENIED&&!entropy.calls&&!published.entry.target&&writes==before);
 mem.refuse=true;assert(DISK_EXPORT(true)==PO64_FULL&&!mem.active&&!entropy.calls&&writes==before);mem.refuse=false;
 export_stop=true;assert(DISK_EXPORT(true)==PO64_CANCELLED&&!entropy.calls&&!published.entry.target&&writes==before);export_stop=false;
 entropy.fail=true;assert(DISK_EXPORT(true)==PO64_BUSY&&entropy.calls==1&&!published.entry.target&&writes==before);entropy.fail=false;
 assert(po159_lookup(&fs,snap(),&path,&absent)==PO64_END);
 transfer_stop_after=writes+3;assert(DISK_EXPORT(true)==PO64_CANCELLED&&writes>=transfer_stop_after&&!published.entry.target);transfer_stop_after=0;
 assert(po159_lookup(&fs,snap(),&path,&absent)==PO64_END);
 struct po133_transient_stage plan={0};before=writes;
 assert(po133_plan_transient(&fs,snap(),UINT64_MAX,&plan)==PO64_FULL&&!plan.count&&writes==before);
 assert(DISK_EXPORT(true)==PO64_OK&&published.bytes==m.archive_bytes&&published.revision==1);
 before=writes;assert(DISK_EXPORT(true)==PO64_DENIED&&writes==before);
 assert(!mem.active&&mem.allocations==mem.releases&&cap133_pool_audit(&job_bank));
 #undef DISK_EXPORT
 uint64_t token=0;transfer_file=tmpfile();assert(transfer_file);transfer_bytes=published.bytes;transfer_seen=0;
 assert(po64_grant(&fs,77,&path,published.entry.target,published.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,transfer_sink,0)==PO64_OK&&transfer_seen==transfer_bytes&&po64_revoke(&fs,77,token)==PO64_OK&&!fflush(transfer_file));
 struct sc133_manifest verified;uint8_t public_key[32];
 assert(sc133_candidate_key(transfer_source,0,transfer_bytes,public_key)==SC133_OK);
 assert(sc133_verify(transfer_source,0,transfer_bytes,public_key,&verified)==SC133_OK&&verified.records==10&&verified.format==2);
 printf("CAPSULE133 same-volume disk export: ordinary file %llu bytes, exact signed manifest, no overwrite, cancel/entropy refusal, copied to independent host transport PASS\n",(unsigned long long)transfer_bytes);
}
static void export_test(struct usr_runtime *u,const struct nas133_entry *flat,const struct nas133_entry *dep,const struct po64_row *download){
 struct nas133_entry apps[2]={*flat,*dep};struct sc133_export_file files[8]={0};
 memcpy(exported_primary_sha,flat->sha,32);memcpy(exported_dependency_sha,dep->sha,32);
 uint64_t profile=flat->actor.profile;
 uint64_t projects=mkdir(profile,"Projects"),one=mkdir(projects,"one"),two=mkdir(projects,"two");(void)mkdir(projects,"empty");
 struct sd64_key prefs=key(profile,"Export-settings.ini"),doc=key(one,"Export-document.bin"),doc2=key(two,"Export-document.bin"),empty=key(profile,"Export-empty.txt"),hidden=key(two,"Export-not-selected.txt"),dest=key(profile,"Portable.capsule");
 struct sd64_key dirs[]={key(profile,"Projects"),key(projects,"one"),key(projects,"two"),key(projects,"empty")};
 #define SELECT(i,k,p) files[i]=(struct sc133_export_file){.area=NAC133_DATA,.row=find(k),.path=(const uint8_t *)p,.path_bytes=sizeof(p)-1}
 SELECT(1,&dirs[0],"Projects");SELECT(2,&dirs[1],"Projects/one");SELECT(4,&dirs[2],"Projects/two");SELECT(6,&dirs[3],"Projects/empty");
 for(size_t i=0;i<sizeof selected_data;i++)selected_data[i]=(uint8_t)(i*19+7);
 assert(po64_create_file(&fs,snap(),&prefs,8,read_selected,(void *)"graphite",&files[0].row)==PO64_OK);files[0].area=NAC133_SETTINGS;
 struct po64_row created;assert(po64_create_file(&fs,snap(),&doc,sizeof selected_data,read_selected,selected_data,&created)==PO64_OK);
 assert(po64_create_file(&fs,snap(),&doc2,4,read_selected,(void *)"same",&created)==PO64_OK);
 SELECT(3,&doc,"Projects/one/Export-document.bin");SELECT(5,&doc2,"Projects/two/Export-document.bin");
 assert(po64_create_empty(&fs,snap(),&empty,0)==PO64_OK);SELECT(7,&empty,"Export-empty.txt");
 #undef SELECT
 struct po64_row ignore;assert(po64_create_file(&fs,snap(),&hidden,6,read_selected,(void *)"secret",&ignore)==PO64_OK);
 /* The primary must come from the installed catalog, not its download. */
 assert(po64_change_file(&fs,snap(),download,0)==PO64_OK);
 struct sc133_export_stage stage={0,0,export_stage_write,export_stage_read,export_stage_sign,export_stage_cancel};
 struct sc133_manifest m={0};struct po64_snapshot selected=snap();
 #define EXPORT(s,allow) sc133_export_installed(&fs,u,s,apps,2,files,8,&stage,capsule_key,scratch,sizeof scratch,allow,&m)
 assert(EXPORT(selected,false)==PO64_DENIED&&!exported_n&&!signatures);
 struct nas133_entry saved=apps[1];apps[1]=apps[0];assert(EXPORT(selected,true)==PO64_INVALID&&!exported_n);apps[1]=saved;
 apps[1].actor.profile++;assert(EXPORT(selected,true)==PO64_DENIED&&!exported_n);apps[1]=saved;
 struct po64_snapshot stale=selected;stale.sequence--;assert(EXPORT(stale,true)==PO64_STALE&&!exported_n);
 struct po64_row exact=files[3].row;files[3].row.revision++;assert(EXPORT(selected,true)==PO64_STALE&&!signatures&&!m.records&&!exported_n);files[3].row=exact;
 files[3].row.entry.key.parent=1;assert(EXPORT(snap(),true)==PO64_DENIED&&!signatures&&!m.records&&!exported_n);files[3].row=exact;
 struct sc133_export_file original=files[3],saved_dir=files[2];
 files[3].path=files[5].path;files[3].path_bytes=files[5].path_bytes;assert(EXPORT(snap(),true)==PO64_INVALID&&!exported_n);files[3]=original;
 files[3].path=(const uint8_t *)"Projects/one/renamed.bin";files[3].path_bytes=sizeof("Projects/one/renamed.bin")-1;assert(EXPORT(snap(),true)==PO64_STALE&&!exported_n);files[3]=original;
 files[3].path=0;files[3].path_bytes=0;assert(EXPORT(snap(),true)==PO64_STALE&&!exported_n);files[3]=original;
 files[3].path=(const uint8_t *)"../Export-document.bin";files[3].path_bytes=sizeof("../Export-document.bin")-1;assert(EXPORT(snap(),true)==PO64_INVALID&&!exported_n);files[3]=original;
 files[2]=files[4];assert(EXPORT(snap(),true)==PO64_INVALID&&!exported_n);files[2]=saved_dir;
 struct sc133_export_file second_file=files[5];files[5]=files[3];assert(EXPORT(snap(),true)==PO64_INVALID&&!exported_n);files[5]=second_file;
 files[5].row=files[3].row;assert(EXPORT(snap(),true)==PO64_STALE&&!exported_n);files[5]=second_file;
 files[2].row.entry.target=files[4].row.entry.target;assert(EXPORT(snap(),true)==PO64_STALE&&!exported_n);files[2]=saved_dir;
 exported_n=0;export_stop=true;assert(EXPORT(snap(),true)==PO64_CANCELLED&&!signatures&&!m.records);export_stop=false;
 exported_n=0;export_fail=true;assert(EXPORT(snap(),true)==PO64_IO&&!signatures&&!m.records);export_fail=false;
 struct sc133_export_measurement measure={0},v2={0};
 assert(sc133_export_measure(apps,2,files,8,false,&measure)==PO64_OK&&measure.records==10);
 assert(sc133_export_measure(apps,2,files,8,true,&v2)==PO64_OK&&v2.archive_bytes==measure.archive_bytes+SC133_PUBLIC_KEY);
 exported_n=0;assert(EXPORT(snap(),true)==PO64_OK&&m.records==10&&signatures==1&&exported_n==m.bytes+SC133_HEADER);
 assert(measure.archive_bytes==exported_n&&measure.payload_bytes==m.bytes&&measure.package_scratch==(apps[0].bytes>apps[1].bytes?apps[0].bytes:apps[1].bytes));
 puts("CAPSULE133 export measurement: exact v1/v2 archive, nested selection and package scratch PASS");
 exported_manifest=m;exported_key=dest;struct po64_row out={0};struct sc133_manifest bad=m;bad.digest[0]^=1;
 assert(sc133_publish_exact(&fs,snap(),&dest,export_stage_read,0,exported_n,capsule_key,&bad,0,0,&out)==PO64_DENIED&&!out.entry.target);
 /* Even an independently valid signature cannot substitute the selected archive. */
 uint8_t old=exported[exported_n-1];exported[exported_n-1]='z';
 crypto_sha512(exported+32,exported+SC133_HEADER,exported_n-SC133_HEADER);crypto_ed25519_sign(exported+96,capsule_secret,exported,96);
 assert(sc133_verify(export_stage_read,0,exported_n,capsule_key,&bad)==SC133_OK&&memcmp(bad.digest,m.digest,64));
 assert(sc133_publish_exact(&fs,snap(),&dest,export_stage_read,0,exported_n,capsule_key,&m,0,0,&out)==PO64_DENIED&&!out.entry.target);
 exported[exported_n-1]=old;crypto_sha512(exported+32,exported+SC133_HEADER,exported_n-SC133_HEADER);crypto_ed25519_sign(exported+96,capsule_secret,exported,96);
 assert(sc133_publish_exact(&fs,snap(),&dest,export_stage_read,0,exported_n,capsule_key,&m,0,0,&out)==PO64_OK&&out.bytes==exported_n);
 assert(sc133_publish_exact(&fs,snap(),&dest,export_stage_read,0,exported_n,capsule_key,&m,0,0,&out)==PO64_DENIED);
 struct exact e={exported,exported_n,0};uint64_t token=0;assert(po64_grant(&fs,77,&dest,out.entry.target,out.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,check_data,&e)==PO64_OK&&e.seen==exported_n&&po64_revoke(&fs,77,token)==PO64_OK);
 /* Read originals through the normal scoped grants, never the privileged
  * unrestricted record reader while the user namespace is mounted. */
 const struct sd64_key originals[]={doc,doc2,hidden};
 const uint8_t *expected[]={selected_data,(const uint8_t *)"same",(const uint8_t *)"secret"};
 const size_t lengths[]={sizeof selected_data,4,6};
 for(size_t i=0;i<3;i++){
  struct po64_row original_row=find(&originals[i]);struct exact check={expected[i],lengths[i],0};
  assert(original_row.bytes==lengths[i]&&po64_grant(&fs,77,&originals[i],original_row.entry.target,original_row.revision,&token)==PO64_OK);
  assert(po64_read(&fs,77,token,check_data,&check)==PO64_OK&&check.seen==lengths[i]&&po64_revoke(&fs,77,token)==PO64_OK);
 }
 portable_export_test(u,flat,&files[0]);
 full_disk_export(u,apps,files);
 #undef EXPORT
 puts("CAPSULE133 nested export: explicit directories, missing parent/duplicate/alias/stale refusal before staging, same-name files and original bytes preserved PASS");
 puts("CAPSULE133 installed export: exact ordinary package without download, signed dependency, explicitly selected real StyleFS files, empty/9001-byte stream, duplicate/foreign/stale/refusal/cancel/IO, exact atomic publication and no overwrite PASS");
}
/* Cold disk copy of the exact file; simulate transfer, not retained RAM state. */
static bool reload_export(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;
 if(at!=exported_n||at>sizeof exported||n>sizeof exported-at)return false;
 memcpy(exported+at,p,n);exported_n+=n;return true;
}
static bool reload_portable(void *ctx,uint64_t at,const uint8_t *p,size_t n){(void)ctx;
 if(at!=portable_n||at>sizeof portable_archive||n>sizeof portable_archive-at)return false;
 memcpy(portable_archive+at,p,n);portable_n+=n;return true;
}
static void cold_export_read(void){
 struct po64_row archive=find(&exported_key);memset(exported,0,sizeof exported);exported_n=0;
 assert(po132_read_record(&fs,snap(),&archive,reload_export,0)==PO64_OK&&exported_n==archive.bytes);
 struct sc133_manifest m;
 assert(sc133_verify(export_stage_read,0,exported_n,capsule_key,&m)==SC133_OK&&m.records==exported_manifest.records&&m.bytes==exported_manifest.bytes&&!memcmp(m.digest,exported_manifest.digest,64));
 memset(portable_archive,0,sizeof portable_archive);memset(portable_public,0,sizeof portable_public);portable_n=0;
 struct po64_row portable_row=find(&portable_key);
 assert(po132_read_record(&fs,snap(),&portable_row,reload_portable,0)==PO64_OK&&portable_n==portable_row.bytes);
 assert(sc133_candidate_key(portable_stage_read,0,portable_n,portable_public)==SC133_OK);
 assert(sc133_verify(portable_stage_read,0,portable_n,portable_public,&m)==SC133_OK&&m.format==2&&!memcmp(m.digest,portable_manifest.digest,64));
 puts("CAPSULE133 exported archive read from cold StyleFS, exact authenticated manifest PASS");
}
static bool stop_midcopy(void *ctx){unsigned *n=ctx;return ++*n>=3;}
/* Anonymous host file stands in for independent storage; no archive-sized
 * allocation in the adapter. This is not a production StyleOS disk backend. */
struct stream_fixture {FILE *file;uint64_t total,seen;size_t opens,closes,largest;bool fail_open,fail_append,fail_seal,fail_read,sealed;};
static enum po64_status stream_open(void *ctx,uint64_t total,void **out){
 struct stream_fixture *f=ctx;assert(!f->file&&!*out);
 if(f->fail_open)return PO64_FULL;
 f->file=tmpfile();if(!f->file)return PO64_IO;
 f->total=total;f->seen=0;f->sealed=false;f->opens++;*out=f;return PO64_OK;
}
static bool stream_append(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct stream_fixture *f=ctx;assert(f->file&&!f->sealed&&at==f->seen&&n<=f->total-at);
 if(f->fail_append)return false;
 if(n>f->largest)f->largest=n;
 if(fwrite(p,1,n,f->file)!=n)return false;
 f->seen+=n;return true;
}
static bool stream_seal(void *ctx,uint64_t total){
 struct stream_fixture *f=ctx;assert(f->file&&!f->sealed&&total==f->total&&f->seen==total);
 if(f->fail_seal||fflush(f->file))return false;
 f->sealed=true;return true;
}
static bool stream_read(void *ctx,uint64_t at,uint8_t *p,size_t n){
 struct stream_fixture *f=ctx;assert(f->file&&f->sealed&&at<=f->total&&n<=f->total-at);
 return !f->fail_read&&at<=LONG_MAX&&!fseek(f->file,(long)at,SEEK_SET)&&fread(p,1,n,f->file)==n;
}
static void stream_discard(void *ctx){struct stream_fixture *f=ctx;assert(f->file&&!fclose(f->file));f->file=0;f->sealed=false;f->closes++;}
/* Record the actual selected metadata, not a guess based on disk bytes.
 * Use separate read-only workspaces so the diagnostic does not replace
 * the object service's live scratch or alter its transaction. */
static void report_fixture_capacity(void)
{
    struct dc64_state directory = {0};
    struct dc64_workspace directory_work;
    struct ir64_state inode = {0};
    struct ip64_workspace inode_work;
    struct sfs64_run inode_runs[128];

    const enum dc64_status directory_status = dc64_mount_epoch(
        &directory, &b, l.owner, l.dir, l.dir_sectors,
        &directory_work, fs.pair.dir_epoch);
    const enum ip64_status inode_status = ir64_mount_epoch(
        &inode, &b, l.owner, l.inode, l.inode_sectors,
        l.data_sectors, l.data_start, fs.pair.inode_epoch,
        &inode_work, inode_runs, 128);
    fprintf(stderr,
        "CAPSULE fixture before stream commit: directory status=%d "
        "entries=%llu bank_pages=%llu inode status=%d files=%llu "
        "pages=%llu bank_pages=%llu data_sectors=%llu\n",
        (int)directory_status, (unsigned long long)directory.count,
        (unsigned long long)((l.dir_sectors - 2) / 16),
        (int)inode_status, (unsigned long long)inode.root.files,
        (unsigned long long)inode.root.pages,
        (unsigned long long)((l.inode_sectors - 2) / 16),
        (unsigned long long)l.data_sectors);
}

static void stream_import_test(struct usr_runtime *u,const struct po64_row *source,const struct po64_row *foreign){
 struct stream_fixture f={0};struct sc133_stream_storage storage={&f,stream_open,stream_append,stream_seal,stream_read,stream_discard};
 struct sc133_stream_ticket t={0};struct sc133_package_review rows[2];struct sc133_package_list list={0};
 size_t cap=bytes>primary_n?bytes:primary_n;assert(cap<=sizeof scratch&&source->bytes>cap);
 #define SP(row,pk,cancel,ctx) sc133_prepare_stream_install(&fs,u,row,storage,pk,scratch,cap,rows,2,&list,cancel,ctx,&t)
 #define SC(yes) sc133_commit_stream_install(&fs,u,&t,scratch,cap,yes,0,0)
 unsigned before=writes;struct po64_row stale=*source;stale.revision++;
 assert(SP(&stale,capsule_key,0,0)==PO64_STALE&&!f.opens);
 assert(SP(foreign,capsule_key,0,0)==PO64_DENIED&&!f.file);
 f.fail_open=true;assert(SP(source,capsule_key,0,0)==PO64_FULL&&!f.file);f.fail_open=false;
 f.fail_append=true;assert(SP(source,capsule_key,0,0)==PO64_IO&&!f.file);f.fail_append=false;
 f.fail_seal=true;assert(SP(source,capsule_key,0,0)==PO64_IO&&!f.file);f.fail_seal=false;
 f.fail_read=true;assert(SP(source,capsule_key,0,0)==PO64_IO&&!f.file);f.fail_read=false;
 unsigned calls=0;assert(SP(source,capsule_key,stop_midcopy,&calls)==PO64_CANCELLED&&!f.file);
 uint8_t wrong[32]={1};assert(SP(source,wrong,0,0)==PO64_DENIED&&!f.file);
 assert(SP(source,capsule_key,0,0)==PO64_OK&&f.file&&f.sealed&&f.seen==source->bytes&&f.largest<cap);
 assert(SP(source,capsule_key,0,0)==PO64_BUSY&&SC(false)==PO64_DENIED&&SC(true)==PO64_STALE&&!f.file);
 assert(SP(source,capsule_key,0,0)==PO64_OK);sc133_cancel_stream_install(&t);assert(SC(true)==PO64_STALE&&!f.file);
 assert(SP(source,capsule_key,0,0)==PO64_OK);assert(!fseek(f.file,-1,SEEK_END)&&fputc(exported[exported_n-1]^1,f.file)!=EOF&&!fflush(f.file));
 assert(SC(true)==PO64_DENIED&&!f.file);expect_empty(u);
 assert(SP(source,capsule_key,0,0)==PO64_OK);uint32_t sid=u->selected_session;
 assert(usr_lock(u)==USR_OK&&usr_select(u,sid)==USR_OK&&SC(true)==PO64_STALE&&!f.file);expect_empty(u);
 assert(writes==before);
 assert(SP(source,capsule_key,0,0)==PO64_OK&&list.count==2&&!memcmp(list.manifest.digest,exported_manifest.digest,64));
 report_fixture_capacity();
 enum po64_status commit_status=SC(true);
 if(commit_status!=PO64_OK){
  fprintf(stderr,"CAPSULE stream commit status=%d active=%d opens=%zu closes=%zu writes=%u\n",
   (int)commit_status,(int)fs.active,f.opens,f.closes,writes);
 }
 assert(commit_status==PO64_OK&&SC(true)==PO64_STALE&&!f.file&&f.opens==f.closes);
 printf("CAPSULE133 independent stream: archive %llu bytes > package scratch %zu, largest source chunk %zu, open/append/seal/read faults, cancel/tamper/stale epoch, exact commit and %zu/%zu discards PASS\n",(unsigned long long)source->bytes,cap,f.largest,f.closes,f.opens);
 #undef SP
 #undef SC
}
static void portable_import_test(struct usr_runtime *u){
 struct sd64_key path=key(fs.namespace_root,"Received.capsule");struct po64_row source;
 assert(po64_create_file(&fs,snap(),&path,portable_n,portable_stage_read,0,&source)==PO64_OK);
 job_pool_test_start();struct job_test_memory mem={0};
 struct nas133_job_memory memory={&mem,job_alloc,job_release};
 struct sc133_managed_install t={0};struct pp96_reader cursor={0};
 #define REVIEW() sc133_prepare_managed_install(&fs,u,&source,&cursor,memory,0,0,&t)
 #define COMMIT_PORT(yes) sc133_commit_managed_install(&fs,u,&t,yes,0,0)
 unsigned before=writes;
 mem.refuse=true;assert(REVIEW()==PO64_FULL&&!t.rows&&!mem.active&&writes==before);mem.refuse=false;
 assert(REVIEW()==PO64_OK&&t.list.manifest.format==2&&t.list.count==1&&!memcmp(t.disk.review.key,portable_public,32)&&!memcmp(t.rows[0].tea.package_sha,exported_primary_sha,32)&&!t.rows[0].tea.signed_package);
 assert(t.shape.packages==1&&t.shape.settings==1&&!t.shape.data&&t.scratch_bytes==t.rows[0].bytes&&t.row_bytes==sizeof *t.rows&&mem.active==3);
 assert(t.records[0].kind==SC133_APP&&t.records[0].data_bytes==t.rows[0].bytes&&t.records[1].kind==SC133_SETTINGS&&t.records[1].name_bytes==sizeof("Export-settings.ini")-1&&t.records[1].data_bytes==8);
 assert(!memcmp(t.names+t.records[1].name_offset,"Export-settings.ini",t.records[1].name_bytes)&&sc133_managed_live(&fs,u,&t));
 assert(REVIEW()==PO64_BUSY&&mem.active==3);sc133_cancel_managed_install(&t);assert(!t.rows&&!mem.active);
 assert(REVIEW()==PO64_OK);mem.refuse=true;assert(COMMIT_PORT(true)==PO64_FULL&&!mem.active&&COMMIT_PORT(true)==PO64_STALE&&writes==before);mem.refuse=false;
 assert(REVIEW()==PO64_OK);
 assert(COMMIT_PORT(false)==PO64_DENIED&&COMMIT_PORT(true)==PO64_STALE&&writes==before);expect_empty(u);
 assert(REVIEW()==PO64_OK);uint32_t sid=u->selected_session;assert(usr_lock(u)==USR_OK&&usr_select(u,sid)==USR_OK&&COMMIT_PORT(true)==PO64_STALE);expect_empty(u);
 assert(REVIEW()==PO64_OK&&COMMIT_PORT(true)==PO64_OK&&COMMIT_PORT(true)==PO64_STALE);
 struct nas133_entry app;assert(nas133_entry_at(&fs,u,0,&app)==PO64_OK&&!memcmp(app.sha,exported_primary_sha,32));
 struct nac133_data_version v={0};uint8_t out[16];assert(DR(&app,NAC133_SETTINGS,"Export-settings.ini",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"graphite",8));
 assert(nas133_remove(&fs,u,&app,true)==PO64_OK);expect_empty(u);
 struct exact e={portable_archive,portable_n,0};uint64_t token=0;struct po64_row retained=find(&path);
 assert(retained.entry.target==source.entry.target&&retained.revision==source.revision&&retained.bytes==source.bytes);
 assert(po64_grant(&fs,77,&path,source.entry.target,source.revision,&token)==PO64_OK&&po64_read(&fs,77,token,check_data,&e)==PO64_OK&&e.seen==portable_n&&po64_revoke(&fs,77,token)==PO64_OK);
 assert(mem.active==0&&mem.allocations==mem.releases&&!job_bank.capacity&&cap133_pool_audit(&job_bank));
 puts("CAPSULE133 authenticated managed review: exact package count/maximum/record counts, PM132 allocation refusal, one-shot consent, workspace release before/after commit PASS");
 #undef REVIEW
 #undef COMMIT_PORT
 puts("CAPSULE133 portable v2 cold transfer: public key discovered from ordinary file, unsigned app review, decline/replay/stale epoch, real direct disk install in second profile, restored settings, retained source PASS");
}
static void export_import_test(struct usr_runtime *u,const struct po64_row *foreign){
 portable_import_test(u);
 job_pool_test_start();struct job_test_memory mem={0};
 struct nas133_job_memory memory={&mem,job_alloc,job_release};
 struct sc133_file_ticket t={0};struct sc133_package_review rows[2];struct sc133_package_list list={0};
 struct sd64_key src=key(fs.namespace_root,"Downloaded.capsule");struct po64_row source;
 assert(po64_create_file(&fs,snap(),&src,exported_n,export_stage_read,0,&source)==PO64_OK);
 #define PREP(row,pk,slots,cancel,ctx) sc133_prepare_file_install(&fs,u,row,memory,pk,scratch,sizeof scratch,rows,slots,&list,cancel,ctx,&t)
 #define COMMIT(yes) sc133_commit_file_install(&fs,u,&t,scratch,sizeof scratch,yes,0,0)
 unsigned before=writes;struct po64_row wrong=source;wrong.revision++;
 assert(PREP(&wrong,capsule_key,2,0,0)==PO64_STALE&&!mem.active&&!t.stage);
 assert(PREP(foreign,capsule_key,2,0,0)==PO64_DENIED&&!mem.active&&!t.stage);
 mem.refuse=true;assert(PREP(&source,capsule_key,2,0,0)==PO64_FULL&&!mem.active);mem.refuse=false;
 unsigned calls=0;assert(PREP(&source,capsule_key,2,stop_midcopy,&calls)==PO64_CANCELLED&&calls>=3&&!mem.active&&!t.stage);
 uint8_t wrong_key[32]={1};assert(PREP(&source,wrong_key,2,0,0)==PO64_DENIED&&!mem.active&&!t.stage);
 assert(PREP(&source,capsule_key,1,0,0)==PO64_FULL&&!mem.active&&!t.stage);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK&&mem.active==1&&t.bytes==exported_n&&!memcmp(t.stage,exported,exported_n));
 assert(PREP(&source,capsule_key,2,0,0)==PO64_BUSY&&mem.active==1);
 assert(COMMIT(false)==PO64_DENIED&&COMMIT(true)==PO64_STALE&&!mem.active&&!t.stage);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK);sc133_cancel_file_install(&t);assert(COMMIT(true)==PO64_STALE&&!mem.active);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK);assert(writes==before);t.stage[t.bytes-1]^=1;
 assert(COMMIT(true)==PO64_DENIED&&!mem.active&&!t.stage);
 expect_empty(u);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK);uint32_t sid=u->selected_session;
 assert(usr_lock(u)==USR_OK&&usr_select(u,sid)==USR_OK);
 assert(COMMIT(true)==PO64_STALE&&!mem.active);expect_empty(u);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK);
 struct sd64_key other=key(fs.namespace_root,"Unrelated.txt");assert(po64_create_empty(&fs,snap(),&other,0)==PO64_OK);
 assert(COMMIT(true)==PO64_STALE&&!mem.active);expect_empty(u);
 assert(PREP(&source,capsule_key,2,0,0)==PO64_OK);
 assert(list.count==2&&list.manifest.records==10&&!memcmp(list.manifest.digest,exported_manifest.digest,64));
 assert(!rows[0].tea.signed_package&&rows[1].tea.signed_package&&!memcmp(rows[0].tea.package_sha,exported_primary_sha,32)&&!memcmp(rows[1].tea.package_sha,exported_dependency_sha,32));
 sc133_cancel_file_install(&t);assert(!mem.active&&!t.stage);
 stream_import_test(u,&source,foreign);
 struct pm132_stats stats;assert(mem.allocations==mem.releases&&pm132_stats(&job_pool,&stats)&&!stats.used&&!job_bank.capacity&&cap133_pool_audit(&job_bank));
 struct po64_row retained=find(&src);struct exact check={exported,exported_n,0};uint64_t token=0;
 assert(retained.entry.target==source.entry.target&&retained.revision==source.revision&&retained.bytes==source.bytes);
 assert(po64_grant(&fs,77,&src,retained.entry.target,retained.revision,&token)==PO64_OK&&po64_read(&fs,77,token,check_data,&check)==PO64_OK&&check.seen==exported_n&&po64_revoke(&fs,77,token)==PO64_OK);
 #undef PREP
 #undef COMMIT
 puts("CAPSULE133 selected-file import: scoped exact row, private PM132 stage, foreign/stale/key/resource/cancel/tamper/epoch refusal, one-shot consent, unchanged source and full memory retirement PASS");
 struct nas133_entry app={0},dep={0};for(unsigned i=0;i<2;i++){struct nas133_entry e;
  assert(nas133_entry_at(&fs,u,i,&e)==PO64_OK);if(!memcmp(e.sha,exported_primary_sha,32))app=e;else dep=e;}
 assert(app.bytes&&dep.bytes);struct nta133_review loaded;size_t n;
 assert(nas133_load(&fs,u,&app,scratch,sizeof scratch,&loaded,&n)==PO64_OK&&n==app.bytes&&!memcmp(scratch,pkg+NTA133_SIGNED_HEADER,n));
 assert(nas133_load(&fs,u,&dep,scratch,sizeof scratch,&loaded,&n)==PO64_OK&&n==bytes&&!memcmp(scratch,pkg,n));
 uint8_t out[9001];struct nac133_data_version v={0};
 assert(DR(&app,NAC133_SETTINGS,"Export-settings.ini",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"graphite",8));
 assert(DR(&app,NAC133_DATA,"Projects/one/Export-document.bin",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==sizeof out&&!memcmp(out,selected_data,sizeof out));
 assert(DR(&app,NAC133_DATA,"Export-empty.txt",0,out,sizeof out,true,&v)==PO64_OK&&!v.copied&&!v.bytes);
 assert(DR(&app,NAC133_DATA,"Projects/two/Export-document.bin",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==4&&!memcmp(out,"same",4));
 assert(DR(&app,NAC133_DATA,"Projects/two/Export-not-selected.txt",0,out,sizeof out,true,&v)==PO64_END);
 assert(DR(&app,NAC133_DATA,"Export-document.bin",0,out,sizeof out,true,&v)==PO64_END);
 assert(DW(&app,NAC133_DATA,"Projects/empty/new.txt",0,0,"new",3,true)==PO64_OK);
 assert(DR(&app,NAC133_DATA,"Projects/empty/new.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==3&&!memcmp(out,"new",3));
 assert(DR(&dep,NAC133_DATA,"Projects/one/Export-document.bin",0,out,sizeof out,true,&v)==PO64_DENIED);
 assert(nas133_remove(&fs,u,&app,true)==PO64_OK&&nas133_remove(&fs,u,&dep,true)==PO64_OK);expect_empty(u);
 puts("CAPSULE133 real exported archive imported by second authenticated profile: exact signed/unsigned packages, nested paths, same basename distinct bytes, empty directory, empty file, unselected exclusion, dependency isolation PASS");
}
static bool write_capsule_file(void *ctx,uint64_t at,uint8_t *p,size_t n){(void)ctx;if(at>capsule_n||n>capsule_n-at)return false;memcpy(p,capsule+at,n);return true;}
static void direct_disk_import_test(struct usr_runtime *u){
 struct sc133_disk_ticket t={0};struct pp96_reader cursor={0};struct sc133_package_review rows[2];struct sc133_package_list list={0};
 struct sd64_key path=key(fs.namespace_root,"Direct.capsule");struct po64_row source;
 assert(po64_create_file(&fs,snap(),&path,capsule_n,write_capsule_file,0,&source)==PO64_OK);
 size_t cap=bytes>primary_n?bytes:primary_n;assert(cap<=sizeof scratch&&source.bytes>cap);
 #define DP(row,pk,cancel,ctx) sc133_prepare_disk_install(&fs,u,row,&cursor,pk,scratch,cap,rows,2,&list,cancel,ctx,&t)
 #define DC(yes) sc133_commit_disk_install(&fs,u,&t,scratch,cap,yes,0,0)
 unsigned before=writes;struct po64_row wrong=source;wrong.revision++;
 assert(DP(&wrong,capsule_key,0,0)==PO64_STALE&&!t.service&&!cursor.active);
 wrong=source;wrong.entry.key.parent=1;assert(DP(&wrong,capsule_key,0,0)==PO64_DENIED&&!t.service);
 unsigned calls=0;assert(DP(&source,capsule_key,stop_midcopy,&calls)==PO64_CANCELLED&&!t.service&&!cursor.active);
 uint8_t bad[32]={1};assert(DP(&source,bad,0,0)==PO64_DENIED&&!t.service);
 assert(DP(&source,capsule_key,0,0)==PO64_OK&&t.map_bytes&&t.source.bytes==capsule_n&&!cursor.active&&!fs.busy&&list.count==2);
 assert(DP(&source,capsule_key,0,0)==PO64_BUSY&&DC(false)==PO64_DENIED&&DC(true)==PO64_STALE&&!t.service);
 assert(DP(&source,capsule_key,0,0)==PO64_OK);sc133_cancel_disk_install(&t);assert(DC(true)==PO64_STALE&&!t.service);
 assert(DP(&source,capsule_key,0,0)==PO64_OK);uint32_t sid=u->selected_session;
 assert(usr_lock(u)==USR_OK&&usr_select(u,sid)==USR_OK&&DC(true)==PO64_STALE&&!t.service);
 assert(DP(&source,capsule_key,0,0)==PO64_OK&&writes==before);
 struct sd64_key other=key(fs.namespace_root,"Direct-unrelated.txt");assert(po64_create_empty(&fs,snap(),&other,0)==PO64_OK);
 assert(DC(true)==PO64_STALE&&!t.service);
 /* Simulate a fault below StyleFS after review; signature recheck must deny. */
 assert(DP(&source,capsule_key,0,0)==PO64_OK);
 struct sfs64_map map;assert(sfs64_map_decode(t.map,t.map_bytes,t.layout.data_sectors,t.layout.data_start,&map));
 struct sfs_extent64 e;uint64_t offset;size_t n;assert(sfs64_map_chunk(&map,capsule_n-1,1,&e,&offset,&n)&&n==1);
 uint64_t sector=2+D+I+e.first+offset/512;assert(sector<N);unsigned ix=(unsigned)(offset%512);
 disk[sector][ix]^=1;durable[sector][ix]^=1;
 assert(DC(true)==PO64_DENIED&&!t.service);disk[sector][ix]^=1;durable[sector][ix]^=1;expect_empty(u);
 assert(DP(&source,capsule_key,0,0)==PO64_OK&&list.count==2);
 size_t map_bytes=t.map_bytes;
 assert(DC(true)==PO64_OK&&DC(true)==PO64_STALE&&!t.service&&!fs.busy);
 struct po64_row retained=find(&path);struct exact check={capsule,capsule_n,0};uint64_t token;
 assert(retained.entry.target==source.entry.target&&retained.revision==source.revision&&retained.bytes==source.bytes);
 assert(po64_grant(&fs,77,&path,retained.entry.target,retained.revision,&token)==PO64_OK&&po64_read(&fs,77,token,check_data,&check)==PO64_OK&&check.seen==capsule_n&&po64_revoke(&fs,77,token)==PO64_OK);
 printf("CAPSULE133 direct disk source: archive %zu > package scratch %zu, exact map %zu bytes, scoped CRC, cancel/epoch/stale/tamper refusal, no staging copy, actual protected install and source retained PASS\n",capsule_n,cap,map_bytes);
 #undef DP
 #undef DC
}
static void capsule_test(struct usr_runtime *u,struct ac132_gate *gate,const struct ac132_login *alice,const struct ac132_login *bob,const struct ac132_identity *a,const struct nta133_review *first,const struct nta133_review *second,const char *path){
 FILE *f=fopen(path,"rb");assert(f);primary_n=fread(primary,1,sizeof primary,f);assert(primary_n&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));
 uint8_t seed[32]={29};crypto_ed25519_key_pair(capsule_secret,capsule_key,seed);capsule_fixture(false);
 uint32_t sid; cold();assert(ac132_enter_session(&fs,u,gate,8,0,alice,&sid)==PO64_OK);
 assert(prepare_capsule(u)==PO64_OK&&cl.count==2&&!cr[0].tea.signed_package&&cr[1].tea.signed_package);
 assert(commit_capsule(u,false)==PO64_DENIED&&commit_capsule(u,true)==PO64_STALE);
 assert(prepare_capsule(u)==PO64_OK);struct po64_row ignored={0};assert(sc133_commit_restore(&fs,u,&ct,read_capsule,0,scratch,sizeof scratch,true,0,0,&ignored)==PO64_DENIED);
 /* Both packages already present as ordinary installs: reject and leave both. */
 assert(prepare_capsule(u)==PO64_OK&&commit_capsule(u,true)==PO64_DENIED);
 struct nas133_entry e={0};assert(nas133_entry_at(&fs,u,0,&e)==PO64_OK&&nas133_remove(&fs,u,&e,true)==PO64_OK);
 assert(nas133_entry_at(&fs,u,0,&e)==PO64_OK&&nas133_remove(&fs,u,&e,true)==PO64_OK);expect_empty(u);
 capsule_fixture(true);assert(prepare_capsule(u)==PO64_OK&&commit_capsule(u,true)==PO64_DENIED);expect_empty(u);capsule_fixture(false);
 assert(prepare_capsule(u)==PO64_OK);capsule[capsule_n-1]^=1;resign_capsule();assert(commit_capsule(u,true)==PO64_DENIED);capsule[capsule_n-1]^=1;resign_capsule();expect_empty(u);
 assert(prepare_capsule(u)==PO64_OK);capsule_mutate=true;assert(commit_capsule(u,true)==PO64_DENIED);capsule_mutate=false;expect_empty(u);
 assert(prepare_capsule(u)==PO64_OK);capsule_stop=true;assert(commit_capsule(u,true)==PO64_CANCELLED);capsule_stop=false;expect_empty(u);
 assert(prepare_capsule(u)==PO64_OK);assert(usr_lock(u)==USR_OK);assert(commit_capsule(u,true)==PO64_STALE);cold();assert(ac132_enter_session(&fs,u,gate,9,0,alice,&sid)==PO64_OK);
 assert(prepare_capsule(u)==PO64_OK);fail=writes+100;enum po64_status io=commit_capsule(u,true);assert(io==PO64_IO||io==PO64_UNCERTAIN);assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,gate,10,0,alice,&sid)==PO64_OK);expect_empty(u);
 direct_disk_import_test(u);
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,gate,11,0,alice,&sid)==PO64_OK);
 struct start132_app page[2];size_t count=0;bool more=false;assert(nas133_page(&fs,u,0,page,2,&count,&more,page_acquire,page_release)==PO64_OK&&count==2&&!more);
 struct nas133_entry ae={0},de={0};
 for(uint64_t i=0;i<2;i++){assert(nas133_entry_at(&fs,u,i,&e)==PO64_OK);struct nta133_review loaded;size_t n;
  assert(nas133_load(&fs,u,&e,scratch,sizeof scratch,&loaded,&n)==PO64_OK);
  if(!memcmp(e.sha,first->package_sha,32)){ae=e;assert(n==primary_n&&!memcmp(scratch,primary,n)&&!loaded.signed_package);}
  else{de=e;assert(!memcmp(e.sha,second->package_sha,32)&&n==bytes&&!memcmp(scratch,pkg,n)&&loaded.signed_package);}
 }
 assert(ae.bytes&&de.bytes&&nas133_entry_at(&fs,u,2,&e)==PO64_END);
 capsule_data_test(u,&ae,&de);
 live_data_test(u,&ae,&de);ae.actor.epoch=de.actor.epoch=u->selection_epoch;
 /* Flat install cannot duplicate a bundled package. */
 struct sd64_key src=key(a->profile_id,"External.tea");struct po64_row row=find(&src);struct nas133_ticket nt;
 assert(nas133_review(&fs,u,&row,scratch,sizeof scratch,&nt)==PO64_OK&&nas133_install(&fs,u,&nt,true,true,scratch,sizeof scratch)==PO64_DENIED);
 /* A normal flat install remains first; paging across the bundle boundary
  * must expose all three exact digests without skipping or duplicating. */
 struct sd64_key third=key(a->profile_id,"Third.tea");size_t plain_n=bytes-NTA133_SIGNED_HEADER;
 assert(po64_create_file(&fs,snap(),&third,plain_n,read_plain_dependency,0,&row)==PO64_OK);
 assert(nas133_review(&fs,u,&row,scratch,sizeof scratch,&nt)==PO64_OK&&nas133_install(&fs,u,&nt,true,true,scratch,sizeof scratch)==PO64_OK);
 uint8_t plain_sha[32];nte_sha256(pkg+NTA133_SIGNED_HEADER,plain_n,plain_sha);
 assert(nas133_page(&fs,u,0,page,2,&count,&more,page_acquire,page_release)==PO64_OK&&count==2&&more&&!memcmp(page[0].digest,plain_sha,32));
 struct nas133_entry flat={0};assert(nas133_entry_at(&fs,u,0,&flat)==PO64_OK&&!memcmp(flat.sha,plain_sha,32));
 assert(nas133_page(&fs,u,1,page,2,&count,&more,page_acquire,page_release)==PO64_OK&&count==2&&!more&&memcmp(page[0].digest,page[1].digest,32));
 assert((!memcmp(page[0].digest,first->package_sha,32)&&!memcmp(page[1].digest,second->package_sha,32))||(!memcmp(page[1].digest,first->package_sha,32)&&!memcmp(page[0].digest,second->package_sha,32)));
 uint8_t data_out[16];struct nac133_data_version dv={0};
 assert(DR(&flat,NAC133_DATA,"document.txt",0,data_out,sizeof data_out,true,&dv)==PO64_DENIED);
 export_test(u,&flat,&de,&row);
 assert(nas133_remove(&fs,u,&flat,true)==PO64_OK);
 /* Another profile cannot enumerate or load these protected packages. */
 assert(usr_lock(u)==USR_OK);
 assert(DR(&ae,NAC133_DATA,"document.txt",0,data_out,sizeof data_out,true,&dv)==PO64_DENIED);
 cold();cold_export_read();struct po64_row foreign=find(&exported_key);assert(ac132_enter_session(&fs,u,gate,12,0,bob,&sid)==PO64_OK);expect_empty(u);
 export_import_test(u,&foreign);
 assert(DR(&ae,NAC133_DATA,"document.txt",0,data_out,sizeof data_out,true,&dv)==PO64_DENIED);
 struct nta133_review loaded;size_t n;assert(nas133_load(&fs,u,&ae,scratch,sizeof scratch,&loaded,&n)==PO64_DENIED);
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,gate,13,0,alice,&sid)==PO64_OK);
 /* Remove primary only. Its data and the independent dependency survive. */
 for(uint64_t i=0;i<2;i++){assert(nas133_entry_at(&fs,u,i,&e)==PO64_OK);if(!memcmp(e.sha,first->package_sha,32)){ae=e;break;}}
 assert(DR(&ae,NAC133_SETTINGS,"prefs/active",0,data_out,sizeof data_out,true,&dv)==PO64_OK&&dv.copied==7&&!memcmp(data_out,"updated",7));
 assert(DR(&ae,NAC133_DATA,"new.txt",0,data_out,sizeof data_out,true,&dv)==PO64_OK&&dv.copied==8&&!memcmp(data_out,"new data",8));
 assert(DR(&ae,NAC133_SETTINGS,"prefs/active",0,data_out,sizeof data_out,true,&dv)==PO64_OK);
 enum po64_status bad_write=queued_failed_write(u,&ae,dv);
 assert(bad_write==PO64_IO||bad_write==PO64_UNCERTAIN);assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,gate,14,0,alice,&sid)==PO64_OK);
 for(uint64_t i=0;i<2;i++){assert(nas133_entry_at(&fs,u,i,&e)==PO64_OK);if(!memcmp(e.sha,first->package_sha,32)){ae=e;break;}}
 assert(DR(&ae,NAC133_SETTINGS,"prefs/active",0,data_out,sizeof data_out,true,&dv)==PO64_OK&&dv.copied==7&&!memcmp(data_out,"updated",7));
 assert(nas133_remove(&fs,u,&ae,true)==PO64_OK);
 assert(DR(&ae,NAC133_DATA,"document.txt",0,data_out,sizeof data_out,true,&dv)==PO64_END);
 assert(nas133_entry_at(&fs,u,0,&e)==PO64_OK&&!memcmp(e.sha,second->package_sha,32));assert(nas133_entry_at(&fs,u,1,&e)==PO64_END);
 assert(usr_lock(u)==USR_OK);cold();
 struct sd64_key target;assert(nac133_capsule_target(&fs,a,capsule+32,&target)==PO64_OK);row=find(&target);uint64_t root=row.entry.target;
 struct sd64_key k=key(root,"settings");uint64_t settings=find(&k).entry.target;k=key(root,"data");uint64_t data=find(&k).entry.target;
 exact_file(root,"primary",first->package_sha,32);exact_file(settings,"settings.ini",(const uint8_t *)"graphite",8);exact_file(data,"document.txt",(const uint8_t *)"owner data",10);exact_file(data,"queued.txt",(const uint8_t *)"queued",6);exact_file(data,"uncertain.txt",(const uint8_t *)"durable",7);
 k=key(settings,"prefs");exact_file(find(&k).entry.target,"active",(const uint8_t *)"updated",7);exact_file(data,"new.txt",(const uint8_t *)"new data",8);exact_file(data,"empty.txt",(const uint8_t *)"",0);
 assert(nac133_load(&fs,a,first->package_sha,scratch,sizeof scratch,&loaded,&n)==PO64_END);
 assert(nac133_load(&fs,a,second->package_sha,scratch,sizeof scratch,&loaded,&n)==PO64_OK&&n==bytes&&!memcmp(scratch,pkg,n));
 puts("CAPSULE133 data recovery: cold exact updated bytes, write failure, revoked primary and retained data PASS");
 puts("CAPSULE133 protected catalog publication: exact session consent, duplicate/refusal/mutation/cancel/write failure, cold ordinary/mixed page/load/remove, cross-profile isolation, retained settings/data PASS");
}
static void independent_installation_test(void){
 /* Retire the entire first installation. Reformat independent blank media
  * and use a new service/runtime, with intentionally different directory IDs. */
 assert(transfer_file&&transfer_bytes&&fs.active&&po64_unmount(&fs)==PO64_OK);
 memset(&volume,0,sizeof volume);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 memset(&w,0,sizeof w);writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK&&ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 (void)mkdir(1,"Unrelated");(void)mkdir(1,"System");uint64_t data=mkdir(1,"Data");(void)mkdir(data,"Users");
 struct ac132_gate gate={0};struct ac132_login newuser={"Receiver",{0,0}};struct ac132_identity identity={0};
 assert(ac132_create(&fs,&gate,0,0,0,&newuser,AC132_ADMIN,&identity)==PO64_OK);
 struct sd64_key path=key(identity.profile_id,"FromUSB.capsule");struct po64_row received;
 assert(po64_create_file(&fs,snap(),&path,transfer_bytes,transfer_source,0,&received)==PO64_OK);
 assert(!fclose(transfer_file));transfer_file=0; /* remove the carrier */
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime runtime;
 struct usr_runtime *u=&runtime;pr_init(&processes);ws_init(&windows);assert(usr_init(u,&processes,&windows)==USR_OK);
 uint32_t sid;assert(ac132_enter_session(&fs,u,&gate,1,0,&newuser,&sid)==PO64_OK);expect_empty(u);
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 struct sc133_managed_install ticket={0};struct pp96_reader cursor={0};
 assert(sc133_prepare_managed_install(&fs,u,&received,&cursor,memory,0,0,&ticket)==PO64_OK&&ticket.list.count==2&&ticket.shape.settings==1&&ticket.shape.data==7);
 assert(sc133_commit_managed_install(&fs,u,&ticket,false,0,0)==PO64_DENIED);expect_empty(u);
 assert(sc133_prepare_managed_install(&fs,u,&received,&cursor,memory,0,0,&ticket)==PO64_OK);
 assert(sc133_commit_managed_install(&fs,u,&ticket,true,0,0)==PO64_OK&&!mem.active&&mem.allocations==mem.releases);
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,&gate,2,0,&newuser,&sid)==PO64_OK);
 struct nas133_entry app={0},dep={0},entry;struct nta133_review review;size_t n;
 for(uint64_t i=0;i<2;i++){
  assert(nas133_entry_at(&fs,u,i,&entry)==PO64_OK&&nas133_load(&fs,u,&entry,scratch,sizeof scratch,&review,&n)==PO64_OK);
  if(!memcmp(entry.sha,exported_primary_sha,32)){app=entry;assert(!review.signed_package&&n==bytes-NTA133_SIGNED_HEADER&&!memcmp(scratch,pkg+NTA133_SIGNED_HEADER,n));}
  else{assert(!memcmp(entry.sha,exported_dependency_sha,32)&&review.signed_package&&n==bytes&&!memcmp(scratch,pkg,n));dep=entry;}
 }
 assert(app.bytes&&dep.bytes&&nas133_entry_at(&fs,u,2,&entry)==PO64_END);
 struct nac133_data_version v={0};uint8_t out[16];
 assert(DR(&app,NAC133_SETTINGS,"Export-settings.ini",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"graphite",8));
 assert(DR(&app,NAC133_DATA,"Projects/one/Export-document.bin",0,scratch,sizeof selected_data,true,&v)==PO64_OK&&v.copied==sizeof selected_data&&!memcmp(scratch,selected_data,sizeof selected_data));
 assert(DR(&app,NAC133_DATA,"Projects/two/Export-document.bin",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==4&&!memcmp(out,"same",4));
 assert(DR(&app,NAC133_DATA,"Export-empty.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.bytes==0);
 assert(DR(&app,NAC133_DATA,"Projects/two/Export-not-selected.txt",0,out,sizeof out,true,&v)==PO64_END);
 assert(DR(&dep,NAC133_SETTINGS,"Export-settings.ini",0,out,sizeof out,true,&v)==PO64_DENIED);
 assert(DW(&app,NAC133_DATA,"Projects/empty/received.txt",0,0,"receiver",8,true)==PO64_OK);
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,&gate,3,0,&newuser,&sid)==PO64_OK);
 app.actor.epoch=u->selection_epoch;app.actor.session=sid;
 assert(DR(&app,NAC133_DATA,"Projects/empty/received.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"receiver",8));
 /* A failed write to transient free sectors cannot publish an archive or
  * damage the existing application/data; recover the selected root cold. */
 struct sd64_key failed=key(identity.profile_id,"Failed.capsule");struct po64_row not_published={0};struct entropy_fixture entropy={0};
 fail=writes+1;
 assert(sc133_export_disk_portable(&fs,u,snap(),&failed,&app,1,0,0,memory,test_entropy,&entropy,0,0,scratch,sizeof scratch,true,&not_published)==PO64_UNCERTAIN&&!not_published.entry.target&&!mem.active&&mem.allocations==mem.releases);
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,&gate,4,0,&newuser,&sid)==PO64_OK);
 assert(po159_lookup(&fs,snap(),&failed,&not_published)==PO64_END);
 app.actor.epoch=u->selection_epoch;app.actor.session=sid;
 assert(DR(&app,NAC133_DATA,"Projects/empty/received.txt",0,out,sizeof out,true,&v)==PO64_OK&&v.copied==8&&!memcmp(out,"receiver",8));
 puts("CAPSULE133 transient disk write failure: no publication and cold original data recovery PASS");
 puts("CAPSULE133 independent installation: different blank StyleFS, new user/runtime, transport file only, signed/unsigned exact packages, settings/nested data/empty files, no unselected data, cold write/read PASS");
}
static void *reverse_test_alloc(void *ctx,size_t n){return *(bool*)ctx?0:malloc(n);}
static void reverse_test_release(void *ctx,void *p,size_t n){(void)ctx;(void)n;free(p);}
static uint64_t reverse_broker_ordinal(struct ex111_scope *s,const struct sd64_key *k){
 for(uint64_t i=0;;++i){
  struct po64_row row;const struct nf85_owner o=s->owner;
  assert(ex111_row(s,o.pid,o.handle,o.root,i,&row)==PO64_OK);
  if(!sd64_compare(&row.entry.key,k))return i;
 }
}
struct reverse179_fixture {struct ex112_queue *first,*second;unsigned calls;bool defer;};
static enum po64_status reverse179_dispatch(void *opaque,const struct ex178_move_plan *plan){
 struct reverse179_fixture *x=opaque;++x->calls;
 assert(!x->first->state&&!x->first->scope.clip_op&&!x->first->cross_clip.active&&x->first->id);
 if(x->defer)return PO64_BUSY;
 struct ex132_park park;
 assert(ex133_context_capture(x->first,&park)==PO64_OK&&ex133_context_capture(x->second,&park)==PO64_OK);
 const struct usr_runtime *u=x->first->scope.users;
 struct sp133_catalog_binding binding;assert(sp133_catalog_bind(&fs,u,&binding)==PO64_OK);
 struct rev175_volume_id id={7,19};
 enum po64_status rc=plan->retain_file?
  reverse_scoped_retain_file(&fs,u,&binding,plan->at,id,&plan->source):
  rev177_scoped_move(&fs,u,&binding,plan->at,id,&plan->source,&plan->destination);
 if(rc!=PO64_OK)return rc;
 assert(ex133_catalog_rebind(x->first,&volume,plan->at)==PO64_OK);
 assert(ex133_catalog_rebind(x->second,&volume,plan->at)==PO64_OK);
 return PO64_OK;
}
static enum po64_status reverse_create_barrier(
    void *opaque, struct nf85_owner owner, struct po64_snapshot at, bool *history_disabled)
{
    struct reverse179_fixture *fixture = opaque;
    ++fixture->calls;
    assert(!fixture->first->state && fixture->first->id);
    assert(fixture->first->scope.owner.pid == owner.pid);
    if (fixture->defer) {
        return PO64_BUSY;
    }

    struct ex132_park park;
    assert(ex133_context_capture(fixture->first, &park) == PO64_OK);
    assert(ex133_context_capture(fixture->second, &park) == PO64_OK);
    const struct usr_runtime *users = fixture->first->scope.users;
    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    const struct rev175_volume_id identity = {7, 19};
    enum po64_status status = reverse_scoped_boundary(
        &fs, users, &binding, at, identity, 0, history_disabled);
    assert(ex133_catalog_rebind(fixture->first, &volume, at) == PO64_OK);
    assert(ex133_catalog_rebind(fixture->second, &volume, at) == PO64_OK);
    return status;
}

static enum po64_status reverse_false_barrier(
    void *context, struct nf85_owner owner, struct po64_snapshot at, bool *history_disabled)
{
    (void)history_disabled;
    (void)context;
    (void)owner;
    (void)at;
    return PO64_OK;
}

static enum po64_status reverse_false_success(void *context,const struct ex178_move_plan *plan){
 (void)context;(void)plan;return PO64_OK;
}
static void reverse179_handoff_test(struct ex112_queue *first,struct ex112_queue *second,
 bool extended){
 struct ex111_scope *s=&first->scope;const struct nf85_owner o=s->owner;
 struct sd64_key a=key(s->directory_root,"Reverse-handoff-a.txt"),bkey=key(s->directory_root,"Reverse-handoff-b.txt");
 struct po64_row row;assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&row)==PO64_OK);
 assert(ex119_refresh(s,o.pid,o.handle,o.root)==PO64_OK);
 assert(ex119_allow_edit(s,o.pid,o.handle,o.root)==PO64_OK);
 const uint64_t ordinal=reverse_broker_ordinal(s,&a);
 uint8_t packet[EX120_EDIT_BYTES]={0},receipt[EX120_RECEIPT_BYTES];uint64_t request;
 put(packet,1,4);put(packet+4,EX119_RENAME,4);put(packet+12,bkey.length,4);
 put(packet+16,s->snapshot.mount,8);put(packet+24,s->snapshot.sequence,8);put(packet+32,s->current,8);
 put(packet+40,ordinal,8);put(packet+48,row.entry.target,8);put(packet+56,row.revision,8);memcpy(packet+64,bkey.name,bkey.length);
 struct reverse179_fixture x={first,second,0,true};
 unsigned before=writes;

 /* Unsupported edits must not escape tracking through the planner's END. */
 uint8_t unsupported[EX120_EDIT_BYTES]={0};
 put(unsupported,1,4);
 put(unsupported+4,EX119_FILE,4);
 put(unsupported+12,bkey.length,4);
 put(unsupported+16,s->snapshot.mount,8);
 put(unsupported+24,s->snapshot.sequence,8);
 put(unsupported+32,s->current,8);
 memcpy(unsupported+64,bkey.name,bkey.length);
 assert(ex120_submit_edit(first,o.pid,o.handle,o.root,unsupported,sizeof unsupported,&request)==PO64_OK);
 assert(explorer_pump_with_tracking(first,reverse179_dispatch,&x));
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_DENIED);
 assert(!x.calls&&writes==before);
 struct po64_row missing;
 assert(po159_lookup(&fs,snap(),&bkey,&missing)==PO64_END);

 /* The ordinary clipboard mark is still allowed, without disk writes. */
 memcpy(unsupported,packet,sizeof unsupported);
 put(unsupported+4,EX131_MARK_COPY,4);
 put(unsupported+12,a.length,4);
 memset(unsupported+64,0,256);
 memcpy(unsupported+64,a.name,a.length);
 assert(ex120_submit_edit(first,o.pid,o.handle,o.root,unsupported,sizeof unsupported,&request)==PO64_OK);
 assert(explorer_pump_with_tracking(first,reverse179_dispatch,&x));
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
 assert(!x.calls&&writes==before&&s->clip_op==EX131_MARK_COPY);
 assert(ex112_submit(first,o.pid,o.handle,o.root,6,0,&request)==PO64_OK);
 assert(ex112_pump(first));
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
 assert(!s->clip_op&&!first->cross_clip.active&&writes==before);
 puts("REVERSE183 unsupported edit fallback denied, clipboard mark and refresh PASS");

 assert(ex120_submit_edit(first,o.pid,o.handle,o.root,packet,sizeof packet,&request)==PO64_OK);
 assert(explorer_dispatch_tracked_move(first,request,reverse_false_success,&x)==PO64_OK);
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_UNCERTAIN&&writes==before);
 assert(find(&a).entry.target==row.entry.target);
 assert(ex120_submit_edit(first,o.pid,o.handle,o.root,packet,sizeof packet,&request)==PO64_OK);
 assert(explorer_dispatch_tracked_move(first,request+1,reverse179_dispatch,&x)==PO64_STALE&&!x.calls);
 struct ex133_contexts contexts={0};struct ex133_context first_node={0},second_node={0};
 assert(ex133_context_attach(&contexts,&second_node,second));
 assert(ex133_context_attach(&contexts,&first_node,first));
 assert(!explorer_context_pump(&contexts,false,reverse179_dispatch,&x)&&x.calls==1&&first->state==1&&writes==before);
 /* A deferred tracked move must not stop another window's read request. */
 const struct nf85_owner peer=second->scope.owner;
 uint64_t read_request;uint8_t read_receipt[EX112_WIRE_BYTES];
 assert(ex112_submit(second,peer.pid,peer.handle,peer.root,1,0,&read_request)==PO64_OK);
 assert(explorer_context_pump(&contexts,false,reverse179_dispatch,&x)&&x.calls==2&&second->state==2&&first->state==1);
 assert(ex112_take(second,peer.pid,peer.handle,peer.root,read_request,read_receipt,sizeof read_receipt)==PO64_STALE);
 x.defer=false;
 assert(explorer_context_pump(&contexts,false,reverse179_dispatch,&x)&&x.calls==3&&first->state==2);
 assert(explorer_dispatch_tracked_move(first,request,reverse179_dispatch,&x)==PO64_STALE&&x.calls==3);
 puts("REVERSE181 supervisor scheduling: deferred tracked move, independent read, exact terminal receipt PASS");
 assert(!ex112_pump(first)&&find(&bkey).entry.target==row.entry.target);
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
 assert(rev169_get(receipt,8)==s->snapshot.mount&&rev169_get(receipt+8,8)==s->snapshot.sequence);
 assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_DENIED);
 assert(second->scope.snapshot.mount==fs.mount_id&&!po64_snapshot_available(&fs,second->scope.snapshot));
 struct sp133_catalog_binding binding;assert(sp133_catalog_bind(&fs,s->users,&binding)==PO64_OK);
 struct po64_snapshot old=snap();struct rev175_volume_id id={7,19};struct rev173_summary summary;
 assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.latest.id);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 old=snap();assert(rev177_scoped_undo(&fs,s->users,&binding,old,id,summary.latest.id)==PO64_OK);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 assert(find(&a).entry.target==row.entry.target);
 /* A later unsupported change must not expose an older valid undo. */
 row=find(&a);old=snap();
 assert(rev177_scoped_move(&fs,s->users,&binding,old,id,&row,&bkey)==PO64_OK);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 old=snap();
 assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.latest.id);
 uint64_t older_id=summary.latest.id;
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 struct sd64_key created=key(s->directory_root,"Reverse-barrier-created.txt");
 if(extended){
  /* A real ordinary create now records the boundary before using the
   * existing restricted editor. Refuse a callback that only claims OK. */
  assert(ex119_refresh(s,o.pid,o.handle,o.root)==PO64_OK);
  uint8_t create_packet[EX120_EDIT_BYTES]={0};
  put(create_packet,1,4);
  put(create_packet+4,EX119_FILE,4);
  put(create_packet+12,created.length,4);
  put(create_packet+16,s->snapshot.mount,8);
  put(create_packet+24,s->snapshot.sequence,8);
  put(create_packet+32,s->current,8);
  memcpy(create_packet+64,created.name,created.length);
  assert(ex120_submit_edit(first,o.pid,o.handle,o.root,create_packet,sizeof create_packet,&request)==PO64_OK);
  before=writes;
  assert(explorer_dispatch_barrier_create(first,request,reverse_false_barrier,&x)==PO64_OK);
  assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_UNCERTAIN);
  assert(writes==before&&po159_lookup(&fs,snap(),&created,&missing)==PO64_END);

  assert(ex120_submit_edit(first,o.pid,o.handle,o.root,create_packet,sizeof create_packet,&request)==PO64_OK);
  x.defer=true;
  assert(explorer_dispatch_barrier_create(first,request,reverse_create_barrier,&x)==PO64_BUSY);
  assert(first->state==1&&first->id==request&&writes==before);
  assert(!memcmp(first->edit,create_packet,sizeof create_packet));
  x.defer=false;
  assert(explorer_dispatch_barrier_create(first,request,reverse_create_barrier,&x)==PO64_OK);
  assert(first->state==2&&!memcmp(first->edit,create_packet,sizeof create_packet));
  assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
  assert(find(&created).entry.kind==SD64_FILE);
  assert(explorer_dispatch_barrier_create(first,request,reverse_create_barrier,&x)==PO64_STALE);
  assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_DENIED);
  puts("REVERSE187 ordinary create: barrier before mutation, deferred packet, false success denied, exact receipt PASS");
 }else{
  /* Retain the previous shared catalog scenario and its journal workload. */
  old=snap();
  assert(reverse_scoped_record_barrier(&fs,s->users,&binding,old,id)==PO64_OK);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 }
 old=snap();unsigned barrier_writes=writes;
 assert(rev177_scoped_undo(&fs,s->users,&binding,old,id,older_id)==PO64_DENIED&&writes==barrier_writes);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 assert(find(&bkey).entry.target==row.entry.target);
 old=snap();
 assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.barrier_id==older_id+1&&!summary.latest.id);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 /* A newer supported action remains undoable; the older one does not. */
 row=find(&bkey);old=snap();
 assert(rev177_scoped_move(&fs,s->users,&binding,old,id,&row,&a)==PO64_OK);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 old=snap();
 assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.latest.id==older_id+2);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 old=snap();
 assert(rev177_scoped_undo(&fs,s->users,&binding,old,id,summary.latest.id)==PO64_OK);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 old=snap();
 assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&!summary.latest.id&&summary.barrier_id==older_id+1);
 assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 puts("REVERSE182 persistent barrier: protected remount, older undo denied, newer undo allowed, boundary retained PASS");

 /* Competing rename, pending CUT/paste, and idle CUT/COPY marks in
  * the second window use the same protected handoff. */
 for(unsigned variant=0;variant<(extended?4u:2u);++variant){
  const bool pending_peer=variant<2;
  const unsigned mark=variant==3?EX131_MARK_COPY:EX131_MARK_MOVE;
  assert(ex119_refresh(s,o.pid,o.handle,o.root)==PO64_OK);
  assert(ex119_refresh(&second->scope,peer.pid,peer.handle,peer.root)==PO64_OK);
  assert(ex119_allow_edit(&second->scope,peer.pid,peer.handle,peer.root)==PO64_OK);
  assert(s->current==second->scope.current);
  row=find(&bkey);
  const uint64_t source_ordinal=reverse_broker_ordinal(s,&bkey);
  put(packet+4,EX119_RENAME,4);
  put(packet+12,a.length,4);
  put(packet+16,s->snapshot.mount,8);
  put(packet+24,s->snapshot.sequence,8);
  put(packet+32,s->current,8);
  put(packet+40,source_ordinal,8);
  put(packet+48,row.entry.target,8);
  put(packet+56,row.revision,8);
  memset(packet+64,0,256);
  memcpy(packet+64,a.name,a.length);
  uint8_t peer_packet[EX120_EDIT_BYTES];
  memcpy(peer_packet,packet,sizeof peer_packet);
  uint64_t competing_request;
  if(variant){
   put(peer_packet+4,mark,4);
   put(peer_packet+12,bkey.length,4);
   memset(peer_packet+64,0,256);
   memcpy(peer_packet+64,bkey.name,bkey.length);
   unsigned mark_writes=writes;
   assert(ex120_submit_edit(second,peer.pid,peer.handle,peer.root,peer_packet,sizeof peer_packet,&competing_request)==PO64_OK);
   assert(explorer_pump_with_tracking(second,reverse179_dispatch,&x));
   assert(ex112_take(second,peer.pid,peer.handle,peer.root,competing_request,receipt,sizeof receipt)==PO64_OK);
   assert(second->scope.clip_op==mark&&second->cross_clip.active&&writes==mark_writes);
   memcpy(peer_packet,packet,sizeof peer_packet);
   put(peer_packet+4,EX131_PASTE,4);
  }
  assert(ex120_submit_edit(first,o.pid,o.handle,o.root,packet,sizeof packet,&request)==PO64_OK);
  if(pending_peer){
   assert(ex120_submit_edit(second,peer.pid,peer.handle,peer.root,peer_packet,sizeof peer_packet,&competing_request)==PO64_OK);
  }
  contexts.last=0;
  x.defer=true;
  before=writes;
  unsigned prior_calls=x.calls;
  assert(!explorer_context_pump(&contexts,false,reverse179_dispatch,&x));
  const unsigned deferred_calls=pending_peer?2:1;
  assert(x.calls==prior_calls+deferred_calls&&writes==before);
  assert(first->state==1&&first->id==request);
  assert(pending_peer?(second->state==1&&second->id==competing_request):(!second->state&&!second->id));
  assert(!explorer_context_parked(&first_node)&&!explorer_context_parked(&second_node));
  if(variant){
   assert(second->scope.clip_op==mark&&second->cross_clip.active);
   if(pending_peer)assert(!memcmp(second->edit,peer_packet,sizeof peer_packet));
  }

  x.defer=false;
  assert(explorer_context_pump(&contexts,false,reverse179_dispatch,&x));
  assert(x.calls==prior_calls+deferred_calls+1&&first->state==2);
  assert(second->state==(pending_peer?1u:0u));
  assert(!explorer_context_parked(&first_node)&&!explorer_context_parked(&second_node));
  assert(!second->scope.clip_op&&!second->cross_clip.active);
  if(pending_peer)assert(!memcmp(second->edit,peer_packet,sizeof peer_packet));
  assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
  assert(find(&a).entry.target==row.entry.target);
  before=writes;
  if(pending_peer){
   assert(explorer_context_pump(&contexts,false,reverse179_dispatch,&x));
   assert(ex112_take(second,peer.pid,peer.handle,peer.root,competing_request,receipt,sizeof receipt)==PO64_STALE);
   assert(ex112_take(second,peer.pid,peer.handle,peer.root,competing_request,receipt,sizeof receipt)==PO64_DENIED);
  }else{
   assert(!explorer_context_pump(&contexts,false,reverse179_dispatch,&x));
   assert(ex120_submit_edit(second,peer.pid,peer.handle,peer.root,peer_packet,sizeof peer_packet,&competing_request)==PO64_STALE);
  }
  assert(x.calls==prior_calls+deferred_calls+1&&writes==before);
  assert(po159_lookup(&fs,snap(),&bkey,&missing)==PO64_END);

  old=snap();
  assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.latest.id==older_id+3+variant);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
  old=snap();
  assert(rev177_scoped_undo(&fs,s->users,&binding,old,id,summary.latest.id)==PO64_OK);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
 }
 row=find(&bkey);
 assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 if(extended){
  struct po64_row created_row=find(&created);
  assert(po64_change_file(&fs,snap(),&created_row,0)==PO64_OK);
  puts("REVERSE186 idle clipboard: CUT/COPY restored on defer, invalidated after exact source move PASS");
  /* The fixture removed two files directly above, outside the Explorer
   * queues. Refresh both listings before the policy excursion. Rebind
   * deliberately does not advance an already stale listing receipt. */
  assert(ex119_refresh(s,o.pid,o.handle,o.root)==PO64_OK);
  assert(ex119_refresh(&second->scope,peer.pid,peer.handle,peer.root)==PO64_OK);
  /* The real queue must accept a policy-authorized no-write boundary,
   * but still reject an OK-only callback without a restricted remount. */
  old=snap();
  assert(reverse_scoped_retention_set(&fs,s->users,&binding,old,
      REVERSE_RETENTION_UNLIMITED,REVERSE_RETENTION_DISABLED,true)==PO64_OK);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
  old=snap();
  assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK);
  const uint64_t last=summary.last_id;
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
  uint8_t disabled_packet[EX120_EDIT_BYTES]={0};
  put(disabled_packet,1,4);put(disabled_packet+4,EX119_FILE,4);
  put(disabled_packet+12,created.length,4);put(disabled_packet+16,s->snapshot.mount,8);
  put(disabled_packet+24,s->snapshot.sequence,8);put(disabled_packet+32,s->current,8);
  memcpy(disabled_packet+64,created.name,created.length);
  assert(s->snapshot.mount==fs.mount_id&&s->snapshot.sequence==fs.pair.sequence);
  assert(ex120_submit_edit(first,o.pid,o.handle,o.root,disabled_packet,sizeof disabled_packet,&request)==PO64_OK);
  const enum po64_status disabled_dispatch =
      explorer_dispatch_barrier_create(first,request,reverse_create_barrier,&x);
  if(disabled_dispatch!=PO64_OK)
   fprintf(stderr,"REVERSE230 disabled create dispatch status=%u\n",(unsigned)disabled_dispatch);
  assert(disabled_dispatch==PO64_OK);
  assert(ex112_take(first,o.pid,o.handle,o.root,request,receipt,sizeof receipt)==PO64_OK);
  created_row=find(&created);
  assert(created_row.entry.kind==SD64_FILE);
  assert(ex119_refresh(s,o.pid,o.handle,o.root)==PO64_OK);
  assert(ex119_refresh(&second->scope,peer.pid,peer.handle,peer.root)==PO64_OK);
  old=snap();
  assert(rev175_scoped_summary(&fs,s->users,&binding,old,&summary)==PO64_OK&&summary.last_id==last);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
  old=snap();
  assert(reverse_scoped_retention_set(&fs,s->users,&binding,old,
      REVERSE_RETENTION_DISABLED,REVERSE_RETENTION_UNLIMITED,true)==PO64_OK);
  assert(ex133_catalog_rebind(first,&volume,old)==PO64_OK&&ex133_catalog_rebind(second,&volume,old)==PO64_OK);
  created_row=find(&created);
  assert(po64_change_file(&fs,snap(),&created_row,0)==PO64_OK);
  puts("REVERSE230 disabled ordinary create: exact rebound, no journal entry PASS");
 }
 puts("REVERSE185 competing CUT: exact ticket restored on defer, invalidated after remount, no replay PASS");
 puts("REVERSE184 competing requests: deferred restoration, one durable move, stale peer receipt, undo PASS");
 puts("REVERSE179 outer queue handoff: deferred admission, durable rename/undo, two windows, terminal receipt exactly once PASS");
}
/* Test the actual candidate scheduler route rather than calling the
 * create dispatcher directly. The second queue is idle; competing
 * ordinary writes are deliberately not admitted by this test callback. */
static void reverse_scheduled_directory_test(
    struct ex112_queue *first, struct ex112_queue *second)
{
    const struct nf85_owner owner = first->scope.owner;
    const struct nf85_owner peer = second->scope.owner;
    struct ex111_scope *scope = &first->scope;

    /* The previous independent create test removes its own fixture. Seed
     * this deletion test with a separate file before refreshing scopes. */
    const struct sd64_key deletion_file = key(scope->current, "Reverse-scheduled-delete.txt");
    struct po64_row deletion_source;
    assert(po64_create_file(&fs, snap(), &deletion_file, 5, read_pkg, 0,
                            &deletion_source) == PO64_OK);
    assert(ex119_refresh(scope, owner.pid, owner.handle, owner.root) ==
           PO64_OK);
    assert(ex119_refresh(&second->scope, peer.pid, peer.handle,
                         peer.root) == PO64_OK);
    assert(ex119_allow_edit(scope, owner.pid, owner.handle, owner.root) ==
           PO64_OK);

    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, scope->users, &binding) == PO64_OK);
    struct rev173_summary before_history;
    struct po64_snapshot old = snap();
    assert(rev175_scoped_summary(&fs, scope->users, &binding, old,
                                 &before_history) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);

    struct ex133_contexts contexts = {0};
    struct ex133_context first_node = {0}, second_node = {0};
    assert(ex133_context_attach(&contexts, &second_node, second));
    assert(ex133_context_attach(&contexts, &first_node, first));
    struct reverse179_fixture fixture = {first, second, 0, true};
    struct sd64_key path = key(scope->current, "Reverse-scheduled-directory");
    uint8_t packet[EX120_EDIT_BYTES] = {0};
    uint8_t receipt[EX120_RECEIPT_BYTES];
    put(packet, 1, 4);
    put(packet + 4, EX119_DIRECTORY, 4);
    put(packet + 12, path.length, 4);
    put(packet + 16, scope->snapshot.mount, 8);
    put(packet + 24, scope->snapshot.sequence, 8);
    put(packet + 32, scope->current, 8);
    memcpy(packet + 64, path.name, path.length);
    uint64_t request;
    assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                             packet, sizeof packet, &request) == PO64_OK);
    const unsigned before_writes = writes;
    assert(!explorer_context_pump_with_history(
        &contexts, false, reverse179_dispatch, reverse_create_barrier,
        &fixture));
    assert(first->state == 1 && first->id == request &&
           fixture.calls == 1 && writes == before_writes);
    assert(!memcmp(first->edit, packet, sizeof packet));
    struct po64_row missing;
    assert(po159_lookup(&fs, snap(), &path, &missing) == PO64_END);

    fixture.defer = false;
    assert(explorer_context_pump_with_history(
        &contexts, false, reverse179_dispatch, reverse_create_barrier,
        &fixture));
    assert(first->state == 2 && fixture.calls == 2 &&
           !memcmp(first->edit, packet, sizeof packet));
    assert(!explorer_context_pump_with_history(
        &contexts, false, reverse179_dispatch, reverse_create_barrier,
        &fixture));
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_OK);
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_DENIED);
    assert(find(&path).entry.kind == SD64_DIRECTORY);

    struct rev173_summary after_history;
    old = snap();
    assert(rev175_scoped_summary(&fs, scope->users, &binding, old,
                                 &after_history) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    assert(after_history.last_id == before_history.last_id + 1 &&
           after_history.barrier_id == after_history.last_id &&
           !after_history.latest.id && !after_history.pending.id);
    puts("REVERSE192 scheduled directory: defer, durable boundary, "
         "ordinary create, exact receipt and no replay PASS");

    /* Direct copy and replace share the ordinary stream worker. The
     * boundary must be published once before any live cursor is admitted.
     * Use different contents and lengths to distinguish a real replacement
     * from a metadata-only change. */
    const struct sd64_key replacement_path = key(scope->current, "Reverse-replacement-source.txt");
    uint8_t replacement_data[] = {0x52, 0x65, 0x76, 0x65, 0x72, 0x73, 0x65};
    struct po64_row replacement_source;
    assert(po64_create_file(&fs, snap(), &replacement_path,
                            sizeof replacement_data, read_selected,
                            replacement_data, &replacement_source) == PO64_OK);
    const struct sd64_key copy_path = key(scope->current, "Reverse-scheduled-copy.txt");
    struct po64_row previous_copy = {0};
    for (unsigned replace = 0; replace < 2; ++replace) {
        assert(ex119_refresh(scope, owner.pid, owner.handle, owner.root) == PO64_OK);
        assert(ex119_refresh(&second->scope, peer.pid, peer.handle, peer.root) == PO64_OK);
        const struct sd64_key *source_path =
            replace ? &replacement_path : &deletion_file;
        const struct po64_row source = find(source_path);
        memset(packet, 0, sizeof packet);
        put(packet, replace ? 3 : 1, 4);
        put(packet + 4, EX131_COPY_FILE, 4);
        put(packet + 12, copy_path.length, 4);
        put(packet + 16, scope->snapshot.mount, 8);
        put(packet + 24, scope->snapshot.sequence, 8);
        put(packet + 32, scope->current, 8);
        put(packet + 40, reverse_broker_ordinal(scope, source_path), 8);
        put(packet + 48, source.entry.target, 8);
        put(packet + 56, source.revision, 8);
        memcpy(packet + 64, copy_path.name, copy_path.length);

        const unsigned calls_before = fixture.calls;
        const unsigned writes_before = writes;
        assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                                 packet, sizeof packet, &request) == PO64_OK);
        assert(ex131_pause(first, owner.pid, owner.handle, owner.root,
                           request, true) == PO64_OK);
        fixture.defer = true;
        assert(!explorer_context_pump_with_history(
            &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
        assert(first->state == 1 && !first->file.writer.active &&
               first->paused && writes == writes_before &&
               fixture.calls == calls_before + 1);
        fixture.defer = false;
        assert(explorer_context_pump_with_history(
            &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
        assert(first->state == 1 && first->file.writer.active &&
               fixture.calls == calls_before + 2 && !memcmp(first->edit, packet, sizeof packet));
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_BUSY);
        assert(first->paused);
        assert(!explorer_context_pump_with_history(
            &contexts, true, reverse179_dispatch, reverse_create_barrier, &fixture));
        assert(first->file.writer.active && fixture.calls == calls_before + 2);
        assert(ex131_pause(first, owner.pid, owner.handle, owner.root,
                           request, false) == PO64_OK);
        for (unsigned step = 0; step < 32 && first->state == 1; ++step) {
            assert(explorer_context_pump_with_history(
                &contexts, true, reverse179_dispatch, reverse_create_barrier, &fixture));
        }
        assert(first->state == 2 && !first->file.writer.active &&
               fixture.calls == calls_before + 2);
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_OK);
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_DENIED);
        const struct po64_row copied = find(&copy_path);
        const struct po64_row retained = find(source_path);
        assert(copied.entry.target != source.entry.target &&
               copied.bytes == source.bytes && retained.entry.target == source.entry.target &&
               retained.revision == source.revision && retained.bytes == source.bytes);
        assert(replace ? (copied.entry.target == previous_copy.entry.target &&
                          copied.revision == previous_copy.revision + 1) :
                         copied.revision == 1);
        previous_copy = copied;
        const uint8_t *expected_data = replace ? replacement_data : pkg;
        const size_t expected_bytes = replace ? sizeof replacement_data : 5;
        const struct po64_row rows_to_verify[] = {copied, retained};
        for (unsigned i = 0; i < sizeof rows_to_verify / sizeof rows_to_verify[0]; ++i) {
            const struct po64_row *row = &rows_to_verify[i];
            uint64_t token = 0;
            struct exact data_check = {expected_data, expected_bytes, 0};
            assert(row->bytes == expected_bytes);
            assert(po64_grant(&fs, 77, &row->entry.key, row->entry.target,
                              row->revision, &token) == PO64_OK);
            assert(po64_read(&fs, 77, token, check_data, &data_check) == PO64_OK);
            assert(data_check.seen == expected_bytes);
            assert(po64_revoke(&fs, 77, token) == PO64_OK);
        }

        old = snap();
        struct rev173_summary copied_history;
        assert(rev175_scoped_summary(&fs, scope->users, &binding, old, &copied_history) == PO64_OK);
        assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
        assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
        assert(copied_history.last_id == after_history.last_id + 1 &&
               copied_history.barrier_id == copied_history.last_id &&
               !copied_history.latest.id && !copied_history.pending.id);
        after_history = copied_history;
    }
    puts("REVERSE205 direct copy and replace: boundary before stream, exact receipt and no duplicate publication PASS");

    /* Delete the objects owned by this fixture. Neither operation is an undo. */
    const struct sd64_key targets[] = {path, deletion_file, copy_path, replacement_path};
    for (unsigned index = 0; index < sizeof targets / sizeof targets[0]; ++index) {
        assert(ex119_refresh(scope, owner.pid, owner.handle, owner.root) == PO64_OK);
        assert(ex119_refresh(&second->scope, peer.pid, peer.handle, peer.root) == PO64_OK);
        const struct po64_row source = find(&targets[index]);
        assert(source.entry.kind == (index ? SD64_FILE : SD64_DIRECTORY));
        memset(packet, 0, sizeof packet);
        put(packet, 1, 4);
        put(packet + 4, EX119_DELETE, 4);
        put(packet + 16, scope->snapshot.mount, 8);
        put(packet + 24, scope->snapshot.sequence, 8);
        put(packet + 32, scope->current, 8);
        put(packet + 40, reverse_broker_ordinal(scope, &targets[index]), 8);
        put(packet + 48, source.entry.target, 8);
        put(packet + 56, source.revision, 8);

        /* The original ordinal cannot authorize a different object or
         * revision. Reject both before calling the history publisher. */
        const unsigned rejected_writes = writes;
        const unsigned rejected_calls = fixture.calls;
        for (unsigned wrong = 0; wrong < 2; ++wrong) {
            const size_t field_offset = wrong ? 56 : 48;
            const uint64_t expected = wrong ? source.revision : source.entry.target;
            const uint64_t invalid = expected == UINT64_MAX ? expected - 1 : expected + 1;
            put(packet + field_offset, invalid, 8);
            assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                                     packet, sizeof packet, &request) == PO64_OK);
            assert(explorer_context_pump_with_history(
                &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
            assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                              request, receipt, sizeof receipt) == PO64_STALE);
            assert(writes == rejected_writes && fixture.calls == rejected_calls &&
                   find(&targets[index]).entry.target == source.entry.target);
            put(packet + field_offset, expected, 8);
        }

        assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                                 packet, sizeof packet, &request) == PO64_OK);
        unsigned unchanged_writes = writes;
        assert(explorer_context_pump_with_history(
            &contexts, false, reverse179_dispatch, reverse_false_barrier, &fixture));
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_UNCERTAIN);
        assert(writes == unchanged_writes &&
               find(&targets[index]).entry.target == source.entry.target);

        assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                                 packet, sizeof packet, &request) == PO64_OK);
        fixture.defer = true;
        assert(!explorer_context_pump_with_history(
            &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
        assert(first->state == 1 && first->id == request &&
               writes == unchanged_writes && !memcmp(first->edit, packet, sizeof packet));
        fixture.defer = false;
        assert(explorer_context_pump_with_history(
            &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
        assert(first->state == 2 && !memcmp(first->edit, packet, sizeof packet));
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_OK);
        assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                          request, receipt, sizeof receipt) == PO64_DENIED);
        assert(po159_lookup(&fs, snap(), &targets[index], &missing) == PO64_END);

        old = snap();
        struct rev173_summary removed;
        assert(rev175_scoped_summary(&fs, scope->users, &binding, old, &removed) == PO64_OK);
        assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
        assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
        assert(removed.last_id == after_history.last_id + 1 &&
               removed.barrier_id == removed.last_id &&
               !removed.latest.id && !removed.pending.id);
        after_history = removed;
    }
    puts("REVERSE203 scheduled delete: stale identity, file/directory, false success, defer, durable barrier, exact receipt PASS");
}

/* Exhaust the small fixture's actual directory bank with empty
 * directories. Data sectors remain free. The failed operation may retire
 * the mount, so check the durable selected pair after a cold login rather
 * than assuming the service can immediately be reused. */
static void reverse_metadata_pressure_test(
    struct usr_runtime *users, struct ac132_gate *gate,
    const struct ac132_login *login, uint64_t profile)
{
    assert(l.dir_sectors == small_metadata_sectors);
    struct sd64_key survivor = key(profile, "Reverse-pressure-survivor.txt");
    struct po64_row original;
    assert(po64_create_file(&fs, snap(), &survivor, 5, read_pkg, 0,
                            &original) == PO64_OK);

    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(),
                                 &history) == PO64_OK);
    assert(history.last_id && history.barrier_id && !history.pending.id);

    struct dc64_state directory = {0};
    struct dc64_workspace directory_work;
    assert(dc64_mount_epoch(&directory, &b, l.owner, l.dir, l.dir_sectors,
                            &directory_work, fs.pair.dir_epoch) == DC64_OK);

    const uint64_t bank_pages = (l.dir_sectors - 2) / 16;
    /* This fixture has eight pages per bank: one internal root and
     * seven leaves. Each leaf holds SD64_FANOUT records. */
    assert(bank_pages == 8);
    const uint64_t max_entries = (bank_pages - 1) * SD64_FANOUT;
    assert(directory.count < max_entries && max_entries < fs.node_cap);

    for (uint64_t entry = directory.count; entry < max_entries; ++entry) {
        char name[64];
        int length = snprintf(name, sizeof name, "Reverse-pressure-%llu",
                              (unsigned long long)entry);
        assert(length > 0 && (size_t)length < sizeof name);
        struct sd64_key path = key(profile, name);
        assert(po64_mkdir(&fs, snap(), &path, 0) == PO64_OK);
    }

    struct sfs64_space space;
    assert(po116_space(&fs, snap(), 0, &space) == PO64_OK);
    assert(space.free_sectors > 0);
    const struct po64_snapshot full = snap();
    const uint64_t id_floor = fs.pair.id_floor;
    struct sd64_key rejected = key(profile, "Reverse-pressure-rejected");
    assert(po64_mkdir(&fs, full, &rejected, 0) == PO64_FULL);

    assert(usr_lock(users) == USR_OK);
    cold();
    uint32_t session;
    assert(ac132_enter_session(&fs, users, gate, 2, 0, login,
                               &session) == PO64_OK);
    assert(fs.pair.sequence == full.sequence && fs.pair.id_floor == id_floor);
    struct po64_row absent;
    assert(po159_lookup(&fs, snap(), &rejected, &absent) == PO64_END);
    struct po64_row retained = find(&survivor);
    assert(retained.entry.target == original.entry.target &&
           retained.revision == original.revision &&
           retained.bytes == original.bytes);
    uint64_t token = 0;
    struct exact data_check = {pkg, 5, 0};
    assert(po64_grant(&fs, 77, &survivor, retained.entry.target,
                      retained.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data_check) == PO64_OK &&
           data_check.seen == 5 && po64_revoke(&fs, 77, token) == PO64_OK);

    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    struct rev173_summary recovered;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(),
                                 &recovered) == PO64_OK);
    assert(recovered.last_id == history.last_id &&
           recovered.barrier_id == history.barrier_id &&
           recovered.latest.id == history.latest.id &&
           recovered.pending.id == history.pending.id);
    printf("REVERSE190 metadata pressure: %llu entries, %llu free data "
           "sectors, FULL, cold file and protected history preserved PASS\n",
           (unsigned long long)max_entries,
           (unsigned long long)space.free_sectors);

    /* A durable boundary also consumes metadata. A full volume must not
     * claim that the boundary was recorded or enable an ordinary mutation.
     * The protected mount gate can translate a failed publication into
     * UNCERTAIN when the filesystem service has retired its mount. */
    const struct po64_snapshot before_barrier = snap();
    const struct rev175_volume_id volume_identity = {7, 19};
    const enum po64_status barrier_status = reverse_scoped_record_barrier(
        &fs, users, &binding, before_barrier, volume_identity);
    assert(barrier_status == PO64_FULL ||
           barrier_status == PO64_UNCERTAIN);
    if (barrier_status == PO64_UNCERTAIN) {
        assert(!fs.active);
    } else {
        assert(fs.active && fs.namespace_root == profile &&
               fs.namespace_session == session &&
               fs.pair.sequence == before_barrier.sequence);
    }

    assert(usr_lock(users) == USR_OK);
    cold();
    assert(ac132_enter_session(&fs, users, gate, 3, 0, login,
                               &session) == PO64_OK);
    assert(fs.pair.sequence == before_barrier.sequence &&
           fs.pair.id_floor == id_floor);
    assert(po159_lookup(&fs, snap(), &rejected, &absent) == PO64_END);
    retained = find(&survivor);
    assert(retained.entry.target == original.entry.target &&
           retained.revision == original.revision &&
           retained.bytes == original.bytes);
    data_check.seen = 0;
    assert(po64_grant(&fs, 77, &survivor, retained.entry.target,
                      retained.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data_check) == PO64_OK &&
           data_check.seen == 5 && po64_revoke(&fs, 77, token) == PO64_OK);

    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    struct rev173_summary after_failure;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(),
                                 &after_failure) == PO64_OK);
    assert(after_failure.last_id == recovered.last_id &&
           after_failure.barrier_id == recovered.barrier_id &&
           after_failure.latest.id == recovered.latest.id &&
           after_failure.pending.id == recovered.pending.id);
    printf("REVERSE191 full metadata: barrier status=%d, no new "
           "publication, cold file and history preserved PASS\n",
           (int)barrier_status);
}

/* Exercise the protected provider independently of the Explorer route.
 * Keep the original data and ID, including across a cold mount. */
static void reverse_retained_delete_test(struct usr_runtime *users)
{
    const uint64_t profile = fs.namespace_root;
    const uint64_t parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    const struct rev175_volume_id volume_id = {7, 19};
    const struct sd64_key name = key(profile, "Reverse-retained-file.txt");
    struct po64_row original, row;
    assert(po64_create_file(&fs, snap(), &name, 5, read_pkg, 0, &original) == PO64_OK);

    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    const uint64_t next = history.last_id + 1;

    struct po64_row stale = original;
    ++stale.revision;
    unsigned unchanged = writes;
    assert(reverse_scoped_retain_file(&fs, users, &binding, snap(),
                                      volume_id, &stale) == PO64_STALE);
    assert(writes == unchanged && find(&name).entry.target == original.entry.target);
    assert(reverse_scoped_retain_file(&fs, users, &binding, snap(),
                                      volume_id, &original) == PO64_OK);
    assert(fs.namespace_root == profile && fs.namespace_account == account);
    assert(po159_lookup(&fs, snap(), &name, &row) == PO64_END);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.latest.id == next && history.latest.object == original.entry.target &&
           history.latest.revision == original.revision && !history.pending.id);
    struct rev169_record record = history.latest;
    assert(po159_lookup(&fs, snap(), &record.after, &row) == PO64_DENIED);

    struct reverse_history_entry entry;
    unchanged = writes;
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        volume_id, history.last_id, history.clear_id, 0, &entry) == PO64_OK);
    assert(writes == unchanged && entry.record.id == next &&
           entry.record.object == original.entry.target && entry.undo_candidate);
    const struct rev175_volume_id other_volume = {7, 20};
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        other_volume, history.last_id, history.clear_id, 0, &entry) == PO64_OK);
    assert(writes == unchanged && entry.record.id == next && !entry.undo_candidate);
    if (history.count > 1) {
        assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
            volume_id, history.last_id, history.clear_id, 1, &entry) == PO64_OK);
        assert(writes == unchanged && entry.record.id == next - 1 &&
               !entry.undo_candidate);
    }
    entry.record.id = UINT64_MAX;
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        volume_id, history.last_id, history.clear_id, history.count,
        &entry) == PO64_END);
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        volume_id, history.last_id + 1, history.clear_id, 0,
        &entry) == PO64_STALE);
    struct sp133_catalog_binding wrong = binding;
    ++wrong.epoch;
    assert(reverse_scoped_history_entry(&fs, users, &wrong, snap(),
        volume_id, history.last_id, history.clear_id, 0, &entry) == PO64_STALE);
    assert(writes == unchanged && entry.record.id == UINT64_MAX);
    struct reverse_management_review review = {
        .binding = binding, .volume = volume_id, .sequence = snap().sequence,
        .last_id = history.last_id, .clear_id = history.clear_id,
    };
    assert(reverse_management_review_matches(&review, &binding, volume_id,
                                             snap().sequence));
    assert(!reverse_management_review_matches(&review, &wrong, volume_id,
                                              snap().sequence));
    assert(!reverse_management_review_matches(&review, &binding, other_volume,
                                              snap().sequence));
    assert(!reverse_management_review_matches(&review, &binding, volume_id,
                                              snap().sequence + 1));
    struct reverse_history_display display;
    assert(reverse_scoped_history_display(&fs, users, &binding, snap(),
        volume_id, history.last_id, history.clear_id, 0, &display) == PO64_OK);
    assert(display.id == next && display.kind == REVERSE_DISPLAY_DELETE &&
           display.undo_candidate && display.retained_state == REVERSE_RETAINED_AVAILABLE &&
           reverse_history_can_undo(&display) && display.bytes == original.bytes &&
           display.before_length == name.length &&
           !memcmp(display.before_name, name.name, name.length) &&
           !display.after_length);
    for (size_t i = 0; i < sizeof display.after_name; ++i) {
        assert(!display.after_name[i]);
    }
    assert(reverse_scoped_history_display(&fs, users, &binding, snap(),
        other_volume, history.last_id, history.clear_id, 0, &display) == PO64_OK);
    assert(display.kind == REVERSE_DISPLAY_FILE_ACTION && !display.undo_candidate &&
           !display.before_length && !display.after_length);
    display.id = UINT64_MAX;
    assert(reverse_scoped_history_display(&fs, users, &binding, snap(),
        volume_id, history.last_id, history.clear_id, history.count,
        &display) == PO64_END);
    assert(writes == unchanged && display.id == UINT64_MAX);
    assert(reverse_management_review_matches(&review, &binding, volume_id,
                                             snap().sequence));
    puts("REVERSE218 review binding: sequence, session epoch and volume PASS");
    puts("REVERSE215 newest-first history: identity, stale review, volume and read-only PASS");
    puts("REVERSE216 management history: user names only, no protected key PASS");

    cold();
    enum rev169_phase phase;
    enum rev169_position position;
    assert(rev171_inspect(&fs, users, snap(), &record, 7, 19,
                          &phase, &position) == PO64_OK);
    assert(phase == REV169_COMMITTED && position == REV169_AT_AFTER);
    row = find(&record.after);
    assert(rev169_exact(&record, &row, &record.after));
    uint64_t token = 0;
    struct exact data = {pkg, 5, 0};
    assert(po64_grant(&fs, 77, &record.after, row.entry.target, row.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data) == PO64_OK &&
           data.seen == 5 && po64_revoke(&fs, 77, token) == PO64_OK);

    /* A replacement at the old name is not overwritten by undo. */
    assert(po64_create_empty(&fs, snap(), &name, 0) == PO64_OK);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    unchanged = writes;
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id, next) == PO64_STALE);
    assert(writes == unchanged && find(&name).entry.target != original.entry.target);
    row = find(&name);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);

    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id, next) == PO64_OK);
    cold();
    assert(rev171_inspect(&fs, users, snap(), &record, 7, 19,
                          &phase, &position) == PO64_OK);
    assert(phase == REV169_UNDONE && position == REV169_AT_BEFORE);
    assert(po159_lookup(&fs, snap(), &record.after, &row) == PO64_END);
    row = find(&name);
    assert(rev169_exact(&record, &row, &record.before));
    data = (struct exact){pkg, 5, 0};
    assert(po64_grant(&fs, 77, &name, row.entry.target, row.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data) == PO64_OK &&
           data.seen == 5 && po64_revoke(&fs, 77, token) == PO64_OK);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    puts("REVERSE207 retained delete: cold restore, exact bytes and identity, conflict and private storage PASS");
}

/* Recover-as publishes a conservative barrier and then an atomic move.
 * Exercise every flush and the first/last sector write of the successful
 * path. A cold mount must contain exactly one copy of the deleted object,
 * with unchanged identity and bytes, and never replace the newer file. */
static void reverse_recovery_fault_matrix(
    struct usr_runtime *users, const struct reverse_management_review *review,
    const struct rev169_record *deletion, const struct po64_row *replacement,
    const struct sd64_key *destination, const uint8_t *replacement_bytes)
{
    const uint64_t profile = fs.namespace_root, parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    uint8_t *baseline = malloc(sizeof durable);
    assert(baseline);
    memcpy(baseline, durable, sizeof durable);

    /* Measure the actual write/flush boundaries, not assumptions about
     * allocator layout. This successful run is an independent test case. */
    unsigned first_write = writes, first_flush = flushes;
    assert(reverse_reviewed_recover_as(&fs, users, &review->binding, snap(),
        review->volume, review, deletion->id, destination, true) == PO64_OK);
    const unsigned write_count = writes - first_write;
    const unsigned flush_count = flushes - first_flush;
    assert(write_count > 1 && flush_count > 1);

    for (unsigned attempt = 0; attempt < flush_count + 2; ++attempt) {
        if (fs.active) assert(po64_unmount(&fs) == PO64_OK);
        memcpy(durable, baseline, sizeof durable);
        cold();
        assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
        struct reverse_management_review current_review = *review;
        assert(sp133_catalog_bind(&fs, users, &current_review.binding) == PO64_OK);
        assert(snap().sequence == review->sequence);
        if (attempt < flush_count)
            fail_flush = flushes + attempt + 1;
        else
            fail = writes + (attempt == flush_count ? 1 : write_count);

        const enum po64_status result = reverse_reviewed_recover_as(
            &fs, users, &current_review.binding, snap(), review->volume,
            &current_review, deletion->id, destination, true);
        assert(result != PO64_OK);
        assert(fail_flush ? flushes == fail_flush : writes == fail);

        /* The next boot sees only durable sectors at the injected fault.
         * No fixture rollback or operation replay occurs during inspection. */
        cold();
        struct po64_row stored, restored, live;
        const enum po64_status retained_status =
            po159_lookup(&fs, snap(), &deletion->after, &stored);
        const enum po64_status restored_status =
            po159_lookup(&fs, snap(), destination, &restored);
        assert((retained_status == PO64_OK && restored_status == PO64_END) ||
               (retained_status == PO64_END && restored_status == PO64_OK));
        const struct po64_row *original =
            retained_status == PO64_OK ? &stored : &restored;
        const struct sd64_key *original_key =
            retained_status == PO64_OK ? &deletion->after : destination;
        assert(rev169_exact(deletion, original, original_key));
        struct exact data = {pkg, 5, 0};
        assert(po132_read_record(&fs, snap(), original, check_data, &data) == PO64_OK &&
               data.seen == 5);
        assert(po159_lookup(&fs, snap(), &deletion->before, &live) == PO64_OK);
        assert(live.entry.target == replacement->entry.target &&
               live.revision == replacement->revision &&
               live.bytes == replacement->bytes);
        data = (struct exact){replacement_bytes, (size_t)replacement->bytes, 0};
        assert(po132_read_record(&fs, snap(), &live, check_data, &data) == PO64_OK &&
               data.seen == replacement->bytes);
        struct rev173_summary history;
        assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
        assert(!history.pending.id && !history.latest.id);
        assert(history.last_id == review->last_id ||
               history.last_id == review->last_id + 1);
        if (restored_status == PO64_OK)
            assert(history.barrier_id == review->last_id + 1);
        assert(!writes && !flushes);
    }

    /* Restore the isolated pre-test fixture for the existing success test. */
    if (fs.active) assert(po64_unmount(&fs) == PO64_OK);
    memcpy(durable, baseline, sizeof durable);
    free(baseline);
    cold();
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    printf("REVERSE257 recover-as faults: %u flushes, first/last write, "
           "cold exact original and replacement PASS\n", flush_count);
}

/* Conflict recovery is a separate, explicitly reviewed action, never an
 * older global undo. Check both identities and contents after a cold mount. */
static void reverse_conflict_recovery_test(struct usr_runtime *users)
{
    const uint64_t profile = fs.namespace_root, parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    const struct rev175_volume_id volume_id = {7, 19};
    const struct sd64_key original_name = key(profile, "Reverse254.txt");
    const struct sd64_key recovery_name = key(profile, "Reverse254-restored.txt");
    const struct sd64_key occupied_name = key(profile, "Reverse254-occupied.txt");
    const struct sd64_key foreign_name = key(1, "Reverse254-foreign.txt");
    struct po64_row original, replacement, row;
    assert(po64_create_file(&fs, snap(), &original_name, 5,
                            read_pkg, 0, &original) == PO64_OK);
    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_retain_file(&fs, users, &binding, snap(),
                                      volume_id, &original) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    const struct rev169_record deletion = history.latest;
    assert(reverse_scoped_record_barrier(&fs, users, &binding, snap(),
                                         volume_id) == PO64_OK);
    static uint8_t other_bytes[3] = {0x64, 0x65, 0x66};
    assert(po64_create_file(&fs, snap(), &original_name, sizeof other_bytes,
                            read_selected, other_bytes, &replacement) == PO64_OK);
    assert(po64_create_empty(&fs, snap(), &occupied_name, 0) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    struct reverse_management_review review = {
        .binding = binding, .volume = volume_id, .sequence = snap().sequence,
        .last_id = history.last_id, .clear_id = history.clear_id,
    };
    unsigned before = writes;
    struct reverse_history_display conflict_display;
    assert(reverse_scoped_history_display(&fs, users, &binding, snap(), volume_id,
        history.last_id, history.clear_id, history.last_id - deletion.id,
        &conflict_display) == PO64_OK);
    assert(conflict_display.kind == REVERSE_DISPLAY_DELETE &&
           conflict_display.retained_state == REVERSE_RETAINED_NAME_CONFLICT &&
           conflict_display.recovery_length == 29 &&
           !memcmp(conflict_display.recovery_name, "restored-", 9) &&
           !memcmp(conflict_display.recovery_name + 25, ".txt", 4) &&
           !reverse_history_can_undo(&conflict_display) && writes == before);
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &review, deletion.id, &recovery_name, false) == PO64_CANCELLED);
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &review, deletion.id, &occupied_name, true) == PO64_STALE);
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &review, deletion.id, &foreign_name, true) == PO64_DENIED);
    struct reverse_management_review stale = review;
    ++stale.sequence;
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &stale, deletion.id, &recovery_name, true) == PO64_STALE);
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
                             deletion.id) == PO64_DENIED);
    assert(writes == before);
    reverse_recovery_fault_matrix(users, &review, &deletion, &replacement,
                                  &recovery_name, other_bytes);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    review.binding = binding;
    assert(review.sequence == snap().sequence);
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &review, deletion.id, &recovery_name, true) == PO64_OK);
    assert(reverse_reviewed_recover_as(&fs, users, &binding, snap(), volume_id,
        &review, deletion.id, &recovery_name, true) == PO64_STALE);
    cold();
    assert(po159_lookup(&fs, snap(), &deletion.after, &row) == PO64_END);
    row = find(&recovery_name);
    assert(rev169_exact(&deletion, &row, &recovery_name));
    uint64_t token;
    struct exact data = {pkg, 5, 0};
    assert(po64_grant(&fs, 77, &recovery_name, row.entry.target, row.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data) == PO64_OK &&
           data.seen == 5 && po64_revoke(&fs, 77, token) == PO64_OK);
    row = find(&original_name);
    assert(row.entry.target == replacement.entry.target &&
           row.revision == replacement.revision && row.bytes == sizeof other_bytes);
    data = (struct exact){other_bytes, sizeof other_bytes, 0};
    assert(po64_grant(&fs, 77, &original_name, row.entry.target, row.revision, &token) == PO64_OK);
    assert(po64_read(&fs, 77, token, check_data, &data) == PO64_OK &&
           data.seen == sizeof other_bytes && po64_revoke(&fs, 77, token) == PO64_OK);
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.barrier_id == review.last_id + 1 &&
           !history.latest.id && !history.pending.id);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    before = writes;
    assert(reverse_scoped_history_display(&fs, users, &binding, snap(), volume_id,
        history.last_id, history.clear_id, history.last_id - deletion.id,
        &conflict_display) == PO64_OK);
    assert(conflict_display.kind == REVERSE_DISPLAY_DELETE &&
           conflict_display.retained_state == REVERSE_RETAINED_MISSING &&
           !conflict_display.recovery_length &&
           !reverse_history_can_undo(&conflict_display) && writes == before);
    cold();
    row = find(&recovery_name);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    row = find(&original_name);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    row = find(&occupied_name);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    puts("REVERSE254 explicit recovery: conflict, consent, stale, scope and cold exact files PASS");
}

/* Exercise the exact pending Explorer request and keep the original
 * packet intact while the protected operation owns the transaction. */
static void reverse_scheduled_retained_delete_test(
    struct ex112_queue *first, struct ex112_queue *second)
{
    struct ex111_scope *scope = &first->scope;
    const struct nf85_owner owner = scope->owner, peer = second->scope.owner;
    const struct sd64_key path = key(scope->directory_root, "Reverse208-delete.txt");
    struct po64_row source, row;
    assert(po64_create_file(&fs, snap(), &path, 5, read_pkg, 0, &source) == PO64_OK);
    assert(ex119_refresh(scope, owner.pid, owner.handle, owner.root) == PO64_OK);
    assert(ex119_refresh(&second->scope, peer.pid, peer.handle, peer.root) == PO64_OK);
    assert(ex119_allow_edit(scope, owner.pid, owner.handle, owner.root) == PO64_OK);

    struct ex133_contexts contexts = {0};
    struct ex133_context first_node = {0}, second_node = {0};
    assert(ex133_context_attach(&contexts, &second_node, second));
    assert(ex133_context_attach(&contexts, &first_node, first));
    struct reverse179_fixture fixture = {first, second, 0, true};
    uint8_t packet[EX120_EDIT_BYTES] = {0}, receipt[EX120_RECEIPT_BYTES];
    put(packet, 1, 4);
    put(packet + 4, EX119_DELETE, 4);
    put(packet + 16, scope->snapshot.mount, 8);
    put(packet + 24, scope->snapshot.sequence, 8);
    put(packet + 32, scope->current, 8);
    put(packet + 40, reverse_broker_ordinal(scope, &path), 8);
    put(packet + 48, source.entry.target, 8);
    put(packet + 56, source.revision, 8);
    uint64_t request;
    unsigned unchanged = writes;
    assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                             packet, sizeof packet, &request) == PO64_OK);
    assert(!explorer_context_pump_with_reverse(
        &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
    assert(first->state == 1 && writes == unchanged && fixture.calls == 1 &&
           !memcmp(first->edit, packet, sizeof packet));
    fixture.defer = false;
    assert(explorer_context_pump_with_reverse(
        &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
    assert(first->state == 2 && fixture.calls == 2 &&
           !memcmp(first->edit, packet, sizeof packet));
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_OK);
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_DENIED);
    assert(po159_lookup(&fs, snap(), &path, &row) == PO64_END);

    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, scope->users, &binding) == PO64_OK);
    struct rev173_summary history;
    struct po64_snapshot old = snap();
    assert(rev175_scoped_summary(&fs, scope->users, &binding, old, &history) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    assert(history.latest.object == source.entry.target && !history.pending.id);
    old = snap();
    const struct rev175_volume_id identity = {7, 19};
    assert(rev177_scoped_undo(&fs, scope->users, &binding, old,
                             identity, history.latest.id) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    row = find(&path);
    assert(rev169_exact(&history.latest, &row, &path));
    puts("REVERSE208 scheduled retained delete and undo PASS");

    /* Permanent deletion must publish a boundary, not another retained
     * file. It uses the same reviewed object and the original packet. */
    old = snap();
    struct reverse_storage_usage usage_before, usage_after;
    assert(reverse_scoped_storage_usage(&fs, scope->users, &binding, old,
                                        identity, &usage_before) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    assert(ex119_refresh(scope, owner.pid, owner.handle, owner.root) == PO64_OK);
    assert(ex119_refresh(&second->scope, peer.pid, peer.handle, peer.root) == PO64_OK);
    row = find(&path);
    memset(packet, 0, sizeof packet);
    put(packet, 1, 4);
    put(packet + 4, EX212_DELETE_PERMANENT, 4);
    put(packet + 16, scope->snapshot.mount, 8);
    put(packet + 24, scope->snapshot.sequence, 8);
    put(packet + 32, scope->current, 8);
    put(packet + 40, reverse_broker_ordinal(scope, &path), 8);
    put(packet + 48, row.entry.target, 8);
    put(packet + 56, row.revision, 8);
    const unsigned calls = fixture.calls;
    assert(ex120_submit_edit(first, owner.pid, owner.handle, owner.root,
                             packet, sizeof packet, &request) == PO64_OK);
    assert(explorer_context_pump_with_reverse(
        &contexts, false, reverse179_dispatch, reverse_create_barrier, &fixture));
    assert(first->state == 2 && fixture.calls == calls + 1 &&
           !memcmp(first->edit, packet, sizeof packet));
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_OK);
    assert(ex112_take(first, owner.pid, owner.handle, owner.root,
                      request, receipt, sizeof receipt) == PO64_DENIED);
    assert(po159_lookup(&fs, snap(), &path, &row) == PO64_END);
    old = snap();
    assert(reverse_scoped_storage_usage(&fs, scope->users, &binding, old,
                                        identity, &usage_after) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    assert(usage_after.retained_files == usage_before.retained_files &&
           usage_after.retained_bytes == usage_before.retained_bytes);
    old = snap();
    assert(rev175_scoped_summary(&fs, scope->users, &binding, old, &history) == PO64_OK);
    assert(ex133_catalog_rebind(first, &volume, old) == PO64_OK);
    assert(ex133_catalog_rebind(second, &volume, old) == PO64_OK);
    assert(history.barrier_id == history.last_id && !history.latest.id);
    puts("REVERSE212 permanent deletion: boundary, no retained payload, exact receipt PASS");
}

/* A fenced retained file is no longer an undo candidate. Reclaim only
 * that exact payload and prove that a later ordinary file survives. */
static void reverse_expired_storage_test(struct usr_runtime *users)
{
    const uint64_t profile = fs.namespace_root;
    const uint64_t parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    const struct rev175_volume_id volume_id = {7, 19};
    const struct sd64_key name = key(profile, "Reverse209-expired.bin");
    const struct sd64_key live = key(profile, "Reverse209-live.bin");
    static uint8_t payload[4096];
    memset(payload, 0x5a, sizeof payload);
    struct po64_row original, row;
    assert(po64_create_file(&fs, snap(), &name, sizeof payload,
                            read_selected, payload, &original) == PO64_OK);
    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_retain_file(&fs, users, &binding, snap(),
                                      volume_id, &original) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    const struct rev169_record expired = history.latest;
    uint64_t released = UINT64_MAX;
    unsigned unchanged = writes;
    assert(reverse_scoped_reclaim_expired(&fs, users, &binding, snap(),
        volume_id, expired.id, &released) == PO64_DENIED);
    assert(released == UINT64_MAX && writes == unchanged);

    /* A real subsequent boundary expires this record, without making
     * another file with the same original name eligible for deletion. */
    assert(reverse_scoped_record_barrier_at(&fs, users, &binding, snap(),
                                            volume_id, UINT64_C(1800000001)) == PO64_OK);
    assert(po64_create_file(&fs, snap(), &name, 5, read_pkg, 0, &row) == PO64_OK);
    const uint64_t replacement_id = row.entry.target;
    assert(po64_create_empty(&fs, snap(), &live, 0) == PO64_OK);
    struct sfs64_space before, after;
    assert(po116_space(&fs, snap(), 0, &before) == PO64_OK);
    const struct rev175_volume_id wrong_volume = {7, 20};
    unchanged = writes;
    assert(reverse_scoped_reclaim_expired(&fs, users, &binding, snap(),
        wrong_volume, expired.id, &released) == PO64_STALE);
    assert(released == UINT64_MAX && writes == unchanged);
    assert(reverse_scoped_reclaim_expired(&fs, users, &binding, snap(),
        volume_id, expired.id, &released) == PO64_OK);
    assert(released == sizeof payload && find(&name).entry.target == replacement_id);
    unchanged = writes;
    released = UINT64_MAX;
    assert(reverse_scoped_reclaim_expired(&fs, users, &binding, snap(),
        volume_id, expired.id, &released) == PO64_END);
    assert(released == UINT64_MAX && writes == unchanged);

    /* The previous recoverable pair may still pin sectors. A later
     * ordinary metadata commit retires that reference. Measure the
     * allocator's free sectors, not just absence of the directory name. */
    row = find(&live);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    cold();
    assert(po159_lookup(&fs, snap(), &expired.after, &row) == PO64_END);
    assert(find(&name).entry.target == replacement_id);
    assert(po116_space(&fs, snap(), 0, &after) == PO64_OK);
    assert(after.free_sectors >= before.free_sectors + sizeof payload / 512);
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.barrier_id > expired.id && !history.latest.id && !history.pending.id);
    row = find(&name);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    puts("REVERSE209 expired payload reclaim: live history protected, exact bytes and free sectors PASS");
}

/* Explicit clear is a durable decision, separate from bounded cleanup.
 * Test on the independent extended installation, not production media. */
static void reverse_retention_policy_test(struct usr_runtime *users)
{
    const uint64_t profile = fs.namespace_root, parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    enum reverse_retention_mode mode = REVERSE_RETENTION_DISABLED;
    unsigned unchanged = writes;
    assert(reverse_scoped_retention_get(&fs, users, &binding, snap(), &mode) == PO64_OK);
    assert(mode == REVERSE_RETENTION_UNLIMITED && writes == unchanged);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        mode, REVERSE_RETENTION_WEEK, false) == PO64_CANCELLED);
    assert(writes == unchanged);
    struct sp133_catalog_binding foreign = binding;
    ++foreign.epoch;
    assert(reverse_scoped_retention_set(&fs, users, &foreign, snap(),
        mode, REVERSE_RETENTION_WEEK, true) == PO64_STALE);
    assert(writes == unchanged);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        mode, REVERSE_RETENTION_WEEK, true) == PO64_OK);
    cold();
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_retention_get(&fs, users, &binding, snap(), &mode) == PO64_OK);
    assert(mode == REVERSE_RETENTION_WEEK);
    unchanged = writes;
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_DISABLED, true) == PO64_STALE);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        mode, mode, true) == PO64_OK && writes == unchanged);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        mode, REVERSE_RETENTION_DISABLED, true) == PO64_OK);
    cold();
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_retention_get(&fs, users, &binding, snap(), &mode) == PO64_OK);
    assert(mode == REVERSE_RETENTION_DISABLED);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        mode, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    uint64_t timestamp = UINT64_MAX;
    struct rtc_calendar_132 calendar = {2024, 2, 29, 0, 0, 0};
    assert(!reverse_calendar_to_utc_seconds(&calendar, false, &timestamp));
    assert(timestamp == UINT64_MAX);
    assert(reverse_calendar_to_utc_seconds(&calendar, true, &timestamp));
    assert(timestamp == UINT64_C(1709164800));
    calendar.year = 2100;
    assert(!reverse_calendar_to_utc_seconds(&calendar, true, &timestamp));
    assert(timestamp == UINT64_C(1709164800));
    calendar = (struct rtc_calendar_132){2000, 2, 29, 0, 0, 0};
    assert(reverse_calendar_to_utc_seconds(&calendar, true, &timestamp));
    assert(timestamp == UINT64_C(951782400));
    calendar = (struct rtc_calendar_132){1970, 1, 1, 0, 0, 0};
    assert(!reverse_calendar_to_utc_seconds(&calendar, true, &timestamp));
    calendar.sec = 1;
    assert(reverse_calendar_to_utc_seconds(&calendar, true, &timestamp) && timestamp == 1);
    calendar.month = 13;
    assert(!reverse_calendar_to_utc_seconds(&calendar, true, &timestamp) && timestamp == 1);
    const uint64_t week = UINT64_C(604800);
    assert(!reverse_retention_expired(REVERSE_RETENTION_WEEK, 0, week));
    assert(!reverse_retention_expired(REVERSE_RETENTION_WEEK, 100, 99));
    assert(!reverse_retention_expired(REVERSE_RETENTION_WEEK, 100, 100 + week - 1));
    assert(reverse_retention_expired(REVERSE_RETENTION_WEEK, 100, 100 + week));
    assert(!reverse_retention_expired(REVERSE_RETENTION_UNLIMITED, 1, UINT64_MAX));
    assert(!reverse_retention_expired(REVERSE_RETENTION_DISABLED, 1, UINT64_MAX));
    puts("REVERSE223 retention preference: cold persistence, consent, stale refusal and week boundary PASS");

    const struct rev175_volume_id volume_id = {7, 19};
    const struct sd64_key original = key(profile, "Reverse228-original.txt");
    const struct sd64_key moved = key(profile, "Reverse228-moved.txt");
    const struct sd64_key disabled_move = key(profile, "Reverse228-disabled.txt");
    struct po64_row row;
    assert(po64_create_file(&fs, snap(), &original, 5, read_pkg, 0, &row) == PO64_OK);
    const uint64_t object = row.entry.target;
    assert(rev177_scoped_move(&fs, users, &binding, snap(), volume_id,
        &row, &moved) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    const uint64_t prior = history.latest.id;
    assert(prior && prior == history.last_id);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_DISABLED, true) == PO64_OK);
    cold();
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.last_id == prior + 1 && history.barrier_id == prior + 1 &&
           !history.latest.id && history.count >= 2);
    unchanged = writes;
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
        prior) == PO64_DENIED);
    row = find(&moved);
    assert(reverse_scoped_retain_file(&fs, users, &binding, snap(),
        volume_id, &row) == PO64_DENIED);
    assert(reverse_scoped_record_barrier(&fs, users, &binding, snap(),
        volume_id) == PO64_OK);
    assert(writes == unchanged);
    assert(rev177_scoped_move(&fs, users, &binding, snap(), volume_id,
        &row, &disabled_move) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.last_id == prior + 1 && !history.latest.id);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_DISABLED, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    row = find(&disabled_move);
    assert(row.entry.target == object);
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
        prior) == PO64_DENIED);
    assert(rev177_scoped_move(&fs, users, &binding, snap(), volume_id,
        &row, &original) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.latest.id == prior + 2);
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
        history.latest.id) == PO64_OK);
    row = find(&disabled_move);
    assert(row.entry.target == object);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    puts("REVERSE228 disabled interval: retained history, ordinary move, safe re-enable PASS");
}

static void reverse_user_clear_test(struct usr_runtime *users)
{
    const uint64_t profile = fs.namespace_root;
    const uint64_t parent = fs.namespace_parent;
    const uint64_t account = fs.namespace_account;
    const uint32_t session = fs.namespace_session;
    const struct rev175_volume_id volume_id = {7, 19};
    const struct sd64_key removed = key(profile, "Reverse210-deleted.txt");
    const struct sd64_key survivor = key(profile, "Reverse210-live.txt");
    static uint8_t payload[64 * 1024];
    memset(payload, 0x6d, sizeof payload);
    struct po64_row row, live;
    assert(po64_create_file(&fs, snap(), &removed, sizeof payload,
                            read_selected, payload, &row) == PO64_OK);
    assert(po64_create_file(&fs, snap(), &survivor, 5, read_pkg, 0, &live) == PO64_OK);
    struct sp133_catalog_binding binding;
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    const uint64_t created_at = UINT64_C(1800000000);
    assert(reverse_scoped_retain_file_at(&fs, users, &binding, snap(),
                                        volume_id, &row, created_at) == PO64_OK);
    struct rev173_summary history;
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.latest.created_at == created_at);
    const struct rev169_record retained = history.latest;
    const uint64_t last = history.last_id;
    struct reverse_storage_usage usage;
    unsigned usage_writes = writes;
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
                                        volume_id, &usage) == PO64_OK);
    assert(writes == usage_writes && usage.retained_files == 1 &&
           usage.retained_bytes == sizeof payload && !usage.expired_bytes &&
           !usage.pending_bytes && usage.history_entries == history.count &&
           usage.journal_records == history.physical_count &&
           usage.journal_bytes == history.physical_count * REV169_BYTES);
    const struct rev175_volume_id wrong_volume = {7, 20};
    usage.retained_bytes = UINT64_MAX;
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
                                        wrong_volume, &usage) == PO64_STALE);
    assert(writes == usage_writes && usage.retained_bytes == UINT64_MAX);
    uint64_t clear = UINT64_MAX;
    unsigned unchanged = writes;
    assert(reverse_scoped_clear_history(&fs, users, &binding, snap(),
        volume_id, last, false, &clear) == PO64_CANCELLED);
    assert(clear == UINT64_MAX && writes == unchanged);
    assert(reverse_scoped_clear_history(&fs, users, &binding, snap(),
        volume_id, last - 1, true, &clear) == PO64_STALE);
    assert(clear == UINT64_MAX && writes == unchanged);
    struct reverse_management_review review = {
        .binding = binding, .volume = volume_id, .sequence = snap().sequence,
        .last_id = last, .clear_id = history.clear_id,
    };
    assert(reverse_reviewed_clear(&fs, users, &binding, snap(),
        volume_id, &review, false, &clear) == PO64_CANCELLED);
    assert(reverse_reviewed_clear(&fs, users, &binding, snap(),
        wrong_volume, &review, true, &clear) == PO64_STALE);
    struct reverse_management_review stale_review = review;
    ++stale_review.sequence;
    assert(reverse_reviewed_clear(&fs, users, &binding, snap(),
        volume_id, &stale_review, true, &clear) == PO64_STALE);
    assert(clear == UINT64_MAX && writes == unchanged);
    assert(reverse_reviewed_clear(&fs, users, &binding, snap(),
        volume_id, &review, true, &clear) == PO64_OK);
    assert(clear == last + 1);
    unchanged = writes;
    uint64_t untouched = UINT64_MAX;
    assert(reverse_reviewed_clear_step(&fs, users, &binding, snap(),
        volume_id, &review, &untouched) == PO64_STALE);
    assert(untouched == UINT64_MAX && writes == unchanged);

    /* Cold boot immediately after the marker: no old undo or UI entry. */
    cold();
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.clear_id == clear && history.last_id == clear &&
           !history.count && !history.latest.id && !history.pending.id);
    struct rev169_record listed;
    assert(rev173_at(&fs, users, snap(), account, profile, 0, &listed) == PO64_END);
    assert(find(&retained.after).entry.target == retained.object);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    struct reverse_history_entry cleared_entry = {0};
    cleared_entry.record.id = UINT64_MAX;
    usage_writes = writes;
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        volume_id, clear, clear, 0, &cleared_entry) == PO64_END);
    assert(reverse_scoped_history_entry(&fs, users, &binding, snap(),
        volume_id, clear, 0, 0, &cleared_entry) == PO64_STALE);
    assert(writes == usage_writes && cleared_entry.record.id == UINT64_MAX);
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
                                        volume_id, &usage) == PO64_OK);
    assert(writes == usage_writes && usage.retained_bytes == sizeof payload &&
           usage.expired_bytes == sizeof payload && !usage.history_entries &&
           usage.clear_id == clear &&
           usage.cleanup_records == history.physical_count - 1);
    const uint64_t free_before_cleanup = usage.free_sectors;
    const uint64_t cleanup_records = usage.cleanup_records;
    assert(cleanup_records > 1);
    uint64_t released = 0, total = 0;
    unchanged = writes;
    assert(reverse_scoped_clear_step(&fs, users, &binding, snap(),
        volume_id, clear - 1, &released) == PO64_STALE);
    assert(writes == unchanged);
    for (uint64_t step = 0; step < cleanup_records; ++step) {
        review = (struct reverse_management_review){
            .binding = binding, .volume = volume_id, .sequence = snap().sequence,
            .last_id = history.last_id, .clear_id = history.clear_id,
        };
        assert(reverse_reviewed_clear_step(&fs, users, &binding, snap(),
            volume_id, &review, &released) == PO64_OK);
        unchanged = writes;
        untouched = UINT64_MAX;
        assert(reverse_reviewed_clear_step(&fs, users, &binding, snap(),
            volume_id, &review, &untouched) == PO64_STALE);
        assert(writes == unchanged && untouched == UINT64_MAX);
        assert(released <= sizeof payload - total);
        total += released;

        /* Reopen the durable disk between cleanup steps. No in-memory
         * cursor may be necessary to resume the confirmed operation. */
        cold();
        assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
        assert(history.clear_id == clear && history.last_id == clear &&
               !history.count && !history.latest.id && !history.pending.id &&
               history.physical_count == cleanup_records - step);
        assert(find(&survivor).entry.target == live.entry.target);
        assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
        assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
        usage_writes = writes;
        assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
                                            volume_id, &usage) == PO64_OK);
        assert(writes == usage_writes &&
               usage.cleanup_records == cleanup_records - step - 1 &&
               usage.retained_bytes == sizeof payload - total &&
               usage.expired_bytes == usage.retained_bytes &&
               !usage.pending_bytes && !usage.history_entries);
    }
    assert(total == sizeof payload);
    assert(reverse_scoped_clear_step(&fs, users, &binding, snap(),
        volume_id, clear, &released) == PO64_END);

    cold();
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.physical_count == 1 && history.first_id == clear &&
           history.clear_id == clear && !history.count && !history.latest.id);
    assert(po159_lookup(&fs, snap(), &retained.after, &row) == PO64_END);
    assert(find(&survivor).entry.target == live.entry.target);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    usage_writes = writes;
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
                                        volume_id, &usage) == PO64_OK);
    assert(writes == usage_writes && !usage.retained_files &&
           !usage.retained_bytes && !usage.expired_bytes &&
           !usage.pending_bytes && !usage.history_entries &&
           !usage.cleanup_records && usage.journal_records == 1 &&
           usage.journal_bytes == REV169_BYTES);
    struct sfs64_space available;
    assert(po116_space(&fs, snap(), 0, &available) == PO64_OK);
    assert(usage.free_sectors == available.free_sectors);
    puts("REVERSE211 exact usage: live, expired and cleared accounting, read-only PASS");
    const struct sd64_key renamed = key(profile, "Reverse210-renamed.txt");
    row = find(&survivor);
    assert(reverse_scoped_move_at(&fs, users, &binding, snap(), volume_id,
                                  &row, &renamed, created_at + 1) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.last_id == clear + 1 && history.count == 1 &&
           history.latest.id == clear + 1 && history.latest.created_at == created_at + 1);
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
                             history.latest.id) == PO64_OK);
    /* A later move and undo retire the previous recoverable pair. Only
     * then require actual allocator space to increase. Keep the survivor
     * present during the measurement so its deletion cannot inflate it. */
    cold();
    row = find(&survivor);
    assert(row.entry.target == live.entry.target && row.revision == live.revision &&
           row.bytes == live.bytes);
    assert(po159_lookup(&fs, snap(), &retained.after, &row) == PO64_END);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(po116_space(&fs, snap(), 0, &available) == PO64_OK);
    assert(available.free_sectors > free_before_cleanup);
    printf("REVERSE214 clear allocator: before=%llu after=%llu retained_bytes=%llu\n",
           (unsigned long long)free_before_cleanup,
           (unsigned long long)available.free_sectors,
           (unsigned long long)total);
    row = find(&survivor);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    puts("REVERSE210 confirmed clear: cold marker, bounded cleanup, preserved live files and monotonic IDs PASS");
    puts("REVERSE214 cold cleanup resume, exact retained bytes and allocator space PASS");
    puts("REVERSE219 reviewed clear: explicit consent, stale refusal and durable cleanup steps PASS");

    /* Start from the surviving clear marker and one dated, undone move.
     * The next records deliberately exercise fresh and unknown dates. */
    struct reverse_expiry_review expiry = {.through_id = UINT64_MAX};
    const uint64_t now = created_at + 1 + UINT64_C(604800);
    unchanged = writes;
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, false, now, &expiry) == PO64_DENIED);
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now, &expiry) == PO64_DENIED);
    assert(writes == unchanged && expiry.through_id == UINT64_MAX);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_WEEK, true) == PO64_OK);
    unchanged = writes;
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now - 1, &expiry) == PO64_OK);
    assert(!expiry.through_id && !expiry.eligible_count && writes == unchanged);
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now, &expiry) == PO64_OK);
    assert(expiry.through_id == clear + 1 && expiry.eligible_count == 1 &&
           expiry.history.last_id == clear + 1 && writes == unchanged);
    assert(reverse_scoped_record_barrier_at(&fs, users, &binding, snap(),
        volume_id, now) == PO64_OK);
    unchanged = writes;
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now, &expiry) == PO64_OK);
    assert(expiry.through_id == clear + 1 && expiry.eligible_count == 1 &&
           expiry.history.last_id == clear + 2 && writes == unchanged);
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now - 1, &expiry) == PO64_STALE);
    assert(expiry.through_id == clear + 1 && writes == unchanged);
    assert(reverse_scoped_record_barrier(&fs, users, &binding, snap(),
        volume_id) == PO64_OK);
    assert(reverse_scoped_record_barrier_at(&fs, users, &binding, snap(),
        volume_id, now + 1) == PO64_OK);
    unchanged = writes;
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now + UINT64_C(604801), &expiry) == PO64_OK);
    assert(expiry.through_id == clear + 2 && expiry.eligible_count == 2 &&
           expiry.history.last_id == clear + 4 && writes == unchanged);
    assert(reverse_scoped_record_barrier_at(&fs, users, &binding, snap(),
        volume_id, now - 1) == PO64_OK);
    unchanged = writes;
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now + UINT64_C(604801), &expiry) == PO64_STALE);
    assert(expiry.through_id == clear + 2 && writes == unchanged);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_WEEK, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    puts("REVERSE226 read-only expiry review: policy, week, fresh, unknown and clock refusal PASS");

    /* Establish a clean boundary after the clock-refusal fixture, then
     * exercise actual retained payload cleanup with a fresh undo target. */
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    uint64_t reset;
    assert(reverse_scoped_clear_history(&fs, users, &binding, snap(), volume_id,
        history.last_id, true, &reset) == PO64_OK);
    /* A stopped manual clear must not be resumed by the weekly worker. */
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_WEEK, true) == PO64_OK);
    struct reverse_maintenance_result maintenance = {.retired_through = UINT64_MAX};
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, now, &maintenance) == PO64_BUSY);
    assert(writes == unchanged && maintenance.retired_through == UINT64_MAX);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_WEEK, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    uint64_t reclaimed;
    enum po64_status cleanup;
    do {
        cleanup = reverse_scoped_clear_step(&fs, users, &binding, snap(),
            volume_id, reset, &reclaimed);
    } while (cleanup == PO64_OK);
    assert(cleanup == PO64_END);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_WEEK, true) == PO64_OK);
    const struct sd64_key old = key(profile, "Reverse227-old.txt");
    const struct sd64_key fresh = key(profile, "Reverse227-fresh.txt");
    const struct sd64_key moved = key(profile, "Reverse227-moved.txt");
    assert(po64_create_file(&fs, snap(), &old, 5, read_pkg, 0, &row) == PO64_OK);
    assert(reverse_scoped_retain_file_at(&fs, users, &binding, snap(),
        volume_id, &row, created_at) == PO64_OK);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    const struct rev169_record old_record = history.latest;
    assert(po64_create_file(&fs, snap(), &fresh, 5, read_pkg, 0, &row) == PO64_OK);
    const uint64_t fresh_object = row.entry.target;
    assert(reverse_scoped_move_at(&fs, users, &binding, snap(),
        volume_id, &row, &moved, now) == PO64_OK);
    assert(reverse_scoped_expiry_review(&fs, users, &binding, snap(),
        volume_id, true, now, &expiry) == PO64_OK);
    assert(expiry.through_id == reset + 1 && expiry.eligible_count == 1);
    uint64_t retired = UINT64_MAX;
    unchanged = writes;
    assert(reverse_scoped_expiry_commit(&fs, users, &binding, snap(),
        volume_id, false, now, &expiry, &retired) == PO64_DENIED);
    struct reverse_expiry_review stale = expiry;
    ++stale.eligible_count;
    assert(reverse_scoped_expiry_commit(&fs, users, &binding, snap(),
        volume_id, true, now, &stale, &retired) == PO64_STALE);
    assert(writes == unchanged && retired == UINT64_MAX);
    assert(reverse_scoped_expiry_commit(&fs, users, &binding, snap(),
        volume_id, true, now, &expiry, &retired) == PO64_OK);
    assert(retired == reset + 1);
    cold();
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.clear_id == retired && history.clear_inclusive &&
           history.last_id == reset + 3 && history.latest.id == reset + 2 &&
           history.count == 2);
    assert(po159_lookup(&fs, snap(), &old_record.after, &row) == PO64_OK);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
        volume_id, &usage) == PO64_OK);
    assert(usage.cleanup_records == 2 && usage.expired_bytes == 5);
    maintenance = (struct reverse_maintenance_result){.retired_through = UINT64_MAX};
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, false, now, &maintenance) == PO64_DENIED);
    assert(writes == unchanged && maintenance.retired_through == UINT64_MAX);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_WEEK, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, now, &maintenance) == PO64_DENIED);
    assert(writes == unchanged && maintenance.retired_through == UINT64_MAX);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_UNLIMITED, REVERSE_RETENTION_WEEK, true) == PO64_OK);
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, now, &maintenance) == PO64_OK);
    assert(maintenance.retired_through == retired && !maintenance.boundary_published &&
           maintenance.reclaimed_bytes == 0);
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, now, &maintenance) == PO64_OK);
    assert(maintenance.retired_through == retired && !maintenance.boundary_published &&
           maintenance.reclaimed_bytes == 5);
    cold();
    assert(rev173_scan(&fs, users, snap(), account, profile, &history) == PO64_OK);
    assert(history.first_id == retired + 1 && history.latest.id == reset + 2);
    assert(po159_lookup(&fs, snap(), &old_record.after, &row) == PO64_END);
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    assert(reverse_scoped_clear_step(&fs, users, &binding, snap(),
        volume_id, retired, &reclaimed) == PO64_END);
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, now, &maintenance) == PO64_END);
    assert(writes == unchanged);
    assert(reverse_scoped_storage_usage(&fs, users, &binding, snap(),
        volume_id, &usage) == PO64_OK && !usage.cleanup_records && !usage.retained_bytes);
    assert(rev177_scoped_undo(&fs, users, &binding, snap(), volume_id,
        reset + 2) == PO64_OK);
    row = find(&fresh);
    assert(row.entry.target == fresh_object);

    /* A second week retires the undone move and the earlier expiry marker.
     * The automatic worker publishes one boundary, then reclaims only one
     * retired journal row per call, leaving the live original file alone. */
    const uint64_t next_week = now + UINT64_C(604800);
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, next_week - 1, &maintenance) == PO64_END);
    assert(writes == unchanged);
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, next_week, &maintenance) == PO64_OK);
    assert(maintenance.boundary_published &&
           maintenance.retired_through == reset + 3 && !maintenance.reclaimed_bytes);
    cold();
    assert(po132_restrict_profile(&fs, profile, parent, account, session) == PO64_OK);
    assert(sp133_catalog_bind(&fs, users, &binding) == PO64_OK);
    for (unsigned i = 0; i < 2; ++i) {
        assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
            volume_id, true, next_week, &maintenance) == PO64_OK);
        assert(!maintenance.boundary_published &&
               maintenance.retired_through == reset + 3 && !maintenance.reclaimed_bytes);
    }
    unchanged = writes;
    assert(reverse_scoped_weekly_step(&fs, users, &binding, snap(),
        volume_id, true, next_week, &maintenance) == PO64_END);
    assert(writes == unchanged);
    assert(rev175_scoped_summary(&fs, users, &binding, snap(), &history) == PO64_OK);
    assert(history.clear_id == reset + 3 && history.first_id == reset + 4 &&
           history.last_id == reset + 4 && !history.latest.id);
    row = find(&fresh);
    assert(row.entry.target == fresh_object && row.bytes == 5);
    assert(po64_change_file(&fs, snap(), &row, 0) == PO64_OK);
    assert(reverse_scoped_retention_set(&fs, users, &binding, snap(),
        REVERSE_RETENTION_WEEK, REVERSE_RETENTION_UNLIMITED, true) == PO64_OK);
    puts("REVERSE227 durable prefix: cold restart, exact reclamation, fresh undo PASS");
    puts("REVERSE233 weekly resume: policy pause, untrusted refusal, bounded reclamation PASS");
    puts("REVERSE234 weekly publication: repeated expiry, cold resume, manual stop, live file preserved PASS");
}

/* A separate installation for the extended Reverse workload. Retain all
 * journal records during its assertions, without consuming the shared
 * catalog/Capsule fixture's finite metadata and data space. */
static void reverse_extended_installation_test(void)
{
    assert(fs.active && po64_unmount(&fs) == PO64_OK);
    memset(&volume, 0, sizeof volume);
    memset(disk, 0, sizeof disk);
    memset(durable, 0, sizeof durable);
    memset(&w, 0, sizeof w);
    writes = fail = reads = flushes = fail_flush = 0;
    attach();
    assert(dc64_provision(&b, 7, l.dir, D) == DC64_OK);
    assert(ir64_provision(&b, 7, l.inode, I, F, 1) == IP64_OK);
    assert(pp64_provision_ids(&b, &l, &w.pair, nodes, 128, current,
                             128, &pair) == PP64_OK);
    mount();
    (void)mkdir(1, "System");
    const uint64_t data = mkdir(1, "Data");
    (void)mkdir(data, "Users");

    struct ac132_gate gate = {0};
    struct ac132_login login = {"ReverseTester", {0, 0}};
    struct ac132_identity identity = {0};
    assert(ac132_create(&fs, &gate, 0, 0, 0, &login,
                        AC132_ADMIN, &identity) == PO64_OK);

    static struct pr_table processes;
    static struct ws_service windows;
    static struct usr_runtime users;
    pr_init(&processes);
    ws_init(&windows);
    assert(usr_init(&users, &processes, &windows) == USR_OK);
    uint32_t session;
    assert(ac132_enter_session(&fs, &users, &gate, 1, 0, &login,
                               &session) == PO64_OK);
    volume.attached = true;
    volume.generation = 1;

    static struct ex112_queue first, second;
    struct pr_admission spec = {PR_NATIVE_USER, 0, 16, 65536, 4096,
                                "Explorer"};
    uint32_t first_pid, second_pid;
    assert(pr_admit(&processes, &spec, &first_pid) == PR_OK);
    assert(usr_bind(&users, session, first_pid, 16) == USR_OK);
    spec.scheduler_handle = 17;
    spec.page_root = 69632;
    assert(pr_admit(&processes, &spec, &second_pid) == PR_OK);
    assert(usr_bind(&users, session, second_pid, 17) == USR_OK);
    assert(ex111_open(&first.scope, &fs, &users, first_pid, 16, 65536,
                      identity.profile_id) == PO64_OK);
    assert(ex111_open(&second.scope, &fs, &users, second_pid, 17, 69632,
                      identity.profile_id) == PO64_OK);
    assert(ex117_bind_volume(&first, &volume, 0) == PO64_OK);
    assert(ex117_bind_volume(&second, &volume, 0) == PO64_OK);
    assert(ex153_bind_state(&first, identity.profile_id) == PO64_OK);
    assert(ex153_bind_state(&second, identity.profile_id) == PO64_OK);

    reverse179_handoff_test(&first, &second, true);
    reverse_scheduled_directory_test(&first, &second);
    reverse_scheduled_retained_delete_test(&first, &second);
    ex112_discard(&first);
    ex112_discard(&second);
    assert(pr_transition(&processes, first_pid, 16, PR_EXITED) == PR_OK);
    assert(pr_transition(&processes, second_pid, 17, PR_EXITED) == PR_OK);
    (void)usr_reconcile(&users);
    reverse_retained_delete_test(&users);
    reverse_conflict_recovery_test(&users);
    reverse_expired_storage_test(&users);
    reverse_user_clear_test(&users);
    reverse_retention_policy_test(&users);
    puts("REVERSE188 extended installation: complete journal and independent fixture PASS");
    reverse_metadata_pressure_test(&users, &gate, &login,
                                   identity.profile_id);
    assert(usr_lock(&users) == USR_OK);
    assert(po64_unmount(&fs) == PO64_OK);
}

static void reverse_broker_test(struct usr_runtime *u,uint64_t profile){
 bool deny=false;struct rev133_service reverse={.memory={&deny,reverse_test_alloc,reverse_test_release}};
 struct sd64_key a=key(profile,"Reverse-broker-a.txt"),b=key(profile,"Reverse-broker-b.txt"),c=key(profile,"Reverse-broker-c.txt");
 struct po64_row row;assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&row)==PO64_OK);
 const uint64_t id=row.entry.target;
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};
 uint32_t first,second;
 assert(pr_admit(u->processes,&spec,&first)==PR_OK&&usr_bind(u,u->selected_session,first,16)==USR_OK);
 spec.scheduler_handle=17;spec.page_root=69632;
 assert(pr_admit(u->processes,&spec,&second)==PR_OK&&usr_bind(u,u->selected_session,second,17)==USR_OK);
 struct ex111_scope one={0},two={0};
 assert(ex111_open(&one,&fs,u,first,16,65536,profile)==PO64_OK);
 assert(ex111_open(&two,&fs,u,second,17,69632,profile)==PO64_OK);
 assert(ex168_bind_move_provider(&one,rev168_broker_move,&reverse)==PO64_INVALID);
 assert(ex119_allow_edit(&one,first,16,65536)==PO64_OK&&ex119_allow_edit(&two,second,17,69632)==PO64_OK);
 assert(ex168_bind_move_provider(&one,rev168_broker_move,&reverse)==PO64_OK);
 assert(ex168_bind_move_provider(&two,rev168_broker_move,&reverse)==PO64_OK);
 uint64_t ordinal=reverse_broker_ordinal(&one,&a);
 struct ex178_move_plan plan={0};unsigned writes_before=writes;
 assert(ex178_plan_move(&one,first,16,65536,EX119_RENAME,ordinal,id,row.revision,0,b.name,b.length,&plan)==PO64_OK);
 assert(plan.source.entry.target==id&&!sd64_compare(&plan.destination,&b)&&plan.at.mount==one.snapshot.mount);
 assert(ex178_plan_move(&one,first,16,65536,EX119_RENAME,ordinal,id+1,row.revision,0,b.name,b.length,&plan)==PO64_STALE);
 assert(ex178_plan_move(&one,first,16,65536,EX119_FILE,0,0,0,0,b.name,b.length,&plan)==PO64_END);
 assert(ex119_edit(&one,first,16,65536,EX131_MARK_MOVE,ordinal,id,row.revision,0,a.name,a.length)==PO64_OK);
 assert(ex178_plan_move(&one,first,16,65536,EX131_PASTE,ordinal,id,row.revision,0,b.name,b.length,&plan)==PO64_OK);
 assert(one.clip_op==EX131_MARK_MOVE&&plan.source.entry.target==id&&writes==writes_before);
 assert(ex119_refresh(&one,first,16,65536)==PO64_OK);
 static struct ex112_queue pending;pending.scope=one;
 uint8_t packet[EX120_EDIT_BYTES]={0};uint64_t request;
 put(packet,1,4);put(packet+4,EX119_RENAME,4);put(packet+12,b.length,4);
 put(packet+16,one.snapshot.mount,8);put(packet+24,one.snapshot.sequence,8);put(packet+32,one.current,8);
 put(packet+40,ordinal,8);put(packet+48,id,8);put(packet+56,row.revision,8);memcpy(packet+64,b.name,b.length);
 assert(ex120_submit_edit(&pending,first,16,65536,packet,sizeof packet,&request)==PO64_OK);
 assert(ex178_queue_plan(&pending,request+1,&plan)==PO64_STALE);
 assert(ex178_queue_plan(&pending,request,&plan)==PO64_OK&&pending.state==1&&pending.id==request);
 assert(plan.source.entry.target==id&&!sd64_compare(&plan.destination,&b)&&writes==writes_before&&!reverse.head);
 ex112_discard(&pending);
 puts("REVERSE178 exact broker planning: rename/CUT-paste, copied queue, stale ID, no mutation or callback PASS");
 deny=true;
 assert(ex119_edit(&one,first,16,65536,EX119_RENAME,ordinal,id,row.revision,0,b.name,b.length)==PO64_FULL);
 assert(find(&a).entry.target==id&&!reverse.head);
 deny=false;
 assert(ex119_edit(&one,first,16,65536,EX119_RENAME,ordinal,id,row.revision,0,b.name,b.length)==PO64_OK);
 struct rev133_view v;
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_OK&&!sd64_compare(&v.after,&b));
 const uint64_t earlier=v.id;
 assert(ex119_edit(&two,second,17,69632,EX119_RENAME,ordinal,id,row.revision,0,c.name,c.length)==PO64_STALE);
 assert(ex119_refresh(&two,second,17,69632)==PO64_OK);
 row=find(&b);ordinal=reverse_broker_ordinal(&two,&b);
 assert(ex119_edit(&two,second,17,69632,EX119_RENAME,ordinal,id,row.revision,0,c.name,c.length)==PO64_OK);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_OK&&v.id>earlier&&!sd64_compare(&v.after,&c));
 assert(rev133_undo(&reverse,&fs,u,earlier)==PO64_STALE);
 assert(rev133_undo(&reverse,&fs,u,v.id)==PO64_OK&&find(&b).entry.target==id);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_OK&&v.id==earlier);
 assert(rev133_undo(&reverse,&fs,u,v.id)==PO64_OK&&find(&a).entry.target==id);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_END);
 ex111_close(&one);ex111_close(&two);rev133_dispose(&reverse);
 assert(pr_transition(u->processes,first,16,PR_EXITED)==PR_OK&&pr_transition(u->processes,second,17,PR_EXITED)==PR_OK);
 (void)usr_reconcile(u);
 puts("REVERSE168 two authenticated file broker scopes: shared history, stale scope, allocation refusal, sequential undo PASS");
}
static void reverse_journal_test(struct usr_runtime *u,uint64_t profile){
 struct sd64_key a=key(profile,"Reverse-journal-a.txt"),b=key(profile,"Reverse-journal-b.txt");
 struct po64_row row;assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&row)==PO64_OK);
 struct sp133_catalog_binding actor;assert(sp133_catalog_bind(&fs,u,&actor)==PO64_OK);
 struct rev169_record r={.id=1,.account=actor.account,.profile=actor.profile,.volume_hi=7,.volume_lo=19,
  .object=row.entry.target,.revision=row.revision,.bytes=row.bytes,.phase=REV169_INTENT,.before=a,.after=b};
 uint8_t wire[REV169_BYTES],again[REV169_BYTES];struct rev169_record decoded={0};
 assert(rev169_encode(&r,wire,sizeof wire)&&rev169_decode(wire,sizeof wire,&decoded));
 assert(rev169_encode(&decoded,again,sizeof again)&&!memcmp(wire,again,sizeof wire));
 assert(wire[7] == '1' && decoded.created_at == 0);
 struct rev169_record dated = r;
 dated.created_at = UINT64_C(1800000000);
 assert(rev169_encode(&dated, wire, sizeof wire) && wire[7] == '2');
 assert(rev169_decode(wire, sizeof wire, &decoded) &&
        decoded.created_at == dated.created_at);
 assert(rev169_encode(&decoded, again, sizeof again) && !memcmp(wire, again, sizeof wire));
 assert(!rev170_same(&r, &decoded) && rev170_same(&dated, &decoded));
 wire[610] ^= 1;
 assert(!rev169_decode(wire, sizeof wire, &decoded) && decoded.created_at == dated.created_at);
 wire[610] ^= 1;
 wire[7] = '1';
 rev169_put(wire + 620, rev169_crc(wire, 620), 4);
 assert(!rev169_decode(wire, sizeof wire, &decoded));
 assert(rev169_encode(&dated, wire, sizeof wire));
 rev169_put(wire + 610, 0, 8);
 rev169_put(wire + 620, rev169_crc(wire, 620), 4);
 assert(!rev169_decode(wire, sizeof wire, &decoded));
 assert(rev169_encode(&dated, wire, sizeof wire));
 wire[618] = 1;
 rev169_put(wire + 620, rev169_crc(wire, 620), 4);
 assert(!rev169_decode(wire, sizeof wire, &decoded));
 assert(rev169_encode(&r, wire, sizeof wire) && rev169_decode(wire, sizeof wire, &decoded));
 assert(!rev169_decode(wire,sizeof wire-1,&decoded)&&decoded.id==1);
 wire[40]^=1;assert(!rev169_decode(wire,sizeof wire,&decoded)&&decoded.id==1);wire[40]^=1;
 wire[73]=1;rev169_put(wire+620,rev169_crc(wire,620),4);
 assert(!rev169_decode(wire,sizeof wire,&decoded));assert(rev169_encode(&r,wire,sizeof wire));
 struct rev169_record barrier={.id=2,.account=actor.account,.profile=actor.profile,
  .volume_hi=7,.volume_lo=19,.phase=REV169_BARRIER};
 assert(rev169_encode(&barrier,wire,sizeof wire)&&rev169_decode(wire,sizeof wire,&decoded));
 assert(decoded.phase==REV169_BARRIER&&!decoded.object&&!decoded.before.parent);
 barrier.before.name[0]='x';assert(!rev169_encode(&barrier,wire,sizeof wire));
 barrier.before.name[0]=0;barrier.object=2;assert(!rev169_encode(&barrier,wire,sizeof wire));
 assert(!rev169_transition(REV169_BARRIER,REV169_UNDO_INTENT));
 assert(rev169_transition(REV169_INTENT,REV169_COMMITTED));
 assert(rev169_transition(REV169_COMMITTED,REV169_UNDO_INTENT));
 assert(rev169_transition(REV169_UNDO_INTENT,REV169_UNDONE));
 assert(!rev169_transition(REV169_UNDONE,REV169_COMMITTED)&&!rev169_transition(REV169_INTENT,REV169_UNDONE));
 enum rev169_position p=REV169_CONFLICT;
 assert(rev169_observe(&r,&fs,u,7,19,&p)==PO64_OK&&p==REV169_AT_BEFORE);
 assert(rev169_observe(&r,&fs,u,7,20,&p)==PO64_STALE&&p==REV169_AT_BEFORE);
 struct rev169_record foreign=r;foreign.account^=UINT64_C(0x100000000);
 assert(rev169_observe(&foreign,&fs,u,7,19,&p)==PO64_DENIED&&p==REV169_AT_BEFORE);
 assert(po64_change_file(&fs,snap(),&row,&b)==PO64_OK);
 assert(rev169_observe(&r,&fs,u,7,19,&p)==PO64_OK&&p==REV169_AT_AFTER);
 assert(po64_create_empty(&fs,snap(),&a,0)==PO64_OK);
 assert(rev169_observe(&r,&fs,u,7,19,&p)==PO64_OK&&p==REV169_CONFLICT);
 struct po64_row other=find(&a);assert(po64_change_file(&fs,snap(),&other,0)==PO64_OK);
 row=find(&b);assert(po64_change_file(&fs,snap(),&row,&a)==PO64_OK);
 assert(rev169_observe(&r,&fs,u,7,19,&p)==PO64_OK&&p==REV169_AT_BEFORE);
 row=find(&a);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 assert(rev169_observe(&r,&fs,u,7,19,&p)==PO64_OK&&p==REV169_CONFLICT);
 puts("REVERSE169 canonical journal record: CRC, phase transitions, authenticated real StyleFS observation, conflicts PASS");
}
static void reverse_store_test(struct usr_runtime *u,uint64_t profile){
 const uint64_t parent=fs.namespace_parent,account=fs.namespace_account;const uint32_t sid=u->selected_session;
 struct sd64_key a=key(profile,"Reverse-store-a.txt"),b=key(profile,"Reverse-store-b.txt");
 struct po64_row row;assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&row)==PO64_OK);
 struct rev169_record r={.id=1,.account=account,.profile=profile,.volume_hi=7,.volume_lo=19,
  .object=row.entry.target,.revision=row.revision,.bytes=row.bytes,.phase=REV169_INTENT,.before=a,.after=b,
  .created_at=UINT64_C(1800000000)},out={0};
 assert(rev170_save(&fs,u,snap(),&r,0)==PO64_DENIED);
 cold(); /* test-only supervisor has no live app brokers at this boundary */
 assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_END);
 enum po64_status created=rev170_save(&fs,u,snap(),&r,0);
 if(created!=PO64_OK)fprintf(stderr,"REVERSE170 create intent status=%d active=%d\\n",(int)created,(int)fs.active);
 assert(created==PO64_OK);
 assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_OK&&out.phase==REV169_INTENT);
 assert(rev170_save(&fs,u,snap(),&r,0)==PO64_DENIED);
 cold();
 assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_OK&&out.phase==REV169_INTENT);
 struct rev169_record bad=r;bad.profile^=UINT64_C(0x100000000);
 assert(rev170_load(&fs,u,snap(),&bad,&out)==PO64_DENIED);
 bad=r;bad.volume_lo++;assert(rev170_load(&fs,u,snap(),&bad,&out)==PO64_STALE);
 assert(out.created_at == r.created_at);
 bad = r;
 ++bad.created_at;
 assert(rev170_load(&fs, u, snap(), &bad, &out) == PO64_STALE);
 bad.phase = REV169_COMMITTED;
 assert(rev170_save(&fs, u, snap(), &bad, REV169_INTENT) == PO64_STALE);
 r.phase=REV169_COMMITTED;
 assert(rev170_save(&fs,u,snap(),&r,REV169_UNDO_INTENT)==PO64_STALE);
 assert(rev170_save(&fs,u,snap(),&r,REV169_INTENT)==PO64_OK);
 cold();assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_OK&&out.phase==REV169_COMMITTED);
 r.phase=REV169_UNDO_INTENT;assert(rev170_save(&fs,u,snap(),&r,REV169_COMMITTED)==PO64_OK);
 r.phase=REV169_UNDONE;assert(rev170_save(&fs,u,snap(),&r,REV169_UNDO_INTENT)==PO64_OK);
 cold();assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_OK&&out.phase==REV169_UNDONE);
 assert(out.created_at == r.created_at);
 struct sd64_key sys=key(1,"System");struct po64_row system=find(&sys);
 struct sd64_key hist=key(system.entry.target,"Reverse.v1");assert(find(&hist).entry.kind==SD64_DIRECTORY);
 assert(po132_restrict_profile(&fs,profile,parent,account,sid)==PO64_OK);
 assert(po159_lookup(&fs,snap(),&hist,&row)==PO64_DENIED);
 assert(rev170_load(&fs,u,snap(),&r,&out)==PO64_DENIED);
 row=find(&a);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 puts("REVERSE170 protected StyleFS journal: phase publication, cold remount, immutable identity, profile refusal PASS");
}
/* Faults in the real block-service write/flush path, not synthetic status
 * injection in Reverse. The saved host fixture is restored ONLY between
 * independent test cases. The recovery path itself sees the exact durable
 * sectors at failure and never rolls back the disk or replays operations. */
static void reverse_fault_matrix(struct usr_runtime *u,struct rev169_record r){
 uint8_t *baseline=malloc(sizeof durable);assert(baseline);
 memcpy(baseline,durable,sizeof durable);
 r.phase=REV169_INTENT;
 for(unsigned undo=0;undo<2;++undo){
  for(unsigned stage=0;stage<3;++stage){
   for(unsigned flush=0;flush<2;++flush){
    if(fs.active)assert(po64_unmount(&fs)==PO64_OK);
    memcpy(durable,baseline,sizeof durable);cold();
    r.phase=REV169_INTENT;
    if(undo){
     assert(rev173_move_next(&fs,u,snap(),&r,7,19)==PO64_OK);
     r.phase=REV169_COMMITTED;
    }
    if(stage>=1)assert(rev171_begin(&fs,u,snap(),&r,7,19,undo!=0)==PO64_OK);
    if(stage>=2)assert(rev171_apply_live(&fs,u,&r,7,19,undo!=0)==PO64_OK);
    struct po64_snapshot at=snap();
    if(flush)fail_flush=flushes+1;else fail=writes+1;
    enum po64_status rc;
    if(stage==0)rc=rev171_begin(&fs,u,at,&r,7,19,undo!=0);
    else if(stage==1)rc=rev171_apply_live(&fs,u,&r,7,19,undo!=0);
    else{
     struct rev169_record result=r;result.phase=undo?REV169_UNDONE:REV169_COMMITTED;
     rc=rev170_save(&fs,u,at,&result,undo?REV169_UNDO_INTENT:REV169_INTENT);
    }
    assert(rc!=PO64_OK);
    assert(flush?flushes==fail_flush:writes==fail);
    cold();
    unsigned before=writes,fl_before=flushes;
    enum rev169_phase phase=0;enum rev169_position pos=REV169_CONFLICT;
    rc=rev171_inspect(&fs,u,snap(),&r,7,19,&phase,&pos);
    if(stage==0&&!undo){
     assert(rc==PO64_END);
     assert(rev171_position(&fs,u,snap(),&r,7,19,&pos)==PO64_OK&&pos==REV169_AT_BEFORE);
    }else{
     assert(rc==PO64_OK);
     enum rev169_phase expected=stage==0?REV169_COMMITTED:undo?REV169_UNDO_INTENT:REV169_INTENT;
     assert(phase==expected);
     assert(pos==(stage==2?(undo?REV169_AT_BEFORE:REV169_AT_AFTER):(undo?REV169_AT_AFTER:REV169_AT_BEFORE)));
    }
    struct rev173_summary summary;
    assert(rev173_scan(&fs,u,snap(),r.account,r.profile,&summary)==PO64_OK);
    if(stage>0){
     assert(summary.pending.id==r.id);
     assert(rev173_undo_latest(&fs,u,snap(),r.account,r.profile,r.id,7,19)==PO64_UNCERTAIN);
     struct rev169_record next=r;next.id++;next.phase=REV169_INTENT;
     assert(rev173_move_next(&fs,u,snap(),&next,7,19)==PO64_UNCERTAIN);
    }else assert(!summary.pending.id);
    assert(writes==before&&flushes==fl_before);
   }
  }
 }
 if(fs.active)assert(po64_unmount(&fs)==PO64_OK);
 memcpy(durable,baseline,sizeof durable);free(baseline);cold();
 puts("REVERSE174 fault matrix: 12 real block write/flush refusals, move/undo intent/mutation/result, cold evidence, no replay PASS");
}
static void reverse_volume_test(struct usr_runtime *u,uint64_t profile){
 /* Synthetic boot receipt only: real filesystem/block grants below.
  * The pre-existing signed boot admission itself is tested separately. */
 struct pg130_boot_context ctx={.magic=PG130_BOOT_MAGIC,.version=PG130_BOOT_VERSION,.size=sizeof ctx,
  .parent=1,.journal_sequence=1,.fs_sequence=1,.object=4,.revision=1,.build=1,.bytes=128,
  .disk_sectors=N+133,.pool_first=100,.pool_sectors=N,.disk_id={3},.control_id={5},
  .pool_id={7,0,0,0,0,0,0,0,19},.public_key={1},.digest={1}};
 struct installed_part data={.first=100,.sectors=N},control={.first=34,.sectors=66};
 memcpy(data.id,ctx.pool_id,16);memcpy(control.id,ctx.control_id,16);
 struct pv64_geometry geo={.start=0,.sectors=N,.dir_sectors=D,.inode_sectors=I,.data_start=1};
 uint64_t generation=0;for(unsigned j=0;j<bs_grant_capacity(&b);++j){
  const struct bs_grant *g=bs_grant_at(&b,j);if(g->token==l.receipt)generation=g->generation;
 }
 assert(generation);
 struct rev175_volume_id id={0};struct po64_snapshot old=snap();unsigned before=writes;
 assert(rev175_bind_system(&fs,old,&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation,0,&id)==PO64_OK);
 assert(id.hi==7&&id.lo==19);
 assert(rev175_bind_system(&fs,old,&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation+1,0,&id)==PO64_STALE);
 data.id[1]^=1;assert(rev175_bind_system(&fs,old,&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation,0,&id)==PO64_STALE);data.id[1]^=1;
 geo.start=1;assert(rev175_bind_system(&fs,old,&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation,0,&id)==PO64_STALE);geo.start=0;
 assert(rev175_bind_system(&fs,old,&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation,&ctx,&id)==PO64_STALE);
 struct sp133_catalog_binding binding;assert(sp133_catalog_bind(&fs,u,&binding)==PO64_OK&&binding.profile==profile);
 struct rev173_summary summary;
 assert(rev175_scoped_summary(&fs,u,&binding,old,&summary)==PO64_OK&&summary.count==5&&summary.pending.id==5);
 assert(fs.namespace_root==profile&&fs.namespace_account==binding.account&&fs.namespace_session==binding.session);
 assert(!po64_snapshot_available(&fs,old)&&writes==before);
 assert(rev177_scoped_undo(&fs,u,&binding,snap(),id,5)==PO64_BUSY&&writes==before);
 assert(fs.namespace_root==profile&&fs.namespace_account==binding.account);
 puts("REVERSE177 dedicated protected mutation gate: durable move/undo, stale ID/mount refusal, pending preserves profile PASS");
 assert(rev175_scoped_summary(&fs,u,&binding,old,&summary)==PO64_STALE);
 assert(rev175_bind_system(&fs,snap(),&ctx,ctx.disk_id,ctx.disk_sectors,&data,&control,&geo,generation,0,&id)==PO64_OK&&id.hi==7&&id.lo==19);
 puts("REVERSE175 installed pool identity adapter: exact GUID/grants, foreign/stale refusal, protected history remount PASS");
}
static void reverse_transaction_test(struct usr_runtime *u,uint64_t profile){
 const uint64_t parent=fs.namespace_parent,account=fs.namespace_account;const uint32_t sid=u->selected_session;
 struct sd64_key a=key(profile,"Reverse-txn-a.txt"),b=key(profile,"Reverse-txn-b.txt");
 struct po64_row row;assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&row)==PO64_OK);
 struct rev169_record r={.id=2,.account=account,.profile=profile,.volume_hi=7,.volume_lo=19,
  .object=row.entry.target,.revision=row.revision,.bytes=row.bytes,.phase=REV169_INTENT,.before=a,.after=b};
 cold();
 enum rev169_phase phase;enum rev169_position pos;
 unsigned before=writes;
 assert(rev171_execute(&fs,u,snap(),&r,7,20,false)==PO64_STALE&&writes==before);
 struct rev169_record outside=r;outside.after=key(1,"Reverse-outside.txt");
 assert(rev171_execute(&fs,u,snap(),&outside,7,19,false)==PO64_DENIED&&writes==before);
 struct rev173_summary history;struct rev169_record listed;
 assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.count==1&&history.last_id==1&&!history.latest.id&&!history.pending.id);
 assert(rev173_move_next(&fs,u,snap(),&r,7,19)==PO64_OK);
 cold();assert(rev171_inspect(&fs,u,snap(),&r,7,19,&phase,&pos)==PO64_OK&&phase==REV169_COMMITTED&&pos==REV169_AT_AFTER);
 assert(find(&b).entry.target==r.object);
 assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.count==2&&history.latest.id==2);
 assert(rev173_at(&fs,u,snap(),account,profile,0,&listed)==PO64_OK&&listed.id==1&&listed.phase==REV169_UNDONE);
 assert(rev173_at(&fs,u,snap(),account,profile,1,&listed)==PO64_OK&&listed.id==2&&listed.phase==REV169_COMMITTED);
 struct rev169_record third=r;third.id=3;third.before=b;third.after=key(profile,"Reverse-txn-third.txt");
 assert(po132_restrict_profile(&fs,profile,parent,account,sid)==PO64_OK);
 struct sp133_catalog_binding gate;assert(sp133_catalog_bind(&fs,u,&gate)==PO64_OK);
 struct rev175_volume_id volume_id={7,19};
 struct po64_snapshot parked=snap();row=find(&b);
 assert(rev177_scoped_move(&fs,u,&gate,parked,volume_id,&row,&third.after)==PO64_OK);
 assert(fs.namespace_root==profile&&fs.namespace_account==account&&fs.namespace_session==sid);
 assert(!po64_snapshot_available(&fs,parked)&&find(&third.after).entry.target==r.object);
 assert(rev177_scoped_move(&fs,u,&gate,parked,volume_id,&row,&third.after)==PO64_STALE);
 cold();assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.latest.id==3);
 before=writes;
 assert(rev173_undo_latest(&fs,u,snap(),account,profile,2,7,19)==PO64_STALE&&writes==before);
 assert(rev173_undo_latest(&fs,u,snap(),account,profile,3,7,20)==PO64_STALE&&writes==before);
 assert(po132_restrict_profile(&fs,profile,parent,account,sid)==PO64_OK);
 assert(sp133_catalog_bind(&fs,u,&gate)==PO64_OK);
 before=writes;assert(rev177_scoped_undo(&fs,u,&gate,snap(),volume_id,2)==PO64_STALE&&writes==before);
 assert(fs.namespace_root==profile);
 assert(rev177_scoped_undo(&fs,u,&gate,snap(),volume_id,3)==PO64_OK);
 assert(fs.namespace_root==profile&&find(&b).entry.target==r.object);
 cold();assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.last_id==3&&history.latest.id==2);
 r.phase=REV169_COMMITTED;
 assert(po64_create_empty(&fs,snap(),&a,0)==PO64_OK);
 before=writes;assert(rev171_execute(&fs,u,snap(),&r,7,19,true)==PO64_STALE&&writes==before);
 row=find(&a);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 assert(rev173_undo_latest(&fs,u,snap(),account,profile,2,7,19)==PO64_OK);
 cold();assert(rev171_inspect(&fs,u,snap(),&r,7,19,&phase,&pos)==PO64_OK&&phase==REV169_UNDONE&&pos==REV169_AT_BEFORE);
 assert(find(&a).entry.target==r.object);
 /* Two distinct cold interruption boundaries; inspection never replays. */
 assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.last_id==3&&!history.latest.id);
 r.id=4;r.phase=REV169_INTENT;
 reverse_fault_matrix(u,r);
 assert(rev171_begin(&fs,u,snap(),&r,7,19,false)==PO64_OK);
 cold();before=writes;
 assert(rev171_inspect(&fs,u,snap(),&r,7,19,&phase,&pos)==PO64_OK&&phase==REV169_INTENT&&pos==REV169_AT_BEFORE&&writes==before);
 assert(rev171_execute(&fs,u,snap(),&r,7,19,false)==PO64_DENIED&&writes==before);
 /* Separate operation, separate file: the unfinished record is NOT resumed. */
 struct sd64_key c=key(profile,"Reverse-txn-c.txt"),d=key(profile,"Reverse-txn-d.txt");
 assert(po64_create_file(&fs,snap(),&c,5,read_pkg,0,&row)==PO64_OK);
 struct rev169_record second=r;second.id=5;second.before=c;second.after=d;
 second.object=row.entry.target;second.revision=row.revision;second.bytes=row.bytes;
 before=writes;assert(rev173_move_next(&fs,u,snap(),&second,7,19)==PO64_UNCERTAIN&&writes==before);
 assert(rev173_undo_latest(&fs,u,snap(),account,profile,2,7,19)==PO64_UNCERTAIN&&writes==before);
 /* Lower-level fixture deliberately injects a second unfinished record. */
 assert(rev171_begin(&fs,u,snap(),&second,7,19,false)==PO64_OK);
 assert(rev171_apply_live(&fs,u,&second,7,19,false)==PO64_OK);
 cold();before=writes;
 assert(rev171_inspect(&fs,u,snap(),&second,7,19,&phase,&pos)==PO64_OK&&phase==REV169_INTENT&&pos==REV169_AT_AFTER&&writes==before);
 assert(find(&d).entry.target==second.object);
 assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_OK&&history.count==5&&history.pending.id==5&&!history.latest.id);
 uint64_t journal_dir;struct po64_snapshot at=snap();
 assert(rev170_profile_dir(&fs,&at,account,profile,false,&journal_dir)==PO64_OK);
 struct sd64_key malformed=key(journal_dir,"not-a-record");assert(po64_create_empty(&fs,snap(),&malformed,0)==PO64_OK);
 assert(rev173_scan(&fs,u,snap(),account,profile,&history)==PO64_CORRUPT);
 row=find(&malformed);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 assert(rev173_scan(&fs,u,snap(),account,profile^UINT64_C(0x100000000),&history)==PO64_DENIED);
 puts("REVERSE173 durable history: ordered undo, next ID, all pending barrier, foreign volume/profile, malformed row PASS");
 assert(po132_restrict_profile(&fs,profile,parent,account,sid)==PO64_OK);
 assert(rev171_inspect(&fs,u,snap(),&second,7,19,&phase,&pos)==PO64_DENIED);
 row=find(&a);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 row=find(&d);assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);
 puts("REVERSE171 durable transaction: rename/undo, cold intent boundaries, no replay, scope and conflict refusal PASS");
}
static void reverse_file_test(struct usr_runtime *u,uint64_t profile){
 bool deny=false;struct rev133_service reverse={.memory={&deny,reverse_test_alloc,reverse_test_release}};
 struct sd64_key a=key(profile,"Reverse-original.txt"),b=key(profile,"Reverse-renamed.txt");
 struct rev133_view v;struct po64_row original,occupied;
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_END);
 assert(po64_create_file(&fs,snap(),&a,5,read_pkg,0,&original)==PO64_OK);
 deny=true;assert(rev133_move(&reverse,&fs,u,&original,&b)==PO64_FULL);
 assert(find(&a).entry.target==original.entry.target);
 deny=false;assert(rev133_move(&reverse,&fs,u,&original,&b)==PO64_OK);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_OK&&v.id&&v.state==REV133_READY);
 assert(!sd64_compare(&v.before,&a)&&!sd64_compare(&v.after,&b));
 assert(rev133_undo(&reverse,&fs,u,v.id+1)==PO64_STALE);
 assert(po64_create_empty(&fs,snap(),&a,0)==PO64_OK);
 assert(rev133_undo(&reverse,&fs,u,v.id)==PO64_DENIED);
 occupied=find(&a);assert(occupied.entry.target!=original.entry.target);
 assert(find(&b).entry.target==original.entry.target);
 assert(po64_change_file(&fs,snap(),&occupied,0)==PO64_OK);
 assert(rev133_undo(&reverse,&fs,u,v.id)==PO64_OK);
 assert(find(&a).entry.target==original.entry.target&&find(&a).bytes==5);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_END);
 struct po64_row r=find(&a);
 assert(rev133_move(&reverse,&fs,u,&r,&b)==PO64_OK);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_OK);
 r=find(&b);assert(po64_change_file(&fs,snap(),&r,0)==PO64_OK);
 assert(po64_create_empty(&fs,snap(),&b,0)==PO64_OK);
 assert(rev133_undo(&reverse,&fs,u,v.id)==PO64_STALE);
 assert(find(&b).entry.target!=original.entry.target);
 assert(usr_lock(u)==USR_OK);
 assert(rev133_view_latest(&reverse,&fs,u,&v)==PO64_DENIED);
 rev133_dispose(&reverse);assert(!reverse.head);
 puts("REVERSE133 same-volume file move: real StyleFS, allocation refusal, exact identity, conflict, stale replacement, lock refusal PASS");
}

static void workspace_independent_import_test(void){
 assert(workspace_carrier&&workspace_carrier_bytes&&fs.active&&po64_unmount(&fs)==PO64_OK);
 memset(&volume,0,sizeof volume);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 memset(&w,0,sizeof w);writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK&&ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 (void)mkdir(1,"Unrelated");(void)mkdir(1,"Unrelated2");(void)mkdir(1,"System");uint64_t data=mkdir(1,"Data");(void)mkdir(data,"Users");
 struct ac132_gate gate={0};struct ac132_login newuser={"WorkspaceReceiver",{0,0}};struct ac132_identity identity={0};
 assert(ac132_create(&fs,&gate,0,0,0,&newuser,AC132_ADMIN,&identity)==PO64_OK);
 struct sd64_key path=key(identity.profile_id,"Workspace-from-USB.capsule");struct po64_row source;
 assert(po64_create_file(&fs,snap(),&path,workspace_carrier_bytes,workspace_carrier_read,0,&source)==PO64_OK);
 assert(!fclose(workspace_carrier));workspace_carrier=0;
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime runtime;
 struct usr_runtime *u=&runtime;pr_init(&processes);ws_init(&windows);assert(usr_init(u,&processes,&windows)==USR_OK);
 uint32_t sid;assert(ac132_enter_session(&fs,u,&gate,1,0,&newuser,&sid)==PO64_OK);expect_empty(u);
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 struct sp133_pi_review ticket={0};struct pp96_reader cursor={0};struct sp133_pi_result result={0};
 struct sd64_key name=key(1,"Restored-workspace");uint8_t owner_sha[32];size_t package_count=0;uint64_t expected_schema[2];
 #define WORKSPACE_PREP() do{assert(sp133_pi_prepare(&fs,u,&source,&cursor,memory,pce_test_provider,0,0,0,&ticket)==PO64_OK);assert(sp133_pi_review_destination(&fs,u,&ticket,0,0)==PO64_OK);}while(0)
 WORKSPACE_PREP();
 assert(ticket.space.kind==SP133_PI_NEW&&ticket.decoded.group.window_count==2&&ticket.decoded.group.data_count==3);
 package_count=ticket.decoded.group.package_count;assert(package_count);
 for(size_t i=0;i<package_count;i++)assert(ticket.packages[i].installed==SP133_PI_PACKAGE_MISSING);
 for(size_t i=0;i<3;i++)assert(ticket.targets[i].kind==SP133_PI_NEW);
 memcpy(owner_sha,ticket.decoded.group.packages[ticket.decoded.group.data[2].owner-1].digest,32);
 for(size_t i=0;i<2;i++)expected_schema[i]=ticket.decoded.group.windows[i].schema;
 unsigned before=writes;
 assert(sp133_pi_restore_new(&fs,u,&ticket,&name,pi_test_closure,pi_test_localize,0,false,0,0,&result)==PO64_DENIED&&!mem.active&&writes==before);
 expect_empty(u);
 WORKSPACE_PREP();
 assert(sp133_pi_restore_exact(&fs,u,&ticket,&name,pi_test_closure,pi_test_localize,0,true,0,0,&result)==PO64_DENIED&&!mem.active&&writes==before);
 WORKSPACE_PREP();
 assert(sp133_pi_restore_new(&fs,u,&ticket,&name,pi_test_closure,pi_test_localize,0,true,0,0,&result)==PO64_OK);
 assert(result.published&&result.installed==package_count&&result.state_trees==1&&result.created==3&&!mem.active&&mem.allocations==mem.releases);
 #undef WORKSPACE_PREP
 assert(usr_lock(u)==USR_OK);cold();assert(ac132_enter_session(&fs,u,&gate,2,0,&newuser,&sid)==PO64_OK);
 struct nas133_entry app={0},entry;struct nta133_review review;size_t n=0;
 for(size_t i=0;i<package_count;i++){
  assert(nas133_entry_at(&fs,u,i,&entry)==PO64_OK);
  assert(nas133_load(&fs,u,&entry,scratch,sizeof scratch,&review,&n)==PO64_OK&&n==entry.bytes);
  if(!memcmp(entry.sha,owner_sha,32))app=entry;
 }
 assert(app.bytes&&nas133_entry_at(&fs,u,package_count,&entry)==PO64_END);
 struct nac133_data_version version={0};uint8_t out[16];
 assert(nas133_data_read(&fs,u,&app,NAC133_SETTINGS,(const uint8_t *)"prefs/active",12,0,out,sizeof out,true,&version)==PO64_OK&&version.copied==7&&!memcmp(out,"updated",7));
 struct sd64_key file=key(identity.profile_id,"Workspace-test.txt");assert(find(&file).bytes==5);
 struct sp133_catalog_binding actor;assert(sp133_catalog_bind(&fs,u,&actor)==PO64_OK);
 uint8_t envelope[1024];assert(result.space.bytes<=sizeof envelope);
 struct batch_snapshot restored={.row=result.space,.bytes={envelope,(size_t)result.space.bytes,0}};
 assert(sp133_catalog_scoped_query(&fs,u,&actor,snap().sequence,batch_read,&restored)==PO64_OK);
 struct sp133_manifest manifest;assert(sp133_verify(sp133_restore_reader,&restored.bytes,restored.bytes.bytes,&manifest)==PO64_OK&&manifest.count==2);
 for(size_t i=0;i<2;i++){
  struct sp133_window window;
  assert(sp133_window_at(sp133_restore_reader,&restored.bytes,restored.bytes.bytes,i,&window)==PO64_OK&&window.schema==expected_schema[i]);
 }
 puts("SPACE133 independent workspace import: blank StyleFS, new user/runtime, carrier only, missing packages and protected settings, file and saved space after cold restart PASS");
 reverse_broker_test(u,identity.profile_id);
 reverse_journal_test(u,identity.profile_id);
 reverse_store_test(u,identity.profile_id);
 reverse_transaction_test(u,identity.profile_id);
 reverse_volume_test(u,identity.profile_id);
 reverse_file_test(u,identity.profile_id);
}
static uint8_t explorer_packet[EX153_STATE_BYTES],explorer_scratch[EX153_STATE_BYTES];
static bool explorer_packet_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 (void)ctx;if(at>sizeof explorer_packet||n>sizeof explorer_packet-at)return false;
 memcpy(p,explorer_packet+at,n);return true;
}
static void explorer_packet_make(uint64_t profile,uint64_t pin,uint32_t flags,const char *name){
 memset(explorer_packet,0,sizeof explorer_packet);put(explorer_packet,UINT32_C(0x31535845),4);put(explorer_packet+4,2,4);
 put(explorer_packet+8,profile,8);put(explorer_packet+16,flags,4);
 uint8_t *p=explorer_packet+32;size_t len=strlen(name);
 put(p,1,4);put(p+4,len,4);put(p+8,pin,8);put(p+32,pin,8);memcpy(p+32+27*8,name,len);
}
static void explorer_provider_test(const struct ac132_identity *a,const struct ac132_identity *buser){
 uint64_t apin=mkdir(a->profile_id,"AlicePinned"),bpin=mkdir(buser->profile_id,"BobPinned");
 struct sd64_key akey=key(a->profile_id,".style-explorer-state"),bkey=key(buser->profile_id,".style-explorer-state");
 struct po64_row row;explorer_packet_make(a->profile_id,apin,3,"AlicePinned");
 assert(po64_create_file(&fs,snap(),&akey,sizeof explorer_packet,explorer_packet_source,0,&row)==PO64_OK);
 explorer_packet_make(buser->profile_id,bpin,0,"BobPinned");
 assert(po64_create_file(&fs,snap(),&bkey,sizeof explorer_packet,explorer_packet_source,0,&row)==PO64_OK);
 uint32_t flags=99;bool present=false;
 assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_DENIED&&flags==99&&!present);
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime u;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&u,&processes,&windows)==USR_OK);
 struct ac132_gate gate={0};struct ac132_login alice={"Alice",{0,0}},bob={"Bob",{0,0}};uint32_t sid;
 assert(ac132_enter_session(&fs,&u,&gate,10,0,&alice,&sid)==PO64_OK);
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 uint8_t seed[32]={39};crypto_ed25519_key_pair(capsule_secret,capsule_key,seed);
 struct sc133_export_ops ops={.write=export_stage_write,.readback=export_stage_read,.sign=export_stage_sign,.cancelled=export_stage_cancel};
 struct sc133_state_manifest m;exported_n=0;unsigned before=writes;
 assert(sc133_export_explorer_preferences(&fs,&u,snap(),memory,&ops,capsule_key,&m)==PO64_OK&&writes==before&&!mem.active);
 assert(m.target.kind==SC133_STATE_BUILTIN&&m.settings==1&&m.data==0&&m.manifest.records==2&&m.paths==16);
 assert(exported_n==SC133_HEADER+70+24+16+4+SC133_PUBLIC_KEY);
 assert(!memcmp(exported+SC133_HEADER+70+24,"appearance.flags",16)&&!memcmp(exported+SC133_HEADER+70+24+16,"\3\0\0\0",4));
 struct sc133_state_manifest verified;assert(sc133_state_verify_for(export_stage_read,0,exported_n,capsule_key,&sc133_explorer_target,&verified)==SC133_OK);
 /* Actual production publication, not the in-memory callback above. */
 struct sd64_key dest=key(a->profile_id,"ExplorerExport.capsule"),foreign=key(buser->profile_id,"Forbidden.capsule");
 struct entropy_fixture entropy={0};struct po64_row published={0},absent;
 #define EXEXPORT(yes) sc133_export_explorer_disk(&fs,&u,snap(),&dest,memory,test_entropy,&entropy,transfer_cancel,0,yes,&published)
 before=writes;assert(EXEXPORT(false)==PO64_DENIED&&!entropy.calls&&writes==before);
 mem.refuse=true;assert(EXEXPORT(true)==PO64_FULL&&!mem.active&&writes==before);mem.refuse=false;
 entropy.fail=true;assert(EXEXPORT(true)==PO64_BUSY&&!mem.active&&writes==before);entropy.fail=false;
 entropy.zero=true;assert(EXEXPORT(true)==PO64_BUSY&&!mem.active&&writes==before);entropy.zero=false;
 export_stop=true;assert(EXEXPORT(true)==PO64_CANCELLED&&!mem.active&&writes==before);export_stop=false;
 assert(sc133_export_explorer_disk(&fs,&u,snap(),&foreign,memory,test_entropy,&entropy,0,0,true,&published)!=PO64_OK&&writes==before);
 transfer_stop_after=writes+1;assert(EXEXPORT(true)==PO64_CANCELLED&&!published.entry.target&&!mem.active);transfer_stop_after=0;
 assert(po159_lookup(&fs,snap(),&dest,&absent)==PO64_END);
 fail=writes+1;assert(EXEXPORT(true)==PO64_UNCERTAIN&&!published.entry.target&&!mem.active);
 assert(usr_lock(&u)==USR_OK);cold();assert(ac132_enter_session(&fs,&u,&gate,10,0,&alice,&sid)==PO64_OK);
 assert(po159_lookup(&fs,snap(),&dest,&absent)==PO64_END);
 assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_OK&&present&&flags==3);
 assert(EXEXPORT(true)==PO64_OK&&published.bytes==exported_n&&!mem.active);
 before=writes;assert(EXEXPORT(true)==PO64_DENIED&&writes==before);
 #undef EXEXPORT
 state_archive_n=0;uint64_t token;
 assert(po64_grant(&fs,77,&dest,published.entry.target,published.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,state_archive_sink,0)==PO64_OK&&state_archive_n==published.bytes&&po64_revoke(&fs,77,token)==PO64_OK);
 uint8_t pk[32];assert(sc133_state_candidate_key(state_archive_read,0,state_archive_n,pk)==SC133_OK);
 assert(sc133_state_verify_for(state_archive_read,0,state_archive_n,pk,&sc133_explorer_target,&verified)==SC133_OK);
 assert(!memcmp(state_archive+state_archive_n-SC133_PUBLIC_KEY-4,"\3\0\0\0",4));
 capsule_n=state_archive_n;memcpy(capsule,state_archive,capsule_n);
 puts("CAPSULE133 Explorer ordinary disk export: scoped destination, entropy, allocator, consent, cancellation, failed write cold recovery, no overwrite, verified actual file PASS");
 assert(usr_lock(&u)==USR_OK);cold();assert(ac132_enter_session(&fs,&u,&gate,11,0,&bob,&sid)==PO64_OK);
 assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_OK&&present&&flags==0);
 struct sd64_key source=key(buser->profile_id,"ExplorerAppearance.capsule");
 assert(po64_create_file(&fs,snap(),&source,capsule_n,write_capsule_file,0,&row)==PO64_OK);
 struct sc133_state_disk_ticket ticket={0};struct pp96_reader cursor={0};
 #define EXPREP() sc133_prepare_state_disk(&fs,&u,&row,&cursor,&sc133_explorer_target,memory,0,0,&ticket)
 #define EXCOMMIT(policy,yes,closed) sc133_commit_explorer_state_disk(&fs,&u,&ticket,policy,yes,closed,0,0)
 before=writes;
 assert(sc133_prepare_state_disk(&fs,&u,&row,&cursor,0,memory,0,0,&ticket)==PO64_DENIED&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK&&EXCOMMIT(SC133_STATE_REPLACE_SELECTED,false,true)==PO64_DENIED&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK&&EXCOMMIT(SC133_STATE_REPLACE_SELECTED,true,false)==PO64_BUSY&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&u,&ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_INVALID&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK&&EXCOMMIT(SC133_STATE_MERGE,true,true)==PO64_DENIED&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK&&EXCOMMIT(SC133_STATE_EXACT,true,true)==PO64_DENIED&&!mem.active&&writes==before);
 assert(EXPREP()==PO64_OK);assert(usr_lock(&u)==USR_OK&&usr_select(&u,sid)==USR_OK);
 assert(EXCOMMIT(SC133_STATE_REPLACE_SELECTED,true,true)==PO64_STALE&&!mem.active&&writes==before);
 /* Closing an Explorer may save preferences and advance the filesystem
  * snapshot. Retire the entire old ticket and require fresh review. */
 struct sc133_explorer_deferred deferred={0};
 #define DEFER() sc133_defer_explorer_state(&fs,&u,&ticket,&deferred)
 #define RESUME(closed) sc133_resume_explorer_state(&fs,&u,&deferred,&cursor,memory,closed,&ticket)
 before=writes;assert(EXPREP()==PO64_OK&&DEFER()==PO64_OK&&deferred.pending&&!mem.active&&writes==before);
 assert(EXCOMMIT(SC133_STATE_REPLACE_SELECTED,true,true)==PO64_STALE);
 assert(RESUME(false)==PO64_BUSY&&deferred.pending&&!mem.active&&writes==before);
 assert(usr_lock(&u)==USR_OK&&usr_select(&u,sid)==USR_OK);
 assert(RESUME(true)==PO64_STALE&&!deferred.pending&&!mem.active&&writes==before);
 /* The same source path with a different revision cannot be resumed. */
 assert(EXPREP()==PO64_OK&&DEFER()==PO64_OK);
 assert(po64_grant_access(&fs,77,&source,row.entry.target,row.revision,PO64_WRITE,&token)==PO64_OK);
 assert(po64_write(&fs,77,token,capsule_n,write_capsule_file,0)==PO64_OK);
 before=writes;assert(RESUME(true)==PO64_STALE&&!deferred.pending&&!mem.active&&writes==before);
 assert(po159_lookup(&fs,snap(),&source,&row)==PO64_OK);
 assert(EXPREP()==PO64_OK&&DEFER()==PO64_OK);
 struct po64_snapshot prior=snap();
 assert(ex153_apply_preferences(&fs,prior,explorer_scratch,1,true,true)==PO64_OK&&snap().sequence>prior.sequence);
 before=writes;assert(RESUME(true)==PO64_OK&&!deferred.pending&&writes==before);
 struct sc133_explorer_preview preview={0};
 assert(sc133_preview_explorer_state_disk(&fs,&u,&ticket,&preview)==PO64_OK&&preview.present&&preview.current==1&&preview.incoming==3&&writes==before);
 assert(sc133_state_disk_live(&fs,&u,&ticket));
 assert(sc133_preview_explorer_state_disk(&fs,&u,&ticket,&preview)==PO64_OK&&writes==before);
 assert(RESUME(true)==PO64_STALE); /* Cannot replay deferred metadata. */
 assert(EXCOMMIT(SC133_STATE_REPLACE_SELECTED,false,true)==PO64_DENIED&&!mem.active&&writes==before);
 assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_OK&&flags==1);
 assert(EXPREP()==PO64_OK&&DEFER()==PO64_OK&&RESUME(true)==PO64_OK);
 assert(EXCOMMIT(SC133_STATE_REPLACE_SELECTED,true,true)==PO64_OK&&!mem.active);
 assert(EXCOMMIT(SC133_STATE_REPLACE_SELECTED,true,true)==PO64_STALE);
 puts("CAPSULE133 Explorer deferred import: old consent retired, live refusal, epoch/revision invalidation, new snapshot review, fresh consent, one shot PASS");
 #undef DEFER
 #undef RESUME
 before=writes;assert(EXPREP()==PO64_OK);
 assert(sc133_preview_explorer_state_disk(&fs,&u,&ticket,&preview)==PO64_OK&&preview.present&&preview.current==3&&preview.incoming==3&&writes==before);
 assert(EXCOMMIT(SC133_STATE_EXACT,true,true)==PO64_OK&&writes==before&&!mem.active);
 assert(sc133_preview_explorer_state_disk(&fs,&u,&ticket,&preview)==PO64_STALE&&writes==before&&preview.current==3);
 puts("CAPSULE133 Explorer preview: actual saved and authenticated incoming flags, differing/equal, no writes, ticket preserved, retired ticket refused PASS");
 assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_OK&&present&&flags==3);
 assert(usr_lock(&u)==USR_OK);cold();
 explorer_packet_make(buser->profile_id,bpin,3,"BobPinned");exact_file(buser->profile_id,".style-explorer-state",explorer_packet,sizeof explorer_packet);
 explorer_packet_make(a->profile_id,apin,3,"AlicePinned");exact_file(a->profile_id,".style-explorer-state",explorer_packet,sizeof explorer_packet);
 exact_file(buser->profile_id,"ExplorerAppearance.capsule",capsule,capsule_n);
 exact_file(a->profile_id,"ExplorerExport.capsule",capsule,capsule_n);
 assert(mem.allocations==mem.releases&&!mem.active&&cap133_pool_audit(&job_bank));
 puts("CAPSULE133 Explorer builtin: actual saved theme/view, signed 4-byte state-only envelope, independent profile import, conflict/no-consent/live guard, one-shot, cold exact local pins retained PASS");
 #undef EXPREP
 #undef EXCOMMIT
}

/* A second independently formatted installation, not merely another account
 * on the first volume. Only the ordinary exported file crosses the boundary. */
static void explorer_independent_installation_test(const struct ac132_identity *source_identity){
 struct sd64_key source=key(source_identity->profile_id,"ExplorerExport.capsule");
 struct po64_row original=find(&source);uint64_t token=0;
 assert(!transfer_file);transfer_file=tmpfile();assert(transfer_file);
 transfer_bytes=original.bytes;transfer_seen=0;
 assert(po64_grant(&fs,77,&source,original.entry.target,original.revision,&token)==PO64_OK);
 assert(po64_read(&fs,77,token,transfer_sink,0)==PO64_OK&&transfer_seen==transfer_bytes&&po64_revoke(&fs,77,token)==PO64_OK&&!fflush(transfer_file));
 assert(po64_unmount(&fs)==PO64_OK);
 memset(&volume,0,sizeof volume);memset(disk,0,sizeof disk);memset(durable,0,sizeof durable);
 memset(&w,0,sizeof w);memset(state_archive,0,sizeof state_archive);state_archive_n=0;
 memset(capsule,0,sizeof capsule);capsule_n=0;memset(explorer_packet,0,sizeof explorer_packet);memset(explorer_scratch,0,sizeof explorer_scratch);
 writes=fail=0;attach();
 assert(dc64_provision(&b,7,l.dir,D)==DC64_OK&&ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);
 assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 (void)mkdir(1,"UnrelatedA");(void)mkdir(1,"UnrelatedB");(void)mkdir(1,"System");uint64_t data=mkdir(1,"Data");(void)mkdir(data,"Users");
 struct ac132_gate gate={0};struct ac132_login receiver={"Receiver",{0,0}};struct ac132_identity identity={0};
 assert(ac132_create(&fs,&gate,0,0,0,&receiver,AC132_ADMIN,&identity)==PO64_OK&&identity.profile_id!=source_identity->profile_id);
 uint64_t pin=mkdir(identity.profile_id,"ReceiverPinned");struct sd64_key preferences=key(identity.profile_id,".style-explorer-state");
 explorer_packet_make(identity.profile_id,pin,0,"ReceiverPinned");struct po64_row row;
 assert(po64_create_file(&fs,snap(),&preferences,sizeof explorer_packet,explorer_packet_source,0,&row)==PO64_OK);
 struct sd64_key incoming=key(identity.profile_id,"FromUSB.capsule");
 assert(po64_create_file(&fs,snap(),&incoming,transfer_bytes,transfer_source,0,&row)==PO64_OK);
 assert(!fclose(transfer_file));transfer_file=0;
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime u;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&u,&processes,&windows)==USR_OK);
 uint32_t sid;assert(ac132_enter_session(&fs,&u,&gate,1,0,&receiver,&sid)==PO64_OK);
 job_pool_test_start();struct job_test_memory mem={0};struct nas133_job_memory memory={&mem,job_alloc,job_release};
 struct sc133_state_disk_ticket ticket={0};struct pp96_reader cursor={0};struct sc133_explorer_preview preview={0};
 unsigned before=writes;
 assert(sc133_prepare_state_disk(&fs,&u,&row,&cursor,&sc133_explorer_target,memory,0,0,&ticket)==PO64_OK);
 assert(sc133_preview_explorer_state_disk(&fs,&u,&ticket,&preview)==PO64_OK&&preview.present&&preview.current==0&&preview.incoming==3&&writes==before);
 assert(sc133_commit_explorer_state_disk(&fs,&u,&ticket,SC133_STATE_REPLACE_SELECTED,false,true,0,0)==PO64_DENIED&&writes==before&&!mem.active);
 assert(sc133_prepare_state_disk(&fs,&u,&row,&cursor,&sc133_explorer_target,memory,0,0,&ticket)==PO64_OK);
 assert(sc133_commit_explorer_state_disk(&fs,&u,&ticket,SC133_STATE_REPLACE_SELECTED,true,true,0,0)==PO64_OK&&!mem.active&&mem.allocations==mem.releases);
 assert(usr_lock(&u)==USR_OK);cold();
 explorer_packet_make(identity.profile_id,pin,3,"ReceiverPinned");exact_file(identity.profile_id,".style-explorer-state",explorer_packet,sizeof explorer_packet);
 assert(ac132_enter_session(&fs,&u,&gate,2,0,&receiver,&sid)==PO64_OK);
 uint32_t flags=0;bool present=false;assert(ex153_portable_preferences(&fs,snap(),explorer_scratch,&flags,&present)==PO64_OK&&present&&flags==3);
 assert(usr_lock(&u)==USR_OK&&cap133_pool_audit(&job_bank));
 puts("CAPSULE133 Explorer independent installation: fresh StyleFS, different IDs, ordinary carrier only, reviewed replacement, cold preferences and destination-local pins PASS");
}

static bool state_replay_mutate,state_replay_fail,state_replay_stop;
static uint64_t state_replay_offset;
static bool read_state_flat(void *ctx,uint64_t at,uint8_t *p,size_t n){
 if(!read_capsule(ctx,at,p,n))return false;
 if(capsule_pass>=2&&at<=state_replay_offset&&state_replay_offset-at<n){
  if(state_replay_fail)return false;
  if(state_replay_mutate)p[state_replay_offset-at]^=1;
  if(state_replay_stop)capsule_last=true;
 }
 return true;
}
static bool state_cancel(void *ctx){(void)ctx;return state_replay_stop&&capsule_last;}
static void state_flat_test(const struct ac132_identity *a,const struct ac132_identity *buser,const uint8_t sha[32],const struct sd64_key *src,const char *dependency_path){
 struct sc133_state_target target={SC133_STATE_CATALOG,1,{0}};memcpy(target.identity,sha,32);
 uint8_t seed[32]={29};crypto_ed25519_key_pair(capsule_secret,capsule_key,seed);
 capsule_n=SC133_HEADER;uint8_t binding[40]={0};put(binding,target.kind,4);put(binding+4,target.schema,4);memcpy(binding+8,sha,32);
 append(SC133_STATE_TARGET,"target",binding,sizeof binding);
 size_t at=capsule_n;append(SC133_SETTINGS,"prefs",(const uint8_t *)"",0);put(capsule+at+4,SC133_DIRECTORY,4);
 append(SC133_SETTINGS,"prefs/frame.ini",(const uint8_t *)"frame=wide",10);
 append(SC133_DATA,"empty",(const uint8_t *)"",0);
 memcpy(capsule,"STYCAP03",8);put(capsule+8,3,4);put(capsule+12,0x8664,4);put(capsule+16,4,8);put(capsule+24,capsule_n-SC133_HEADER,8);resign_capsule();
 memcpy(capsule+capsule_n,capsule_key,32);capsule_n+=32;
 struct sc133_state_manifest m;capsule_pass=0;assert(sc133_state_verify_for(read_capsule,0,capsule_n,capsule_key,&target,&m)==SC133_OK);
 struct po64_row published={0};struct nac133_data_version v={0};uint8_t out[16];
 #define APPLY(actor,yes) sc133_publish_state_flat(&fs,snap(),actor,&target,read_state_flat,0,capsule_n,capsule_key,&m,yes,state_cancel,0,&published)
 #define STATE_READ(actor) nac133_data_read(&fs,actor,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,&v)
 assert(STATE_READ(a)==PO64_DENIED);assert(APPLY(a,false)==PO64_DENIED);assert(APPLY(buser,true)!=PO64_OK&&!published.entry.target);
 struct po64_snapshot stale=snap();(void)mkdir(a->profile_id,"StateTest");assert(sc133_publish_state_flat(&fs,stale,a,&target,read_capsule,0,capsule_n,capsule_key,&m,true,0,0,&published)==PO64_STALE);
 capsule_pass=0;capsule[SC133_HEADER+70+24+5+24+15]^=1;assert(APPLY(a,true)==PO64_DENIED&&!published.entry.target);capsule[SC133_HEADER+70+24+5+24+15]^=1;
 state_replay_offset=SC133_HEADER+70+24+5+24+15;
 capsule_pass=0;state_replay_mutate=true;assert(APPLY(a,true)==PO64_DENIED&&!published.entry.target&&STATE_READ(a)==PO64_DENIED);state_replay_mutate=false;
 capsule_pass=0;state_replay_fail=true;enum po64_status fault=APPLY(a,true);fprintf(stderr,"state replay fault=%d active=%d published=%llu\n",fault,fs.active,(unsigned long long)published.entry.target);assert(fault==PO64_UNCERTAIN&&!published.entry.target);state_replay_fail=false;if(!fs.active||fault==PO64_UNCERTAIN)cold();assert(STATE_READ(a)==PO64_DENIED);
 capsule_pass=0;capsule_last=false;state_replay_stop=true;fault=APPLY(a,true);fprintf(stderr,"state replay cancel=%d active=%d\n",fault,fs.active);assert(fault==PO64_CANCELLED&&!published.entry.target);state_replay_stop=false;if(!fs.active||fault==PO64_UNCERTAIN)cold();assert(STATE_READ(a)==PO64_DENIED);
 struct sd64_key state_dest;assert(nac133_state_flat_destination(&fs,a,sha,false,&state_dest)==PO64_OK);
 struct po64_row hidden;assert(po134_visible_child(&fs,snap(),state_dest.parent,0,&hidden)==PO64_END);
 fail=writes+1;capsule_pass=0;assert(APPLY(a,true)!=PO64_OK&&!published.entry.target);cold();assert(STATE_READ(a)==PO64_DENIED);
 /* Exercise the real scoped session and one-shot review before publication. */
 static struct pr_table review_processes;static struct ws_service review_windows;static struct usr_runtime review_runtime;
 pr_init(&review_processes);ws_init(&review_windows);assert(usr_init(&review_runtime,&review_processes,&review_windows)==USR_OK);
 struct ac132_gate review_gate={0};struct ac132_login review_login={"Alice",{0,0}};uint32_t review_sid;
 assert(ac132_enter_session(&fs,&review_runtime,&review_gate,1,0,&review_login,&review_sid)==PO64_OK);
 struct nas133_entry review_app;assert(nas133_entry_at(&fs,&review_runtime,0,&review_app)==PO64_OK&&!memcmp(review_app.sha,sha,32));
 job_pool_test_start();struct job_test_memory review_mem={0};struct nas133_job_memory review_memory={&review_mem,job_alloc,job_release};
 struct sc133_state_ticket review_ticket={0};
 #define PREP_STATE() sc133_prepare_state_flat(&fs,&review_runtime,&target,read_capsule,0,capsule_n,review_memory,0,0,&review_ticket)
 #define COMMIT_STATE(allow) sc133_commit_state_flat(&fs,&review_runtime,&review_ticket,read_capsule,0,allow,0,0)
 review_mem.refuse=true;assert(PREP_STATE()==PO64_FULL&&!review_ticket.pending&&!review_mem.active);review_mem.refuse=false;
 unsigned before_review=writes;assert(PREP_STATE()==PO64_OK&&writes==before_review&&review_mem.active==2&&sc133_state_flat_live(&fs,&review_runtime,&review_ticket));
 assert(review_ticket.manifest.manifest.records==4&&review_ticket.records[0].flags==SC133_DIRECTORY&&review_ticket.records[1].data_bytes==10&&review_ticket.records[2].data_bytes==0);
 assert(review_ticket.records[1].name_bytes==15&&!memcmp(review_ticket.names+review_ticket.records[1].name_offset,"prefs/frame.ini",15));
 assert(PREP_STATE()==PO64_BUSY&&COMMIT_STATE(false)==PO64_DENIED&&!review_mem.active&&COMMIT_STATE(true)==PO64_STALE&&writes==before_review);
 assert(PREP_STATE()==PO64_OK);sc133_cancel_state_flat(&review_ticket);assert(!review_mem.active&&COMMIT_STATE(true)==PO64_STALE);
 assert(PREP_STATE()==PO64_OK);assert(usr_lock(&review_runtime)==USR_OK&&usr_select(&review_runtime,review_sid)==USR_OK);assert(COMMIT_STATE(true)==PO64_STALE&&!review_mem.active);
 assert(PREP_STATE()==PO64_OK);assert(nas133_entry_at(&fs,&review_runtime,0,&review_app)==PO64_OK);assert(COMMIT_STATE(true)==PO64_STALE&&!review_mem.active);
 assert(PREP_STATE()==PO64_OK);capsule[state_replay_offset]^=1;assert(COMMIT_STATE(true)==PO64_DENIED&&!review_mem.active);capsule[state_replay_offset]^=1;
 /* Actual ordinary capsule file: no archive copy, exact map and original
  * source preserved even though the catalog is privately remounted. */
 struct sd64_key review_path=key(fs.namespace_root,"Settings.capsule");struct po64_row review_source;
 assert(po64_create_file(&fs,snap(),&review_path,capsule_n,write_capsule_file,0,&review_source)==PO64_OK);
 struct sc133_state_disk_ticket review_disk={0};struct pp96_reader review_cursor={0};
 #define PREP_DISK_STATE(row) sc133_prepare_state_disk(&fs,&review_runtime,row,&review_cursor,&target,review_memory,0,0,&review_disk)
 #define COMMIT_DISK_STATE(allow) sc133_commit_state_disk(&fs,&review_runtime,&review_disk,allow,0,0)
 before_review=writes;struct po64_row bad_source=review_source;bad_source.revision++;
 assert(PREP_DISK_STATE(&bad_source)==PO64_STALE&&!review_disk.disk.service&&!review_mem.active);
 bad_source=review_source;bad_source.entry.key.parent=1;
 assert(PREP_DISK_STATE(&bad_source)==PO64_DENIED&&!review_disk.disk.service&&!review_mem.active);
 assert(PREP_DISK_STATE(&review_source)==PO64_OK&&sc133_state_disk_live(&fs,&review_runtime,&review_disk)&&review_mem.active==2&&writes==before_review);
 assert(COMMIT_DISK_STATE(false)==PO64_DENIED&&!review_disk.disk.service&&!review_mem.active&&COMMIT_DISK_STATE(true)==PO64_STALE);
 assert(PREP_DISK_STATE(&review_source)==PO64_OK);struct sfs64_map review_map;
 assert(sfs64_map_decode(review_disk.disk.map,review_disk.disk.map_bytes,review_disk.disk.layout.data_sectors,review_disk.disk.layout.data_start,&review_map));
 struct sfs_extent64 review_extent;uint64_t review_offset;size_t review_n;
 assert(sfs64_map_chunk(&review_map,capsule_n-1,1,&review_extent,&review_offset,&review_n)&&review_n==1);
 uint64_t review_sector=2+D+I+review_extent.first+review_offset/512;assert(review_sector<N);unsigned review_ix=(unsigned)(review_offset%512);
 disk[review_sector][review_ix]^=1;durable[review_sector][review_ix]^=1;
 assert(COMMIT_DISK_STATE(true)==PO64_DENIED&&!review_disk.disk.service&&!review_mem.active);
 disk[review_sector][review_ix]^=1;durable[review_sector][review_ix]^=1;
 assert(PREP_DISK_STATE(&review_source)==PO64_OK&&COMMIT_DISK_STATE(true)==PO64_OK&&!review_mem.active&&COMMIT_DISK_STATE(true)==PO64_STALE);
 struct po64_row retained_state=find(&review_path);struct exact state_check={capsule,capsule_n,0};uint64_t state_token;
 assert(retained_state.entry.target==review_source.entry.target&&retained_state.revision==review_source.revision&&retained_state.bytes==review_source.bytes);
 assert(po64_grant(&fs,77,&review_path,retained_state.entry.target,retained_state.revision,&state_token)==PO64_OK&&po64_read(&fs,77,state_token,check_data,&state_check)==PO64_OK&&state_check.seen==capsule_n&&po64_revoke(&fs,77,state_token)==PO64_OK);
 puts("CAPSULE133 state-only ordinary file: scoped exact source, stale/foreign refusal, raw tamper refusal, no review writes, protected publication and source retained PASS");
 #undef PREP_DISK_STATE
 #undef COMMIT_DISK_STATE
 assert(review_mem.allocations==review_mem.releases&&fs.namespace_root==a->profile_id);
 assert(nas133_data_read(&fs,&review_runtime,&review_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&v.copied==10&&!memcmp(out,"frame=wide",10));
 struct po64_row page[2];size_t page_count=0;unsigned page_writes=writes;
 assert(nas133_state_export_page(&fs,&review_runtime,&review_app,NAC133_SETTINGS,0,0,0,page,2,&page_count)==PO64_OK&&page_count==1&&page[0].entry.kind==SD64_DIRECTORY&&page[0].entry.key.length==5&&!memcmp(page[0].entry.key.name,"prefs",5));
 assert(nas133_state_export_page(&fs,&review_runtime,&review_app,NAC133_SETTINGS,(const uint8_t*)"prefs",5,0,page,2,&page_count)==PO64_OK&&page_count==1&&page[0].bytes==10);
 assert(nas133_state_export_page(&fs,&review_runtime,&review_app,NAC133_SETTINGS,(const uint8_t*)"prefs",5,1,page,2,&page_count)==PO64_OK&&page_count==0);
 assert(nas133_state_export_page(&fs,&review_runtime,&review_app,NAC133_SETTINGS,(const uint8_t*)"prefs/frame.ini",15,0,page,2,&page_count)==PO64_DENIED&&!page_count);
 assert(nas133_state_export_page(&fs,&review_runtime,&review_app,NAC133_SETTINGS,(const uint8_t*)"../System",9,0,page,2,&page_count)==PO64_INVALID);
 struct nas133_entry other=review_app;other.actor.account++;
 assert(nas133_state_export_page(&fs,&review_runtime,&other,NAC133_SETTINGS,0,0,0,page,2,&page_count)==PO64_DENIED&&!page_count);
 assert(writes==page_writes&&fs.namespace_root==a->profile_id);
 puts("CAPSULE133 protected state page: exact root/nested metadata, pagination, file/path/foreign refusal, no writes and scoped remount PASS");
 state_disk_export_test(&review_runtime,&review_app,"SelectedSettings.capsule","frame=wide");
 assert(usr_lock(&review_runtime)==USR_OK);cold();assert(STATE_READ(a)==PO64_OK&&v.copied==10&&!memcmp(out,"frame=wide",10));
 puts("CAPSULE133 state-only scoped review: exact inventory, no writes before consent, resource refusal, cancel, epoch/snapshot retirement, tamper, one-shot protected remount, scoped read PASS");
 #undef PREP_STATE
 #undef COMMIT_STATE
 unsigned repeat_writes=writes;struct po64_snapshot repeat_snap=snap();capsule_pass=0;
 assert(APPLY(a,true)==PO64_OK&&writes==repeat_writes&&po64_snapshot_available(&fs,repeat_snap));
 assert(STATE_READ(buser)!=PO64_OK);
 capsule_pass=0;state_replay_mutate=true;assert(APPLY(a,true)==PO64_DENIED&&writes==repeat_writes);state_replay_mutate=false;
 capsule_pass=0;capsule_last=false;state_replay_stop=true;assert(APPLY(a,true)==PO64_CANCELLED&&writes==repeat_writes);state_replay_stop=false;
 cold();assert(STATE_READ(a)==PO64_OK&&v.copied==10&&!memcmp(out,"frame=wide",10));
 assert(nac133_data_write(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,v.id,v.revision,(const uint8_t *)"frame=thin",10)==PO64_OK);
 cold();assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=thin",10));
 repeat_writes=writes;capsule_pass=0;assert(APPLY(a,true)==PO64_DENIED&&writes==repeat_writes);
 assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=thin",10));
 puts("CAPSULE133 repeated state import: exact read-only success, modified content conflict, tamper/cancel refusal, unchanged sequence/data PASS");
 assert(nac133_data_write(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/keep.ini",14,0,0,(const uint8_t *)"keep",4)==PO64_OK);
 #define POLICY(mode,yes) sc133_publish_state_policy(&fs,snap(),a,&target,read_state_flat,0,capsule_n,capsule_key,&m,mode,yes,state_cancel,0,&published)
 repeat_writes=writes;capsule_pass=0;assert(POLICY(SC133_STATE_REPLACE_SELECTED,false)==PO64_DENIED&&writes==repeat_writes);
 capsule_pass=0;assert(POLICY(SC133_STATE_MERGE,true)==PO64_DENIED);
 assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=thin",10));
 capsule_pass=0;state_replay_mutate=true;assert(POLICY(SC133_STATE_REPLACE_SELECTED,true)==PO64_DENIED);state_replay_mutate=false;
 assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=thin",10));
 capsule_pass=0;assert(POLICY(SC133_STATE_REPLACE_SELECTED,true)==PO64_OK);
 cold();assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=wide",10));
 assert(nac133_data_read(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/keep.ini",14,0,out,sizeof out,&v)==PO64_OK&&v.copied==4&&!memcmp(out,"keep",4));
 struct po64_row lr=find(&state_dest);struct sd64_key dk=key(lr.entry.target,"data");struct po64_row dr=find(&dk);
 struct sd64_key ek=key(dr.entry.target,"empty");struct po64_row er=find(&ek);
 assert(po64_change_file(&fs,snap(),&er,0)==PO64_OK);
 capsule_pass=0;assert(POLICY(SC133_STATE_MERGE,true)==PO64_OK);
 cold();assert(nac133_data_read(&fs,a,sha,NAC133_DATA,(const uint8_t *)"empty",5,0,out,sizeof out,&v)==PO64_OK&&v.copied==0);
 assert(nac133_data_read(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/keep.ini",14,0,out,sizeof out,&v)==PO64_OK&&v.copied==4&&!memcmp(out,"keep",4));
 /* Reject file/directory conflicts in either mode, even with consent. */
 lr=find(&state_dest);dk=key(lr.entry.target,"data");dr=find(&dk);ek=key(dr.entry.target,"empty");er=find(&ek);
 assert(po64_change_file(&fs,snap(),&er,0)==PO64_OK);
 assert(po64_mkdir(&fs,snap(),&ek,0)==PO64_OK);
 capsule_pass=0;assert(POLICY(SC133_STATE_REPLACE_SELECTED,true)==PO64_DENIED);
 capsule_pass=0;assert(POLICY(SC133_STATE_MERGE,true)==PO64_DENIED);
 er=find(&ek);assert(er.entry.kind==SD64_DIRECTORY);
 assert(po64_change_directory(&fs,snap(),&er,0)==PO64_OK);
 capsule_pass=0;assert(POLICY(SC133_STATE_MERGE,true)==PO64_OK);
 /* Fail the initial private-stage write; no live settings change. */
 assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=wide",10));
 assert(nac133_data_write(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,v.id,v.revision,(const uint8_t *)"frame=thin",10)==PO64_OK);
 fail=writes+1;capsule_pass=0;assert(POLICY(SC133_STATE_REPLACE_SELECTED,true)!=PO64_OK);
 cold();assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=thin",10));
 assert(nac133_data_read(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/keep.ini",14,0,out,sizeof out,&v)==PO64_OK&&v.copied==4&&!memcmp(out,"keep",4));
 puts("CAPSULE133 conflict policy: file-directory refusal in both modes, initial-stage failed write, cold old-state preservation PASS");
 #undef POLICY
 puts("CAPSULE133 flat merge/replace: explicit consent, conflicting merge refusal, replay tamper refusal, selected replacement, missing-file merge, unselected sibling and cold read PASS");

 static struct pr_table state_processes;static struct ws_service state_windows;static struct usr_runtime state_runtime;
 pr_init(&state_processes);ws_init(&state_windows);assert(usr_init(&state_runtime,&state_processes,&state_windows)==USR_OK);
 struct ac132_gate state_gate={0};struct ac132_login state_login={"Alice",{0,0}};uint32_t sid;
 assert(ac132_enter_session(&fs,&state_runtime,&state_gate,1,0,&state_login,&sid)==PO64_OK);
 struct nas133_entry e={0};assert(nas133_entry_at(&fs,&state_runtime,0,&e)==PO64_OK&&!memcmp(e.sha,sha,32));
 assert(po159_lookup(&fs,snap(),&state_dest,&hidden)==PO64_DENIED);
 assert(nas133_data_read(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,false,&v)==PO64_DENIED);
 assert(nas133_data_read(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=thin",10));
 assert(usr_lock(&state_runtime)==USR_OK);cold();
 uint8_t enumerated[32];uint64_t size;assert(nac133_entry_at(&fs,a,0,enumerated,&size)==PO64_OK&&!memcmp(sha,enumerated,32));assert(nac133_entry_at(&fs,a,1,enumerated,&size)==PO64_END);
 assert(nac133_remove(&fs,a,sha,true)==PO64_OK);struct po64_row row=find(src);assert(nac133_install(&fs,a,&row,sha,true,true,scratch,bytes)==PO64_OK);cold();assert(STATE_READ(a)==PO64_DENIED);
 puts("CAPSULE133 state-only real StyleFS: existing flat package, exact target, consent, stale/foreign/tamper/conflict refusal, replay tamper/IO/cancel/write failure, cold settings read/write, scoped broker, catalog unchanged, no reinstall inheritance PASS");
 /* Transport only the new state archive to another authenticated account
  * with the same independently installed .tea; no previous root IDs/keys. */
 struct sd64_key bob_pkg=key(buser->profile_id,"External.tea"),bob_state=key(buser->profile_id,"Received.capsule");
 struct po64_row bob_row;
 assert(po64_create_file(&fs,snap(),&bob_pkg,bytes,read_pkg,0,&bob_row)==PO64_OK);
 assert(nac133_install(&fs,buser,&bob_row,sha,true,true,scratch,bytes)==PO64_OK);
 assert(po64_create_file(&fs,snap(),&bob_state,state_archive_n,state_archive_read,0,&bob_row)==PO64_OK);
 struct ac132_login bob={"Bob",{0,0}};uint32_t bob_sid;
 assert(ac132_enter_session(&fs,&state_runtime,&state_gate,2,0,&bob,&bob_sid)==PO64_OK);
 struct nas133_entry bob_app;assert(nas133_entry_at(&fs,&state_runtime,0,&bob_app)==PO64_OK&&!memcmp(bob_app.sha,sha,32));
 bob_row=find(&bob_state);job_pool_test_start();struct job_test_memory bob_mem={0};struct nas133_job_memory bob_memory={&bob_mem,job_alloc,job_release};
 struct sc133_state_disk_ticket bob_ticket={0};struct pp96_reader bob_cursor={0};
 struct sc133_managed_install wrong_kind={0};unsigned writes_before_auto=writes;
 assert(sc133_prepare_managed_install(&fs,&state_runtime,&bob_row,&bob_cursor,bob_memory,0,0,&wrong_kind)==PO64_INVALID);
 assert(!wrong_kind.disk.service&&!bob_mem.active&&writes==writes_before_auto);
 assert(sc133_prepare_state_disk(&fs,&state_runtime,&bob_row,&bob_cursor,0,bob_memory,0,0,&bob_ticket)==PO64_OK);
 assert(writes==writes_before_auto&&sc133_state_disk_live(&fs,&state_runtime,&bob_ticket));
 assert(bob_ticket.state.manifest.target.kind==target.kind&&bob_ticket.state.manifest.target.schema==target.schema&&!memcmp(bob_ticket.state.manifest.target.identity,target.identity,32));
 assert(sc133_commit_state_disk(&fs,&state_runtime,&bob_ticket,true,0,0)==PO64_OK&&!bob_mem.active&&bob_mem.allocations==bob_mem.releases);
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=wide",10));
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_DATA,(const uint8_t *)"empty",5,0,out,sizeof out,true,&v)==PO64_END);
 assert(nas133_remove(&fs,&state_runtime,&bob_app,true)==PO64_OK&&usr_lock(&state_runtime)==USR_OK);cold();
 puts("CAPSULE133 newly exported state-only archive: another account, independently installed exact .tea, ordinary file review/commit, selected bytes only PASS");
 /* Also export from the real bundle primary, not just flat installations. */
 FILE *dependency_file=fopen(dependency_path,"rb");assert(dependency_file);
 primary_n=fread(primary,1,sizeof primary,dependency_file);assert(primary_n&&!ferror(dependency_file)&&fgetc(dependency_file)==EOF&&!fclose(dependency_file));
 struct nta133_review dependency_review;assert(nta133_review_local(primary,primary_n,&dependency_review)==NTA133_OK&&memcmp(dependency_review.package_sha,sha,32));
 capsule_n=SC133_HEADER;append(SC133_APP,"app.tea",pkg,bytes);
 append(SC133_DEPENDENCY,"dependency.tea",primary,primary_n);
 at=capsule_n;append(SC133_SETTINGS,"prefs",(const uint8_t *)"",0);put(capsule+at+4,SC133_DIRECTORY,4);
 append(SC133_SETTINGS,"prefs/frame.ini",(const uint8_t *)"frame=bold",10);
 append(SC133_DATA,"not-selected",(const uint8_t *)"private",7);
 memcpy(capsule,"STYCAP02",8);put(capsule+8,2,4);put(capsule+12,0x8664,4);put(capsule+16,5,8);put(capsule+24,capsule_n-SC133_HEADER,8);resign_capsule();
 memcpy(capsule+capsule_n,capsule_key,32);capsule_n+=32;
 struct sc133_manifest full;capsule_pass=0;assert(sc133_verify(read_capsule,0,capsule_n,capsule_key,&full)==SC133_OK);
 assert(sc133_publish_capsule(&fs,buser,read_capsule,0,capsule_n,capsule_key,&full,scratch,sizeof scratch,0,0,&published)==PO64_OK);
 assert(ac132_enter_session(&fs,&state_runtime,&state_gate,3,0,&bob,&bob_sid)==PO64_OK);
 assert(nas133_entry_at(&fs,&state_runtime,0,&bob_app)==PO64_OK);
 if(memcmp(bob_app.sha,sha,32))assert(nas133_entry_at(&fs,&state_runtime,1,&bob_app)==PO64_OK&&!memcmp(bob_app.sha,sha,32));
 state_disk_export_test(&state_runtime,&bob_app,"BundleSettings.capsule","frame=bold");
 /* Re-import the exported state into its live bundle primary. */
 struct sd64_key bundle_state=key(buser->profile_id,"BundleSettings.capsule");
 struct po64_row bundle_row=find(&bundle_state);struct sc133_state_disk_ticket bundle_ticket={0};
 struct pp96_reader bundle_cursor={0};job_pool_test_start();struct job_test_memory bundle_mem={0};
 struct nas133_job_memory bundle_memory={&bundle_mem,job_alloc,job_release};
 #define BUNDLE_PREP() sc133_prepare_state_disk(&fs,&state_runtime,&bundle_row,&bundle_cursor,0,bundle_memory,0,0,&bundle_ticket)
 #define BUNDLE_COMMIT(yes) sc133_commit_state_disk(&fs,&state_runtime,&bundle_ticket,yes,0,0)
 unsigned bundle_writes=writes;struct po64_snapshot bundle_snap=snap();
 assert(BUNDLE_PREP()==PO64_OK&&writes==bundle_writes);
 assert(BUNDLE_COMMIT(false)==PO64_DENIED&&!bundle_mem.active&&writes==bundle_writes);
 assert(BUNDLE_PREP()==PO64_OK&&BUNDLE_COMMIT(true)==PO64_OK&&!bundle_mem.active&&writes==bundle_writes);
 assert(snap().sequence==bundle_snap.sequence);
 assert(BUNDLE_COMMIT(true)==PO64_STALE);
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_DATA,(const uint8_t *)"not-selected",12,0,out,sizeof out,true,&v)==PO64_OK&&v.copied==7&&!memcmp(out,"private",7));
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=bold",10));
 assert(nas133_data_write(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,v.id,v.revision,(const uint8_t *)"frame=thin",10,true)==PO64_OK);
 bundle_row=find(&bundle_state);bundle_writes=writes;
 assert(BUNDLE_PREP()==PO64_OK&&BUNDLE_COMMIT(true)==PO64_DENIED&&!bundle_mem.active&&writes==bundle_writes);
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=thin",10));
 bundle_row=find(&bundle_state);bundle_writes=writes;
 assert(BUNDLE_PREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,false,0,0)==PO64_DENIED&&writes==bundle_writes);
 assert(sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_STALE);
 assert(BUNDLE_PREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_MERGE,true,0,0)==PO64_DENIED);
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=thin",10));
 /* A running exact target must not retain references across an atomic swap.
  * Ordinary process exit/reconciliation is required, not forced termination. */
 uint32_t live_pid=0,other_pid=0;struct pr_admission running={PR_NATIVE_USER,0,510,0x51000,4096,"Capsule target"};
 assert(pr_admit(&state_processes,&running,&live_pid)==PR_OK&&usr_bind(&state_runtime,bob_sid,live_pid,510)==USR_OK);
 assert(usr_record_package(&state_runtime,live_pid,510,0x51000,bob_app.sha,bob_app.bytes)==USR_OK);
 bundle_row=find(&bundle_state);bundle_writes=writes;
 assert(BUNDLE_PREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_BUSY&&writes==bundle_writes&&!bundle_mem.active);
 assert(sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_STALE);
 assert(BUNDLE_PREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_MERGE,true,0,0)==PO64_BUSY&&writes==bundle_writes);
 assert(pr_find(&state_processes,live_pid)->state==PR_READY);
 assert(pr_transition(&state_processes,live_pid,510,PR_EXITED)==PR_OK);(void)usr_reconcile(&state_runtime);assert(pr_reap(&state_processes,live_pid,510)==PR_OK);
 /* An unrelated verified package must not prevent import. */
 running.scheduler_handle=511;running.page_root=0x52000;running.label="Unrelated package";
 assert(pr_admit(&state_processes,&running,&other_pid)==PR_OK&&usr_bind(&state_runtime,bob_sid,other_pid,511)==USR_OK);
 assert(usr_record_package(&state_runtime,other_pid,511,0x52000,dependency_review.package_sha,primary_n)==USR_OK);
 bundle_row=find(&bundle_state);
 assert(BUNDLE_PREP()==PO64_OK&&sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_OK);
 assert(pr_find(&state_processes,other_pid)->state==PR_READY);
 assert(pr_transition(&state_processes,other_pid,511,PR_EXITED)==PR_OK);(void)usr_reconcile(&state_runtime);assert(pr_reap(&state_processes,other_pid,511)==PR_OK);
 puts("CAPSULE133 active target guard: merge and replace denied without writes, ticket consumed, normal exit/reconcile permits replacement, unrelated app unaffected PASS");
 assert(sc133_commit_state_disk_policy(&fs,&state_runtime,&bundle_ticket,SC133_STATE_REPLACE_SELECTED,true,0,0)==PO64_STALE);
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=bold",10));
 assert(nas133_data_read(&fs,&state_runtime,&bob_app,NAC133_DATA,(const uint8_t *)"not-selected",12,0,out,sizeof out,true,&v)==PO64_OK&&v.copied==7&&!memcmp(out,"private",7));
 puts("CAPSULE133 bundle reviewed replacement: no-consent refusal, one-shot, merge conflict, selected change and unselected data PASS");
 assert(bundle_mem.allocations==bundle_mem.releases&&cap133_pool_audit(&job_bank));
 #undef BUNDLE_PREP
 #undef BUNDLE_COMMIT
 puts("CAPSULE133 bundle primary state import: exact ordinary file review, refusal without consent, no disk writes, one-shot repeat, changed-state conflict, unselected data preserved PASS");
 assert(usr_lock(&state_runtime)==USR_OK);cold();
 assert(nac133_data_read(&fs,buser,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,&v)==PO64_OK&&!memcmp(out,"frame=bold",10));
 puts("CAPSULE133 bundle primary state export: same protected provider, unselected data omitted, original unchanged PASS");
 struct sd64_key live_state_root;unsigned guard_writes=writes;
 assert(nac133_state_destination(&fs,buser,sha,true,&live_state_root)==PO64_OK&&writes==guard_writes);
 assert(nac133_state_destination(&fs,buser,dependency_review.package_sha,true,&live_state_root)==PO64_DENIED&&writes==guard_writes);
 assert(nac133_remove(&fs,buser,sha,true)==PO64_OK);cold();guard_writes=writes;
 assert(nac133_state_destination(&fs,buser,sha,true,&live_state_root)==PO64_END&&writes==guard_writes);
 assert(nac133_state_destination(&fs,buser,dependency_review.package_sha,true,&live_state_root)==PO64_DENIED&&writes==guard_writes);
 puts("CAPSULE133 bundle state provider: live primary only, dependency and removed primary refused without writes PASS");
 /* Clean flat install can create its own first portable state with the
  * existing approved write path, not only after an imported Capsule. */
 assert(STATE_READ(a)==PO64_DENIED);
 fail=writes+1;assert(nac133_data_write(&fs,a,sha,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,0,(const uint8_t *)"frame=live",10)!=PO64_OK);
 cold();assert(STATE_READ(a)==PO64_DENIED);
 assert(ac132_enter_session(&fs,&state_runtime,&state_gate,4,0,&state_login,&sid)==PO64_OK);
 assert(nas133_entry_at(&fs,&state_runtime,0,&e)==PO64_OK&&!memcmp(e.sha,sha,32));
 unsigned first_writes=writes;
 assert(nas133_data_write(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,0,(const uint8_t *)"frame=live",10,false)==PO64_DENIED&&writes==first_writes);
 assert(nas133_data_write(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,0,(const uint8_t *)"frame=live",10,true)==PO64_OK);
 assert(nas133_data_read(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,out,sizeof out,true,&v)==PO64_OK&&!memcmp(out,"frame=live",10));
 assert(nas133_data_write(&fs,&state_runtime,&e,NAC133_SETTINGS,(const uint8_t *)"prefs/frame.ini",15,0,0,(const uint8_t *)"overwrite!",10,true)==PO64_DENIED);
 /* Actual StyleFS boundary, including UTF-8 bytes and the mandatory suffix. */
 char long_name[SD64_NAME+1];memset(long_name,'a',SD64_NAME-8);memcpy(long_name,"Ж",2);memcpy(long_name+SD64_NAME-8,".capsule",9);
 assert(strlen(long_name)==SD64_NAME);state_disk_export_test(&state_runtime,&e,long_name,"frame=live");
 assert(usr_lock(&state_runtime)==USR_OK);cold();assert(STATE_READ(a)==PO64_OK&&!memcmp(out,"frame=live",10));
 puts("CAPSULE133 fresh ordinary install: first approved native create, private durable tree, initial IO recovery, no implicit overwrite, export without prior import PASS");


 #undef APPLY
 #undef STATE_READ
}
int main(int argc,char **argv){
 assert(argc==3||argc==4);
 const bool combined=argc==4&&!strcmp(argv[3],"--reverse-capsule");
 if(combined){
  select_combined_geometry();
  printf("REVERSE189 combined host fixture: directory=%llu inode=%llu data=%llu sectors\n",
   (unsigned long long)D,(unsigned long long)I,(unsigned long long)F);
 }
 FILE *f=fopen(argv[1],"rb");assert(f);bytes=fread(pkg,1,sizeof pkg,f);assert(bytes&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));
 struct nta133_review review;assert(nta133_review_local(pkg,bytes,&review)==NTA133_OK);
 attach();assert(dc64_provision(&b,7,l.dir,D)==DC64_OK);assert(ir64_provision(&b,7,l.inode,I,F,1)==IP64_OK);assert(pp64_provision_ids(&b,&l,&w.pair,nodes,128,current,128,&pair)==PP64_OK);mount();
 uint64_t system=mkdir(1,"System"),data=mkdir(1,"Data"),users=mkdir(data,"Users");
 struct ac132_gate gate={0};struct ac132_login alice={"Alice",{0,0}},bob={"Bob",{0,0}};struct ac132_identity a={0},buser={0},authenticated={0};
 assert(ac132_create(&fs,&gate,0,0,0,&alice,AC132_ADMIN,&a)==PO64_OK);
 assert(ac132_create(&fs,&gate,1,0,&alice,&bob,AC132_STANDARD,&buser)==PO64_OK);
 assert(ac132_authenticate(&fs,&gate,2,0,&alice,&authenticated)==PO64_OK&&authenticated.account_id==a.account_id);
 struct sd64_key src=key(a.profile_id,"External.tea");struct po64_row row;
 assert(po64_create_file(&fs,snap(),&src,bytes,read_pkg,0,&row)==PO64_OK);row=find(&src);
 if(argc==4&&!strcmp(argv[3],"--explorer-state")){explorer_provider_test(&a,&buser);explorer_independent_installation_test(&a);return 0;}
 if(argc==4&&!combined){assert(!strcmp(argv[3],"--state-only"));explorer_provider_test(&a,&buser);assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)==PO64_OK);state_flat_test(&a,&buser,review.package_sha,&src,argv[2]);return 0;}
 struct nta133_review loaded={0};size_t n=999;
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_END&&n==999);zeroed();
 assert(nac133_install(&fs,&a,&row,review.package_sha,true,false,scratch,bytes)==PO64_DENIED);
 assert(nac133_install(&fs,&a,&row,review.package_sha,false,true,scratch,bytes)==PO64_DENIED);
 assert(nac133_install(&fs,&buser,&row,review.package_sha,true,true,scratch,bytes)!=PO64_OK);
 struct ac132_identity mixed=a;mixed.profile_id=buser.profile_id;assert(nac133_install(&fs,&mixed,&row,review.package_sha,true,true,scratch,bytes)==PO64_DENIED);
 uint8_t wrong[32]={0};assert(nac133_install(&fs,&a,&row,wrong,true,true,scratch,bytes)==PO64_DENIED);zeroed();
 fail=writes+1;assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)!=PO64_OK);cold();row=find(&src);
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_END&&n==999);
 /* Provision the protected roots through the first successful install, then
  * force a package transaction failure for the same source after removal. */
 assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)==PO64_OK);zeroed();
 assert(nac133_remove(&fs,&a,review.package_sha,true)==PO64_OK);
 fail=writes+1;assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)!=PO64_OK);cold();row=find(&src);
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_END);
 assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)==PO64_OK);zeroed();
 assert(nac133_install(&fs,&a,&row,review.package_sha,true,true,scratch,bytes)==PO64_DENIED);
 assert(po64_change_file(&fs,snap(),&row,0)==PO64_OK);cold();
 assert(ac132_authenticate(&fs,&gate,3,0,&alice,&authenticated)==PO64_OK);
 assert(nac133_load(&fs,&authenticated,review.package_sha,scratch,bytes,&loaded,&n)==PO64_OK&&n==bytes&&!memcmp(scratch,pkg,bytes)&&!memcmp(loaded.package_sha,review.package_sha,32));
 assert(nac133_load(&fs,&buser,review.package_sha,scratch,bytes,&loaded,&n)==PO64_END);zeroed();
 struct sd64_key cat=key(system,"InstalledApps.v1");struct po64_row catrow=find(&cat),owner,installed;
 assert(po64_child_at(&fs,snap(),catrow.entry.target,0,&owner)==PO64_OK);
 assert(po64_child_at(&fs,snap(),owner.entry.target,0,&installed)==PO64_OK);
 uint64_t token=0;
 /* A simulated privileged disk/catalog mutation must not be accepted merely
  * because the filename still names the previously reviewed SHA. */
 assert(po64_grant_access(&fs,77,&installed.entry.key,installed.entry.target,installed.revision,PO64_WRITE,&token)==PO64_OK);
 pkg[bytes-1]^=1;assert(po64_write(&fs,77,token,bytes,read_pkg,0)==PO64_OK);pkg[bytes-1]^=1;cold();
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_DENIED);zeroed();
 installed=find(&installed.entry.key);
 assert(po64_grant_access(&fs,77,&installed.entry.key,installed.entry.target,installed.revision,PO64_WRITE,&token)==PO64_OK);
 assert(po64_write(&fs,77,token,bytes,read_pkg,0)==PO64_OK);cold();
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_OK);
 assert(po132_restrict_profile(&fs,a.profile_id,users,a.account_id,1)==PO64_OK);
 assert(po159_lookup(&fs,snap(),&cat,&catrow)==PO64_DENIED);
 assert(po64_grant_access(&fs,77,&installed.entry.key,installed.entry.target,installed.revision,PO64_READ|PO64_WRITE,&token)==PO64_DENIED);
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_DENIED);
 assert(nac133_remove(&fs,&a,review.package_sha,true)==PO64_DENIED);cold();
 assert(nac133_remove(&fs,&a,review.package_sha,false)==PO64_DENIED);
 assert(nac133_remove(&fs,&a,review.package_sha,true)==PO64_OK);cold();
 assert(nac133_load(&fs,&a,review.package_sha,scratch,bytes,&loaded,&n)==PO64_END);zeroed();
 /* Exercise the same protected catalog through the authenticated scoped session. */
 static struct pr_table processes;static struct ws_service windows;static struct usr_runtime u;
 pr_init(&processes);ws_init(&windows);assert(usr_init(&u,&processes,&windows)==USR_OK);
 assert(nwc_start(&batch_channel,&processes,&u,&windows)==NWC_OK);
 assert(po64_create_file(&fs,snap(),&src,bytes,read_pkg,0,&row)==PO64_OK);
 uint32_t sid=0;assert(ac132_enter_session(&fs,&u,&gate,4,0,&alice,&sid)==PO64_OK);
 row=find(&src);struct nas133_ticket ticket={0};
 assert(nas133_review(&fs,&u,&row,scratch,bytes,&ticket)==PO64_OK);zeroed();
 struct po64_snapshot prior=snap();
 /* Real open Explorer scopes across a catalog-only remount. */
 volume.attached=true;volume.generation=1;
 static struct ex112_queue explorer,stale;
 struct pr_admission spec={PR_NATIVE_USER,0,16,65536,4096,"Explorer"};uint32_t pid,other_pid;
 assert(pr_admit(&processes,&spec,&pid)==PR_OK&&usr_bind(&u,sid,pid,16)==USR_OK);
 spec.scheduler_handle=17;spec.page_root=69632;
 assert(pr_admit(&processes,&spec,&other_pid)==PR_OK&&usr_bind(&u,sid,other_pid,17)==USR_OK);
 assert(ex111_open(&explorer.scope,&fs,&u,pid,16,65536,a.profile_id)==PO64_OK);
 assert(ex117_bind_volume(&explorer,&volume,0)==PO64_OK&&ex153_bind_state(&explorer,a.profile_id)==PO64_OK);
 assert(ex111_open(&stale.scope,&fs,&u,other_pid,17,69632,a.profile_id)==PO64_OK);
 assert(ex117_bind_volume(&stale,&volume,0)==PO64_OK&&ex153_bind_state(&stale,a.profile_id)==PO64_OK);
 stale.scope.snapshot.sequence--;
 struct ex132_park park;assert(ex133_context_capture(&explorer,&park)==PO64_OK&&ex133_context_capture(&stale,&park)==PO64_OK);
 assert(nas133_install(&fs,&u,&ticket,true,false,scratch,bytes)==PO64_DENIED&&po64_snapshot_available(&fs,prior));
 assert(po64_grant(&fs,77,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK);
 assert(nas133_install(&fs,&u,&ticket,true,true,scratch,bytes)==PO64_BUSY&&po64_snapshot_available(&fs,prior));
 assert(po64_revoke(&fs,77,token)==PO64_OK);
 assert(nas133_install(&fs,&u,&ticket,true,true,scratch,bytes)==PO64_OK);zeroed();
 assert(!po64_snapshot_available(&fs,prior)&&fs.namespace_root==a.profile_id&&fs.namespace_session==sid);
 assert(ex133_catalog_rebind(&explorer,&volume,prior)==PO64_OK);
 assert(ex133_catalog_rebind(&stale,&volume,prior)==PO64_OK);
 assert(po64_snapshot_available(&fs,explorer.scope.snapshot));
 assert(stale.scope.snapshot.mount==fs.mount_id&&!po64_snapshot_available(&fs,stale.scope.snapshot));
 assert(ex133_context_capture(&explorer,&park)==PO64_OK&&ex133_context_capture(&stale,&park)==PO64_OK);
 assert(ex133_catalog_rebind(&explorer,&volume,prior)==PO64_DENIED);
 reverse179_handoff_test(&explorer,&stale,combined);
 ex112_discard(&explorer);ex112_discard(&stale);
 assert(pr_transition(&processes,pid,16,PR_EXITED)==PR_OK&&pr_transition(&processes,other_pid,17,PR_EXITED)==PR_OK);(void)usr_reconcile(&u);
 assert(nas133_install(&fs,&u,&ticket,true,true,scratch,bytes)==PO64_STALE);
 assert(po159_lookup(&fs,snap(),&cat,&catrow)==PO64_DENIED);
 struct nas133_entry entry={0},none={0};
 assert(nas133_entry_at(&fs,&u,0,&entry)==PO64_OK&&entry.bytes==bytes&&!memcmp(entry.sha,review.package_sha,32));
 assert(nas133_entry_at(&fs,&u,1,&none)==PO64_END&&!none.actor.session);
 assert(nas133_load(&fs,&u,&entry,scratch,bytes,&loaded,&n)==PO64_OK&&n==bytes&&!memcmp(scratch,pkg,bytes));
 assert(nas133_remove(&fs,&u,&entry,false)==PO64_DENIED);
 assert(usr_lock(&u)==USR_OK);
 assert(nas133_load(&fs,&u,&entry,scratch,bytes,&loaded,&n)==PO64_DENIED);zeroed();
 cold();uint32_t bob_sid=0;assert(ac132_enter_session(&fs,&u,&gate,5,0,&bob,&bob_sid)==PO64_OK);
 assert(nas133_entry_at(&fs,&u,0,&none)==PO64_END&&!none.actor.session);
 assert(nas133_load(&fs,&u,&entry,scratch,bytes,&loaded,&n)==PO64_DENIED);
 assert(nas133_remove(&fs,&u,&entry,true)==PO64_DENIED);
 assert(usr_lock(&u)==USR_OK);cold();assert(ac132_enter_session(&fs,&u,&gate,6,0,&alice,&sid)==PO64_OK);
 assert(nas133_load(&fs,&u,&entry,scratch,bytes,&loaded,&n)==PO64_DENIED);
 assert(nas133_entry_at(&fs,&u,0,&entry)==PO64_OK);
 assert(nas133_load(&fs,&u,&entry,scratch,bytes,&loaded,&n)==PO64_OK&&n==bytes&&!memcmp(scratch,pkg,bytes));
 assert(nas133_remove(&fs,&u,&entry,true)==PO64_OK);
 assert(nas133_entry_at(&fs,&u,0,&none)==PO64_END);
 assert(po159_lookup(&fs,snap(),&cat,&catrow)==PO64_DENIED);
 assert(fs.namespace_session==sid&&fs.namespace_account==a.account_id);
 /* Two genuinely distinct packages and one scoped remount per page. */
 row=find(&src);assert(nas133_review(&fs,&u,&row,scratch,bytes,&ticket)==PO64_OK);
 assert(nas133_install(&fs,&u,&ticket,true,true,scratch,bytes)==PO64_OK);
 f=fopen(argv[2],"rb");assert(f);bytes=fread(pkg,1,sizeof pkg,f);assert(bytes&&!ferror(f)&&fgetc(f)==EOF&&!fclose(f));
 struct nta133_review second,plain;assert(nta133_review_local(pkg,bytes,&plain)==NTA133_OK&&memcmp(review.package_sha,plain.package_sha,32));
 assert(bytes+NTA133_SIGNED_HEADER<=sizeof pkg);memmove(pkg+NTA133_SIGNED_HEADER,pkg,bytes);bytes+=NTA133_SIGNED_HEADER;
 memcpy(pkg,"STYTSG01",8);uint8_t seed[32]={17},secret[64],msg[48];
 crypto_ed25519_key_pair(secret,pkg+8,seed);memcpy(msg,"STYLEOS-TEA-SIG1",16);memcpy(msg+16,plain.package_sha,32);
 crypto_ed25519_sign(pkg+40,secret,msg,sizeof msg);crypto_wipe(secret,sizeof secret);
 assert(nta133_review_package(pkg,bytes,&second)==NTA133_OK&&second.signed_package&&second.payload_offset==NTA133_SIGNED_HEADER&&!memcmp(second.payload_sha,plain.package_sha,32));
 assert(memcmp(second.package_sha,plain.package_sha,32)&&!memcmp(second.elf_sha,plain.elf_sha,32));
 struct nta133_review unchanged=second;
 pkg[40]^=1;assert(nta133_review_package(pkg,bytes,&second)==NTA133_SIGNATURE&&!memcmp(&second,&unchanged,sizeof second));pkg[40]^=1;
 pkg[8]^=1;assert(nta133_review_package(pkg,bytes,&second)!=NTA133_OK);pkg[8]^=1;
 uint8_t signature_fields[96];memcpy(signature_fields,pkg+8,96);memset(pkg+8,0,96);pkg[8]=pkg[40]=1;
 assert(nta133_review_package(pkg,bytes,&second)==NTA133_SIGNATURE);memcpy(pkg+8,signature_fields,96);
 pkg[0]^=1;assert(nta133_review_package(pkg,bytes,&second)!=NTA133_OK);pkg[0]^=1;
 pkg[bytes-1]^=1;assert(nta133_review_package(pkg,bytes,&second)!=NTA133_OK);pkg[bytes-1]^=1;
 assert(nta133_review_package(pkg,bytes-1,&second)!=NTA133_OK&&nta133_review_local(pkg,bytes,&second)!=NTA133_OK);
 assert(nta133_review_package(pkg,bytes,&second)==NTA133_OK);
 struct sd64_key bad=key(a.profile_id,"Broken.tea");pkg[40]^=1;
 assert(po64_create_file(&fs,snap(),&bad,bytes,read_pkg,0,&row)==PO64_OK);
 assert(nas133_review(&fs,&u,&row,scratch,bytes,&ticket)==PO64_DENIED);zeroed();pkg[40]^=1;
 struct sd64_key src2=key(a.profile_id,"Second.tea");assert(po64_create_file(&fs,snap(),&src2,bytes,read_pkg,0,&row)==PO64_OK);
 assert(nas133_review(&fs,&u,&row,scratch,bytes,&ticket)==PO64_OK&&ticket.review.signed_package);
 assert(nas133_install(&fs,&u,&ticket,true,true,scratch,bytes)==PO64_DENIED);
 assert(nas133_install(&fs,&u,&ticket,false,false,scratch,bytes)==PO64_DENIED);
 assert(nas133_install(&fs,&u,&ticket,false,true,scratch,bytes)==PO64_OK);
 assert(usr_lock(&u)==USR_OK);cold();assert(ac132_enter_session(&fs,&u,&gate,7,0,&alice,&sid)==PO64_OK);
 struct nas133_entry signed_entry={.actor={a.account_id,a.profile_id,u.selection_epoch,sid},.bytes=bytes};memcpy(signed_entry.sha,second.package_sha,32);
 assert(nas133_load(&fs,&u,&signed_entry,scratch,bytes,&loaded,&n)==PO64_OK&&n==bytes&&loaded.signed_package&&!memcmp(scratch,pkg,bytes));
 struct start132_app page[2];size_t count=0;bool more=false;uint64_t serial=fs.serial;
 assert(nas133_page(&fs,&u,0,page,2,&count,&more,page_acquire,page_release)==PO64_OK&&count==2&&!more);
 assert(fs.serial==serial+2&&acquires==2&&releases==2&&fs.namespace_root==a.profile_id);
 assert(page[0].local&&page[1].local&&page[0].session==sid&&page[1].session==sid&&page[0].account==a.account_id&&page[1].profile==a.profile_id);
 assert(memcmp(page[0].digest,page[1].digest,32)&&memcmp(page[0].digest,page[1].digest,32)<0);
 for(unsigned i=0;i<2;i++){const struct nta133_review *expected=!memcmp(page[i].digest,review.package_sha,32)?&review:&second;assert(!memcmp(page[i].digest,expected->package_sha,32)&&!strcmp(page[i].title,expected->title));}
 struct start132_app first=page[0],last=page[1];serial=fs.serial;
 assert(nas133_page(&fs,&u,0,page,1,&count,&more,page_acquire,page_release)==PO64_OK&&count==1&&more&&!memcmp(page[0].digest,first.digest,32));
 assert(fs.serial==serial+2&&acquires==3&&releases==3);
 assert(nas133_page(&fs,&u,1,page,1,&count,&more,page_acquire,page_release)==PO64_OK&&count==1&&!more&&!memcmp(page[0].digest,last.digest,32));
 assert(nas133_page(&fs,&u,0,0,0,&count,&more,page_acquire,page_release)==PO64_OK&&!count&&more&&acquires==4);
 assert(nas133_page(&fs,&u,2,page,2,&count,&more,page_acquire,page_release)==PO64_OK&&!count&&!more&&acquires==4);
 refuse=acquires+2;serial=fs.serial;
 assert(nas133_page(&fs,&u,0,page,2,&count,&more,page_acquire,page_release)==PO64_FULL&&!count&&!more&&!page[0].local&&!page[1].local);
 assert(fs.serial==serial+2&&releases==5&&fs.namespace_session==sid);refuse=0;
 row=find(&src);assert(po64_grant(&fs,77,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK);serial=fs.serial;
 assert(nas133_page(&fs,&u,0,page,2,&count,&more,page_acquire,page_release)==PO64_BUSY&&!count&&!more&&fs.serial==serial);
 assert(po64_revoke(&fs,77,token)==PO64_OK);assert(usr_lock(&u)==USR_OK);
 assert(nas133_page(&fs,&u,0,page,2,&count,&more,page_acquire,page_release)==PO64_DENIED&&!count&&!more);
 capsule_test(&u,&gate,&alice,&bob,&a,&review,&second,argv[1]);
 if(combined)puts("REVERSE189 combined durable history and Capsule catalog/import on the same volume PASS");
 independent_installation_test();
 workspace_independent_import_test();
 if(!combined)reverse_extended_installation_test();
 puts("TEA133 signed envelope: signature/key/weak-key/magic/payload/truncation refusal, exact kind consent, durable signed catalog PASS");
 puts("TEA133 catalog page: two packages, one remount per page, no lookahead payload read, exact identities, allocation/busy/locked refusal PASS");
 puts("TEA133 session catalog: review, exact consent, protected remount, busy refusal, stale ticket, enumeration, cold load, lock/switch isolation and removal PASS");
 puts("TEA133 protected persistent catalog: actual accounts, exact local consent, atomic copy, cold read, profile isolation, protected-name tamper, failure and removal PASS");
}
