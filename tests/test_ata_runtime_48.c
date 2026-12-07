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
    unsigned sector_reads,sector_writes;
    bool sector_fail;
    unsigned drq_pauses,complete_pauses,pace_calls;
    bool pace_fail,force_read_error;
};
static const char serial[20]="STYLEOS-LBA48-TEST  ";
static bool call(struct fixture *f){assert(f->a->busy);return ++f->calls!=f->fail_at;}
static bool status(void *p,uint8_t *v){
    struct fixture *f=p;if(!call(f))return false;
    if(f->stuck){*v=128;return true;}
    if(f->command==0x24){
        if(f->force_read_error){*v=0x41;return true;}
        if((f->index==0&&f->drq_pauses)||(f->index==256&&f->complete_pauses)){
            *v=128;return true;
        }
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
static bool pace_read(void *p){
    struct fixture *f=p;if(!call(f))return false;
    assert(f->command==0x24);++f->pace_calls;
    if(f->pace_fail)return false;
    unsigned *left=f->index==0?&f->drq_pauses:&f->complete_pauses;
    assert(*left);--*left;return true;
}
static const struct ata_runtime_ops_863 paced_ops={{status,reg,rd},wr,pace_read};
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
/* Both devices share the taskfile and current selection, rather than two
 * unrelated single-drive fixtures. The supervisor serializes each call. */
struct channel {
    uint16_t identity[2][256],data[2][256],durable[2][256];
    unsigned selected,cmd,index,commands[2],data_writes[2],selections;
    bool present[2],force_status;uint8_t forced;
};
struct endpoint {struct channel *c;struct ata_runtime_48 *a;unsigned slot;};
static bool ch_status(void *p,uint8_t *v){
    struct endpoint *e=p;struct channel *c=e->c;assert(e->a->busy);
    if(c->force_status){*v=c->forced;return true;}
    if(!c->present[c->selected]){*v=0;return true;}
    *v=(uint8_t)(64|((c->cmd==0xec||c->cmd==0x24||c->cmd==0x34)&&c->index<256?8:0));return true;
}
static bool ch_reg(void *p,unsigned r,uint8_t v){
    struct endpoint *e=p;struct channel *c=e->c;assert(e->a->busy);
    if(r==8){assert(v==2);return true;}
    if(r==6){assert(((v>>4)&1u)==e->slot);c->selected=e->slot;c->cmd=c->index=0;++c->selections;return true;}
    assert(c->selected==e->slot&&c->present[e->slot]);
    if(r==7){c->cmd=v;c->index=0;++c->commands[e->slot];
        if(v==0xea)memcpy(c->durable[e->slot],c->data[e->slot],sizeof c->data[0]);}
    return true;
}
static bool ch_rd(void *p,uint16_t *v){
    struct endpoint *e=p;struct channel *c=e->c;assert(e->a->busy&&c->selected==e->slot&&c->index<256);
    assert(c->cmd==0xec||c->cmd==0x24);
    *v=(c->cmd==0xec?c->identity[e->slot]:c->durable[e->slot])[c->index++];return true;
}
static bool ch_wr(void *p,uint16_t v){
    struct endpoint *e=p;struct channel *c=e->c;assert(e->a->busy&&c->selected==e->slot&&c->cmd==0x34&&c->index<256);
    ++c->data_writes[e->slot];c->data[e->slot][c->index++]=v;return true;
}
static const struct ata_runtime_ops_863 channel_ops={{ch_status,ch_reg,ch_rd},ch_wr,0};
static void channel_init(struct channel *c,struct ata_runtime_48 *m,struct ata_runtime_48 *s){
    *c=(struct channel){.present={true,true}};*m=(struct ata_runtime_48){0};*s=(struct ata_runtime_48){0};
    struct fixture one=model(m,UINT64_C(1953125000)),two=model(s,UINT64_C(3906250000));
    memcpy(c->identity[0],one.identify,sizeof one.identify);memcpy(c->identity[1],two.identify,sizeof two.identify);
}
static void channel_tests(void){
    struct channel c;struct ata_runtime_48 m,s;struct endpoint master={&c,&m,0},slave={&c,&s,1};
    uint8_t a[512],b[512],out[512];memset(a,0x53,sizeof a);memset(b,0x97,sizeof b);
    channel_init(&c,&m,&s);
    assert(ata48_discover(&m,&channel_ops,&master)&&m.sectors==1953125000);
    assert(ata48_discover_slave(&s,&channel_ops,&slave)&&s.slave&&s.sectors==3906250000&&c.selected==1);
    assert(c.commands[0]==1&&c.commands[1]==1&&!c.data_writes[0]&&!c.data_writes[1]);
    assert(ata48_reselect_master(&m)&&c.selected==0&&c.commands[0]==1&&c.commands[1]==1);
    assert(ata48_write(&m,m.sectors-1,a)&&ata48_flush(&m));
    assert(ata48_write(&s,s.sectors-1,b)&&ata48_flush(&s));
    assert(ata48_read(&m,m.sectors-1,out)&&!memcmp(a,out,sizeof a));
    assert(ata48_read(&s,s.sectors-1,out)&&!memcmp(b,out,sizeof b));
    assert(ata48_reselect_master(&m)&&c.selected==0&&c.data_writes[0]==256&&c.data_writes[1]==256);
    /* An absent peer may leave its select latched, but cannot issue a
     * command or write a sector. The proven idle master remains usable. */
    channel_init(&c,&m,&s);c.present[1]=false;
    assert(ata48_discover(&m,&channel_ops,&master));
    assert(!ata48_discover_slave(&s,&channel_ops,&slave)&&s.quarantined&&c.selected==1&&!c.commands[1]);
    assert(ata48_reselect_master(&m)&&c.selected==0&&!m.quarantined);
    assert(ata48_write(&m,5,a)&&ata48_flush(&m)&&ata48_read(&m,5,out)&&!memcmp(a,out,sizeof a));
    /* A rejected non-LBA48 peer also leaves the correct master selectable. */
    channel_init(&c,&m,&s);c.identity[1][83]=0;
    assert(ata48_discover(&m,&channel_ops,&master)&&!ata48_discover_slave(&s,&channel_ops,&slave));
    assert(ata48_reselect_master(&m)&&c.selected==0&&!c.data_writes[1]);
    for(unsigned i=0;i<2;++i){
        channel_init(&c,&m,&s);assert(ata48_discover(&m,&channel_ops,&master));
        unsigned before=c.selections;c.force_status=true;c.forced=i?8:128;
        assert(!ata48_reselect_master(&m)&&m.quarantined&&c.selections==before);
    }
    channel_init(&c,&m,&s);assert(ata48_discover(&m,&channel_ops,&master)&&ata48_write(&m,0,a));
    unsigned before=c.selections;assert(!ata48_reselect_master(&m)&&c.selections==before&&m.pending_flush);
    assert(ata48_flush(&m));
    puts("ATA48 shared taskfile PASS: 1/2 TB independent geometry, separate durable bytes, absent/unsupported peer restore, BSY/DRQ and pending-flush refusal (model only)");
}
static void read_wait_tests(void){
    struct ata_runtime_48 a;struct fixture f;
    uint8_t out[512];
    for(unsigned scenario=0;scenario<5;++scenario){
        a=(struct ata_runtime_48){0};f=model(&a,1953125000);
        assert(ata48_bind(&a,&paced_ops,&f,serial,1953125000));
        assert(ata48_enable_sector_io(&a,sector_read,sector_write));
        f.nregs=0;f.drq_pauses=3;f.complete_pauses=5;
        if(scenario==1)f.drq_pauses=ATA857_POLLS+1;
        if(scenario==2)f.pace_fail=true;
        if(scenario==3)f.force_read_error=true;
        if(scenario==4)f.sector_fail=true;
        memset(out,0xa5,sizeof out);
        unsigned before=f.commands;
        bool ok=ata48_read(&a,100,out);
        assert(f.commands==before+1); /* Never reissue READ. */
        if(!scenario){
            assert(ok&&!a.quarantined&&f.pace_calls==8&&f.sector_reads==1);
            assert(!a.read_phase&&!a.read_fault&&!a.read_polls&&!a.read_status);
        }else{
            assert(!ok&&a.quarantined&&!a.busy);
            assert(a.read_phase==(scenario==4?ATA48_READ_DATA:ATA48_READ_DRQ));
            const enum ata863_fault expected[]={ATA863_NONE,ATA863_STATUS_TIMEOUT,
                ATA863_PACING_IO,ATA863_STATUS_ERROR,ATA863_DATA_IO};
            assert(a.read_fault==expected[scenario]);
            if(scenario==1)assert(a.read_polls==ATA857_POLLS&&a.read_status==128);
            for(unsigned i=0;i<sizeof out;++i)assert(out[i]==0xa5);
            before=f.calls;assert(!ata48_read(&a,100,out)&&f.calls==before);
        }
    }
    puts("ATA48 read pacing and first-fault evidence PASS (5 model scenarios; no retry)");
}
int main(void){
    channel_tests();
    read_wait_tests();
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
    puts("ATA48 sector IO: real command model, one callback per sector, durable readback, partial-read denial and uncertain-write quarantine PASS");
    assert(!ata857_allowed(7,0x24)&&!ata857_allowed_lba28(7,0x34)&&!ata857_allowed_lba28(7,0xea));
    printf("ATA48 PASS: 256GiB/512GiB/1TiB/4TiB/max geometry, high-first taskfile, durable readback, %u callback failures, old allowlist unchanged (model only)\n",count);
}
