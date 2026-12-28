#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "apk_zip.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <zlib.h>

#define ZIP_EOCD_SIG 0x06054b50u
#define ZIP_CDIR_SIG 0x02014b50u
#define ZIP_LOCAL_SIG 0x04034b50u
#define ZIP_EOCD_FIXED 22u
#define ZIP_CDIR_FIXED 46u
#define ZIP_LOCAL_FIXED 30u
#define ZIP_EOCD_MAX_TAIL (ZIP_EOCD_FIXED + 65535u)
#define ZIP_MAX_ENTRIES 65535u
#define ZIP_IO_CHUNK 65536u

#if defined(_WIN32)
#include <io.h>
#define apk_fseek64(f, o, w) _fseeki64((f), (__int64)(o), (w))
#define apk_ftell64(f) _ftelli64((f))
#else
#define apk_fseek64(f, o, w) fseeko((f), (off_t)(o), (w))
#define apk_ftell64(f) ftello((f))
#endif

static uint16_t rd16(const unsigned char *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int add_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (UINT64_MAX - a < b) return 0;
    *out = a + b;
    return 1;
}

static int range_in_file(uint64_t start, uint64_t size, uint64_t file_size) {
    uint64_t end;
    return add_u64(start, size, &end) && end <= file_size;
}

static int seek_to(FILE *f, uint64_t offset) {
    return offset <= (uint64_t)INT64_MAX && apk_fseek64(f, offset, SEEK_SET) == 0;
}

static void free_entries(apk_zip *zip) {
    if (!zip || !zip->entries) return;
    for (size_t i = 0; i < zip->entry_count; ++i)
        free(zip->entries[i].name);
    free(zip->entries);
    zip->entries = NULL;
    zip->entry_count = 0;
}

