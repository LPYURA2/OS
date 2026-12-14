#ifndef STYLEOS_STYLE_REVERSE_STORE_170_H
#define STYLEOS_STYLE_REVERSE_STORE_170_H
#include <styleos/style_reverse_journal_169.h>
#include <styleos/accounts_132.h>
/* Trusted supervisor, exclusive unrestricted system volume only.
 * Caller parks all application brokers before widening any mount.
 * Never exposed through IPC. This module does not widen mounts itself.
 * Stable volume identity is supplied by the future authenticated admission
 * layer. CRC detects damage, not hostile offline modification. */
struct rev170_match {uint64_t account,profile;bool found;};
static inline bool rev170_account(void *ctx,const struct ac132_summary *a){
 struct rev170_match *m=ctx;
 if(a->ready&&a->identity.account_id==m->account&&a->identity.profile_id==m->profile)m->found=true;
 return true;
}
static __attribute__((noinline,unused)) enum po64_status rev170_authorize_profile(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,uint64_t account,uint64_t profile){
 if(!fs||!u||!account||!profile)return PO64_INVALID;
 if(fs->namespace_root||fs->namespace_account||fs->namespace_session||!u->ready)return PO64_DENIED;
 const struct usr_session *s=usr_find(u,u->selected_session);
 if(!s||s->state!=USR_ACTIVE||s->account_id!=account)return PO64_DENIED;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 struct rev170_match m={account,profile,false};enum po64_status rc=ac132_scan(fs,at,rev170_account,&m);
 return rc==PO64_OK&&!m.found?PO64_DENIED:rc;
}
static inline enum po64_status rev170_authorize(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r){
 if(!rev169_valid(r))return PO64_INVALID;
 return rev170_authorize_profile(fs,u,at,r->account,r->profile);
}
static inline struct sd64_key rev170_name(uint64_t parent,const char *name){
 struct sd64_key k={.parent=parent};while(name[k.length]){k.name[k.length]=(uint8_t)name[k.length];++k.length;}return k;
}
static inline void rev170_hex(uint8_t *p,uint64_t n){
 const char hex[]="0123456789abcdef";for(unsigned i=0;i<16;++i)p[i]=(uint8_t)hex[(n>>(60-4*i))&15u];
}
static inline enum po64_status rev170_directory(struct po64_service *fs,struct po64_snapshot *at,
 const struct sd64_key *k,bool create,uint64_t *id){
 struct po64_row row;enum po64_status rc=po159_lookup(fs,*at,k,&row);
 if(rc==PO64_END&&create){
  rc=po64_mkdir(fs,*at,k,0);if(rc!=PO64_OK)return rc;
  rc=po64_snapshot(fs,at);if(rc==PO64_OK)rc=po159_lookup(fs,*at,k,&row);
 }
 if(rc!=PO64_OK)return rc;
 if(row.entry.kind!=SD64_DIRECTORY)return PO64_CORRUPT;
 *id=row.entry.target;return PO64_OK;
}
static __attribute__((noinline,unused)) enum po64_status rev170_profile_dir(struct po64_service *fs,struct po64_snapshot *at,
 uint64_t account,uint64_t profile_id,bool create,uint64_t *out){
 uint64_t system,history,profile;struct sd64_key k=rev170_name(1,"System");
 enum po64_status rc=rev170_directory(fs,at,&k,false,&system);if(rc!=PO64_OK)return rc;
 k=rev170_name(system,"Reverse.v1");rc=rev170_directory(fs,at,&k,create,&history);if(rc!=PO64_OK)return rc;
 k=(struct sd64_key){.parent=history,.length=33};rev170_hex(k.name,account);k.name[16]='-';rev170_hex(k.name+17,profile_id);
 rc=rev170_directory(fs,at,&k,create,&profile);if(rc!=PO64_OK)return rc;
 *out=profile;return PO64_OK;
}
static inline enum po64_status rev170_path(struct po64_service *fs,struct po64_snapshot *at,
 const struct rev169_record *r,bool create,struct sd64_key *out){
 uint64_t profile;enum po64_status rc=rev170_profile_dir(fs,at,r->account,r->profile,create,&profile);
 if(rc!=PO64_OK)return rc;
 struct sd64_key k={.parent=profile,.length=16};rev170_hex(k.name,r->id);*out=k;return PO64_OK;
}
/* Retained files live outside the journal directory, so the existing
 * history scanner continues to see only canonical operation records.
 * The key is derived from the authenticated account/profile and record ID,
 * never from a caller-selected protected path. */
static __attribute__((noinline,unused)) enum po64_status reverse_retained_key(
    struct po64_service *fs, struct po64_snapshot *at,
    uint64_t account, uint64_t profile, uint64_t operation,
    bool create, struct sd64_key *out)
{
    uint64_t system, retained, owner;
    struct sd64_key name = rev170_name(1, "System");
    enum po64_status status = rev170_directory(fs, at, &name, false, &system);
    if (status != PO64_OK) {
        return status;
    }
    name = rev170_name(system, "ReverseFiles.v1");
    status = rev170_directory(fs, at, &name, create, &retained);
    if (status != PO64_OK) {
        return status;
    }
    name = (struct sd64_key){.parent = retained, .length = 33};
    rev170_hex(name.name, account);
    name.name[16] = '-';
    rev170_hex(name.name + 17, profile);
    status = rev170_directory(fs, at, &name, create, &owner);
    if (status != PO64_OK) {
        return status;
    }
    *out = (struct sd64_key){.parent = owner, .length = 16};
    rev170_hex(out->name, operation);
    return PO64_OK;
}

