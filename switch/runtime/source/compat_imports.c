#include "compat_imports.h"

#include <stdint.h>
#include <string.h>

#include "android_asset_compat.h"
#include "android_loader_compat.h"
#include "android_ndk_optional_compat.h"
#include "media_compat.h"
#include "switch_portlibs_compat.h"

static char *const asset_import_names[] = {
    "AAssetManager_fromJava",
    "AAssetManager_open",
    "AAsset_close",
    "AAsset_getLength",
    "AAsset_read"
};

int ldoe_compat_imports_build(DynLibFunction *out,
                              size_t capacity,
                              size_t *count_out) {
  size_t media_count = 0;
  size_t optional_count = 0;
  size_t portlibs_count = 0;
  size_t loader_count = 0;
  size_t count = 0;
  DynLibFunction *media;
  DynLibFunction *optional;
  DynLibFunction *portlibs;
  DynLibFunction *loader;
    const size_t asset_count = sizeof(asset_import_names) / sizeof(asset_import_names[0]);

    if (count_out) *count_out = 0;
    if (!out || !count_out) return -1;

  media = ldoe_media_compat_imports(&media_count);
  optional = ldoe_ndk_optional_compat_imports(&optional_count);
  portlibs = ldoe_switch_portlibs_imports(&portlibs_count);
  loader = ldoe_android_loader_compat_imports(&loader_count);
  if (!media || !optional || !portlibs || !loader) return -1;
  if (media_count > capacity ||
      optional_count > capacity - media_count ||
      portlibs_count > capacity - media_count - optional_count ||
      asset_count > capacity - media_count - optional_count - portlibs_count ||
      loader_count > capacity - media_count - optional_count - portlibs_count - asset_count)
        return -2;

    for (size_t i = 0; i < media_count; ++i) {
        if (!media[i].symbol || !media[i].func) return -1;
        for (size_t j = 0; j < count; ++j)
            if (strcmp(out[j].symbol, media[i].symbol) == 0) return -1;
        out[count++] = media[i];
    }

    for (size_t i = 0; i < optional_count; ++i) {
        if (!optional[i].symbol || !optional[i].func) return -1;
        for (size_t j = 0; j < count; ++j)
            if (strcmp(out[j].symbol, optional[i].symbol) == 0) return -1;
        out[count++] = optional[i];
    }

    for (size_t i = 0; i < portlibs_count; ++i) {
        if (!portlibs[i].symbol || !portlibs[i].func) return -1;
        for (size_t j = 0; j < count; ++j)
            if (strcmp(out[j].symbol, portlibs[i].symbol) == 0) return -1;
        out[count++] = portlibs[i];
    }

  for (size_t i = 0; i < asset_count; ++i) {
        uintptr_t address = 0;
        if (!ldoe_android_asset_resolve(asset_import_names[i], &address) || !address)
            return -1;
        for (size_t j = 0; j < count; ++j)
            if (strcmp(out[j].symbol, asset_import_names[i]) == 0) return -1;
        out[count].symbol = asset_import_names[i];
        out[count].func = address;
        ++count;
    }

    for (size_t i = 0; i < loader_count; ++i) {
        if (!loader[i].symbol || !loader[i].func) return -1;
        for (size_t j = 0; j < count; ++j)
            if (strcmp(out[j].symbol, loader[i].symbol) == 0) return -1;
        out[count++] = loader[i];
    }

    *count_out = count;
    return 0;
}

int ldoe_compat_versioned_imports_build(DynLibVersionFunction *out,
                                        size_t capacity,
                                        size_t *count_out) {
    size_t count = 0;
    size_t portlibs_count = 0;
    const DynLibVersionFunction *portlibs;

    if (count_out) *count_out = 0;
    if (!out || !count_out) return -1;
    portlibs = ldoe_switch_portlibs_versioned_imports(&portlibs_count);
    if (!portlibs) return -1;
    if (portlibs_count > capacity) return -2;
    for (size_t i = 0; i < portlibs_count; ++i) {
        if (!portlibs[i].symbol || !portlibs[i].soname ||
            !portlibs[i].version || !portlibs[i].func)
            return -1;
        for (size_t j = 0; j < count; ++j) {
            if (strcmp(out[j].symbol, portlibs[i].symbol) == 0 &&
                strcmp(out[j].soname, portlibs[i].soname) == 0 &&
                strcmp(out[j].version, portlibs[i].version) == 0)
                return -1;
        }
        out[count++] = portlibs[i];
    }
    *count_out = count;
    return 0;
}
