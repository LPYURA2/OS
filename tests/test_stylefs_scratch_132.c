#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <styleos/pool_generation_130.h>

enum { OBJECTS=17000,FILES=160,EXTENTS=225 };
static struct pg130_workspace workspace;
static struct bs_service block;
static struct pv64_volume volume;
static uint64_t disk_sectors,data_sectors;
static bool read_disk(void *ctx,uint64_t at,uint8_t *p){return at<disk_sectors&&pread(*(int*)ctx,p,512,(off_t)(at*512))==512;}
static bool write_disk(void *ctx,uint64_t at,const uint8_t *p){return at<disk_sectors&&pwrite(*(int*)ctx,p,512,(off_t)(at*512))==512;}
static bool flush_disk(void *ctx){return fsync(*(int*)ctx)==0;}
static bool next_node(void *ctx,uint64_t i,struct sd64_record *out){
 (void)ctx;if(i>=OBJECTS)return false;
 *out=(struct sd64_record){.key={.parent=1,.length=6},.target=i+2,.kind=i<FILES?SD64_FILE:SD64_DIRECTORY};
 char label[7];assert(snprintf(label,sizeof label,"n%05u",(unsigned)i)==6);memcpy(out->key.name,label,6);return true;
}
static bool next_map(void *ctx,uint64_t i,uint8_t *out,size_t cap,size_t *len){
 (void)ctx;if(i>=FILES)return false;
 struct sfs64_run rr[EXTENTS];
 for(unsigned j=0;j<EXTENTS;j++)rr[j]=(struct sfs64_run){1+(i*EXTENTS+j)*2,1};
 *len=sfs64_map_length(EXTENTS);
 return *len<=cap&&sfs64_map_encode(out,*len,(struct sfs64_file){.id=i+2,.revision=1,.bytes=EXTENTS*512u},data_sectors,1,rr,EXTENTS);
}
static struct pv64_geometry geometry(uint64_t bytes){
 uint64_t sectors=bytes/512,bank=(sectors+65535)/65536;
 return (struct pv64_geometry){0,sectors,2+16*bank,2+16*bank,1};
}
int main(void){
 size_t n,r,b;
 struct pv64_geometry large=geometry(UINT64_C(1000000000000));
 assert(pg130_scratch_size(&large,&n,&r,&b)&&n>PG130_NODES&&r>PG130_RUNS);
 printf("StyleFS 1 TB geometry: nodes=%zu runs=%zu scratch=%zu bytes\n",n,r,b);
 struct pv64_geometry bad=large;bad.dir_sectors++;
 size_t saved=b;assert(!pg130_scratch_size(&bad,&n,&r,&b)&&b==saved);
 struct pv64_geometry g=geometry(UINT64_C(500000000000));
 assert(pg130_scratch_size(&g,&n,&r,&b)&&n>OBJECTS&&r>FILES*EXTENTS);
 assert(!pg130_workspace_matches(&workspace,&g));
 void *memory=malloc(b);assert(memory);
 assert(!pg130_scratch_bind(&workspace.scratch,&g,memory,b-1)&&!workspace.scratch.bytes);
 assert(!pg130_scratch_bind(&workspace.scratch,&g,(char*)memory+1,b)&&!workspace.scratch.bytes);
 assert(pg130_scratch_bind(&workspace.scratch,&g,memory,b)&&pg130_workspace_matches(&workspace,&g));
 free(memory);workspace.scratch=(struct pg130_scratch){0};
 size_t nb=n*sizeof(struct dc64_node),rb=r*sizeof(struct sfs64_run);
 void *nodes=malloc(nb),*runs=malloc(rb),*prior=malloc(rb);assert(nodes&&runs&&prior);
 assert(!pg130_scratch_bind_split(&workspace.scratch,&g,nodes,nb,runs,rb,runs,rb)&&!workspace.scratch.bytes);
 assert(!pg130_scratch_bind_split(&workspace.scratch,&g,nodes,nb,runs,rb-1,prior,rb)&&!workspace.scratch.bytes);
 assert(!pg130_scratch_bind_split(&workspace.scratch,&g,nodes,nb,runs,rb,(char *)prior+1,rb)&&!workspace.scratch.bytes);
 assert(pg130_scratch_bind_split(&workspace.scratch,&g,nodes,nb,runs,rb,prior,rb)&&pg130_workspace_matches(&workspace,&g));
 assert(!pg130_workspace_matches(&workspace,&large));
 struct pg130_scratch wrong=workspace.scratch;wrong.previous=wrong.runs;
 assert(!pg130_scratch_matches(&wrong,&g));
 FILE *f=tmpfile();assert(f);int fd=fileno(f);disk_sectors=g.sectors;
 assert(!ftruncate(fd,(off_t)(g.sectors*512)));
 data_sectors=g.sectors-2-g.dir_sectors-g.inode_sectors;
 struct bs_backend be={&fd,1,g.sectors,true,false,read_disk,write_disk,flush_disk};uint64_t gen=0;
 struct pp64_layout l={.owner=1,.dir_sectors=g.dir_sectors,.inode_sectors=g.inode_sectors,.data_sectors=data_sectors,.data_start=1};
 assert(bs_attach(&block,&be,&gen)==BS_OK);
 assert(bs_grant_range(&block,gen,1,0,2,3,&l.receipt)==BS_OK);
 assert(bs_grant_range(&block,gen,1,2,g.dir_sectors,3,&l.dir)==BS_OK);
 assert(bs_grant_range(&block,gen,1,2+g.dir_sectors,g.inode_sectors,3,&l.inode)==BS_OK);
 assert(bs_grant_range(&block,gen,1,2+g.dir_sectors+g.inode_sectors,data_sectors,3,&l.data)==BS_OK);
 struct pp64_workspace *w=&workspace.work.pair;struct pp64_pair pair;
 assert(dc64_provision(&block,1,l.dir,g.dir_sectors)==DC64_OK);
 assert(ir64_provision(&block,1,l.inode,g.inode_sectors,data_sectors,1)==IP64_OK);
 /* Bulk historical fixture only, no weakening of durable-ID publication.
  * The same hierarchy/extent and paired-mount validators used by installed
  * signed volumes must validate every entry and reject insufficient scratch. */
 assert(pp64_provision(&block,&l,w,pg130_nodes(&workspace),n,pg130_runs(&workspace),r,&pair)==PP64_OK);
 assert(dc64_publish(&w->dir,&w->dw.publish,OBJECTS,next_node,0)==DC64_OK);
 assert(ir64_publish(&w->inode,&w->iw,pg130_runs(&workspace),r,FILES,next_map,0)==IP64_OK);
 assert(pp64_commit(&block,&l,w,pg130_nodes(&workspace),PG130_NODES,pg130_runs(&workspace),r,pair.sequence,2,2,&pair)==PP64_FULL);
 assert(pp64_commit(&block,&l,w,pg130_nodes(&workspace),n,pg130_runs(&workspace),PG130_RUNS,pair.sequence,2,2,&pair)==PP64_FULL);
 assert(pp64_commit(&block,&l,w,pg130_nodes(&workspace),n,pg130_runs(&workspace),r,pair.sequence,2,2,&pair)==PP64_OK);
 assert(bs_revoke_owner(&block,1)==BS_OK);
 assert(pv64_mount(&volume,&block,gen,2,&g,true,&workspace.work,pg130_nodes(&workspace),n,pg130_runs(&workspace),pg130_previous(&workspace),r)==PO64_OK);
 assert(volume.objects.pair.sequence==2&&workspace.work.pair.dir.count==OBJECTS);
 size_t current=0,previous=0;
 assert(pp130_inventory(&block,&volume.layout,w,pg130_nodes(&workspace),n,pg130_runs(&workspace),pg130_previous(&workspace),r,2,&current,&previous)==PP64_OK);
 assert(current==FILES*EXTENTS&&previous==0);
 struct po64_snapshot snapshot;struct po64_row last;
 assert(po64_snapshot(&volume.objects,&snapshot)==PO64_OK);
 assert(po64_child_at(&volume.objects,snapshot,1,OBJECTS-1,&last)==PO64_OK&&last.entry.target==OBJECTS+1);
 assert(pv64_close(&volume)==PO64_OK&&bs_detach(&block,gen)==BS_OK);
 assert(!fclose(f));free(nodes);free(runs);free(prior);
 printf("StyleFS 500 GB: %u objects, %zu extents, old ceilings refused, real paired mount and final row PASS\n",OBJECTS,current);
 return 0;
}
