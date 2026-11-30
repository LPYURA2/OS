#include "pool_context_capture_130.h"
static struct pg130_boot_context receipt;
static bool guid_same(const struct efi_guid *a,const struct efi_guid *b){
    const uint8_t *x=(const uint8_t *)a,*y=(const uint8_t *)b;
    unsigned diff=0;for(size_t i=0;i<16;i++)diff|=x[i]^y[i];return diff==0;
}
const struct pg130_boot_context *installed_pool_boot_context(void){
    return pg130_context_shape(&receipt)?&receipt:0;
}
bool pg130_capture(const struct efi_system_table *table,const struct efi_loaded_image *loaded){
    receipt=(struct pg130_boot_context){0};
    static const struct efi_guid guid=STYLEOS_POOL_CONTEXT_GUID,legacy=STYLEOS_UPDATE_CONTEXT_GUID;
    if(!table||table->hdr.signature!=EFI_SYSTEM_TABLE_SIGNATURE||!loaded||
       !loaded->parent_handle||loaded->load_options_size||
       table->number_of_table_entries>4096||
       (table->number_of_table_entries&&!table->configuration_table))return false;
    const struct efi_config_entry *entries=table->configuration_table;
    const struct pg130_boot_context *found=0;
    for(UINTN i=0;i<table->number_of_table_entries;i++){
        if(guid_same(&entries[i].guid,&legacy))return false;
        if(!guid_same(&entries[i].guid,&guid))continue;
        if(found||!entries[i].table)return false;
        found=entries[i].table;
    }
    if(!found)return false;
    /* Firmware-provided table pointer is trusted only at this stage.
     * Check the fixed header before copying the rest of the versioned ABI. */
    if(found->magic!=PG130_BOOT_MAGIC||found->version!=PG130_BOOT_VERSION||
       found->size!=sizeof receipt)return false;
    struct pg130_boot_context candidate;
    const uint8_t *src=(const uint8_t *)found;uint8_t *dst=(uint8_t *)&candidate;
    for(size_t i=0;i<sizeof candidate;i++)dst[i]=src[i];
    if(!pg130_context_shape(&candidate)||candidate.parent!=(uintptr_t)loaded->parent_handle)return false;
    receipt=candidate;return true;
}
