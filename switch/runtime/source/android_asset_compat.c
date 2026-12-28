#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include "android_asset_compat.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define LDOE_ASSET_ROOT_CAP 1024
#define LDOE_ASSET_PATH_CAP 2048
#define LDOE_ASSET_TOKEN 0x41535354u

typedef struct ldoe_android_asset {
    uint32_t token;
    FILE *file;
    int64_t length;
} ldoe_android_asset;

static char g_stage_root[LDOE_ASSET_ROOT_CAP];
static int g_root_ready;
static unsigned char g_manager_token;

int ldoe_android_asset_set_stage_root(const char *stage_root) {
    size_t n;
    if (!stage_root || !*stage_root) return 0;
    n = strlen(stage_root);
    while (n > 0 && (stage_root[n - 1] == '/' || stage_root[n - 1] == '\\'))
        --n;
    if (n == 0 || n >= sizeof(g_stage_root)) return 0;
    memcpy(g_stage_root, stage_root, n);
    g_stage_root[n] = '\0';
    g_root_ready = 1;
    return 1;
}

void *ldoe_android_asset_manager_from_java(void *env, void *java_manager) {
    (void)env;
    (void)java_manager;
    return &g_manager_token;
}

static int safe_asset_path(const char *path) {
    const unsigned char *p = (const unsigned char *)path;
    const unsigned char *component = p;
    if (!p || !*p || *p == '/' || *p == '\\') return 0;
    for (; *p; ++p) {
        if (*p < 0x20 || *p == 0x7f || *p == '\\' || *p == ':') return 0;
        if (*p == '/') {
            size_t n = (size_t)(p - component);
            if (n == 0 || (n == 1 && component[0] == '.') ||
                (n == 2 && component[0] == '.' && component[1] == '.'))
                return 0;
            component = p + 1;
        }
    }
    if (component == p) return 0;
    if ((p - component == 1 && component[0] == '.') ||
        (p - component == 2 && component[0] == '.' && component[1] == '.'))
        return 0;
    return 1;
}

void *ldoe_android_asset_manager_open(void *manager, const char *path, int mode) {
    const char *relative = path;
    char resolved[LDOE_ASSET_PATH_CAP];
    struct stat st;
    ldoe_android_asset *asset;
    FILE *file;
    long length;
    int written;
    (void)manager;
    (void)mode;
    if (!g_root_ready || !path) return NULL;
    if (strncmp(relative, "assets/", 7) == 0) relative += 7;
    if (!safe_asset_path(relative)) return NULL;
    written = snprintf(resolved, sizeof(resolved), "%s/assets/%s", g_stage_root, relative);
    if (written < 0 || (size_t)written >= sizeof(resolved)) return NULL;
    if (stat(resolved, &st) != 0 || !S_ISREG(st.st_mode)) return NULL;
    file = fopen(resolved, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    asset = (ldoe_android_asset *)malloc(sizeof(*asset));
    if (!asset) {
        fclose(file);
        return NULL;
    }
    asset->token = LDOE_ASSET_TOKEN;
    asset->file = file;
    asset->length = (int64_t)length;
    return asset;
}

static ldoe_android_asset *as_asset(void *opaque) {
    ldoe_android_asset *asset = (ldoe_android_asset *)opaque;
    return asset && asset->token == LDOE_ASSET_TOKEN && asset->file ? asset : NULL;
}

void ldoe_android_asset_close(void *opaque) {
    ldoe_android_asset *asset = as_asset(opaque);
    if (!asset) return;
    asset->token = 0;
    (void)fclose(asset->file);
    asset->file = NULL;
    free(asset);
}

int64_t ldoe_android_asset_get_length(void *opaque) {
    ldoe_android_asset *asset = as_asset(opaque);
    return asset ? asset->length : -1;
}

int ldoe_android_asset_read(void *opaque, void *buffer, size_t count) {
    ldoe_android_asset *asset = as_asset(opaque);
    size_t bytes;
    if (!asset || (!buffer && count != 0)) return -1;
    if (count == 0) return 0;
    if (count > (size_t)INT_MAX) count = (size_t)INT_MAX;
    bytes = fread(buffer, 1, count, asset->file);
    if (bytes == 0 && ferror(asset->file)) return -1;
    return (int)bytes;
}

int ldoe_android_asset_resolve(const char *name, uintptr_t *address) {
    if (!name || !address) return 0;
    if (strcmp(name, "AAssetManager_fromJava") == 0)
        *address = (uintptr_t)&ldoe_android_asset_manager_from_java;
    else if (strcmp(name, "AAssetManager_open") == 0)
        *address = (uintptr_t)&ldoe_android_asset_manager_open;
    else if (strcmp(name, "AAsset_close") == 0)
        *address = (uintptr_t)&ldoe_android_asset_close;
    else if (strcmp(name, "AAsset_getLength") == 0)
        *address = (uintptr_t)&ldoe_android_asset_get_length;
    else if (strcmp(name, "AAsset_read") == 0)
        *address = (uintptr_t)&ldoe_android_asset_read;
    else
        return 0;
    return 1;
}
