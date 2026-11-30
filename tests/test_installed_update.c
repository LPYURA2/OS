#include <styleos/installed_update.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture {
    struct installed_disk layout;
    uint8_t bytes[3][512];
    unsigned reads,writes,flushes,fail;
};
static bool read_sector(void *ctx,uint64_t lba,uint8_t out[512]){
    struct fixture *f=ctx;uint64_t first=f->layout.part[INST_CONTROL].first;
    assert(lba>=first&&lba-first<3);
    f->reads++;
    if(f->fail==3)return false;
    memcpy(out,f->bytes[lba-first],512);return true;
}
static bool write_sector(void *ctx,uint64_t lba,const uint8_t in[512]){
    struct fixture *f=ctx;uint64_t first=f->layout.part[INST_CONTROL].first;
    assert(lba>=first&&lba-first<3);
    f->writes++;
    if(f->fail==1){memcpy(f->bytes[lba-first],in,80);return false;}
    memcpy(f->bytes[lba-first],in,512);return true;
}
static bool flush(void *ctx){struct fixture *f=ctx;f->flushes++;return f->fail!=2;}
static struct iu_io io(struct fixture *f){return (struct iu_io){f,read_sector,write_sector,flush};}
static void setup(struct fixture *f,struct iu_journal *j){
    *f=(struct fixture){0};f->layout.id[0]=99;f->layout.redundant=true;
    for(unsigned i=0;i<INST_ROLES;i++){
        f->layout.part[i].first=UINT64_C(0x100000000)+2048*i;
        f->layout.part[i].sectors=2048;f->layout.part[i].id[0]=(uint8_t)(i+1);
    }
    struct iu_io disk=io(f);
    assert(!iu_open(j,&f->layout,&disk));
    assert(iu_initialize(j,&f->layout,&disk,10));
    assert(j->state.active==0&&j->state.active_build==10&&j->state.sequence==1);
    assert(!iu_initialize(j,&f->layout,&disk,11));
    assert(iu_open(j,&f->layout,&disk)&&j->writable);
}
static void cold(struct fixture *f,struct iu_journal *j){
    struct iu_io disk=io(f);assert(iu_open(j,&f->layout,&disk));
}
static void step(struct fixture *f,struct iu_journal *j,enum iu_action a,uint64_t b){
    unsigned w=f->writes;uint64_t seq=j->state.sequence;
    assert(iu_change(j,a,b));assert(f->writes==w+1);
    cold(f,j);assert(j->state.sequence==seq+1&&j->writable);
}
int main(void){
    struct fixture f;struct iu_journal j;
    setup(&f,&j);
    unsigned w=f.writes;
    uint8_t public_key[32]={1};struct iu_boot_context context,altered_context;
    assert(iu_context_make(&j,false,1,public_key,&context)&&iu_context_match(&j,&context));
    assert(context.build==10&&context.slot==0&&!context.trial&&context.public_key[0]==1);
    altered_context=context;altered_context.data_id[0]^=1;assert(!iu_context_match(&j,&altered_context));
    altered_context=context;altered_context.public_key[0]=0;assert(!iu_context_match(&j,&altered_context));
    altered_context=context;altered_context.parent=0;assert(!iu_context_match(&j,&altered_context));
    altered_context=context;altered_context.sequence++;assert(!iu_context_match(&j,&altered_context));
    assert(!iu_context_make(&j,true,1,public_key,&altered_context));
    assert(!iu_change(&j,IU_PREPARE,10)&&!iu_change(&j,IU_ACCEPT,0)&&
           !iu_change(&j,IU_REVERT,0)&&!iu_change(&j,IU_PUBLISH,1)&&f.writes==w);
    step(&f,&j,IU_PREPARE,11);
    assert(j.state.active==0&&j.state.previous_build==0&&j.state.phase==IU_PREPARING);
    step(&f,&j,IU_PUBLISH,0);
    w=f.writes;
    assert(iu_request_empty(&j));
    f.bytes[2][511]=1;assert(!iu_request_empty(&j));f.bytes[2][511]=0;
    f.fail=3;assert(!iu_request_empty(&j));f.fail=0;
    assert(iu_request_empty(&j)&&f.writes==w);
    step(&f,&j,IU_BEGIN_TRIAL,0);
    assert(!iu_change(&j,IU_BEGIN_TRIAL,0));
    struct iu_boot_ticket ticket,wrong;
    assert(iu_make_ticket(&j,&ticket));
    assert(!iu_context_match(&j,&context));
    assert(iu_context_make(&j,true,1,public_key,&context)&&iu_context_match(&j,&context));
    assert(context.build==11&&context.slot==1&&context.trial);
    altered_context=context;altered_context.build++;assert(!iu_context_match(&j,&altered_context));
    wrong=ticket;wrong.build++;assert(!iu_confirm_ticket(&j,&wrong));
    wrong=ticket;wrong.sequence++;assert(!iu_confirm_ticket(&j,&wrong));
    wrong=ticket;wrong.disk_id[0]^=1;assert(!iu_confirm_ticket(&j,&wrong));
    wrong=ticket;wrong.control_id[0]^=1;assert(!iu_confirm_ticket(&j,&wrong));
    wrong=ticket;wrong.slot^=1;assert(!iu_confirm_ticket(&j,&wrong));
    wrong=ticket;wrong.reserved=1;assert(!iu_confirm_ticket(&j,&wrong));
    assert(iu_confirm_ticket(&j,&ticket));cold(&f,&j);
    assert(!iu_confirm_ticket(&j,&ticket));
    assert(!iu_context_match(&j,&context));
    puts("INSTALLED BOOT CONTEXT PASS: active/trial identity, key shape, foreign disk and stale sequence");
    assert(j.state.active==1&&j.state.active_build==11&&j.state.previous_build==10);
    step(&f,&j,IU_REVERT,0);
    assert(j.state.active==0&&j.state.active_build==10&&j.state.high_build==11);
    assert(!iu_change(&j,IU_PREPARE,11));
    step(&f,&j,IU_PREPARE,12);assert(!j.state.previous_build);
    step(&f,&j,IU_ABORT,0);assert(j.state.active_build==10&&!j.state.previous_build);
    step(&f,&j,IU_PREPARE,13);step(&f,&j,IU_PUBLISH,0);step(&f,&j,IU_BEGIN_TRIAL,0);
    step(&f,&j,IU_ABORT,0);assert(j.state.active_build==10&&j.state.high_build==13);
    for(unsigned fail=1;fail<=3;fail++){
        setup(&f,&j);f.fail=fail;
        assert(!iu_change(&j,IU_PREPARE,11)&&!j.valid&&!j.writable);
        f.fail=0;cold(&f,&j);assert(j.state.active==0&&j.state.active_build==10);
        if(fail==1)assert(!j.writable);
    }
    setup(&f,&j);step(&f,&j,IU_PREPARE,11);step(&f,&j,IU_PUBLISH,0);
    step(&f,&j,IU_BEGIN_TRIAL,0);
    f.bytes[j.copy][0]^=1;cold(&f,&j);
    assert(j.valid&&!j.writable&&j.state.active_build==10&&!iu_change(&j,IU_BEGIN_TRIAL,0));
    f.bytes[j.copy][0]^=1;struct iu_io disk=io(&f);assert(!iu_open(&j,&f.layout,&disk));
    setup(&f,&j);f.layout.redundant=false;cold(&f,&j);assert(!j.writable);
    f.layout.id[0]^=1;disk=io(&f);assert(!iu_open(&j,&f.layout,&disk));
    setup(&f,&j);f.layout.part[INST_DATA].first=f.layout.part[INST_SYSTEM_B].first;
    disk=io(&f);assert(!iu_open(&j,&f.layout,&disk));
    setup(&f,&j);step(&f,&j,IU_PREPARE,11);
    uint8_t stale[512];memcpy(stale,f.bytes[j.copy],512);
    step(&f,&j,IU_PUBLISH,0);step(&f,&j,IU_BEGIN_TRIAL,0);
    step(&f,&j,IU_ACCEPT,0);memcpy(f.bytes[j.copy^1],stale,512);
    disk=io(&f);assert(!iu_open(&j,&f.layout,&disk));
    setup(&f,&j);
    struct iu_import_request req={.name={.parent=1,.length=14},.build=11,.bytes=2048,.digest={1}},got={0};
    memcpy(req.name.name,"Update.supdate",14);
    assert(iu_request_take(&j,&got)==IU_REQ_NONE);
    assert(iu_request_submit(&j,&req)&&!iu_request_submit(&j,&req));
    cold(&f,&j);
    w=f.writes;
    assert(iu_request_peek(&j,&got)==IU_REQ_READY&&got.build==req.build&&f.writes==w);
    assert(iu_request_peek(&j,&got)==IU_REQ_READY&&f.writes==w);
    assert(iu_request_cancel(&j)&&iu_request_peek(&j,&got)==IU_REQ_NONE);
    assert(iu_request_submit(&j,&req));
    assert(iu_request_take(&j,&got)==IU_REQ_READY&&got.build==req.build&&
           got.bytes==req.bytes&&!memcmp(got.digest,req.digest,64)&&
           got.name.length==14&&!memcmp(got.name.name,req.name.name,14));
    assert(iu_request_take(&j,&got)==IU_REQ_NONE);
    assert(iu_request_submit(&j,&req));f.bytes[2][80]^=1;
    assert(iu_request_take(&j,&got)==IU_REQ_INVALID&&iu_request_cancel(&j));
    assert(iu_request_submit(&j,&req));step(&f,&j,IU_PREPARE,12);step(&f,&j,IU_ABORT,0);
    assert(iu_request_take(&j,&got)==IU_REQ_INVALID&&iu_request_cancel(&j));
    assert(!iu_request_submit(&j,&req));
    req.build=13;req.name.name[0]='/';assert(!iu_request_submit(&j,&req));
    req.name.name[0]='U';assert(iu_request_submit(&j,&req));
    f.fail=2;assert(iu_request_take(&j,&got)==IU_REQ_IO&&!j.valid);
    f.fail=0;cold(&f,&j);assert(iu_request_take(&j,&got)==IU_REQ_NONE);
    setup(&f,&j);
    struct iu_view view;
    w=f.writes;
    assert(iu_view_read(&j,&view)&&view.state.active_build==10&&
           view.can_submit&&!view.can_cancel&&view.request_status==IU_REQ_NONE&&f.writes==w);
    req.build=11;
    assert(iu_request_submit(&j,&req));
    w=f.writes;
    assert(iu_view_read(&j,&view)&&!view.can_submit&&view.can_cancel&&
           view.request_status==IU_REQ_READY&&view.request.build==11&&f.writes==w);
    f.bytes[2][80]^=1;
    assert(iu_view_read(&j,&view)&&!view.can_submit&&view.can_cancel&&
           view.request_status==IU_REQ_INVALID&&f.writes==w);
    assert(iu_request_cancel(&j));
    step(&f,&j,IU_PREPARE,11);
    assert(iu_view_read(&j,&view)&&!view.can_submit&&!view.can_cancel&&
           view.state.phase==IU_PREPARING&&view.state.candidate_build==11);
    step(&f,&j,IU_ABORT,0);
    f.layout.redundant=false;cold(&f,&j);
    assert(iu_view_read(&j,&view)&&!view.writable&&!view.can_submit&&!view.can_cancel);
    uint8_t header[512]={0};
    memcpy(header,"STYUPD02",8);
    header[8]=2;header[12]=0x64;header[13]=0x86;
    header[16]=11;header[25]=6;header[32]=1;header[36]=1;header[40]=1;
    struct iu_import_request parsed={0};
    assert(iu_request_from_header(&req.name,header,2048,&parsed)&&
           parsed.build==11&&parsed.bytes==2048&&parsed.digest[0]==1);
    assert(!iu_request_from_header(&req.name,header,2049,&parsed)&&parsed.bytes==2048);
    header[168]=1;assert(!iu_request_from_header(&req.name,header,2048,&parsed));
    header[168]=0;header[36]=2;
    assert(!iu_request_from_header(&req.name,header,2048,&parsed));
    header[36]=1;header[40]=0;
    assert(!iu_request_from_header(&req.name,header,2048,&parsed));
    header[40]=1;req.name.name[0]='/';
    assert(!iu_request_from_header(&req.name,header,2048,&parsed));
    setup(&f,&j);
    assert(iu_context_make(&j,false,1,public_key,&context));
    struct iu_scope scope;
    uint64_t sectors=f.layout.part[INST_DATA].first+f.layout.part[INST_DATA].sectors+33;
    assert(iu_scope_open(&j,&context,sectors,false,&scope));
    for(unsigned i=0;i<INST_ROLES;i++){
        const struct installed_part *p=&f.layout.part[i];
        for(uint64_t n=0;n<p->sectors;n++){
            bool read=i==INST_DATA||i==INST_SYSTEM_B||(i==INST_CONTROL&&n<3);
            assert(iu_scope_allow(&scope,p->first+n,false)==read);
            assert(!iu_scope_allow(&scope,p->first+n,true));
        }
    }
    assert(iu_scope_open(&j,&context,sectors,true,&scope));
    for(unsigned i=0;i<INST_ROLES;i++){
        const struct installed_part *p=&f.layout.part[i];
        for(uint64_t n=0;n<p->sectors;n++)
            assert(iu_scope_allow(&scope,p->first+n,true)==
                   ((i==INST_CONTROL&&n<2)||(i==INST_SYSTEM_B&&n>=2)));
    }
    assert(iu_scope_allow(&scope,0,false)&&!iu_scope_allow(&scope,0,true));
    assert(iu_scope_allow(&scope,sectors-1,false)&&!iu_scope_allow(&scope,sectors-1,true));
    assert(!iu_scope_allow(&scope,sectors,false));
    req.name.name[0]='U';req.build=11;
    assert(iu_request_submit(&j,&req)&&!iu_scope_open(&j,&context,sectors,true,&scope));
    assert(iu_request_cancel(&j));
    step(&f,&j,IU_PREPARE,11);
    assert(!iu_scope_open(&j,&context,sectors,true,&scope));
    step(&f,&j,IU_PUBLISH,0);step(&f,&j,IU_BEGIN_TRIAL,0);
    assert(iu_context_make(&j,true,1,public_key,&context));
    step(&f,&j,IU_ACCEPT,0);
    assert(iu_scope_open(&j,&context,sectors,true,&scope));
    assert(iu_scope_allow(&scope,f.layout.part[INST_SYSTEM_A].first+2,true));
    assert(!iu_scope_allow(&scope,f.layout.part[INST_SYSTEM_B].first+2,true));
    puts("INSTALLED UPDATE SCOPE PASS: full partition sweep, read-only preview, inactive-only stage, pending/busy refusal, slot swap");
    puts("INSTALLED UPDATE HEADER PASS: metadata only, exact size/ABI, canonical header, name refusal");
    puts("INSTALLED UPDATE VIEW PASS: read-only status, request, cancellation, busy and degraded state");
    puts("INSTALLED UPDATE REQUEST PASS: single use, invalid digest/CRC, stale sequence, invalid name, uncertain consume");
    puts("INSTALLED UPDATE JOURNAL PASS: transitions, recovery, foreign disk, torn/flush/readback failures, stale records, protected control bounds");
    return 0;
}
