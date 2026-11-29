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
static bool read_disk(void *ctx,uint64_t at,uint8_t out[512]){
    struct disk *d=ctx;return at<d->sectors&&pread(d->fd,out,512,(off_t)(at*512))==512;
}
static bool write_disk(void *ctx,uint64_t at,const uint8_t in[512]){
    struct disk *d=ctx;d->writes++;return at<d->sectors&&pwrite(d->fd,in,512,(off_t)(at*512))==512;
}
static bool flush(void *ctx){return fdatasync(((struct disk *)ctx)->fd)==0;}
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
        struct uw_state state;uw_reset(&state);
        uint8_t *buf=malloc(n);unsigned steps=0;uint64_t before=disk.writes;
        assert(!uw_prepare(&state,&work,&io,disk.sectors,key,buf,n,progress,&steps));
        ok=buf&&uw_verify(&state,&work,&io,disk.sectors,&name,key,buf,n);
        assert(disk.writes==before);
        if(ok){
            assert(state.screen==UW_VERIFY&&state.selected.bytes==n);
            assert(uw_next(&state)&&state.screen==UW_CHANGES);
            assert(uw_back(&state)&&uw_next(&state)&&disk.writes==before);
            ok=uw_prepare(&state,&work,&io,disk.sectors,key,buf,n,progress,&steps);
            assert(ok&&state.screen==UW_READY&&steps==5&&disk.writes>before);
            assert(!uw_back(&state)&&!uw_prepare(&state,&work,&io,disk.sectors,key,buf,n,progress,&steps));
        }else assert(state.screen==UW_FAILED&&disk.writes==before);
        free(buf);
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
