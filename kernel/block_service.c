#include <styleos/block_service.h>
#include <stddef.h>
#include <limits.h>

static void copy_bytes(void *dst,const void *src,size_t n)
{
    uint8_t *d=dst;const uint8_t *s=src;
    for(size_t i=0;i<n;++i)d[i]=s[i];
}
static void wipe(struct bs_service *s)
{
    volatile uint8_t *p=s->staging;
    for(unsigned i=0;i<BS_SECTOR_BYTES;++i)p[i]=0;
}
/* Reject overlap with service-owned state even for a trusted caller. The
 * eventual copy-in/out broker separately proves actual mapped kernel spans. */
static bool separate(const void *p,size_t n,const void *q,size_t m){
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q;
    return p&&q&&n&&m&&n<=UINTPTR_MAX-a&&m<=UINTPTR_MAX-b&&(a+n<=b||b+m<=a);
}
bool bs_external(const struct bs_service *s,const void *p,size_t n){
    return s&&separate(p,n,s,sizeof *s)&&
      (!s->device_heap||separate(p,n,s->device_heap,(size_t)s->device_capacity*sizeof *s->device_heap))&&
      (!s->grant_heap||separate(p,n,s->grant_heap,(size_t)s->grant_capacity*sizeof *s->grant_heap));
}
static struct bs_device *devices(struct bs_service *s){return s->device_heap?s->device_heap:s->devices;}
static struct bs_grant *grants(struct bs_service *s){return s->grant_heap?s->grant_heap:s->grants;}
static bool empty(const void *p,size_t n){const unsigned char *b=p;for(size_t i=0;i<n;i++)if(b[i])return false;return true;}
static void zero(void *p,size_t n){volatile unsigned char *b=p;while(n--)*b++=0;}
enum bs_status bs_set_allocators(struct bs_service *s,struct bs_allocator d,struct bs_allocator g){
    if(!s||!d.allocate||!d.release||!g.allocate||!g.release)return BS_INVALID;
    if(s->busy||s->serial||s->device_allocator.allocate||s->grant_allocator.allocate||
       s->device_heap||s->grant_heap||s->device_capacity||s->grant_capacity||
       !empty(s->devices,sizeof s->devices)||!empty(s->grants,sizeof s->grants))return BS_BUSY;
    s->device_allocator=d;s->grant_allocator=g;return BS_OK;
}
/* Registry indices remain stable. Growth may relocate whole tables; no
 * pointer is retained across a mutation. Fallback to exact growth if the
 * geometric allocation cannot fit in admitted memory. */
