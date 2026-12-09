#include "styleos/paging.h"
#include <stdbool.h>

/* These constructors only write the admitted, caller-owned table array. They
 * never allocate RAM, publish a hardware register, or infer PA from a pointer.
 * The caller establishes the relationship between tables and tables_pa. */
#define PG_VA_LIMIT (UINT64_C(1) << 47)
#define PG_NX (UINT64_C(1) << 63)
#define PG_ARM_PXN (UINT64_C(1) << 53)
#define PG_ARM_UXN (UINT64_C(1) << 54)

static uint64_t address_mask(const struct pg_plan *p)
{
    return ((UINT64_C(1) << p->pa_bits) - 1u) & ~UINT64_C(4095);
}

static int overlap(uint64_t a, uint64_t bytes, uint64_t b, uint64_t other)
{
    /* Every addition here has already passed plan validation. */
    return a < b + other && b < a + bytes;
}

/* The inline plan remains the historical ABI. An explicit vector supplies
 * a separate, caller-owned mapping list for future dynamic root planners. */
static enum pg_error vector_check(const struct pg_mapping *maps,size_t count)
{
    if (!count) return PG_CAPACITY;
    if (!maps || (uintptr_t)maps % _Alignof(struct pg_mapping)) return PG_ARGUMENT;
    if (count > SIZE_MAX / sizeof *maps || count * sizeof *maps > UINTPTR_MAX - (uintptr_t)maps)
        return PG_OVERFLOW;
    return PG_OK;
}
static const struct pg_mapping *at(const struct pg_plan *p,const struct pg_mapping *maps,size_t i){return p?pg_plan_map(p,i):&maps[i];}
static enum pg_error validate(const struct pg_plan *p,bool sized,
                              const struct pg_mapping *maps,size_t count,bool vector)
{
    if (!p || (uintptr_t)p % _Alignof(struct pg_plan)) return PG_ARGUMENT;
    if (sizeof *p > UINTPTR_MAX - (uintptr_t)p) return PG_OVERFLOW;
    if (p->arch != PG_X86 && p->arch != PG_ARM) return PG_ARGUMENT;
    if (p->pa_bits < 32 || p->pa_bits > (p->arch == PG_X86 ? 52u : 48u))
        return PG_WIDTH;
    if (!p->tables || !p->tables_pa) return PG_ARGUMENT;
    if (!p->capacity || p->capacity > SIZE_MAX / PG_PAGE ||
        ((!sized || p->arch != PG_X86) && p->capacity > PG_TABLE_PAGES)) return PG_CAPACITY;
    if (((uintptr_t)p->tables | p->tables_pa) & (PG_PAGE - 1u))
        return PG_ALIGNMENT;
    const uint64_t table_bytes = p->capacity * (uint64_t)PG_PAGE;
    if (table_bytes > UINT64_MAX - p->tables_pa ||
        table_bytes > UINTPTR_MAX - (uintptr_t)p->tables) return PG_OVERFLOW;
    if ((uintptr_t)p < (uintptr_t)p->tables + table_bytes &&
        (uintptr_t)p->tables < (uintptr_t)p + sizeof *p) return PG_CONTEXT;
    const uint64_t pa_limit = UINT64_C(1) << p->pa_bits;
    if (p->tables_pa + table_bytes > pa_limit) return PG_WIDTH;
    if (vector) {
        if (!sized || p->arch != PG_X86 || p->count) return PG_ARGUMENT;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
        if(p->large_count||p->large_prefix||p->ordinary_count||p->ordinary_prefix)return PG_ARGUMENT;
#endif
        enum pg_error error=vector_check(maps,count);
        if(error!=PG_OK)return error;
        if ((uintptr_t)maps < (uintptr_t)p->tables + table_bytes &&
            (uintptr_t)p->tables < (uintptr_t)maps + count * sizeof *maps) return PG_CONTEXT;
    } else {
        count=pg_plan_count(p);
        if (!p->count || !count) return PG_CAPACITY;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
        if(p->large_count){
            if(!sized||p->arch!=PG_X86)return PG_ARGUMENT;
            const uintptr_t a=(uintptr_t)p->large_prefix,b=(uintptr_t)p->tables;
            size_t bytes=p->large_count*sizeof *p->large_prefix;
            if((a<b+table_bytes&&b<a+bytes)||overlap(a,bytes,(uintptr_t)p,sizeof *p))return PG_CONTEXT;
            for(size_t i=0;i<p->large_count;i++)if(p->large_prefix[i].flags!=(PG_WRITE|PG_KERNEL_LARGE))return PG_RIGHTS;
        }
        if(p->ordinary_count){
            if(!sized||p->arch!=PG_X86)return PG_ARGUMENT;
            const uintptr_t a=(uintptr_t)p->ordinary_prefix,b=(uintptr_t)p->tables;
            const size_t bytes=p->ordinary_count*sizeof *p->ordinary_prefix;
            if(overlap(a,bytes,b,table_bytes)||overlap(a,bytes,(uintptr_t)p,sizeof *p)||
               (p->large_count&&overlap(a,bytes,(uintptr_t)p->large_prefix,p->large_count*sizeof *p->large_prefix)))return PG_CONTEXT;
            for(size_t i=0;i<p->ordinary_count;i++)if(p->ordinary_prefix[i].flags&PG_KERNEL_LARGE)return PG_RIGHTS;
        }
#endif
    }
    if (p->probe & (PG_PAGE - 1u)) return PG_ALIGNMENT;
    if (p->probe >= PG_VA_LIMIT) return PG_RANGE;

    for (size_t i = 0; i < count; ++i) {
        const struct pg_mapping *m = at(vector?0:p,maps,i);
        if (!m->bytes) return PG_RANGE;
        if ((m->va | m->pa | m->bytes) & (PG_PAGE - 1u))
            return PG_ALIGNMENT;
        if (m->bytes > UINT64_MAX - m->va ||
            m->bytes > UINT64_MAX - m->pa) return PG_OVERFLOW;
        if (m->va >= PG_VA_LIMIT || m->va + m->bytes > PG_VA_LIMIT)
            return PG_RANGE;
        if (m->pa + m->bytes > pa_limit) return PG_WIDTH;
        if (m->flags & ~(PG_WRITE | PG_EXEC | PG_DEVICE | PG_KERNEL_LARGE)) return PG_RIGHTS;
        if (m->flags & PG_KERNEL_LARGE) {
            if (p->arch != PG_X86 || m->flags != (PG_WRITE | PG_KERNEL_LARGE) || m->va != m->pa) return PG_RIGHTS;
            if ((m->va | m->bytes) & (PG_LARGE_PAGE-1)) return PG_ALIGNMENT;
            if (m->pa < PG_LARGE_PAGE) return PG_RANGE;
        }
        /* No x86 device-memory profile is claimed without validating PAT.
         * COM1 needs no memory mapping. ARM has an explicit MAIR slot. */
        if ((m->flags & PG_DEVICE) &&
            (p->arch == PG_X86 || (m->flags & PG_EXEC))) return PG_RIGHTS;
        if (m->va <= p->probe && p->probe < m->va + m->bytes)
            return PG_PROBE_MAPPED;
        for (size_t n = 0; n < i; ++n) {
            const struct pg_mapping *owner = at(vector?0:p,maps,n);
            if (overlap(m->va, m->bytes, owner->va, owner->bytes))
                return PG_CONFLICT;
            if (overlap(m->pa, m->bytes, owner->pa, owner->bytes) &&
                (((m->flags | owner->flags) & PG_KERNEL_LARGE) || ((m->flags ^ owner->flags) & (PG_WRITE | PG_DEVICE)) ||
                 ((m->flags & PG_EXEC) && !(owner->flags & PG_EXEC))))
                return PG_RIGHTS;
        }
    }
    return PG_OK;
}

