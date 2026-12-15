#include <styleos/stylefs_alloc64.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define G4 (UINT64_C(1)<<32)
#define L (UINT64_C(1)<<33)
static void eq(struct sfs64_run r,uint64_t first,uint64_t sectors)
{assert(r.first==first&&r.sectors==sectors);}
static void exhaustive(void)
{
    /* Independent bitmap oracle for all pairs of occupancy masks on
     * eight data sectors, including sharing and fragmented holes. */
    for(unsigned a=0;a<256;++a)for(unsigned b=0;b<256;++b){
        struct sfs64_run x[8],y[8],out[8];size_t nx=0,ny=0;
        for(unsigned i=0;i<8;++i){
            if(a&(1u<<i))x[nx++]=(struct sfs64_run){i+1,1};
            if(b&(1u<<i))y[ny++]=(struct sfs64_run){i+1,1};
        }
        struct sfs64_inventory ia={x,nx},ib={y,ny};
        unsigned used=a|b,free=0,longest=0,streak=0,gaps=0;
        for(unsigned i=0;i<8;++i){
            if(used&(1u<<i))streak=0;
            else {++free;if(!streak)++gaps;if(++streak>longest)longest=streak;}
        }
        struct sfs64_space stats;
        assert(sfs64_space_query(9,1,ia,ib,&stats)==SFS64_ALLOC_OK);
        assert(stats.free_sectors==free&&stats.largest_run==longest&&stats.gaps==gaps);
        for(unsigned need=0;need<=9;++need){
            memset(out,0xa5,sizeof out);struct sfs64_run before[8];memcpy(before,out,sizeof out);
            size_t n=99;
            enum sfs64_alloc_status r=sfs64_allocate(9,1,ia,ib,(uint64_t)need*512,out,8,&n);
            if(need>free){assert(r==SFS64_ALLOC_FULL&&n==99&&!memcmp(out,before,sizeof out));continue;}
            assert(r==SFS64_ALLOC_OK&&n<=8);
            unsigned allocated=0,mask=0,expected=0,left=need;
            for(unsigned i=0;i<8&&left;++i)if(!(used&(1u<<i))){expected|=1u<<i;--left;}
            for(size_t i=0;i<n;++i){
                assert(out[i].first>=1&&out[i].first+out[i].sectors<=9&&out[i].sectors);
                if(i)assert(out[i-1].first+out[i-1].sectors<out[i].first);
                for(uint64_t j=0;j<out[i].sectors;++j){unsigned bit=1u<<(out[i].first+j-1);assert(!(mask&bit));mask|=bit;++allocated;}
            }
            assert(allocated==need&&mask==expected&&!(mask&used));
        }
    }
}
static void update_budget(void)
{
    /* Current and previous overlap: working generation is already charged.
     * Each of four new objects needs its own rounded sector. */
    const struct sfs64_run live[]={{4,3},{12,2}};
    const struct sfs64_run old[]={{5,3},{15,1}};
    const struct sfs64_inventory a={live,2},b={old,2},empty={0,0};
    const struct sfs64_update_budget budget={1,513,1,1};
    struct sfs64_update_plan p,before;
    struct sfs64_run runs[8],saved[8];
    memset(&p,0xa5,sizeof p);memcpy(&before,&p,sizeof p);
    memset(runs,0x5a,sizeof runs);memcpy(saved,runs,sizeof runs);
    size_t n=99;
    assert(sfs64_plan_update(20,4,a,b,budget,runs,1,&n,&p)==SFS64_ALLOC_OUTPUT);
    assert(n==2&&!memcmp(runs,saved,sizeof runs)&&!memcmp(&p,&before,sizeof p));
    assert(sfs64_plan_update(20,4,a,b,budget,runs,8,&n,&p)==SFS64_ALLOC_OK);
    assert(n==2&&p.free_before==9&&p.reserved_sectors==5&&p.free_after==4);
    assert(p.download_sectors==1&&p.generation_sectors==2&&p.cow_sectors==1&&p.migration_sectors==1);
    eq(runs[0],8,4);eq(runs[1],14,1);
    memcpy(&before,&p,sizeof p);memcpy(saved,runs,sizeof runs);n=99;
    struct sfs64_update_budget full={1,9*512,0,0};
    assert(sfs64_plan_update(20,4,a,b,full,runs,8,&n,&p)==SFS64_ALLOC_FULL);
    assert(n==99&&!memcmp(runs,saved,sizeof runs)&&!memcmp(&p,&before,sizeof p));
    assert(sfs64_plan_update(20,4,a,b,(struct sfs64_update_budget){0},runs,8,&n,&p)==SFS64_ALLOC_INVALID);
    assert(n==99&&!memcmp(runs,saved,sizeof runs)&&!memcmp(&p,&before,sizeof p));
    assert(sfs64_plan_update(20,4,a,b,budget,runs,8,&n,(struct sfs64_update_plan *)(void *)runs)==SFS64_ALLOC_INVALID);
    assert(n==99&&!memcmp(runs,saved,sizeof runs));
    /* Local package is already accounted for in current extents. */
    assert(sfs64_plan_update(20,4,a,b,(struct sfs64_update_budget){0,512,0,0},
        runs,8,&n,&p)==SFS64_ALLOC_OK);
    assert(n==1&&p.download_sectors==0&&p.reserved_sectors==1&&p.free_after==8);
    /* No 32-bit or aggregate byte overflow at very large geometry. */
    struct sfs64_update_budget wide={UINT64_C(100)*1024*1024*1024+1,
        UINT64_C(100)*1024*1024*1024+1,4096,512};
    assert(sfs64_plan_update(UINT64_C(1)<<40,4,empty,empty,wide,runs,8,&n,&p)==SFS64_ALLOC_OK);
    assert(n==1&&p.reserved_sectors==2*sfs64_sectors(wide.generation_bytes)+9);
    const struct sfs64_update_budget max={UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT64_MAX};
    assert(sfs64_plan_update(UINT64_MAX,4,empty,empty,max,runs,8,&n,&p)==SFS64_ALLOC_OK);
    assert(n==1&&p.reserved_sectors==4*sfs64_sectors(UINT64_MAX));
    eq(runs[0],4,p.reserved_sectors);
    /* A retained root still owns its sectors even after logical deletion
     * from current. Only disappearance from both inventories frees them. */
    struct sfs64_space space;
    assert(sfs64_space_query(20,4,empty,b,&space)==SFS64_ALLOC_OK&&space.free_sectors==12);
    assert(sfs64_space_query(20,4,empty,empty,&space)==SFS64_ALLOC_OK&&space.free_sectors==16);
    puts("STYLEFS UPDATE PLAN PASS: separate rounding, snapshot union, insufficient space, fragmented runs, 100 GiB, 64-bit aggregate, retained roots");
}

