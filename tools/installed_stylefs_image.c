#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <styleos/installed_disk.h>
#include <styleos/system_preferences_132.h>
#include <styleos/pool_generation_130.h>
#include <styleos/installed_manifest.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct image { int fd; uint64_t first,sectors; };
struct source { int fd; uint64_t size; };
static struct pp64_stream_workspace work;
static struct bs_service block;
static struct pg130_workspace pool_workspace;
static bool host_scratch(const struct pv64_geometry *g){
    struct pg130_scratch *s=&pool_workspace.scratch;
    if(s->bytes&&pg130_scratch_matches(s,g))return true;
    if(pool_workspace.volume.attached||pool_workspace.volume.objects.active||pool_workspace.writer.active||block.busy)return false;
    size_t n,r,b;if(!pg130_scratch_size(g,&n,&r,&b))return false;
    size_t nb=n*sizeof(struct dc64_node),rb=r*sizeof(struct sfs64_run);
    void *nodes=malloc(nb),*runs=malloc(rb),*previous=malloc(rb);struct pg130_scratch next;
    if(!pg130_scratch_bind_split(&next,g,nodes,nb,runs,rb,previous,rb)){
        free(nodes);free(runs);free(previous);return false;
    }
    free(s->nodes);free(s->runs);free(s->previous);*s=next;return true;
}
#define HOST_NODES pool_workspace.scratch.nodes
#define HOST_RUNS pool_workspace.scratch.runs
#define HOST_PREVIOUS pool_workspace.scratch.previous
#define HOST_NODE_CAP pool_workspace.scratch.node_cap
#define HOST_RUN_CAP pool_workspace.scratch.run_cap

