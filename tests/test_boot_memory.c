#include "styleos/boot_memory.h"
#include <styleos/uefi_memory_map.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void expect(struct boot_range r, uint64_t a, uint64_t b)
{
    assert(r.start == a && r.end == b);
}

static void normalized(void)
{
    struct boot_memory_map m = {0};
    assert(!bm_add(&m, 0xb000, 0x3000, 0));
    assert(!bm_add(&m, 0x1001, 0x9fff, 0));
    assert(!bm_add(&m, 0x4fff, 2, 1));
    assert(!bm_add(&m, 0x5200, 0x1e00, 1));
    assert(!bm_add(&m, 0xa800, 0x1000, 1));
    assert(!bm_normalize(&m));
    assert(m.nr_candidates == 3 && m.nr_reserved == 2);
    expect(m.candidates[0], 0x2000, 0x4000);
    expect(m.candidates[1], 0x7000, 0xa000);
    expect(m.candidates[2], 0xc000, 0xe000);
    expect(m.reserved[0], 0x4000, 0x7000);
    expect(m.reserved[1], 0xa000, 0xc000);

    struct boot_memory_map reverse = {0};
    assert(!bm_add(&reverse, 0x1001, 0x9fff, 0));
    assert(!bm_add(&reverse, 0xb000, 0x3000, 0));
    assert(!bm_add(&reverse, 0xa800, 0x1000, 1));
    assert(!bm_add(&reverse, 0x5200, 0x1e00, 1));
    assert(!bm_add(&reverse, 0x4fff, 2, 1));
    assert(!bm_normalize(&reverse));
    assert(!memcmp(m.candidates, reverse.candidates,
                   m.nr_candidates * sizeof(struct boot_range)));

    m = (struct boot_memory_map){0};
    assert(!bm_add(&m, 0x1000, 0x1000, 0));
    assert(!bm_add(&m, 0x2000, 0x1000, 0));
    assert(!bm_normalize(&m));
    assert(m.nr_candidates == 1);
    expect(m.candidates[0], 0x1000, 0x3000);
}

static void invalid_ranges(void)
{
    struct boot_memory_map m = {0};
    assert(bm_normalize(&m) == BM_EMPTY && !m.nr_candidates);
    assert(bm_add(&m, 1, 0, 1) == BM_RANGE);
    assert(bm_add(&m, UINT64_MAX - 3, 4, 1) == BM_OVERFLOW);
    assert(!bm_add(&m, UINT64_MAX - 5, 3, 1));
    assert(bm_normalize(&m) == BM_OVERFLOW && !m.nr_candidates);
    m = (struct boot_memory_map){0};
    assert(!bm_add(&m, 0x1000, 0x2000, 0));
    assert(!bm_add(&m, 0x2000, 0x1000, 0));
    assert(bm_normalize(&m) == BM_CONFLICT && !m.nr_candidates);
    m = (struct boot_memory_map){0};
    assert(!bm_add(&m, 0x1000, 0x1000, 0));
    assert(!bm_add(&m, 0x1000, 0x1000, 1));
    assert(bm_normalize(&m) == BM_EMPTY && !m.nr_candidates);
    m = (struct boot_memory_map){0};
    for (size_t i = 0; i < BOOT_MEMORY_INPUT_MAX; ++i)
        assert(!bm_add(&m, (i * 2 + 1) * 4096, 4096, 1));
    assert(bm_add(&m, 0, 1, 1) == BM_LIMIT);
    assert(!bm_add(&m, 0, (BOOT_MEMORY_INPUT_MAX * 2 + 1) * 4096, 0));
    assert(bm_normalize(&m) == BM_LIMIT && !m.nr_candidates);
}

static void le(uint8_t *p, unsigned n, uint64_t value)
{
    for (unsigned i = 0; i < n; ++i) { p[i] = value & 255; value >>= 8; }
}

static void descriptor(uint8_t *p, unsigned type, uint64_t base,
                       uint64_t pages, uint64_t attr)
{
    le(p, 4, type); le(p + 8, 8, base); le(p + 24, 8, pages); le(p + 32, 8, attr);
}

