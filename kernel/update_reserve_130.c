#include <styleos/update_reserve_130.h>

enum { CRC_AT=508,RUN_AT=88 };
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static bool zero(const uint8_t *a,size_t n){
    for(size_t i=0;i<n;i++)if(a[i])return false;
    return true;
}
static uint64_t get(const uint8_t *p){
    uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(i*8);return v;
}
static void put(uint8_t *p,uint64_t v){
    for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(v>>(i*8));
}
static uint32_t crc(const uint8_t *p){
    uint32_t c=UINT32_MAX;
    for(unsigned i=0;i<CRC_AT;i++){
        c^=p[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((c&1)?UINT32_C(0xedb88320):0);
    }
    return ~c;
}
static bool shape(const struct ur130_geometry *g,const struct ur130_state *s){
    if(!s->sequence||s->phase>UR130_ABORTED||s->count>UR130_RUNS)return false;
    if(s->phase==UR130_FREE)return !s->epoch&&!s->old_root&&!s->new_root&&!s->count;
    if(!s->transaction||!s->epoch||!s->old_root||!s->new_root||
       s->old_root==s->new_root||!s->count)return false;
    uint64_t end=g->start;
    for(unsigned i=0;i<s->count;i++){
        struct sfs64_run r=s->runs[i];
        if(!r.sectors||r.first<end||r.first>=g->capacity||r.sectors>g->capacity-r.first)return false;
        end=r.first+r.sectors;
    }
    return true;
}
static void encode(const struct ur130_geometry *g,const struct ur130_state *s,uint8_t p[512]){
    for(unsigned i=0;i<512;i++)p[i]=0;
    const uint8_t magic[]="STYHLD01";
    for(unsigned i=0;i<8;i++)p[i]=magic[i];
    for(unsigned i=0;i<16;i++)p[8+i]=g->pool[i];
    put(p+24,g->capacity);put(p+32,g->start);
    put(p+40,s->sequence);put(p+48,s->transaction);put(p+56,s->epoch);
    put(p+64,s->old_root);put(p+72,s->new_root);
    p[80]=(uint8_t)s->phase;p[81]=(uint8_t)s->count;
    for(unsigned i=0;i<s->count;i++){
        put(p+RUN_AT+16*i,s->runs[i].first);
        put(p+RUN_AT+16*i+8,s->runs[i].sectors);
    }
    uint32_t c=crc(p);for(unsigned i=0;i<4;i++)p[CRC_AT+i]=(uint8_t)(c>>(8*i));
}
static bool decode(const struct ur130_geometry *g,const uint8_t p[512],struct ur130_state *out){
    struct ur130_state s={.sequence=get(p+40),.transaction=get(p+48),.epoch=get(p+56),
        .old_root=get(p+64),.new_root=get(p+72),.phase=p[80],.count=p[81]};
    if(s.count>UR130_RUNS)return false;
    for(unsigned i=0;i<s.count;i++)s.runs[i]=(struct sfs64_run){get(p+RUN_AT+16*i),get(p+RUN_AT+16*i+8)};
    if(!shape(g,&s))return false;
    uint8_t canonical[512];encode(g,&s,canonical);
    if(!same(p,canonical,512))return false;
    *out=s;return true;
}
static bool same_hold(const struct ur130_state *a,const struct ur130_state *b){
    if(a->transaction!=b->transaction||a->old_root!=b->old_root||
       a->new_root!=b->new_root||a->count!=b->count)return false;
    for(unsigned i=0;i<a->count;i++)
        if(a->runs[i].first!=b->runs[i].first||a->runs[i].sectors!=b->runs[i].sectors)return false;
    return true;
}
static bool adjacent(const struct ur130_state *a,const struct ur130_state *b){
    if(a->sequence==UINT64_MAX||b->sequence!=a->sequence+1)return false;
    if(a->phase==UR130_FREE)return b->phase==UR130_HELD&&b->transaction>a->transaction;
    if(a->phase==UR130_HELD)return (b->phase==UR130_ACCEPTED||b->phase==UR130_ABORTED)&&
        (b->phase==UR130_ACCEPTED?b->epoch>a->epoch:b->epoch>=a->epoch)&&same_hold(a,b);
    return b->phase==UR130_FREE&&b->transaction==a->transaction;
}
static bool ready(struct ur130_journal *j,const struct ur130_geometry *g,const struct ur130_io *io){
    if(!j||!g||!io||!io->read||zero(g->pool,16)||!g->start||g->start>=g->capacity)return false;
    *j=(struct ur130_journal){.geometry=*g,.io=*io};return true;
}
static bool persist(struct ur130_journal *j,unsigned slot,const struct ur130_state *s){
    uint8_t p[512],r[512];encode(&j->geometry,s,p);
    return j->io.write(j->io.context,slot,p)&&j->io.flush(j->io.context)&&
        j->io.read(j->io.context,slot,r)&&same(p,r,512);
}
bool ur130_initialize(struct ur130_journal *j,const struct ur130_geometry *g,const struct ur130_io *io){
    if(!ready(j,g,io)||!io->write||!io->flush)return false;
    uint8_t p[512];
    for(unsigned i=0;i<2;i++)if(!io->read(io->context,i,p)||!zero(p,512))return false;
    struct ur130_state s={.sequence=1};
    if(!persist(j,0,&s)||!persist(j,1,&s))return false;
    j->state=s;j->valid=j->writable=true;return true;
}
bool ur130_open(struct ur130_journal *j,const struct ur130_geometry *g,const struct ur130_io *io){
    if(!ready(j,g,io))return false;
    uint8_t p[512];struct ur130_state a={0},b={0};
    bool va=io->read(io->context,0,p)&&decode(g,p,&a);
    bool vb=io->read(io->context,1,p)&&decode(g,p,&b);
    if(!va&&!vb)return false;
    if(va&&vb){
        if(a.sequence==b.sequence){
            if(a.sequence!=1||a.phase!=UR130_FREE||b.phase!=UR130_FREE||a.transaction||b.transaction)return false;
        }else if(a.sequence<b.sequence?!adjacent(&a,&b):!adjacent(&b,&a))return false;
    }
    j->copy=vb&&(!va||b.sequence>a.sequence);
    j->state=j->copy?b:a;j->valid=true;
    j->writable=va&&vb&&io->write&&io->flush;return true;
}
static bool commit(struct ur130_journal *j,struct ur130_state s){
    if(!j||!j->valid||!j->writable||j->state.sequence==UINT64_MAX)return false;
    s.sequence=j->state.sequence+1;
    if(!shape(&j->geometry,&s)||!adjacent(&j->state,&s))return false;
    unsigned other=j->copy^1;
    if(!persist(j,other,&s)){j->valid=j->writable=false;return false;}
    j->copy=other;j->state=s;return true;
}
bool ur130_hold(struct ur130_journal *j,uint64_t txn,uint64_t epoch,uint64_t old_root,uint64_t new_root,
                struct sfs64_inventory a,struct sfs64_inventory b,struct sfs64_update_budget budget){
    if(!j||!j->valid||!j->writable||j->state.phase!=UR130_FREE||
       txn<=j->state.transaction||!epoch||!old_root||!new_root||old_root==new_root||
       j->state.sequence>UINT64_MAX-3)return false;
    struct ur130_state s={.transaction=txn,.epoch=epoch,.old_root=old_root,.new_root=new_root,.phase=UR130_HELD};
    size_t count=0;struct sfs64_update_plan plan;
    if(sfs64_plan_update(j->geometry.capacity,j->geometry.start,a,b,budget,s.runs,UR130_RUNS,&count,&plan)!=SFS64_ALLOC_OK)
        return false;
    s.count=(unsigned)count;return commit(j,s);
}
bool ur130_resolve(struct ur130_journal *j,uint64_t txn,uint64_t epoch,uint64_t root,bool accepted){
    if(!j||!j->valid||!j->writable||j->state.phase!=UR130_HELD||
       txn!=j->state.transaction||(accepted?epoch<=j->state.epoch:epoch<j->state.epoch)||
       root!=(accepted?j->state.new_root:j->state.old_root))return false;
    struct ur130_state s=j->state;s.epoch=epoch;s.phase=accepted?UR130_ACCEPTED:UR130_ABORTED;
    return commit(j,s);
}
bool ur130_release(struct ur130_journal *j,uint64_t txn,uint64_t epoch,uint64_t root){
    if(!j||!j->valid||!j->writable||txn!=j->state.transaction||
       (j->state.phase!=UR130_ACCEPTED&&j->state.phase!=UR130_ABORTED)||
       epoch<j->state.epoch||root!=(j->state.phase==UR130_ACCEPTED?j->state.new_root:j->state.old_root))return false;
    return commit(j,(struct ur130_state){.transaction=txn});
}
bool ur130_fence(const struct ur130_journal *j,struct sfs64_inventory *out){
    if(!j||!j->valid||!j->writable||!out)return false;
    *out=(struct sfs64_inventory){j->state.runs,j->state.count};return true;
}
