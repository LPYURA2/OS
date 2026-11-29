#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <styleos/installed_generation.h>
#include <styleos/update_wizard_130.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
/* Host-only fixture. The test runner passes an inherited exclusive regular
 * file descriptor for a disposable installed image. No device paths. */
struct disk {int fd;uint64_t sectors;uint64_t writes;};
static struct ig_workspace work;
static struct ig_transfer transfer;
static bool read_disk(void *ctx,uint64_t at,uint8_t out[512]){
    struct disk *d=ctx;return at<d->sectors&&pread(d->fd,out,512,(off_t)(at*512))==512;
}
static bool write_disk(void *ctx,uint64_t at,const uint8_t in[512]){
    struct disk *d=ctx;d->writes++;return at<d->sectors&&pwrite(d->fd,in,512,(off_t)(at*512))==512;
}
static bool flush(void *ctx){return fdatasync(((struct disk *)ctx)->fd)==0;}
/* Exercise the same scope predicate used by the actual ATA guard.
 * The host wrapper refuses out-of-scope operations before issuing I/O.
 * This is not a guest execution or a substitute for the ATA test. */
struct scoped_disk {struct disk *disk;struct iu_scope scope;uint64_t denied;};
static bool scope_read(void *ctx,uint64_t at,uint8_t out[512]){
    struct scoped_disk *d=ctx;
    if(!iu_scope_allow(&d->scope,at,false)){d->denied++;return false;}
    return read_disk(d->disk,at,out);
}
static bool scope_write(void *ctx,uint64_t at,const uint8_t in[512]){
    struct scoped_disk *d=ctx;
    if(!iu_scope_allow(&d->scope,at,true)){d->denied++;return false;}
    return write_disk(d->disk,at,in);
}
static bool scope_flush(void *ctx){
    struct scoped_disk *d=ctx;
    if(!d->scope.stage){d->denied++;return false;}
    return flush(d->disk);
}
static uint8_t *load(const char *path,size_t *n){
    FILE *f=fopen(path,"rb");struct stat st;
    if(!f)return NULL;
    if(fstat(fileno(f),&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>SIZE_MAX){
        fclose(f);return NULL;
    }
    *n=(size_t)st.st_size;uint8_t *b=malloc(*n);
    bool ok=b&&fread(b,1,*n,f)==*n;
    if(fclose(f)||!ok){free(b);return NULL;}
    return b;
}
struct paint_probe {unsigned fills,texts;};
static void paint_fill(void *ctx,int x,int y,int w,int h,uint32_t rgb){
    struct paint_probe *p=ctx;
    assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=UW_WIDTH&&y+h<=UW_HEIGHT&&rgb<=0xffffff);
    p->fills++;
}
static void paint_text(void *ctx,int x,int y,int w,const char *s,uint32_t rgb,
                       unsigned pixels,bool bold,bool right){
    struct paint_probe *p=ctx;(void)bold;(void)right;
    assert(x>=0&&y>=0&&w>0&&x+w<=UW_WIDTH&&y+(int)pixels<=UW_HEIGHT&&s&&rgb<=0xffffff);
    p->texts++;
}
static void check_paint(const struct uw_state *s,const struct sd64_key *name,enum uw_action expected){
    struct paint_probe p={0};
    const struct uw_painter painter={&p,paint_fill,paint_text};
    assert(uw_paint(s,100,name,&painter)&&p.fills>5&&p.texts>5);
    assert(uw_hit(s,name,800,480)==expected);
    assert(uw_hit(s,name,800,463)==UW_ACT_NONE&&uw_hit(s,name,851,480)==UW_ACT_NONE);
}
static void check_scratch(void){
    uint8_t backing[32];struct uw_scratch s={0};uint64_t first=0,second=0;
    memset(backing,0x7f,sizeof backing);
    assert(!uw_scratch_init(&s,backing,0));
    assert(uw_scratch_init(&s,backing,sizeof backing));
    assert(!uw_scratch_init(&s,backing,sizeof backing));
    for(size_t i=0;i<sizeof backing;i++)assert(!backing[i]);
    assert(!uw_scratch_take(&s,0,&first)&&!uw_scratch_take(&s,33,&first)&&!first);
    assert(uw_scratch_take(&s,17,&first)&&first==1&&s.used==17);
    memset(backing,0xcc,17);
    assert(!uw_scratch_take(&s,1,&second)&&!second);
    assert(!uw_scratch_drop(&s,first+1)&&backing[16]==0xcc);
    assert(uw_scratch_drop(&s,first)&&!s.used);
    for(size_t i=0;i<sizeof backing;i++)assert(!backing[i]);
    assert(uw_scratch_take(&s,32,&second)&&second==2);
    assert(!uw_scratch_drop(&s,first)&&uw_scratch_drop(&s,second));
    s.serial=UINT64_MAX;
    assert(!uw_scratch_take(&s,1,&first)&&first==1&&!s.used);
}
struct test_stream {const uint8_t *data;size_t size,chunk;unsigned mode;};
static bool pump_test(void *ctx,im_sink sink,void *out){
    struct test_stream *s=ctx;
    size_t end=s->size-(s->mode==1);
    for(size_t at=0;at<end;){
        size_t n=end-at;if(n>s->chunk)n=s->chunk;
        if(!sink(out,at+(s->mode==2&&at==0),s->data+at,n))return false;
        at+=n;
    }
    return s->mode!=3;
}
static void check_stream(const uint8_t *package,size_t n,const uint8_t key[32]){
    struct test_stream stream={package,n,1,0};
    struct im_manifest expected={0};
    assert(im_verify_stream(pump_test,&stream,n,n,key,&expected)==IM_OK);
    const size_t chunks[]={7,63,511,512,1024,4096};
    for(size_t i=0;i<sizeof chunks/sizeof chunks[0];i++){
        struct im_manifest m={0};stream.chunk=chunks[i];
        assert(im_verify_stream(pump_test,&stream,n,n,key,&m)==IM_OK);
        assert(m.build==expected.build&&m.bytes==expected.bytes&&!memcmp(m.digest,expected.digest,64));
    }
    for(unsigned mode=1;mode<=3;mode++){
        struct im_manifest m={.build=UINT64_MAX};stream.mode=mode;
        assert(im_verify_stream(pump_test,&stream,n,n,key,&m)==IM_IO&&m.build==UINT64_MAX);
    }
    stream.mode=0;struct im_manifest m={.build=UINT64_MAX};
    assert(im_verify_stream(pump_test,&stream,n,1,key,&m)==IM_CAPACITY&&m.build==UINT64_MAX);
    uint8_t *bad=malloc(n);assert(bad);memcpy(bad,package,n);bad[n-1]^=1;
    stream.data=bad;
    assert(im_verify_stream(pump_test,&stream,n,n,key,&m)==IM_AUTH&&m.build==UINT64_MAX);
    free(bad);
}
static void progress(void *context,enum ig_progress p){
    unsigned *count=context;
    assert((unsigned)p==*count+1);(*count)++;
}
int main(int argc,char **argv){
    if(argc!=5)return 2;
    char *end;errno=0;long fd=strtol(argv[2],&end,10);struct stat st;
    if(errno||*end||fd<0||fd>INT32_MAX||fstat((int)fd,&st)||!S_ISREG(st.st_mode)||
       st.st_size<=0||st.st_size%512)return 2;
    struct disk disk={.fd=(int)fd,.sectors=(uint64_t)st.st_size/512};
    const struct iu_io io={&disk,read_disk,write_disk,flush};
    size_t kn=0,n=0;uint8_t *key=load(argv[3],&kn),*package=load(argv[4],&n);
    if(!key||kn!=32||!package){free(key);free(package);return 2;}
    bool ok=false;
    if(!strcmp(argv[1],"seed"))ok=ig_seed(&work,&io,disk.sectors,package,n,key);
    else if(!strcmp(argv[1],"stage"))ok=ig_stage(&work,&io,disk.sectors,package,n,key);
    else if(!strcmp(argv[1],"request")){
        struct installed_disk d;struct iu_journal j;
        if(n>=640&&installed_disk_open(read_disk,&disk,disk.sectors,&d)&&iu_open(&j,&d,&io)){
            struct iu_import_request r={.name={.parent=1,.length=14},.bytes=n};
            memcpy(r.name.name,"Update.supdate",14);
            for(unsigned i=0;i<8;i++)r.build|=(uint64_t)package[16+i]<<(8*i);
            memcpy(r.digest,package+40,64);
            ok=iu_request_submit(&j,&r);
        }
    }
    else if(!strcmp(argv[1],"wizard")){
        struct sd64_key name={.parent=1,.length=14};
        memcpy(name.name,"Update.supdate",14);
        check_scratch();check_stream(package,n,key);
        struct uw_state state;uw_reset(&state);
        check_paint(&state,&name,UW_ACT_CHECK);
        check_paint(&state,NULL,UW_ACT_NONE);
        uint8_t *buf=NULL;struct uw_scratch scratch={0};uint64_t lease=0;
        unsigned steps=0;uint64_t before=disk.writes;
        struct installed_disk layout;struct iu_journal journal;
        struct iu_boot_context context;
        struct scoped_disk scoped={.disk=&disk};
        const struct iu_io restricted={&scoped,scope_read,scope_write,scope_flush};
        assert(installed_disk_open(read_disk,&disk,disk.sectors,&layout));
        assert(iu_open(&journal,&layout,&io));
        assert(iu_context_make(&journal,false,1,key,&context));
        assert(iu_scope_open(&journal,&context,disk.sectors,false,&scoped.scope));
        size_t hint=SIZE_MAX;
        struct sd64_key missing={.parent=1,.length=7};
        memcpy(missing.name,"missing",7);
        assert(!ig_import_size(&work,&restricted,disk.sectors,&missing,n,&hint)&&hint==SIZE_MAX);
        assert(!ig_import_size(&work,&restricted,disk.sectors,&name,0,&hint)&&hint==SIZE_MAX);
        assert(!ig_import_size(&work,&restricted,disk.sectors,&name,n-1,&hint)&&hint==SIZE_MAX);
        struct sd64_key invalid=name;invalid.parent=2;
        assert(!ig_import_size(&work,&restricted,disk.sectors,&invalid,n,&hint)&&hint==SIZE_MAX);
        assert(disk.writes==before&&!scoped.denied);
        if(ig_import_size(&work,&restricted,disk.sectors,&name,n,&hint)){
            assert(hint==n&&disk.writes==before&&!scoped.denied);
            buf=malloc(hint);assert(buf);
            assert(uw_scratch_init(&scratch,buf,hint)&&uw_scratch_take(&scratch,hint,&lease));
            assert(!uw_prepare(&state,&work,&restricted,disk.sectors,key,buf,hint,progress,&steps));
            ok=uw_verify(&state,&work,&restricted,disk.sectors,&name,key,buf,hint);
            assert(uw_scratch_drop(&scratch,lease));
            for(size_t i=0;i<hint;i++)assert(!buf[i]);
        }else assert(hint==SIZE_MAX);
        struct uw_state streamed;uw_reset(&streamed);
        bool stream_ok=uw_verify_stream(&streamed,&work,&restricted,disk.sectors,&name,key,n);
        assert(stream_ok==ok);
        if(ok)assert(streamed.selected.build==state.selected.build&&
                     streamed.selected.bytes==state.selected.bytes&&
                     !memcmp(streamed.selected.digest,state.selected.digest,64));
        assert(disk.writes==before);
        if(ok){
            assert(state.screen==UW_VERIFY&&state.selected.bytes==n);
            check_paint(&state,&name,UW_ACT_NEXT);
            assert(uw_next(&state)&&state.screen==UW_CHANGES);
            check_paint(&state,&name,UW_ACT_PREPARE);
            struct uw_state progress_view=state;progress_view.screen=UW_PROGRESS;
            for(unsigned step=0;step<=IG_PUBLISHED;step++){
                progress_view.completed=(enum ig_progress)step;
                check_paint(&progress_view,&name,UW_ACT_NONE);
            }
            struct uw_state failure_view=state;failure_view.screen=UW_FAILED;
            failure_view.failure=UW_VERIFY_FAILED;
            check_paint(&failure_view,&name,UW_ACT_OTHER);
            failure_view.failure=UW_PREPARE_FAILED;
            check_paint(&failure_view,&name,UW_ACT_OTHER);
            assert(uw_back(&state)&&uw_next(&state)&&disk.writes==before);
            assert(iu_open(&journal,&layout,&io));
            assert(iu_scope_open(&journal,&context,disk.sectors,true,&scoped.scope));
            assert(uw_scratch_take(&scratch,n,&lease));
            ok=uw_prepare(&state,&work,&restricted,disk.sectors,key,buf,n,progress,&steps);
            assert(uw_scratch_drop(&scratch,lease));
            for(size_t i=0;i<n;i++)assert(!buf[i]);
            assert(ok&&state.screen==UW_READY&&steps==5&&disk.writes>before);
            check_paint(&state,&name,UW_ACT_REBOOT);
            assert(uw_hit(&state,&name,650,480)==UW_ACT_LATER);
            struct uw_state forged=state;forged.completed=IG_WRITTEN;
            assert(uw_hit(&forged,&name,800,480)==UW_ACT_NONE);
            assert(!uw_back(&state)&&!uw_prepare(&state,&work,&restricted,disk.sectors,key,buf,n,progress,&steps));
        }else assert((buf?state.screen==UW_FAILED:state.screen==UW_SOURCE)&&disk.writes==before);
        assert(!scoped.denied);
        if(ok)puts("INSTALLED WIZARD SCOPED IO PASS: bounded read-only size hint and preview, five durable steps, no out-of-scope requests");
        free(buf);
    }
    else if(!strcmp(argv[1],"stream-large")){
        struct sd64_key name={.parent=1,.length=11,.name="Bad.supdate"};
        struct iu_import_request r={0};struct installed_disk layout;struct iu_journal journal;
        struct iu_boot_context context;struct scoped_disk scoped={.disk=&disk};
        const struct iu_io restricted={&scoped,scope_read,scope_write,scope_flush};
        assert(n>UW_SCRATCH_LIMIT&&installed_disk_open(read_disk,&disk,disk.sectors,&layout));
        assert(iu_open(&journal,&layout,&io)&&iu_context_make(&journal,false,1,key,&context));
        assert(iu_scope_open(&journal,&context,disk.sectors,false,&scoped.scope));
        assert(!ig_preview_stream(&work,&restricted,disk.sectors,&name,key,UW_SCRATCH_LIMIT,&r)&&!r.build);
        ok=ig_preview_stream(&work,&restricted,disk.sectors,&name,key,n,&r)&&
            r.bytes==n&&!memcmp(r.digest,package+40,64);
        assert(!disk.writes&&!scoped.denied);
        if(ok)puts("INSTALLED STREAM LARGE PASS: package larger than scratch, no writes");
    }
    else if(!strcmp(argv[1],"stream-stage")||!strcmp(argv[1],"stream-stage-full")){
        bool full=!strcmp(argv[1],"stream-stage-full");
        struct sd64_key name={.parent=1,.length=11,.name="Bad.supdate"};
        if(full){name.length=12;memcpy(name.name,"Full.supdate",12);}
        struct iu_import_request r={0};
        struct installed_disk layout;struct iu_journal journal;struct iu_boot_context context;
        struct scoped_disk scoped={.disk=&disk};
        const struct iu_io restricted={&scoped,scope_read,scope_write,scope_flush};
        assert(n>UW_SCRATCH_LIMIT&&installed_disk_open(read_disk,&disk,disk.sectors,&layout));
        assert(iu_open(&journal,&layout,&io)&&iu_context_make(&journal,false,1,key,&context));
        assert(iu_scope_open(&journal,&context,disk.sectors,true,&scoped.scope));
        assert(ig_preview_stream(&work,&restricted,disk.sectors,&name,key,n,&r));
        assert(r.bytes==n&&!memcmp(r.digest,package+40,64));
        struct iu_import_request wrong=r;wrong.digest[0]^=1;
        unsigned steps=0;
        assert(!ig_stage_stream(&work,&transfer,&restricted,disk.sectors,&wrong,key,progress,&steps));
        assert(!disk.writes&&!steps&&!scoped.denied);
        ok=ig_stage_stream(&work,&transfer,&restricted,disk.sectors,&r,key,progress,&steps);
        fprintf(stderr,"STREAM STAGE result=%u full=%u steps=%u writes=%llu denied=%llu source_poison=%u destination_poison=%u\n",
                (unsigned)ok,(unsigned)full,steps,(unsigned long long)disk.writes,
                (unsigned long long)scoped.denied,(unsigned)transfer.input.poisoned,(unsigned)work.poisoned);
        assert(!work.volume.attached&&!transfer.input.volume.attached&&!transfer.reader.active);
        for(size_t i=0;i<sizeof transfer.window;i++)assert(!transfer.window[i]);
        if(full){
            assert(!ok&&steps==1&&!disk.writes&&!scoped.denied);
            assert(iu_open(&journal,&layout,&io)&&journal.state.phase==IU_IDLE);
            puts("INSTALLED STREAM FULL PASS: verified source, insufficient extent space, no writes");
        }else{
            assert(ok&&steps==5&&disk.writes&&!scoped.denied);
            puts("INSTALLED STREAM STAGE PASS: >2 MiB signed source, bounded copy, cold authentication and publication");
        }
    }
    else if(!strcmp(argv[1],"checked-import")){
        struct iu_import_request r={.name={.parent=1,.length=14},.bytes=n};
        memcpy(r.name.name,"Update.supdate",14);
        if(n>=640){
            for(unsigned i=0;i<8;i++)r.build|=(uint64_t)package[16+i]<<(8*i);
            memcpy(r.digest,package+40,64);
            uint8_t *buf=malloc(n);
            ok=buf&&ig_import_checked(&work,&io,disk.sectors,&r,key,buf,n);
            free(buf);
        }
    }
    else if(!strcmp(argv[1],"import")){
        struct sd64_key name={.parent=1,.length=14};
        memcpy(name.name,"Update.supdate",14);
        uint8_t *buf=malloc(n);
        ok=buf&&ig_import(&work,&io,disk.sectors,&name,key,buf,n);
        free(buf);
    }
    else if(!strcmp(argv[1],"trial")||!strcmp(argv[1],"accept")||
            !strcmp(argv[1],"abort")||!strcmp(argv[1],"revert")){
        struct installed_disk d;struct iu_journal j;
        if(installed_disk_open(read_disk,&disk,disk.sectors,&d)&&iu_open(&j,&d,&io)){
            enum iu_action a=!strcmp(argv[1],"trial")?IU_BEGIN_TRIAL:
                !strcmp(argv[1],"accept")?IU_ACCEPT:!strcmp(argv[1],"abort")?IU_ABORT:IU_REVERT;
            /* Model-only health acknowledgement; never proof of guest boot. */
            if(a==IU_ABORT)ok=iu_change(&j,a,0);
            else{
                uint8_t *buf=malloc(n);size_t got=0;struct im_manifest m;
                enum ig_which which=a==IU_REVERT?IG_PREVIOUS:IG_PENDING;
                ok=buf&&ig_read(&work,&io,disk.sectors,which,key,buf,n,&got,&m)&&
                   got==n&&!memcmp(buf,package,n)&&iu_change(&j,a,0);
                free(buf);
            }
        }
    }else{
        enum ig_which which;
        if(!strcmp(argv[1],"active"))which=IG_ACTIVE;
        else if(!strcmp(argv[1],"pending"))which=IG_PENDING;
        else if(!strcmp(argv[1],"previous"))which=IG_PREVIOUS;
        else{free(key);free(package);return 2;}
        uint8_t *buf=malloc(n);size_t got=0;struct im_manifest m;
        size_t size=0;
        ok=buf&&ig_size(&work,&io,disk.sectors,which,&size)&&size==n&&
           ig_read(&work,&io,disk.sectors,which,key,buf,n,&got,&m)&&
           got==n&&!memcmp(buf,package,n);
        free(buf);
    }
    free(key);free(package);
    if(ok)printf("INSTALLED GENERATION %s PASS\n",argv[1]);
    return ok?0:1;
}
