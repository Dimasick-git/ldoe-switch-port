#ifndef LDOE_APK_STAGE_H
#define LDOE_APK_STAGE_H

#include <stddef.h>
#include <stdint.h>
#include "apk_zip.h"

typedef enum apk_stage_result {
    APK_STAGE_OK = 0,
    APK_STAGE_E_ARGUMENT = -1,
    APK_STAGE_E_PATH = -2,
    APK_STAGE_E_IO = -3,
    APK_STAGE_E_NOMEM = -4,
    APK_STAGE_E_EXTRACT = -5
} apk_stage_result;

typedef struct apk_stage_report {
    apk_stage_result result;
    apk_zip_result zip_result;
    size_t files_staged;
    size_t files_selected;
    int skipped_complete;
    /* Name of the failing APK entry, or an empty string when not applicable. */
    char failed_entry[256];
} apk_stage_report;

/*
 * Stream selected APK files beneath destination_root, preserving their paths.
 * Selection prefixes: assets/bin/Data/, assets/aa/Android/,
 * assets/aa/AddressablesLink/, and lib/arm64-v8a/.
 * Files are CRC-checked by apk_zip_extract_entry and installed by same-directory
 * temporary-file rename. A matching completion marker permits a no-op skip.
 * destination_root must be a writable directory path; it may be created.
 */
apk_stage_result apk_stage_extract(apk_zip *zip,
                                   const char *destination_root,
                                   apk_stage_report *report);

const char *apk_stage_result_string(apk_stage_result result);

#endif
