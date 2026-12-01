#ifndef STYLEOS_ATA_RUNTIME_48_H
#define STYLEOS_ATA_RUNTIME_48_H
#include <styleos/ata_runtime_863.h>
#define ATA48_SECTORS (UINT64_C(1)<<48)
/* LBA48 PIO on the attested secondary master. The platform guard checks
 * the command sequence and bounds on every operation. Discovery only
 * identifies geometry and supplies no authority to write. */
struct ata_runtime_48 {
    const struct ata_runtime_ops_863 *ops;
    void *context;
    uint64_t sectors;
    bool busy,bound,quarantined,pending_flush,slave;
};
bool ata48_geometry(const uint16_t words[256],uint64_t expected);
bool ata48_bind(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,
                void *,const char serial[20],uint64_t expected);
/* Explicit trusted two-device fixture; never a port or discovery grant. */
bool ata48_bind_slave(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,void *,const char serial[20],uint64_t);
bool ata48_discover(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,void *);
bool ata48_read(struct ata_runtime_48 *,uint64_t lba,uint8_t out[512]);
bool ata48_write(struct ata_runtime_48 *,uint64_t lba,const uint8_t in[512]);
bool ata48_flush(struct ata_runtime_48 *);
/* Clean final barrier; only a trusted quiescent supervisor. */
bool ata48_sync_clean(struct ata_runtime_48 *);
#endif
