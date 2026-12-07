#ifndef STYLEOS_ATA_RUNTIME_48_H
#define STYLEOS_ATA_RUNTIME_48_H
#include <styleos/ata_runtime_863.h>
#define ATA48_SECTORS (UINT64_C(1)<<48)
/* LBA48 PIO on the attested secondary master. The platform guard checks
 * the command sequence and bounds on every operation. Discovery only
 * identifies geometry and supplies no authority to write. */
enum ata48_read_phase { ATA48_READ_IDLE, ATA48_READ_SELECT, ATA48_READ_DRQ,
    ATA48_READ_DATA, ATA48_READ_COMPLETE };
struct ata_runtime_48 {
    const struct ata_runtime_ops_863 *ops;
    void *context;
    uint64_t sectors;
    bool busy,bound,quarantined,pending_flush,slave;
    /* Read failure evidence, sticky while quarantined. No recovery grant. */
    enum ata48_read_phase read_phase;
    enum ata863_fault read_fault;
    unsigned read_polls;
    uint8_t read_status;
    /* Optional privileged one-sector data callbacks; installed once after
     * discovery. Each performs complete platform admission before and after
     * the serialized PIO burst. No DMA or multi-sector command. */
    bool (*read_sector_words)(void *,uint16_t [256]);
    bool (*write_sector_words)(void *,const uint16_t [256]);
};
bool ata48_geometry(const uint16_t words[256],uint64_t expected);
bool ata48_bind(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,
                void *,const char serial[20],uint64_t expected);
/* Explicit trusted two-device fixture; never a port or discovery grant. */
bool ata48_bind_slave(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,void *,const char serial[20],uint64_t);
bool ata48_discover(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,void *);
/* Supervisor-owned optional peer probe. Discovery conveys geometry only,
 * never authority to access a filesystem. Channel must be idle and the
 * master selected; caller must restore it even after a refused probe. */
bool ata48_discover_slave(struct ata_runtime_48 *,const struct ata_runtime_ops_863 *,void *);
/* Serialized channel handoff: caller proves no pending command/data/flush
 * on either device and authorizes ONLY device-control=2, drive-head=0xe0.
 * Permit floating/absent or idle error status on the old selection, but
 * never switch a busy or data-requesting device. Failure quarantines master. */
bool ata48_reselect_master(struct ata_runtime_48 *);
bool ata48_enable_sector_io(struct ata_runtime_48 *,bool (*)(void *,uint16_t [256]),
                            bool (*)(void *,const uint16_t [256]));
bool ata48_read(struct ata_runtime_48 *,uint64_t lba,uint8_t out[512]);
bool ata48_write(struct ata_runtime_48 *,uint64_t lba,const uint8_t in[512]);
bool ata48_flush(struct ata_runtime_48 *);
/* Clean final barrier; only a trusted quiescent supervisor. */
bool ata48_sync_clean(struct ata_runtime_48 *);
#endif