static apk_zip_result parse_directory(apk_zip *zip) {
    if (zip->file_size < ZIP_EOCD_FIXED) return APK_ZIP_E_FORMAT;
    size_t tail_size = (size_t)(zip->file_size < ZIP_EOCD_MAX_TAIL
                                    ? zip->file_size : ZIP_EOCD_MAX_TAIL);
    unsigned char *tail = (unsigned char *)malloc(tail_size);
    if (!tail) return APK_ZIP_E_NOMEM;
    uint64_t tail_offset = zip->file_size - tail_size;
    if (!seek_to(zip->file, tail_offset) ||
        fread(tail, 1, tail_size, zip->file) != tail_size) {
        free(tail);
        return APK_ZIP_E_IO;
    }

    size_t eocd = SIZE_MAX;
    if (tail_size >= ZIP_EOCD_FIXED) {
        for (size_t i = tail_size - ZIP_EOCD_FIXED + 1; i-- > 0;) {
            if (rd32(tail + i) != ZIP_EOCD_SIG) continue;
            uint16_t comment_len = rd16(tail + i + 20);
            if (i + ZIP_EOCD_FIXED + comment_len == tail_size) {
                eocd = i;
                break;
            }
        }
    }
    if (eocd == SIZE_MAX) {
        free(tail);
        return APK_ZIP_E_FORMAT;
    }

    const unsigned char *end = tail + eocd;
    uint16_t disk_no = rd16(end + 4);
    uint16_t cdir_disk = rd16(end + 6);
    uint16_t disk_entries = rd16(end + 8);
    uint16_t total_entries = rd16(end + 10);
    uint32_t cdir_size = rd32(end + 12);
    uint32_t cdir_offset = rd32(end + 16);
    uint64_t eocd_offset = tail_offset + eocd;
    free(tail);

    if (disk_no != 0 || cdir_disk != 0 || disk_entries != total_entries)
        return APK_ZIP_E_UNSUPPORTED;
    if (total_entries == UINT16_MAX || cdir_size == UINT32_MAX ||
        cdir_offset == UINT32_MAX)
        return APK_ZIP_E_UNSUPPORTED; /* Zip64 is not required by this APK. */
    if (!range_in_file(cdir_offset, cdir_size, zip->file_size) ||
        (uint64_t)cdir_offset + cdir_size > eocd_offset)
        return APK_ZIP_E_FORMAT;

    apk_zip_entry *entries = (apk_zip_entry *)calloc(total_entries ? total_entries : 1,
                                                     sizeof(*entries));
    if (!entries) return APK_ZIP_E_NOMEM;
    zip->entries = entries;
    zip->entry_count = 0;

    if (!seek_to(zip->file, cdir_offset)) return APK_ZIP_E_IO;
    uint64_t consumed = 0;
    for (uint32_t i = 0; i < total_entries; ++i) {
        unsigned char h[ZIP_CDIR_FIXED];
        if (consumed + ZIP_CDIR_FIXED > cdir_size ||
            fread(h, 1, sizeof(h), zip->file) != sizeof(h))
            return APK_ZIP_E_FORMAT;
        consumed += ZIP_CDIR_FIXED;
        if (rd32(h) != ZIP_CDIR_SIG) return APK_ZIP_E_FORMAT;

        uint16_t flags = rd16(h + 8);
        uint16_t method = rd16(h + 10);
        uint32_t crc = rd32(h + 16);
        uint32_t csize = rd32(h + 20);
        uint32_t usize = rd32(h + 24);
        uint16_t name_len = rd16(h + 28);
        uint16_t extra_len = rd16(h + 30);
        uint16_t comment_len = rd16(h + 32);
        uint16_t start_disk = rd16(h + 34);
        uint32_t local_offset = rd32(h + 42);
        uint64_t variable = (uint64_t)name_len + extra_len + comment_len;
        if (!name_len || consumed + variable > cdir_size)
            return APK_ZIP_E_FORMAT;
        if (start_disk != 0 || csize == UINT32_MAX || usize == UINT32_MAX ||
            local_offset == UINT32_MAX)
            return APK_ZIP_E_UNSUPPORTED;
        if ((flags & 1u) != 0) return APK_ZIP_E_UNSUPPORTED; /* encrypted */
        if (method != 0 && method != 8) return APK_ZIP_E_UNSUPPORTED;

        char *name = (char *)malloc((size_t)name_len + 1);
        if (!name) return APK_ZIP_E_NOMEM;
        if (fread(name, 1, name_len, zip->file) != name_len) {
            free(name);
            return APK_ZIP_E_IO;
        }
        name[name_len] = '\0';
        if (memchr(name, '\0', name_len) != NULL) {
            free(name);
            return APK_ZIP_E_FORMAT;
        }
        if (extra_len && apk_fseek64(zip->file, extra_len, SEEK_CUR) != 0) {
            free(name);
            return APK_ZIP_E_IO;
        }
        if (comment_len && apk_fseek64(zip->file, comment_len, SEEK_CUR) != 0) {
            free(name);
            return APK_ZIP_E_IO;
        }
        consumed += variable;

        entries[zip->entry_count].name = name;
        entries[zip->entry_count].compressed_size = csize;
        entries[zip->entry_count].uncompressed_size = usize;
        entries[zip->entry_count].local_header_offset = local_offset;
        entries[zip->entry_count].crc32 = crc;
        entries[zip->entry_count].method = method;
        entries[zip->entry_count].flags = flags;
        entries[zip->entry_count].is_directory = name[name_len - 1] == '/';
        ++zip->entry_count;
    }
    if (consumed != cdir_size) return APK_ZIP_E_FORMAT;
    return APK_ZIP_OK;
}