static void *grow(struct bs_service *s,struct bs_allocator a,void *old,unsigned count,size_t item,size_t alignment,bool heap,unsigned *cap){
    if(!a.allocate||count==UINT_MAX||count>=SIZE_MAX/item)return 0;
    unsigned next=count<=UINT_MAX/2?count*2:count+1;
    if(next>SIZE_MAX/item)next=count+1;
    size_t before=(size_t)count*item;s->busy=true;
    for(;;){
        size_t bytes=(size_t)next*item;
        if(heap&&a.resize&&a.resize(a.context,old,before,bytes)){
            zero((unsigned char*)old+before,bytes-before);*cap=next;s->busy=false;return old;
        }
        void *p=a.allocate(a.context,bytes);
        if(p){
            if((uintptr_t)p%alignment||!bs_external(s,p,bytes)){s->busy=false;return 0;}
            zero(p,bytes);copy_bytes(p,old,before);
            zero(old,before);if(heap)a.release(a.context,old,before);
            *cap=next;s->busy=false;return p;
        }
        if(next==count+1)break;
        next=count+1;
    }
    s->busy=false;return 0;
}
static bool grow_devices(struct bs_service *s){
    unsigned cap=bs_device_capacity(s);void *p=grow(s,s->device_allocator,devices(s),cap,sizeof(struct bs_device),_Alignof(struct bs_device),s->device_heap!=0,&cap);
    if(!p)return false;
    s->device_heap=p;s->device_capacity=cap;return true;
}
static bool grow_grants(struct bs_service *s){
    unsigned cap=bs_grant_capacity(s);void *p=grow(s,s->grant_allocator,grants(s),cap,sizeof(struct bs_grant),_Alignof(struct bs_grant),s->grant_heap!=0,&cap);
    if(!p)return false;
    s->grant_heap=p;s->grant_capacity=cap;return true;
}
static void shrink(struct bs_service *s){
    /* Restore bootstrap storage once high slots are empty, without
     * renumbering any surviving grant or attachment. */
    s->busy=true;
    if(s->grant_heap){
        bool tail=false;for(unsigned i=BS_GRANTS;i<s->grant_capacity;i++)if(s->grant_heap[i].token){tail=true;break;}
        if(!tail){copy_bytes(s->grants,s->grant_heap,sizeof s->grants);size_t n=(size_t)s->grant_capacity*sizeof *s->grant_heap;
            zero(s->grant_heap,n);s->grant_allocator.release(s->grant_allocator.context,s->grant_heap,n);s->grant_heap=0;s->grant_capacity=0;}
    }
    if(s->device_heap){
        bool tail=false;for(unsigned i=BS_DEVICES;i<s->device_capacity;i++)if(s->device_heap[i].generation){tail=true;break;}
        if(!tail){copy_bytes(s->devices,s->device_heap,sizeof s->devices);size_t n=(size_t)s->device_capacity*sizeof *s->device_heap;
            zero(s->device_heap,n);s->device_allocator.release(s->device_allocator.context,s->device_heap,n);s->device_heap=0;s->device_capacity=0;}
    }
    s->busy=false;
}
static struct bs_device *device(struct bs_service *s,uint64_t gen)
{
    if(!gen)return 0;
    for(unsigned i=0;i<bs_device_capacity(s);++i)
        if(devices(s)[i].generation==gen)return &devices(s)[i];
    return 0;
}
static struct bs_grant *grant(struct bs_service *s,uint64_t token)
{
    if(!token)return 0;
    for(unsigned i=0;i<bs_grant_capacity(s);++i)
        if(grants(s)[i].token==token)return &grants(s)[i];
    return 0;
}
enum bs_status bs_attach(struct bs_service *s,const struct bs_backend *b,uint64_t *gen)
{
    if(!s||!bs_external(s,b,sizeof *b)||!bs_external(s,gen,sizeof *gen))return BS_INVALID;
    if(s->busy)return BS_BUSY;
    if(!b->identity||!b->sectors||!b->read||
       (b->writable&&(!b->write||!b->flush||b->system_media)))return BS_INVALID;
    unsigned free_slot=bs_device_capacity(s);
    for(unsigned i=0;i<bs_device_capacity(s);++i){
        const struct bs_device *d=&devices(s)[i];
        if(d->generation&&d->backend.identity==b->identity)return BS_DENIED;
        if(!d->generation&&free_slot==bs_device_capacity(s))free_slot=i;
    }
    if(s->serial==UINT64_MAX)return BS_FULL;
    if(free_slot==bs_device_capacity(s)&&!grow_devices(s))return BS_FULL;
    struct bs_backend backend=*b;
    if(!backend.writable){backend.write=0;backend.flush=0;}
    devices(s)[free_slot]=(struct bs_device){.backend=backend,.generation=++s->serial};
    *gen=s->serial;return BS_OK;
}
enum bs_status bs_detach(struct bs_service *s,uint64_t gen)
{
    if(!s||!gen)return BS_INVALID;
    if(s->busy)return BS_BUSY;
    struct bs_device *d=device(s,gen);
    if(!d)return BS_STALE;
    for(unsigned i=0;i<bs_grant_capacity(s);++i)
        if(grants(s)[i].generation==gen)grants(s)[i]=(struct bs_grant){0};
    *d=(struct bs_device){0};shrink(s);
    return BS_OK;
}
enum bs_status bs_grant_range(struct bs_service *s,uint64_t gen,uint64_t owner,
                             uint64_t start,uint64_t length,unsigned rights,uint64_t *token)
{
    if(!s||!owner||!gen||!bs_external(s,token,sizeof *token)||!length||
       !rights||(rights&~(BS_READ|BS_WRITE)))return BS_INVALID;
    if(s->busy)return BS_BUSY;
    struct bs_device *d=device(s,gen);
    if(!d)return BS_STALE;
    if(d->recovery)return BS_RECOVERY;
    if((rights&BS_WRITE)&&!d->backend.writable)return BS_DENIED;
    if(start>=d->backend.sectors||length>d->backend.sectors-start)return BS_RANGE;
    unsigned free_slot=bs_grant_capacity(s);
    for(unsigned i=0;i<bs_grant_capacity(s);++i){
        const struct bs_grant *g=&grants(s)[i];
        if(!g->token){if(free_slot==bs_grant_capacity(s))free_slot=i;continue;}
        if(g->generation==gen&&((g->rights|rights)&BS_WRITE)&&
           start<g->start+g->length&&g->start<start+length)return BS_DENIED;
    }
    if(s->serial==UINT64_MAX)return BS_FULL;
    if(free_slot==bs_grant_capacity(s)&&!grow_grants(s))return BS_FULL;
    grants(s)[free_slot]=(struct bs_grant){++s->serial,owner,gen,start,length,
                                          (unsigned)(d-devices(s)),rights};
    *token=s->serial;return BS_OK;
}
enum bs_status bs_revoke(struct bs_service *s,uint64_t owner,uint64_t token)
{
    if(!s||!owner||!token)return BS_INVALID;
    if(s->busy)return BS_BUSY;
    struct bs_grant *g=grant(s,token);
    if(!g)return BS_STALE;
    if(g->owner!=owner)return BS_DENIED;
    *g=(struct bs_grant){0};shrink(s);return BS_OK;
}
enum bs_status bs_revoke_owner(struct bs_service *s,uint64_t owner)
{
    if(!s||!owner)return BS_INVALID;
    if(s->busy)return BS_BUSY;
    for(unsigned i=0;i<bs_grant_capacity(s);++i)
        if(grants(s)[i].owner==owner)grants(s)[i]=(struct bs_grant){0};
    shrink(s);return BS_OK;
}
static enum bs_status access(struct bs_service *s,uint64_t owner,uint64_t token,
                             uint64_t sector,const void *buffer,unsigned right,
                             struct bs_device **out,uint64_t *lba)
{
    if(!s||!owner||!token||!bs_external(s,buffer,BS_SECTOR_BYTES))return BS_INVALID;
    if(s->busy)return BS_BUSY;
    const struct bs_grant *g=grant(s,token);
    if(!g)return BS_STALE;
    if(g->owner!=owner||!(g->rights&right))return BS_DENIED;
    if(g->device>=bs_device_capacity(s))return BS_STALE;
    struct bs_device *d=&devices(s)[g->device];
    if(d->generation!=g->generation)return BS_STALE;
    if(d->recovery)return BS_RECOVERY;
    if(sector>=g->length||g->start>=d->backend.sectors||
       sector>=d->backend.sectors-g->start)return BS_RANGE;
    if(right==BS_WRITE&&(!d->backend.writable||d->backend.system_media||
                         !d->backend.write||!d->backend.flush))return BS_DENIED;
    *out=d;*lba=g->start+sector;
    return BS_OK;
}
enum bs_status bs_read_sector(struct bs_service *s,uint64_t owner,uint64_t token,
                              uint64_t sector,uint8_t out[BS_SECTOR_BYTES])
{
    struct bs_device *d;uint64_t lba;
    enum bs_status r=access(s,owner,token,sector,out,BS_READ,&d,&lba);
    if(r!=BS_OK)return r;
    s->busy=true;wipe(s);
    if(d->backend.read(d->backend.context,lba,s->staging))
        copy_bytes(out,s->staging,BS_SECTOR_BYTES);
    else {d->recovery=true;r=BS_IO;}
    wipe(s);s->busy=false;return r;
}
enum bs_status bs_write_sector(struct bs_service *s,uint64_t owner,uint64_t token,
                               uint64_t sector,const uint8_t in[BS_SECTOR_BYTES])
{
    struct bs_device *d;uint64_t lba;
    enum bs_status r=access(s,owner,token,sector,in,BS_WRITE,&d,&lba);
    if(r!=BS_OK)return r;
    s->busy=true;copy_bytes(s->staging,in,BS_SECTOR_BYTES);
    if(!d->backend.write(d->backend.context,lba,s->staging)||
       !d->backend.flush(d->backend.context)){
        d->recovery=true;r=BS_UNCERTAIN;
    }
    wipe(s);s->busy=false;return r;
}

