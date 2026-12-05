#include "efi.h"
#include <styleos/arch.h>
#include <styleos/installed_generation.h>
#include <styleos/trial_watchdog.h>
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
#include <styleos/pool_generation_130.h>
#include "pool_read_window_132.h"
#endif
#include "installed_boot_key.h"

/* Standalone UEFI boot manager. No fallback to unsigned ESP kernel.
 * This candidate supports 512-byte whole-disk BlockIO only. */
struct media {
    uint32_t id;
    uint8_t removable,present,partition,readonly,caching;
    uint32_t block_size,align;
    uint64_t last;
};
struct blockio {
    uint64_t revision;struct media *media;void *reset;
    EFI_STATUS (EFIAPI *read)(struct blockio *,uint32_t,uint64_t,UINTN,void *);
    EFI_STATUS (EFIAPI *write)(struct blockio *,uint32_t,uint64_t,UINTN,void *);
    EFI_STATUS (EFIAPI *flush)(struct blockio *);
};
_Static_assert(offsetof(struct media,last)==24&&offsetof(struct media,block_size)==12,"EFI media ABI");
_Static_assert(offsetof(struct blockio,read)==24&&offsetof(struct blockio,flush)==40,"EFI BlockIO ABI");
typedef EFI_STATUS (EFIAPI *locate_fn)(unsigned,struct efi_guid *,void *,UINTN *,EFI_HANDLE **);
typedef EFI_STATUS (EFIAPI *load_fn)(uint8_t,EFI_HANDLE,void *,void *,UINTN,EFI_HANDLE *);
typedef EFI_STATUS (EFIAPI *start_fn)(EFI_HANDLE,UINTN *,CHAR16 **);
static struct efi_guid loaded_guid={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct efi_guid path_guid={0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
static struct efi_guid block_guid={0x964e5b21,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
static struct pg130_workspace pool_work;
static struct pc130_control pool_control;
static struct prw132_window pool_read_window;
static bool pool_read_enabled;
#else
static struct ig_workspace work;
static struct ig_transfer import_transfer;
/* Legacy diagnostic only: a heartbeat is evidence of successful I/O,
 * never permission to proceed without authenticated staging. */
static bool mailbox_active;
static uint64_t mailbox_operations;
static void build_note(const char *,uint64_t);
static void mailbox_io(void){
    if(mailbox_active&&++mailbox_operations%1024==0)
        build_note("STYLEOS AB IMPORT IO ",mailbox_operations);
}
static void mailbox_observe(void *unused,enum ig_progress phase){
    (void)unused;
    build_note("STYLEOS AB IMPORT PHASE ",phase);
}
#endif
static _Alignas(4096) uint8_t transfer[512];
struct device {struct blockio *bio;uint32_t id;uint64_t sectors;};
struct esp {uint8_t id[16];uint64_t first,sectors;};
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static uint64_t get64(const uint8_t *a){
    uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)a[i]<<(8*i);return v;
}
static bool current(struct device *d){
    struct media *m=d->bio->media;
    return m&&m->present&&!m->partition&&m->id==d->id&&m->block_size==512&&
           m->last!=UINT64_MAX&&m->last+1==d->sectors&&
           m->align<=4096&&(!m->align||!(m->align&(m->align-1)));
}
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
static bool read_window(void *ctx,uint64_t at,size_t count,uint8_t *out){
    struct device *d=ctx;
    return current(d)&&count&&at<d->sectors&&count<=d->sectors-at&&
        d->bio->read(d->bio,d->id,at,count*512,out)==EFI_SUCCESS&&current(d);
}
#endif
static bool read_disk(void *ctx,uint64_t at,uint8_t out[512]){
    struct device *d=ctx;
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
    if(pool_read_enabled){
        if(!current(d)){prw132_invalidate(&pool_read_window);return false;}
        return prw132_get(&pool_read_window,d->bio,d->id,d->sectors,at,read_window,d,out);
    }
#endif
    if(!current(d)||at>=d->sectors||d->bio->read(d->bio,d->id,at,512,transfer)!=EFI_SUCCESS)return false;
    for(unsigned i=0;i<512;i++)out[i]=transfer[i];
#ifndef STYLEOS_SINGLE_POOL_BOOT_130
    mailbox_io();
#endif
    return true;
}
static bool write_disk(void *ctx,uint64_t at,const uint8_t in[512]){
    struct device *d=ctx;
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
    prw132_invalidate(&pool_read_window);
#endif
    if(!current(d)||d->bio->media->readonly||at>=d->sectors||!d->bio->write)return false;
    for(unsigned i=0;i<512;i++)transfer[i]=in[i];
    bool ok=d->bio->write(d->bio,d->id,at,512,transfer)==EFI_SUCCESS;
#ifndef STYLEOS_SINGLE_POOL_BOOT_130
    if(ok)mailbox_io();
#endif
    return ok;
}
static bool flush(void *ctx){
    struct device *d=ctx;
    return current(d)&&d->bio->flush&&d->bio->flush(d->bio)==EFI_SUCCESS;
}
static bool esp_id(struct efi_boot_services *bs,EFI_HANDLE image,struct esp *out){
    void *p=0;
    if(bs->handle_protocol(image,&loaded_guid,&p)!=EFI_SUCCESS||!p)return false;
    struct efi_loaded_image *l=p;p=0;
    if(!l->device_handle||bs->handle_protocol(l->device_handle,&path_guid,&p)!=EFI_SUCCESS||!p)return false;
    const uint8_t *b=p;bool found=false;
    for(unsigned at=0;at<=4092;){
        const uint8_t *n=b+at;unsigned len=(unsigned)n[2]|(unsigned)n[3]<<8;
        if(len<4||len>4096-at)return false;
        if(n[0]==0x7f)return found&&n[1]==0xff&&len==4;
        if(n[0]==4&&n[1]==1){
            if(found||len!=42||n[40]!=2||n[41]!=2)return false;
            for(unsigned i=0;i<16;i++)out->id[i]=n[24+i];
            out->first=get64(n+8);out->sectors=get64(n+16);found=true;
        }
        at+=len;
    }
    return false;
}
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
typedef struct installed_pool_disk boot_layout;
#define BOOT_DISK_OPEN installed_pool_open
#define BOOT_ESP IP130_ESP
#else
typedef struct installed_disk boot_layout;
#define BOOT_DISK_OPEN installed_disk_open
#define BOOT_ESP INST_ESP
#endif
static bool disk_find(struct efi_boot_services *bs,const struct esp *esp,struct device *out,
                      boot_layout *layout){
    /* LocateHandleBuffer follows ExitBootServices in the EFI boot table. */
    if(bs->hdr.header_size<320)return false;
    locate_fn locate=*(locate_fn *)((uint8_t *)bs+312);
    UINTN count=0;EFI_HANDLE *handles=0;
    if(!locate||locate(2,&block_guid,0,&count,&handles)!=EFI_SUCCESS||!handles)return false;
    unsigned found=0;
    for(UINTN i=0;i<count;i++){
        void *p=0;
        if(bs->handle_protocol(handles[i],&block_guid,&p)!=EFI_SUCCESS||!p)continue;
        struct blockio *bio=p;struct media *m=bio->media;
        if(!m||!bio->read||m->last==UINT64_MAX)continue;
        struct device d={bio,m->id,m->last+1};boot_layout g;
        if(!current(&d)||!BOOT_DISK_OPEN(read_disk,&d,d.sectors,&g))continue;
        const struct installed_part *e=&g.part[BOOT_ESP];
        if(e->first!=esp->first||e->sectors!=esp->sectors||!same(e->id,esp->id,16))continue;
        *out=d;*layout=g;if(++found>1)break;
    }
    return bs->free_pool(handles)==EFI_SUCCESS&&found==1;
}
static void build_note(const char *prefix,uint64_t n){
    char a[20];unsigned k=0;
    do{a[k++]=(char)('0'+n%10);n/=10;}while(n);
    arch_puts(prefix);while(k)arch_putc(a[--k]);arch_putc('\n');
}
#ifdef STYLEOS_SINGLE_POOL_BOOT_130
/* Isolated candidate: exact signed child, no legacy trial ticket and no
 * boot_info change. A separate configuration-table receipt identifies
 * the exact signed generation. Post-EBS mount remains a separate gate. */
static bool allocate_image(void *ctx,size_t n,uint8_t **p){
    struct efi_boot_services *bs=ctx;
    void *result=0;
    if(bs->allocate_pool(EFI_LOADER_DATA,n,&result)!=EFI_SUCCESS||!result)return false;
    *p=result;return true;
}
static void free_image(void *ctx,uint8_t *p){
    struct efi_boot_services *bs=ctx;
    if(bs->free_pool(p)!=EFI_SUCCESS)arch_halt();
}
static void free_scratch(struct efi_boot_services *bs,uint8_t *parts[3]){
    for(unsigned i=0;i<3;i++)if(parts[i]){free_image(bs,parts[i]);parts[i]=0;}
    pool_work.scratch=(struct pg130_scratch){0};
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){
    arch_console_init();arch_puts("STYLEOS POOL LOADER\n");
    if(!table||table->hdr.signature!=EFI_SYSTEM_TABLE_SIGNATURE||!table->boot_services)return EFI_INVALID_PARAMETER;
    struct efi_boot_services *bs=table->boot_services;
    if(bs->hdr.signature!=EFI_BOOT_SERVICES_SIGNATURE||!bs->handle_protocol||
       !bs->allocate_pool||!bs->free_pool||!bs->load_image||!bs->start_image)return EFI_UNSUPPORTED;
    struct esp esp;struct device d;boot_layout layout;
    if(!esp_id(bs,image,&esp)||!disk_find(bs,&esp,&d,&layout)||!layout.redundant){
        arch_puts("STYLEOS POOL REFUSE DISK\n");return EFI_DEVICE_ERROR;
    }
    bool writable=!d.bio->media->readonly&&d.bio->write&&d.bio->flush;
    struct iu_io io={&d,read_disk,writable?write_disk:0,writable?flush:0};
    if(!pc130_open(&pool_control,&io,d.sectors,false)||!pool_control.hold.writable){
        arch_puts("STYLEOS POOL REFUSE JOURNAL\n");return EFI_DEVICE_ERROR;
    }
    size_t nodes,runs,scratch_bytes;uint8_t *scratch[3]={0};
    if(!pg130_scratch_size(&pool_control.geometry,&nodes,&runs,&scratch_bytes))return EFI_OUT_OF_RESOURCES;
    size_t nb=nodes*sizeof(struct dc64_node),rb=runs*sizeof(struct sfs64_run);
    if(!allocate_image(bs,nb,&scratch[0])||!allocate_image(bs,rb,&scratch[1])||!allocate_image(bs,rb,&scratch[2])){
        free_scratch(bs,scratch);return EFI_OUT_OF_RESOURCES;
    }
    if(!pg130_scratch_bind_split(&pool_work.scratch,&pool_control.geometry,scratch[0],nb,scratch[1],rb,scratch[2],rb)){
        free_scratch(bs,scratch);return EFI_DEVICE_ERROR;
    }
    build_note("STYLEOS POOL SCRATCH SPLIT BYTES ",scratch_bytes);
    build_note("STYLEOS POOL SCRATCH NODES ",nodes);build_note("STYLEOS POOL SCRATCH RUNS ",runs);
    /* Always recover through the same controller. FREE is read-only.
     * A non-FREE journal is resolved before any executable is loaded. */
    unsigned phase=pool_control.hold.state.phase;
    /* FREE recovery is read-only. Never cache journal repair or disk discovery. */
    pool_read_enabled=phase==UR130_FREE;
    prw132_invalidate(&pool_read_window);
    arch_puts("STYLEOS POOL RECOVERY BEGIN\n");
    struct pg130_report recovery;
    bool recovered=pg130_recover(&pool_work,&pool_control,installed_boot_key,&recovery);
    pool_read_enabled=false;prw132_invalidate(&pool_read_window);
    if(!recovered||
       !pc130_open(&pool_control,&io,d.sectors,false)||!pool_control.hold.writable||
       pool_control.hold.state.phase!=UR130_FREE){
        free_scratch(bs,scratch);
        arch_puts("STYLEOS POOL REFUSE RECOVERY\n");return EFI_DEVICE_ERROR;
    }
    arch_puts("STYLEOS POOL RECOVERY END\n");
    if(phase!=UR130_FREE)build_note("STYLEOS POOL RECOVERED ",recovery.new_build);
    uint8_t *buffer=0;size_t length=0;struct im_manifest m;struct pg130_selection selected;
    /* Explicit candidate envelope budget for full-buffer UEFI LoadImage.
     * Not a StyleFS file-size limit or production resource policy. */
    arch_puts("STYLEOS POOL GENERATION BEGIN\n");
    pool_read_enabled=true;prw132_invalidate(&pool_read_window);
    bool loaded=pg130_load(&pool_work,&pool_control,installed_boot_key,64u*1024u*1024u,
                   allocate_image,free_image,bs,&buffer,&length,&m,&selected);
    pool_read_enabled=false;prw132_invalidate(&pool_read_window);
    if(!loaded){
        free_scratch(bs,scratch);
        arch_puts("STYLEOS POOL REFUSE GENERATION\n");return EFI_DEVICE_ERROR;
    }
    arch_puts("STYLEOS POOL GENERATION END\n");
    free_scratch(bs,scratch);
    if(length<IM_HEADER||m.bytes!=length-IM_HEADER||m.build!=recovery.new_build){
        free_image(bs,buffer);return EFI_DEVICE_ERROR;
    }
    struct pg130_boot_context context;
    if(!pg130_context_make(&pool_control,d.sectors,(uintptr_t)image,installed_boot_key,&m,&selected,&context)){
        free_image(bs,buffer);return EFI_DEVICE_ERROR;
    }
    static struct efi_guid guid=STYLEOS_POOL_CONTEXT_GUID,legacy=STYLEOS_UPDATE_CONTEXT_GUID;
    typedef EFI_STATUS (EFIAPI *install_fn)(struct efi_guid *,void *);
    install_fn install=(install_fn)bs->install_configuration_table;
    if(!install||table->number_of_table_entries>4096||
       (table->number_of_table_entries&&!table->configuration_table)){
        free_image(bs,buffer);return EFI_DEVICE_ERROR;
    }
    const struct efi_config_entry *entries=table->configuration_table;
    for(UINTN i=0;i<table->number_of_table_entries;i++)
        if(same((const uint8_t *)&entries[i].guid,(const uint8_t *)&guid,16)||
           same((const uint8_t *)&entries[i].guid,(const uint8_t *)&legacy,16)){
            free_image(bs,buffer);return EFI_DEVICE_ERROR;
        }
    build_note("STYLEOS POOL VERIFIED ",m.build);
    load_fn load=(load_fn)bs->load_image;start_fn start=(start_fn)bs->start_image;
    EFI_HANDLE child=0;
    EFI_STATUS rc=load(0,image,0,buffer+IM_HEADER,m.bytes,&child);
    free_image(bs,buffer);
    if(rc!=EFI_SUCCESS||!child){arch_puts("STYLEOS POOL REFUSE LOAD\n");return EFI_DEVICE_ERROR;}
    if(install(&guid,&context)!=EFI_SUCCESS){
        typedef EFI_STATUS (EFIAPI *unload_fn)(EFI_HANDLE);
        unload_fn unload=(unload_fn)bs->unload_image;
        if(unload)(void)unload(child);
        return EFI_DEVICE_ERROR;
    }
    build_note("STYLEOS POOL START ",m.build);
    (void)start(child,0,0);
    if(install(&guid,0)!=EFI_SUCCESS)arch_halt();
    arch_puts("STYLEOS POOL CHILD RETURNED\n");
    return EFI_DEVICE_ERROR;
}
#else
/* A candidate may have changed firmware/device state before returning.
 * Do not launch another EFI in that session. ResetSystem is invoked only
 * after a durable abort, while boot services are still available. */
static void cold_restart(struct efi_system_table *table){
    struct efi_table_header *rt=table->runtime_services;
    typedef void (EFIAPI *reset_fn)(unsigned,EFI_STATUS,UINTN,void *);
    if(rt&&rt->signature==UINT64_C(0x56524553544e5552)&&rt->header_size>=112){
        reset_fn reset=*(reset_fn *)((uint8_t *)rt+104);
        if(reset){
            arch_puts("STYLEOS AB COLD RESTART\n");
            reset(0,EFI_SUCCESS,0,0);
        }
    }
    arch_puts("STYLEOS AB RESET REFUSED\n");
}
static EFI_STATUS watchdog(struct efi_boot_services *bs,UINTN seconds){
    if(bs->hdr.header_size<EFI_WATCHDOG_END)return EFI_UNSUPPORTED;
    efi_watchdog_fn set=*(efi_watchdog_fn *)((uint8_t *)bs+EFI_WATCHDOG_OFFSET);
    return set?set(seconds,0,0,0):EFI_UNSUPPORTED;
}
static struct efi_guid context_guid=STYLEOS_UPDATE_CONTEXT_GUID;
static EFI_STATUS launch(struct efi_system_table *table,EFI_HANDLE image,uint8_t **package,
                         const struct im_manifest *m,struct iu_boot_ticket *ticket,
                         struct iu_boot_context *context){
    struct efi_boot_services *bs=table->boot_services;
    typedef EFI_STATUS (EFIAPI *install_fn)(struct efi_guid *,void *);
    install_fn install=(install_fn)bs->install_configuration_table;
    if(!install||!context||context->build!=m->build||
       table->number_of_table_entries>4096||
       (table->number_of_table_entries&&!table->configuration_table))return EFI_DEVICE_ERROR;
    const struct efi_config_entry *entries=table->configuration_table;
    for(UINTN i=0;i<table->number_of_table_entries;i++)
        if(same((const uint8_t *)&entries[i].guid,(const uint8_t *)&context_guid,16))
            return EFI_DEVICE_ERROR;
    load_fn load=(load_fn)bs->load_image;start_fn start=(start_fn)bs->start_image;
    if(!load||!start)return EFI_UNSUPPORTED;
    EFI_HANDLE child=0;
    arch_puts("STYLEOS AB LOAD IMAGE BEGIN\n");
    EFI_STATUS r=load(0,image,0,*package+IM_HEADER,m->bytes,&child);
    arch_puts(r==EFI_SUCCESS&&child?"STYLEOS AB LOAD IMAGE READY\n":"STYLEOS AB LOAD IMAGE REFUSED\n");
    /* LoadImage copies the source image before returning. Release its
     * temporary allocation before transferring control to the kernel. */
    if(bs->free_pool(*package)!=EFI_SUCCESS)return EFI_DEVICE_ERROR;
    *package=0;
    if(r!=EFI_SUCCESS||!child)return EFI_DEVICE_ERROR;
    if(ticket){
        void *p=0;
        if(bs->handle_protocol(child,&loaded_guid,&p)!=EFI_SUCCESS||!p){
            typedef EFI_STATUS (EFIAPI *unload_fn)(EFI_HANDLE);
            unload_fn unload=(unload_fn)bs->unload_image;
            if(unload)(void)unload(child);
            return EFI_DEVICE_ERROR;
        }
        struct efi_loaded_image *loaded=p;
        loaded->load_options_size=sizeof *ticket;loaded->load_options=ticket;
    }
    /* The ticket lives until StartImage returns. Child copies it pre-EBS.
     * Firmware watchdog covers a hang before ExitBootServices only. */
    if(ticket&&watchdog(bs,30)!=EFI_SUCCESS){
        typedef EFI_STATUS (EFIAPI *unload_fn)(EFI_HANDLE);
        unload_fn unload=(unload_fn)bs->unload_image;
        if(unload)(void)unload(child);
        arch_puts("STYLEOS AB WATCHDOG REFUSED\n");
        return EFI_DEVICE_ERROR;
    }
    enum tw_result hardware=TW_ABSENT;
    if(ticket){
        hardware=tw_arm();
        if(hardware==TW_REFUSED){
            arch_puts("STYLEOS AB PCI WATCHDOG REFUSED\n");
            if(watchdog(bs,0)!=EFI_SUCCESS)arch_halt();
            typedef EFI_STATUS (EFIAPI *unload_fn)(EFI_HANDLE);
            unload_fn unload=(unload_fn)bs->unload_image;
            if(unload)(void)unload(child);
            return EFI_DEVICE_ERROR;
        }
        arch_puts("STYLEOS AB WATCHDOG ARMED\n");
        if(hardware==TW_OK)arch_puts("STYLEOS AB PCI WATCHDOG ARMED\n");
    }
    /* Keep the old trial load options exactly as before. The new public
     * anchor is a separate table, copied by the child before EBS. */
    bool installed=install(&context_guid,context)==EFI_SUCCESS;
    if(installed)r=start(child,0,0);
    else{
        typedef EFI_STATUS (EFIAPI *unload_fn)(EFI_HANDLE);
        unload_fn unload=(unload_fn)bs->unload_image;
        if(unload)(void)unload(child);
        r=EFI_DEVICE_ERROR;
    }
    if(installed&&install(&context_guid,0)!=EFI_SUCCESS)arch_halt();
    if(hardware==TW_OK&&tw_disarm()!=TW_OK)arch_halt();
    if(ticket&&watchdog(bs,0)!=EFI_SUCCESS){
        arch_puts("STYLEOS AB WATCHDOG DISARM REFUSED\n");
        /* Do not launch anything else with an unknown watchdog state. */
        arch_halt();
    }
    return r;
}
static bool read_generation(struct efi_boot_services *bs,const struct iu_io *io,
                            uint64_t sectors,enum ig_which which,uint8_t **buffer,
                            struct im_manifest *m){
    size_t capacity=0,length=0;
    if(*buffer||!ig_size(&work,io,sectors,which,&capacity)||
       bs->allocate_pool(EFI_LOADER_DATA,capacity,(void **)buffer)!=EFI_SUCCESS||!*buffer)
        return false;
    build_note("STYLEOS AB BUFFER ",capacity);
    arch_puts("STYLEOS AB GENERATION READ BEGIN\n");
    if(ig_read(&work,io,sectors,which,installed_boot_key,*buffer,capacity,&length,m)&&length==capacity){
        build_note("STYLEOS AB GENERATION VERIFIED ",m->build);
        return true;
    }
    arch_puts("STYLEOS AB GENERATION READ REFUSED\n");
    if(bs->free_pool(*buffer)==EFI_SUCCESS)*buffer=0;
    return false;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,struct efi_system_table *table){
    arch_console_init();arch_puts("STYLEOS AB LOADER\n");
    if(!table||table->hdr.signature!=EFI_SYSTEM_TABLE_SIGNATURE||!table->boot_services)return EFI_INVALID_PARAMETER;
    struct efi_boot_services *bs=table->boot_services;
    if(bs->hdr.signature!=EFI_BOOT_SERVICES_SIGNATURE||!bs->handle_protocol||
       !bs->allocate_pool||!bs->free_pool)return EFI_UNSUPPORTED;
    struct esp esp;struct device d;struct installed_disk layout;
    if(!esp_id(bs,image,&esp)||!disk_find(bs,&esp,&d,&layout)){
        arch_puts("STYLEOS AB REFUSE DISK\n");return EFI_DEVICE_ERROR;
    }
    bool writable=!d.bio->media->readonly&&d.bio->write&&d.bio->flush;
    struct iu_io io={&d,read_disk,writable?write_disk:0,writable?flush:0};
    struct iu_journal j;
    if(!iu_open(&j,&layout,&io)){arch_puts("STYLEOS AB REFUSE JOURNAL\n");return EFI_DEVICE_ERROR;}
    uint8_t *buffer=0;struct im_manifest m;
    if(j.writable&&j.state.phase==IU_IDLE){
        struct iu_import_request request;
        enum iu_request_result result=iu_request_take(&j,&request);
        if(result==IU_REQ_READY){
            arch_puts("STYLEOS AB IMPORT STREAM BEGIN\n");
            mailbox_operations=0;mailbox_active=true;
            bool ok=ig_stage_stream(&work,&import_transfer,&io,d.sectors,&request,
                                    installed_boot_key,mailbox_observe,0);
            mailbox_active=false;
            build_note("STYLEOS AB IMPORT IO TOTAL ",mailbox_operations);
            arch_puts(ok?"STYLEOS AB IMPORT STAGED\n":"STYLEOS AB IMPORT REFUSED\n");
            if(ok){
                /* Mailbox was durably consumed before staging. Separate the
                 * modifying firmware session from LoadImage/StartImage.
                 * Do not reset unless the exact published state is readable;
                 * never continue booting a candidate if ResetSystem returns. */
                if(!iu_open(&j,&layout,&io)||!j.writable||j.state.phase!=IU_STAGED||
                   j.state.candidate_build!=request.build||
                   !iu_request_empty(&j))goto refused;
                arch_puts("STYLEOS AB IMPORT RESTART\n");
                cold_restart(table);
                goto refused;
            }
        }else if(result!=IU_REQ_NONE)arch_puts("STYLEOS AB REQUEST REFUSED\n");
        /* Re-read durable state after consumption/staging or any uncertainty. */
        if(!iu_open(&j,&layout,&io))goto refused;
    }
    if(j.writable&&j.state.phase==IU_STAGED){
        if(read_generation(bs,&io,d.sectors,IG_PENDING,&buffer,&m)){
            arch_puts("STYLEOS AB TRIAL JOURNAL BEGIN\n");
            if(!iu_change(&j,IU_BEGIN_TRIAL,0))goto refused;
            arch_puts("STYLEOS AB TRIAL JOURNAL DURABLE\n");
            struct iu_boot_ticket ticket;struct iu_boot_context context;
            if(!iu_make_ticket(&j,&ticket)||
               !iu_context_make(&j,true,(uintptr_t)image,installed_boot_key,&context))goto refused;
            build_note("STYLEOS AB TRIAL ",m.build);
            (void)launch(table,image,&buffer,&m,&ticket,&context);
            arch_puts("STYLEOS AB CANDIDATE RETURNED\n");
            if(!iu_open(&j,&layout,&io)||!j.writable||j.state.phase!=IU_TRIAL||
               j.state.sequence!=ticket.sequence||!iu_change(&j,IU_ABORT,0))goto refused;
            arch_puts("STYLEOS AB ROLLBACK\n");
            cold_restart(table);
            goto refused;
        }
        if(!iu_change(&j,IU_ABORT,0))goto refused;
        arch_puts("STYLEOS AB ROLLBACK\n");
    }else if(j.writable&&(j.state.phase==IU_TRIAL||j.state.phase==IU_PREPARING)){
        if(!iu_change(&j,IU_ABORT,0))goto refused;
        arch_puts("STYLEOS AB ROLLBACK\n");
    }
    if(buffer||!read_generation(bs,&io,d.sectors,IG_ACTIVE,&buffer,&m))goto refused;
    build_note("STYLEOS AB ACTIVE ",m.build);
    struct iu_boot_context active_context;
    if(!iu_context_make(&j,false,(uintptr_t)image,installed_boot_key,&active_context))goto refused;
    (void)launch(table,image,&buffer,&m,0,&active_context);
refused:
    if(buffer)(void)bs->free_pool(buffer);
    arch_puts("STYLEOS AB REFUSE BOOT\n");
    return EFI_DEVICE_ERROR;
}

#endif /* STYLEOS_SINGLE_POOL_BOOT_130 */
