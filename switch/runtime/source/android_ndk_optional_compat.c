#include "android_ndk_optional_compat.h"

#include <stdint.h>
#include <string.h>

#include "so_loader_platform.h"

/* These prototypes follow the Android NDK public headers. The functions below
 * intentionally do not emulate camera, HardwareBuffer, or Android vsync; they
 * only provide deterministic unsupported results until those subsystems exist. */
typedef struct AImageReader AImageReader;
typedef struct AImage AImage;
typedef struct AHardwareBuffer AHardwareBuffer;
typedef struct AChoreographer AChoreographer;
typedef struct ANativeWindow ANativeWindow;

typedef int32_t media_status_t;
#define AMEDIA_ERROR_UNSUPPORTED_LOCAL ((media_status_t)-1010)

typedef struct {
  void *context;
  void (*onImageAvailable)(void *context, AImageReader *reader);
} AImageReader_ImageListener;

typedef struct {
  void *context;
  void (*onBufferRemoved)(void *context, AImageReader *reader,
                          AHardwareBuffer *buffer);
} AImageReader_BufferRemovedListener;

typedef struct {
  uint32_t width;
  uint32_t height;
  uint32_t layers;
  uint32_t format;
  uint64_t usage;
  uint32_t stride;
  uint32_t rfu0;
  uint64_t rfu1;
} AHardwareBuffer_Desc;

typedef void (*AChoreographerFrameCallback)(long frame_time_nanos, void *data);
typedef void (*AChoreographerFrameCallback64)(int64_t frame_time_nanos, void *data);

#define NOTSUP(name) do { \
  static int warned; \
  if (!warned) { \
    warned = 1; \
    debugPrintf("[unsupported] Android NDK %s called; feature is unavailable\n", name); \
  } \
} while (0)

static void hwbuffer_acquire(AHardwareBuffer *buffer) {
  (void)buffer;
  NOTSUP("AHardwareBuffer_acquire");
}

static void hwbuffer_release(AHardwareBuffer *buffer) {
  (void)buffer;
  NOTSUP("AHardwareBuffer_release");
}

static void hwbuffer_describe(const AHardwareBuffer *buffer,
                              AHardwareBuffer_Desc *out_desc) {
  (void)buffer;
  if (out_desc) memset(out_desc, 0, sizeof(*out_desc));
  NOTSUP("AHardwareBuffer_describe");
}

static media_status_t image_reader_new_with_usage(int32_t width, int32_t height,
                                                   int32_t format, uint64_t usage,
                                                   int32_t max_images,
                                                   AImageReader **out_reader) {
  (void)width; (void)height; (void)format; (void)usage; (void)max_images;
  if (out_reader) *out_reader = NULL;
  NOTSUP("AImageReader_newWithUsage");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static void image_reader_delete(AImageReader *reader) {
  (void)reader;
  NOTSUP("AImageReader_delete");
}

static media_status_t image_reader_get_window(AImageReader *reader,
                                               ANativeWindow **out_window) {
  (void)reader;
  if (out_window) *out_window = NULL;
  NOTSUP("AImageReader_getWindow");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t image_reader_set_image_listener(
    AImageReader *reader, AImageReader_ImageListener *listener) {
  (void)reader; (void)listener;
  NOTSUP("AImageReader_setImageListener");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t image_reader_set_buffer_removed_listener(
    AImageReader *reader, AImageReader_BufferRemovedListener *listener) {
  (void)reader; (void)listener;
  NOTSUP("AImageReader_setBufferRemovedListener");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t image_reader_acquire_latest_image(AImageReader *reader,
                                                         AImage **out_image) {
  (void)reader;
  if (out_image) *out_image = NULL;
  NOTSUP("AImageReader_acquireLatestImage");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static void image_delete(AImage *image) {
  (void)image;
  NOTSUP("AImage_delete");
}

static void image_delete_async(AImage *image, int release_fence_fd) {
  (void)image; (void)release_fence_fd;
  NOTSUP("AImage_deleteAsync");
}

static media_status_t image_get_hardware_buffer(const AImage *image,
                                                 AHardwareBuffer **out_buffer) {
  (void)image;
  if (out_buffer) *out_buffer = NULL;
  NOTSUP("AImage_getHardwareBuffer");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t image_get_width(const AImage *image, int32_t *out_width) {
  (void)image;
  if (out_width) *out_width = 0;
  NOTSUP("AImage_getWidth");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static media_status_t image_get_timestamp(const AImage *image,
                                           int64_t *out_timestamp_ns) {
  (void)image;
  if (out_timestamp_ns) *out_timestamp_ns = 0;
  NOTSUP("AImage_getTimestamp");
  return AMEDIA_ERROR_UNSUPPORTED_LOCAL;
}

static AChoreographer *choreographer_get_instance(void) {
  NOTSUP("AChoreographer_getInstance");
  return NULL;
}

static void choreographer_post_frame_callback(
    AChoreographer *choreographer, AChoreographerFrameCallback callback,
    void *data) {
  (void)choreographer; (void)callback; (void)data;
  NOTSUP("AChoreographer_postFrameCallback");
}

static void choreographer_post_frame_callback64(
    AChoreographer *choreographer, AChoreographerFrameCallback64 callback,
    void *data) {
  (void)choreographer; (void)callback; (void)data;
  NOTSUP("AChoreographer_postFrameCallback64");
}

static void *native_window_to_surface(void *env, ANativeWindow *window) {
  (void)env; (void)window;
  NOTSUP("ANativeWindow_toSurface");
  return NULL;
}

#define OPTIONAL_FUNC(name, fn) { (char *)(name), (uintptr_t)(fn) }
static DynLibFunction optional_imports[] = {
  OPTIONAL_FUNC("AHardwareBuffer_acquire", hwbuffer_acquire),
  OPTIONAL_FUNC("AHardwareBuffer_describe", hwbuffer_describe),
  OPTIONAL_FUNC("AHardwareBuffer_release", hwbuffer_release),
  OPTIONAL_FUNC("AImageReader_acquireLatestImage", image_reader_acquire_latest_image),
  OPTIONAL_FUNC("AImageReader_delete", image_reader_delete),
  OPTIONAL_FUNC("AImageReader_getWindow", image_reader_get_window),
  OPTIONAL_FUNC("AImageReader_newWithUsage", image_reader_new_with_usage),
  OPTIONAL_FUNC("AImageReader_setBufferRemovedListener", image_reader_set_buffer_removed_listener),
  OPTIONAL_FUNC("AImageReader_setImageListener", image_reader_set_image_listener),
  OPTIONAL_FUNC("AImage_delete", image_delete),
  OPTIONAL_FUNC("AImage_deleteAsync", image_delete_async),
  OPTIONAL_FUNC("AImage_getHardwareBuffer", image_get_hardware_buffer),
  OPTIONAL_FUNC("AImage_getTimestamp", image_get_timestamp),
  OPTIONAL_FUNC("AImage_getWidth", image_get_width),
  OPTIONAL_FUNC("AChoreographer_getInstance", choreographer_get_instance),
  OPTIONAL_FUNC("AChoreographer_postFrameCallback", choreographer_post_frame_callback),
  OPTIONAL_FUNC("AChoreographer_postFrameCallback64", choreographer_post_frame_callback64),
  OPTIONAL_FUNC("ANativeWindow_toSurface", native_window_to_surface)
};
#undef OPTIONAL_FUNC
#undef NOTSUP

DynLibFunction *ldoe_ndk_optional_compat_imports(size_t *count_out) {
  if (count_out)
    *count_out = sizeof(optional_imports) / sizeof(optional_imports[0]);
  return optional_imports;
}