static uint64_t leaf_bits(enum pg_arch arch, unsigned flags)
{
    if (arch == PG_X86)
        return UINT64_C(1) | ((flags & PG_WRITE) ? UINT64_C(2) : 0) |
               ((flags & PG_EXEC) ? 0 : PG_NX);
    /* EL1 only, AF pre-set. Normal-NC is MAIR[0]=0x44, inner-shareable;
     * Device-nGnRnE is MAIR[1]=0, outer-shareable. User execution is denied. */
    return UINT64_C(3) | ((flags & PG_DEVICE) ? UINT64_C(4) : 0) |
           ((flags & PG_WRITE) ? 0 : UINT64_C(128)) |
           ((flags & PG_DEVICE) ? UINT64_C(512) : UINT64_C(768)) |
           UINT64_C(1024) | PG_ARM_UXN |
           ((flags & PG_EXEC) ? 0 : PG_ARM_PXN);
}

static struct pg_result refused(enum pg_error error)
{
    /* A failed attempt, including exhausted scratch tables, can never be
     * mistaken for a root that is ready for the architecture to activate. */
    return (struct pg_result){0, 0, error};
}

static size_t demand(const struct pg_plan *p,const struct pg_mapping *maps,size_t count){
    if(p){if(!count)return 0;}else if(vector_check(maps,count)!=PG_OK)return 0;
    for(size_t i=0;i<count;i++){
        const struct pg_mapping *m=at(p,maps,i);
        if(!m->bytes||m->va>=PG_VA_LIMIT||m->bytes>PG_VA_LIMIT-m->va||((m->va|m->bytes)&(PG_PAGE-1))||
           ((m->flags&PG_KERNEL_LARGE)&&((m->va|m->bytes)&(PG_LARGE_PAGE-1))))return 0;
        for(size_t j=0;j<i;j++)if(overlap(m->va,m->bytes,at(p,maps,j)->va,at(p,maps,j)->bytes))return 0;
    }
    /* Disjoint VA ranges can share only the first or last prefix of a
     * given range. Count each prefix once in input order without allocating
     * an array, even when a mapping spans many entire GiB prefixes. */
    size_t total=1;
    for(unsigned shift=39;shift>=21;shift-=9){
        for(size_t i=0;i<count;i++){
            const struct pg_mapping *m=at(p,maps,i);
            if(shift==21&&(m->flags&PG_KERNEL_LARGE))continue;
            uint64_t lo=m->va>>shift,hi=(m->va+m->bytes-1)>>shift;
            bool first=false,last=false;
            for(size_t j=0;j<i;j++){
                const struct pg_mapping *old=at(p,maps,j);
                if(shift==21&&(old->flags&PG_KERNEL_LARGE))continue;
                uint64_t a=old->va>>shift,b=(old->va+old->bytes-1)>>shift;
                if(a<=lo&&lo<=b)first=true;
                if(a<=hi&&hi<=b)last=true;
            }
            uint64_t add=hi-lo+1-(first?1u:0u)-(lo!=hi&&last?1u:0u);
            if(add>SIZE_MAX-total)return 0;
            total+=(size_t)add;
        }
    }
    return total;
}
size_t pg_x64_table_demand_vector(const struct pg_mapping *maps,size_t count){return demand(0,maps,count);}
size_t pg_x64_table_demand(const struct pg_plan *p){
    if(!p||p->arch!=PG_X86||!p->count)return 0;
    return demand(p,0,pg_plan_count(p));
}

