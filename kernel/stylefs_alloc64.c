#include <styleos/stylefs_alloc64.h>

static bool valid(uint64_t cap,uint64_t start,struct sfs64_inventory inv)
{
    if(inv.count>SIZE_MAX/sizeof(struct sfs64_run)||(inv.count&&!inv.runs))return false;
    uint64_t end=start;
    for(size_t i=0;i<inv.count;++i){
        struct sfs64_run r=inv.runs[i];
        if(!r.sectors||r.first<end||r.first>=cap||r.sectors>cap-r.first)return false;
        end=r.first+r.sectors;
    }
    return true;
}
static bool geometry(uint64_t cap,uint64_t start,struct sfs64_inventory a,struct sfs64_inventory b)
{return start&&start<cap&&valid(cap,start,a)&&valid(cap,start,b);}

struct scan {
    uint64_t cursor,capacity;
    struct sfs64_inventory a,b,c;
    size_t ia,ib,ic;
};
/* Merge the sorted occupied lists, coalescing overlaps and adjacency.
 * Yield only actual holes. No sector-by-sector scan or per-sector bitmap. */
static bool gap(struct scan *s,struct sfs64_run *out)
{
    while(s->ia<s->a.count||s->ib<s->b.count||s->ic<s->c.count){
        const struct sfs64_inventory inv[]={s->a,s->b,s->c};
        size_t *cursor[]={&s->ia,&s->ib,&s->ic};
        unsigned which=3;
        for(unsigned i=0;i<3;i++)
            if(*cursor[i]<inv[i].count&&(which==3||
               inv[i].runs[*cursor[i]].first<inv[which].runs[*cursor[which]].first))which=i;
        if(which==3)return false;
        struct sfs64_run r=inv[which].runs[*cursor[which]];
        if(r.first>s->cursor){
            *out=(struct sfs64_run){s->cursor,r.first-s->cursor};
            s->cursor=r.first;return true;
        }
        ++*cursor[which];
        uint64_t end=r.first+r.sectors;
        if(end>s->cursor)s->cursor=end;
    }
    if(s->cursor<s->capacity){
        *out=(struct sfs64_run){s->cursor,s->capacity-s->cursor};
        s->cursor=s->capacity;return true;
    }
    return false;
}
enum sfs64_alloc_status sfs64_space_fenced(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,struct sfs64_inventory c,struct sfs64_space *out)
{
    if(!out||!geometry(cap,start,a,b)||!valid(cap,start,c))return SFS64_ALLOC_INVALID;
    struct scan s={.cursor=start,.capacity=cap,.a=a,.b=b,.c=c};
    struct sfs64_space total={0};struct sfs64_run r;
    while(gap(&s,&r)){
        if(total.gaps==SIZE_MAX)return SFS64_ALLOC_INVALID;
        ++total.gaps;total.free_sectors+=r.sectors;
        if(r.sectors>total.largest_run)total.largest_run=r.sectors;
    }
    *out=total;return SFS64_ALLOC_OK;
}
enum sfs64_alloc_status sfs64_space_query(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,struct sfs64_space *out)
{
    return sfs64_space_fenced(cap,start,a,b,(struct sfs64_inventory){0},out);
}
static enum sfs64_alloc_status allocate_sectors(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,struct sfs64_inventory c,uint64_t need,
    struct sfs64_run *out,size_t slots,size_t *count)
{
    if(!count||(!out&&slots)||slots>SIZE_MAX/sizeof *out||!geometry(cap,start,a,b)||!valid(cap,start,c))
        return SFS64_ALLOC_INVALID;
    uint64_t left=need;
    struct scan s={.cursor=start,.capacity=cap,.a=a,.b=b,.c=c};struct sfs64_run r;
    size_t required=0;
    while(left&&gap(&s,&r)){
        if(required==SIZE_MAX)return SFS64_ALLOC_INVALID;
        ++required;left-=r.sectors<left?r.sectors:left;
    }
    if(left)return SFS64_ALLOC_FULL;
    if(required>slots){*count=required;return SFS64_ALLOC_OUTPUT;}
    /* Dry run succeeded; immutable trusted inventories guarantee the same
     * second pass. Nothing is reserved until the transaction owns this plan. */
    s=(struct scan){.cursor=start,.capacity=cap,.a=a,.b=b,.c=c};left=need;
    for(size_t i=0;i<required;++i){
        if(!gap(&s,&r))return SFS64_ALLOC_INVALID;
        if(r.sectors>left)r.sectors=left;
        out[i]=r;left-=r.sectors;
    }
    *count=required;return SFS64_ALLOC_OK;
}

