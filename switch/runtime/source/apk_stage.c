#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "apk_stage.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define APK_STAGE_MARKER ".ldoe-apk-stage-v1"

static const char *const stage_prefixes[] = {
    "assets/bin/Data/",
    "assets/aa/Android/",
    "assets/aa/AddressablesLink/",
    "lib/arm64-v8a/"
};

static int add_size(size_t a, size_t b, size_t *out) {
    if (a > SIZE_MAX - b) return 0;
    *out = a + b;
    return 1;
}

static int selected_name(const char *name) {
    size_t i;
    for (i = 0; i < sizeof(stage_prefixes) / sizeof(stage_prefixes[0]); ++i) {
        size_t n = strlen(stage_prefixes[i]);
        if (strncmp(name, stage_prefixes[i], n) == 0 && name[n] != '\0')
            return 1;
    }
    return 0;
}

/* Reject absolute paths, drive-like components, backslashes, and traversal. */
static int safe_entry_name(const char *name) {
    const unsigned char *p = (const unsigned char *)name;
    const unsigned char *component = p;
    if (!p || !*p || *p == '/' || *p == '\\') return 0;
    for (; *p; ++p) {
        if (*p < 0x20 || *p == 0x7f || *p == '\\') return 0;
        if (*p == ':') return 0;
        if (*p == '/') {
            size_t n = (size_t)(p - component);
            if ((n == 1 && component[0] == '.') ||
                (n == 2 && component[0] == '.' && component[1] == '.'))
                return 0;
            if (n == 0) return 0;
            component = p + 1;
        }
    }
    if (component == p) return 0; /* A selected file path cannot end in '/'. */
    if ((p - component == 1 && component[0] == '.') ||
        (p - component == 2 && component[0] == '.' && component[1] == '.'))
        return 0;
    return 1;
}

static int is_directory(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Create every missing component and reject existing non-directory components. */
static int make_directories(char *path) {
    char *p, *scan, *colon;
    size_t n;
    if (!path || !*path) return 0;
    n = strlen(path);
    colon = strchr(path, ':');
    while (n > 1 && (path[n - 1] == '/' || path[n - 1] == '\\') &&
           !(colon && (colon[1] == '/' || colon[1] == '\\') &&
             n == (size_t)(colon - path) + 2))
        path[--n] = '\0';
    scan = path;
    colon = strchr(path, ':');
    if (colon && (colon[1] == '/' || colon[1] == '\\'))
        scan = colon + 2; /* Skip a drive or fsdev mount root (C:\\, sdmc:/). */
    else if (*scan == '/' || *scan == '\\')
        ++scan;
    for (p = scan; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            if (*path && !is_directory(path) && mkdir(path, 0777) != 0 &&
                errno != EEXIST) {
                *p = saved;
                return 0;
            }
            if (!is_directory(path)) {
                *p = saved;
                return 0;
            }
            *p = saved;
        }
    }
    if (!is_directory(path) && mkdir(path, 0777) != 0 && errno != EEXIST)
        return 0;
    return is_directory(path);
}

static char *join_path(const char *left, const char *right) {
    size_t a = strlen(left), b = strlen(right), total;
    int separator = a != 0 && left[a - 1] != '/' && left[a - 1] != '\\';
    char *out;
    if (!add_size(a, b, &total) || !add_size(total, (size_t)separator + 1, &total))
        return NULL;
    out = (char *)malloc(total);
    if (!out) return NULL;
    memcpy(out, left, a);
    if (separator) out[a++] = '/';
    memcpy(out + a, right, b);
    out[a + b] = '\0';
    return out;
}

