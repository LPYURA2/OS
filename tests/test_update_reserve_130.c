#include <styleos/update_reserve_130.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct disk {uint8_t p[2][512];unsigned writes,fail;};
static bool rd(void *ctx,unsigned i,uint8_t p[512]){
    struct disk *d=ctx;assert(i<2);memcpy(p,d->p[i],512);return true;
}
static bool wr(void *ctx,unsigned i,const uint8_t p[512]){
    struct disk *d=ctx;assert(i<2);d->writes++;
    memcpy(d->p[i],p,d->fail==1?84:512);return d->fail!=1;
}
static bool flush(void *ctx){return ((struct disk *)ctx)->fail!=2;}
int main(void){
    struct disk d={0};struct ur130_journal j;
    struct ur130_geometry g={.pool={9},.capacity=100,.start=4};
    struct ur130_io io={&d,rd,wr,flush};
    const struct sfs64_run live[]={{4,8},{30,4}},old[]={{8,8}};
    struct sfs64_inventory a={live,2},b={old,1},hold,empty={0};
    struct sfs64_update_budget budget={512,4096,512,0};
    struct sfs64_space s;
    assert(ur130_initialize(&j,&g,&io)&&!ur130_initialize(&j,&g,&io));
    assert(ur130_open(&j,&g,&io)&&ur130_fence(&j,&hold)&&!hold.count);
    assert(ur130_hold(&j,7,10,11,12,a,b,budget));
    assert(ur130_open(&j,&g,&io)&&ur130_fence(&j,&hold)&&hold.count==1);
    assert(hold.runs[0].first==16&&hold.runs[0].sectors==10);
    assert(sfs64_space_fenced(100,4,a,b,hold,&s)==SFS64_ALLOC_OK&&s.free_sectors==70);
    struct sfs64_run out[4];size_t n=0;
    assert(sfs64_allocate_fenced(100,4,a,b,hold,512,out,4,&n)==SFS64_ALLOC_OK&&n==1&&out[0].first==26);
    unsigned w=d.writes;
    assert(!ur130_release(&j,7,11,12)&&!ur130_resolve(&j,7,10,12,true)&&
           !ur130_resolve(&j,6,11,12,true)&&!ur130_resolve(&j,7,11,11,true)&&d.writes==w);
    assert(ur130_resolve(&j,7,11,12,true)&&ur130_open(&j,&g,&io));
    assert(ur130_fence(&j,&hold)&&hold.count==1);
    assert(!ur130_release(&j,7,10,12)&&!ur130_release(&j,7,11,11));
    assert(ur130_release(&j,7,11,12)&&ur130_open(&j,&g,&io)&&ur130_fence(&j,&hold)&&!hold.count);
    /* New generation uses part of the hold; retained roots still exclude
     * occupied sectors after reservation retirement. */
    const struct sfs64_run candidate[]={{16,8},{30,4}};
    assert(sfs64_space_fenced(100,4,(struct sfs64_inventory){candidate,2},a,hold,&s)==SFS64_ALLOC_OK&&s.free_sectors==76);
    assert(!ur130_hold(&j,7,12,12,13,a,b,budget));
    assert(ur130_hold(&j,8,12,12,13,a,b,budget));
    assert(!ur130_resolve(&j,8,11,12,false));
    assert(ur130_resolve(&j,8,12,12,false)&&ur130_open(&j,&g,&io)&&ur130_fence(&j,&hold)&&hold.count);
    assert(ur130_release(&j,8,12,12)&&ur130_open(&j,&g,&io)&&ur130_fence(&j,&hold)&&!hold.count);
    /* Failed/torn publication never grants allocation rights. */
    assert(ur130_hold(&j,9,14,12,14,a,b,budget));
    d.fail=1;assert(!ur130_resolve(&j,9,15,14,true)&&!ur130_fence(&j,&hold));
    d.fail=0;assert(ur130_open(&j,&g,&io)&&!j.writable&&!ur130_fence(&j,&hold));
    struct ur130_geometry foreign=g;foreign.pool[0]++;
    assert(!ur130_open(&j,&foreign,&io));
    memset(&d,0,sizeof d);assert(ur130_initialize(&j,&g,&io));
    w=d.writes;
    assert(!ur130_hold(&j,1,1,1,2,a,b,(struct sfs64_update_budget){0,UINT64_MAX,0,0})&&d.writes==w);
    /* All masks across three inventories, independent bitmap oracle. */
    for(unsigned x=0;x<16;x++)for(unsigned y=0;y<16;y++)for(unsigned z=0;z<16;z++){
        struct sfs64_run r[3][4];size_t count[3]={0};unsigned masks[]={x,y,z};
        unsigned free=0;for(unsigned k=0;k<4;k++){
            for(unsigned i=0;i<3;i++)if(masks[i]&(1u<<k))r[i][count[i]++]=(struct sfs64_run){k+1,1};
            if(!((x|y|z)&(1u<<k)))free++;
        }
        assert(sfs64_space_fenced(5,1,(struct sfs64_inventory){r[0],count[0]},
            (struct sfs64_inventory){r[1],count[1]},(struct sfs64_inventory){r[2],count[2]},&s)==SFS64_ALLOC_OK&&s.free_sectors==free);
    }
    assert(sfs64_space_fenced(100,4,empty,empty,empty,&s)==SFS64_ALLOC_OK&&s.free_sectors==96);
    puts("STYLEFS HOLD JOURNAL PASS: durable hold, cold fence, accepted/aborted release, stale/foreign/torn refusal, 4096 inventory unions");
}
