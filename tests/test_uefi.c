#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exit_boot.h"

enum scenario {
    NORMAL, STALE_KEY, MAP_GROWS, ALLOCATION_FAILS, MAP_FAILS,
    EXIT_FAILS, NEVER_STABLE, NEVER_FITS, BAD_DESCRIPTOR, HUGE_MAP, NULL_ALLOCATION, LARGE_MAP, BAD_GROWTH
};
static enum scenario scenario;
static unsigned int get_calls, allocate_calls, free_calls, exit_calls;
static UINTN latest_key;
static int exited;

static EFI_STATUS EFIAPI get_map(UINTN *size, struct efi_memory_descriptor *map,
                                 UINTN *key, UINTN *stride, uint32_t *version)
{
    assert(!exited);
    ++get_calls;
    *stride = 48;
    *version = 1;
    if (scenario == MAP_FAILS)
        return EFI_DEVICE_ERROR;
    if (scenario == HUGE_MAP) {
        *size = UINT64_MAX - UINT64_MAX % 48;
        return EFI_BUFFER_TOO_SMALL;
    }
    if (map == NULL) {
        *size = scenario == LARGE_MAP ? 48u*200000u : 96u;
        return EFI_BUFFER_TOO_SMALL;
    }
    if (scenario == BAD_GROWTH) return EFI_BUFFER_TOO_SMALL;
    if (scenario == LARGE_MAP) {
        assert(*size >= 48u*200000u);
        memset(map, 0, 48u*200000u);
        for (size_t i = 0; i < 200000u; ++i) {
            struct efi_memory_descriptor d = {.type=7,
                .physical_start=UINT64_C(0x100000000)+i*4096u,
                .number_of_pages=1, .attribute=8};
            memcpy((unsigned char *)map+i*48u, &d, sizeof d);
        }
        *size = 48u*200000u;
        *key = ++latest_key;
        return EFI_SUCCESS;
    }
    if (scenario == NEVER_FITS) {
        *size += 48;
        return EFI_BUFFER_TOO_SMALL;
    }
    if (scenario == MAP_GROWS && get_calls == 2) {
        *size = 640;
        return EFI_BUFFER_TOO_SMALL;
    }
    assert(*size >= 96);
    memset(map, 0, 96);
    *size = 96;
    *key = ++latest_key;
    if (scenario == BAD_DESCRIPTOR)
        *stride = 39;
    return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI allocate_pool(uint32_t type, UINTN size, void **buffer)
{
    assert(!exited);
    assert(type == EFI_LOADER_DATA);
    assert(size > 0);
    ++allocate_calls;
    if (scenario == ALLOCATION_FAILS)
        return EFI_OUT_OF_RESOURCES;
    if (scenario == NULL_ALLOCATION) {
        *buffer = NULL;
        return EFI_SUCCESS;
    }
    *buffer = malloc((size_t)size);
    assert(*buffer != NULL);
    return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI free_pool(void *buffer)
{
    assert(!exited);
    assert(buffer != NULL);
    ++free_calls;
    free(buffer);
    return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI exit_services(EFI_HANDLE image, UINTN key)
{
    assert(!exited);
    assert(image == (EFI_HANDLE)(uintptr_t)1);
    assert(key == latest_key);
    ++exit_calls;
    if (scenario == EXIT_FAILS)
        return EFI_DEVICE_ERROR;
    if (scenario == NEVER_STABLE || (scenario == STALE_KEY && exit_calls == 1))
        return EFI_INVALID_PARAMETER;
    exited = 1;
    return EFI_SUCCESS;
}

static struct efi_boot_services services = {
    .get_memory_map = get_map,
    .allocate_pool = allocate_pool,
    .free_pool = free_pool,
    .exit_boot_services = exit_services,
};

static EFI_STATUS run(enum scenario value, struct boot_info *info)
{
    scenario = value;
    get_calls = allocate_calls = free_calls = exit_calls = 0;
    latest_key = 0;
    exited = 0;
    memset(info, 0, sizeof(*info));
    return styleos_exit_boot_services(&services, (EFI_HANDLE)(uintptr_t)1, info);
}

static void release_successful_map(struct boot_info *info)
{
    assert(exited);
    assert(info->flags == STYLEOS_BOOT_EXITED_SERVICES);
    assert(info->memory_map != 0 && info->memory_map_size == (scenario == LARGE_MAP ? 48u*200000u : 96u));
    assert(info->descriptor_size == 48 && info->descriptor_version == 1);
    /* Host test cleanup, not a firmware call after ExitBootServices. */
    free((void *)(uintptr_t)info->memory_map);
}

int main(void)
{
    struct boot_info info;
    UINTN cap = 123;
    assert(styleos_map_capacity(48,48,UINT64_MAX,&cap)==EFI_OUT_OF_RESOURCES && cap==123);
    assert(styleos_map_capacity(48,41,8,&cap)==EFI_INVALID_PARAMETER && cap==123);
    assert(styleos_map_capacity(48,48,8,&cap)==EFI_SUCCESS && cap==432);
    assert(run(NORMAL, &info) == EFI_SUCCESS);
    assert(get_calls == 2 && allocate_calls == 1 && free_calls == 0 && exit_calls == 1);
    release_successful_map(&info);

    assert(run(STALE_KEY, &info) == EFI_SUCCESS);
    assert(get_calls == 3 && allocate_calls == 1 && free_calls == 0 && exit_calls == 2);
    release_successful_map(&info);

    assert(run(MAP_GROWS, &info) == EFI_SUCCESS);
    assert(get_calls == 3 && allocate_calls == 2 && free_calls == 1 && exit_calls == 1);
    release_successful_map(&info);

    assert(run(ALLOCATION_FAILS, &info) == EFI_OUT_OF_RESOURCES);
    assert(allocate_calls == 1 && exit_calls == 0 && free_calls == 0);
    assert(info.flags == 0 && info.memory_map == 0);

    assert(run(MAP_FAILS, &info) == EFI_DEVICE_ERROR);
    assert(allocate_calls == 0 && exit_calls == 0);

    assert(run(EXIT_FAILS, &info) == EFI_DEVICE_ERROR);
    assert(exit_calls == 1 && free_calls == 1);
    assert(info.memory_map == 0 && info.flags == 0);

    assert(run(NEVER_FITS, &info) == EFI_ABORTED);
    assert(get_calls == STYLEOS_EBS_MAX_ATTEMPTS && exit_calls == 0);
    assert(allocate_calls == free_calls && info.flags == 0);

    assert(run(NEVER_STABLE, &info) == EFI_ABORTED);
    assert(get_calls == STYLEOS_EBS_MAX_ATTEMPTS && exit_calls > 1 && free_calls == 1);
    assert(info.memory_map == 0 && info.flags == 0);

    assert(run(BAD_DESCRIPTOR, &info) == EFI_INVALID_PARAMETER);
    assert(exit_calls == 0 && free_calls == 1);

    assert(run(HUGE_MAP, &info) == EFI_OUT_OF_RESOURCES);
    assert(allocate_calls == 0 && exit_calls == 0);

    assert(run(LARGE_MAP, &info) == EFI_SUCCESS);
    assert(allocate_calls == 1 && exit_calls == 1 && free_calls == 0);
    release_successful_map(&info);
    assert(run(BAD_GROWTH, &info) == EFI_INVALID_PARAMETER);
    assert(allocate_calls == 1 && exit_calls == 0 && free_calls == 1);

    struct styleos_map_scratch scratch={0};
    scenario=LARGE_MAP;get_calls=allocate_calls=free_calls=exit_calls=0;exited=0;latest_key=0;memset(&info,0,sizeof info);
    assert(styleos_exit_boot_services_indexed(&services,(EFI_HANDLE)(uintptr_t)1,&info,&scratch)==EFI_SUCCESS);
    assert(scratch.capacity>=200000 && (uintptr_t)scratch.index>=info.memory_map+info.memory_map_size);
    assert(bm_efi_index_build((void*)(uintptr_t)info.memory_map,info.memory_map_size,48,1,scratch.index,scratch.capacity)==BM_OK);
    assert(scratch.index[199999].offset==199999*48u);
    release_successful_map(&info);
    scenario=ALLOCATION_FAILS;exited=0;memset(&info,0,sizeof info);
    assert(styleos_exit_boot_services_indexed(&services,(EFI_HANDLE)(uintptr_t)1,&info,&scratch)==EFI_OUT_OF_RESOURCES);
    assert(!scratch.index&&!scratch.capacity);
    scenario=LARGE_MAP;get_calls=allocate_calls=free_calls=exit_calls=0;exited=0;latest_key=0;memset(&info,0,sizeof info);
    assert(styleos_exit_boot_services_census(&services,(EFI_HANDLE)(uintptr_t)1,&info,&scratch)==EFI_SUCCESS);
    assert(allocate_calls==2&&free_calls==1&&get_calls==3&&exit_calls==1);
    assert(scratch.tables.capacity==scratch.capacity&&scratch.tables.bytes==bm_table_storage_bytes(200000));
    assert(scratch.ranges.capacity==scratch.capacity+3&&scratch.ranges.base);
    assert(scratch.ranges.backing.start==(uintptr_t)scratch.ranges.base);
    assert(!(scratch.ranges.backing.start&4095)&&scratch.ranges.backing.start>=(uintptr_t)scratch.tables.bits+scratch.tables.bytes);
    assert(scratch.ranges.backing.end-scratch.ranges.backing.start==bm_range_bytes(scratch.ranges.capacity));
    scratch.ranges.base[3*scratch.ranges.capacity-1]=(struct boot_range){1,2};
    assert(!bm_range_bytes(SIZE_MAX));
    struct bm_efi_table_census c;
    assert(bm_efi_index_build((void*)(uintptr_t)info.memory_map,info.memory_map_size,48,1,scratch.index,scratch.capacity)==BM_OK);
    assert(bm_efi_table_init(&c,(void*)(uintptr_t)info.memory_map,scratch.index,200000,scratch.tables));
    for(size_t i=0;i<200000;i+=17)assert(bm_efi_table_remember(&c,UINT64_C(0x100000000)+i*4096u));
    size_t cursor=0,count=0;uint64_t page;
    while(bm_efi_table_next(&c,&cursor,&page)){assert(page==UINT64_C(0x100000000)+count*17*4096u);++count;}
    assert(count==c.seen&&count==(200000+16)/17);
    assert(!bm_efi_table_remember(&c,UINT64_C(0x100000000)+200000u*4096u));
    release_successful_map(&info);
    puts("UEFI dynamic census: final map refreshed after allocation, 11765 observed sparse frames PASS");
    assert(run(NULL_ALLOCATION, &info) == EFI_OUT_OF_RESOURCES);
    assert(exit_calls == 0 && free_calls == 0);

    assert(styleos_exit_boot_services(NULL, (EFI_HANDLE)(uintptr_t)1, &info) ==
           EFI_INVALID_PARAMETER);
    assert(styleos_exit_boot_services(&services, NULL, &info) == EFI_INVALID_PARAMETER);
    assert(styleos_exit_boot_services(&services, (EFI_HANDLE)(uintptr_t)1, NULL) ==
           EFI_INVALID_PARAMETER);
    puts("UEFI HOST TESTS PASS: map, stale key, growth, failures, bounded retries, >8 MiB, invalid growth (16 cases)");
    return 0;
}
