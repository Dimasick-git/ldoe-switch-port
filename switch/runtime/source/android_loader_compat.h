#ifndef LDOE_ANDROID_LOADER_COMPAT_H
#define LDOE_ANDROID_LOADER_COMPAT_H

#include <stddef.h>
#include "so_util.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Narrow Bionic-loader bridge for modules already owned by an active DSO
 * transaction. dlopen only finds loaded modules; it does not read or map APK
 * files. dlclose releases this bridge's reference, not transaction ownership.
 */
void *ldoe_android_dlopen(const char *filename, int flags);
void *ldoe_android_dlsym(void *handle, const char *symbol);
int ldoe_android_dlclose(void *handle);
char *ldoe_android_dlerror(void);

typedef int (*LdoeAndroidDlopenPrepareFn)(so_module *module, void *userdata);
/* Called once on the first dlopen of a mapped module, before returning its handle. */
void ldoe_android_loader_compat_set_prepare(
    LdoeAndroidDlopenPrepareFn prepare_fn,
    void *userdata);

DynLibFunction *ldoe_android_loader_compat_imports(size_t *count_out);
/* Clear empty handle/error state between transactions; fails if handles remain. */
int ldoe_android_loader_compat_reset(void);

#ifdef __cplusplus
}
#endif

#endif
