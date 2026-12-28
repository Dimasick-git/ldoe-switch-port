#ifndef LDOE_DSO_PLAN_H
#define LDOE_DSO_PLAN_H

#include <stddef.h>
#include "so_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LDOE_DSO_PLAN_MAX_MODULES 64

typedef int (*LdoeDsoPlatformProviderFn)(const char *soname, void *userdata);

/*
 * Build a dependency-first constructor order from already-loaded modules.
 * Each module's DT_NEEDED list must still be available through so_base.
 * platform_provider returns >0 only for SONAMEs backed by a real host shim,
 * 0 when unavailable, or <0 on provider-query failure.
 *
 * Returns 0 on success, -1 for invalid arguments/provider error,
 * -2 for malformed dependency metadata, -3 for a missing dependency,
 * or -4 for a packaged dependency cycle. On success, order[] contains
 * indexes into modules[] and *order_count equals module_count.
 * On a missing dependency, missing_soname receives its SONAME if supplied.
 */
int ldoe_dso_build_order(
    so_module *const modules[],
    const char *const sonames[],
    size_t module_count,
    LdoeDsoPlatformProviderFn platform_provider,
    void *provider_userdata,
    size_t *order,
    size_t order_capacity,
    size_t *order_count,
    char *missing_soname,
    size_t missing_soname_capacity);

#ifdef __cplusplus
}
#endif

#endif
