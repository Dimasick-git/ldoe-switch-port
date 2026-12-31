/* LDOE on SD uses one fixed directory. Other Unity games share the same library names. MIT. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
#include <switch.h>

#include "config.h"
#include "nx_gameroot.h"

/* "sdmc:/switch/<folder>"  -- device-qualified, no trailing slash */
static char g_root[256];
/* "/switch/<folder>"       -- Unix-rooted, for managed Path APIs */
static char g_root_unix[256];
/* "sdmc:/switch/<folder>/debug.log" */
static char g_log[288];
static char g_apk[272];
static int  g_resolved = 0;
static int g_installed;

static void derive_from_root(void) {
  /* Unix-rooted form: drop a leading "device:" if present. Managed Path.Combine
   * treats "sdmc:/x" as a relative path on a drive, which silently corrupts
   * every path it builds, so the engine must be handed "/switch/...". */
  const char *colon = strchr(g_root, ':');
  const char *unix_part = (colon && colon[1] == '/') ? colon + 1 : g_root;
  snprintf(g_root_unix, sizeof g_root_unix, "%s", unix_part);

  snprintf(g_log, sizeof g_log, "%s/debug-r54.log", g_root);
  snprintf(g_apk, sizeof g_apk, "%s/base.apk", g_root_unix);
}

void game_root_init(int argc, char **argv) {
  (void)argc; (void)argv;
  if (g_resolved) return;
  g_resolved = 1;
  snprintf(g_root, sizeof g_root, "%s", GAME_HOME);
  derive_from_root();
}

/* Lazy fallback so a caller that runs before game_root_init() -- an early
 * debugPrintf, say -- still gets something usable rather than an empty string. */
static void ensure(void) {
  if (!g_resolved) game_root_init(0, NULL);
}

const char *game_root(void)      { ensure(); return g_root; }
const char *game_root_unix(void) { ensure(); return g_root_unix; }
const char *game_log_path(void)  { ensure(); return g_log; }
const char *game_apk_path(void)  { ensure(); return g_apk; }

int game_path(char *buf, size_t sz, const char *rel) {
  ensure();
  if (!buf || sz == 0) return -1;
  if (!rel || !*rel) return snprintf(buf, sz, "%s", g_root);
  while (*rel == '/') rel++;               /* accept "/x" or "x" alike */
  return snprintf(buf, sz, "%s/%s", g_installed && game_content_relative(rel) ? "nxdata:/ultrakill" : g_root, rel);
}

int game_installed(void) { ensure();return g_installed; }

int game_content_relative(const char *rel) {
  if (!rel || strstr(rel,"..") || strchr(rel,'\\')) return 0;
  return !strcmp(rel,"assets") || !strncmp(rel,"assets/",7) ||
    !strcmp(rel,"licenses") || !strncmp(rel,"licenses/",9) ||
    !strcmp(rel,"libunity.so") || !strcmp(rel,"libmain.so") ||
    !strcmp(rel,"libil2cpp.so") || !strcmp(rel,"offsets.ini");
}

const char *game_content_redirect(const char *path,char *buf,size_t sz) {
  if (!game_installed() || !path) return path;
  const char *rel=path;
  size_t n=strlen(g_root),u=strlen(g_root_unix);
  if (!strncmp(rel,g_root,n) && rel[n]=='/') rel+=n+1;
  else if (!strncmp(rel,g_root_unix,u) && rel[u]=='/') rel+=u+1;
  else if (*rel=='/' || strchr(rel,':')) return path;
  if (!game_content_relative(rel)) return path;
  snprintf(buf,sz,"nxdata:/ultrakill/%s",rel);return buf;
}
