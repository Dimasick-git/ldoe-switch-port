#ifndef LDOE_MEDIA_COMPAT_H
#define LDOE_MEDIA_COMPAT_H

#include <stddef.h>
#include "so_util.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Returns ABI-matched failure shims for the Media NDK names imported by the
 * current APK. This does not implement codecs, extraction, or image readers;
 * callers must treat media playback as unsupported on this platform.
 */
DynLibFunction *ldoe_media_compat_imports(size_t *count_out);

#ifdef __cplusplus
}
#endif

#endif
