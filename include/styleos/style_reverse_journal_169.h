#ifndef STYLEOS_STYLE_REVERSE_JOURNAL_169_H
#define STYLEOS_STYLE_REVERSE_JOURNAL_169_H
#include <styleos/style_reverse_133.h>
/* Stable, versioned record for the same-volume regular-file provider.
 * Supervisor only. No raw struct/pointer, mount, epoch, session or grant
 * is serialized. Volume identity must be authenticated by a future
 * durable volume admission layer; these opaque bits are NOT a credential.
 * CRC detects accidental damage only. Protected storage and ordered durable
 * publication are separate requirements. No write or recovery replay here. */
enum { REV169_BYTES=624 };
enum rev169_phase { REV169_INTENT=1,REV169_COMMITTED,REV169_UNDO_INTENT,
 REV169_UNDONE,REV169_CANCELLED,REV169_UNCERTAIN,REV169_BARRIER,REV169_CLEAR,
 REV169_EXPIRE };
struct rev169_record {
 uint64_t id,account,profile,volume_hi,volume_lo,object,revision,bytes;
 enum rev169_phase phase;
 struct sd64_key before,after;
 /* Trusted creation time in UTC seconds; zero means unknown (v1). */
 uint64_t created_at;
};
enum rev169_position { REV169_CONFLICT=0,REV169_AT_BEFORE,REV169_AT_AFTER };
static inline void rev169_put(uint8_t *p,uint64_t v,unsigned n){
 for(unsigned i=0;i<n;++i)p[i]=(uint8_t)(v>>(i*8));
}
static inline uint64_t rev169_get(const uint8_t *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;++i)v|=(uint64_t)p[i]<<(i*8);return v;
}
static inline uint32_t rev169_crc(const uint8_t *p,size_t n){
 uint32_t c=UINT32_MAX;
 for(size_t i=0;i<n;++i){c^=p[i];for(unsigned j=0;j<8;++j)c=(c>>1)^((0u-(c&1u))&UINT32_C(0xedb88320));}
 return ~c;
}
/* A barrier has no file identity or path. It records a boundary, not a
 * reversible operation. Its canonical zero fields prevent confusing it
 * with a damaged file record. Older readers reject this new phase. */
static inline bool reverse_empty_key(const struct sd64_key *key)
{
    if (key->parent || key->length) {
        return false;
    }
    for (unsigned i = 0; i < SD64_NAME; ++i) {
        if (key->name[i]) {
            return false;
        }
    }
    return true;
}

static inline bool rev169_valid(const struct rev169_record *r)
{
    if (!r || !r->id || !r->account || !r->profile ||
        (!r->volume_hi && !r->volume_lo)) {
        return false;
    }
    /* EXPIRE is an append-only prefix boundary. The object slot holds
     * the last retired operation ID, not a file identity. It is always
     * dated, so older journal readers refuse rather than misinterpret it. */
    if (r->phase == REV169_EXPIRE) {
        return r->created_at && r->object && r->object < r->id &&
               !r->revision && !r->bytes && reverse_empty_key(&r->before) &&
               reverse_empty_key(&r->after);
    }
    if (r->phase == REV169_BARRIER || r->phase == REV169_CLEAR) {
        return !r->object && !r->revision && !r->bytes &&
               reverse_empty_key(&r->before) && reverse_empty_key(&r->after);
    }
    return r->object > 1 && r->revision &&
           r->phase >= REV169_INTENT && r->phase <= REV169_UNCERTAIN &&
           sd64_key_valid(&r->before) && sd64_key_valid(&r->after) &&
           !po134_stage_name(&r->before) && !po134_stage_name(&r->after) &&
           sd64_compare(&r->before, &r->after) != 0;
}
static inline void rev169_key_put(uint8_t *p,const struct sd64_key *k){
 rev169_put(p,k->parent,8);rev169_put(p+8,k->length,2);
 for(unsigned i=0;i<SD64_NAME;++i)p[10+i]=k->name[i];
}
static inline void rev169_key_get(const uint8_t *p,struct sd64_key *k){
 *k=(struct sd64_key){.parent=rev169_get(p,8),.length=(uint16_t)rev169_get(p+8,2)};
 for(unsigned i=0;i<SD64_NAME;++i)k->name[i]=p[10+i];
}
static __attribute__((noinline,unused)) bool rev169_encode(const struct rev169_record *r,uint8_t *out,size_t n){
 if(!out||n!=REV169_BYTES||!rev169_valid(r))return false;
 uint8_t wire[REV169_BYTES]={0};
 const char *magic = r->created_at ? "STYREV02" : "STYREV01";
 for (unsigned i = 0; i < 8; ++i) wire[i] = (uint8_t)magic[i];
 const uint64_t fields[]={r->id,r->account,r->profile,r->volume_hi,r->volume_lo,r->object,r->revision,r->bytes};
 for(unsigned i=0;i<8;++i)rev169_put(wire+8+8*i,fields[i],8);
 wire[72]=(uint8_t)r->phase;
 rev169_key_put(wire+80,&r->before);rev169_key_put(wire+345,&r->after);
 /* v2 occupies eight previously reserved bytes without changing record size.
  * Unknown dates retain the exact v1 encoding. Older readers reject v2. */
 rev169_put(wire + 610, r->created_at, 8);
 rev169_put(wire+620,rev169_crc(wire,620),4);
 for(size_t i=0;i<n;++i)out[i]=wire[i];
 return true;
}
static __attribute__((noinline,unused)) bool rev169_decode(const uint8_t *wire,size_t n,struct rev169_record *out){
 if(!wire||!out||n!=REV169_BYTES)return false;
 const char prefix[] = "STYREV0";
 for (unsigned i = 0; i < 7; ++i) {
     if (wire[i] != (uint8_t)prefix[i]) return false;
 }
 if (wire[7] != '1' && wire[7] != '2') return false;
 if(rev169_get(wire+620,4)!=rev169_crc(wire,620))return false;
 for(unsigned i=73;i<80;++i)if(wire[i])return false;
 const uint64_t created_at = rev169_get(wire + 610, 8);
 if (wire[618] || wire[619] ||
     (wire[7] == '1' && created_at) ||
     (wire[7] == '2' && !created_at)) return false;
 struct rev169_record r={.id=rev169_get(wire+8,8),.account=rev169_get(wire+16,8),
  .profile=rev169_get(wire+24,8),.volume_hi=rev169_get(wire+32,8),.volume_lo=rev169_get(wire+40,8),
  .object=rev169_get(wire+48,8),.revision=rev169_get(wire+56,8),.bytes=rev169_get(wire+64,8),
  .phase=(enum rev169_phase)wire[72], .created_at=created_at};
 rev169_key_get(wire+80,&r.before);rev169_key_get(wire+345,&r.after);
 if(!rev169_valid(&r))return false;
 *out=r;return true;
}
/* Only a legal next phase of the same immutable operation is admitted.
 * UNCERTAIN is terminal until an explicitly designed reconciliation path. */