static void compact_fragment_budget(void)
{
    /* Reproduce the audit's failure at the actual file-manifest limit:
     * 247 early one-sector holes followed by a large contiguous tail. */
    enum { SLOTS = 247 };
    struct sfs64_run occupied[SLOTS], out[SLOTS], before[SLOTS];
    for (size_t i = 0; i < SLOTS; ++i)
        occupied[i] = (struct sfs64_run){2 + 2 * i, 1};
    const struct sfs64_inventory live = {occupied, SLOTS}, empty = {0};
    struct sfs64_space stats;
    const uint64_t bytes = (SLOTS + 1u) * UINT64_C(512);
    assert(sfs64_space_fenced(1000, 1, live, empty, empty, &stats) == SFS64_ALLOC_OK);
    assert(stats.free_sectors == 752 && stats.largest_run == 505);
    memset(out, 0x5a, sizeof out);
    memcpy(before, out, sizeof before);
    size_t n = 0;
    assert(sfs64_allocate_fenced(1000, 1, live, empty, empty, bytes,
                                 out, SLOTS, &n) == SFS64_ALLOC_OUTPUT);
    assert(n == SLOTS + 1 && !memcmp(out, before, sizeof out));
    assert(sfs64_allocate_fenced_compact(1000, 1, live, empty, empty, bytes,
                                         out, SLOTS, &n) == SFS64_ALLOC_OK);
    assert(n == 1);
    eq(out[0], 495, SLOTS + 1);

    /* A retained root and a held extent divide the tail. The compact
     * planner must still exclude their union and use multiple holes. */
    const struct sfs64_run old_runs[] = {{2, 1}, {505, 100}};
    const struct sfs64_run held_runs[] = {{605, 100}, {805, 100}};
    const struct sfs64_inventory old = {old_runs, 2}, held = {held_runs, 2};
    assert(sfs64_allocate_fenced_compact(1000, 1, live, old, held, 180 * 512,
                                         out, 2, &n) == SFS64_ALLOC_OK);
    assert(n == 2);
    eq(out[0], 705, 100);
    eq(out[1], 905, 80);
    memcpy(before, out, sizeof before);
    n = 99;
    assert(sfs64_allocate_fenced_compact(1000, 1, live, old, held, 200 * 512,
                                         out, 2, &n) == SFS64_ALLOC_OUTPUT);
    assert(n == 3 && !memcmp(out, before, sizeof out));
    n = 99;
    assert(sfs64_allocate_fenced_compact(1000, 1, live, old, held, 1000 * 512,
                                         out, SLOTS, &n) == SFS64_ALLOC_FULL);
    assert(n == 99 && !memcmp(out, before, sizeof out));

    /* Tie lengths: choose an exact deterministic subset in physical order. */
    const struct sfs64_run ties[] = {{2, 1}, {4, 1}, {9, 1}, {14, 1}};
    assert(sfs64_allocate_fenced_compact(19, 1, (struct sfs64_inventory){ties, 4},
                                         empty, empty, 7 * 512,
                                         out, 2, &n) == SFS64_ALLOC_OK);
    assert(n == 2);
    eq(out[0], 5, 4);
    eq(out[1], 10, 3);

    puts("STYLEFS COMPACT: legacy 248-run refusal, contiguous fallback, "
         "retained/held exclusion, true extent exhaustion and full disk PASS");
}