static bool read_sector(void *opaque,uint64_t n,uint8_t *out){
    const struct image *image=opaque;
    return n<image->sectors&&pread(image->fd,out,512,(off_t)((image->first+n)*512))==512;
}
static bool write_sector(void *opaque,uint64_t n,const uint8_t *in){
    const struct image *image=opaque;
    return n<image->sectors&&pwrite(image->fd,in,512,(off_t)((image->first+n)*512))==512;
}
static bool flush(void *opaque){return fdatasync(((struct image *)opaque)->fd)==0;}
static bool file_source(void *opaque,uint64_t at,uint8_t *out,size_t bytes){
    const struct source *s=opaque;
    return at<=s->size&&bytes<=s->size-at&&pread(s->fd,out,bytes,(off_t)at)==(ssize_t)bytes;
}
static bool file_equal(void *opaque,uint64_t at,const uint8_t *data,size_t bytes){
    struct source *s=opaque;
    uint8_t buffer[4096];
    while(bytes){
        size_t n=bytes<sizeof buffer?bytes:sizeof buffer;
        if(!file_source(s,at,buffer,n)||memcmp(buffer,data,n))return false;
        data+=n;at+=n;bytes-=n;
    }
    return true;
}
static struct sd64_key key(uint64_t parent,const char *name){
    struct sd64_key k={.parent=parent};
    size_t n=strlen(name);
    if(!n||n>SD64_NAME)return k;
    k.length=(uint16_t)n;memcpy(k.name,name,n);
    return k;
}
static bool create_folder(struct po64_service *fs,uint64_t parent,const char *name,uint64_t *id){
    struct sd64_key k=key(parent,name);
    struct po64_snapshot snap;
    if(po64_snapshot(fs,&snap)!=PO64_OK||po64_mkdir(fs,snap,&k,0)!=PO64_OK)return false;
    *id=fs->pair.id_floor;
    return true;
}
static bool import_file(struct po64_service *fs,uint64_t parent,const char *name,const char *path){
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    struct stat statbuf;
    bool ok=fstat(fd,&statbuf)==0&&S_ISREG(statbuf.st_mode)&&statbuf.st_size>=0;
    struct source source={fd,ok?(uint64_t)statbuf.st_size:0};
    struct sd64_key k=key(parent,name);
    struct po64_snapshot snap;
    uint64_t token=0;
    if(ok)ok=po64_snapshot(fs,&snap)==PO64_OK&&po64_create_empty(fs,snap,&k,0)==PO64_OK;
    uint64_t id=fs->pair.id_floor;
    if(ok)ok=po64_grant_access(fs,1,&k,id,1,PO64_WRITE,&token)==PO64_OK&&
             po64_write(fs,1,token,source.size,file_source,&source)==PO64_OK;
    if(ok)ok=po64_grant(fs,1,&k,id,2,&token)==PO64_OK&&po64_read(fs,1,token,file_equal,&source)==PO64_OK&&
             po64_revoke(fs,1,token)==PO64_OK;
    return close(fd)==0&&ok;
}
/* Resolve exact directory components against one verified snapshot. */
static enum po64_status child(struct po64_service *fs,struct po64_snapshot snap,
                              uint64_t parent,const char *name,struct po64_row *result){
    struct sd64_key wanted=key(parent,name);
    if(!wanted.length)return PO64_INVALID;
    for(uint64_t first=0;;){
        struct po64_row rows[PO64_PAGE_MAX];
        size_t count=0;
        enum po64_status rc=po64_children(fs,snap,parent,first,rows,PO64_PAGE_MAX,&count);
        if(rc!=PO64_OK)return rc;
        for(size_t i=0;i<count;++i){
            const struct sd64_key *k=&rows[i].entry.key;
            if(k->length==wanted.length&&!memcmp(k->name,name,k->length)){*result=rows[i];return PO64_OK;}
        }
        if(count<PO64_PAGE_MAX)return PO64_END;
        first+=count;
    }
}
static bool check_entry(struct po64_service *fs,uint64_t parent,const char *name,
                        const char *expected,bool absent,uint64_t *id){
    struct po64_snapshot snap;
    struct po64_row row;
    if(po64_snapshot(fs,&snap)!=PO64_OK)return false;
    enum po64_status rc=child(fs,snap,parent,name,&row);
    if(absent)return rc==PO64_END;
    if(rc!=PO64_OK)return false;
    if(id)*id=row.entry.target;
    if(!expected)return row.entry.kind==SD64_DIRECTORY;
    if(row.entry.kind!=SD64_FILE)return false;
    int fd=open(expected,O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    struct stat sb;
    struct source source={fd,row.bytes};
    uint64_t token=0;
    bool ok=!fstat(fd,&sb)&&S_ISREG(sb.st_mode)&&sb.st_size>=0&&(uint64_t)sb.st_size==row.bytes&&
        po64_grant(fs,1,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK&&
        po64_read(fs,1,token,file_equal,&source)==PO64_OK&&po64_revoke(fs,1,token)==PO64_OK;
    if(ok)printf("FILE object=%llu revision=%llu bytes=%llu\n",(unsigned long long)row.entry.target,
                 (unsigned long long)row.revision,(unsigned long long)row.bytes);
    return close(fd)==0&&ok;
}
/* Test-only extraction from a cold, read-only mounted profile root. */
static bool copy_out(void *opaque,uint64_t at,const uint8_t *bytes,size_t n){
    struct source *dst=opaque;
    return at<=dst->size&&n<=dst->size-at&&pwrite(dst->fd,bytes,n,(off_t)at)==(ssize_t)n;
}
static bool export_entry(struct po64_service *fs,uint64_t parent,const char *name,const char *path){
    struct po64_snapshot snap;struct po64_row row;
    enum po64_status rc=po64_snapshot(fs,&snap);
    if(rc!=PO64_OK){fprintf(stderr,"extract: snapshot status=%u\n",(unsigned)rc);return false;}
    rc=child(fs,snap,parent,name,&row);
    if(rc!=PO64_OK){fprintf(stderr,"extract: exact file lookup status=%u\n",(unsigned)rc);return false;}
    if(row.entry.kind!=SD64_FILE||row.bytes>INT64_MAX){fprintf(stderr,"extract: invalid file kind or size\n");return false;}
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if(fd<0){perror("extract: create output");return false;}
    struct source dst={fd,row.bytes};
    rc=po132_read_record(fs,snap,&row,copy_out,&dst);
    if(rc!=PO64_OK)fprintf(stderr,"extract: file read status=%u\n",(unsigned)rc);
    bool ok=rc==PO64_OK&&fsync(fd)==0;
    struct stat st;
    if(ok)ok=fstat(fd,&st)==0&&st.st_size>=0&&(uint64_t)st.st_size==row.bytes;
    if(close(fd))ok=false;
    if(!ok)(void)unlink(path);
    return ok;
}
static bool provision(struct image *image,const struct pv64_geometry *g){
    const unsigned rw=BS_READ|BS_WRITE;
    uint64_t generation;
    uint64_t data=g->sectors-2-g->dir_sectors-g->inode_sectors;
    const struct bs_backend backend={image,1,image->sectors,true,false,read_sector,write_sector,flush};
    struct pp64_layout layout={.owner=1,.dir_sectors=g->dir_sectors,.inode_sectors=g->inode_sectors,
                              .data_sectors=data,.data_start=g->data_start};
    bool ok=bs_attach(&block,&backend,&generation)==BS_OK;
    if(!ok)return false;
    uint64_t start=g->start;
    ok=bs_grant_range(&block,generation,1,start,2,rw,&layout.receipt)==BS_OK&&
       bs_grant_range(&block,generation,1,start+2,g->dir_sectors,rw,&layout.dir)==BS_OK&&
       bs_grant_range(&block,generation,1,start+2+g->dir_sectors,g->inode_sectors,rw,&layout.inode)==BS_OK&&
       bs_grant_range(&block,generation,1,start+2+g->dir_sectors+g->inode_sectors,data,rw,&layout.data)==BS_OK;
    struct pp64_pair pair;
    if(ok)ok=dc64_provision(&block,1,layout.dir,g->dir_sectors)==DC64_OK&&
             ir64_provision(&block,1,layout.inode,g->inode_sectors,data,g->data_start)==IP64_OK&&
             pp64_provision_ids(&block,&layout,&work.pair,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,HOST_RUN_CAP,&pair)==PP64_OK;
    bool retired=bs_revoke_owner(&block,1)==BS_OK&&bs_detach(&block,generation)==BS_OK;
    return ok&&retired;
}
static const char *const folders[]={"Загрузки","Документы","Проекты","Музыка","Изображения","Видео"};
enum { POOL_FIXTURE_ROLE=INST_ROLES, POOL_EMPTY_ROLE, SHARED_DATA_ROLE };
/* Offline test provisioning only. The physical root contains disjoint
 * System and Data directories. No executable or boot selector is installed. */
/* Offline fixture only: a nonempty user document survives every cut. */
static bool sentinel_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
    (void)ctx;
    for(size_t i=0;i<n;i++)p[i]=(uint8_t)((at+i)*37u+19u);
    return true;
}
static bool sentinel_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
    uint64_t *seen=ctx;
    if(at!=*seen||at>513||n>513-at)return false;
    for(size_t i=0;i<n;i++)if(p[i]!=(uint8_t)((at+i)*37u+19u))return false;
    *seen+=n;return true;
}
static bool pool_sentinel(struct po64_service *fs,uint64_t profile,bool format){
    struct po64_snapshot snap;struct po64_row row;
    struct sd64_key k=key(profile,"fixture.txt");
    if(po64_snapshot(fs,&snap)!=PO64_OK)return false;
    if(format)return po64_create_file(fs,snap,&k,513,sentinel_source,NULL,&row)==PO64_OK;
    uint64_t token=0,seen=0;
    if(child(fs,snap,profile,"fixture.txt",&row)!=PO64_OK||row.entry.kind!=SD64_FILE||
       row.bytes!=513||row.revision!=1||
       po64_grant(fs,1,&k,row.entry.target,row.revision,&token)!=PO64_OK)return false;
    bool ok=po64_read(fs,1,token,sentinel_sink,&seen)==PO64_OK&&seen==513;
    return po64_revoke(fs,1,token)==PO64_OK&&ok;
}
static bool pool_tree(struct po64_service *fs,bool format,bool sentinel){
    uint64_t system=0,data=0,users=0,profile=0,ignored=0;
    if(format){
        if(!create_folder(fs,1,"System",&system)||!create_folder(fs,1,"Data",&data)||
           !create_folder(fs,data,"Apps",&ignored)||!create_folder(fs,data,"Users",&users)||
           !create_folder(fs,users,"1",&profile)||!create_folder(fs,data,"Обновления",&ignored))return false;
        for(size_t i=0;i<sizeof folders/sizeof folders[0];i++)
            if(!create_folder(fs,profile,folders[i],&ignored))return false;
    }else{
        if(!check_entry(fs,1,"System",NULL,false,&system)||
           !check_entry(fs,1,"Data",NULL,false,&data)||
           !check_entry(fs,data,"Apps",NULL,false,NULL)||
           !check_entry(fs,data,"Users",NULL,false,&users)||
           !check_entry(fs,users,"1",NULL,false,&profile)||
           !check_entry(fs,data,"Обновления",NULL,false,NULL))return false;
        for(size_t i=0;i<sizeof folders/sizeof folders[0];i++)
            if(!check_entry(fs,profile,folders[i],NULL,false,NULL))return false;
    }
    if(system!=2||data!=3||profile<=data)return false;
    if(sentinel){
        if(!pool_sentinel(fs,profile,format))return false;
    }else{
        struct po64_snapshot snap;struct po64_row row;
        if(po64_snapshot(fs,&snap)!=PO64_OK||child(fs,snap,profile,"fixture.txt",&row)!=PO64_END)return false;
    }
    printf("POOL ROOTS system=%llu data=%llu profile=%llu\n",
           (unsigned long long)system,(unsigned long long)data,(unsigned long long)profile);
    return true;
}
static bool populate(struct po64_service *fs,unsigned role,const char *efi,const char *tea){
    uint64_t id=0,ignored=0;
    if(role==INST_SYSTEM_B)return true;
    if(role==INST_SYSTEM_A)return !efi||(create_folder(fs,1,"System",&id)&&import_file(fs,id,"Kernel.efi",efi));
    if(!create_folder(fs,1,"Apps",&id)||(tea&&!import_file(fs,id,"Explorer.tea",tea)))return false;
    if(!create_folder(fs,1,"Users",&id)||!create_folder(fs,id,"1",&id))return false;
    for(size_t i=0;i<sizeof folders/sizeof folders[0];++i)
        if(!create_folder(fs,id,folders[i],&ignored))return false;
    return create_folder(fs,1,"Обновления",&ignored);
}
static bool verify_install(struct po64_service *fs,unsigned role,const char *efi,const char *tea){
    uint64_t parent=0;
    if(role==INST_SYSTEM_B)return fs->work->pair.dir.count==0;
    if(role==INST_SYSTEM_A)return efi?(check_entry(fs,1,"System",NULL,false,&parent)&&
                                  check_entry(fs,parent,"Kernel.efi",efi,false,NULL)):fs->work->pair.dir.count==0;
    if(!check_entry(fs,1,"Apps",NULL,false,&parent)||
       (tea&&!check_entry(fs,parent,"Explorer.tea",tea,false,NULL))||
       !check_entry(fs,1,"Users",NULL,false,&parent)||
       !check_entry(fs,parent,"1",NULL,false,&parent))return false;
    for(size_t i=0;i<sizeof folders/sizeof folders[0];++i)
        if(!check_entry(fs,parent,folders[i],NULL,false,NULL))return false;
    return check_entry(fs,1,"Обновления",NULL,false,NULL);
}
struct query { const char *folder,*name,*expected; bool absent; };
static bool visit(struct image disk,const struct installed_part *part,unsigned role,bool format,bool verify_layout,
                  const char *efi,const char *tea,const struct query *query){
    struct pv64_geometry g;
    bool redundant=false;
    if(!installed_volume_open(read_sector,&disk,part,&g,&redundant)||((format||role==SHARED_DATA_ROLE)&&!redundant))return false;
    struct image image={disk.fd,part->first,part->sectors};
    if(!host_scratch(&g)||(format&&!provision(&image,&g)))return false;
    const struct bs_backend be={&image,1,image.sectors,format,false,read_sector,
                                format?write_sector:NULL,format?flush:NULL};
    uint64_t generation=0;
    if(bs_attach(&block,&be,&generation)!=BS_OK)return false;
    struct pv64_volume v={0};
    bool ok=pv64_mount(&v,&block,generation,1,&g,format,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,format?HOST_PREVIOUS:NULL,HOST_RUN_CAP)==PO64_OK&&
            v.objects.pair.id_floor;
    if(ok&&(role==POOL_FIXTURE_ROLE||role==POOL_EMPTY_ROLE))
        ok=pool_tree(&v.objects,format,role==POOL_FIXTURE_ROLE);
    else if(ok&&role==SHARED_DATA_ROLE)ok=(!format&&!verify_layout)||v.objects.work->pair.dir.count==0;
    else if(ok&&format)ok=populate(&v.objects,role,efi,tea);
    else if(ok&&verify_layout)ok=verify_install(&v.objects,role,efi,tea);
    if(ok&&query&&(role==INST_DATA||role==SHARED_DATA_ROLE)){
        uint64_t parent=0;
        parent=1;const char *at=query->folder;
        while(ok&&*at){
            char component[SD64_NAME+1];size_t n=0;
            while(at[n]&&at[n]!='/'){if(n==SD64_NAME){ok=false;break;}++n;}
            if(!ok||!n){ok=false;break;}
            memcpy(component,at,n);component[n]=0;
            ok=check_entry(&v.objects,parent,component,NULL,false,&parent);
            at+=n;if(*at=='/')++at;
        }
        if(ok)ok=check_entry(&v.objects,parent,query->name,query->expected,query->absent,NULL);
    }
    if(ok)printf("VOLUME role=%u first=%llu sectors=%llu sequence=%llu id_floor=%llu\n",role,
                 (unsigned long long)part->first,(unsigned long long)part->sectors,
                 (unsigned long long)v.objects.pair.sequence,(unsigned long long)v.objects.pair.id_floor);
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,generation)==BS_OK;
    return ok&&retired;
}
/* Signed single-image offline acceptance. The canonical file is not
 * yet a firmware boot authority. The trusted external source is stable
 * for each operation. No automatic formatting, deletion or replacement. */
