/* Fixed LDOE SD root, initialized before opening debug.log. */
#ifndef NX_GAMEROOT_H
#define NX_GAMEROOT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Resolve once. Safe to call again (subsequent calls are no-ops). */
void game_root_init(int argc, char **argv);

/* "sdmc:/switch/<folder>" -- device-qualified, never a trailing slash. */
const char *game_root(void);

/* "/switch/<folder>" -- Unix-rooted. Hand THIS to the engine/managed side:
 * Path.Combine treats "sdmc:/x" as drive-relative and mangles it. */
const char *game_root_unix(void);

/* "sdmc:/switch/<folder>/debug.log" */
const char *game_log_path(void);

/* Reads of /switch/ldoe/base.apk resolve to sdmc:/LDOE/.apk.
 * Paths below base.apk/ resolve to the extracted files. */
const char *game_apk_path(void);

/* snprintf "<root>/<rel>" into buf. A leading '/' on rel is tolerated.
 * Returns what snprintf returns. */
int game_path(char *buf, size_t sz, const char *rel);
/* Installed NSP: immutable assets in title RomFS, saves/config/cache on SD. */
int game_installed(void);
int game_content_relative(const char *rel);
const char *game_content_redirect(const char *path, char *buf, size_t sz);

#ifdef __cplusplus
}
#endif

#endif /* NX_GAMEROOT_H */