static void uefi(void)
{
    struct boot_memory_map m = {0};
    uint8_t map[6 * 48];
    memset(map, 0xa5, sizeof map);
    descriptor(map, 7, 0xa000, 2, 0xf);
    descriptor(map + 48, 0xffffffffu, 0x9000, 1, 8);
    descriptor(map + 96, 7, 0x3000, 1, UINT64_C(0x8000000000000008));
    descriptor(map + 144, 7, 0x1000, 1, 0x20008);
    descriptor(map + 192, 7, 0x2000, 1, 0x1);
    descriptor(map + 240, 2, 0x6000, 1, 8);
    assert(bm_uefi_parse(&m, map, sizeof map, 40, 1) == BM_UEFI_FORMAT);
    assert(bm_uefi_parse(&m, map, sizeof map - 1, 48, 1) == BM_UEFI_FORMAT);
    assert(bm_uefi_parse(&m, map, sizeof map, 48, 2) == BM_UEFI_FORMAT);
    assert(!bm_uefi_parse(&m, map, sizeof map, 48, 1));
    assert(m.nr_ram == 1 && m.nr_reserved == 5);
    assert(!bm_normalize(&m));
    expect(m.candidates[0], 0xa000, 0xc000);
    assert(m.nr_candidates == 1);
    assert(map[40] == 0xa5 && map[88] == 0xa5);
    m = (struct boot_memory_map){0};
    descriptor(map + 48, 11, 0xa000, 1, 8);
    assert(bm_uefi_parse(&m, map, sizeof map, 48, 1) == BM_CONFLICT);
    m = (struct boot_memory_map){0};
    descriptor(map, 7, 0x1000, UINT64_MAX, 8);
    assert(bm_uefi_parse(&m, map, sizeof map, 48, 1) == BM_OVERFLOW);
    descriptor(map, 7, UINT64_MAX & ~UINT64_C(4095), 1, 8);
    assert(bm_uefi_parse(&m, map, sizeof map, 48, 1) == BM_OVERFLOW);
    descriptor(map, 7, 0x1001, 1, 8);
    assert(bm_uefi_parse(&m, map, sizeof map, 48, 1) == BM_UEFI_FORMAT);
}

/* Oversized raw maps may still describe a small, exact set of normalized
 * intervals. Protect classification boundaries and retain the original bytes. */
static void uefi_large(void){
    const size_t count=200001,stride=48,bytes=count*stride;
    uint8_t *raw=malloc(bytes),*copy=malloc(bytes);assert(raw&&copy);
    const uint64_t base=UINT64_C(0x100000000);
    memset(raw,0xa5,bytes);
    for(size_t i=0;i<count;i++)descriptor(raw+i*stride,i==4096?2:7,base+i*4096,1,8);
    memcpy(copy,raw,bytes);
    struct boot_memory_map m={0};
    assert(bm_uefi_parse(&m,raw,bytes,stride,1)==BM_OK);
    assert(m.nr_ram==2&&m.nr_reserved==1&&bm_normalize(&m)==BM_OK&&m.nr_candidates==2);
    expect(m.candidates[0],base,base+4096*4096u);
    expect(m.reserved[0],base+4096*4096u,base+4097*4096u);
    expect(m.candidates[1],base+4097*4096u,base+count*4096u);
    assert(!memcmp(raw,copy,bytes));
    /* A real hole, unknown/runtime type and non-WB descriptors never turn
     * into candidates merely because neighboring descriptors are usable. */
    const size_t n=513;
    for(size_t i=0;i<n;i++){
        size_t j=(i*17)%n;
        descriptor(raw+i*stride,j==100?0xffffffffu:7,base+(j+(j>=200))*4096,1,
                   j==300?UINT64_C(0x8000000000000008):j==400?1:8);
    }
    memcpy(copy,raw,n*stride);m=(struct boot_memory_map){0};
    assert(bm_uefi_parse(&m,raw,n*stride,stride,1)==BM_OK&&bm_normalize(&m)==BM_OK);
    assert(m.nr_candidates==5&&m.nr_reserved==3);
    expect(m.candidates[0],base,base+100*4096u);
    expect(m.candidates[1],base+101*4096u,base+200*4096u);
    expect(m.candidates[2],base+201*4096u,base+301*4096u);
    expect(m.candidates[3],base+302*4096u,base+401*4096u);
    expect(m.candidates[4],base+402*4096u,base+(n+1)*4096u);
    assert(!memcmp(raw,copy,n*stride));
    /* Duplicate and cross-policy overlap refused before any publication. */
    memcpy(raw+(n-1)*stride,raw,stride);m=(struct boot_memory_map){0};
    assert(bm_uefi_parse(&m,raw,n*stride,stride,1)==BM_CONFLICT&&!m.nr_ram&&!m.nr_reserved);
    descriptor(raw+(n-1)*stride,2,UINT64_MAX&~UINT64_C(4095),1,8);
    assert(bm_uefi_parse(&m,raw,n*stride,stride,1)==BM_OVERFLOW&&!m.nr_ram);
    /* The existing normalized interval limit still fails closed, not a
     * silent truncation. No claim that arbitrary fragmentation is supported. */
    for(size_t i=0;i<n;i++)descriptor(raw+i*stride,7,base+i*8192,1,8);
    m=(struct boot_memory_map){0};assert(bm_uefi_parse(&m,raw,n*stride,stride,1)==BM_LIMIT);
    free(copy);free(raw);
    puts("UEFI raw maps: 200001 ordered (>8 MiB) / 513 shuffled descriptors, exact boundaries, unchanged input and malformed refusal PASS");
}