/* For each occupied prefix, its first touch in mapping order must link to
 * the next builder index. Earlier maps (including partial prefixes) share
 * only that prefix. Iterate by the lowest ancestor span (2 MiB or 1 GiB).
 * The complete leaf walk separately rejects extra links. */
static bool table_order(const struct pg_plan *p,size_t used,const struct pg_mapping *maps,size_t count,bool vector){
    if(validate(p,true,maps,count,vector)!=PG_OK||p->arch!=PG_X86||!used||used>p->capacity)return false;
    if(!vector)count=pg_plan_count(p);
    if(demand(vector?0:p,maps,count)!=used)return false;
    const uint64_t mask=address_mask(p);
    size_t next=1;
    for(size_t i=0;i<count;i++){
        const struct pg_mapping *m=at(vector?0:p,maps,i);
        const unsigned levels=(m->flags&PG_KERNEL_LARGE)?2u:3u;
        const uint64_t end=m->va+m->bytes,span=UINT64_C(1)<<(levels==2?30:21);
        uint64_t prev=m->va;
        for(uint64_t va=m->va;va<end;){
            size_t t=0;
            for(unsigned l=0;l<levels;l++){
                unsigned shift=39u-9u*l;
                uint64_t prefix=va>>shift;
                bool fresh=va==m->va||(prev>>shift)!=prefix;
                for(size_t j=0;fresh&&j<i;j++){
                    const struct pg_mapping *old=at(vector?0:p,maps,j);
                    if(shift==21&&(old->flags&PG_KERNEL_LARGE))continue;
                    if((old->va>>shift)<=prefix&&prefix<=((old->va+old->bytes-1)>>shift))fresh=false;
                }
                uint64_t e=p->tables[t][prefix&511u],pa=e&mask;
                if((e&~(mask|UINT64_C(36)))!=3u||pa<p->tables_pa||pa-p->tables_pa>=used*UINT64_C(4096))return false;
                t=(size_t)((pa-p->tables_pa)/PG_PAGE);
                if(fresh){if(t!=next)return false;next++;}
                else if(!t||t>=next)return false;
            }
            prev=va;va=(va&~(span-1))+span;
        }
    }
    return next==used;
}