static bool pool_signed_file(struct image disk,const struct installed_pool_disk *p,
                             const uint8_t public_key[32],struct source *src,
                             const struct im_manifest *expected,bool seed){
    const struct installed_part *part=&p->part[IP130_POOL];
    struct pv64_geometry g;bool redundant=false;
    if(!installed_volume_open(read_sector,&disk,part,&g,&redundant)||
       (seed&&(!p->redundant||!redundant))||!host_scratch(&g))return false;
    struct image image={disk.fd,part->first,part->sectors};
    const struct bs_backend be={&image,1,image.sectors,seed,false,read_sector,
                                 seed?write_sector:NULL,seed?flush:NULL};
    uint64_t gen=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(&v,&block,gen,1,&g,seed,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,seed?HOST_PREVIOUS:NULL,HOST_RUN_CAP)==PO64_OK;
    struct po64_service *fs=&v.objects;
    struct po64_snapshot snap;struct po64_row row;
    struct sd64_key k=key(2,"Generation.supdate");
    if(ok)ok=pg130_roots(fs,&snap);
    if(ok&&seed){
        ok=child(fs,snap,2,"Generation.supdate",&row)==PO64_END&&
           po64_create_file(fs,snap,&k,src->size,file_source,src,&row)==PO64_OK&&
           po64_snapshot(fs,&snap)==PO64_OK;
    }
    uint64_t token=0;struct im_manifest actual;
    if(ok)ok=pg130_selected(fs,public_key,&row,&actual,&snap)&&row.bytes==src->size&&
             actual.build==expected->build&&actual.bytes==expected->bytes&&
             !memcmp(actual.digest,expected->digest,sizeof actual.digest)&&
             po64_grant(fs,1,&row.entry.key,row.entry.target,row.revision,&token)==PO64_OK;
    if(ok){
        ok=po64_read(fs,1,token,file_equal,src)==PO64_OK;
        if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    }
    if(ok)printf("POOL SIGNED build=%llu object=%llu revision=%llu bytes=%llu\n",
                 (unsigned long long)actual.build,(unsigned long long)row.entry.target,
                 (unsigned long long)row.revision,(unsigned long long)row.bytes);
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    return ok&&retired;
}
/* Host-only observation and process interruption at durable boundaries. */
static void pool_event(void *context,enum pg130_boundary point,const struct pg130_report *r){
    const char *cut=*(const char *const *)context;
    const char *names[]={"held","data","staged","committed","accepted","checkpoint","released"};
    if(point==PG130_HELD)printf("POOL HELD txn=%llu runs=%u\n",(unsigned long long)r->transaction,r->run_count);
    if(point==PG130_STAGED)puts("POOL STAGED AUTHENTICATED");
    if(point==PG130_COMMITTED)puts("POOL COMMITTED");
    if(point==PG130_ACCEPTED)puts("POOL ACCEPTED");
    if(point==PG130_CHECKPOINT)puts("POOL CHECKPOINT");
    if(point==PG130_RELEASED)puts("POOL RELEASED");
    if(point!=PG130_DATA)fflush(stdout);
    if((unsigned)point<sizeof names/sizeof names[0]&&cut&&!strcmp(cut,names[point])){
        printf("POOL INTERRUPTED %s\n",cut);fflush(stdout);_exit(77);
    }
}
static bool pool_signed(struct image disk,const char *pub,const char *package,bool seed,bool update,const char *cut){
    struct installed_pool_disk p;
    if(!installed_pool_open(read_sector,&disk,disk.sectors,&p)||!p.redundant)return false;
    uint8_t key_bytes[32],extra;int keyfd=open(pub,O_RDONLY|O_CLOEXEC);
    if(keyfd<0)return false;
    bool ok=read(keyfd,key_bytes,sizeof key_bytes)==(ssize_t)sizeof key_bytes&&read(keyfd,&extra,1)==0;
    if(close(keyfd))ok=false;
    if(!ok)return false;
    if(!package){
        const struct iu_io recovery_io={&disk,read_sector,write_sector,flush};
        struct pc130_control control;
        struct pg130_report report;
        bool recovered=pc130_open(&control,&recovery_io,disk.sectors,false)&&
                       host_scratch(&control.geometry)&&pg130_recover(&pool_workspace,&control,key_bytes,&report);
        if(recovered&&report.phase!=UR130_FREE)
            printf("POOL RECOVERED build=%llu phase=%u\n",(unsigned long long)report.new_build,report.phase);
        return recovered;
    }
    int fd=open(package,O_RDONLY|O_CLOEXEC);if(fd<0)return false;
    struct stat st;ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>=IM_HEADER;
    struct source src={fd,ok?(uint64_t)st.st_size:0};struct im_manifest manifest;
    if(ok&&!update)ok=im_verify(file_source,&src,src.size,src.size,key_bytes,&manifest)==IM_OK;
    const struct iu_io io={&disk,read_sector,(seed||update)?write_sector:NULL,(seed||update)?flush:NULL};
    struct pc130_control control;
    if(ok&&seed){
        uint8_t blank[512]={0},actual[512];
        for(unsigned i=0;i<2&&ok;i++)
            ok=read_sector(&disk,p.part[IP130_CONTROL].first+i,actual)&&!memcmp(blank,actual,512);
        if(ok)ok=pool_signed_file(disk,&p,key_bytes,&src,&manifest,true)&&
                 pool_signed_file(disk,&p,key_bytes,&src,&manifest,false)&&
                 pc130_open(&control,&io,disk.sectors,true);
    }else if(ok&&update){
        struct pg130_source input={file_source,&src,src.size};struct pg130_report report;
        ok=pc130_open(&control,&io,disk.sectors,false)&&
           host_scratch(&control.geometry)&&pg130_replace(&pool_workspace,&control,key_bytes,&input,&report,pool_event,&cut);
        if(ok)printf("POOL UPDATE PASS old=%llu new=%llu before-free=%llu after-free=%llu retired=%llu previous-only=%llu\n",
           (unsigned long long)report.old_build,(unsigned long long)report.new_build,
           (unsigned long long)report.free_before,(unsigned long long)report.free_after,
           (unsigned long long)report.retired_sectors,(unsigned long long)report.retired_previous_only);
    }else if(ok)ok=pc130_open(&control,&io,disk.sectors,false)&&
                   control.hold.state.phase==UR130_FREE&&
                   pool_signed_file(disk,&p,key_bytes,&src,&manifest,false);
    if(ok)printf("POOL CONTROL phase=%u capacity=%llu start=%llu\n",
                 control.hold.state.phase,(unsigned long long)control.hold.geometry.capacity,
                 (unsigned long long)control.hold.geometry.start);
    return close(fd)==0&&ok;
}
/* Host acceptance only. Produce a receipt by the same loader routine,
 * then cold-open CONTROL and exercise exact identity + scoped admission. */