static void indexed_large(void){
 const size_t n=200001,stride=48,bytes=n*stride;
 const uint64_t base=UINT64_C(0x100000000);
 uint8_t *raw=malloc(bytes),*copy=malloc(bytes);
 struct bm_efi_index_entry *index=malloc(n*sizeof(*index));assert(raw&&copy&&index);
 memset(raw,0xa5,bytes);
 /* Reverse ordering deliberately exceeds the earlier quadratic test budget. */
 for(size_t i=0;i<n;i++){size_t j=n-1-i;descriptor(raw+i*stride,j==100000?2:7,base+j*4096u,1,8);}
 memcpy(copy,raw,bytes);struct boot_memory_map m={0};
 assert(bm_uefi_parse_indexed(&m,raw,bytes,stride,1,index,n)==BM_OK);
 assert(bm_normalize(&m)==BM_OK&&m.nr_candidates==2&&m.nr_reserved==1);
 expect(m.candidates[0],base,base+100000*4096u);
 expect(m.candidates[1],base+100001*4096u,base+n*4096u);
 assert(!memcmp(raw,copy,bytes));
 for(size_t i=0;i<n;i++)assert(index[i].offset==(n-1-i)*stride);
 assert(bm_efi_index_build(raw,bytes,stride,1,index,n-1)==BM_LIMIT);
 assert(bm_efi_index_build(raw,bytes,stride,1,(void*)raw,n)==BM_METADATA);
 memcpy(raw+(n-1)*stride,raw,stride);m=(struct boot_memory_map){0};
 assert(bm_uefi_parse_indexed(&m,raw,bytes,stride,1,index,n)==BM_CONFLICT&&!m.nr_ram&&!m.nr_reserved);
 free(index);free(copy);free(raw);
 puts("UEFI dynamic index: 200001 reverse-order descriptors, exact offsets, overlap refusal and unchanged raw bytes PASS");
}

#ifdef STYLEOS_CLEAN_INSTALLED_130
static void indexed_evidence(void){
 const size_t page=4096,stride=48;
 uint8_t *raw=aligned_alloc(page,page);assert(raw);memset(raw,0,page);
 struct bm_efi_index_entry *index=(void*)(raw+256);
 descriptor(raw,7,0x100000,1,8);
 descriptor(raw+stride,2,(uintptr_t)raw,1,8);
 struct boot_memory_map m={.uefi_index=index,.uefi_index_capacity=8};
 struct boot_memory_evidence e={.live.source={(uintptr_t)raw,(uintptr_t)raw+2*stride},.map=&m};
 assert(bm_efi_validate_evidence(&e,raw,2*stride,stride,1)==BM_OK);
 descriptor(raw+stride,7,(uintptr_t)raw,1,8);
 assert(bm_efi_validate_evidence(&e,raw,2*stride,stride,1)==BM_METADATA);
 descriptor(raw+stride,2,(uintptr_t)raw,1,8);
 descriptor(raw,7,(uintptr_t)raw,1,8);
 assert(bm_efi_validate_evidence(&e,raw,2*stride,stride,1)==BM_CONFLICT);
 descriptor(raw,7,0x100000,1,8);
 e.live.source.end--;assert(bm_efi_validate_evidence(&e,raw,2*stride,stride,1)==BM_METADATA);
 free(raw);puts("UEFI index envelope: full LoaderData coverage, no stale proof, invalid source refusal PASS");
}

