#include "android_loader_compat.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define LDOE_ANDROID_DL_MAX_HANDLES 64u
#define LDOE_ANDROID_DL_ERROR_CAP 192u

typedef struct LdoeAndroidDlHandle {
    so_module *module;
    unsigned int references;
} LdoeAndroidDlHandle;

static LdoeAndroidDlHandle g_handles[LDOE_ANDROID_DL_MAX_HANDLES];
static char g_dl_error[LDOE_ANDROID_DL_ERROR_CAP];
static int g_dl_error_pending;
static LdoeAndroidDlopenPrepareFn g_prepare_fn;
static void *g_prepare_userdata;

static void set_dl_error(const char *message) {
    (void)snprintf(g_dl_error, sizeof(g_dl_error), "%s",
                   message != NULL ? message : "dynamic loader error");
    g_dl_error_pending = 1;
}

static LdoeAndroidDlHandle *find_handle(void *handle) {
    for (size_t i = 0; i < LDOE_ANDROID_DL_MAX_HANDLES; ++i) {
        if (g_handles[i].module == (so_module *)handle &&
            g_handles[i].references != 0)
            return &g_handles[i];
    }
    return NULL;
}

void *ldoe_android_dlopen(const char *filename, int flags) {
    so_module *module;
    LdoeAndroidDlHandle *slot = NULL;
    (void)flags; /* All supported modules are already loaded and relocated NOW. */
    if (filename == NULL || filename[0] == '\0') {
        set_dl_error("dlopen requires a module name");
        return NULL;
    }
    module = so_find_module_by_name(filename);
    if (module == NULL) {
        set_dl_error("module is not present in the active DSO transaction");
        return NULL;
    }
    for (size_t i = 0; i < LDOE_ANDROID_DL_MAX_HANDLES; ++i) {
        if (g_handles[i].module == module) {
            if (g_handles[i].references == UINT_MAX) {
                set_dl_error("module reference count overflow");
                return NULL;
            }
            ++g_handles[i].references;
            return module;
        }
        if (slot == NULL && g_handles[i].module == NULL)
            slot = &g_handles[i];
    }
    if (slot == NULL) {
        set_dl_error("dynamic loader handle table is full");
        return NULL;
    }
    if (g_prepare_fn != NULL && g_prepare_fn(module, g_prepare_userdata) != 0) {
        set_dl_error("module constructor/dependency activation failed");
        return NULL;
    }
    slot->module = module;
    slot->references = 1;
    return module;
}

void *ldoe_android_dlsym(void *handle, const char *symbol) {
    uintptr_t address;
    if (symbol == NULL || symbol[0] == '\0') {
        set_dl_error("dlsym requires a symbol name");
        return NULL;
    }
    if (handle == NULL) {
        address = so_find_export_global(NULL, symbol);
    } else {
        LdoeAndroidDlHandle *entry = find_handle(handle);
        if (entry == NULL) {
            set_dl_error("dlsym received an unknown module handle");
            return NULL;
        }
        address = so_find_export_global(entry->module, symbol);
    }
    if (address == 0) {
        set_dl_error("symbol is not exported by the requested loaded module");
        return NULL;
    }
    return (void *)address;
}

int ldoe_android_dlclose(void *handle) {
    LdoeAndroidDlHandle *entry = find_handle(handle);
    if (entry == NULL) {
        set_dl_error("dlclose received an unknown module handle");
        return -1;
    }
    if (--entry->references == 0)
        entry->module = NULL;
    /* The DSO transaction, not this bridge, owns and unloads mapped modules. */
    return 0;
}

char *ldoe_android_dlerror(void) {
    if (!g_dl_error_pending)
        return NULL;
    g_dl_error_pending = 0;
    return g_dl_error;
}

void ldoe_android_loader_compat_set_prepare(
    LdoeAndroidDlopenPrepareFn prepare_fn,
    void *userdata) {
    g_prepare_fn = prepare_fn;
    g_prepare_userdata = userdata;
}

int ldoe_android_loader_compat_reset(void) {
    for (size_t i = 0; i < LDOE_ANDROID_DL_MAX_HANDLES; ++i) {
        if (g_handles[i].references != 0)
            return -1;
    }
    memset(g_handles, 0, sizeof(g_handles));
    g_prepare_fn = NULL;
    g_prepare_userdata = NULL;
    g_dl_error[0] = '\0';
    g_dl_error_pending = 0;
    return 0;
}

DynLibFunction *ldoe_android_loader_compat_imports(size_t *count_out) {
    static DynLibFunction imports[] = {
        {"dlopen", (uintptr_t)&ldoe_android_dlopen},
        {"dlsym", (uintptr_t)&ldoe_android_dlsym},
        {"dlclose", (uintptr_t)&ldoe_android_dlclose},
        {"dlerror", (uintptr_t)&ldoe_android_dlerror},
    };
    if (count_out != NULL)
        *count_out = sizeof(imports) / sizeof(imports[0]);
    return imports;
}
