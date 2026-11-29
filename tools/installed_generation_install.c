#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <styleos/installed_generation.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Private unpublished regular-file installer only. No physical device and
 * no trial/accept override; health confirmation belongs to the real kernel. */
struct disk { int fd; uint64_t sectors; };
static struct ig_workspace work;
static bool read_disk(void *ctx,uint64_t at,uint8_t out[512]){
    struct disk *d=ctx;
    return at<d->sectors&&pread(d->fd,out,512,(off_t)(at*512))==512;
}
static bool write_disk(void *ctx,uint64_t at,const uint8_t in[512]){
    struct disk *d=ctx;
    return at<d->sectors&&pwrite(d->fd,in,512,(off_t)(at*512))==512;
}
static bool flush(void *ctx){return fdatasync(((struct disk *)ctx)->fd)==0;}
static uint8_t *load(const char *path,size_t *size){
    FILE *f=fopen(path,"rb");struct stat st;
    if(!f)return NULL;
    if(fstat(fileno(f),&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>SIZE_MAX){
        fclose(f);return NULL;
    }
    *size=(size_t)st.st_size;
    uint8_t *p=malloc(*size);
    bool ok=p&&fread(p,1,*size,f)==*size&&fgetc(f)==EOF&&!ferror(f);
    if(fclose(f)||!ok){free(p);return NULL;}
    return p;
}
int main(int argc,char **argv){
    if(argc!=5)return 2;
    bool seed=!strcmp(argv[1],"seed"),verify=!strcmp(argv[1],"verify");
    if(!seed&&!verify)return 2;
    char *end;errno=0;long fd=strtol(argv[2],&end,10);struct stat st;
    if(errno||*end||fd<0||fd>INT32_MAX||fstat((int)fd,&st)||!S_ISREG(st.st_mode)||
       st.st_size<=0||st.st_size%512)return 2;
    struct disk disk={(int)fd,(uint64_t)st.st_size/512};
    const struct iu_io io={&disk,read_disk,seed?write_disk:0,seed?flush:0};
    size_t kn=0,n=0;
    uint8_t *key=load(argv[3],&kn),*package=load(argv[4],&n);
    if(!key||kn!=32||!package){free(key);free(package);return 2;}
    bool ok;
    if(seed)ok=ig_seed(&work,&io,disk.sectors,package,n,key);
    else{
        uint8_t *buffer=malloc(n);size_t got=0;struct im_manifest m;
        ok=buffer&&ig_read(&work,&io,disk.sectors,IG_ACTIVE,key,buffer,n,&got,&m)&&
           got==n&&!memcmp(buffer,package,n);
        free(buffer);
    }
    free(key);free(package);
    if(ok)printf("SIGNED INSTALL %s PASS\n",argv[1]);
    return ok?0:1;
}
