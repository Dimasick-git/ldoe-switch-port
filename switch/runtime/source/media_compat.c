#include "media_compat.h"

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

#include "so_loader_platform.h"

/* Opaque NDK types. The imported code only sees pointers to these objects. */
typedef struct AMediaCodec AMediaCodec;
typedef struct AMediaExtractor AMediaExtractor;
typedef struct AMediaFormat AMediaFormat;
typedef struct AMediaDataSource AMediaDataSource;
typedef struct AMediaCrypto AMediaCrypto;
typedef struct ANativeWindow ANativeWindow;
typedef int32_t media_status_t;
typedef ssize_t (*MediaDataSourceReadAt)(void *, int64_t, void *, size_t);
typedef ssize_t (*MediaDataSourceGetSize)(void *);
typedef void (*MediaDataSourceClose)(void *);

typedef struct {
  int32_t offset;
  int32_t size;
  int64_t presentation_time_us;
  uint32_t flags;
} AMediaCodecBufferInfo;

enum {
  AMEDIA_ERROR_UNSUPPORTED_LOCAL = -10002,
  AMEDIA_ERROR_INVALID_OBJECT_LOCAL = -10003,
  AMEDIACODEC_INFO_TRY_AGAIN_LATER_LOCAL = -1
};

/* NDK exports pointer variables (not character-array objects). */
static const char *key_channel_count = "channel-count";
static const char *key_color_format = "color-format";
static const char *key_color_range = "color-range";
static const char *key_color_standard = "color-standard";
static const char *key_duration = "durationUs";
static const char *key_encoder_delay = "encoder-delay";
static const char *key_frame_rate = "frame-rate";
static const char *key_height = "height";
static const char *key_language = "language";
static const char *key_mime = "mime";
static const char *key_rotation = "rotation-degrees";
static const char *key_sample_rate = "sample-rate";
static const char *key_slice_height = "slice-height";
static const char *key_stride = "stride";
static const char *key_width = "width";

static AMediaCodec *codec_create_decoder(const char *mime) {
  (void)mime;
  return NULL;
}