apk_zip_result apk_zip_open(apk_zip *zip, const char *path) {
    if (!zip || !path) return APK_ZIP_E_FORMAT;
    memset(zip, 0, sizeof(*zip));
    zip->file = fopen(path, "rb");
    if (!zip->file) return APK_ZIP_E_IO;
    if (apk_fseek64(zip->file, 0, SEEK_END) != 0) {
        apk_zip_close(zip);
        return APK_ZIP_E_IO;
    }
    int64_t size = (int64_t)apk_ftell64(zip->file);
    if (size < 0) {
        apk_zip_close(zip);
        return APK_ZIP_E_IO;
    }
    zip->file_size = (uint64_t)size;
    apk_zip_result result = parse_directory(zip);
    if (result != APK_ZIP_OK) apk_zip_close(zip);
    return result;
}

void apk_zip_close(apk_zip *zip) {
    if (!zip) return;
    free_entries(zip);
    if (zip->file) fclose(zip->file);
    memset(zip, 0, sizeof(*zip));
}

size_t apk_zip_count(const apk_zip *zip) {
    return zip ? zip->entry_count : 0;
}

const apk_zip_entry *apk_zip_entry_at(const apk_zip *zip, size_t index) {
    if (!zip || index >= zip->entry_count) return NULL;
    return &zip->entries[index];
}

const apk_zip_entry *apk_zip_find(const apk_zip *zip, const char *exact_name) {
    if (!zip || !exact_name) return NULL;
    for (size_t i = 0; i < zip->entry_count; ++i)
        if (strcmp(zip->entries[i].name, exact_name) == 0)
            return &zip->entries[i];
    return NULL;
}

static apk_zip_result get_entry_data_offset(apk_zip *zip,
                                            const apk_zip_entry *entry,
                                            uint64_t *data_offset) {
    unsigned char h[ZIP_LOCAL_FIXED];
    if (!range_in_file(entry->local_header_offset, ZIP_LOCAL_FIXED, zip->file_size) ||
        !seek_to(zip->file, entry->local_header_offset) ||
        fread(h, 1, sizeof(h), zip->file) != sizeof(h))
        return APK_ZIP_E_IO;
    if (rd32(h) != ZIP_LOCAL_SIG) return APK_ZIP_E_FORMAT;
    uint16_t flags = rd16(h + 6);
    uint16_t method = rd16(h + 8);
    uint16_t name_len = rd16(h + 26);
    uint16_t extra_len = rd16(h + 28);
    if ((flags & 1u) != 0 || method != entry->method)
        return APK_ZIP_E_FORMAT;
    uint64_t offset;
    if (!add_u64(entry->local_header_offset, ZIP_LOCAL_FIXED, &offset) ||
        !add_u64(offset, name_len, &offset) ||
        !add_u64(offset, extra_len, &offset) ||
        !range_in_file(offset, entry->compressed_size, zip->file_size))
        return APK_ZIP_E_RANGE;
    *data_offset = offset;
    return APK_ZIP_OK;
}

static apk_zip_result copy_stored(apk_zip *zip, uint64_t data_offset,
                                  const apk_zip_entry *entry, FILE *output,
                                  uint32_t *crc, uint64_t *written) {
    unsigned char buf[ZIP_IO_CHUNK];
    uint64_t left = entry->compressed_size;
    if (entry->compressed_size != entry->uncompressed_size)
        return APK_ZIP_E_FORMAT;
    if (!seek_to(zip->file, data_offset)) return APK_ZIP_E_IO;
    while (left) {
        size_t n = (size_t)(left > sizeof(buf) ? sizeof(buf) : left);
        if (fread(buf, 1, n, zip->file) != n) return APK_ZIP_E_IO;
        if (fwrite(buf, 1, n, output) != n) return APK_ZIP_E_WRITE;
        *crc = (uint32_t)crc32(*crc, buf, (uInt)n);
        *written += n;
        left -= n;
    }
    return APK_ZIP_OK;
}

