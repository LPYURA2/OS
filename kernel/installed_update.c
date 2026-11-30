#include <styleos/installed_update.h>

enum { SECTOR=512, CRC_AT=112 };
static bool same(const uint8_t *a,const uint8_t *b,size_t n){
    for(size_t i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
static bool blank(const uint8_t *a,size_t n){
    for(size_t i=0;i<n;i++)if(a[i])return false;
    return true;
}
static uint64_t get64(const uint8_t *a){
    uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)a[i]<<(8*i);return v;
}
static void put64(uint8_t *a,uint64_t v){
    for(unsigned i=0;i<8;i++)a[i]=(uint8_t)(v>>(8*i));
}
static uint32_t crc(const uint8_t *a,size_t n){
    uint32_t v=UINT32_MAX;
    while(n--){v^=*a++;for(unsigned i=0;i<8;i++)v=(v>>1)^((v&1)?UINT32_C(0xedb88320):0);}
    return ~v;
}
static bool layout_ok(const struct installed_disk *d){
    if(!d||blank(d->id,16)||d->part[INST_CONTROL].sectors<3)return false;
    uint64_t end=34;
    for(unsigned i=0;i<INST_ROLES;i++){
        const struct installed_part *p=&d->part[i];
        if(!p->sectors||p->first<end||p->first>UINT64_MAX-p->sectors||
           blank(p->id,16)||same(d->id,p->id,16))return false;
        for(unsigned j=0;j<i;j++)if(same(p->id,d->part[j].id,16))return false;
        end=p->first+p->sectors;
    }
    return d->part[INST_SYSTEM_A].sectors==d->part[INST_SYSTEM_B].sectors;
}
static bool valid(const struct iu_state *s){
    if(!s->sequence||s->active>1||!s->active_build||s->high_build<s->active_build||
       s->previous_build>s->high_build||s->phase>IU_TRIAL)return false;
    if(s->phase==IU_IDLE)return !s->candidate_build&&s->previous_build!=s->active_build;
    return !s->previous_build&&s->candidate_build>s->active_build&&s->candidate_build==s->high_build;
}
static bool equal_state(const struct iu_state *a,const struct iu_state *b){
    return a->sequence==b->sequence&&a->active_build==b->active_build&&
           a->candidate_build==b->candidate_build&&a->previous_build==b->previous_build&&
           a->high_build==b->high_build&&a->active==b->active&&a->phase==b->phase;
}
static bool transition(const struct iu_state *old,enum iu_action act,uint64_t build,struct iu_state *next){
    if(!valid(old)||old->sequence==UINT64_MAX||(act!=IU_PREPARE&&build))return false;
    *next=*old;
    switch(act){
    case IU_PREPARE:
        if(old->phase!=IU_IDLE||build<=old->high_build)return false;
        next->phase=IU_PREPARING;next->candidate_build=next->high_build=build;
        next->previous_build=0;break;
    case IU_PUBLISH:
        if(old->phase!=IU_PREPARING)return false;
        next->phase=IU_STAGED;break;
    case IU_BEGIN_TRIAL:
        if(old->phase!=IU_STAGED)return false;
        next->phase=IU_TRIAL;break;
    case IU_ACCEPT:
        if(old->phase!=IU_TRIAL)return false;
        next->active^=1;next->previous_build=old->active_build;
        next->active_build=old->candidate_build;next->candidate_build=0;next->phase=IU_IDLE;break;
    case IU_ABORT:
        if(old->phase==IU_IDLE)return false;
        next->candidate_build=0;next->phase=IU_IDLE;break;
    case IU_REVERT:
        if(old->phase!=IU_IDLE||!old->previous_build)return false;
        next->active^=1;next->active_build=old->previous_build;
        next->previous_build=old->active_build;break;
    default:return false;
    }
    next->sequence++;
    return valid(next);
}
static bool adjacent(const struct iu_state *a,const struct iu_state *b){
    if(a->sequence==UINT64_MAX||b->sequence!=a->sequence+1)return false;
    struct iu_state next;
    for(unsigned act=IU_PREPARE;act<=IU_REVERT;act++){
        if(transition(a,(enum iu_action)act,act==IU_PREPARE?b->candidate_build:0,&next)&&
           equal_state(&next,b))return true;
    }
    return false;
}
/* Versioned, canonical little-endian receipt; disk/control/A/B UUID binding.
 * CRC detects torn writes, not malicious tampering. Payload signatures are separate. */
static void encode(const struct installed_disk *d,const struct iu_state *s,uint8_t p[SECTOR]){
    for(unsigned i=0;i<SECTOR;i++)p[i]=0;
    const uint8_t magic[8]={'S','T','Y','A','B','0','0','1'};
    for(unsigned i=0;i<8;i++)p[i]=magic[i];
    for(unsigned i=0;i<16;i++){
        p[8+i]=d->id[i];p[24+i]=d->part[INST_CONTROL].id[i];
        p[40+i]=d->part[INST_SYSTEM_A].id[i];p[56+i]=d->part[INST_SYSTEM_B].id[i];
    }
    put64(p+72,s->sequence);put64(p+80,s->active_build);
    put64(p+88,s->candidate_build);put64(p+96,s->previous_build);
    put64(p+104,s->high_build);
    p[116]=(uint8_t)s->active;p[117]=(uint8_t)s->phase;
    uint32_t c=crc(p,SECTOR);
    for(unsigned i=0;i<4;i++)p[CRC_AT+i]=(uint8_t)(c>>(8*i));
}
static bool decode(const struct installed_disk *d,const uint8_t p[SECTOR],struct iu_state *s){
    struct iu_state v={.sequence=get64(p+72),.active_build=get64(p+80),
        .candidate_build=get64(p+88),.previous_build=get64(p+96),.high_build=get64(p+104),
        .active=p[116],.phase=p[117]};
    if(!valid(&v))return false;
    uint8_t canonical[SECTOR];encode(d,&v,canonical);
    if(!same(p,canonical,SECTOR))return false;
    *s=v;return true;
}
static uint64_t sector(const struct installed_disk *d,unsigned copy){
    return d->part[INST_CONTROL].first+copy;
}
static bool ready(struct iu_journal *j,const struct installed_disk *d,const struct iu_io *io){
    if(!j)return false;
    *j=(struct iu_journal){0};
    if(!layout_ok(d)||!io||!io->read)return false;
    j->layout=*d;j->io=*io;return true;
}
static bool persist(struct iu_journal *j,unsigned copy,const struct iu_state *s){
    uint8_t p[SECTOR],r[SECTOR];encode(&j->layout,s,p);
    uint64_t lba=sector(&j->layout,copy);
    return j->io.write(j->io.context,lba,p)&&j->io.flush(j->io.context)&&
           j->io.read(j->io.context,lba,r)&&same(p,r,SECTOR);
}
bool iu_open(struct iu_journal *j,const struct installed_disk *d,const struct iu_io *io){
    if(!ready(j,d,io))return false;
    uint8_t p[SECTOR];struct iu_state a={0},b={0};
    bool va=io->read(io->context,sector(d,0),p)&&decode(d,p,&a);
    bool vb=io->read(io->context,sector(d,1),p)&&decode(d,p,&b);
    if(!va&&!vb)return false;
    if(va&&vb){
        if(a.sequence==b.sequence){
            if(a.sequence!=1||!equal_state(&a,&b))return false;
        }else if(a.sequence<b.sequence?!adjacent(&a,&b):!adjacent(&b,&a))return false;
    }
    j->copy=vb&&(!va||b.sequence>a.sequence);
    j->state=j->copy?b:a;j->valid=true;
    j->writable=va&&vb&&d->redundant&&io->write&&io->flush;
    return true;
}
bool iu_initialize(struct iu_journal *j,const struct installed_disk *d,const struct iu_io *io,uint64_t build){
    if(!ready(j,d,io)||!d->redundant||!io->write||!io->flush||!build)return false;
    uint8_t p[SECTOR];
    for(unsigned i=0;i<2;i++)
        if(!io->read(io->context,sector(d,i),p)||!blank(p,SECTOR))return false;
    struct iu_state s={.sequence=1,.active_build=build,.high_build=build};
    if(!persist(j,0,&s)||!persist(j,1,&s))return false;
    j->state=s;j->valid=j->writable=true;return true;
}
bool iu_change(struct iu_journal *j,enum iu_action act,uint64_t build){
    if(!j||!j->valid||!j->writable)return false;
    struct iu_state next;
    if(!transition(&j->state,act,build,&next))return false;
    unsigned other=j->copy^1;
    if(!persist(j,other,&next)){j->valid=j->writable=false;return false;}
    j->copy=other;j->state=next;return true;
}

bool iu_make_ticket(const struct iu_journal *j,struct iu_boot_ticket *out){
    if(!j||!out||!j->valid||!j->writable||j->state.phase!=IU_TRIAL)return false;
    struct iu_boot_ticket t={.magic=IU_BOOT_MAGIC,.sequence=j->state.sequence,
        .build=j->state.candidate_build,.slot=j->state.active^1};
    for(unsigned i=0;i<16;i++){
        t.disk_id[i]=j->layout.id[i];
        t.control_id[i]=j->layout.part[INST_CONTROL].id[i];
    }
    *out=t;return true;
}
bool iu_confirm_ticket(struct iu_journal *j,const struct iu_boot_ticket *t){
    struct iu_boot_ticket expected;
    if(!t||!iu_make_ticket(j,&expected)||t->magic!=expected.magic||
       t->sequence!=expected.sequence||t->build!=expected.build||
       t->slot!=expected.slot||t->reserved||
       !same(t->disk_id,expected.disk_id,16)||!same(t->control_id,expected.control_id,16))
        return false;
    return iu_change(j,IU_ACCEPT,0);
}

bool iu_context_make(const struct iu_journal *j,bool trial,uint64_t parent,
                     const uint8_t key[32],struct iu_boot_context *out){
    if(!j||!j->valid||!parent||!key||blank(key,32)||!out||
       (trial&&(!j->writable||j->state.phase!=IU_TRIAL)))return false;
    struct iu_boot_context c={.magic=IU_CONTEXT_MAGIC,.sequence=j->state.sequence,
        .build=trial?j->state.candidate_build:j->state.active_build,.parent=parent,
        .slot=trial?j->state.active^1:j->state.active,.trial=trial};
    for(unsigned i=0;i<16;i++){
        c.disk_id[i]=j->layout.id[i];c.control_id[i]=j->layout.part[INST_CONTROL].id[i];
        c.data_id[i]=j->layout.part[INST_DATA].id[i];
    }
    for(unsigned i=0;i<32;i++)c.public_key[i]=key[i];
    *out=c;return true;
}
bool iu_context_match(const struct iu_journal *j,const struct iu_boot_context *c){
    struct iu_boot_context expected;
    if(!j||!j->writable||!c||c->trial>1||
       !iu_context_make(j,c->trial!=0,c->parent,c->public_key,&expected))return false;
    return c->magic==expected.magic&&c->sequence==expected.sequence&&c->build==expected.build&&
           c->slot==expected.slot&&same(c->disk_id,expected.disk_id,16)&&
           same(c->control_id,expected.control_id,16)&&same(c->data_id,expected.data_id,16);
}
static bool request_ready(const struct iu_journal *j){
    return j&&j->valid&&j->writable&&j->state.phase==IU_IDLE&&j->state.sequence<=UINT64_MAX-4;
}
static bool request_shape(const struct iu_import_request *r){
    if(!r||r->name.parent!=1||!r->name.length||r->name.length>SD64_NAME||
       !r->build||r->bytes<640||blank(r->digest,64))return false;
    for(unsigned i=0;i<r->name.length;i++)
        if(!r->name.name[i]||r->name.name[i]=='/'||r->name.name[i]=='\\')return false;
    if(r->name.length==1&&r->name.name[0]=='.')return false;
    if(r->name.length==2&&r->name.name[0]=='.'&&r->name.name[1]=='.')return false;
    return true;
}
static bool request_valid(const struct iu_journal *j,const struct iu_import_request *r){
    if(!request_shape(r)||r->build<=j->state.high_build)return false;
    uint64_t sectors=j->layout.part[INST_SYSTEM_A+(j->state.active^1)].sectors;
    return sectors<=UINT64_MAX/512&&r->bytes<=sectors*512;
}
bool iu_request_from_header(const struct sd64_key *name,const uint8_t h[512],
                            uint64_t total,struct iu_import_request *out){
    if(!name||!h||!out||total<640||
       !same(h,(const uint8_t *)"STYUPD02",8)||
       get64(h+8)!=UINT64_C(0x0000866400000002)||
       get64(h+32)!=UINT64_C(0x0000000100000001)||
       get64(h+24)!=total-512||!blank(h+168,344))return false;
    struct iu_import_request r={.name=*name,.build=get64(h+16),.bytes=total};
    for(unsigned i=0;i<64;i++)r.digest[i]=h[40+i];
    if(!request_shape(&r))return false;
    *out=r;return true;
}
static void request_encode(const struct iu_journal *j,const struct iu_import_request *r,uint8_t p[SECTOR]){
    for(unsigned i=0;i<SECTOR;i++)p[i]=0;
    const uint8_t magic[8]={'S','T','Y','R','E','Q','0','1'};
    for(unsigned i=0;i<8;i++)p[i]=magic[i];
    for(unsigned i=0;i<16;i++){
        p[8+i]=j->layout.id[i];p[24+i]=j->layout.part[INST_CONTROL].id[i];
        p[40+i]=j->layout.part[INST_DATA].id[i];
    }
    put64(p+56,j->state.sequence);put64(p+64,r->build);put64(p+72,r->bytes);
    for(unsigned i=0;i<64;i++)p[80+i]=r->digest[i];
    p[144]=(uint8_t)r->name.length;
    for(unsigned i=0;i<r->name.length;i++)p[145+i]=r->name.name[i];
    uint32_t c=crc(p,SECTOR);
    for(unsigned i=0;i<4;i++)p[400+i]=(uint8_t)(c>>(8*i));
}
static bool request_decode(const struct iu_journal *j,const uint8_t p[SECTOR],struct iu_import_request *out){
    struct iu_import_request r={.name={.parent=1,.length=p[144]},.build=get64(p+64),.bytes=get64(p+72)};
    for(unsigned i=0;i<64;i++)r.digest[i]=p[80+i];
    for(unsigned i=0;i<r.name.length;i++)r.name.name[i]=p[145+i];
    if(!request_valid(j,&r))return false;
    uint8_t canonical[SECTOR];request_encode(j,&r,canonical);
    if(!same(p,canonical,SECTOR))return false;
    *out=r;return true;
}
static bool request_persist(struct iu_journal *j,const uint8_t p[SECTOR]){
    uint8_t r[SECTOR];uint64_t at=sector(&j->layout,2);
    if(j->io.write(j->io.context,at,p)&&j->io.flush(j->io.context)&&
       j->io.read(j->io.context,at,r)&&same(p,r,SECTOR))return true;
    j->valid=j->writable=false;return false;
}
bool iu_request_submit(struct iu_journal *j,const struct iu_import_request *r){
    if(!request_ready(j)||!request_valid(j,r))return false;
    uint8_t p[SECTOR];
    if(!j->io.read(j->io.context,sector(&j->layout,2),p)||!blank(p,SECTOR))return false;
    request_encode(j,r,p);return request_persist(j,p);
}
bool iu_request_cancel(struct iu_journal *j){
    if(!request_ready(j))return false;
    const uint8_t p[SECTOR]={0};return request_persist(j,p);
}
bool iu_request_empty(const struct iu_journal *j){
    uint8_t p[SECTOR];
    return j&&j->valid&&j->writable&&j->io.read&&
        j->io.read(j->io.context,sector(&j->layout,2),p)&&blank(p,SECTOR);
}
enum iu_request_result iu_request_peek(const struct iu_journal *j,struct iu_import_request *out){
    if(!request_ready(j)||!out)return IU_REQ_INVALID;
    uint8_t p[SECTOR];struct iu_import_request r;
    if(!j->io.read(j->io.context,sector(&j->layout,2),p))return IU_REQ_IO;
    if(blank(p,SECTOR))return IU_REQ_NONE;
    if(!request_decode(j,p,&r))return IU_REQ_INVALID;
    *out=r;return IU_REQ_READY;
}
enum iu_request_result iu_request_take(struct iu_journal *j,struct iu_import_request *out){
    if(!out)return IU_REQ_INVALID;
    struct iu_import_request r;
    enum iu_request_result result=iu_request_peek(j,&r);
    if(result!=IU_REQ_READY)return result;
    if(!iu_request_cancel(j))return IU_REQ_IO;
    *out=r;return IU_REQ_READY;
}

bool iu_view_read(const struct iu_journal *j,struct iu_view *out){
    if(!j||!j->valid||!out)return false;
    struct iu_view view={.state=j->state,.writable=j->writable,
                         .request_status=IU_REQ_INVALID};
    if(request_ready(j)){
        view.request_status=iu_request_peek(j,&view.request);
        view.can_submit=view.request_status==IU_REQ_NONE;
        view.can_cancel=view.request_status==IU_REQ_READY||
                        view.request_status==IU_REQ_INVALID;
    }
    *out=view;return true;
}

bool iu_scope_open(const struct iu_journal *j,const struct iu_boot_context *c,
                   uint64_t sectors,bool stage,struct iu_scope *out){
    if(!j||!j->valid||!j->writable||!c||!out||
       c->magic!=IU_CONTEXT_MAGIC||!c->parent||blank(c->public_key,32)||
       c->trial>1||c->sequence>j->state.sequence||
       c->build!=j->state.active_build||c->slot!=j->state.active||
       j->state.phase!=IU_IDLE||!same(c->disk_id,j->layout.id,16)||
       !same(c->control_id,j->layout.part[INST_CONTROL].id,16)||
       !same(c->data_id,j->layout.part[INST_DATA].id,16)||sectors<68)return false;
    struct iu_import_request pending;
    if(iu_request_peek(j,&pending)!=IU_REQ_NONE)return false;
    const struct installed_part *data=&j->layout.part[INST_DATA];
    if(data->first>sectors-33||data->sectors>sectors-33-data->first)return false;
    *out=(struct iu_scope){.control=j->layout.part[INST_CONTROL],
        .inactive=j->layout.part[INST_SYSTEM_A+(j->state.active^1)],
        .data=*data,.sectors=sectors,.stage=stage};
    return true;
}
static bool contains(const struct installed_part *p,uint64_t at){
    return at>=p->first&&at-p->first<p->sectors;
}
bool iu_scope_allow(const struct iu_scope *s,uint64_t at,bool write){
    if(!s||s->sectors<68||at>=s->sectors)return false;
    if(contains(&s->control,at)){
        uint64_t offset=at-s->control.first;
        return write?s->stage&&offset<2:offset<3;
    }
    if(contains(&s->inactive,at))
        return !write||(s->stage&&at-s->inactive.first>=2);
    if(contains(&s->data,at))return !write;
    return !write&&(at<34||s->sectors-at<=33);
}