static uint64_t hash_update(uint64_t h, const void *data, size_t n) {
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    for (i = 0; i < n; ++i) {
        h ^= p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static uint64_t hash_update_alt(uint64_t h, const void *data, size_t n) {
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    for (i = 0; i < n; ++i) {
        h ^= (uint64_t)p[i] + UINT64_C(0x9e3779b97f4a7c15) + (h << 6) + (h >> 2);
        h *= UINT64_C(0xbf58476d1ce4e5b9);
    }
    return h;
}

static void fingerprint_entry(uint64_t *a, uint64_t *b,
                              const apk_zip_entry *entry) {
    uint64_t values[4];
    size_t n = strlen(entry->name) + 1;
    values[0] = entry->uncompressed_size;
    values[1] = entry->compressed_size;
    values[2] = ((uint64_t)entry->crc32 << 32) | entry->method;
    values[3] = entry->local_header_offset;
    *a = hash_update(*a, entry->name, n);
    *a = hash_update(*a, values, sizeof(values));
    *b = hash_update_alt(*b, entry->name, n);
    *b = hash_update_alt(*b, values, sizeof(values));
}

static int marker_matches(const char *path, uint64_t apk_size,
                          uint64_t hash_a, uint64_t hash_b, size_t count) {
    FILE *f = fopen(path, "rb");
    char magic[32];
    unsigned long long stored_size, stored_a, stored_b;
    size_t stored_count;
    int ok = 0;
    if (!f) return 0;
    if (fgets(magic, sizeof(magic), f) &&
        strcmp(magic, "LDOE_APK_STAGE_1\n") == 0 &&
        fscanf(f, "%llu %llu %llu %zu", &stored_size, &stored_a,
               &stored_b, &stored_count) == 4 &&
        stored_size == (unsigned long long)apk_size &&
        stored_a == (unsigned long long)hash_a &&
        stored_b == (unsigned long long)hash_b && stored_count == count)
        ok = 1;
    fclose(f);
    return ok;
}

static apk_stage_result set_failure(apk_stage_report *report,
                                    apk_stage_result result,
                                    apk_zip_result zip_result,
                                    const char *entry) {
    if (report) {
        report->result = result;
        report->zip_result = zip_result;
        if (entry) {
            size_t n = strlen(entry);
            if (n >= sizeof(report->failed_entry)) n = sizeof(report->failed_entry) - 1;
            memcpy(report->failed_entry, entry, n);
            report->failed_entry[n] = '\0';
        }
    }
    return result;
}

apk_stage_result apk_stage_extract(apk_zip *zip, const char *destination_root,
                                   apk_stage_report *report) {
    size_t i, selected = 0;
    uint64_t hash_a = UINT64_C(14695981039346656037);
    uint64_t hash_b = UINT64_C(0x6a09e667f3bcc909);
    char *root = NULL, *marker = NULL, *marker_tmp = NULL;
    apk_stage_result result = APK_STAGE_OK;
    if (report) memset(report, 0, sizeof(*report));
    if (!zip || !zip->file || !destination_root || !*destination_root)
        return set_failure(report, APK_STAGE_E_ARGUMENT, APK_ZIP_OK, NULL);

    for (i = 0; i < apk_zip_count(zip); ++i) {
        const apk_zip_entry *e = apk_zip_entry_at(zip, i);
        if (!e || e->is_directory || !selected_name(e->name)) continue;
        if (!safe_entry_name(e->name))
            return set_failure(report, APK_STAGE_E_PATH, APK_ZIP_OK, e->name);
        fingerprint_entry(&hash_a, &hash_b, e);
        ++selected;
    }
    if (report) report->files_selected = selected;

    root = (char *)malloc(strlen(destination_root) + 1);
    if (!root) return set_failure(report, APK_STAGE_E_NOMEM, APK_ZIP_OK, NULL);
    strcpy(root, destination_root);
    if (!make_directories(root)) {
        free(root);
        return set_failure(report, APK_STAGE_E_IO, APK_ZIP_OK, NULL);
    }
    marker = join_path(root, APK_STAGE_MARKER);
    marker_tmp = join_path(root, APK_STAGE_MARKER ".tmp");
    if (!marker || !marker_tmp) {
        result = APK_STAGE_E_NOMEM;
        goto done;
    }
    if (marker_matches(marker, zip->file_size, hash_a, hash_b, selected)) {
        if (report) {
            report->result = APK_STAGE_OK;
            report->skipped_complete = 1;
        }
        goto done;
    }
    (void)unlink(marker);

    for (i = 0; i < apk_zip_count(zip); ++i) {
        const apk_zip_entry *e = apk_zip_entry_at(zip, i);
        char *full = NULL, *temp = NULL, *slash;
        FILE *out = NULL;
        apk_zip_result zr;
        uint64_t bytes = 0;
        char suffix[48];
        if (!e || e->is_directory || !selected_name(e->name)) continue;
        full = join_path(root, e->name);
        if (!full) { result = APK_STAGE_E_NOMEM; goto file_done; }
        slash = strrchr(full, '/');
        if (slash) {
            char saved = *slash;
            *slash = '\0';
            if (!make_directories(full)) {
                *slash = saved;
                result = APK_STAGE_E_IO;
                goto file_done;
            }
            *slash = saved;
        }
        (void)snprintf(suffix, sizeof(suffix), ".ldoe_tmp_%lu", (unsigned long)i);
        {
            size_t full_n = strlen(full), suffix_n = strlen(suffix), need;
            if (!add_size(full_n, suffix_n, &need) || !add_size(need, 1, &need)) {
                result = APK_STAGE_E_NOMEM;
                goto file_done;
            }
            temp = (char *)malloc(need);
            if (temp) {
                memcpy(temp, full, full_n);
                memcpy(temp + full_n, suffix, suffix_n + 1);
            }
        }
        if (!temp) { result = APK_STAGE_E_NOMEM; goto file_done; }
        out = fopen(temp, "wb");
        if (!out) { result = APK_STAGE_E_IO; goto file_done; }
        zr = apk_zip_extract_entry(zip, e, out, &bytes);
        if (fflush(out) != 0 && zr == APK_ZIP_OK) zr = APK_ZIP_E_WRITE;
        if (fclose(out) != 0 && zr == APK_ZIP_OK) zr = APK_ZIP_E_WRITE;
        out = NULL;
        if (zr != APK_ZIP_OK || bytes != e->uncompressed_size) {
            (void)unlink(temp);
            result = APK_STAGE_E_EXTRACT;
            set_failure(report, result, zr == APK_ZIP_OK ? APK_ZIP_E_FORMAT : zr, e->name);
            goto file_done;
        }
        if (rename(temp, full) != 0) {
            (void)unlink(temp);
            result = APK_STAGE_E_IO;
            set_failure(report, result, APK_ZIP_OK, e->name);
            goto file_done;
        }
        if (report) ++report->files_staged;
file_done:
        if (out) fclose(out);
        free(full);
        free(temp);
        if (result != APK_STAGE_OK) {
            if (report && report->result == APK_STAGE_OK)
                set_failure(report, result, APK_ZIP_OK, e->name);
            goto done;
        }
    }

    {
        FILE *mf = fopen(marker_tmp, "wb");
        int marker_error;
        if (!mf) { result = APK_STAGE_E_IO; goto done; }
        marker_error = fprintf(mf, "LDOE_APK_STAGE_1\n%" PRIu64 " %" PRIu64 " %" PRIu64 " %zu\n",
                               zip->file_size, hash_a, hash_b, selected) < 0;
        if (fflush(mf) != 0) marker_error = 1;
        if (fclose(mf) != 0) marker_error = 1;
        if (marker_error) {
            (void)unlink(marker_tmp);
            result = APK_STAGE_E_IO;
            goto done;
        }
        if (rename(marker_tmp, marker) != 0) {
            (void)unlink(marker_tmp);
            result = APK_STAGE_E_IO;
            goto done;
        }
    }

done:
    free(root);
    free(marker);
    free(marker_tmp);
    if (report && result == APK_STAGE_OK) report->result = APK_STAGE_OK;
    else if (result != APK_STAGE_OK && report && report->result == APK_STAGE_OK)
        set_failure(report, result, APK_ZIP_OK, NULL);
    return result;
}

const char *apk_stage_result_string(apk_stage_result result) {
    switch (result) {
        case APK_STAGE_OK: return "ok";
        case APK_STAGE_E_ARGUMENT: return "invalid argument";
        case APK_STAGE_E_PATH: return "unsafe APK entry path";
        case APK_STAGE_E_IO: return "filesystem I/O error";
        case APK_STAGE_E_NOMEM: return "out of memory";
        case APK_STAGE_E_EXTRACT: return "APK entry extraction failed";
        default: return "unknown staging error";
    }
}
