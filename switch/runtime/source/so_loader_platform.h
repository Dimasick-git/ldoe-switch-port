#ifndef LDOE_SO_LOADER_PLATFORM_H
#define LDOE_SO_LOADER_PLATFORM_H

#ifdef __cplusplus
extern "C" {
#endif

int debugPrintf(const char *format, ...);
void fatal_error(const char *format, ...) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif
