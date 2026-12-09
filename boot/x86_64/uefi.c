#include "exit_boot.h"
#ifdef STYLEOS_CLEAN_INSTALLED_130
#include "physical_pool_132.h"
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
#include <styleos/native_ap_132.h>
#endif
#include "cpu_inventory_132.h"
#include <styleos/acpi_madt_806.h>
#endif
#include <styleos/arch.h>
#include <styleos/boot_memory.h>
#ifdef STYLEOS_INSTALLED_STYLEFS
#include <styleos/installed_update.h>
#include "pool_context_capture_130.h"
static struct iu_boot_ticket boot_trial;
static struct iu_boot_context boot_context;
const struct iu_boot_context *installed_boot_context(void){
    return boot_context.magic==IU_CONTEXT_MAGIC?&boot_context:0;
}
static void copy_update_context(const struct efi_system_table *table,
                                const struct efi_loaded_image *loaded){
    static const struct efi_guid guid=STYLEOS_UPDATE_CONTEXT_GUID;
    if(!loaded->parent_handle||table->number_of_table_entries>4096||
       (table->number_of_table_entries&&!table->configuration_table))return;
    const struct efi_config_entry *entries=table->configuration_table;
    const struct iu_boot_context *found=0;
    for(UINTN i=0;i<table->number_of_table_entries;i++){
        const uint8_t *a=(const uint8_t *)&entries[i].guid,*b=(const uint8_t *)&guid;
        unsigned diff=0;for(unsigned k=0;k<16;k++)diff|=a[k]^b[k];
        if(diff)continue;
        if(found||!entries[i].table)return;
        found=entries[i].table;
    }
    if(!found)return;
    struct iu_boot_context c;
    const uint8_t *src=(const uint8_t *)found;uint8_t *dst=(uint8_t *)&c;
    for(size_t i=0;i<sizeof c;i++)dst[i]=src[i];
    if(c.magic!=IU_CONTEXT_MAGIC||c.parent!=(uintptr_t)loaded->parent_handle||
       !c.build||!c.sequence||c.slot>1||c.trial>1||
       (!!c.trial)!=(boot_trial.magic==IU_BOOT_MAGIC))return;
    if(c.trial&&(c.build!=boot_trial.build||c.sequence!=boot_trial.sequence||
                 c.slot!=boot_trial.slot))return;
    boot_context=c;
}
const struct iu_boot_ticket *installed_trial_ticket(void){
    return boot_trial.magic==IU_BOOT_MAGIC?&boot_trial:0;
}
#endif
#if (defined(STYLEOS_TEST_DESKTOP_PREFLIGHT_850) || defined(STYLEOS_OWNED_SHELL_865)) || defined(STYLEOS_TEST_DESKTOP_DISPLAY) || defined(STYLEOS_DESKTOP_V0) || defined(STYLEOS_TEST_HW_PROBE_793) || defined(STYLEOS_TEST_PCI_PROBE_794) || defined(STYLEOS_TEST_PCI_APERTURE_795) || defined(STYLEOS_TEST_PCI_TOPOLOGY_796) || defined(STYLEOS_TEST_PCI_RANGE_799) || defined(STYLEOS_TEST_CACHE_800) || defined(STYLEOS_TEST_CACHE_801) || defined(STYLEOS_TEST_CACHE_803) || defined(STYLEOS_TEST_CACHE_804)
#include "desktop_display.h"
#endif

#ifdef STYLEOS_CLEAN_INSTALLED_130
static struct cpu132_inventory cpu132_snapshot;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
static struct cpu132_info *cpu132_temp;
#endif
const struct cpu132_inventory *cpu132_boot_inventory(void){return &cpu132_snapshot;}
static void cpu132_field(const char *name,uint64_t value){
    arch_putc(' ');arch_puts(name);arch_puts("=0x");
    for(int k=60;k>=0;k-=4)arch_putc("0123456789abcdef"[(value>>(unsigned)k)&15u]);
}
static void cpu132_cpuid(uint32_t leaf,uint32_t sub,uint32_t *a,uint32_t *b,uint32_t *c,uint32_t *d){
    __asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"0"(leaf),"2"(sub));
}
/* Prefer architectural x2APIC topology, including sparse IDs above 255.
 * Fall back to the initial xAPIC ID only if topology leaves are absent. */
static bool cpu132_live_apic(uint32_t *id){
    uint32_t max,b,c,d,a;cpu132_cpuid(0,0,&max,&b,&c,&d);
    if(max<1)return false;
    cpu132_cpuid(1,0,&a,&b,&c,&d);
    if(!(d&(1u<<9)))return false;
    uint32_t legacy=b>>24;
    const uint32_t leaves[]={0x1f,0xb};
    for(size_t i=0;i<sizeof leaves/sizeof *leaves;i++)if(max>=leaves[i]){
        cpu132_cpuid(leaves[i],0,&a,&b,&c,&d);
        if((b&0xffffu)&&((c>>8)&255u)){*id=d;return true;}
    }
    *id=legacy;return true;
}
static void cpu132_report(struct efi_boot_services *bs,const uint8_t *raw,size_t length){
    struct cpu132_summary cpu={0};struct acpi806_topology madt={0};
    enum cpu132_match ids=CPU132_UNKNOWN,bsp=CPU132_UNKNOWN;
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    EFI_STATUS rc=cpu132_read_retained(bs,&cpu,raw,length,&ids,&cpu132_temp);
#else
    EFI_STATUS rc=cpu132_read_checked(bs,&cpu,raw,length,&ids);
#endif
    uint32_t live=0;
    if(rc==EFI_SUCCESS&&cpu132_live_apic(&live))bsp=cpu.bsp_id==live?CPU132_EXACT:CPU132_CONFLICT;
    bool acpi=acpi806_copy_capture(&madt)!=0;
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1),"2"(0));
    cpu132_snapshot=(struct cpu132_inventory){.mp=cpu,.mp_status=rc,.madt_enabled=madt.enabled_lapics,
        .captured=true,.madt_known=acpi,.hypervisor_bit=(c>>31)!=0,.madt_ids=ids,.live_bsp=bsp};
    arch_puts("STYLEOS HW132 CPU");cpu132_field("hypervisor-bit",c>>31);
    cpu132_field("mp-status",rc);cpu132_field("madt-known",acpi);
    if(acpi)cpu132_field("madt-enabled",madt.enabled_lapics);
    if(rc==EFI_SUCCESS){
        cpu132_field("present",cpu.present);cpu132_field("enabled",cpu.enabled);
        cpu132_field("healthy-enabled",cpu.healthy_enabled);cpu132_field("packages",cpu.packages);
        cpu132_field("cores",cpu.cores);cpu132_field("bsp-id",cpu.bsp_id);
        cpu132_field("madt-count-agrees",acpi&&cpu.enabled==madt.enabled_lapics);
        cpu132_field("madt-ids",ids);cpu132_field("live-bsp",bsp);
    }
    /* Observation only: this never changes AP startup/admission or assumes
     * absence of the hypervisor bit proves native hardware. */
    arch_puts(" smp=disabled\n");
}
#endif
#if defined(STYLEOS_TEST_DMAR_808) || defined(STYLEOS_TEST_VTD_809)
void dmar808_capture(const struct efi_system_table *);
_Noreturn void dmar808_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPICA_CORE_821
void acpi821_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPICA_AML_822
void acpi822_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPICA_FIRMWARE_823
void acpi823_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPI_NAMESPACE_816
void pci816_capture(const struct efi_system_table *);
_Noreturn void pci816_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPI_HOSTBRIDGE_815
void pci815_capture(const struct efi_system_table *);
_Noreturn void pci815_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_PCI_ROOTBRIDGE_814
void pci814_capture(const struct efi_system_table *);
_Noreturn void pci814_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_PCI_MCFG_813
void pci813_capture(const struct efi_system_table *);
_Noreturn void pci813_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_812
void pci812_capture(const struct efi_system_table *);
_Noreturn void pci812_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_811
void pci811_capture(const struct efi_system_table *);
_Noreturn void pci811_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_IOMMU_810
void iommu810_capture(const struct efi_system_table *);
_Noreturn void iommu810_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_VTD_809
_Noreturn void vtd809_terminal(const struct boot_info *);
#endif
#if defined(STYLEOS_TEST_IRQ_DELIVERY_807) || (defined(STYLEOS_TEST_APIC_ROOT_842) || defined(STYLEOS_OWNED_SHELL_865))
void acpi806_capture(const struct efi_system_table *);
_Noreturn void irq807_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_ACPI_MADT_806
void acpi806_capture(const struct efi_system_table *);
_Noreturn void acpi806_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_IRQ_APIC_805
_Noreturn void irq805_terminal(const struct boot_info *);
#endif
#ifdef STYLEOS_TEST_HW_PROBE_793
#include <styleos/desktop_display.h>
_Noreturn void hw793_terminal(const struct boot_info *, const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_PCI_PROBE_794
#include <styleos/desktop_display.h>
_Noreturn void pci794_terminal(const struct boot_info *, const struct desktop_surface *);
#endif

#ifdef STYLEOS_TEST_CACHE_803
#include <styleos/desktop_display.h>
_Noreturn void cache803_terminal(const struct boot_info *,const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_CACHE_804
#include <styleos/desktop_display.h>
_Noreturn void cache804_terminal(const struct boot_info *,const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_CACHE_801
#include <styleos/desktop_display.h>
_Noreturn void cache801_terminal(const struct boot_info *,const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_CACHE_800
#include <styleos/desktop_display.h>
_Noreturn void cache800_terminal(const struct boot_info *,const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_PCI_RANGE_799
#include <styleos/desktop_display.h>
_Noreturn void pci799_terminal(const struct boot_info *, const struct desktop_surface *);
#endif
#ifdef STYLEOS_TEST_PCI_TOPOLOGY_796
#include <styleos/desktop_display.h>
_Noreturn void pci796_terminal(const struct boot_info *, const struct desktop_surface *);
#endif

#ifdef STYLEOS_TEST_PCI_APERTURE_795
#include <styleos/desktop_display.h>
_Noreturn void pci795_terminal(const struct boot_info *, const struct desktop_surface *);
#endif

#ifdef STYLEOS_DESKTOP_UPDATE
EFI_STATUS desk_update_boot(EFI_HANDLE, struct efi_boot_services *,
                            const struct efi_loaded_image *, struct efi_guid *);
#endif

#if defined(STYLEOS_TEST_PHYSICAL_ARENA_844) || (defined(STYLEOS_TEST_RUNTIME_ARENA_858) || defined(STYLEOS_OWNED_SHELL_865))
EFI_STATUS s844_reserve(struct efi_boot_services *);
#endif
static struct boot_range loaded_image;
#ifdef STYLEOS_CLEAN_INSTALLED_130
static struct styleos_map_scratch map_scratch;
#endif

static struct boot_info handoff = {
    .magic = STYLEOS_BOOT_MAGIC,
    .version = STYLEOS_BOOT_VERSION,
    .size = sizeof(struct boot_info),
    .arch = STYLEOS_ARCH_X86_64,
    .platform = STYLEOS_PLATFORM_UEFI,
    .uart_base = 0x3f8u,
};

_Noreturn void EFIAPI styleos_enter_kernel(const struct boot_info *);

static void firmware_error(struct efi_system_table *table)
{
    if (table != NULL && table->con_out != NULL &&
        table->con_out->output_string != NULL)
        (void)table->con_out->output_string(
            table->con_out, (CHAR16 *)u"StyleOS boot error; see COM1 diagnostics.\r\n");
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, struct efi_system_table *table)
{
    EFI_STATUS status;
    arch_console_init();
    arch_puts("STYLEOS x86_64 UEFI entry\n");

    if (table == NULL || table->hdr.signature != EFI_SYSTEM_TABLE_SIGNATURE ||
        table->hdr.header_size < sizeof(struct efi_system_table)) {
        arch_puts("STYLEOS BOOT_ERROR invalid UEFI system table\n");
        return EFI_INVALID_PARAMETER;
    }
    if (table->boot_services == NULL ||
        table->boot_services->hdr.signature != EFI_BOOT_SERVICES_SIGNATURE ||
        table->boot_services->hdr.header_size < sizeof(struct efi_boot_services)) {
        arch_puts("STYLEOS BOOT_ERROR invalid UEFI boot services\n");
        firmware_error(table);
        return EFI_INVALID_PARAMETER;
    }
    struct efi_guid loaded_image_guid = {
        0x5b1b31a1, 0x9562, 0x11d2,
        {0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}
    };
    void *interface = NULL;
    if (!table->boot_services->handle_protocol ||
        table->boot_services->handle_protocol(image, &loaded_image_guid,
                                               &interface) != EFI_SUCCESS ||
        !interface) {
        arch_puts("STYLEOS BOOT_ERROR Loaded Image unavailable\n");
        return EFI_UNSUPPORTED;
    }
    const struct efi_loaded_image *loaded = interface;
#ifdef STYLEOS_INSTALLED_STYLEFS
    if(loaded->parent_handle&&loaded->load_options&&loaded->load_options_size==sizeof boot_trial){
        const uint8_t *src=loaded->load_options;uint8_t *dst=(uint8_t *)&boot_trial;
        for(size_t i=0;i<sizeof boot_trial;i++)dst[i]=src[i];
        if(boot_trial.magic!=IU_BOOT_MAGIC||boot_trial.reserved||boot_trial.slot>1||
           !boot_trial.sequence||!boot_trial.build)boot_trial=(struct iu_boot_ticket){0};
    }
    copy_update_context(table,loaded);
    if(pg130_capture(table,loaded))arch_puts("STYLEOS POOL CONTEXT COPIED\n");
#endif
    if (!loaded->image_base ||
        bm_extent((uintptr_t)loaded->image_base, loaded->image_size,
                  &loaded_image)) {
        arch_puts("STYLEOS BOOT_ERROR invalid Loaded Image extent\n");
        return EFI_INVALID_PARAMETER;
    }
#ifdef STYLEOS_DESKTOP_UPDATE
    status = desk_update_boot(image, table->boot_services, loaded, &loaded_image_guid);
    if (status != EFI_SUCCESS) return status;
#endif
#if (defined(STYLEOS_TEST_DESKTOP_PREFLIGHT_850) || defined(STYLEOS_OWNED_SHELL_865)) || defined(STYLEOS_TEST_DESKTOP_DISPLAY) || defined(STYLEOS_DESKTOP_V0) || defined(STYLEOS_TEST_HW_PROBE_793) || defined(STYLEOS_TEST_PCI_PROBE_794) || defined(STYLEOS_TEST_PCI_APERTURE_795) || defined(STYLEOS_TEST_PCI_TOPOLOGY_796) || defined(STYLEOS_TEST_PCI_RANGE_799) || defined(STYLEOS_TEST_CACHE_800) || defined(STYLEOS_TEST_CACHE_801) || defined(STYLEOS_TEST_CACHE_803) || defined(STYLEOS_TEST_CACHE_804)
    desktop_capture_uefi_mode(table->boot_services);
#endif
#if defined(STYLEOS_TEST_ACPI_MADT_806) || defined(STYLEOS_TEST_IRQ_DELIVERY_807) || (defined(STYLEOS_TEST_APIC_ROOT_842) || defined(STYLEOS_OWNED_SHELL_865))
#ifdef STYLEOS_CLEAN_INSTALLED_130
    const uint8_t *madt_source=0;size_t madt_bytes=0;
    extern void acpi806_capture_source(const struct efi_system_table *,const uint8_t **,size_t *);
    acpi806_capture_source(table,&madt_source,&madt_bytes);
    cpu132_report(table->boot_services,madt_source,madt_bytes);
#else
    acpi806_capture(table);
#endif
#endif
#if defined(STYLEOS_TEST_DMAR_808) || defined(STYLEOS_TEST_VTD_809)
    dmar808_capture(table);
#endif
#ifdef STYLEOS_TEST_IOMMU_810
    iommu810_capture(table);
#endif
#ifdef STYLEOS_TEST_ACPI_NAMESPACE_816
    pci816_capture(table);
#endif
#ifdef STYLEOS_TEST_ACPI_HOSTBRIDGE_815
    pci815_capture(table);
#endif
#ifdef STYLEOS_TEST_PCI_ROOTBRIDGE_814
    pci814_capture(table);
#endif
#ifdef STYLEOS_TEST_PCI_MCFG_813
    pci813_capture(table);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_812
    pci812_capture(table);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_811
    pci811_capture(table);
#endif
#if !defined(STYLEOS_PM132_NATIVE_EXECUTOR) && (defined(STYLEOS_TEST_PHYSICAL_ARENA_844) || defined(STYLEOS_TEST_RUNTIME_ARENA_858) || defined(STYLEOS_OWNED_SHELL_865))
    status=s844_reserve(table->boot_services);
    if(status!=EFI_SUCCESS){arch_puts("STYLEOS S844 FAIL EFI reserve\n");arch_halt();}
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
#ifdef STYLEOS_PM132_NATIVE_EXECUTOR
    bool exact=cpu132_temp&&cpu132_snapshot.madt_known&&cpu132_snapshot.madt_ids==CPU132_EXACT&&
        cpu132_snapshot.live_bsp==CPU132_EXACT&&cpu132_snapshot.mp.enabled==cpu132_snapshot.madt_enabled;
    if(exact&&cpu132_snapshot.mp.enabled>1){
        status=s132_ap_reserve(table->boot_services,cpu132_temp,&cpu132_snapshot.mp);
        if(status!=EFI_SUCCESS){arch_puts("STYLEOS PM132 AP FAIL reserve\n");arch_halt();}
    }
    status=s132_pool_reserve_roster(table->boot_services,exact?cpu132_temp:0,exact?&cpu132_snapshot.mp:0);
    if(cpu132_temp){
        if(table->boot_services->free_pool(cpu132_temp)!=EFI_SUCCESS)arch_halt();
        cpu132_temp=0;
    }
#else
    status=s132_pool_reserve(table->boot_services);
#endif
    if(status==EFI_OUT_OF_RESOURCES)arch_puts("STYLEOS PM132 pool unavailable\n");
    else if(status!=EFI_SUCCESS){arch_puts("STYLEOS PM132 EFI reservation failed\n");arch_halt();}
#endif
    arch_puts("STYLEOS x86_64 acquiring memory map\n");
#ifdef STYLEOS_CLEAN_INSTALLED_130
    status = styleos_exit_boot_services_census(table->boot_services,image,&handoff,&map_scratch);
#else
    status = styleos_exit_boot_services(table->boot_services, image, &handoff);
#endif
    if (status != EFI_SUCCESS) {
        arch_puts("STYLEOS BOOT_ERROR GetMemoryMap/ExitBootServices failed\n");
        arch_puts("STYLEOS UEFI status 0x");
        for (int shift = 60; shift >= 0; shift -= 4)
            arch_putc("0123456789abcdef"[(status >> shift) & 15u]);
        arch_puts("\n");
        /* ExitBootServices can partially shut firmware down even on failure.
         * Do not call its console protocols or resume the firmware after an
         * unsuccessful attempt. A failed handoff is terminal in this prototype. */
        arch_halt();
    }

    /* No UEFI interface may be used below this point. */
    __asm__ volatile ("cli" ::: "memory");
    arch_puts("STYLEOS x86_64 ExitBootServices OK\n");
#ifdef STYLEOS_TEST_GUEST_PLAN_837
    styleos_enter_kernel(&handoff);
#endif
#ifdef STYLEOS_TEST_IOMMU_810
    iommu810_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPICA_CORE_821
    acpi821_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPICA_AML_822
    acpi822_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPICA_FIRMWARE_823
    acpi823_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPI_NAMESPACE_816
    pci816_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPI_HOSTBRIDGE_815
    pci815_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_PCI_ROOTBRIDGE_814
    pci814_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_PCI_MCFG_813
    pci813_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_812
    pci812_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_PCI_REQUESTER_811
    pci811_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_VTD_809
    vtd809_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_DMAR_808
    dmar808_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_IRQ_DELIVERY_807
    irq807_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_ACPI_MADT_806
    acpi806_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_IRQ_APIC_805
    irq805_terminal(&handoff);
#endif
#ifdef STYLEOS_TEST_HW_PROBE_793
    hw793_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_PCI_PROBE_794
    pci794_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_CACHE_804
    cache804_terminal(&handoff,desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_CACHE_803
    cache803_terminal(&handoff,desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_CACHE_801
    cache801_terminal(&handoff,desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_CACHE_800
    cache800_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_PCI_RANGE_799
    pci799_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_PCI_TOPOLOGY_796
    pci796_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_PCI_APERTURE_795
    pci795_terminal(&handoff, desktop_platform_surface());
#endif
#ifdef STYLEOS_TEST_INVALID_BOOT_INFO
    handoff.magic = 0;
#endif
    styleos_enter_kernel(&handoff);
}


extern const unsigned char styleos_stack_bottom[], styleos_stack_top[];

enum boot_memory_error boot_memory_collect(const struct boot_info *info,
                                            struct boot_memory_map *map,
                                            struct boot_memory_live *live)
{
    live->image = loaded_image;
    live->stack = (struct boot_range){(uintptr_t)styleos_stack_bottom,
                                     (uintptr_t)styleos_stack_top};
    enum boot_memory_error e = bm_extent((uintptr_t)info, sizeof(*info),
                                          &live->handoff);
    if (e) return e;
    e = bm_extent(info->memory_map, info->memory_map_size, &live->source);
    if (e) return e;
    size_t size = info->memory_map_size;
#ifdef STYLEOS_TEST_INVALID_MEMORY_MAP
    --size; /* Drop a byte of the last descriptor; leave boot_info intact. */
#endif
#ifdef STYLEOS_CLEAN_INSTALLED_130
    /* The allocation was made by this same image before EBS. Raw firmware
     * bytes remain unchanged; scratch is not consulted after root activation. */
    if(info==&handoff&&map_scratch.index){
        map->uefi_index=map_scratch.index;map->uefi_index_capacity=map_scratch.capacity;
        map->uefi_tables=map_scratch.tables;map->uefi_ranges=map_scratch.ranges;
        struct boot_memory_evidence evidence={.live=*live,.map=map};
        e=bm_efi_validate_evidence(&evidence,(const void *)(uintptr_t)info->memory_map,
            size,info->descriptor_size,info->descriptor_version);
        if(e)return e;
        return bm_uefi_parse_indexed(map,(const void *)(uintptr_t)info->memory_map,
            size,info->descriptor_size,info->descriptor_version,map_scratch.index,map_scratch.capacity);
    }
#endif
    return bm_uefi_parse(map, (const void *)(uintptr_t)info->memory_map,
                         size, info->descriptor_size, info->descriptor_version);
}
