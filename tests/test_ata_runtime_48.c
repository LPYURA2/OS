#include <styleos/ata_runtime_48.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture {
    struct ata_runtime_48 *a;
    uint16_t identify[256],media[256],durable[256];
    unsigned calls,fail_at,index,command,commands,nregs;
    uint8_t regs[32],values[32];
    bool stuck;
    unsigned read_busy,read_done_busy,pauses;
    bool read_error;
    unsigned sector_reads,sector_writes;
    bool sector_fail;
};
static const char serial[20]="STYLEOS-LBA48-TEST  ";
static bool call(struct fixture *f){assert(f->a->busy);return ++f->calls!=f->fail_at;}
static bool status(void *p,uint8_t *v){
    struct fixture *f=p;if(!call(f))return false;
    if(f->stuck){*v=128;return true;}
    if(f->command==0x24){
        unsigned *left=f->index<256?&f->read_busy:&f->read_done_busy;
        if(*left){--*left;*v=128;return true;}
        if(f->read_error){*v=65;return true;}
    }
    if(f->command==0xea)memcpy(f->durable,f->media,sizeof f->media);
    *v=(uint8_t)(64|((f->command==0xec||f->command==0x24||f->command==0x34)&&f->index<256?8:0));return true;
}
static bool reg(void *p,unsigned r,uint8_t v){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->nregs<32);f->regs[f->nregs]=(uint8_t)r;f->values[f->nregs++]=v;
    if(r==7){f->command=v;f->index=0;++f->commands;}
    return true;
}
static bool rd(void *p,uint16_t *v){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->index<256&&(f->command==0xec||f->command==0x24));
    *v=(f->command==0xec?f->identify:f->durable)[f->index++];return true;
}
static bool wr(void *p,uint16_t v){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->index<256&&f->command==0x34);f->media[f->index++]=v;return true;
}
static bool sector_read(void *p,uint16_t words[256]){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->command==0x24&&f->index==0);++f->sector_reads;
    /* Simulate a partial read that must never escape the private scratch. */
    unsigned n=f->sector_fail?17u:256u;
    for(unsigned i=0;i<n;i++)words[i]=f->durable[f->index++];
    return !f->sector_fail;
}
static bool sector_write(void *p,const uint16_t words[256]){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->command==0x34&&f->index==0);++f->sector_writes;
    unsigned n=f->sector_fail?17u:256u;
    for(unsigned i=0;i<n;i++)f->media[f->index++]=words[i];
    return !f->sector_fail;
}
static const struct ata_runtime_ops_863 ops={{status,reg,rd},wr,0};
static bool pause_read(void *p){struct fixture *f=p;++f->pauses;return call(f);}
static const struct ata_runtime_ops_863 slow_ops={{status,reg,rd},wr,pause_read};
static struct fixture model(struct ata_runtime_48 *a,uint64_t cap){
    struct fixture f={.a=a};f.identify[0]=0x40;f.identify[49]=0x200;
    f.identify[83]=0x6400;
    for(unsigned i=0;i<4;++i)f.identify[100+i]=(uint16_t)(cap>>(16*i));
    for(unsigned i=0;i<10;++i)f.identify[10+i]=(uint16_t)(((uint16_t)(uint8_t)serial[2*i]<<8)|(uint8_t)serial[2*i+1]);
    return f;
}
static void trace(const struct fixture *f,uint64_t lba,uint8_t command){
    const uint8_t regs[]={8,6,1,2,3,4,5,1,2,3,4,5,7};
    const uint8_t values[]={2,0xe0,0,0,(uint8_t)(lba>>24),(uint8_t)(lba>>32),(uint8_t)(lba>>40),
        0,1,(uint8_t)lba,(uint8_t)(lba>>8),(uint8_t)(lba>>16),command};
    assert(f->nregs==sizeof regs&&!memcmp(f->regs,regs,sizeof regs)&&!memcmp(f->values,values,sizeof values));
}
int main(void){
    struct ata_runtime_48 a={0};struct fixture f;
    uint8_t in[512],out[512];
    for(unsigned i=0;i<512;++i)in[i]=(uint8_t)(i^(i>>4));
    const uint64_t caps[]={UINT64_C(256)*1024*1024*1024/512,
        UINT64_C(512)*1024*1024*1024/512,UINT64_C(1)<<31,UINT64_C(1)<<33,ATA48_SECTORS};
    for(unsigned i=0;i<sizeof caps/sizeof caps[0];++i){
        uint64_t cap=caps[i],lba=cap-1;
        a=(struct ata_runtime_48){0};f=model(&a,cap);
        assert(ata48_bind(&a,&ops,&f,serial,cap)&&a.sectors==cap);
        unsigned before=f.calls;f.nregs=0;memset(out,0xa5,512);
        assert(!ata48_write(&a,cap,in)&&!ata48_read(&a,cap,out)&&!ata48_flush(&a)&&f.calls==before);
        for(unsigned j=0;j<512;++j)assert(out[j]==0xa5);
        assert(ata48_write(&a,lba,in)&&a.pending_flush);trace(&f,lba,0x34);
        before=f.calls;assert(!ata48_read(&a,lba,out)&&!ata48_write(&a,lba,in)&&
            !ata48_sync_clean(&a)&&f.calls==before);
        f.nregs=0;assert(ata48_flush(&a)&&!a.pending_flush);
        assert(f.nregs==3&&f.regs[2]==7&&f.values[2]==0xea);
        f.nregs=0;assert(ata48_read(&a,lba,out)&&!memcmp(in,out,512));trace(&f,lba,0x24);
        f.nregs=0;before=f.commands;
        assert(ata48_sync_clean(&a)&&!a.pending_flush&&f.commands==before+1&&
               f.nregs==3&&f.regs[2]==7&&f.values[2]==0xea);
    }
    a=(struct ata_runtime_48){0};f=model(&a,39062500);
    assert(ata48_discover(&a,&ops,&f)&&a.sectors==39062500&&f.commands==1&&f.command==0xec);
    for(unsigned j=0;j<3;++j){
        a=(struct ata_runtime_48){0};f=model(&a,j==0?0:j==1?ATA48_SECTORS+1:39062500);
        if(j==2)f.identify[83]&=(uint16_t)~0x2000u;
        assert(!ata48_discover(&a,&ops,&f)&&a.quarantined&&!a.bound&&f.commands==1);
    }
    const uint64_t cap=UINT64_C(1)<<33,lba=UINT64_C(0x123456789);
    a=(struct ata_runtime_48){0};f=model(&a,cap);
    assert(ata48_bind(&a,&ops,&f,serial,cap));f.nregs=0;
    unsigned sync_begin=f.calls;assert(ata48_sync_clean(&a));
    unsigned sync_calls=f.calls-sync_begin;
    for(unsigned i=1;i<=sync_calls;++i){
        a=(struct ata_runtime_48){0};f=model(&a,cap);
        assert(ata48_bind(&a,&ops,&f,serial,cap));f.nregs=0;f.fail_at=f.calls+i;
        assert(!ata48_sync_clean(&a)&&a.quarantined&&!a.busy);
        unsigned before=f.calls;
        assert(!ata48_sync_clean(&a)&&f.calls==before);
    }
    printf("ATA48 CLEAN SYNC PASS: %u callback failures, pending write refused\n",sync_calls);
    a=(struct ata_runtime_48){0};f=model(&a,cap);
    assert(ata48_bind_slave(&a,&ops,&f,serial,cap)&&a.slave&&f.values[1]==0xb0);
    f.nregs=0;assert(ata48_write(&a,lba,in)&&f.values[1]==0xf0);
    f.nregs=0;assert(ata48_flush(&a)&&f.values[1]==0xf0);
    f.nregs=0;assert(ata48_read(&a,lba,out)&&f.values[1]==0xf0&&!memcmp(in,out,512));
    a=(struct ata_runtime_48){0};f=model(&a,cap);f.identify[10]^=1;
    assert(!ata48_bind_slave(&a,&ops,&f,serial,cap)&&a.quarantined&&!a.bound);
    assert(!ata48_read(&a,lba,out)&&!ata48_write(&a,lba,in));
    a=(struct ata_runtime_48){0};f=model(&a,cap);
    assert(ata48_bind(&a,&ops,&f,serial,cap));f.nregs=0;
    unsigned begin=f.calls;assert(ata48_write(&a,lba,in));trace(&f,lba,0x34);
    f.nregs=0;assert(ata48_flush(&a));unsigned count=f.calls-begin;
    for(unsigned i=1;i<=count;++i){
        a=(struct ata_runtime_48){0};f=model(&a,cap);
        assert(ata48_bind(&a,&ops,&f,serial,cap));f.nregs=0;f.fail_at=f.calls+i;
        bool ok=ata48_write(&a,lba,in);
        if(ok){f.nregs=0;ok=ata48_flush(&a);}
        assert(!ok&&a.quarantined&&!a.busy);
        unsigned before=f.calls;assert(!ata48_write(&a,lba,in)&&!ata48_read(&a,lba,out)&&!ata48_flush(&a)&&f.calls==before);
    }
    a=(struct ata_runtime_48){0};f=model(&a,cap);f.identify[83]&=(uint16_t)~0x0400u;
    assert(!ata48_bind(&a,&ops,&f,serial,cap)&&a.quarantined);
    a=(struct ata_runtime_48){0};f=model(&a,cap);f.identify[83]&=(uint16_t)~0x2000u;
    assert(!ata48_bind(&a,&ops,&f,serial,cap)&&a.quarantined);
    a=(struct ata_runtime_48){0};f=model(&a,cap);f.identify[106]=0x5000;
    assert(!ata48_bind(&a,&ops,&f,serial,cap)&&a.quarantined);
    a=(struct ata_runtime_48){0};f=model(&a,cap);f.identify[10]^=1;
    assert(!ata48_bind(&a,&ops,&f,serial,cap)&&a.quarantined);
    a=(struct ata_runtime_48){0};f=model(&a,cap);
    assert(!ata48_bind(&a,&ops,&f,serial,cap+1)&&a.quarantined);
    a=(struct ata_runtime_48){0};f=model(&a,cap);assert(!ata48_bind(&a,&ops,&f,serial,ATA48_SECTORS+1)&&!f.calls);
    assert(ata48_bind(&a,&ops,&f,serial,cap));f.nregs=0;f.stuck=true;
    memset(out,0xa5,512);assert(!ata48_read(&a,lba,out)&&a.quarantined);
    for(unsigned i=0;i<512;++i)assert(out[i]==0xa5);
    for(unsigned failure=0;failure<3;failure++){
        a=(struct ata_runtime_48){0};f=model(&a,cap);
        assert(!ata48_enable_sector_io(&a,sector_read,sector_write));
        assert(ata48_bind(&a,&ops,&f,serial,cap));
        assert(!ata48_enable_sector_io(&a,0,sector_write));
        assert(ata48_enable_sector_io(&a,sector_read,sector_write));
        assert(!ata48_enable_sector_io(&a,sector_read,sector_write));
        f.nregs=0;unsigned start=f.calls;
        if(failure==1)f.sector_fail=true;
        bool ok=ata48_write(&a,lba,in);trace(&f,lba,0x34);
        assert(f.sector_writes==1);
        if(failure==1){
            assert(!ok&&a.quarantined&&!a.pending_flush&&!a.busy);
            unsigned before=f.calls;assert(!ata48_flush(&a)&&f.calls==before);continue;
        }
        assert(ok&&a.pending_flush&&f.calls-start<count);
        f.nregs=0;assert(ata48_flush(&a));
        f.nregs=0;memset(out,0xa5,sizeof out);f.sector_fail=failure==2;
        ok=ata48_read(&a,lba,out);trace(&f,lba,0x24);assert(f.sector_reads==1);
        if(failure==2){
            assert(!ok&&a.quarantined&&!a.busy);
            for(unsigned i=0;i<512;i++)assert(out[i]==0xa5);
            unsigned before=f.calls;assert(!ata48_read(&a,lba,out)&&f.calls==before);
        }else assert(ok&&!memcmp(out,in,512)&&!a.quarantined);
    }
    /* Delayed DRQ and delayed completion beyond the old short poll limit.
     * Verify exactly one command, atomic output, pauses and terminal refusal. */
    for(unsigned mode=0;mode<4;mode++){
        a=(struct ata_runtime_48){0};f=model(&a,cap);
        assert(ata48_bind(&a,&slow_ops,&f,serial,cap));
        assert(ata48_enable_sector_io(&a,sector_read,sector_write));
        f.nregs=0;unsigned commands=f.commands;
        f.read_busy=mode==1?ATA863_COMPLETION_POLLS+8:ATA857_POLLS+16;
        f.read_done_busy=mode==2?ATA863_COMPLETION_POLLS+8:ATA857_POLLS+16;
        f.read_error=mode==3;memset(out,0xa5,sizeof out);
        bool ok=ata48_read(&a,lba,out);
        assert(f.commands==commands+1&&f.pauses>ATA857_POLLS&&!a.busy);
        trace(&f,lba,0x24);
        if(mode==0){assert(ok&&!a.quarantined&&f.sector_reads==1);
            for(unsigned i=0;i<512;i++)assert(out[i]==0);}
        else{assert(!ok&&a.quarantined&&f.sector_reads==(mode==2));
            for(unsigned i=0;i<512;i++)assert(out[i]==0xa5);
            unsigned before=f.calls;assert(!ata48_read(&a,lba,out)&&f.calls==before);}
    }
    puts("ATA48 delayed read PASS: DRQ, completion, bounded timeout, ERR, one command and no partial publication");
    puts("ATA48 sector IO: real command model, one callback per sector, durable readback, partial-read denial and uncertain-write quarantine PASS");
    assert(!ata857_allowed(7,0x24)&&!ata857_allowed_lba28(7,0x34)&&!ata857_allowed_lba28(7,0xea));
    printf("ATA48 PASS: 256GiB/512GiB/1TiB/4TiB/max geometry, high-first taskfile, durable readback, %u callback failures, old allowlist unchanged (model only)\n",count);
}