static apk_zip_result copy_deflated(apk_zip *zip, uint64_t data_offset,
                                    const apk_zip_entry *entry, FILE *output,
                                    uint32_t *crc, uint64_t *written) {
    unsigned char in_buf[ZIP_IO_CHUNK];
    unsigned char out_buf[ZIP_IO_CHUNK];
    uint64_t input_left = entry->compressed_size;
    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return APK_ZIP_E_UNSUPPORTED;
    apk_zip_result result = APK_ZIP_OK;
    if (!seek_to(zip->file, data_offset)) {
        inflateEnd(&stream);
        return APK_ZIP_E_IO;
    }
    int status = Z_OK;
    while (status != Z_STREAM_END) {
        if (stream.avail_in == 0 && input_left) {
            size_t n = (size_t)(input_left > sizeof(in_buf) ? sizeof(in_buf) : input_left);
            if (fread(in_buf, 1, n, zip->file) != n) {
                result = APK_ZIP_E_IO;
                break;
            }
            stream.next_in = in_buf;
            stream.avail_in = (uInt)n;
            input_left -= n;
        }
        if (stream.avail_in == 0 && input_left == 0 && status == Z_OK) {
            /* One final inflate call is needed to report a truncated stream. */
            stream.next_in = Z_NULL;
        }
        stream.next_out = out_buf;
        stream.avail_out = sizeof(out_buf);
        status = inflate(&stream, Z_NO_FLUSH);
        size_t produced = sizeof(out_buf) - stream.avail_out;
        if (produced) {
            if (*written > entry->uncompressed_size ||
                produced > entry->uncompressed_size - *written) {
                result = APK_ZIP_E_FORMAT;
                break;
            }
            if (fwrite(out_buf, 1, produced, output) != produced) {
                result = APK_ZIP_E_WRITE;
                break;
            }
            *crc = (uint32_t)crc32(*crc, out_buf, (uInt)produced);
            *written += produced;
        }
        if (status != Z_OK && status != Z_STREAM_END) {
            result = APK_ZIP_E_FORMAT;
            break;
        }
    }
    if (result == APK_ZIP_OK &&
        (stream.total_in != entry->compressed_size ||
         *written != entry->uncompressed_size))
        result = APK_ZIP_E_FORMAT;
    inflateEnd(&stream);
    return result;
}

apk_zip_result apk_zip_extract_entry(apk_zip *zip,
                                     const apk_zip_entry *entry,
                                     FILE *output,
                                     uint64_t *bytes_written) {
    if (bytes_written) *bytes_written = 0;
    if (!zip || !zip->file || !entry || !output || entry->is_directory)
        return APK_ZIP_E_FORMAT;
    uint64_t data_offset;
    apk_zip_result result = get_entry_data_offset(zip, entry, &data_offset);
    if (result != APK_ZIP_OK) return result;
    uint32_t crc = (uint32_t)crc32(0L, Z_NULL, 0);
    uint64_t written = 0;
    if (entry->method == 0)
        result = copy_stored(zip, data_offset, entry, output, &crc, &written);
    else if (entry->method == 8)
        result = copy_deflated(zip, data_offset, entry, output, &crc, &written);
    else
        result = APK_ZIP_E_UNSUPPORTED;
    if (result == APK_ZIP_OK && crc != entry->crc32)
        result = APK_ZIP_E_CRC;
    if (bytes_written) *bytes_written = written;
    return result;
}

const char *apk_zip_result_string(apk_zip_result result) {
    switch (result) {
        case APK_ZIP_OK: return "ok";
        case APK_ZIP_E_IO: return "I/O error";
        case APK_ZIP_E_FORMAT: return "invalid ZIP/APK format";
        case APK_ZIP_E_UNSUPPORTED: return "unsupported ZIP feature";
        case APK_ZIP_E_NOMEM: return "out of memory";
        case APK_ZIP_E_CRC: return "CRC mismatch";
        case APK_ZIP_E_WRITE: return "output write error";
        case APK_ZIP_E_RANGE: return "file range out of bounds";
        default: return "unknown error";
    }
}
