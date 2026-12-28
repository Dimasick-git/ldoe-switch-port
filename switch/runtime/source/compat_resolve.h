#ifndef LDOE_COMPAT_RESOLVE_H
#define LDOE_COMPAT_RESOLVE_H

#include <stddef.h>
#include "so_util.h"

/*
 * Run the generic ELF resolver using the current incomplete name-only and exact
 * GNU-version compatibility-provider tables plus already-loaded module
 * exports. Returns so_resolve's unresolved strong-symbol count, or a negative
 * error. This does not claim full Android import coverage; callers must not run
 * constructors if unresolved_count is nonzero.
 */
int ldoe_so_resolve_with_compat(so_module *module,
                                int taint_missing_imports,
                                size_t *provider_count_out);

#endif
