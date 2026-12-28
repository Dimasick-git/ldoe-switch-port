#ifndef LDOE_APK_ZIP_H
#define LDOE_APK_ZIP_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum apk_zip_result {
    APK_ZIP_OK = 0,
    APK_ZIP_E_IO = -1,
    APK_ZIP_E_FORMAT = -2,
    APK_ZIP_E_UNSUPPORTED = -3,
    APK_ZIP_E_NOMEM = -4,
    APK_ZIP_E_CRC = -5,
    APK_ZIP_E_WRITE = -6,
    APK_ZIP_E_RANGE = -7
} apk_zip_result;

typedef struct apk_zip_entry {
    char *name;
    uint64_t compressed_size;
    uint64_t uncompressed_size;
    uint64_t local_header_offset;
    uint32_t crc32;
    uint16_t method;
    uint16_t flags;
    int is_directory;
} apk_zip_entry;

typedef struct apk_zip {
    FILE *file;
    uint64_t file_size;
    apk_zip_entry *entries;
    size_t entry_count;
} apk_zip;

/* Opens the original APK read-only and indexes its central directory. */
apk_zip_result apk_zip_open(apk_zip *zip, const char *path);
void apk_zip_close(apk_zip *zip);

size_t apk_zip_count(const apk_zip *zip);
const apk_zip_entry *apk_zip_entry_at(const apk_zip *zip, size_t index);
const apk_zip_entry *apk_zip_find(const apk_zip *zip, const char *exact_name);

/* Extracts one entry sequentially to an already-open output stream.
 * Supports ZIP methods 0 (stored) and 8 (raw DEFLATE), validates CRC and size,
 * and never materializes the entry in memory. The caller owns output cleanup. */
apk_zip_result apk_zip_extract_entry(apk_zip *zip,
                                     const apk_zip_entry *entry,
                                     FILE *output,
                                     uint64_t *bytes_written);

const char *apk_zip_result_string(apk_zip_result result);

#endif
