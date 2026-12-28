#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "switch_portlibs_compat.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
#include <zlib.h>
#include <GLES3/gl3.h>

#define PORTLIB_FUNC(name, fn) { (char *)(name), (uintptr_t)(fn) }

static int ldoe_fseeko64(FILE *stream, int64_t offset, int whence) {
  return fseeko(stream, (off_t)offset, whence);
}

static int64_t ldoe_ftello64(FILE *stream) {
  return (int64_t)ftello(stream);
}

static DynLibFunction portlibs_imports[] = {
  PORTLIB_FUNC("deflate", deflate),
  PORTLIB_FUNC("deflateEnd", deflateEnd),
  PORTLIB_FUNC("deflateInit2_", deflateInit2_),
  PORTLIB_FUNC("deflateInit_", deflateInit_),
  PORTLIB_FUNC("ftello64", ldoe_ftello64),
  PORTLIB_FUNC("fseeko64", ldoe_fseeko64),
  PORTLIB_FUNC("glGetString", glGetString),
  PORTLIB_FUNC("inflateInit_", inflateInit_),
  PORTLIB_FUNC("remainderf", remainderf),
  PORTLIB_FUNC("zError", zError)
};
#undef PORTLIB_FUNC

static const DynLibVersionFunction portlibs_versioned_imports[] = {
  { "remainderf", "libm.so", "LIBC", (uintptr_t)remainderf }
};

DynLibFunction *ldoe_switch_portlibs_imports(size_t *count_out) {
  if (count_out)
    *count_out = sizeof(portlibs_imports) / sizeof(portlibs_imports[0]);
  return portlibs_imports;
}

const DynLibVersionFunction *ldoe_switch_portlibs_versioned_imports(size_t *count_out) {
  if (count_out)
    *count_out = sizeof(portlibs_versioned_imports) /
                 sizeof(portlibs_versioned_imports[0]);
  return portlibs_versioned_imports;
}
