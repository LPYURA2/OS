#include <styleos/ata_runtime_48.h>
enum { BSY=128, DRDY=64, DF=32, DRQ=8, ERR=1 };

static uint64_t sector_count(const uint16_t w[256])
{
    uint64_t count=0;
    for(unsigned i=0;i<4;++i)count|=(uint64_t)w[100+i]<<(16*i);
    return count;
}
bool ata48_geometry(const uint16_t w[256],uint64_t expected)
{
    if(!w||!expected||expected>ATA48_SECTORS||!w[0]||w[0]==UINT16_MAX||
       (w[0]&0x8000u)||!(w[49]&0x200u)||
       (w[83]&0xc000u)!=0x4000u||!(w[83]&0x0400u)||!(w[83]&0x2000u)||
       (w[106]&0xd000u)==0x5000u)return false;
    return sector_count(w)==expected;
}
static bool read_fault(struct ata_runtime_48 *a,enum ata863_fault why)
{
    if(a->read_phase!=ATA48_READ_IDLE && a->read_fault==ATA863_NONE)a->read_fault=why;
    return false;
}
static bool sample(struct ata_runtime_48 *a,uint8_t *s)
{
    if(!a->ops->read_ops.status(a->context,s))return read_fault(a,ATA863_STATUS_IO);
    if(a->read_phase!=ATA48_READ_IDLE)a->read_status=*s;
    return (*s&&*s!=255)||read_fault(a,ATA863_STATUS_INVALID);
}
static bool wait_status(struct ata_runtime_48 *a,bool data,unsigned budget)
{
    if(a->read_phase!=ATA48_READ_IDLE)a->read_polls=0;
    for(unsigned i=0;i<budget;++i){
        if(a->read_phase!=ATA48_READ_IDLE)++a->read_polls;
        uint8_t s;
        if(!sample(a,&s))return false;
        if(s&BSY){
            /* Pace only an already-issued read, or existing write/flush completion.
             * Preserve the finite original poll budget and guard checks. */
            if((budget==ATA863_COMPLETION_POLLS||a->read_phase==ATA48_READ_DRQ||
                a->read_phase==ATA48_READ_COMPLETE)&&i+1<budget&&a->ops->completion_pause&&
               !a->ops->completion_pause(a->context))return read_fault(a,ATA863_PACING_IO);
            continue;
        }
        if(s&(DF|ERR))return read_fault(a,ATA863_STATUS_ERROR);
        if((s&DRDY)&&!!(s&DRQ)==data)return true;
    }
    return read_fault(a,ATA863_STATUS_TIMEOUT);
}
static bool delay(struct ata_runtime_48 *a)
{
    for(unsigned i=0;i<4;++i){uint8_t s;if(!sample(a,&s))return false;}
    return true;
}
static bool reg(struct ata_runtime_48 *a,unsigned r,uint8_t v)
{return a->ops->read_ops.write_reg(a->context,r,v)||read_fault(a,ATA863_REGISTER_IO);}
static bool finish(struct ata_runtime_48 *a,bool ok)
{a->busy=false;if(!ok)a->quarantined=true;return ok;}
static bool select(struct ata_runtime_48 *a,uint8_t drive)
{
    return wait_status(a,false,ATA857_POLLS)&&reg(a,8,2)&&reg(a,6,(uint8_t)(drive|(a->slave?0x10:0)))&&
        delay(a)&&wait_status(a,false,ATA857_POLLS);
}
static bool identify(struct ata_runtime_48 *a,const struct ata_runtime_ops_863 *ops,
                void *ctx,const char serial[20],uint64_t expected,bool slave)
{
    if(!a||!ops||expected>ATA48_SECTORS||
       !ops->read_ops.status||!ops->read_ops.write_reg||!ops->read_ops.read_data||
       !ops->write_data||a->ops||a->context||a->sectors||a->busy||a->bound||
       a->quarantined||a->pending_flush||a->slave||a->read_sector_words||a->write_sector_words||
       a->read_phase||a->read_fault||a->read_polls||a->read_status)return false;
    a->ops=ops;a->context=ctx;a->slave=slave;a->busy=true;
    uint16_t w[256];
    if(!select(a,0xa0)||!reg(a,1,0)||!reg(a,2,0)||!reg(a,3,0)||!reg(a,4,0)||
       !reg(a,5,0)||!reg(a,7,0xec)||!delay(a)||!wait_status(a,true,ATA857_POLLS))
        return finish(a,false);
    for(unsigned i=0;i<256;++i)
        if(!ops->read_ops.read_data(ctx,&w[i]))return finish(a,false);
    uint64_t count=sector_count(w);
    if(!delay(a)||!wait_status(a,false,ATA857_POLLS)||!ata48_geometry(w,count)||
       (expected&&count!=expected)||(serial&&!ata864_serial_match(w,serial)))return finish(a,false);
    a->sectors=count;a->bound=true;return finish(a,true);
}
bool ata48_bind(struct ata_runtime_48 *a,const struct ata_runtime_ops_863 *ops,
                void *ctx,const char serial[20],uint64_t expected)
{
    return serial&&expected&&identify(a,ops,ctx,serial,expected,false);
}
bool ata48_bind_slave(struct ata_runtime_48 *a,const struct ata_runtime_ops_863 *ops,void *ctx,const char serial[20],uint64_t expected)
{
    return serial&&expected&&identify(a,ops,ctx,serial,expected,true);
}
bool ata48_discover(struct ata_runtime_48 *a,const struct ata_runtime_ops_863 *ops,void *ctx)
{
    return identify(a,ops,ctx,0,0,false);
}
bool ata48_discover_slave(struct ata_runtime_48 *a,const struct ata_runtime_ops_863 *ops,void *ctx)
{
    return identify(a,ops,ctx,0,0,true);
}
static bool ready(const struct ata_runtime_48 *a)
{return a&&a->bound&&!a->busy&&!a->quarantined&&a->sectors&&a->sectors<=ATA48_SECTORS;}
bool ata48_reselect_master(struct ata_runtime_48 *a)
{
    if(!ready(a)||a->slave||a->pending_flush)return false;
    a->busy=true;
    uint8_t status=0;
    bool ok=a->ops->read_ops.status(a->context,&status)&&
        (status==0||status==UINT8_MAX||!(status&(BSY|DRQ)))&&
        reg(a,8,2)&&reg(a,6,0xe0)&&delay(a)&&wait_status(a,false,ATA857_POLLS);
    return finish(a,ok);
}
bool ata48_enable_sector_io(struct ata_runtime_48 *a,bool (*read)(void *,uint16_t [256]),
                            bool (*write)(void *,const uint16_t [256]))
{
    if(!ready(a)||!read||!write||a->pending_flush||a->read_sector_words||a->write_sector_words)return false;
    a->read_sector_words=read;a->write_sector_words=write;return true;
}
static bool setup(struct ata_runtime_48 *a,uint64_t lba,uint8_t command)
{
    /* High-order task-file bytes FIRST, then low-order. Count exactly one.
     * No drive-head address nibble; use the LBA bit for the master. */
    if(!(select(a,0xe0)&&
        reg(a,1,0)&&reg(a,2,0)&&reg(a,3,(uint8_t)(lba>>24))&&
        reg(a,4,(uint8_t)(lba>>32))&&reg(a,5,(uint8_t)(lba>>40))&&
        reg(a,1,0)&&reg(a,2,1)&&reg(a,3,(uint8_t)lba)&&
        reg(a,4,(uint8_t)(lba>>8))&&reg(a,5,(uint8_t)(lba>>16))&&
        reg(a,7,command)))return false;
    if(command==0x24)a->read_phase=ATA48_READ_DRQ;
    return delay(a)&&wait_status(a,true,ATA857_POLLS);
}
bool ata48_read(struct ata_runtime_48 *a,uint64_t lba,uint8_t out[512])
{
    if(!ready(a)||!out||a->pending_flush||lba>=a->sectors)return false;
    a->busy=true;uint16_t temp[256];
    a->read_phase=ATA48_READ_SELECT;
    if(!setup(a,lba,0x24))return finish(a,false);
    a->read_phase=ATA48_READ_DATA;
    if(a->read_sector_words){
        if(!a->read_sector_words(a->context,temp))return finish(a,read_fault(a,ATA863_DATA_IO));
    }else for(unsigned i=0;i<256;++i)
        if(!a->ops->read_ops.read_data(a->context,&temp[i]))return finish(a,read_fault(a,ATA863_DATA_IO));
    a->read_phase=ATA48_READ_COMPLETE;
    if(!delay(a)||!wait_status(a,false,ATA857_POLLS))return finish(a,false);
    a->read_phase=ATA48_READ_IDLE;a->read_polls=0;a->read_status=0;
    for(unsigned i=0;i<256;++i){out[2*i]=(uint8_t)temp[i];out[2*i+1]=(uint8_t)(temp[i]>>8);}
    return finish(a,true);
}
bool ata48_write(struct ata_runtime_48 *a,uint64_t lba,const uint8_t in[512])
{
    if(!ready(a)||!in||a->pending_flush||lba>=a->sectors)return false;
    a->busy=true;
    if(!setup(a,lba,0x34))return finish(a,false);
    if(a->write_sector_words){
        uint16_t temp[256];
        for(unsigned i=0;i<256;++i)temp[i]=(uint16_t)(in[2*i]|((uint16_t)in[2*i+1]<<8));
        if(!a->write_sector_words(a->context,temp))return finish(a,false);
    }else for(unsigned i=0;i<256;++i)
        if(!a->ops->write_data(a->context,(uint16_t)(in[2*i]|((uint16_t)in[2*i+1]<<8))))
            return finish(a,false);
    if(!delay(a)||!wait_status(a,false,ATA863_COMPLETION_POLLS))return finish(a,false);
    a->pending_flush=true;return finish(a,true);
}
static bool flush_command(struct ata_runtime_48 *a)
{
    a->busy=true;
    if(!select(a,0xe0)||!reg(a,7,0xea)||!delay(a)||
       !wait_status(a,false,ATA863_COMPLETION_POLLS))return finish(a,false);
    a->pending_flush=false;return finish(a,true);
}
bool ata48_flush(struct ata_runtime_48 *a)
{
    return ready(a)&&a->pending_flush&&flush_command(a);
}
/* Separate supervisor-only final barrier. Cannot commit an outstanding
 * write or change the historical flush-pair contract. */
bool ata48_sync_clean(struct ata_runtime_48 *a)
{
    return ready(a)&&!a->pending_flush&&flush_command(a);
}
