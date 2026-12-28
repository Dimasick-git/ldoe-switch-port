#ifndef LDOE_ANDROID_ASSET_COMPAT_H
#define LDOE_ANDROID_ASSET_COMPAT_H

#include <stddef.h>
#include <stdint.h>

/*
 * File-backed subset of Android's AAssetManager API for APK assets already
 * extracted beneath stage_root by apk_stage_extract(). The path argument to
 * AAssetManager_open is APK-assets-relative (for example bin/Data/foo); an
 * optional leading "assets/" is accepted for Unity callers that pass the APK
 * entry-style path.
 */
int ldoe_android_asset_set_stage_root(const char *stage_root);
void *ldoe_android_asset_manager_from_java(void *env, void *java_manager);
void *ldoe_android_asset_manager_open(void *manager, const char *path, int mode);
void ldoe_android_asset_close(void *asset);
int64_t ldoe_android_asset_get_length(void *asset);
int ldoe_android_asset_read(void *asset, void *buffer, size_t count);

/* Return 1 and write the function address for an implemented imported name. */
int ldoe_android_asset_resolve(const char *name, uintptr_t *address);

#endif