static void dynamic_range_envelope(void){
    const size_t page=4096,stride=48,idxcap=300,cap=idxcap+3;
    const size_t bytes=bm_range_bytes(cap),idxoff=3*stride;
    const size_t spanoff=idxoff+idxcap*sizeof(struct bm_efi_index_entry);
    const size_t bitoff=spanoff+idxcap*sizeof(struct bm_efi_table_span);
    const size_t bitbytes=512,rangeoff=(bitoff+bitbytes+page-1)&~(page-1);
    size_t total=rangeoff+bytes;
    uint8_t *raw=aligned_alloc(page,total);assert(raw);memset(raw,0,total);
    uintptr_t a=(uintptr_t)raw;
    struct boot_memory_map m={.uefi_index=(void*)(raw+idxoff),.uefi_index_capacity=idxcap,
        .uefi_tables={(void*)(raw+spanoff),idxcap,raw+bitoff,bitbytes},
        .uefi_ranges={(void*)(raw+rangeoff),cap,{a+rangeoff,a+total}}};
    struct boot_memory_evidence e={.live.source={a,a+3*stride},.map=&m};
    descriptor(raw,7,0x100000,1,8);
    descriptor(raw+stride,2,a,total/page-1,8);
    descriptor(raw+2*stride,2,a+total-page,1,8);
    struct boot_range whole;
    assert(bm_efi_evidence_envelope(e.live.source,&m,&whole)&&whole.start==a&&whole.end==a+total);
    assert(bm_efi_validate_evidence(&e,raw,3*stride,stride,1)==BM_OK);
    /* The complete last page must be firmware-owned, not only the raw map. */
    descriptor(raw+2*stride,7,a+total-page,1,8);
    assert(bm_efi_validate_evidence(&e,raw,3*stride,stride,1)==BM_METADATA);
    descriptor(raw+2*stride,2,a+total-page,1,8);
    m.uefi_ranges.capacity--;assert(!bm_efi_evidence_envelope(e.live.source,&m,&whole));m.uefi_ranges.capacity++;
    m.uefi_ranges.base=(void*)(raw+rangeoff-page);
    assert(!bm_efi_evidence_envelope(e.live.source,&m,&whole));
    free(raw);puts("UEFI dynamic range envelope: entire backing owned, final page and misplaced vectors rejected PASS");
}

static void dynamic_ranges(void){
    const size_t n=1201,stride=48,bytes=n*stride,cap=n+3,storage=bm_range_bytes(cap);
    uint8_t *raw=calloc(1,bytes),*copy=malloc(bytes);
    struct bm_efi_index_entry *index=malloc(n*sizeof(*index));
    struct boot_range *ranges=aligned_alloc(4096,storage);
    assert(raw&&copy&&index&&ranges);
    uint64_t base=UINT64_C(0x100000000);
    for(size_t i=0;i<n;++i){size_t j=n-1-i;descriptor(raw+i*stride,j%2?2:7,base+j*8192,1,8);}
    memcpy(copy,raw,bytes);
    struct boot_memory_map m={.uefi_ranges={ranges,cap,{(uintptr_t)ranges,(uintptr_t)ranges+storage}}};
    assert(bm_uefi_parse_indexed(&m,raw,bytes,stride,1,index,n)==BM_OK);
    assert(m.nr_ram==601&&m.nr_reserved==600&&bm_normalize(&m)==BM_OK&&m.nr_candidates==601);
    for(size_t i=0;i<m.nr_candidates;++i)expect(BM_CANDIDATES(&m)[i],base+i*16384,base+i*16384+4096);
    assert(!memcmp(raw,copy,bytes));
    /* Last candidate is removed by a later protected claim, not truncated. */
    assert(bm_add(&m,base+(n-1)*8192,4096,1)==BM_OK&&bm_normalize(&m)==BM_OK&&m.nr_candidates==600);
    /* Storage shape and count fail closed. */
    m.uefi_ranges.backing.end--;assert(bm_normalize(&m)==BM_LIMIT);m.uefi_ranges.backing.end++;
    m.nr_ram=cap+1;assert(bm_normalize(&m)==BM_LIMIT);
    m.nr_ram=m.nr_reserved=m.nr_candidates=0;
    memcpy(raw+(n-1)*stride,raw,stride);
    assert(bm_uefi_parse_indexed(&m,raw,bytes,stride,1,index,n)==BM_CONFLICT&&!m.nr_ram&&!m.nr_reserved);
    assert(bm_uefi_parse_indexed(&m,ranges,bytes,stride,1,index,n)==BM_METADATA);
    free(ranges);free(index);free(copy);free(raw);
    puts("UEFI dynamic normalized ranges: 601 RAM / 600 protected / 601 candidates, exact late reserve and rejection PASS");
}

#endif

static void be(uint8_t *p, uint32_t value)
{
    for (int i = 3; i >= 0; --i) { p[i] = value & 255; value >>= 8; }
}

struct fdt { uint8_t buf[1024]; size_t p; };
static void word(struct fdt *f, uint32_t v) { be(f->buf + f->p, v); f->p += 4; }
static void begin(struct fdt *f, const char *name)
{
    word(f, 1);
    size_t n = strlen(name) + 1;
    memcpy(f->buf + f->p, name, n);
    f->p += (n + 3) & ~(size_t)3;
}
static const char strings[] =
    "#address-cells\0#size-cells\0device_type\0reg\0ranges\0size\0no-map\0reusable\0";