static media_status_t codec_configure(AMediaCodec *codec, const AMediaFormat *format,
                                      ANativeWindow *surface, AMediaCrypto *crypto,
                                      uint32_t flags) {
  (void)codec; (void)format; (void)surface; (void)crypto; (void)flags;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t codec_delete(AMediaCodec *codec) {
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static ssize_t codec_dequeue_input(AMediaCodec *codec, int64_t timeout_us) {
  (void)codec; (void)timeout_us;
  return AMEDIACODEC_INFO_TRY_AGAIN_LATER_LOCAL;
}

static ssize_t codec_dequeue_output(AMediaCodec *codec, AMediaCodecBufferInfo *info,
                                    int64_t timeout_us) {
  (void)codec; (void)info; (void)timeout_us;
  return AMEDIACODEC_INFO_TRY_AGAIN_LATER_LOCAL;
}

static media_status_t codec_flush(AMediaCodec *codec) {
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static uint8_t *codec_get_input(AMediaCodec *codec, size_t index, size_t *out_size) {
  (void)codec; (void)index;
  if (out_size) *out_size = 0;
  return NULL;
}

static uint8_t *codec_get_output(AMediaCodec *codec, size_t index, size_t *out_size) {
  (void)codec; (void)index;
  if (out_size) *out_size = 0;
  return NULL;
}

static AMediaFormat *codec_get_output_format(AMediaCodec *codec) {
  (void)codec;
  return NULL;
}

static media_status_t codec_queue_input(AMediaCodec *codec, size_t index, int64_t offset,
                                        size_t size, uint64_t time_us, uint32_t flags) {
  (void)codec; (void)index; (void)offset; (void)size; (void)time_us; (void)flags;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t codec_release_output(AMediaCodec *codec, size_t index, bool render) {
  (void)index; (void)render;
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static media_status_t codec_set_surface(AMediaCodec *codec, ANativeWindow *surface) {
  (void)surface;
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static media_status_t codec_start(AMediaCodec *codec) {
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static media_status_t codec_stop(AMediaCodec *codec) {
  return codec ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static media_status_t extractor_delete(AMediaExtractor *extractor) {
  return extractor ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}

static int64_t extractor_get_sample_time(AMediaExtractor *extractor) {
  (void)extractor;
  return -1;
}

static int extractor_get_sample_track(AMediaExtractor *extractor) {
  (void)extractor;
  return -1;
}

static size_t extractor_get_track_count(AMediaExtractor *extractor) {
  (void)extractor;
  return 0;
}

static AMediaFormat *extractor_get_track_format(AMediaExtractor *extractor, size_t index) {
  (void)extractor; (void)index;
  return NULL;
}

static AMediaExtractor *extractor_new(void) {
  return NULL;
}

static ssize_t extractor_read_sample(AMediaExtractor *extractor, uint8_t *buffer,
                                     size_t capacity) {
  (void)extractor; (void)buffer; (void)capacity;
  return -1;
}

static bool extractor_advance(AMediaExtractor *extractor) {
  (void)extractor;
  return false;
}

typedef int32_t MediaSeekMode;
static media_status_t extractor_seek(AMediaExtractor *extractor, int64_t time_us,
                                     MediaSeekMode mode) {
  (void)extractor; (void)time_us; (void)mode;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t extractor_select_track(AMediaExtractor *extractor, size_t index) {
  (void)extractor; (void)index;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t extractor_set_source(AMediaExtractor *extractor, const char *location) {
  (void)extractor; (void)location;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t extractor_set_custom_source(AMediaExtractor *extractor,
                                                   AMediaDataSource *source) {
  (void)extractor; (void)source;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t extractor_set_fd_source(AMediaExtractor *extractor, int fd,
                                               int64_t offset, int64_t length) {
  (void)extractor; (void)fd; (void)offset; (void)length;
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static AMediaDataSource *data_source_new(void) {
  return NULL;
}

static void data_source_delete(AMediaDataSource *source) { (void)source; }
static void data_source_set_close(AMediaDataSource *source, MediaDataSourceClose close_fn) {
  (void)source; (void)close_fn;
}
static void data_source_set_get_size(AMediaDataSource *source, MediaDataSourceGetSize fn) {
  (void)source; (void)fn;
}
static void data_source_set_read_at(AMediaDataSource *source, MediaDataSourceReadAt fn) {
  (void)source; (void)fn;
}
static void data_source_set_userdata(AMediaDataSource *source, void *userdata) {
  (void)source; (void)userdata;
}

static media_status_t format_delete(AMediaFormat *format) {
  return format ? AMEDIA_ERROR_UNSUPPORTED_LOCAL : AMEDIA_ERROR_INVALID_OBJECT_LOCAL;
}
static bool format_get_float(AMediaFormat *format, const char *name, float *out) {
  (void)format; (void)name; (void)out; return false;
}
static bool format_get_int32(AMediaFormat *format, const char *name, int32_t *out) {
  (void)format; (void)name; (void)out; return false;
}
static bool format_get_int64(AMediaFormat *format, const char *name, int64_t *out) {
  (void)format; (void)name; (void)out; return false;
}
static bool format_get_string(AMediaFormat *format, const char *name, const char **out) {
  (void)format; (void)name; (void)out; return false;
}
static void format_set_int32(AMediaFormat *format, const char *name, int32_t value) {
  (void)format; (void)name; (void)value;
}

#define MEDIA_FUNC(name, fn) { (char *)(name), (uintptr_t)(fn) }
#define MEDIA_DATA(name, object) { (char *)(name), (uintptr_t)&(object) }
static DynLibFunction media_imports[] = {
  MEDIA_FUNC("AMediaCodec_configure", codec_configure),
  MEDIA_FUNC("AMediaCodec_createDecoderByType", codec_create_decoder),
  MEDIA_FUNC("AMediaCodec_delete", codec_delete),
  MEDIA_FUNC("AMediaCodec_dequeueInputBuffer", codec_dequeue_input),
  MEDIA_FUNC("AMediaCodec_dequeueOutputBuffer", codec_dequeue_output),
  MEDIA_FUNC("AMediaCodec_flush", codec_flush),
  MEDIA_FUNC("AMediaCodec_getInputBuffer", codec_get_input),
  MEDIA_FUNC("AMediaCodec_getOutputBuffer", codec_get_output),
  MEDIA_FUNC("AMediaCodec_getOutputFormat", codec_get_output_format),
  MEDIA_FUNC("AMediaCodec_queueInputBuffer", codec_queue_input),
  MEDIA_FUNC("AMediaCodec_releaseOutputBuffer", codec_release_output),
  MEDIA_FUNC("AMediaCodec_setOutputSurface", codec_set_surface),
  MEDIA_FUNC("AMediaCodec_start", codec_start),
  MEDIA_FUNC("AMediaCodec_stop", codec_stop),
  MEDIA_FUNC("AMediaDataSource_delete", data_source_delete),
  MEDIA_FUNC("AMediaDataSource_new", data_source_new),
  MEDIA_FUNC("AMediaDataSource_setClose", data_source_set_close),
  MEDIA_FUNC("AMediaDataSource_setGetSize", data_source_set_get_size),
  MEDIA_FUNC("AMediaDataSource_setReadAt", data_source_set_read_at),
  MEDIA_FUNC("AMediaDataSource_setUserdata", data_source_set_userdata),
  MEDIA_FUNC("AMediaExtractor_advance", extractor_advance),
  MEDIA_FUNC("AMediaExtractor_delete", extractor_delete),
  MEDIA_FUNC("AMediaExtractor_getSampleTime", extractor_get_sample_time),
  MEDIA_FUNC("AMediaExtractor_getSampleTrackIndex", extractor_get_sample_track),
  MEDIA_FUNC("AMediaExtractor_getTrackCount", extractor_get_track_count),
  MEDIA_FUNC("AMediaExtractor_getTrackFormat", extractor_get_track_format),
  MEDIA_FUNC("AMediaExtractor_new", extractor_new),
  MEDIA_FUNC("AMediaExtractor_readSampleData", extractor_read_sample),
  MEDIA_FUNC("AMediaExtractor_seekTo", extractor_seek),
  MEDIA_FUNC("AMediaExtractor_selectTrack", extractor_select_track),
  MEDIA_FUNC("AMediaExtractor_setDataSource", extractor_set_source),
  MEDIA_FUNC("AMediaExtractor_setDataSourceCustom", extractor_set_custom_source),
  MEDIA_FUNC("AMediaExtractor_setDataSourceFd", extractor_set_fd_source),
  MEDIA_FUNC("AMediaFormat_delete", format_delete),
  MEDIA_FUNC("AMediaFormat_getFloat", format_get_float),
  MEDIA_FUNC("AMediaFormat_getInt32", format_get_int32),
  MEDIA_FUNC("AMediaFormat_getInt64", format_get_int64),
  MEDIA_FUNC("AMediaFormat_getString", format_get_string),
  MEDIA_FUNC("AMediaFormat_setInt32", format_set_int32),
  MEDIA_DATA("AMEDIAFORMAT_KEY_CHANNEL_COUNT", key_channel_count),
  MEDIA_DATA("AMEDIAFORMAT_KEY_COLOR_FORMAT", key_color_format),
  MEDIA_DATA("AMEDIAFORMAT_KEY_COLOR_RANGE", key_color_range),
  MEDIA_DATA("AMEDIAFORMAT_KEY_COLOR_STANDARD", key_color_standard),
  MEDIA_DATA("AMEDIAFORMAT_KEY_DURATION", key_duration),
  MEDIA_DATA("AMEDIAFORMAT_KEY_ENCODER_DELAY", key_encoder_delay),
  MEDIA_DATA("AMEDIAFORMAT_KEY_FRAME_RATE", key_frame_rate),
  MEDIA_DATA("AMEDIAFORMAT_KEY_HEIGHT", key_height),
  MEDIA_DATA("AMEDIAFORMAT_KEY_LANGUAGE", key_language),
  MEDIA_DATA("AMEDIAFORMAT_KEY_MIME", key_mime),
  MEDIA_DATA("AMEDIAFORMAT_KEY_ROTATION", key_rotation),
  MEDIA_DATA("AMEDIAFORMAT_KEY_SAMPLE_RATE", key_sample_rate),
  MEDIA_DATA("AMEDIAFORMAT_KEY_SLICE_HEIGHT", key_slice_height),
  MEDIA_DATA("AMEDIAFORMAT_KEY_STRIDE", key_stride),
  MEDIA_DATA("AMEDIAFORMAT_KEY_WIDTH", key_width)
};
#undef MEDIA_FUNC
#undef MEDIA_DATA

DynLibFunction *ldoe_media_compat_imports(size_t *count_out) {
  if (count_out)
    *count_out = sizeof(media_imports) / sizeof(media_imports[0]);
  debugPrintf("Media NDK provider: codecs/extractors unavailable; returning fail-closed shims\n");
  return media_imports;
}