static bool pool_alloc(void *unused,size_t bytes,uint8_t **out){
    (void)unused;*out=malloc(bytes);return *out!=NULL;
}
static void pool_free(void *unused,uint8_t *p){(void)unused;free(p);}
static bool pool_context_test(struct image disk,const char *pub,unsigned mode){
    uint8_t public_key[32],extra;int fd=open(pub,O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    bool ok=read(fd,public_key,sizeof public_key)==(ssize_t)sizeof public_key&&read(fd,&extra,1)==0;
    if(close(fd))ok=false;
    const struct iu_io io={&disk,read_sector,write_sector,flush};
    struct pc130_control control;
    struct pg130_selection selected;struct im_manifest manifest;
    uint8_t *bytes=NULL;size_t length=0;
    struct pg130_boot_context receipt;
    if(!ok||!pc130_open(&control,&io,disk.sectors,false)||
       !host_scratch(&control.geometry)||!pg130_load(&pool_workspace,&control,public_key,64u*1024u*1024u,pool_alloc,pool_free,NULL,
                    &bytes,&length,&manifest,&selected))return false;
    free(bytes);
    if(!pg130_context_make(&control,disk.sectors,1,public_key,&manifest,&selected,&receipt)||
       !pc130_open(&control,&io,disk.sectors,false)||
       !pg130_context_match(&pool_workspace,&control,disk.sectors,&receipt))return false;
    /* Mutate each independently verified field. Parent is checked by
     * pre-EBS capture; no firmware parent exists on a host fixture. */
    const size_t offsets[]={
        offsetof(struct pg130_boot_context,magic),offsetof(struct pg130_boot_context,version),
        offsetof(struct pg130_boot_context,size),offsetof(struct pg130_boot_context,journal_sequence),
        offsetof(struct pg130_boot_context,transaction),offsetof(struct pg130_boot_context,fs_sequence),
        offsetof(struct pg130_boot_context,object),offsetof(struct pg130_boot_context,revision),
        offsetof(struct pg130_boot_context,build),offsetof(struct pg130_boot_context,bytes),
        offsetof(struct pg130_boot_context,disk_sectors),offsetof(struct pg130_boot_context,pool_first),
        offsetof(struct pg130_boot_context,pool_sectors),offsetof(struct pg130_boot_context,disk_id),
        offsetof(struct pg130_boot_context,control_id),offsetof(struct pg130_boot_context,pool_id),
        offsetof(struct pg130_boot_context,public_key),offsetof(struct pg130_boot_context,digest)
    };
    for(size_t i=0;i<sizeof offsets/sizeof offsets[0];i++){
        struct pg130_boot_context bad=receipt;
        ((uint8_t *)&bad)[offsets[i]]^=1;
        if(pg130_context_match(&pool_workspace,&control,disk.sectors,&bad))return false;
    }
    struct pv64_volume v={0};
    struct pg130_boot_context stale=receipt;stale.fs_sequence^=1;
    if(pg130_mount_data(&pool_workspace,&control,disk.sectors,&stale,7,&v)||v.attached||
       !pg130_mount_data(&pool_workspace,&control,disk.sectors,&receipt,7,&v))return false;
    uint64_t gen=v.generation;struct po64_service *fs=&v.objects;
    struct po64_snapshot snap;struct po64_row row,rows[2];
    struct sd64_key system=key(2,"Generation.supdate"),denied=key(2,"forbidden");
    struct sd64_key file=key(3,"scope-130.txt");size_t count=0;uint64_t token=0,seen=0;
    ok=po64_snapshot(fs,&snap)==PO64_OK&&fs->namespace_root==3&&
       po64_children(fs,snap,1,0,rows,2,&count)==PO64_DENIED&&
       po64_children(fs,snap,2,0,rows,2,&count)==PO64_DENIED&&
       po64_grant(fs,7,&system,receipt.object,receipt.revision,&token)==PO64_DENIED&&
       po64_grant_access(fs,7,&system,receipt.object,receipt.revision,PO64_WRITE,&token)==PO64_DENIED&&
       po64_create_empty(fs,snap,&denied,0)==PO64_DENIED&&
       po64_children(fs,snap,3,0,rows,2,&count)==PO64_OK&&count;
    if(ok&&mode==1)ok=po64_create_file(fs,snap,&file,513,sentinel_source,NULL,&row)==PO64_OK&&
                      po64_snapshot(fs,&snap)==PO64_OK;
    if(ok&&mode)ok=child(fs,snap,3,"scope-130.txt",&row)==PO64_OK&&row.bytes==513&&row.revision==1&&
                   po64_grant(fs,7,&file,row.entry.target,row.revision,&token)==PO64_OK&&
                   po64_read(fs,7,token,sentinel_sink,&seen)==PO64_OK&&seen==513&&
                   po64_revoke(fs,7,token)==PO64_OK;
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&pool_workspace.block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(mode==1&&pg130_context_match(&pool_workspace,&control,disk.sectors,&receipt))return false;
    printf("POOL CONTEXT PASS mode=%u build=%llu denied=18 fields + system namespace\n",
           mode,(unsigned long long)receipt.build);
    return true;
}
enum { POOL_CHECK_DOCUMENT = 12, POOL_ABSENT_DOCUMENT = 13 };

/* Offline fixture for the actual same-pool source path. No second
 * mount during installation and no external file reads by the updater. */
static bool pool_user_package(struct image disk,const char *pub,const char *package,unsigned mode,const char *filename,uint64_t profile){
    uint8_t public_key[32],extra;int fd=open(pub,O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    bool ok=read(fd,public_key,sizeof public_key)==(ssize_t)sizeof public_key&&read(fd,&extra,1)==0;
    if(close(fd))ok=false;
    const struct iu_io io={&disk,read_sector,write_sector,flush};
    struct pc130_control control;
    if(!ok||!pc130_open(&control,&io,disk.sectors,false)||!control.hold.writable||
       control.hold.state.phase!=UR130_FREE||!host_scratch(&control.geometry))return false;
    const struct installed_part *part=&control.layout.part[IP130_POOL];
    struct image image={disk.fd,part->first,part->sectors};
    bool write=mode==0||mode==3||mode==9||mode==10;
    const struct bs_backend be={&image,1,image.sectors,write,false,read_sector,
                                 write?write_sector:NULL,write?flush:NULL};
    uint64_t gen=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    ok=pv64_mount(&v,&block,gen,1,&control.geometry,write,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,
                  write?HOST_PREVIOUS:NULL,HOST_RUN_CAP)==PO64_OK;
    uint64_t folder=0;
    if(ok&&profile){
        uint64_t users=0,parent=0;struct po64_snapshot snap;
        ok=check_entry(&v.objects,3,"Users",NULL,false,&users)&&
           po64_snapshot(&v.objects,&snap)==PO64_OK&&
           po132_directory_parent(&v.objects,snap,profile,&parent)==PO64_OK&&parent==users;
        if(ok){if(mode==7||mode==8||mode==9)folder=profile;
            else {
                bool documents = mode == 4 || mode == POOL_CHECK_DOCUMENT ||
                                 mode == POOL_ABSENT_DOCUMENT;
                ok = check_entry(&v.objects, profile,
                    documents ? "Документы" : "Загрузки", NULL, false, &folder);
            }
        }
    }else if(ok)ok=check_entry(&v.objects,3,"Обновления",NULL,false,&folder);
    if(ok&&(mode==0||mode==9))ok=import_file(&v.objects,folder,filename,package);
    if(ok&&mode==7)ok=profile&&export_entry(&v.objects,folder,filename,package);
    if(ok&&mode==8)ok=profile&&check_entry(&v.objects,folder,filename,NULL,true,NULL);
    if(ok&&mode==3){
        struct po64_snapshot snap;struct po64_row row;uint64_t token=0;
        int source_fd=open(package,O_RDONLY|O_CLOEXEC);
        struct stat sb;
        ok=source_fd>=0&&!fstat(source_fd,&sb)&&S_ISREG(sb.st_mode)&&sb.st_size>0&&
           po64_snapshot(&v.objects,&snap)==PO64_OK&&child(&v.objects,snap,folder,filename,&row)==PO64_OK&&
           row.entry.kind==SD64_FILE&&row.bytes==(uint64_t)sb.st_size;
        if(ok){
            struct source src={source_fd,(uint64_t)sb.st_size};
            ok=po64_grant_access(&v.objects,1,&row.entry.key,row.entry.target,row.revision,PO64_WRITE,&token)==PO64_OK&&
               po64_write(&v.objects,1,token,src.size,file_source,&src)==PO64_OK;
        }
        if(source_fd>=0&&close(source_fd))ok=false;
    }
    if(ok&&(mode==2||mode==3))ok=check_entry(&v.objects,folder,filename,package,false,NULL);
    if(ok&&(mode==5||mode==6)){
        /* Read-only verification of the exact protected package, never install. */
        uint64_t system=0,catalog=0,owner=0;char account[34];
        if(strlen(filename)!=102||filename[33]!='/')ok=false;
        if(ok){memcpy(account,filename,33);account[33]=0;
            ok=check_entry(&v.objects,1,"System",NULL,false,&system)&&
               check_entry(&v.objects,system,"InstalledApps.v1",NULL,false,&catalog)&&
               check_entry(&v.objects,catalog,account,NULL,false,&owner)&&
               check_entry(&v.objects,owner,filename+34,package,mode==6,NULL);}
    }
    /* Disposable offline acceptance fixture: exact installed flat identity,
     * lifetime row/revision and one fixed portable test file. Never used
     * by production or to seed the receiving installation. */
    if(ok&&(mode==10||mode==11)){
        uint64_t system=0,catalog=0,owner=0,state_root=0,state_owner=0,state=0,area=0;
        char account[34],name[69],identity[34];struct po64_snapshot snap;struct po64_row row;
        const char *leaf=NULL,*area_name=NULL;
        if(strlen(filename)<104||filename[33]!='/'||filename[102]!='/')ok=false;
        if(ok){
            memcpy(account,filename,33);account[33]=0;
            memcpy(name,filename+34,68);name[68]=0;
            const char *suffix=filename+103;
            if(!strcmp(suffix,"settings/prefs")){area_name="settings";leaf="prefs";}
            else if(!strcmp(suffix,"data/active")){area_name="data";leaf="active";}
            else if(!strcmp(suffix,"data/unselected")){area_name="data";leaf="unselected";}
            else ok=false;
        }
        if(ok)ok=check_entry(&v.objects,1,"System",NULL,false,&system)&&
           check_entry(&v.objects,system,"InstalledApps.v1",NULL,false,&catalog)&&
           check_entry(&v.objects,catalog,account,NULL,false,&owner)&&
           po64_snapshot(&v.objects,&snap)==PO64_OK&&child(&v.objects,snap,owner,name,&row)==PO64_OK&&row.entry.kind==SD64_FILE;
        if(ok){
            snprintf(identity,sizeof identity,"%016llx-%016llx",(unsigned long long)row.entry.target,(unsigned long long)row.revision);
            ok=check_entry(&v.objects,system,"PortableState.v1",NULL,false,&state_root)||(mode==10&&create_folder(&v.objects,system,"PortableState.v1",&state_root));
        }
        if(ok)ok=check_entry(&v.objects,state_root,account,NULL,false,&state_owner)||(mode==10&&create_folder(&v.objects,state_root,account,&state_owner));
        if(ok)ok=check_entry(&v.objects,state_owner,identity,NULL,false,&state)||(mode==10&&create_folder(&v.objects,state_owner,identity,&state));
        if(ok)ok=check_entry(&v.objects,state,area_name,NULL,false,&area)||(mode==10&&create_folder(&v.objects,state,area_name,&area));
        if(ok)ok=mode==10?import_file(&v.objects,area,leaf,package):check_entry(&v.objects,area,leaf,package,!strcmp(package,"-"),NULL);
    }
    /* Single-file assertions must not require a second copy in the
     * profile root. Keep the existing Deep Drop two-copy assertion. */
    if (ok && mode == POOL_CHECK_DOCUMENT)
        ok = profile && check_entry(&v.objects, folder, filename, package, false, NULL);
    if (ok && mode == POOL_ABSENT_DOCUMENT)
        ok = profile && check_entry(&v.objects, folder, filename, NULL, true, NULL);
    if(ok&&mode==4){uint64_t a=0,b=0;
        ok=profile&&check_entry(&v.objects,folder,filename,package,false,&a)&&
           check_entry(&v.objects,profile,filename,package,false,&b)&&a&&b&&a!=b;
    }
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(mode!=1)return true;
    struct sd64_key k=key(folder,filename);
    struct pg130_approval approved;
    if(!(profile?pg132_preview_profile(&pool_workspace,&control,public_key,profile,&k,&approved):
        pg130_preview_data(&pool_workspace,&control,public_key,&k,&approved)))return false;
    if(approved.profile!=profile)return false;
    if(profile){
        struct pg130_approval denied;
        if(pg130_preview_data(&pool_workspace,&control,public_key,&k,&denied)||
           pg132_preview_profile(&pool_workspace,&control,public_key,3,&k,&denied)||
           pg132_preview_profile(&pool_workspace,&control,public_key,folder,&k,&denied))return false;
    }
    struct pg130_report report;
    struct pg130_approval wrong=approved;
    if(profile){wrong.profile=0;
        if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
        wrong=approved;wrong.profile=3;
        if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
        wrong=approved;
    }
    wrong.source.revision^=1;
    if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
    wrong=approved;wrong.sequence^=1;
    if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
    wrong=approved;wrong.candidate.digest[0]^=1;
    if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
    wrong=approved;wrong.pool_id[0]^=1;
    if(pg130_install_data(&pool_workspace,&control,public_key,&wrong,&report,NULL,NULL))return false;
    const struct sd64_key forbidden=key(2,"Generation.supdate");
    if(pg130_preview_data(&pool_workspace,&control,public_key,&forbidden,&wrong))return false;
    if(!pg130_install_data(&pool_workspace,&control,public_key,&approved,&report,NULL,NULL)||
       report.new_build!=approved.candidate.build)return false;
    if(pg130_install_data(&pool_workspace,&control,public_key,&approved,&report,NULL,NULL))return false;
    printf("POOL USER SOURCE PASS previous-only=%llu before-free=%llu after-free=%llu retired=%llu\n",
           (unsigned long long)report.retired_previous_only,(unsigned long long)report.free_before,
           (unsigned long long)report.free_after,(unsigned long long)report.retired_sectors);
    return true;
}
/* Private fresh-image installer only. No writable unrestricted mount of
 * an existing signed generation or pending update is admitted here. */
static bool initial_preferences(struct image disk,bool create,char **args){
    struct sp132_preferences wanted={0},actual;
    wanted.language=!strcmp(args[0],"en")?SP132_EN:!strcmp(args[0],"ru")?SP132_RU:0;
    wanted.keyboard=!strcmp(args[1],"en")?SP132_EN:!strcmp(args[1],"ru")?SP132_RU:0;
    if(strlen(args[2])!=2)return false;
    wanted.region[0]=(uint8_t)args[2][0];wanted.region[1]=(uint8_t)args[2][1];
    char *end;errno=0;long offset=strtol(args[3],&end,10);
    if(errno||end==args[3]||*end||offset< -720||offset>840)return false;
    wanted.utc_offset_minutes=(int16_t)offset;
    if(!sp132_valid(&wanted))return false;
    struct installed_pool_disk pool;struct pv64_geometry g;bool redundant=false;
    if(!installed_pool_open(read_sector,&disk,disk.sectors,&pool)||!pool.redundant||
       !installed_volume_open(read_sector,&disk,&pool.part[IP130_POOL],&g,&redundant)||!redundant)return false;
    if(!host_scratch(&g))return false;
    if(create){
        uint8_t sector[512];const struct installed_part *control=&pool.part[IP130_CONTROL];
        for(uint64_t i=0;i<control->sectors;i++){
            if(!read_sector(&disk,control->first+i,sector))return false;
            for(size_t j=0;j<sizeof sector;j++)if(sector[j])return false;
        }
    }
    struct image image={disk.fd,pool.part[IP130_POOL].first,pool.part[IP130_POOL].sectors};
    struct bs_backend be={&image,1,image.sectors,create,false,read_sector,create?write_sector:NULL,create?flush:NULL};
    uint64_t generation=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&generation)!=BS_OK)return false;
    bool ok=pv64_mount(&v,&block,generation,1,&g,create,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,create?HOST_PREVIOUS:NULL,HOST_RUN_CAP)==PO64_OK;
    struct sp132_receipt receipt;
    if(ok&&create){
        struct po64_snapshot snap;struct po64_row system,entry;struct sd64_key k=key(1,"System");
        ok=po64_snapshot(&v.objects,&snap)==PO64_OK&&po159_lookup(&v.objects,snap,&k,&system)==PO64_OK&&
           system.entry.kind==SD64_DIRECTORY&&po64_child_at(&v.objects,snap,system.entry.target,0,&entry)==PO64_END&&
           sp132_read(&v.objects,&actual,&receipt)==PO64_END&&sp132_commit(&v.objects,receipt,&wanted)==PO64_OK;
    }
    if(ok)ok=sp132_read(&v.objects,&actual,&receipt)==PO64_OK&&actual.language==wanted.language&&
       actual.keyboard==wanted.keyboard&&actual.region[0]==wanted.region[0]&&actual.region[1]==wanted.region[1]&&
       actual.utc_offset_minutes==wanted.utc_offset_minutes;
    bool closed=pv64_close(&v)==PO64_OK;bool detached=bs_detach(&block,generation)==BS_OK;
    if(ok&&closed&&detached)printf("POOL SYSTEM PREFERENCES %s verified\n",create?"created":"cold");
    return ok&&closed&&detached;
}
int main(int argc,char **argv){
    bool prefs_create=argc==7&&!strcmp(argv[1],"provision-pool-preferences");
    bool prefs_verify=argc==7&&!strcmp(argv[1],"verify-pool-preferences");
    bool empty_format=argc>=3&&argc<=4&&!strcmp(argv[1],"provision-empty");
    bool empty_verify=argc>=3&&argc<=4&&!strcmp(argv[1],"verify-empty");
    bool format=empty_format||(argc>=4&&argc<=5&&!strcmp(argv[1],"provision"));
    bool verify=empty_verify||(argc>=3&&argc<=5&&!strcmp(argv[1],"verify"));
    bool check=argc==6&&!strcmp(argv[1],"check"),absent=argc==5&&!strcmp(argv[1],"absent");
    bool bad_update=argc==4&&!strcmp(argv[1],"put-update-bad");
    bool full_update=argc==4&&!strcmp(argv[1],"put-update-full");
    bool put_update=argc==4&&(!strcmp(argv[1],"put-update")||bad_update||full_update);
    bool empty_pool=argc==3&&(!strcmp(argv[1],"provision-pool-empty-user")||!strcmp(argv[1],"verify-pool-empty-user"));
    bool pool_format=argc==3&&(!strcmp(argv[1],"provision-pool-fixture")||!strcmp(argv[1],"provision-pool-empty-user"));
    bool pool_verify=argc==3&&(!strcmp(argv[1],"verify-pool-fixture")||!strcmp(argv[1],"verify-pool-empty-user"));
    bool pool_seed=argc==5&&!strcmp(argv[1],"seed-pool-signed");
    bool pool_signed_verify=argc==5&&!strcmp(argv[1],"verify-pool-signed");
    bool pool_interrupt=argc==6&&!strcmp(argv[1],"interrupt-pool-signed");
    bool pool_update=(argc==5&&!strcmp(argv[1],"update-pool-signed"))||pool_interrupt;
    bool pool_recovery=argc==4&&!strcmp(argv[1],"recover-pool-signed");
    bool pool_context=argc==4&&(!strcmp(argv[1],"check-pool-context")||
        !strcmp(argv[1],"write-pool-context")||!strcmp(argv[1],"verify-pool-context-file"));
    bool catalog_absent=argc==7&&!strcmp(argv[1],"absent-pool-installed-app");
    bool catalog_check=catalog_absent||(argc==7&&!strcmp(argv[1],"check-pool-installed-app"));
    bool protected_put=argc==7&&!strcmp(argv[1],"put-pool-protected-space-fixture");
    bool protected_check=argc==7&&!strcmp(argv[1],"check-pool-protected-space-fixture");
    bool profile_copy=argc==7&&!strcmp(argv[1],"check-pool-profile-copy");
    bool document_check=argc==7&&!strcmp(argv[1],"check-pool-profile-document");
    bool document_absent=argc==7&&!strcmp(argv[1],"absent-pool-profile-document");
    bool profile_extract=argc==7&&!strcmp(argv[1],"extract-pool-profile-root-file");
    bool profile_absent=argc==7&&!strcmp(argv[1],"absent-pool-profile-root-file");
    /* Offline fixture import/verification, never an installed runtime path. */
    bool root_fixture=argc==7&&!strcmp(argv[1],"put-pool-profile-root-fixture");
    bool profile_fixture=root_fixture||(argc==7&&(!strcmp(argv[1],"put-pool-profile-fixture")||!strcmp(argv[1],"check-pool-profile-fixture")));
    bool pool_bad=(argc==5||argc==6)&&(!strcmp(argv[1],"put-pool-bad-package")||!strcmp(argv[1],"verify-pool-bad-package"));
    bool pool_user=pool_bad||((argc==5||argc==6)&&(!strcmp(argv[1],"put-pool-user-package")||
        !strcmp(argv[1],"verify-pool-user-package")||!strcmp(argv[1],"rewrite-pool-user-package")))||
        ((argc==4||argc==5)&&!strcmp(argv[1],"install-pool-user-package"));
    bool shared_check=argc==5&&!strcmp(argv[1],"check-shared-file");
    bool shared=shared_check||(argc==3&&(!strcmp(argv[1],"provision-shared-data")||!strcmp(argv[1],"verify-shared-empty")||!strcmp(argv[1],"verify-shared-data")));
    if(pool_interrupt){
        const char *cuts[]={"held","data","staged","committed","accepted","checkpoint","released"};
        bool known=false;for(size_t i=0;i<sizeof cuts/sizeof cuts[0];i++)if(!strcmp(argv[5],cuts[i]))known=true;
        if(!known)return 2;
    }
    if(!format&&!verify&&!check&&!absent&&!put_update&&!pool_format&&!pool_verify&&!pool_seed&&!pool_signed_verify&&!pool_update&&!pool_recovery&&!pool_context&&!pool_user&&!prefs_create&&!prefs_verify&&!shared&&!profile_copy&&!profile_fixture&&!catalog_check&&!profile_extract&&!profile_absent&&!protected_put&&!protected_check&&!document_check&&!document_absent)return 2;
    /* Installer passes an inherited fd for its private unpublished regular file. */
    char *end=NULL;errno=0;
    long fd=strtol(argv[2],&end,10);
    struct stat st;
    if(errno||*end||fd<0||fd>INT32_MAX||fstat((int)fd,&st)||!S_ISREG(st.st_mode)||
       st.st_size<=0||st.st_size%512)return 2;
    struct image disk={(int)fd,0,(uint64_t)st.st_size/512};
    if(shared){
        struct installed_shared_disk data;
        if(!installed_shared_open(read_sector,&disk,disk.sectors,&data))return 1;
        struct query q={0};if(shared_check)q=(struct query){"",argv[3],argv[4],false};
        return visit(disk,&data.part,SHARED_DATA_ROLE,!strcmp(argv[1],"provision-shared-data"),
                     !strcmp(argv[1],"verify-shared-empty"),NULL,NULL,shared_check?&q:NULL)?0:1;
    }
    if(prefs_create||prefs_verify)return initial_preferences(disk,prefs_create,argv+3)?0:1;
    if(profile_copy||profile_fixture||catalog_check||profile_extract||profile_absent||protected_put||protected_check||document_check||document_absent){
        char *end=NULL;errno=0;uint64_t profile=strtoull(argv[5],&end,10);
        if(errno||!profile||*end||*argv[5]<'0'||*argv[5]>'9')return 2;
        unsigned mode;
        if (document_check || document_absent)
            mode = document_check ? POOL_CHECK_DOCUMENT : POOL_ABSENT_DOCUMENT;
        else
            mode=protected_put?10u:protected_check?11u:root_fixture?9u:profile_extract?7u:profile_absent?8u:catalog_absent?6u:catalog_check?5u:profile_copy?4u:!strcmp(argv[1],"put-pool-profile-fixture")?0u:2u;
        return pool_user_package(disk,argv[3],argv[4],mode,argv[6],profile)?0:1;
    }
    if(pool_user){
        bool install=!strcmp(argv[1],"install-pool-user-package");
        uint64_t profile=0;
        if(argc==(install?5:6)){
            const char *arg=argv[install?4:5];errno=0;end=NULL;
            if(*arg<'0'||*arg>'9')return 2;
            profile=strtoull(arg,&end,10);
            if(errno||!profile||*end)return 2;
        }
        return pool_user_package(disk,argv[3],install?NULL:argv[4],
        (!strcmp(argv[1],"put-pool-user-package")||!strcmp(argv[1],"put-pool-bad-package"))?0u:
        !strcmp(argv[1],"install-pool-user-package")?1u:!strcmp(argv[1],"rewrite-pool-user-package")?3u:2u,
        pool_bad?"Bad.supdate":"User.supdate",profile)?0:1;
    }
    if(pool_context)return pool_context_test(disk,argv[3],
        !strcmp(argv[1],"write-pool-context")?1u:!strcmp(argv[1],"verify-pool-context-file")?2u:0u)?0:1;
    if(pool_seed||pool_signed_verify||pool_update||pool_recovery)
        return pool_signed(disk,argv[3],pool_recovery?NULL:argv[4],pool_seed,pool_update,pool_interrupt?argv[5]:NULL)?0:1;
    if(pool_format||pool_verify){
        struct installed_pool_disk p;
        if(!installed_pool_open(read_sector,&disk,disk.sectors,&p)||(pool_format&&!p.redundant))return 1;
        return visit(disk,&p.part[IP130_POOL],empty_pool?POOL_EMPTY_ROLE:POOL_FIXTURE_ROLE,
                     pool_format,pool_verify,NULL,NULL,NULL)?0:1;
    }
    struct installed_disk layout;
    if(!installed_disk_open(read_sector,&disk,disk.sectors,&layout)||(format&&!layout.redundant))return 1;
    /* Offline image test/maintenance helper: one exact data path only.
     * Never opens a system slot writable. */
    if(put_update){
        struct pv64_geometry g;bool redundant=false;
        const struct installed_part *part=&layout.part[INST_DATA];
        if(!layout.redundant||!installed_volume_open(read_sector,&disk,part,&g,&redundant)||!redundant)return 1;
        if(!host_scratch(&g))return 1;
        struct image image={disk.fd,part->first,part->sectors};
        struct bs_backend be={&image,1,image.sectors,true,false,read_sector,write_sector,flush};
        uint64_t generation=0,parent=0;struct pv64_volume v={0};
        if(bs_attach(&block,&be,&generation)!=BS_OK)return 1;
        bool ok=pv64_mount(&v,&block,generation,1,&g,true,&work,HOST_NODES,HOST_NODE_CAP,HOST_RUNS,HOST_PREVIOUS,HOST_RUN_CAP)==PO64_OK&&
                check_entry(&v.objects,1,"Обновления",NULL,false,&parent)&&
                import_file(&v.objects,parent,full_update?"Full.supdate":
                            bad_update?"Bad.supdate":"Update.supdate",argv[3]);
        bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,generation)==BS_OK;
        return ok&&retired?0:1;
    }
    struct query lookup={0};
    if(check||absent)lookup=(struct query){argv[3],argv[4],check?argv[5]:NULL,absent};
    bool empty=empty_format||empty_verify;
    const char *efi=!empty&&(format||verify)&&argc>=4?argv[3]:NULL;
    const char *tea=empty?(argc==4?argv[3]:NULL):((format||verify)&&argc==5?argv[4]:NULL);
    for(unsigned role=INST_SYSTEM_A;role<=INST_DATA;++role)
        if(!visit(disk,&layout.part[role],role,format,empty_verify||(verify&&efi),efi,tea,(check||absent)?&lookup:NULL))return 1;
    return 0;
}