enum { AC = 0, SC = 15, TYPE = 27, REG = 39, RANGES = 43,
       SIZE = 50, NO_MAP = 55, REUSABLE = 62 };
static void prop(struct fdt *f, uint32_t id, uint32_t len)
{
    word(f, 3); word(f, len); word(f, id);
}
static void bus(struct fdt *f, uint32_t n)
{
    prop(f, AC, 4); word(f, n);
    prop(f, SC, 4); word(f, n);
}
static void reg(struct fdt *f, unsigned n, uint32_t addr, uint32_t len)
{
    prop(f, REG, n * 8);
    if (n == 2) word(f, 0);
    word(f, addr);
    if (n == 2) word(f, 0);
    word(f, len);
}
static struct fdt fixture(unsigned n, int dynamic)
{
    struct fdt f = {.p = 72};
    begin(&f, ""); bus(&f, n);
    begin(&f, "memory@1000"); prop(&f, TYPE, 7);
    memcpy(f.buf + f.p, "memory", 7); f.p += 8;
    reg(&f, n, 0x1000, 0xf000); word(&f, 2);
    begin(&f, "reserved-memory"); bus(&f, n); prop(&f, RANGES, 0);
    begin(&f, "protected@3800");
    if (dynamic) { prop(&f, SIZE, 4); word(&f, 0x2000); }
    else reg(&f, n, 0x3800, 0x1800);
    prop(&f, NO_MAP, 0); word(&f, 2);
    begin(&f, "temporary@8000"); reg(&f, n, 0x8000, 0x1000);
    prop(&f, REUSABLE, 0); word(&f, 2);
    word(&f, 2); word(&f, 2); word(&f, 9);
    size_t strings_at = f.p;
    memcpy(f.buf + f.p, strings, sizeof strings);
    f.p += sizeof strings;
    be(f.buf, 0xd00dfeed); be(f.buf + 4, f.p);
    be(f.buf + 8, 72); be(f.buf + 12, strings_at); be(f.buf + 16, 40);
    be(f.buf + 20, 17); be(f.buf + 24, 16);
    be(f.buf + 32, sizeof strings); be(f.buf + 36, strings_at - 72);
    be(f.buf + 44, 0x2800); be(f.buf + 52, 0x1000);
    return f;
}

static void device_tree(void)
{
    struct boot_memory_map m = {0};
    uint32_t total = 0;
    for (unsigned n = 1; n <= 2; ++n) {
        struct fdt f = fixture(n, 0);
        assert(!bm_fdt_parse(&m, f.buf, f.p, &total) && total == f.p);
        assert(m.nr_reserved == 3 && m.nr_ram == 1);
        assert(!bm_normalize(&m) && m.nr_candidates == 3);
        expect(m.candidates[0], 0x1000, 0x2000);
        expect(m.candidates[1], 0x5000, 0x8000);
        expect(m.candidates[2], 0x9000, 0x10000);
        m = (struct boot_memory_map){0};
    }
    struct fdt f = fixture(2, 0);
    for (size_t n = 0; n < f.p; ++n)
        assert(bm_fdt_parse(&m, f.buf, n, &total) == BM_FDT_FORMAT);
    be(f.buf + 60, 0x3000); be(f.buf + 68, 0x1000);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_CONFLICT);
    m = (struct boot_memory_map){0};
    be(f.buf + 60, 0x6000);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_FDT_FORMAT);
    m = (struct boot_memory_map){0};
    f = fixture(2, 1);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_FDT_UNSUPPORTED);
    m = (struct boot_memory_map){0};
    f = fixture(2, 0); be(f.buf + 92, 3);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_FDT_UNSUPPORTED);
    m = (struct boot_memory_map){0};
    f = fixture(2, 0); be(f.buf + 88, UINT32_MAX);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_FDT_FORMAT);
    m = (struct boot_memory_map){0};
    f = fixture(2, 0); be(f.buf + 8, 56);
    assert(bm_fdt_parse(&m, f.buf, f.p, &total) == BM_FDT_FORMAT);
}

int main(void)
{
    normalized();
    invalid_ranges();
    uefi();
    uefi_large();
    indexed_large();
#ifdef STYLEOS_CLEAN_INSTALLED_130
    indexed_evidence();
    dynamic_ranges();
    dynamic_range_envelope();
#endif
    device_tree();
    puts("Boot memory: normalization, limits, UEFI and FDT PASS");
    return 0;
}
