#include <styleos/pool_control_130.h>
static bool rd(void *ctx,unsigned copy,uint8_t p[512]){
    struct pc130_control *c=ctx;
    return copy<2&&c->disk.read(c->disk.context,c->layout.part[IP130_CONTROL].first+copy,p);
}
static bool wr(void *ctx,unsigned copy,const uint8_t p[512]){
    struct pc130_control *c=ctx;
    return copy<2&&c->writable&&c->disk.write(c->disk.context,c->layout.part[IP130_CONTROL].first+copy,p);
}
static bool fl(void *ctx){
    struct pc130_control *c=ctx;
    return c->writable&&c->disk.flush(c->disk.context);
}
bool pc130_open(struct pc130_control *c,const struct iu_io *io,uint64_t sectors,bool initialize){
    if(!c||!io||!io->read)return false;
    struct installed_pool_disk p;struct pv64_geometry g;bool redundant=false;
    if(!installed_pool_open(io->read,io->context,sectors,&p)||
       !installed_volume_open(io->read,io->context,&p.part[IP130_POOL],&g,&redundant))return false;
    bool writable=p.redundant&&redundant&&io->write&&io->flush;
    if(initialize&&!writable)return false;
    *c=(struct pc130_control){.disk=*io,.layout=p,.geometry=g,.writable=writable};
    struct ur130_geometry hg={.capacity=g.sectors-2-g.dir_sectors-g.inode_sectors,.start=g.data_start};
    for(unsigned i=0;i<16;i++)hg.pool[i]=p.part[IP130_POOL].id[i];
    const struct ur130_io hio={c,rd,writable?wr:0,writable?fl:0};
    return initialize?ur130_initialize(&c->hold,&hg,&hio):ur130_open(&c->hold,&hg,&hio);
}