enum bs_status bs_write_staged_batch(struct bs_service *s,uint64_t owner,uint64_t token,
                                      uint64_t sector,const uint8_t *in,size_t n)
{
    if(!s||!bs_external(s,in,n)||n>64u*BS_SECTOR_BYTES)return BS_INVALID;
    uint64_t count=n/BS_SECTOR_BYTES+(n%BS_SECTOR_BYTES!=0);
    if(!count||count-1>UINT64_MAX-sector)return BS_RANGE;
    struct bs_device *d,*last;uint64_t lba,end;
    uint8_t probe[BS_SECTOR_BYTES]={0};
    enum bs_status r=access(s,owner,token,sector,probe,BS_WRITE,&d,&lba);
    if(r!=BS_OK)return r;
    r=access(s,owner,token,sector+count-1,probe,BS_WRITE,&last,&end);
    if(r!=BS_OK)return r;
    if(d!=last||end-lba!=count-1)return BS_RANGE;
    s->busy=true;
    for(uint64_t i=0;i<count;++i){
        size_t at=(size_t)i*BS_SECTOR_BYTES;
        size_t used=n-at<BS_SECTOR_BYTES?n-at:BS_SECTOR_BYTES;
        wipe(s);copy_bytes(s->staging,in+at,used);
        if(!d->backend.write(d->backend.context,lba+i,s->staging)){
            d->recovery=true;r=BS_UNCERTAIN;break;
        }
    }
    if(r==BS_OK&&!d->backend.flush(d->backend.context)){
        d->recovery=true;r=BS_UNCERTAIN;
    }
    wipe(s);s->busy=false;return r;
}
