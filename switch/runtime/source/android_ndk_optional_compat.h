#ifndef LDOE_ANDROID_NDK_OPTIONAL_COMPAT_H
#define LDOE_ANDROID_NDK_OPTIONAL_COMPAT_H

#include <stddef.h>
#include "so_util.h"

/* Symbols are registered only to return explicit unsupported results. This is
 * not a camera, HardwareBuffer, Surface, or Choreographer implementation. */
DynLibFunction *ldoe_ndk_optional_compat_imports(size_t *count_out);

#endif
