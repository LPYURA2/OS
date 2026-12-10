#ifndef STYLEOS_X64_NATIVE_DEEP_DROP_H
#define STYLEOS_X64_NATIVE_DEEP_DROP_H
#include <styleos/deep_drop_ipc.h>
#include <styleos/runtime_bank_862.h>
void native_drop_reconcile(void);
enum dd_status native_drop_call(const struct rt862_selection *,unsigned op,uint64_t id,
                                uint64_t address,uint64_t size,uint64_t *result);
#if defined(STYLEOS_LIVE_VOLUME_39) && defined(STYLEOS_OWNED_SHELL_865)
#include <styleos/deep_drop_destination_133.h>
/* Trusted directory picker only; no user path or ID admission. */
enum po64_status native_drop_file_admit_destination(uint64_t,struct ex111_scope *,const uint8_t *,size_t);
enum po64_status native_drop_file_request(struct ex111_scope *,struct nf85_service *,struct nf85_owner,const uint8_t *,size_t);
enum po64_status native_drop_file_take(struct nf85_owner,uint8_t *,size_t);
enum po64_status native_drop_file_cancel(struct nf85_owner,uint64_t);
bool native_drop_file_before_unmount(struct po64_service *);
bool native_drop_scope_borrowed(const struct ex111_scope *);
bool native_drop_file_idle(void);
#include <styleos/explorer_contexts_133.h>
void native_drop_file_pump(struct ex133_contexts *,struct nf85_service *);
#endif
#endif
