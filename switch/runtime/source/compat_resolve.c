#include "compat_resolve.h"

#include <limits.h>

#include "compat_imports.h"

#define LDOE_COMPAT_IMPORT_CAPACITY 128
#define LDOE_COMPAT_VERSIONED_IMPORT_CAPACITY 32

int ldoe_so_resolve_with_compat(so_module *module,
                                int taint_missing_imports,
                                size_t *provider_count_out) {
    DynLibFunction imports[LDOE_COMPAT_IMPORT_CAPACITY];
    DynLibVersionFunction versioned_imports[LDOE_COMPAT_VERSIONED_IMPORT_CAPACITY];
    size_t count = 0;
    size_t versioned_count = 0;
    int rc;

    if (provider_count_out) *provider_count_out = 0;
    if (!module) return -1;
    rc = ldoe_compat_imports_build(imports,
                                   LDOE_COMPAT_IMPORT_CAPACITY,
                                   &count);
    if (rc != 0 || count > (size_t)INT_MAX) return -1;
    rc = ldoe_compat_versioned_imports_build(
        versioned_imports, LDOE_COMPAT_VERSIONED_IMPORT_CAPACITY,
        &versioned_count);
    if (rc != 0) return -1;
    if (provider_count_out) *provider_count_out = count + versioned_count;
    return so_resolve_versioned(module, imports, (int)count,
                                versioned_imports, versioned_count,
                                taint_missing_imports);
}