enum sfs64_alloc_status sfs64_allocate(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,uint64_t bytes,
    struct sfs64_run *out,size_t slots,size_t *count)
{
    return allocate_sectors(cap,start,a,b,(struct sfs64_inventory){0},sfs64_sectors(bytes),out,slots,count);
}
static bool disjoint(const void *a,size_t n,const void *b,size_t m)
{
    if(!n||!m)return true;
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return a&&b&&n<=UINTPTR_MAX-x&&m<=UINTPTR_MAX-y&&
        (x+n<=y||y+m<=x);
}
enum sfs64_alloc_status sfs64_plan_update(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,
    struct sfs64_update_budget budget,struct sfs64_run *out,size_t slots,
    size_t *needed,struct sfs64_update_plan *plan)
{
    if(!needed||!plan||!budget.generation_bytes||(!out&&slots)||
       slots>SIZE_MAX/sizeof *out||a.count>SIZE_MAX/sizeof *a.runs||
       b.count>SIZE_MAX/sizeof *b.runs)return SFS64_ALLOC_INVALID;
    const void *outputs[]={out,needed,plan};
    const size_t sizes[]={slots*sizeof *out,sizeof *needed,sizeof *plan};
    for(unsigned i=0;i<3;i++){
        if(!disjoint(outputs[i],sizes[i],a.runs,a.count*sizeof *a.runs)||
           !disjoint(outputs[i],sizes[i],b.runs,b.count*sizeof *b.runs))
            return SFS64_ALLOC_INVALID;
        for(unsigned j=0;j<i;j++)
            if(!disjoint(outputs[i],sizes[i],outputs[j],sizes[j]))return SFS64_ALLOC_INVALID;
    }
    struct sfs64_space space;
    enum sfs64_alloc_status rc=sfs64_space_query(cap,start,a,b,&space);
    if(rc!=SFS64_ALLOC_OK)return rc;
    struct sfs64_update_plan p={
        .download_sectors=sfs64_sectors(budget.download_bytes),
        .generation_sectors=sfs64_sectors(budget.generation_bytes),
        .cow_sectors=sfs64_sectors(budget.cow_bytes),
        .migration_sectors=sfs64_sectors(budget.migration_bytes),
        .free_before=space.free_sectors
    };
    const uint64_t parts[]={p.download_sectors,p.generation_sectors,p.cow_sectors,p.migration_sectors};
    for(unsigned i=0;i<4;i++){
        if(parts[i]>space.free_sectors-p.reserved_sectors)return SFS64_ALLOC_FULL;
        p.reserved_sectors+=parts[i];
    }
    p.free_after=space.free_sectors-p.reserved_sectors;
    rc=allocate_sectors(cap,start,a,b,(struct sfs64_inventory){0},p.reserved_sectors,out,slots,needed);
    if(rc==SFS64_ALLOC_OK)*plan=p;
    return rc;
}

enum sfs64_alloc_status sfs64_allocate_fenced(uint64_t cap,uint64_t start,
    struct sfs64_inventory a,struct sfs64_inventory b,struct sfs64_inventory c,
    uint64_t bytes,struct sfs64_run *out,size_t slots,size_t *count)
{
    return allocate_sectors(cap,start,a,b,c,sfs64_sectors(bytes),out,slots,count);
}
