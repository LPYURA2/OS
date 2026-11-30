#ifndef STYLEOS_INSTALLED_UPDATE_H
#define STYLEOS_INSTALLED_UPDATE_H
#include <styleos/installed_disk.h>

/* Trusted boot/update control only. The layout must come from installed_disk_open.
 * This interface does not authenticate a payload: the supervisor must verify it
 * before calling iu_publish or iu_accept. Never expose these calls through SDK. */
enum iu_phase { IU_IDLE, IU_PREPARING, IU_STAGED, IU_TRIAL };
enum iu_action { IU_PREPARE, IU_PUBLISH, IU_BEGIN_TRIAL, IU_ACCEPT, IU_ABORT, IU_REVERT };
struct iu_state {
    uint64_t sequence, active_build, candidate_build, previous_build, high_build;
    unsigned active, phase; /* active 0=A, 1=B; candidate/previous use other slot */
};
struct iu_io {
    void *context;
    installed_read read;
    bool (*write)(void *,uint64_t,const uint8_t [512]);
    bool (*flush)(void *);
};
struct iu_journal {
    struct iu_io io;
    struct installed_disk layout;
    struct iu_state state;
    unsigned copy;
    bool valid, writable;
};
/* Initial provisioning is only for an authenticated fresh installation.
 * Both control sectors must be entirely blank. */
bool iu_initialize(struct iu_journal *,const struct installed_disk *,const struct iu_io *,uint64_t build);
/* A single intact copy exposes only the recorded active slot, read-only.
 * No candidate or explicit rollback may be launched from degraded state. */
bool iu_open(struct iu_journal *,const struct installed_disk *,const struct iu_io *);
/* PREPARE must be durable before writing the inactive generation.
 * PUBLISH after authenticated durable readback; BEGIN_TRIAL before launch;
 * ACCEPT only after actual healthy trial; REVERT after validating previous.
 * build is used only by PREPARE; all other actions require zero. */
bool iu_change(struct iu_journal *,enum iu_action,uint64_t build);
/* Versioned, in-kernel trial receipt copied from the trusted EFI parent's
 * load options before ExitBootServices. Not a secret or a user capability.
 * The exact durable TRIAL state and disk identity must still match. */
#define IU_BOOT_MAGIC UINT64_C(0x3130424159545353)
struct iu_boot_ticket {
    uint64_t magic,sequence,build;
    uint8_t disk_id[16],control_id[16];
    uint32_t slot,reserved;
};
_Static_assert(sizeof(struct iu_boot_ticket)==64,"trial boot options ABI");
bool iu_make_ticket(const struct iu_journal *,struct iu_boot_ticket *);
bool iu_confirm_ticket(struct iu_journal *,const struct iu_boot_ticket *);
const struct iu_boot_ticket *installed_trial_ticket(void);
/* Separate UEFI configuration table, preserving the existing 64-byte
 * trial ticket ABI. The installed loader supplies its public trust anchor
 * only after verifying the running image. Firmware/ESP integrity is a
 * prerequisite; this is not Secure Boot or a cryptographic attestation. */
#define IU_CONTEXT_MAGIC UINT64_C(0x3158544359545353)
struct iu_boot_context {
    uint64_t magic,sequence,build,parent;
    uint8_t disk_id[16],control_id[16],data_id[16],public_key[32];
    uint32_t slot,trial;
};
_Static_assert(sizeof(struct iu_boot_context)==120,"installed context ABI");
bool iu_context_make(const struct iu_journal *,bool trial,uint64_t parent,
                     const uint8_t key[32],struct iu_boot_context *);
bool iu_context_match(const struct iu_journal *,const struct iu_boot_context *);
const struct iu_boot_context *installed_boot_context(void);
/* Single-use, separately bounded request sector (CONTROL+2). It is a
 * trusted supervisor intent, not a signature or SDK permission. A request
 * binds exact source name, signed payload digest, build and byte length.
 * The boot loader consumes it before staging and re-authenticates the file. */
struct iu_import_request {
    struct sd64_key name;
    uint64_t build,bytes; /* total envelope length */
    uint8_t digest[64];   /* signed payload SHA-512 */
};
enum iu_request_result { IU_REQ_NONE, IU_REQ_READY, IU_REQ_INVALID, IU_REQ_IO };
/* Parse only canonical envelope metadata from the exact selected file.
 * Not signature verification, not authorization. No output on failure.
 * The caller must read the header and length from the same file snapshot. */
bool iu_request_from_header(const struct sd64_key *,const uint8_t header[512],
                            uint64_t total,struct iu_import_request *);
bool iu_request_submit(struct iu_journal *,const struct iu_import_request *);
/* Inspect without consuming or writing; output unchanged unless READY. */
enum iu_request_result iu_request_peek(const struct iu_journal *,struct iu_import_request *);
enum iu_request_result iu_request_take(struct iu_journal *,struct iu_import_request *);
bool iu_request_cancel(struct iu_journal *);
/* Physical emptiness check in any valid redundant journal phase.
 * Not a request decoder or submission permission. Read-only, fail closed. */
bool iu_request_empty(const struct iu_journal *);
/* Trusted desktop supervisor API, not wired to UI or any user syscall yet. */
bool s130_queue_update(const struct iu_import_request *);
enum iu_request_result s130_update_status(struct iu_import_request *);
bool s130_cancel_update(void);
/* Read-only coherent view for a trusted update controller. A stored request
 * is not proof of signature verification. Previous build is recorded,
 * not a guarantee that its contents still authenticate. */
struct iu_view {
    struct iu_state state;
    struct iu_import_request request;
    enum iu_request_result request_status;
    bool writable, can_submit, can_cancel;
};
bool iu_view_read(const struct iu_journal *,struct iu_view *);
bool s130_read_update_view(struct iu_view *);
/* Exclusive trusted runtime I/O window. A valid, previously admitted boot
 * context is a prerequisite; it is not a user capability. Scope copies the
 * current inactive partition and permits no writes during preview. */
struct iu_scope {
    struct installed_part control,inactive,data;
    uint64_t sectors;
    bool stage;
};
bool iu_scope_open(const struct iu_journal *,const struct iu_boot_context *,
                   uint64_t sectors,bool stage,struct iu_scope *);
bool iu_scope_allow(const struct iu_scope *,uint64_t lba,bool write);
#endif