static void compact_small_oracle(void)
{
    /* Enumerate every 8-sector occupancy mask and every extent budget.
     * A separate hole-length oracle proves when any <= slots solution exists. */
    const struct sfs64_inventory empty = {0};
    for (unsigned mask = 0; mask < 256; ++mask) {
        struct sfs64_run occupied[8], out[8], before[8];
        unsigned lengths[8] = {0}, streak = 0, holes = 0;
        size_t used = 0;
        for (unsigned i = 0; i <= 8; ++i) {
            if (i == 8 || (mask & (1u << i))) {
                if (streak) lengths[holes++] = streak;
                streak = 0;
                if (i < 8) occupied[used++] = (struct sfs64_run){i+1, 1};
            } else {
                ++streak;
            }
        }
        for (unsigned i = 0; i < holes; ++i)
            for (unsigned j = i + 1; j < holes; ++j)
                if (lengths[j] > lengths[i]) {
                    unsigned tmp = lengths[i]; lengths[i] = lengths[j]; lengths[j] = tmp;
                }
        unsigned free = 0;
        for (unsigned i = 0; i < holes; ++i) free += lengths[i];
        for (unsigned slots = 1; slots <= 8; ++slots) {
            unsigned feasible = 0;
            for (unsigned i = 0; i < holes && i < slots; ++i) feasible += lengths[i];
            for (unsigned need = 0; need <= 9; ++need) {
                size_t n = 99;
                memset(out, 0xa5, sizeof out);
                memcpy(before, out, sizeof out);
                enum sfs64_alloc_status rc = sfs64_allocate_fenced_compact(
                    9, 1, (struct sfs64_inventory){occupied, used}, empty, empty,
                    (uint64_t)need * 512, out, slots, &n);
                if (need > free) {
                    assert(rc == SFS64_ALLOC_FULL && n == 99);
                    assert(!memcmp(out, before, sizeof out));
                } else if (need > feasible) {
                    assert(rc == SFS64_ALLOC_OUTPUT && n > slots);
                    assert(!memcmp(out, before, sizeof out));
                } else {
                    assert(rc == SFS64_ALLOC_OK && n <= slots);
                    unsigned total = 0, selected = 0;
                    for (size_t i = 0; i < n; ++i) {
                        assert(out[i].first >= 1 && out[i].sectors &&
                               out[i].first + out[i].sectors <= 9);
                        if (i) assert(out[i-1].first + out[i-1].sectors < out[i].first);
                        for (uint64_t j = 0; j < out[i].sectors; ++j) {
                            unsigned bit = 1u << (out[i].first + j - 1);
                            assert(!(bit & (mask | selected)));
                            selected |= bit;
                            ++total;
                        }
                    }
                    assert(total == need);
                }
            }
        }
    }
    puts("STYLEFS COMPACT: independent 20480-request extent-budget oracle PASS");
}