static inline bool rev169_transition(enum rev169_phase from,enum rev169_phase to){
 switch(from){
 case REV169_INTENT:return to==REV169_COMMITTED||to==REV169_CANCELLED||to==REV169_UNCERTAIN;
 case REV169_COMMITTED:return to==REV169_UNDO_INTENT;
 case REV169_UNDO_INTENT:return to==REV169_UNDONE||to==REV169_COMMITTED||to==REV169_UNCERTAIN;
 default:return false;
 }
}
static inline bool rev169_exact(const struct rev169_record *r,const struct po64_row *row,const struct sd64_key *k){
 return row->entry.kind==SD64_FILE&&row->entry.target==r->object&&row->revision==r->revision&&
  row->bytes==r->bytes&&!sd64_compare(&row->entry.key,k);
}
/* Inspect a freshly authenticated profile and externally admitted stable
 * volume identity. Absence of one exact path is required; any replacement,
 * conflicting object or changed revision remains a conflict. Observation
 * is NOT proof that this particular journal transaction was committed.
 * No writes, no retry, no grants and no automatic phase transition. */
static inline enum po64_status rev169_observe(const struct rev169_record *r,struct po64_service *fs,
 const struct usr_runtime *u,uint64_t volume_hi,uint64_t volume_lo,enum rev169_position *out){
 if(!out||!rev169_valid(r)||(r->phase==REV169_BARRIER||r->phase==REV169_CLEAR||r->phase==REV169_EXPIRE))return PO64_INVALID;
 if(volume_hi!=r->volume_hi||volume_lo!=r->volume_lo)return PO64_STALE;
 struct sp133_catalog_binding a;enum po64_status rc=sp133_catalog_bind(fs,u,&a);if(rc!=PO64_OK)return rc;
 if(a.account!=r->account||a.profile!=r->profile)return PO64_DENIED;
 struct po64_snapshot at;rc=po64_snapshot(fs,&at);if(rc!=PO64_OK)return rc;
 struct po64_row before,after;
 enum po64_status b=po159_lookup(fs,at,&r->before,&before);
 if(b!=PO64_OK&&b!=PO64_END)return b;
 enum po64_status d=po159_lookup(fs,at,&r->after,&after);
 if(d!=PO64_OK&&d!=PO64_END)return d;
 if(!po64_snapshot_available(fs,at))return PO64_STALE;
 enum rev169_position p=REV169_CONFLICT;
 if(b==PO64_OK&&d==PO64_END&&rev169_exact(r,&before,&r->before))p=REV169_AT_BEFORE;
 if(d==PO64_OK&&b==PO64_END&&rev169_exact(r,&after,&r->after))p=REV169_AT_AFTER;
 *out=p;return PO64_OK;
}
#endif
