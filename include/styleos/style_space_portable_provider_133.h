#ifndef STYLEOS_SPACE_PORTABLE_PROVIDER_133_H
#define STYLEOS_SPACE_PORTABLE_PROVIDER_133_H
#include <styleos/style_space_portable_manifest_133.h>
#include "../../sdk/native/include/styleos/space_portable_v1.h"
/* Shared provider for declared self-contained logical state. Independent of
 * title, signer, installer source and package digest. Exact package bytes
 * and immutable saved row are separately checked by the catalog bridge.
 * State is untrusted input to the receiving app; never interpret it as an
 * address, permission, dependency, or instruction to the supervisor. */
static inline enum po64_status sp133_pp_convert(void *ctx,const struct sp133_pm_package *p,
 uint64_t schema,const uint8_t *state,size_t bytes,uint64_t *out_schema,const uint8_t **out,size_t *n){
 (void)ctx;
 if(!p||!styleos_package_size_valid(p->bytes)||!out_schema||!out||!n||(bytes&&!state))return PO64_INVALID;
 if(!sty_space_portable_schema_valid(schema))return PO64_DENIED;
 *out_schema=schema;*out=state;*n=bytes;return PO64_OK;
}
static inline enum po64_status sp133_pp_provider(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w){
 (void)ctx;
 if(!g||!p||!w||!g->packages||w->kind!=SP133_PM_PACKAGE||!w->package||w->package>g->package_count||
    p!=&g->packages[w->package-1]||!styleos_package_size_valid(p->bytes)||(w->state_bytes&&!w->state))return PO64_INVALID;
 return sty_space_portable_schema_valid(w->schema)?PO64_OK:PO64_DENIED;
}
static inline enum po64_status sp133_pp_review(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w,uint64_t schema,const uint8_t *state,size_t bytes){
 enum po64_status rc=sp133_pp_provider(ctx,g,p,w);if(rc!=PO64_OK)return rc;
 if((bytes&&!state)||schema!=w->schema||bytes!=w->state_bytes||sp133_pm_cmp(state,bytes,w->state,w->state_bytes))return PO64_STALE;
 return PO64_OK;
}
static inline enum po64_status sp133_pp_localize(void *ctx,const struct sp133_pm_group *g,
 const struct sp133_pm_package *p,const struct sp133_pm_window *w,uint64_t *schema,const uint8_t **state,size_t *bytes){
 if(!schema||!state||!bytes)return PO64_INVALID;
 enum po64_status rc=sp133_pp_provider(ctx,g,p,w);if(rc!=PO64_OK)return rc;
 *schema=w->schema;*state=w->state;*bytes=w->state_bytes;return PO64_OK;
}
#endif