int main(void)
{
    const struct sfs64_run live[]={{10,5},{20,5},{L,100}};
    const struct sfs64_run old[]={{8,4},{15,3},{23,4},{L+50,100}};
    struct sfs64_inventory a={live,3},b={old,4},empty={0,0};
    struct sfs64_run out[8],before[8];size_t n=99;
    const uint64_t cap=L+1000;
    struct sfs64_space stats;
    assert(sfs64_space_query(cap,4,a,b,&stats)==SFS64_ALLOC_OK);
    assert(stats.free_sectors==cap-4-17-150&&stats.largest_run==L-27&&stats.gaps==4);
    memset(out,0xa5,sizeof out);memcpy(before,out,sizeof out);
    assert(sfs64_allocate(cap,4,a,b,G4+1,out,2,&n)==SFS64_ALLOC_OUTPUT&&n==3&&!memcmp(out,before,sizeof out));
    assert(sfs64_allocate(cap,4,a,b,G4+1,0,0,&n)==SFS64_ALLOC_OUTPUT&&n==3);
    assert(sfs64_allocate(cap,4,a,b,G4+1,out,8,&n)==SFS64_ALLOC_OK&&n==3);
    eq(out[0],4,4);eq(out[1],18,2);eq(out[2],27,sfs64_sectors(G4+1)-6);
    uint8_t encoded[112];struct sfs64_map m;
    struct sfs64_file file={9,1,G4+1,123};
    assert(sfs64_map_encode(encoded,sizeof encoded,file,cap,4,out,n));
    assert(sfs64_map_decode(encoded,sizeof encoded,cap,4,&m)&&m.file.bytes==G4+1);
    struct sfs_extent64 e;uint64_t offset;size_t bytes;
    assert(sfs64_map_chunk(&m,G4,1,&e,&offset,&bytes)&&bytes==1&&offset==G4-6*512);
    assert(sfs64_allocate(cap,4,a,b,0,0,0,&n)==SFS64_ALLOC_OK&&n==0);
    struct sfs64_run bad[]={{10,5},{14,2}};
    n=99;memset(out,0xa5,sizeof out);
    assert(sfs64_allocate(cap,4,(struct sfs64_inventory){bad,2},empty,512,out,8,&n)==SFS64_ALLOC_INVALID&&n==99&&!memcmp(out,before,sizeof out));
    bad[1]=(struct sfs64_run){4,1};
    assert(sfs64_allocate(cap,4,(struct sfs64_inventory){bad,2},empty,512,out,8,&n)==SFS64_ALLOC_INVALID);
    bad[0]=(struct sfs64_run){UINT64_MAX-1,2};
    assert(sfs64_allocate(UINT64_MAX,4,(struct sfs64_inventory){bad,1},empty,512,out,8,&n)==SFS64_ALLOC_INVALID);
    const struct sfs64_run full={4,cap-4};
    assert(sfs64_allocate(cap,4,(struct sfs64_inventory){&full,1},empty,1,out,8,&n)==SFS64_ALLOC_FULL);
    assert(sfs64_allocate(UINT64_MAX,UINT64_MAX-2,empty,empty,1024,out,8,&n)==SFS64_ALLOC_OK&&n==1);
    eq(out[0],UINT64_MAX-2,2);
    assert(sfs64_allocate(UINT64_MAX,4,empty,empty,UINT64_MAX,out,8,&n)==SFS64_ALLOC_OK&&n==1);
    eq(out[0],4,sfs64_sectors(UINT64_MAX));
    update_budget();
    exhaustive();
    compact_fragment_budget();
    compact_small_oracle();
    puts("STYLEFS ALLOC64 PASS: 65536 snapshot pairs / 655360 requests, union protection, fragmentation, full disk, 64-bit limits, map roundtrip");
}
