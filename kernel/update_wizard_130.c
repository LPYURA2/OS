#include <styleos/update_wizard_130.h>

void uw_reset(struct uw_state *s){if(s)*s=(struct uw_state){.screen=UW_SOURCE};}
static bool failed(struct uw_state *s,enum uw_failure reason){
    s->failure=reason;s->screen=UW_FAILED;return false;
}
bool uw_verify(struct uw_state *s,struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
               const struct sd64_key *name,const uint8_t key[32],uint8_t *scratch,size_t capacity){
    if(!s||s->screen!=UW_SOURCE)return false;
    struct installed_disk d;struct iu_journal j;struct iu_import_request r;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE)
        return failed(s,UW_VERIFY_FAILED);
    struct iu_import_request pending;
    if(iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_VERIFY_FAILED);
    s->active_build=j.state.active_build;
    if(!ig_preview(w,io,sectors,name,key,scratch,capacity,&r))
        return failed(s,UW_VERIFY_FAILED);
    s->selected=r;s->screen=UW_VERIFY;return true;
}
bool uw_next(struct uw_state *s){
    if(!s||s->screen!=UW_VERIFY)return false;
    s->screen=UW_CHANGES;return true;
}
bool uw_back(struct uw_state *s){
    if(!s)return false;
    if(s->screen==UW_CHANGES){s->screen=UW_VERIFY;return true;}
    if(s->screen==UW_VERIFY||s->screen==UW_FAILED){uw_reset(s);return true;}
    return false;
}
struct progress {struct uw_state *state;ig_observe observe;void *context;};
static void completed(void *ctx,enum ig_progress phase){
    struct progress *p=ctx;
    p->state->completed=phase;
    if(p->observe)p->observe(p->context,phase);
}
bool uw_prepare(struct uw_state *s,struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                const uint8_t key[32],uint8_t *scratch,size_t capacity,ig_observe observe,void *context){
    if(!s||s->screen!=UW_CHANGES)return false;
    struct installed_disk d;struct iu_journal j;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE||
       j.state.active_build!=s->active_build)
        return failed(s,UW_PREPARE_FAILED);
    struct iu_import_request pending;
    if(iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_PROGRESS;
    struct progress p={s,observe,context};
    if(!ig_import_progress(w,io,sectors,&s->selected,key,scratch,capacity,completed,&p)||
       s->completed!=IG_PUBLISHED||!iu_open(&j,&d,io)||!j.writable||
       j.state.phase!=IU_STAGED||j.state.active_build!=s->active_build||
       j.state.candidate_build!=s->selected.build)
        return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_READY;return true;
}