bool pg_x64_table_order(const struct pg_plan *p,size_t used){return table_order(p,used,0,0,false);}
bool pg_x64_table_order_vector(const struct pg_plan *p,const struct pg_mapping *maps,size_t count,size_t used){return table_order(p,used,maps,count,true);}

static struct pg_result build(const struct pg_plan *p,bool sized,const struct pg_mapping *maps,size_t count,bool vector)
{
    enum pg_error error = validate(p,sized,maps,count,vector);
    if (error != PG_OK) return refused(error);
    if(!vector)count=pg_plan_count(p);
    for (size_t i = 0; i < p->capacity; ++i)
        for (size_t n = 0; n < 512; ++n) p->tables[i][n] = 0;
    size_t used = 1;
    const uint64_t mask = address_mask(p);
    for (size_t i = 0; i < count; ++i) {
        const struct pg_mapping *m = at(vector?0:p,maps,i);
        const bool large = (m->flags & PG_KERNEL_LARGE) != 0;
        const uint64_t step = large ? PG_LARGE_PAGE : PG_PAGE;
        for (uint64_t offset = 0; offset < m->bytes; offset += step) {
            const uint64_t va = m->va + offset;
            size_t table = 0;
            for (unsigned level = 0; level < (large ? 2u : 3u); ++level) {
                const unsigned shift = 39u - level * 9u;
                const size_t index = (size_t)((va >> shift) & 511u);
                uint64_t entry = p->tables[table][index];
                if (!entry) {
                    if (used == p->capacity) return refused(PG_CAPACITY);
                    const uint64_t child = p->tables_pa + used * PG_PAGE;
                    p->tables[table][index] = child | UINT64_C(3);
                    table = used++;
                } else {
                    /* Only builder-owned descriptors can exist at this point. */
                    const uint64_t child = entry & mask;
                    if ((entry & ~mask) != UINT64_C(3) || child < p->tables_pa ||
                        child - p->tables_pa >= used * PG_PAGE)
                        return refused(PG_CONTEXT);
                    table = (size_t)((child - p->tables_pa) / PG_PAGE);
                }
            }
            const size_t index = (size_t)((va >> (large ? 21 : 12)) & 511u);
            if (p->tables[table][index]) return refused(PG_CONFLICT);
            p->tables[table][index] = (m->pa + offset) |
                                     leaf_bits(p->arch, m->flags) | (large ? UINT64_C(128) : 0);
        }
    }
    return (struct pg_result){p->tables_pa, used, PG_OK};
}

struct pg_result pg_build(const struct pg_plan *p){return build(p,false,0,0,false);}
struct pg_result pg_build_sized(const struct pg_plan *p){return build(p,true,0,0,false);}

struct pg_result pg_build_sized_vector(const struct pg_plan *p,const struct pg_mapping *maps,size_t count){return build(p,true,maps,count,true);}

