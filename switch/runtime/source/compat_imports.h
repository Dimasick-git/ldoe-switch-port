#ifndef LDOE_COMPAT_IMPORTS_H
#define LDOE_COMPAT_IMPORTS_H

#include <stddef.h>
#include "so_util.h"

/*
 * Copy current name-only compatibility providers into caller storage for
 * so_resolve(). Returns 0 on success, -1 for invalid/provider errors, or -2
 * when capacity is insufficient. This deliberately incomplete table includes
 * fail-closed Android image/choreographer symbols and selected Switch-portlibs
 * exports (zlib, glGetString, math, and stdio aliases), plus dlopen/dlsym/
 * dlclose/dlerror shims for modules already mapped by a DSO transaction. Those
 * loader shims do not load new files. The fail-closed NDK entries are not
 * implementations; full Android libc, EGL/GLES, JNI, and media playback support
 * are absent.
 */
int ldoe_compat_imports_build(DynLibFunction *out,
                              size_t capacity,
                              size_t *count_out);

/* Build exact GNU-version providers separately from name-only shims. The
 * current registry contains only remainderf from libm.so at version LIBC. */
int ldoe_compat_versioned_imports_build(DynLibVersionFunction *out,
                                        size_t capacity,
                                        size_t *count_out);

#endif
