#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <styleos/installed_disk.h>
#include <styleos/pool_control_130.h>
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
static struct dc64_node nodes[256];
static struct sfs64_run runs[256],previous[256];
static struct bs_service block;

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
             pp64_provision_ids(&block,&layout,&work.pair,nodes,256,runs,256,&pair)==PP64_OK;
    bool retired=bs_revoke_owner(&block,1)==BS_OK&&bs_detach(&block,generation)==BS_OK;
    return ok&&retired;
}
static const char *const folders[]={"Загрузки","Документы","Проекты","Музыка","Изображения","Видео"};
enum { POOL_FIXTURE_ROLE=INST_ROLES };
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
static bool pool_tree(struct po64_service *fs,bool format){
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
    if(system!=2||data!=3||profile<=data||!pool_sentinel(fs,profile,format))return false;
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
    if(!installed_volume_open(read_sector,&disk,part,&g,&redundant)||(format&&!redundant))return false;
    struct image image={disk.fd,part->first,part->sectors};
    if(format&&!provision(&image,&g))return false;
    const struct bs_backend be={&image,1,image.sectors,format,false,read_sector,
                                format?write_sector:NULL,format?flush:NULL};
    uint64_t generation=0;
    if(bs_attach(&block,&be,&generation)!=BS_OK)return false;
    struct pv64_volume v={0};
    bool ok=pv64_mount(&v,&block,generation,1,&g,format,&work,nodes,256,runs,format?previous:NULL,256)==PO64_OK&&
            v.objects.pair.id_floor;
    if(ok&&role==POOL_FIXTURE_ROLE)ok=pool_tree(&v.objects,format);
    else if(ok&&format)ok=populate(&v.objects,role,efi,tea);
    else if(ok&&verify_layout)ok=verify_install(&v.objects,role,efi,tea);
    if(ok&&query&&role==INST_DATA){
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
struct pool_pump {struct po64_service *fs;uint64_t token;};
static bool pump(void *ctx,im_sink sink,void *arg){
    struct pool_pump *p=ctx;
    return po64_read(p->fs,1,p->token,sink,arg)==PO64_OK;
}
static bool pool_signed_file(struct image disk,const struct installed_pool_disk *p,
                             const uint8_t public_key[32],struct source *src,
                             const struct im_manifest *expected,bool seed){
    const struct installed_part *part=&p->part[IP130_POOL];
    struct pv64_geometry g;bool redundant=false;
    if(!installed_volume_open(read_sector,&disk,part,&g,&redundant)||
       (seed&&(!p->redundant||!redundant)))return false;
    struct image image={disk.fd,part->first,part->sectors};
    const struct bs_backend be={&image,1,image.sectors,seed,false,read_sector,
                                 seed?write_sector:NULL,seed?flush:NULL};
    uint64_t gen=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(&v,&block,gen,1,&g,seed,&work,nodes,256,runs,seed?previous:NULL,256)==PO64_OK;
    struct po64_service *fs=&v.objects;
    struct po64_snapshot snap;struct po64_row row;
    struct sd64_key k=key(2,"Generation.supdate");
    if(ok)ok=pool_tree(fs,false)&&po64_snapshot(fs,&snap)==PO64_OK;
    if(ok&&seed){
        ok=child(fs,snap,2,"Generation.supdate",&row)==PO64_END&&
           po64_create_file(fs,snap,&k,src->size,file_source,src,&row)==PO64_OK&&
           po64_snapshot(fs,&snap)==PO64_OK;
    }
    if(ok)ok=child(fs,snap,2,"Generation.supdate",&row)==PO64_OK&&
             row.entry.kind==SD64_FILE&&row.bytes==src->size;
    uint64_t token=0;struct im_manifest actual;
    if(ok)ok=po64_grant(fs,1,&k,row.entry.target,row.revision,&token)==PO64_OK;
    if(ok){
        struct pool_pump q={fs,token};
        ok=im_verify_stream(pump,&q,row.bytes,row.bytes,public_key,&actual)==IM_OK&&
           actual.build==expected->build&&actual.bytes==expected->bytes&&
           !memcmp(actual.digest,expected->digest,sizeof actual.digest)&&
           po64_read(fs,1,token,file_equal,src)==PO64_OK;
        if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    }
    if(ok)printf("POOL SIGNED build=%llu object=%llu revision=%llu bytes=%llu\n",
                 (unsigned long long)actual.build,(unsigned long long)row.entry.target,
                 (unsigned long long)row.revision,(unsigned long long)row.bytes);
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    return ok&&retired;
}
/* Exclusive offline updater prototype. No simultaneous user mounts.
 * The journal's old_root/new_root identify signed builds in this profile;
 * epoch is the selected paired filesystem sequence. No separate A/B file.
 * Any failure after HELD stops, leaves durable evidence for cold recovery. */
static bool staged_pump(void *ctx,im_sink sink,void *arg){
    return pp130_read_staged(ctx,sink,arg)==PP64_OK;
}
static bool same_manifest(const struct im_manifest *a,const struct im_manifest *b){
    return a->build==b->build&&a->bytes==b->bytes&&!memcmp(a->digest,b->digest,sizeof a->digest);
}
/* Fault injection in this host helper only: stop the process after a
 * completed durable boundary. Not a simulated torn sector or power cut. */
static void pool_cut(const char *requested,const char *boundary){
    if(requested&&!strcmp(requested,boundary)){
        printf("POOL INTERRUPTED %s\n",boundary);fflush(stdout);_exit(77);
    }
}
static bool pool_replace(struct image disk,struct pc130_control *c,const uint8_t public_key[32],
                         struct source *src,const struct im_manifest *wanted,const char *cut){
    if(!c->writable||!c->hold.writable||c->hold.state.phase!=UR130_FREE)return false;
    const struct installed_part *part=&c->layout.part[IP130_POOL];
    struct image image={disk.fd,part->first,part->sectors};
    const struct bs_backend be={&image,1,image.sectors,true,false,read_sector,write_sector,flush};
    uint64_t gen=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(&v,&block,gen,1,&c->geometry,true,&work,nodes,256,runs,previous,256)==PO64_OK;
    struct po64_service *fs=&v.objects;
    struct po64_snapshot snap;struct po64_row row;
    struct sd64_key k=key(2,"Generation.supdate");
    uint64_t token=0;struct im_manifest old;
    struct sfs64_space before={0},after={0};
    if(ok)ok=pool_tree(fs,false)&&po64_snapshot(fs,&snap)==PO64_OK&&
             child(fs,snap,2,"Generation.supdate",&row)==PO64_OK&&row.entry.kind==SD64_FILE&&
             po64_grant(fs,1,&k,row.entry.target,row.revision,&token)==PO64_OK;
    if(ok){
        struct pool_pump p={fs,token};
        ok=im_verify_stream(pump,&p,row.bytes,row.bytes,public_key,&old)==IM_OK;
        if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    }
    if(ok)ok=wanted->build>old.build&&snap.sequence<=UINT64_MAX-2&&
             c->hold.state.transaction!=UINT64_MAX&&po116_space(fs,snap,NULL,&before)==PO64_OK;
    size_t nc=0,np=0;
    if(ok)ok=pp130_inventory(&block,&v.layout,&work.pair,nodes,256,runs,previous,256,
                             snap.sequence,&nc,&np)==PP64_OK;
    uint64_t txn=c->hold.state.transaction+1;
    if(ok)ok=ur130_hold(&c->hold,txn,snap.sequence,old.build,wanted->build,
                        (struct sfs64_inventory){runs,nc},(struct sfs64_inventory){previous,np},
                        (struct sfs64_update_budget){.generation_bytes=src->size});
    if(ok){
        printf("POOL HELD txn=%llu runs=%u\n",(unsigned long long)txn,c->hold.state.count);
        pool_cut(cut,"held");
    }
    struct pp98_writer writer={0};struct pp64_pair committed;
    /* Reuse the deterministic allocator under exclusive ownership. A
     * reserved writer must match EVERY run before the first data write.
     * Ordinary writers are fenced; only this trusted exclusive path
     * may consume the held sectors. No application mount exists here. */
    if(ok)ok=pp98_begin(&writer,&block,&v.layout,&work,nodes,256,runs,previous,256,
                         snap.sequence,&k,row.entry.target,row.revision,src->size)==PP64_OK&&
             writer.run_count==c->hold.state.count;
    for(size_t i=0;ok&&i<writer.run_count;i++)
        ok=work.plan[i].first==c->hold.state.runs[i].first&&work.plan[i].sectors==c->hold.state.runs[i].sectors;
    bool done=false;
    while(ok&&!done){
        ok=pp98_step(&writer,file_source,src,&done)==PP64_OK;
        if(ok)pool_cut(cut,"data");
    }
    struct im_manifest staged;
    if(ok)ok=im_verify_stream(staged_pump,&writer,src->size,src->size,public_key,&staged)==IM_OK&&
             same_manifest(&staged,wanted);
    if(ok){puts("POOL STAGED AUTHENTICATED");pool_cut(cut,"staged");}
    if(ok)ok=pp98_commit(&writer,&committed)==PP64_OK&&committed.sequence==snap.sequence+1;
    if(ok)pool_cut(cut,"committed");
    if(writer.active)(void)pp98_cancel(&writer);
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(!pool_signed_file(disk,&c->layout,public_key,src,wanted,false))return false;
    if(!ur130_resolve(&c->hold,txn,committed.sequence,wanted->build,true))return false;
    pool_cut(cut,"accepted");
    /* Cold re-admit the committed revision and republish the identical
     * inode maps. The retained inventory now references the new file,
     * not the obsolete one. No payload writes or previous-version API. */
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    ok=pv64_mount(&v,&block,gen,1,&c->geometry,true,&work,nodes,256,runs,previous,256)==PO64_OK;
    struct pp64_pair checkpoint;
    if(ok)ok=v.objects.pair.sequence==committed.sequence&&
              pp130_checkpoint_inode(&block,&v.layout,&work,nodes,256,runs,256,
                                      committed.sequence,&checkpoint)==PP64_OK&&
              checkpoint.sequence==committed.sequence+1;
    retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    if(!ok||!retired||!pool_signed_file(disk,&c->layout,public_key,src,wanted,false))return false;
    pool_cut(cut,"checkpoint");
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    ok=pv64_mount(&v,&block,gen,1,&c->geometry,true,&work,nodes,256,runs,previous,256)==PO64_OK&&
       po64_snapshot(&v.objects,&snap)==PO64_OK&&snap.sequence==checkpoint.sequence&&
       po116_space(&v.objects,snap,NULL,&after)==PO64_OK;
    retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    uint64_t old_sectors=sfs64_sectors(row.bytes),new_sectors=sfs64_sectors(src->size);
    if(!ok||!retired||old_sectors>UINT64_MAX-before.free_sectors||
       new_sectors>before.free_sectors+old_sectors||
       after.free_sectors!=before.free_sectors+old_sectors-new_sectors)return false;
    if(!ur130_release(&c->hold,txn,checkpoint.sequence,wanted->build))return false;
    pool_cut(cut,"released");
    printf("POOL UPDATE PASS old=%llu new=%llu before-free=%llu after-free=%llu retired=%llu\n",
           (unsigned long long)old.build,(unsigned long long)wanted->build,
           (unsigned long long)before.free_sectors,(unsigned long long)after.free_sectors,
           (unsigned long long)old_sectors);
    return true;
}
/* The selected canonical file is the only publication authority here.
 * No external package is needed. Refuse ambiguous sequence, build,
 * map or journal; do not infer success from a damaged receipt. */
static bool recovery_active(struct pv64_volume *v,const uint8_t pub[32],
                            struct po64_row *row,struct im_manifest *manifest,uint64_t *seq){
    struct po64_service *fs=&v->objects;
    struct po64_snapshot snap;uint64_t token=0;
    if(!pool_tree(fs,false)||po64_snapshot(fs,&snap)!=PO64_OK||
       child(fs,snap,2,"Generation.supdate",row)!=PO64_OK||row->entry.kind!=SD64_FILE||
       po64_grant(fs,1,&row->entry.key,row->entry.target,row->revision,&token)!=PO64_OK)return false;
    struct pool_pump p={fs,token};
    bool ok=im_verify_stream(pump,&p,row->bytes,row->bytes,pub,manifest)==IM_OK;
    if(po64_revoke(fs,1,token)!=PO64_OK)ok=false;
    *seq=snap.sequence;return ok;
}
static bool held_map(struct pv64_volume *v,const struct po64_row *row,const struct ur130_state *s){
    size_t n=0;struct sfs64_map map;
    if(ip64_export(&block,v->layout.owner,v->layout.inode,&work.pair.inode.root,
                   row->entry.target,&work.source,&n)!=IP64_OK||
       !sfs64_map_decode(work.source.map,n,v->layout.data_sectors,v->layout.data_start,&map)||
       map.file.id!=row->entry.target||map.file.revision!=row->revision||
       map.file.bytes!=row->bytes||map.count!=s->count)return false;
    uint64_t at=0;
    for(unsigned i=0;i<s->count;i++){
        struct sfs_extent64 e;uint64_t local;size_t take;
        if(!sfs64_map_chunk(&map,at,1,&e,&local,&take)||local||take!=1||
           e.first!=s->runs[i].first||sfs64_sectors(e.bytes)!=s->runs[i].sectors||
           e.bytes>row->bytes-at)return false;
        at+=e.bytes;
    }
    return at==row->bytes;
}
static bool unused_hold(struct pv64_volume *v,uint64_t seq,const struct ur130_state *s){
    size_t nc=0,np=0;struct sfs64_space a,b;uint64_t total=0;
    if(pp130_inventory(&block,&v->layout,&work.pair,nodes,256,runs,previous,256,seq,&nc,&np)!=PP64_OK)return false;
    struct sfs64_inventory x={runs,nc},y={previous,np},h={s->runs,s->count};
    for(unsigned i=0;i<s->count;i++){
        if(s->runs[i].sectors>UINT64_MAX-total)return false;
        total+=s->runs[i].sectors;
    }
    return sfs64_space_query(v->layout.data_sectors,v->layout.data_start,x,y,&a)==SFS64_ALLOC_OK&&
           sfs64_space_fenced(v->layout.data_sectors,v->layout.data_start,x,y,h,&b)==SFS64_ALLOC_OK&&
           a.free_sectors>=b.free_sectors&&a.free_sectors-b.free_sectors==total;
}
static bool identical_inventories(struct pv64_volume *v,uint64_t seq){
    size_t nc=0,np=0;
    if(pp130_inventory(&block,&v->layout,&work.pair,nodes,256,runs,previous,256,seq,&nc,&np)!=PP64_OK||nc!=np)return false;
    for(size_t i=0;i<nc;i++)
        if(runs[i].first!=previous[i].first||runs[i].sectors!=previous[i].sectors)return false;
    return true;
}
static bool pool_recover(struct image disk,struct pc130_control *c,const uint8_t pub[32]){
    if(!c->writable||!c->hold.writable)return false;
    const struct installed_part *part=&c->layout.part[IP130_POOL];
    struct image image={disk.fd,part->first,part->sectors};
    const struct bs_backend be={&image,1,image.sectors,true,false,read_sector,write_sector,flush};
    uint64_t gen=0;struct pv64_volume v={0};
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    bool ok=pv64_mount(&v,&block,gen,1,&c->geometry,true,&work,nodes,256,runs,previous,256)==PO64_OK;
    struct po64_row row;struct im_manifest m;uint64_t seq=0;
    if(ok)ok=recovery_active(&v,pub,&row,&m,&seq);
    struct ur130_state s=c->hold.state;
    struct pp64_pair pair;
    if(ok&&s.phase==UR130_HELD){
        if(m.build==s.old_root&&seq==s.epoch){
            /* Clear unpublished roots before proving the hold unused.
             * The selected revision and ID watermark remain unchanged. */
            ok=pp64_prepare(&block,&v.layout,&work.pair,nodes,256,runs,256,&pair)==PP64_OK&&
               pair.sequence==seq&&unused_hold(&v,seq,&s)&&
               ur130_resolve(&c->hold,s.transaction,seq,m.build,false);
        }else if(m.build==s.new_root&&s.epoch!=UINT64_MAX&&seq==s.epoch+1){
            ok=held_map(&v,&row,&s)&&ur130_resolve(&c->hold,s.transaction,seq,m.build,true);
        }else ok=false;
        if(ok)s=c->hold.state;
    }
    if(ok&&s.phase==UR130_ACCEPTED){
        ok=m.build==s.new_root&&s.epoch!=UINT64_MAX&&
           (seq==s.epoch||seq==s.epoch+1)&&held_map(&v,&row,&s);
        if(ok&&seq==s.epoch){
            ok=pp130_checkpoint_inode(&block,&v.layout,&work,nodes,256,runs,256,seq,&pair)==PP64_OK&&pair.sequence==seq+1;
            if(ok)seq=pair.sequence;
        }
    }else if(ok&&s.phase==UR130_ABORTED){
        ok=m.build==s.old_root&&seq==s.epoch&&unused_hold(&v,seq,&s);
    }else if(ok&&s.phase!=UR130_FREE)ok=false;
    bool retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    if(!ok||!retired)return false;
    if(s.phase==UR130_FREE)return true;
    if(bs_attach(&block,&be,&gen)!=BS_OK)return false;
    struct po64_row check;struct im_manifest actual;uint64_t verified=0;
    ok=pv64_mount(&v,&block,gen,1,&c->geometry,true,&work,nodes,256,runs,previous,256)==PO64_OK&&
       recovery_active(&v,pub,&check,&actual,&verified)&&verified==seq&&
       check.entry.target==row.entry.target&&check.revision==row.revision&&same_manifest(&m,&actual);
    if(ok)ok=s.phase==UR130_ACCEPTED?held_map(&v,&check,&s)&&identical_inventories(&v,seq):
                                    unused_hold(&v,seq,&s);
    retired=pv64_close(&v)==PO64_OK&&bs_detach(&block,gen)==BS_OK;
    if(!ok||!retired||!ur130_release(&c->hold,s.transaction,seq,m.build))return false;
    printf("POOL RECOVERED build=%llu phase=%u\n",(unsigned long long)m.build,s.phase);
    return true;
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
        return pc130_open(&control,&recovery_io,disk.sectors,false)&&pool_recover(disk,&control,key_bytes);
    }
    int fd=open(package,O_RDONLY|O_CLOEXEC);if(fd<0)return false;
    struct stat st;ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>=IM_HEADER;
    struct source src={fd,ok?(uint64_t)st.st_size:0};struct im_manifest manifest;
    ok=ok&&im_verify(file_source,&src,src.size,src.size,key_bytes,&manifest)==IM_OK;
    const struct iu_io io={&disk,read_sector,(seed||update)?write_sector:NULL,(seed||update)?flush:NULL};
    struct pc130_control control;
    if(ok&&seed){
        uint8_t blank[512]={0},actual[512];
        for(unsigned i=0;i<2&&ok;i++)
            ok=read_sector(&disk,p.part[IP130_CONTROL].first+i,actual)&&!memcmp(blank,actual,512);
        if(ok)ok=pool_signed_file(disk,&p,key_bytes,&src,&manifest,true)&&
                 pool_signed_file(disk,&p,key_bytes,&src,&manifest,false)&&
                 pc130_open(&control,&io,disk.sectors,true);
    }else if(ok&&update)ok=pc130_open(&control,&io,disk.sectors,false)&&
                           pool_replace(disk,&control,key_bytes,&src,&manifest,cut);
    else if(ok)ok=pc130_open(&control,&io,disk.sectors,false)&&
                   control.hold.state.phase==UR130_FREE&&
                   pool_signed_file(disk,&p,key_bytes,&src,&manifest,false);
    if(ok)printf("POOL CONTROL phase=%u capacity=%llu start=%llu\n",
                 control.hold.state.phase,(unsigned long long)control.hold.geometry.capacity,
                 (unsigned long long)control.hold.geometry.start);
    return close(fd)==0&&ok;
}
int main(int argc,char **argv){
    bool empty_format=argc>=3&&argc<=4&&!strcmp(argv[1],"provision-empty");
    bool empty_verify=argc>=3&&argc<=4&&!strcmp(argv[1],"verify-empty");
    bool format=empty_format||(argc>=4&&argc<=5&&!strcmp(argv[1],"provision"));
    bool verify=empty_verify||(argc>=3&&argc<=5&&!strcmp(argv[1],"verify"));
    bool check=argc==6&&!strcmp(argv[1],"check"),absent=argc==5&&!strcmp(argv[1],"absent");
    bool bad_update=argc==4&&!strcmp(argv[1],"put-update-bad");
    bool full_update=argc==4&&!strcmp(argv[1],"put-update-full");
    bool put_update=argc==4&&(!strcmp(argv[1],"put-update")||bad_update||full_update);
    bool pool_format=argc==3&&!strcmp(argv[1],"provision-pool-fixture");
    bool pool_verify=argc==3&&!strcmp(argv[1],"verify-pool-fixture");
    bool pool_seed=argc==5&&!strcmp(argv[1],"seed-pool-signed");
    bool pool_signed_verify=argc==5&&!strcmp(argv[1],"verify-pool-signed");
    bool pool_interrupt=argc==6&&!strcmp(argv[1],"interrupt-pool-signed");
    bool pool_update=(argc==5&&!strcmp(argv[1],"update-pool-signed"))||pool_interrupt;
    bool pool_recovery=argc==4&&!strcmp(argv[1],"recover-pool-signed");
    if(pool_interrupt){
        const char *cuts[]={"held","data","staged","committed","accepted","checkpoint","released"};
        bool known=false;for(size_t i=0;i<sizeof cuts/sizeof cuts[0];i++)if(!strcmp(argv[5],cuts[i]))known=true;
        if(!known)return 2;
    }
    if(!format&&!verify&&!check&&!absent&&!put_update&&!pool_format&&!pool_verify&&!pool_seed&&!pool_signed_verify&&!pool_update&&!pool_recovery)return 2;
    /* Installer passes an inherited fd for its private unpublished regular file. */
    char *end=NULL;errno=0;
    long fd=strtol(argv[2],&end,10);
    struct stat st;
    if(errno||*end||fd<0||fd>INT32_MAX||fstat((int)fd,&st)||!S_ISREG(st.st_mode)||
       st.st_size<=0||st.st_size%512)return 2;
    struct image disk={(int)fd,0,(uint64_t)st.st_size/512};
    if(pool_seed||pool_signed_verify||pool_update||pool_recovery)
        return pool_signed(disk,argv[3],pool_recovery?NULL:argv[4],pool_seed,pool_update,pool_interrupt?argv[5]:NULL)?0:1;
    if(pool_format||pool_verify){
        struct installed_pool_disk p;
        if(!installed_pool_open(read_sector,&disk,disk.sectors,&p)||(pool_format&&!p.redundant))return 1;
        return visit(disk,&p.part[IP130_POOL],POOL_FIXTURE_ROLE,pool_format,pool_verify,NULL,NULL,NULL)?0:1;
    }
    struct installed_disk layout;
    if(!installed_disk_open(read_sector,&disk,disk.sectors,&layout)||(format&&!layout.redundant))return 1;
    /* Offline image test/maintenance helper: one exact data path only.
     * Never opens a system slot writable. */
    if(put_update){
        struct pv64_geometry g;bool redundant=false;
        const struct installed_part *part=&layout.part[INST_DATA];
        if(!layout.redundant||!installed_volume_open(read_sector,&disk,part,&g,&redundant)||!redundant)return 1;
        struct image image={disk.fd,part->first,part->sectors};
        struct bs_backend be={&image,1,image.sectors,true,false,read_sector,write_sector,flush};
        uint64_t generation=0,parent=0;struct pv64_volume v={0};
        if(bs_attach(&block,&be,&generation)!=BS_OK)return 1;
        bool ok=pv64_mount(&v,&block,generation,1,&g,true,&work,nodes,256,runs,previous,256)==PO64_OK&&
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