struct rev170_buffer {uint8_t bytes[REV169_BYTES];size_t seen;};
static inline bool rev170_sink(void *ctx,uint64_t at,const uint8_t *p,size_t n){
 struct rev170_buffer *b=ctx;if(at!=b->seen||at>REV169_BYTES||n>REV169_BYTES-at)return false;
 for(size_t i=0;i<n;++i)b->bytes[at+i]=p[i];
 b->seen+=n;return true;
}
static inline bool rev170_source(void *ctx,uint64_t at,uint8_t *p,size_t n){
 const uint8_t *b=ctx;if(at>REV169_BYTES||n>REV169_BYTES-at)return false;
 for(size_t i=0;i<n;++i)p[i]=b[at+i];
 return true;
}
static inline bool rev170_same(const struct rev169_record *a,const struct rev169_record *b){
 return a->id==b->id&&a->account==b->account&&a->profile==b->profile&&a->volume_hi==b->volume_hi&&
 a->volume_lo==b->volume_lo&&a->object==b->object&&a->revision==b->revision&&a->bytes==b->bytes&&
 a->created_at==b->created_at&&
 !sd64_compare(&a->before,&b->before)&&!sd64_compare(&a->after,&b->after);
}
static __attribute__((noinline,unused)) enum po64_status rev170_read_row(struct po64_service *fs,struct po64_snapshot at,
 const struct po64_row *row,struct rev169_record *out){
 if(row->entry.kind!=SD64_FILE||row->bytes!=REV169_BYTES)return PO64_CORRUPT;
 struct rev170_buffer b={0};enum po64_status rc=po132_read_record(fs,at,row,rev170_sink,&b);
 if(rc!=PO64_OK)return rc;
 return b.seen==REV169_BYTES&&rev169_decode(b.bytes,sizeof b.bytes,out)?PO64_OK:PO64_CORRUPT;
}
/* Read by exact immutable operation identity, never an arbitrary path. */
static __attribute__((noinline,unused)) enum po64_status rev170_load(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *identity,struct rev169_record *out){
 if(!out)return PO64_INVALID;
 enum po64_status rc=rev170_authorize(fs,u,at,identity);if(rc!=PO64_OK)return rc;
 struct sd64_key k;rc=rev170_path(fs,&at,identity,false,&k);if(rc!=PO64_OK)return rc;
 struct po64_row row;rc=po159_lookup(fs,at,&k,&row);if(rc!=PO64_OK)return rc;
 struct rev169_record r;rc=rev170_read_row(fs,at,&row,&r);if(rc!=PO64_OK)return rc;
 if(!rev170_same(identity,&r))return PO64_STALE;
 *out=r;return PO64_OK;
}
/* expected=0 is create-only INTENT or BARRIER; updates require the exact previous
 * phase and immutable identity. One atomic StyleFS file publication per
 * transition. No automatic retry of an uncertain write. */
static __attribute__((noinline,unused)) enum po64_status rev170_save(struct po64_service *fs,const struct usr_runtime *u,
 struct po64_snapshot at,const struct rev169_record *r,enum rev169_phase expected){
 if (!rev169_valid(r) ||
     (!expected ? (r->phase != REV169_INTENT && r->phase != REV169_BARRIER &&
                    r->phase != REV169_CLEAR && r->phase != REV169_EXPIRE)
                : !rev169_transition(expected, r->phase))) {
     return PO64_INVALID;
 }
 enum po64_status rc=rev170_authorize(fs,u,at,r);if(rc!=PO64_OK)return rc;
 if(!fs->writable)return PO64_DENIED;
 uint8_t wire[REV169_BYTES];if(!rev169_encode(r,wire,sizeof wire))return PO64_INVALID;
 struct sd64_key k;rc=rev170_path(fs,&at,r,!expected,&k);if(rc!=PO64_OK)return rc;
 struct po64_row row;rc=po159_lookup(fs,at,&k,&row);
 if(!expected){
  if(rc==PO64_OK)return PO64_DENIED;
  if(rc!=PO64_END)return rc;
  /* po64_create_file requires a non-null disjoint publication receipt. */
  return po64_create_file(fs,at,&k,sizeof wire,rev170_source,wire,&row);
 }
 if(rc!=PO64_OK)return rc;
 struct rev169_record old;rc=rev170_read_row(fs,at,&row,&old);if(rc!=PO64_OK)return rc;
 if(!rev170_same(r,&old)||old.phase!=expected)return PO64_STALE;
 const uint64_t principal=UINT64_C(0x5300000000000170);uint64_t token;
 rc=po64_grant_access(fs,principal,&k,row.entry.target,row.revision,PO64_WRITE,&token);
 if(rc!=PO64_OK)return rc;
 rc=po64_write(fs,principal,token,sizeof wire,rev170_source,wire);
 if(rc!=PO64_OK)(void)po64_revoke(fs,principal,token);
 return rc;
}
#endif