static enum pg_error lookup(const struct pg_plan *p, uint64_t va,
                            struct pg_lookup *out,bool sized,const struct pg_mapping *maps,size_t count,bool vector)
{
    if (!out) return PG_ARGUMENT;
    enum pg_error error = validate(p,sized,maps,count,vector);
    if (error != PG_OK) return error;
    if(!vector)count=pg_plan_count(p);
    if (va >= PG_VA_LIMIT) return PG_RANGE;
    const uint64_t mask = address_mask(p);
    size_t table = 0, visited[4] = {0};
    for (unsigned level = 0; level < 4; ++level) {
        const unsigned shift = 39u - level * 9u;
        uint64_t entry = p->tables[table][(va >> shift) & 511u];
        if (!(entry & 1u)) return PG_RANGE;
        if (p->arch == PG_X86 && level == 2 && (entry & 128u)) {
            const uint64_t base = entry & mask & ~(PG_LARGE_PAGE-1);
            for (size_t i=0;i<count;i++) {
                const struct pg_mapping *m=at(vector?0:p,maps,i);
                if (m->flags!=(PG_WRITE|PG_KERNEL_LARGE) || va<m->va || va-m->va>=m->bytes) continue;
                uint64_t expected=m->pa+((va-m->va)&~(PG_LARGE_PAGE-1));
                if ((entry&~UINT64_C(96))!=(expected|PG_NX|UINT64_C(131)) || base!=expected) return PG_RIGHTS;
                *out=(struct pg_lookup){base|(va&(PG_LARGE_PAGE-1)),PG_WRITE|PG_KERNEL_LARGE};return PG_OK;
            }
            return PG_RIGHTS;
        }
        if (level != 3) {
            /* x86 hardware may set Accessed on a non-leaf entry. No user,
             * huge-page, NX-table or other permissions are constructed. */
            const uint64_t mutable_bits = p->arch == PG_X86 ? UINT64_C(32) : 0;
            if ((entry & ~(mask | mutable_bits)) != UINT64_C(3))
                return PG_RIGHTS;
            const uint64_t child = entry & mask;
            if (child < p->tables_pa ||
                child - p->tables_pa >= p->capacity * (uint64_t)PG_PAGE)
                return PG_CONTEXT;
            table = (size_t)((child - p->tables_pa) / PG_PAGE);
            for (unsigned n = 0; n <= level; ++n)
                if (visited[n] == table) return PG_CONTEXT;
            visited[level + 1] = table;
            continue;
        }
        unsigned flags;
        if (p->arch == PG_X86) {
            flags = ((entry & 2u) ? PG_WRITE : 0) |
                    ((entry & PG_NX) ? 0 : PG_EXEC);
            /* Accessed and Dirty are the only mutable leaf bits. */
            if ((entry & ~(mask | UINT64_C(96))) != leaf_bits(p->arch, flags))
                return PG_RIGHTS;
        } else {
            flags = ((entry & UINT64_C(192)) == 0 ? PG_WRITE : 0) |
                    ((entry & PG_ARM_PXN) ? 0 : PG_EXEC) |
                    ((entry & UINT64_C(28)) == 4 ? PG_DEVICE : 0);
            if ((flags & PG_DEVICE) && (flags & PG_EXEC)) return PG_RIGHTS;
            if ((entry & ~mask) != leaf_bits(p->arch, flags)) return PG_RIGHTS;
        }
        *out = (struct pg_lookup){(entry & mask) | (va & (PG_PAGE - 1u)), flags};
        return PG_OK;
    }
    return PG_CONTEXT;
}

enum pg_error pg_lookup(const struct pg_plan *p,uint64_t va,struct pg_lookup *out){return lookup(p,va,out,false,0,0,false);}
enum pg_error pg_lookup_sized(const struct pg_plan *p,uint64_t va,struct pg_lookup *out){return lookup(p,va,out,true,0,0,false);}

enum pg_error pg_lookup_sized_vector(const struct pg_plan *p,const struct pg_mapping *maps,size_t count,uint64_t va,struct pg_lookup *out){return lookup(p,va,out,true,maps,count,true);}

const char *pg_error_name(enum pg_error error)
{
    switch (error) {
    case PG_OK: return "ok";
    case PG_ARGUMENT: return "argument";
    case PG_RANGE: return "range";
    case PG_ALIGNMENT: return "alignment";
    case PG_OVERFLOW: return "overflow";
    case PG_CONFLICT: return "conflict";
    case PG_CAPACITY: return "capacity";
    case PG_WIDTH: return "width";
    case PG_RIGHTS: return "rights";
    case PG_PROBE_MAPPED: return "probe-mapped";
    case PG_CONTEXT: return "context";
    case PG_PLATFORM: return "platform";
    }
    return "unknown";
}
