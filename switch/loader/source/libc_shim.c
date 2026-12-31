#include "nx_guest_time.h"
/* libc_shim.c -- bionic-compatible libc wrappers for the game's Android libraries
 *
 * The Android engine and its C++ runtime are linked against bionic. Where the
 * bionic and newlib ABIs differ (struct layouts, flag values, missing
 * functions) we provide converting wrappers here; everything that matches is
 * passed straight through from imports.c. Online/IPC functionality (sockets,
 * fork/exec, dlopen of system libs) is dead on Switch and stubbed to fail
 * cleanly so the engine falls back to offline behaviour.
 *
 * This software may be modified and distributed under the terms
 * of the MIT license. See the LICENSE file for details.
 */

#define _GNU_SOURCE

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>  /* strncasecmp */
#include <math.h>
#include <errno.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <malloc.h>
#include "nx_alloc_diag.h"
#include "config.h"
#include "nx_gameroot.h"   /* runtime game folder (was hardcoded GAME_HOME) */
#include "nx_cpu.h"
#include "nx_frame.h"
#include "nx_sync_registry.h"
#include "nx_warp.h"
#include "nx_shader_diag.h"
#include <wchar.h>
#include <wctype.h>
#include <time.h>
#include <sys/stat.h>
#include <switch.h>
#include <EGL/egl.h>     /* eglGetProcAddress: resolve the full GLES API for dlsym */

#include "config.h"
#include "util.h"
#include "error.h"
#include "imports.h"   /* dynlib_find_export (dlsym shim lookup) */
#include "so_util.h"
#include "libc_shim.h"
#include "android_native_unity.h"
#include "diag.h"

// ---------------------------------------------------------------------------
// fortify (_chk) wrappers: ignore the object-size argument
// ---------------------------------------------------------------------------

void *__memcpy_chk_fake(void *dst, const void *src, size_t n, size_t dstlen) { (void)dstlen; return memcpy(dst, src, n); }
void *__memmove_chk_fake(void *dst, const void *src, size_t n, size_t dstlen) { (void)dstlen; return memmove(dst, src, n); }
void *__memset_chk_fake(void *dst, int c, size_t n, size_t dstlen) { (void)dstlen; return memset(dst, c, n); }
char *__strcat_chk_fake(char *dst, const char *src, size_t dstlen) { (void)dstlen; return strcat(dst, src); }
char *__strchr_chk_fake(const char *s, int c, size_t slen) { (void)slen; return strchr(s, c); }
char *__strcpy_chk_fake(char *dst, const char *src, size_t dstlen) { (void)dstlen; return strcpy(dst, src); }
size_t __strlen_chk_fake(const char *s, size_t slen) { (void)slen; return strlen(s); }
char *__strncat_chk_fake(char *dst, const char *src, size_t n, size_t dstlen) { (void)dstlen; return strncat(dst, src, n); }
char *__strncpy_chk_fake(char *dst, const char *src, size_t n, size_t dstlen) { (void)dstlen; return strncpy(dst, src, n); }
char *__strncpy_chk2_fake(char *dst, const char *src, size_t n, size_t dstlen, size_t srclen) { (void)dstlen; (void)srclen; return strncpy(dst, src, n); }
char *__strrchr_chk_fake(const char *s, int c, size_t slen) { (void)slen; return strrchr(s, c); }
int __vsnprintf_chk_fake(char *s, size_t maxlen, int flag, size_t slen, const char *fmt, va_list va) { (void)flag; (void)slen; return vsnprintf(s, maxlen, fmt, va); }
int __vsprintf_chk_fake(char *s, int flag, size_t slen, const char *fmt, va_list va) { (void)flag; (void)slen; return vsprintf(s, fmt, va); }

int __snprintf_chk_fake(char *s, size_t maxlen, int flag, size_t slen, const char *fmt, ...) {
  (void)flag; (void)slen;
  va_list va; va_start(va, fmt);
  int r = vsnprintf(s, maxlen, fmt, va);
  va_end(va);
  return r;
}
int __sprintf_chk_fake(char *s, int flag, size_t slen, const char *fmt, ...) {
  (void)flag; (void)slen;
  va_list va; va_start(va, fmt);
  int r = vsprintf(s, fmt, va);
  va_end(va);
  return r;
}

// fortified read helpers ignore the buffer-size guard
int   __open_2_fake(const char *path, int flags) { return open_fake(path, flags); }
long  __read_chk_fake(int fd, void *buf, size_t count, size_t buflen) { (void)buflen; return read_fake(fd, buf, count); }
long  __pread_chk_fake(int fd, void *buf, size_t count, long off, size_t buflen) {
  (void)buflen;
  return nx_pread(fd, buf, count, off);   /* атомарно, см. nx_pread */
}
void  __FD_SET_chk_fake(int fd, void *set, size_t setlen) { (void)setlen; if (set && fd >= 0 && fd < 1024) ((unsigned long *)set)[fd / (8 * sizeof(long))] |= (1ul << (fd % (8 * sizeof(long)))); }
int   __FD_ISSET_chk_fake(int fd, const void *set, size_t setlen) { (void)setlen; if (set && fd >= 0 && fd < 1024) return (((const unsigned long *)set)[fd / (8 * sizeof(long))] >> (fd % (8 * sizeof(long)))) & 1; return 0; }

// ---------------------------------------------------------------------------
// misc bionic functions
// ---------------------------------------------------------------------------

// Native twin of the android.os.Build.* JNI fields. libunity calls this to
// detect API level / ABI / device; returning "" (the old stub) made it
// mis-detect the platform. Hand back Switch-sane values for the keys engines
// actually query; everything else stays empty (= property unset, the normal
// Android case). Return value is the value length, per bionic contract.
int __system_property_get_fake(const char *name, char *value) {
  if (!value) return 0;
  const char *v = "";
  if (name) {
    if      (!strcmp(name, "ro.build.version.sdk"))        v = "33";
    else if (!strcmp(name, "ro.build.version.release"))    v = "13";
    else if (!strcmp(name, "ro.build.version.codename"))   v = "REL";
    else if (!strcmp(name, "ro.product.cpu.abi"))          v = "arm64-v8a";
    else if (!strcmp(name, "ro.product.cpu.abilist"))      v = "arm64-v8a";
    else if (!strcmp(name, "ro.product.cpu.abilist64"))    v = "arm64-v8a";
    else if (!strcmp(name, "ro.product.cpu.abi2"))         v = "";
    else if (!strcmp(name, "ro.product.model"))            v = "Switch";
    else if (!strcmp(name, "ro.product.manufacturer"))     v = "Nintendo";
    else if (!strcmp(name, "ro.product.brand"))            v = "Nintendo";
    else if (!strcmp(name, "ro.product.name"))             v = "Switch";
    else if (!strcmp(name, "ro.product.device"))           v = "Switch";
    else if (!strcmp(name, "ro.product.board"))            v = "nx";
    else if (!strcmp(name, "ro.hardware"))                 v = "nx";
    else if (!strcmp(name, "ro.board.platform"))           v = "nx";
    else if (!strcmp(name, "ro.build.fingerprint"))        v = "Nintendo/Switch/Switch:13/REL/10007:user/release-keys";
    else if (!strcmp(name, "ro.build.characteristics"))    v = "default";
    else if (!strcmp(name, "ro.build.type"))               v = "user";
    else if (!strcmp(name, "ro.build.tags"))               v = "release-keys";
    else if (!strcmp(name, "ro.debuggable"))               v = "0";
    else if (!strcmp(name, "ro.secure"))                   v = "1";
    else if (!strcmp(name, "ro.kernel.qemu"))              v = "0";
    else if (!strcmp(name, "ro.opengles.version"))         v = "196610"; /* GLES 3.2 */
    else if (!strcmp(name, "dalvik.vm.heapsize"))          v = "512m";
    else if (!strcmp(name, "persist.sys.timezone"))        v = "UTC";
  }
  size_t n = strlen(v);
  if (n > 91) n = 91;            /* PROP_VALUE_MAX-1 */
  memcpy(value, v, n); value[n] = '\0';
  return (int)n;
}
unsigned long getauxval_fake(unsigned long type) { (void)type; return 0; }

int gettid_fake(void) {
  u64 tid = 1;
  if (R_SUCCEEDED(svcGetThreadId(&tid, CUR_THREAD_HANDLE)) && tid)
    return (int)(tid & 0x7fffffff);
  return 1;
}

#define ARM64_SYS_GETTID            178
#define ARM64_SYS_FUTEX             98
#define ARM64_SYS_SCHED_SETAFFINITY 122
#define ARM64_SYS_SCHED_GETAFFINITY 123
#define ARM64_SYS_PROCESS_VM_READV  270
#define ARM64_SYS_PROCESS_VM_WRITEV 271

// Raw Android futexes must remain usable while GC has suspended mutators.
// A bucket mutex once blocked FUTEX_WAKE while held by a suspended thread. Use
// Horizon's atomic compare-and-wait/wake directly: there is no userspace owner.
#define FUTEX_WAIT        0
#define FUTEX_WAKE        1
#define FUTEX_WAIT_BITSET 9
#define FUTEX_WAKE_BITSET 10
#define FUTEX_CMD_MASK    0x7f
#define FUTEX_CLOCK_REALTIME 0x100
#define NX_FUTEX_POLL_NS 16000000LL

static int64_t futex_ns(uint64_t seconds,uint64_t nanoseconds) {
  return seconds>((uint64_t)INT64_MAX-nanoseconds)/1000000000ULL ? INT64_MAX :
    (int64_t)(seconds*1000000000ULL+nanoseconds);
}
static long futex_impl(volatile int32_t *uaddr, int op, int val, const struct timespec *to) {
  const int cmd=op & FUTEX_CMD_MASK;
  if(cmd!=FUTEX_WAIT && cmd!=FUTEX_WAIT_BITSET && cmd!=FUTEX_WAKE && cmd!=FUTEX_WAKE_BITSET) {
    errno=ENOSYS;return -1;
  }
  if(!uaddr){errno=EFAULT;return -1;}
  if((uintptr_t)uaddr & 3){errno=EINVAL;return -1;}
  if(cmd==FUTEX_WAKE || cmd==FUTEX_WAKE_BITSET) {
    if(val<0){errno=EINVAL;return -1;}
    if(!val)return 0;
    // Bitset wake keeps the previous broadcast behavior. Callers recheck their
    // word; SVC does not expose the number actually woken, so retain the old
    // approximate return count. No mutex, allocation, or log on this path.
    Result rc=svcSignalToAddress((void *)uaddr,SignalType_Signal,0,
      cmd==FUTEX_WAKE_BITSET?INT32_MAX:val);
    if(R_SUCCEEDED(rc))return val;
    errno=(rc==KERNELRESULT(InvalidAddress) || rc==KERNELRESULT(InvalidMemoryState))?EFAULT:EINVAL;
    return -1;
  }
  int64_t timeout=NX_FUTEX_POLL_NS;int deadline=0;
  if(to) {
    if(to->tv_sec<0 || to->tv_nsec<0 || to->tv_nsec>=1000000000L){errno=EINVAL;return -1;}
    int64_t duration;
    if(cmd==FUTEX_WAIT_BITSET) {
      struct timespec now;
      if(clock_gettime(op & FUTEX_CLOCK_REALTIME?CLOCK_REALTIME:CLOCK_MONOTONIC,&now))return -1;
      if(to->tv_sec<now.tv_sec || (to->tv_sec==now.tv_sec && to->tv_nsec<=now.tv_nsec))duration=0;
      else {
        uint64_t seconds=(uint64_t)to->tv_sec-(uint64_t)now.tv_sec;
        int64_t ns=to->tv_nsec-now.tv_nsec;
        if(ns<0){--seconds;ns+=1000000000LL;}
        duration=futex_ns(seconds,(uint64_t)ns);
      }
    } else duration=futex_ns((uint64_t)to->tv_sec,(uint64_t)to->tv_nsec);
    if(duration<=timeout){timeout=duration;deadline=1;}
  }
  /* поток рендера ждёт команды -- пора ли вставить повёрнутый кадр (nx_warp.c) */
  int warp_cut=0;
  if(nx_warp_on_render_thread()) {
    const int64_t w=nx_warp_idle();
    if(w>=0 && w<timeout){timeout=w;warp_cut=1;}
  }
  diag_wait_enter(DIAG_W_FUTEX,(const void *)uaddr);
  const int on_main=nx_frame_on_main();   /* ожидание главного потока -> фаза кадра */
  const uint64_t wait_start=on_main?armGetSystemTick():0;
  Result rc=svcWaitForAddress((void *)uaddr,ArbitrationType_WaitIfEqual,val,timeout);
  extern void nx_record_futex(uint64_t,int);
  if(on_main)nx_record_futex(armGetSystemTick()-wait_start,rc==KERNELRESULT(TimedOut));
  diag_wait_exit();
  if(R_SUCCEEDED(rc))return 0;
  if(rc==KERNELRESULT(TimedOut) && (!deadline || warp_cut))return 0; // permitted spurious wake, same 16 ms poll as before
  if(rc==KERNELRESULT(TimedOut))errno=NX_GUEST_TIMEOUT;
  else if(rc==KERNELRESULT(InvalidState))errno=EAGAIN; // changed atomically before sleeping: no lost wake
  else if(rc==KERNELRESULT(Cancelled))errno=EINTR;
  else if(rc==KERNELRESULT(InvalidAddress) || rc==KERNELRESULT(InvalidMemoryState))errno=EFAULT;
  else errno=EINVAL;
  return -1;
}

/* newlib has no <sys/uio.h>; the kernel iovec layout is just {ptr, len}. */
struct nx_iovec { void *iov_base; size_t iov_len; };

/* Validate that [addr, addr+len) is mapped and readable via svcQueryMemory, so a
 * self process_vm_readv can copy safely instead of risking a fault. */
static int nx_addr_readable(uintptr_t addr, size_t len) {
  uintptr_t a = addr, end = addr + len;
  while (a < end) {
    MemoryInfo mi; u32 pi;
    if (R_FAILED(svcQueryMemory(&mi, &pi, a))) return 0;
    if (mi.type == 0) return 0;                 /* MemType_Unmapped */
    if ((mi.perm & Perm_R) == 0) return 0;      /* not readable */
    uintptr_t be = (uintptr_t)mi.addr + mi.size;
    if (be <= a) return 0;
    a = be;
  }
  return 1;
}

long syscall_fake(long number, ...) {
  switch (number) {
    case ARM64_SYS_GETTID: return gettid_fake();
    case ARM64_SYS_FUTEX: {
      va_list va; va_start(va, number);
      volatile int32_t *uaddr = va_arg(va, volatile int32_t *);
      const int op  = va_arg(va, int);
      const int val = va_arg(va, int);
      const struct timespec *to=NULL;
      if((op & FUTEX_CMD_MASK)==FUTEX_WAIT || (op & FUTEX_CMD_MASK)==FUTEX_WAIT_BITSET)
        to=va_arg(va,const struct timespec *);
      va_end(va);
      return futex_impl(uaddr,op,val,to);
    }
    case ARM64_SYS_SCHED_SETAFFINITY:
    case ARM64_SYS_SCHED_GETAFFINITY: {
      va_list va; va_start(va, number);
      int pid = va_arg(va, int);
      size_t size = va_arg(va, size_t);
      void *set = va_arg(va, void *);
      va_end(va);
      if (number == ARM64_SYS_SCHED_SETAFFINITY) return nx_sched_setaffinity(pid, size, set);
      return nx_sched_getaffinity(pid, size, set) == 0 ? (long)sizeof(uint64_t) : -1;
    }
    case ARM64_SYS_PROCESS_VM_READV:
    case ARM64_SYS_PROCESS_VM_WRITEV: {
      /* Self memory copy used as a fault-safe read/write probe. Stubbing it to
       * ENOSYS made the caller spin once per frame (a process_vm_readv flood),
       * wedging the boot path. Implement it for the own-process case: validate
       * each remote range with svcQueryMemory, then copy the readable parts. */
      va_list va; va_start(va, number);
      long pid                   = va_arg(va, long); (void)pid;
      const struct nx_iovec *liov   = va_arg(va, const struct nx_iovec *);
      unsigned long lcnt         = va_arg(va, unsigned long);
      const struct nx_iovec *riov   = va_arg(va, const struct nx_iovec *);
      unsigned long rcnt         = va_arg(va, unsigned long);
      va_end(va);
      int writing = (number == ARM64_SYS_PROCESS_VM_WRITEV);
      static int dbg = 0;
      if (dbg < 5) {
        dbg++;
        debugPrintf("[sys%ld] %s lcnt=%lu rcnt=%lu remote0=%p rlen0=%zu caller=%p\n",
                    number, writing ? "vm_writev" : "vm_readv", lcnt, rcnt,
                    rcnt ? riov[0].iov_base : NULL, rcnt ? riov[0].iov_len : 0,
                    __builtin_return_address(0));
      }
      ssize_t total = 0;
      unsigned long li = 0, ri = 0; size_t lo = 0, ro = 0;
      while (li < lcnt && ri < rcnt) {
        char *lp = (char *)liov[li].iov_base + lo;
        char *rp = (char *)riov[ri].iov_base + ro;
        size_t lrem = liov[li].iov_len - lo, rrem = riov[ri].iov_len - ro;
        size_t n = lrem < rrem ? lrem : rrem;
        char *probe = writing ? lp : rp;   /* the side being read-from must be readable */
        if (!nx_addr_readable((uintptr_t)probe, n)) {
          if (total == 0) { errno = EFAULT; return -1; }
          return total;
        }
        if (writing) memcpy(rp, lp, n); else memcpy(lp, rp, n);
        total += (ssize_t)n; lo += n; ro += n;
        if (lo == liov[li].iov_len) { li++; lo = 0; }
        if (ro == riov[ri].iov_len) { ri++; ro = 0; }
      }
      return total;
    }
  }
  debugPrintf("libc: syscall(%ld) -> ENOSYS\n", number);
  errno = ENOSYS;
  return -1;
}

void sincosf_fake(float x, float *s, float *c) { *s = sinf(x); *c = cosf(x); }
int sched_get_priority_max_fake(int policy) { (void)policy; return 0; }
int sched_get_priority_min_fake(int policy) { (void)policy; return 0; }
void android_set_abort_message_fake(const char *msg) { debugPrintf("abort message: %s\n", msg ? msg : "(null)"); }
size_t __ctype_get_mb_cur_max_fake(void) { return 1; }
int __register_atfork_fake(void) { return 0; }
int __cxa_thread_atexit_impl_fake(void (*fn)(void *), void *arg, void *dso) { (void)fn; (void)arg; (void)dso; return 0; }

#define BIONIC_SC_PAGESIZE 39
#define BIONIC_SC_PAGE_SIZE 40
#define BIONIC_SC_NPROCESSORS_CONF 96
#define BIONIC_SC_NPROCESSORS_ONLN 97
#define BIONIC_SC_PHYS_PAGES 98

long sysconf_fake(int name) {
  switch (name) {
    case BIONIC_SC_PAGESIZE:
    case BIONIC_SC_PAGE_SIZE: return 0x1000;
    case BIONIC_SC_NPROCESSORS_CONF:
    case BIONIC_SC_NPROCESSORS_ONLN: return nx_cpu_count();
    // Report 512 MB (matches synthetic /proc/meminfo MemTotal) to make Unity's
    // DynamicHeap reserve fewer 256MB regions; real backing (arena/OC) holds more.
    case BIONIC_SC_PHYS_PAGES: return (512ll * 1024 * 1024) / 0x1000;
    default: return -1;
  }
}
long pathconf_fake(const char *path, int name) { (void)path; (void)name; return -1; }

// ---------------------------------------------------------------------------
// open() flag translation (bionic/linux -> newlib)
// ---------------------------------------------------------------------------

#define LINUX_O_CREAT  0100
#define LINUX_O_EXCL   0200
#define LINUX_O_TRUNC  01000
#define LINUX_O_APPEND 02000

static int convert_open_flags(int flags) {
  int out = flags & 3;
  if (flags & LINUX_O_CREAT)  out |= O_CREAT;
  if (flags & LINUX_O_EXCL)   out |= O_EXCL;
  if (flags & LINUX_O_TRUNC)  out |= O_TRUNC;
  if (flags & LINUX_O_APPEND) out |= O_APPEND;
  return out;
}

// Android code may address data under pack subdirectories that do not exist in
// the game dir. If a read path with a subdirectory is missing,
// fall back to just its basename in the cwd (the game dir). Reads only -- never
// redirect a write -- and only when the basename actually exists.
static int basename_fallback(const char *path, char *out, size_t outsz) {
  const char *slash = strrchr(path, '/');
  if (!slash || !slash[1]) return 0;   // no subdir component to strip
  struct stat st;
  snprintf(out, outsz, "%s", slash + 1); // basename, resolved against the cwd
  return stat(out, &st) == 0;
}

// Create one directory, skipping paths newlib's mkdir() can't handle safely.
// A bare "device:" path (e.g. "sdmc:") makes newlib resolve to a device root
// with an empty in-device path and dereference a NULL devoptab -- a Data Abort
// reading devoptab->mkdir_r at +0x68. Refuse those (and null/empty).
static int safe_mkdir(const char *p) {
  if (!p || !*p) { errno = EINVAL; return -1; }
  const char *colon = strchr(p, ':');
  if (colon) {                       // has a "device:" prefix
    const char *in = colon + 1;      // the path inside the device
    while (*in == '/') in++;
    if (!*in) { errno = EEXIST; return 0; }  // "sdmc:" / "sdmc:/" -> root, skip
    // A single top-level component ("sdmc:/switch") also null-derefs newlib's
    // devoptab. Such dirs (the homebrew mount point) always pre-exist already.
    if (!strchr(in, '/')) { errno = EEXIST; return 0; }
  }
  return mkdir(p, 0777);
}

// mkdir -p: create `dir` and every missing parent. Save data lives in subdirs
// the engine only mkdir()s one level at a time, so a deeper missing parent left
// the whole chain (and the save write) failing.
//
// We must NOT try to create the game root or any ancestor of it ("sdmc:",
// "sdmc:/switch", "sdmc:/switch/ultrakill"): they already exist, they aren't
// ours, and newlib's mkdir() of a *top-level* path (one component under the
// device, e.g. "sdmc:/switch") null-derefs its devoptab -> Data Abort at the
// mkdir_r slot (+0x68). So begin the parent walk *after* GAME_HOME.
static void mkdir_p_dir(const char *dir) {
  if (!dir || !*dir) return;
  char tmp[512];
  if (snprintf(tmp, sizeof(tmp), "%s", dir) <= 0) return;
  size_t skip;
  const char *groot = game_root();          /* runtime, not baked in */
  const size_t glen = strlen(groot);
  if (strncmp(tmp, groot, glen) == 0 && (tmp[glen] == '/' || tmp[glen] == '\0')) {
    skip = glen;                                  // only create *under* the game root
  } else {
    const char *colon = strchr(tmp, ':');         // unknown base: at least skip "device:"
    skip = colon ? (size_t)(colon + 1 - tmp) : 0;
  }
  for (char *p = tmp + skip + 1; *p; p++)
    if (*p == '/') { *p = '\0'; safe_mkdir(tmp); *p = '/'; }
  if (tmp[skip]) safe_mkdir(tmp);
}
// create the parent directory chain of a file path
static void mkdir_parents(const char *filepath) {
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s", filepath);
  char *last = strrchr(tmp, '/');
  if (!last || last == tmp) return;
  *last = '\0';
  mkdir_p_dir(tmp);
}

static const char *root_relative_redirect(const char *path, char *buf, size_t sz);
static void fd_ino_set(int fd, const char *path);
void nx_stat_cache_invalidate(void);   /* кэш stat, ниже */

// mkdir wrapper: create the full chain and treat "already exists" as success
int mkdir_fake(const char *path, unsigned mode) {
  (void)mode;
  if (!path || !*path) { errno = EINVAL; return -1; }
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  nx_stat_cache_invalidate();
  mkdir_p_dir(path);
  int r = safe_mkdir(path);
  if (r != 0 && errno == EEXIST) r = 0;
  return r;
}

int g_watch_fd = -1;   /* bundle/asset fd: trace its reads/seeks to debug header load */
void watch_dump(const char *tag, int fd, long a, long b, const void *buf, long got) {
  if (fd != g_watch_fd) return;
  char h[64]; int n = (got > 16 ? 16 : (got < 0 ? 0 : (int)got));
  int p = 0; for (int i = 0; i < n; i++) p += snprintf(h + p, sizeof(h) - p, "%02x ", ((const unsigned char *)buf)[i]);
  h[p] = 0;
  debugPrintf("[io] %s fd=%d a=%ld b=%ld -> %ld  [%s]\n", tag, fd, a, b, got, h);
}

/* lseek for arm64: off_t is already 64-bit, so this also services lseek64.
 * lseek64 was previously stubbed to return 0 (no seek) -- that made libunity's
 * archive reader see data.unity3d as empty/mis-positioned ("Unable to read
 * header from archive file"), since it lseek64(SEEK_END)s to size the file. */
/* Позиция файла общая у всех потоков, а pread у newlib нет -- он у нас сделан
 * как lseek + read + возврат позиции. Без блокировки два потока, читающие один
 * бандл (загрузчик сцены и асинхронное чтение текстур), сбивали друг другу
 * позицию. Сжатые блоки читались не с того места, распаковка падала, и Unity
 * писала «async texture load: failed to load ... .resS», а загрузка сцены
 * ждала эту текстуру вечно. Блокировка на дескриптор: read/write/lseek и
 * pread/pwrite на одном fd идут по очереди. */
#define FD_LOCK_MAX 1024
static Mutex g_fd_lock[FD_LOCK_MAX];
/* Staging in ordinary heap memory avoids libnx's page-by-page fallback
 * when Unity passes its mapped arena as an IPC destination. Only cache
 * immutable read-only files. The caller holds the descriptor mutex. */
#define NX_READ_WINDOW 131072
typedef struct { unsigned char *p; off_t start; size_t len; const unsigned char *seed; size_t seeded; } RefWindow;
static RefWindow windows[FD_LOCK_MAX];
/* Sequential startup read instead of thousands of random small SD requests.
 * The digest ties the table and every byte to this exact APK and trace. */
static unsigned char *prefix_index[4100];
static unsigned prefix_count;
static void load_prefixed(int levels){
  static const unsigned char digest[32]={0xda,0xc0,0x10,0x21,0x2b,0xe,0x70,0x56,0x68,0xa,0xce,0x4b,0x9b,0xd2,0x81,0x3c,0x5e,0xc3,0x1c,0xaf,0x4b,0x6,0x1c,0xb4,0x8f,0x58,0x2f,0xbf,0x15,0xfa,0xaa,0x7};
  static const unsigned char extended[32]={242,76,218,22,76,139,142,5,170,20,253,197,105,77,79,184,252,159,3,113,220,142,245,110,178,64,222,94,200,62,203,89};
  size_t size=levels?113777891:45247882;
  FILE *f=fopen(levels?"sdmc:/switch/ldoe/ldoe-levels48.bin":"sdmc:/switch/ldoe/ldoe-prefix39.bin","rb");
  if(!f)return;
  u64 t=armGetSystemTick();
  unsigned char *p=memalign(4096,size),h[32];
  int ok=p&&fread(p,1,size,f)==size;
  fclose(f);
  if(!ok){free(p);return;}
  sha256CalculateHash(h,p,size);
  if(memcmp(h,levels?extended:digest,32)){free(p);return;}
  size_t pos=0;
  while(pos+36<=size&&prefix_count<4100){
    uint32_t n;memcpy(&n,p+pos+32,4);
    if(n>NX_READ_WINDOW||n>size-pos-36)break;
    prefix_index[prefix_count++]=p+pos;
    pos+=36+n;
  }
  if(pos!=size){prefix_count=0;free(p);return;}
  debugPrintf("[prefix] %u entries in %lu ms\n",prefix_count,(unsigned long)(armTicksToNs(armGetSystemTick()-t)/1000000));
}
void nx_load_prefix(void){
  load_prefixed(1);
  if(!prefix_count)load_prefixed(0);
}
static void seed_window(RefWindow *w,const char *name){
  if(!w->p||!prefix_count||strlen(name)!=39)return;
  unsigned lo=0,hi=prefix_count;
  while(lo<hi){
    unsigned m=(lo+hi)/2;
    unsigned char *b=prefix_index[m];
    int cmp=memcmp(name,b,32);
    if(cmp<0)hi=m;
    else if(cmp>0)lo=m+1;
    else{
      uint32_t n;memcpy(&n,b+32,4);
      w->seed=b+36;w->seeded=n;return;
    }
  }
}
static uint64_t read_ticks,read_calls,read_bytes,read_hits;
uint64_t nx_sum_io(void){return __atomic_load_n(&read_ticks,__ATOMIC_RELAXED);}
static uint64_t boot_tick;
void nx_load_mark(int frame){
  u64 now=armGetSystemTick();
  if(!boot_tick)boot_tick=now;
  extern void nx_network_stats(void);nx_network_stats();
  debugPrintf("[load] t=%lu ms frame=%d reads=%lu MiB=%lu hits=%lu io_ms=%lu\n",
     (unsigned long)(armTicksToNs(now-boot_tick)/1000000),frame,
     (unsigned long)__atomic_load_n(&read_calls,__ATOMIC_RELAXED),
     (unsigned long)(__atomic_load_n(&read_bytes,__ATOMIC_RELAXED)>>20),
     (unsigned long)__atomic_load_n(&read_hits,__ATOMIC_RELAXED),
     (unsigned long)(armTicksToNs(__atomic_load_n(&read_ticks,__ATOMIC_RELAXED))/1000000));
}
static long ref_read(int fd,void *dst,size_t len){
  if(fd<0||fd>=FD_LOCK_MAX||!windows[fd].p||!len)return read(fd,dst,len);
  RefWindow *w=windows+fd;
  off_t pos=lseek(fd,0,SEEK_CUR);
  if(pos<0)return read(fd,dst,len);
  /* Keep the immutable prefix available after reads from the bundle tail. */
  if((uint64_t)pos<w->seeded){
    if(len>w->seeded-pos)len=w->seeded-pos;
    if(lseek(fd,pos+len,SEEK_SET)<0)return -1;
    memcpy(dst,w->seed+pos,len);
    __atomic_fetch_add(&read_hits,1,__ATOMIC_RELAXED);
    return len;
  }
  if(pos<w->start || (uint64_t)(pos-w->start)>=w->len){
    u64 t=armGetSystemTick();
    long r=read(fd,w->p,NX_READ_WINDOW);
    __atomic_fetch_add(&read_ticks,armGetSystemTick()-t,__ATOMIC_RELAXED);
    __atomic_fetch_add(&read_calls,1,__ATOMIC_RELAXED);
    if(r<=0)return r;
    __atomic_fetch_add(&read_bytes,r,__ATOMIC_RELAXED);
    w->start=pos;w->len=r;
  }else __atomic_fetch_add(&read_hits,1,__ATOMIC_RELAXED);
  size_t offset=pos-w->start;
  if(len>w->len-offset)len=w->len-offset;
  if(lseek(fd,pos+len,SEEK_SET)<0)return -1;
  memcpy(dst,w->p+offset,len);
  return len;
}
/* Only the regenerated I2 language export. Never buffer user saves. */
#define LOC_BLOCK (256*1024)
typedef struct {unsigned char *buf;size_t used;unsigned writes,blocks;int error;} LocOut;
static LocOut loc_out[FD_LOCK_MAX];
static int loc_drain(int fd){
  LocOut *out=&loc_out[fd];
  if(out->error){errno=out->error;return -1;}
  size_t done=0;
  while(done<out->used){
    ssize_t n=write(fd,out->buf+done,out->used-done);
    if(n<0 && errno==EINTR)continue;
    if(n<=0){out->error=n<0?errno:EIO;errno=out->error;return -1;}
    done+=n;out->blocks++;
  }
  out->used=0;
  return 0;
}
static long loc_append(int fd,const void *buf,size_t n){
  LocOut *out=&loc_out[fd];
  size_t pos=0;
  out->writes++;
  while(pos<n){
    if((out->error||out->used==LOC_BLOCK)&&loc_drain(fd))return pos?(long)pos:-1;
    size_t take=LOC_BLOCK-out->used;
    if(take>n-pos)take=n-pos;
    memcpy(out->buf+out->used,(const char*)buf+pos,take);
    out->used+=take;pos+=take;
  }
  return pos;
}
void nx_fd_lock(int fd){
  if(fd>=0&&fd<FD_LOCK_MAX){
    mutexLock(&g_fd_lock[fd]);
    if(loc_out[fd].buf)loc_drain(fd);
  }
}
int nx_loc_sync(int fd){
  if(fd<0||fd>=FD_LOCK_MAX)return 0;
  mutexLock(&g_fd_lock[fd]);
  int r=loc_out[fd].buf?loc_drain(fd):0;
  mutexUnlock(&g_fd_lock[fd]);
  return r;
}
void nx_fd_unlock(int fd) { if (fd >= 0 && fd < FD_LOCK_MAX) mutexUnlock(&g_fd_lock[fd]); }

/* Атомарное позиционное чтение/запись: позиция fd после вызова прежняя. */
long nx_pread(int fd, void *buf, size_t n, long off) {
  nx_fd_lock(fd);
  if(fd>=0 && fd<FD_LOCK_MAX && windows[fd].p && off>=0){
    RefWindow *w=windows+fd;
    if((uint64_t)off<w->seeded && n<=w->seeded-off){
      if(n)memcpy(buf,w->seed+off,n);
      __atomic_fetch_add(&read_hits,1,__ATOMIC_RELAXED);
      nx_fd_unlock(fd);return n;
    }
    size_t pos=off-w->start;
    if(pos<w->len && n<=w->len-pos){
      if(n)memcpy(buf,w->p+pos,n);
      __atomic_fetch_add(&read_hits,1,__ATOMIC_RELAXED);
      nx_fd_unlock(fd);return n;
    }
  }
  long cur = lseek(fd, 0, SEEK_CUR);
  long ret = -1;
  if (cur >= 0 && lseek(fd, off, SEEK_SET) >= 0) {
    size_t total = 0;
    while (total < n) {                       /* fsdev может читать не всё сразу */
      long r = ref_read(fd, (char *)buf + total, n - total);
      if (r < 0 && !total) {
        int saved=errno;
        lseek(fd,cur,SEEK_SET);
        nx_fd_unlock(fd);errno=saved;return -1;
      }
      if (r <= 0) break;
      total += (size_t)r;
    }
    lseek(fd, cur, SEEK_SET);
    ret = (long)total;
  }
  nx_fd_unlock(fd);
  return ret;
}
long nx_pwrite(int fd, const void *buf, size_t n, long off) {
  nx_fd_lock(fd);
  long cur = lseek(fd, 0, SEEK_CUR);
  long ret = -1;
  if (cur >= 0 && lseek(fd, off, SEEK_SET) >= 0) {
    ret = write(fd, buf, n);
    lseek(fd, cur, SEEK_SET);
  }
  nx_fd_unlock(fd);
  return ret;
}

long z_lseek(int fd, long off, int whence) {
  if(fd>=0&&fd<FD_LOCK_MAX){
    mutexLock(&g_fd_lock[fd]);
    LocOut *out=&loc_out[fd];
    if(out->buf){
      long pos=lseek(fd,0,SEEK_CUR);
      if(pos>=0&&!out->error){
        long logical=pos+(long)out->used;
        if((whence==SEEK_CUR&&!off)||(whence==SEEK_SET&&off==logical)){
          nx_fd_unlock(fd);return logical;
        }
      }
      if(loc_drain(fd)){nx_fd_unlock(fd);return -1;}
    }
  }
  long r = lseek(fd, off, whence);
  nx_fd_unlock(fd);
  if (fd == g_watch_fd) debugPrintf("[io] lseek fd=%d off=%ld whence=%d -> %ld\n", fd, off, whence, r);
  return r;
}

static const char *synthetic_proc(const char *path);  /* defined below */

// Serve /proc and /sys reads that arrive through raw open() (e.g.
// /proc/self/maps, which the engine opens to enumerate memory mappings).
// newlib's open() can't be memory-backed, so materialize the synthetic content
// into a small file under the game dir and hand back a real fd. Returns an fd,
// or -1 if `path` isn't a node we synthesize (caller proceeds normally).
static int synth_proc_open(const char *path) {
  if (!path) return -1;
  if (strncmp(path, "/proc/", 6) && strncmp(path, "/sys/", 5)) return -1;
  static char buf[16384];
  int len;
  if (!strcmp(path, "/proc/self/maps") || !strcmp(path, "/proc/self/smaps")) {
    len = so_dump_maps(buf, sizeof buf);
  } else {
    const char *s = synthetic_proc(path);
    if (!s) return -1;                                   // not /proc or /sys
    len = (int)strlen(s);
    if (len > (int)sizeof buf) len = (int)sizeof buf;
    memcpy(buf, s, (size_t)len);
  }
  char safe[160]; size_t j = 0;
  for (const char *p = path; *p && j < sizeof safe - 1; p++) safe[j++] = (*p == '/') ? '_' : *p;
  safe[j] = '\0';
  char tf[256];
  snprintf(tf, sizeof tf, "%s/.synth%s", game_root(), safe);
  int wfd = open(tf, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (wfd >= 0) { if (write(wfd, buf, (size_t)len) < 0) { /* best effort */ } close(wfd); }
  return open(tf, O_RDONLY);
}

/* Unity probes filesystem case-sensitivity on every boot: it creates
 * CASESENSITIVETEST<guid> (O_CREAT|O_EXCL) in the data root, re-opens it under
 * a different case, and never cleans up -- a fresh GUID name each launch, so
 * junk accumulates on the SD card. Redirect every such name (any case, any
 * guid) onto ONE fixed hidden scratch file. Different-case probes then hit the
 * same file, which is precisely the case-INSENSITIVE answer FAT gives anyway,
 * and main.c sweeps the scratch (plus any strays from older builds) at boot. */
static const char *casetest_redirect(const char *path) {
  const char *b = strrchr(path, '/');
  b = b ? b + 1 : path;
  if (strncasecmp(b, "CASESENSITIVETEST", 17) == 0) {
    /* Built once into static storage: the game root is only known at runtime
     * now, so this can no longer be a string literal. */
    static char casetest[288];
    if (!casetest[0]) snprintf(casetest, sizeof casetest, "%s/.casetest", game_root());
    return casetest;
  }
  return path;
}

/* Redirect game-root-relative absolute paths onto the real game folder.
 *
 * Android-built code may open data as "/assets/..." -- absolute from the
 * filesystem ROOT, because on Android the StreamingAssets base it concatenates
 * resolves to the APK's assets/ directory. There is no such root here.
 *
 * The game's data really is at <gameroot>/assets/..., so map a leading
 * "/assets/" (and the engine's own "/bin/Data/") onto it. Only used when the
 * literal path does not exist, so a real absolute path is never shadowed.
 *
 * Returns buf on rewrite, or the original pointer when nothing applies. */
static const char *legacy_relative_redirect(const char *path, char *buf, size_t sz) {
  if (!path) return path;

  /* «jar:file://<apk>!/assets/...» -- так на Android выглядит
   * Application.streamingAssetsPath. Код игры собран под Windows (Addressables
   * читает catalog.json и бандлы через System.IO), поэтому такие пути доходят
   * сюда как обычные имена файлов. APK у нас -- папка игры: берём часть после
   * «!/» и кладём её под корень. */
  /* Ищем не только в начале: Path.GetFullPath считает «jar:file:...» путём
   * относительным и приклеивает к текущей папке. */
  const char *jar = strstr(path, "jar:file:");
  if (jar) {
    const char *bang = strstr(jar, "!/");
    if (bang) {
      snprintf(buf, sz, "%s/%s", game_root(), bang + 2);
      static int jlogged = 0;
      if (jlogged < 24) { jlogged++; debugPrintf("[io] jar %s -> %s\n", path, buf); }
      return buf;
    }
  }
  /* «<корень>/base.apk/...» -- путь внутри «APK» (game_apk_path): так движок
   * строит Application.dataPath, папку данных и streamingAssetsPath. Файла
   * base.apk нет, содержимое APK лежит прямо в папке игры. */
  const char *apk = strstr(path, "/base.apk/");
  if (apk) {
    snprintf(buf, sz, "%s/%s", game_root(), apk + 10);
    static int alogged = 0, aalogged = 0;
    /* бандлы и каталог Addressables (aa/) -- отдельный счётчик: первые 24
     * строки съедает копирование Managed при первом запуске */
    if (strstr(apk, "/aa/") ? aalogged++ < 300 : alogged++ < 24)
      debugPrintf("[io] apk %s -> %s\n", path, buf);
    return buf;
  }
  if (path[0] != '/') return path;

  static const char *const kPrefixes[] = { "/assets/", "/bin/Data/", "/loc/" };
  for (unsigned i = 0; i < sizeof kPrefixes / sizeof kPrefixes[0]; i++) {
    const size_t n = strlen(kPrefixes[i]);
    if (strncmp(path, kPrefixes[i], n) != 0) continue;

    /* "/bin/Data/..." and "/loc/..." are below assets/; "/assets/..." is not. */
    if (kPrefixes[i][1] == 'a')
      game_path(buf, sz, path + 1);
    else {
      char relative[512];snprintf(relative,sizeof relative,"assets%s",path);
      game_path(buf, sz, relative);
    }

    // Asset bundles use their canonical game path. Let open_hot/stat_uncached
    // try the mounted RomFS first, then the loose SD file. Doing an SD stat
    // here walks the 5080-entry FAT directory even on every cache hit.
    if(!strncmp(path,"/assets/aa/Android/",19)){
      const char *leaf=path+19;
      if(strlen(leaf)==39 && strspn(leaf,"0123456789abcdef")==32 &&
         !strcmp(leaf+32,".bundle"))return buf;
    }
    struct stat st;
    if (stat(buf, &st) == 0) {
      static int logged = 0;
      if (logged < 24) { logged++; debugPrintf("[io] redirect %s -> %s\n", path, buf); }
      return buf;
    }
    return path;                      /* no such file either way; let it fail honestly */
  }
  return path;
}

static const char *root_relative_redirect(const char *path, char *buf, size_t sz) {
  if(path){
    const char *rel=!strncmp(path,"sdmc:",5)?path+5:path;
    const char *old="/switch/ldoe/FileTokenStorage";
    size_t n=strlen(old);
    if(!strncmp(rel,old,n)&&(rel[n]=='/'||!rel[n])){
      snprintf(buf,sz,"sdmc:/switch/ldoe/local-v1/FileTokenStorage%s",rel+n);
      return buf;
    }
  }
  char legacy[512];
  const char *old=legacy_relative_redirect(path,legacy,sizeof legacy);
  const char *mapped=game_content_redirect(old,buf,sz);
  if (mapped!=old) return mapped;
  if (old==legacy) { snprintf(buf,sz,"%s",legacy);return buf; }
  return path;
}
/* The virtual package name stays under the game root for managed paths.
 * Only reads of the exact archive path may reach the user's original APK. */
static const char *apk_read_path(const char *path) {
  if (path && (!strcmp(path,game_apk_path()) ||
      (!strncmp(path,"sdmc:",5) && !strcmp(path+5,game_apk_path()))))
    return "sdmc:/LDOE/.apk";
  return path;
}
/* External wrapper so other translation units (imports.c's access()) can use the
 * same redirect without duplicating the rules. */
const char *nx_root_relative(const char *path, char *buf, unsigned long sz) {
  return root_relative_redirect(apk_read_path(path), buf, (size_t)sz);
}

static int hot_ready;
void nx_mount_hot(void){
  const char *rom="sdmc:/switch/ldoe/ldoe-1552-hot.romfs";
  struct stat st;
  const char *full="sdmc:/switch/ldoe/ldoe-1552-all.romfs";
  if(!stat(full,&st)&&st.st_size==1020019404)rom=full;
  else if(stat(rom,&st)||st.st_size!=288763920)return;
  debugPrintf("[cache] image=%lld\n",(long long)st.st_size);
  Result rc=romfsMountFromFsdev(rom,0,"ldcache");
  hot_ready=R_SUCCEEDED(rc);
  debugPrintf("[cache] mount=%x\n",rc);
}
static int cache_path(const char *path,char *p,size_t cap){
  static const char prefix[]="sdmc:/switch/ldoe/assets/aa/Android/";
  if(!hot_ready || !path)return -1;
  if(!strncmp(path,prefix+5,sizeof(prefix)-6))path+=sizeof(prefix)-6;
  else if(!strncmp(path,prefix,sizeof(prefix)-1))path+=sizeof(prefix)-1;
  else return -1;
  size_t len=strlen(path);
  if(len<8 || len+10>cap || strcmp(path+len-7,".bundle") ||
     strpbrk(path,"/:\\") || strstr(path,".."))return -1;
  snprintf(p,cap,"ldcache:/%s",path);
  return 0;
}
int nx_asset_access(const char *path,int mode){
  struct stat st;
  char hot[512];
  if(!(mode & (W_OK|X_OK)) && !cache_path(path,hot,sizeof hot) && !stat(hot,&st)){
    static unsigned matched;
    unsigned count=__atomic_add_fetch(&matched,1,__ATOMIC_RELAXED);
    if(count==1 || count%256==0)debugPrintf("[cache] access hits=%u\n",count);
    return 0;
  }
  return stat(path,&st);
}
static int open_hot(const char *path){
  char p[512];if(cache_path(path,p,sizeof p))return -1;
  int fd=open(p,O_RDONLY);
  static unsigned hits;
  if(fd>=0 && !(__atomic_fetch_add(&hits,1,__ATOMIC_RELAXED)%256))
    debugPrintf("[cache] RomFS opens=%u\n",hits);
  return fd;
}
int open_fake(const char *path, int flags, ...) {
  if (!(flags & (3|LINUX_O_CREAT|LINUX_O_TRUNC))) path = apk_read_path(path);
  path = casetest_redirect(path);
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  int mode = 0666;
  if (flags & LINUX_O_CREAT) { va_list va; va_start(va, flags); mode = va_arg(va, int); va_end(va); }
  const int cvt = convert_open_flags(flags);
  const int writing = (flags & 3) != 0 || (flags & LINUX_O_CREAT);
  if (writing) nx_stat_cache_invalidate();   /* кэш stat */
  if (!writing) {
    // /dev/urandom + /dev/random: Switch has no /dev node, but Mono/.NET (RNG
    // seeds, Guid.NewGuid, hashtable randomization) and asset crypto open these.
    // A failing open (-1) leaves those paths without entropy and can stall the
    // scene/asset load. Materialize a buffer of real CSPRNG bytes (libnx
    // randomGet) into a file and hand back a real fd so read() just works.
    if (!strcmp(path, "/dev/urandom") || !strcmp(path, "/dev/random")) {
      static char rbuf[65536];
      randomGet(rbuf, sizeof rbuf);
      char tf[256];
      snprintf(tf, sizeof tf, "%s/.synth_dev_random", game_root());
      int wfd = open(tf, O_WRONLY | O_CREAT | O_TRUNC, 0644);
      if (wfd >= 0) { if (write(wfd, rbuf, sizeof rbuf) < 0) { /* best effort */ } close(wfd); }
      int rfd = open(tf, O_RDONLY);
      debugPrintf("[io] open(%s,0x%x) -> %d [urandom]\n", path, flags, rfd);
      return rfd;
    }
    // synthetic /proc, /sys (incl. self/maps)
    int sfd = synth_proc_open(path);
    if (sfd >= 0) { debugPrintf("[io] open(%s,0x%x) -> %d [synthetic]\n", path, flags, sfd); return sfd; }
  }
  int fd = writing?-1:open_hot(path);
  int cached=fd>=0;
  if(fd<0)fd=open(path,cvt,mode);
  if (fd < 0 && writing) {
    // save files: the target subdir may not exist yet -- create it and retry
    mkdir_parents(path);
    fd = open(path, cvt, mode);
  }
  char alt[320];
  const char *used = path;
  if (fd < 0 && (flags & 3) == 0 && !(flags & LINUX_O_CREAT)) {
    if (basename_fallback(path, alt, sizeof(alt))) {
      fd = open(alt, cvt, mode);
      used = alt;
    }
  }
  if (fd >= 0) {
    fd_ino_set(fd, used);
    if(fd<FD_LOCK_MAX && flags==0x241 && strstr(used,"/local-v1/LangSource_I2Languages") &&
       !strcmp(used+strlen(used)-4,".loc")){
      mutexLock(&g_fd_lock[fd]);
      loc_out[fd].buf=memalign(4096,LOC_BLOCK);
      mutexUnlock(&g_fd_lock[fd]);
    }
    if(!writing && fd<FD_LOCK_MAX && (cached || strstr(used,".refs.") || strstr(used,"/assets/bin/Data/") || strstr(used,".bytes"))){
      windows[fd].p=memalign(4096,NX_READ_WINDOW);
      windows[fd].len=0;
      if(cached)seed_window(windows+fd,strrchr(path,'/')+1);
    }
    if(cached)return fd;
    struct stat _st;
    if (fstat(fd, &_st) == 0)
      debugPrintf("[io] open(%s,0x%x) -> %d size=%lld\n", path, flags, fd, (long long)_st.st_size);
    else
      debugPrintf("[io] open(%s,0x%x) -> %d size=?\n", path, flags, fd);
    /* The base watched data.unity3d, which this game does not ship. Watch the
     * files it DOES load its scene data from, so TRACE_BUNDLE_IO stays useful. */
    if (strstr(path, "data.unity3d") || strstr(path, "sharedassets0.assets") ||
        strstr(path, "globalgamemanagers.assets") ||
        /* localisation zips: Res.loadLanguage opens one and then fails, and we
         * currently cannot see whether it ever READS it. Watching these makes
         * the difference between "open succeeded but nothing was read" and
         * "read fine, the parse failed" visible in one line. */
        strstr(path, "/loc/")) {
      g_watch_fd = fd;
      debugPrintf("[io] >>> watching fd=%d (%s)\n", fd, path);
    }
  } else {
    debugPrintf("[io] open(%s,0x%x) -> %d\n", path, flags, fd);
  }
  return fd;
}
int openat_fake(int dirfd, const char *path, int flags, ...) {
  (void)dirfd;
  int mode = 0666;
  if (flags & LINUX_O_CREAT) { va_list va; va_start(va, flags); mode = va_arg(va, int); va_end(va); }
  // Delegate to open_fake so /dev/urandom, synthetic /proc + /sys, save-dir
  // creation and basename fallback all apply (some libc paths route open->openat).
  return open_fake(path, flags, mode);
}
int unlinkat_fake(int dirfd, const char *path, int flags) {
  (void)dirfd;
  nx_stat_cache_invalidate();
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  return (flags & 0x200 /* AT_REMOVEDIR */) ? rmdir(path) : unlink(path);
}

// ---------------------------------------------------------------------------
// struct stat conversion (bionic aarch64 layout)
// ---------------------------------------------------------------------------

struct bionic_timespec { int64_t tv_sec; int64_t tv_nsec; };
struct bionic_stat {
  uint64_t st_dev; uint64_t st_ino; uint32_t st_mode; uint32_t st_nlink;
  uint32_t st_uid; uint32_t st_gid; uint64_t st_rdev; uint64_t __pad1;
  int64_t st_size; int32_t st_blksize; int32_t __pad2; int64_t st_blocks;
  struct bionic_timespec st_atim; struct bionic_timespec st_mtim; struct bionic_timespec st_ctim;
  uint32_t __unused4; uint32_t __unused5;
};

/* Номер inode. fsdev Свитча отдаёт st_ino = 0 (и одинаковый st_dev) для всех
 * файлов, а il2cpp проверяет совместный доступ (FileShare) по паре dev+inode.
 * Для него любые два открытых файла -- один файл, отсюда
 * «IOException: Sharing violation» на Preferences/LocalPrefs.json и игра,
 * застрявшая на загрузке настроек. Синтезируем inode из пути (FNV-1a), для fd
 * запоминаем его в open() -- тот же путь даёт тот же номер в stat() и fstat(). */
#define FD_INO_MAX 1024
static uint64_t g_fd_ino[FD_INO_MAX];

static uint64_t path_ino(const char *p) {
  const char *c = strchr(p, ':');
  if (c && c[1] == '/') p = c + 1;           /* «sdmc:/x» и «/x» -- один файл */
  uint64_t h = 1469598103934665603ull;
  for (; *p; p++) {
    if (p[0] == '/' && p[1] == '/') continue; /* «a//b» == «a/b» */
    h = (h ^ (uint8_t)*p) * 1099511628211ull;
  }
  return h ? h : 1;
}

static void fd_ino_set(int fd, const char *path) {
  if (fd >= 0 && fd < FD_INO_MAX) g_fd_ino[fd] = path ? path_ino(path) : 0;
}

void nx_fd_ino_dup(int from, int to) {
  if (from >= 0 && from < FD_INO_MAX && to >= 0 && to < FD_INO_MAX && from != to)
    g_fd_ino[to] = g_fd_ino[from];
}

static void convert_stat(const struct stat *in, struct bionic_stat *out) {
  memset(out, 0, sizeof(*out));
  out->st_dev = in->st_dev; out->st_ino = in->st_ino; out->st_mode = in->st_mode;
  out->st_nlink = in->st_nlink; out->st_uid = in->st_uid; out->st_gid = in->st_gid;
  out->st_rdev = in->st_rdev; out->st_size = in->st_size; out->st_blksize = in->st_blksize;
  out->st_blocks = in->st_blocks;
  out->st_atim.tv_sec = in->st_atime; out->st_mtim.tv_sec = in->st_mtime; out->st_ctim.tv_sec = in->st_ctime;
}

/* Кэш stat. В бою ~3-4% главного потока -- stat из кода игры
 * (File.Exists/Directory.Exists -> SystemNative_Stat2 -> stat -> fsdev). Код с
 * ПК не кэширует: GameBuildSettings.GetInstance проверяет отсутствующий
 * StreamingAssets/GameBuildSettings.json при каждом вызове, а
 * GameProgressSaver.ReadFile при каждом чтении прогресса заново проверяет
 * папки сохранений. На ПК это файловый кэш ОС, у нас каждый stat -- IPC к
 * файловому сервису. Кэшируем и успехи, и «нет такого файла». Все файловые
 * операции игры идут через наши шимы, поэтому любая запись (open на запись,
 * write, fclose, mkdir, unlink, rmdir, remove, rename) сбрасывает кэш целиком
 * (поколение++), а запись живёт не дольше 2 с. */
#define STAT_CACHE_SLOTS  256
#define STAT_CACHE_TTL_NS 2000000000ULL
typedef struct {
  uint32_t gen;
  int r, err;
  uint64_t tick;
  char path[232];
  struct bionic_stat st;
} StatCacheEntry;
static StatCacheEntry g_stat_cache[STAT_CACHE_SLOTS];
static volatile uint32_t g_stat_gen = 1;
static Mutex g_stat_lock;
static volatile uint32_t g_stat_hits, g_stat_misses;

void nx_stat_cache_invalidate(void) { __atomic_add_fetch(&g_stat_gen, 1, __ATOMIC_RELAXED); }
void nx_stat_cache_report(void) {
  const uint32_t h = g_stat_hits, m = g_stat_misses;
  debugPrintf("[stat-cache] попаданий %u, промахов %u (%.0f%%)\n", h, m, h + m ? 100.0 * h / (h + m) : 0.0);
}

static uint32_t stat_cache_slot(const char *path) {
  uint32_t h = 2166136261u;
  for (const unsigned char *p = (const unsigned char *)path; *p; p++) h = (h ^ *p) * 16777619u;
  return h & (STAT_CACHE_SLOTS - 1);
}

static int stat_uncached(const char *path, struct bionic_stat *st);

int stat_fake(const char *path, struct bionic_stat *st) {
  path = apk_read_path(path);
  if (!path || strlen(path) >= sizeof g_stat_cache[0].path) return stat_uncached(path, st);
  const uint32_t slot = stat_cache_slot(path);
  const uint64_t now = armGetSystemTick();
  const uint32_t gen = __atomic_load_n(&g_stat_gen, __ATOMIC_RELAXED);
  mutexLock(&g_stat_lock);
  StatCacheEntry *e = &g_stat_cache[slot];
  if (e->gen == gen && !strcmp(e->path, path) && armTicksToNs(now - e->tick) < STAT_CACHE_TTL_NS) {
    const int r = e->r, err = e->err;
    if (r == 0) *st = e->st;
    mutexUnlock(&g_stat_lock);
    g_stat_hits++;
    if (r != 0) errno = err;
    return r;
  }
  mutexUnlock(&g_stat_lock);
  g_stat_misses++;
  struct bionic_stat tmp;
  const int r = stat_uncached(path, &tmp);
  const int err = errno;
  if (r == 0) *st = tmp;
  mutexLock(&g_stat_lock);
  e->gen = gen;                    /* поколение до запроса: запись посреди stat -- и это устарело */
  e->r = r;
  e->err = err;
  e->tick = now;
  strcpy(e->path, path);
  if (r == 0) e->st = tmp;
  mutexUnlock(&g_stat_lock);
  errno = err;
  return r;
}

static int stat_uncached(const char *path, struct bionic_stat *st) {
  path = casetest_redirect(path);
  /* Same root-relative redirect as open_fake/fopen_fake. This one matters just
   * as much: the managed file layer stats a path BEFORE reading it (File.Exists,
   * FileStream length). Redirecting only open() meant the read could succeed
   * while the preceding stat still reported "missing", so the caller took its
   * not-found path and nulled out -- which is what kept Res.loadLanguage failing
   * even after the open started working. */
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  struct stat real;
  char hot[512];
  int r=cache_path(path,hot,sizeof hot)?-1:stat(hot,&real);
  if(r)r=stat(path,&real);
  char alt[320];
  if (r != 0 && basename_fallback(path, alt, sizeof(alt))) {
    r = stat(alt, &real);
    if (r == 0) path = alt;
  }
  if (r == 0) {
    convert_stat(&real, st);
    if (!st->st_ino) st->st_ino = path_ino(path);
  }
  return r;
}
int fstat_fake(int fd, struct bionic_stat *st) {
  nx_fd_lock(fd);
  struct stat real; const int r = fstat(fd, &real);
  if (r == 0) {
    convert_stat(&real, st);
    if (!st->st_ino && fd >= 0 && fd < FD_INO_MAX && g_fd_ino[fd]) st->st_ino = g_fd_ino[fd];
  }
  nx_fd_unlock(fd);
  return r;
}
int lstat_fake(const char *path, struct bionic_stat *st) { return stat_fake(path, st); }

// ---------------------------------------------------------------------------
// dirent conversion (bionic dirent64 layout)
// ---------------------------------------------------------------------------

struct bionic_dirent {
  uint64_t d_ino; int64_t d_off; uint16_t d_reclen; uint8_t d_type; char d_name[256];
};

void *readdir_fake(void *dirp) {
  static struct bionic_dirent out; // not thread-safe (matches bionic readdir)
  struct dirent *e = readdir((DIR *)dirp);
  if (!e) return NULL;
  memset(&out, 0, sizeof(out));
  out.d_ino = e->d_ino;
  out.d_reclen = sizeof(out);
  out.d_type = e->d_type;
  snprintf(out.d_name, sizeof(out.d_name), "%s", e->d_name);
  return &out;
}

/* Остальные функции с путями -- через то же перенаправление, что open/stat.
 * opendir важнее всех: il2cpp копирует <папка данных>/Managed (метаданные) в
 * il2cpp/ обходом каталога, и без перенаправления «base.apk/...» не копировалось
 * ничего -- il2cpp не находил global-metadata.dat и программа закрывалась. */
void *opendir_fake(const char *path) {
  if(!path||!*path){errno=ENOENT;return NULL;}
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  DIR *d = opendir(path);
  debugPrintf("[io] opendir(%s) -> %s\n", path, d ? "ok" : "fail");
  return d;
}
int unlink_fake(const char *path) {
  char rrbuf[512];
  nx_stat_cache_invalidate();
  return unlink(root_relative_redirect(path, rrbuf, sizeof rrbuf));
}
int rmdir_fake(const char *path) {
  char rrbuf[512];
  nx_stat_cache_invalidate();
  return rmdir(root_relative_redirect(path, rrbuf, sizeof rrbuf));
}
int remove_fake(const char *path) {
  char rrbuf[512];
  nx_stat_cache_invalidate();
  return remove(root_relative_redirect(path, rrbuf, sizeof rrbuf));
}
#include "nx_save_replace.h"
/* Recovery is limited to a verified previous snapshot from this loader.
 * A pending .tmp alone is never a source for recovery. */
static void recover_dir(const char *dir){
  DIR *d=opendir(dir);if(!d)return;
  struct dirent *entry;
  while((entry=readdir(d))){
    size_t n=strlen(entry->d_name);
    if(n<=7||n>64||strcmp(entry->d_name+n-7,".nxprev"))continue;
    char path[160],prev[180];
    snprintf(path,sizeof path,"%s/%.*s",dir,(int)n-7,entry->d_name);
    if(!snapshot_path(path))continue;
    snprintf(prev,sizeof prev,"%s.nxprev",path);
    struct stat st;
    if(stat(path,&st)&&errno==ENOENT&&!stat(prev,&st)&&S_ISREG(st.st_mode)&&st.st_size)
      debugPrintf("[save] recover result=%d\n",rename(prev,path));
  }
  closedir(d);
}
void nx_restore_interrupted_snapshot(void){
  recover_dir("sdmc:/switch/ldoe/local-v1");
  recover_dir("sdmc:/switch/ldoe/local-v1/FileTokenStorage");
}
static Mutex snapshot_lock;
int rename_fake(const char *from, const char *to) {
  char a[512], b[512];
  nx_stat_cache_invalidate();
  const char *src=root_relative_redirect(from,a,sizeof a);
  const char *dst=root_relative_redirect(to,b,sizeof b);
  if(!snapshot_pair(src,dst)){
    int rc=rename(src,dst),e=errno;
    if(strstr(src,"/local-v1/"))debugPrintf("[save-op] other rename rc=%d err=%d\n",rc,rc?e:0);
    errno=e;return rc;
  }
  mutexLock(&snapshot_lock);
  int r=rename(src,dst);
  int initial=r?errno:0;
  if(r&&initial==EEXIST)r=snapshot_replace(src,dst);
  int err=r?errno:0;
  nx_stat_cache_invalidate();
  mutexUnlock(&snapshot_lock);
  debugPrintf("[save] %s rename initial=%d final=%d\n",strstr(dst,"FileTokenStorage")?"session":strstr(dst,".sdat")?"snapshot":"state",initial,err);
  if(r)errno=err;
  return r;
}

// ---------------------------------------------------------------------------
// locale: ignore the locale argument and use the C-locale versions
// ---------------------------------------------------------------------------

void *newlocale_fake(int mask, const char *locale, void *base) { (void)mask; (void)locale; (void)base; return (void *)1; }
void freelocale_fake(void *loc) { (void)loc; }
void *uselocale_fake(void *loc) { (void)loc; return (void *)1; }

#define WRAP_ISW_L(fn) int fn##_l_fake(int wc, void *loc) { (void)loc; return fn(wc); }
WRAP_ISW_L(iswalpha) WRAP_ISW_L(iswblank) WRAP_ISW_L(iswcntrl) WRAP_ISW_L(iswdigit)
WRAP_ISW_L(iswlower) WRAP_ISW_L(iswprint) WRAP_ISW_L(iswpunct) WRAP_ISW_L(iswspace)
WRAP_ISW_L(iswupper) WRAP_ISW_L(iswxdigit) WRAP_ISW_L(towlower) WRAP_ISW_L(towupper)

int strcoll_l_fake(const char *a, const char *b, void *loc) { (void)loc; return strcoll(a, b); }
size_t strxfrm_l_fake(char *dst, const char *src, size_t n, void *loc) { (void)loc; return strxfrm(dst, src, n); }
size_t strftime_l_fake(char *s, size_t max, const char *fmt, const void *tm, void *loc) { (void)loc; return strftime(s, max, fmt, (const struct tm *)tm); }
long double strtold_l_fake(const char *s, char **end, void *loc) { (void)loc; return strtold(s, end); }
long long strtoll_l_fake(const char *s, char **end, int base, void *loc) { (void)loc; return strtoll(s, end, base); }
unsigned long long strtoull_l_fake(const char *s, char **end, int base, void *loc) { (void)loc; return strtoull(s, end, base); }
int wcscoll_l_fake(const wchar_t *a, const wchar_t *b, void *loc) { (void)loc; return wcscoll(a, b); }
size_t wcsxfrm_l_fake(wchar_t *dst, const wchar_t *src, size_t n, void *loc) { (void)loc; return wcsxfrm(dst, src, n); }

size_t mbsnrtowcs_fake(wchar_t *dst, const char **src, size_t nms, size_t len, void *ps) {
  (void)ps;
  size_t i = 0; const char *s = *src;
  while (i < nms && s[i] && (!dst || i < len)) { if (dst) dst[i] = (unsigned char)s[i]; i++; }
  if (dst && i < len) { dst[i] = 0; *src = NULL; }
  return i;
}
size_t wcsnrtombs_fake(char *dst, const wchar_t **src, size_t nwc, size_t len, void *ps) {
  (void)ps;
  size_t i = 0; const wchar_t *s = *src;
  while (i < nwc && s[i] && (!dst || i < len)) { if (dst) dst[i] = (char)s[i]; i++; }
  if (dst && i < len) { dst[i] = 0; *src = NULL; }
  return i;
}

// ---------------------------------------------------------------------------
// memory
// ---------------------------------------------------------------------------

int posix_memalign_fake(void **out, size_t align, size_t size) {
  void *p = nx_memalign_diag(align, size);
  if (!p) return ENOMEM;
  *out = p;
  return 0;
}

// --- anonymous mmap arena (page-granular; supports sub-range munmap) ----------
//
// Switch has no mmap. Unity reserves big *256MB-aligned* pools by over-mmapping a
// larger region then munmapping the unaligned head/tail to keep an aligned middle.
// A plain malloc/free-per-mmap frees the WHOLE block when the head is trimmed (the
// trim's addr == the registered base) and the kept aligned middle is then reused
// out from under the engine -> the TLSF allocator's free block reads back zeroed
// (next_free == NULL) and faults. So we manage a dedicated arena (carved 256MB-
// aligned in __libnx_initheap) with a per-page used-bitmap: mmap = find a free run
// of pages and mark them; munmap = clear exactly the pages of the sub-range. Big
// requests are handed back 256MB-aligned so Unity only ever trims the tail.
// File-backed maps (Unity streams BGM/SE this way) are served from the same arena.
// ------------------------------------------------------------------------------
extern void  *g_mmap_arena_base;   // set by __libnx_initheap (main.c)
extern size_t g_mmap_arena_size;
extern int    g_overcommit;        // 1 = alias-region on-demand commit
extern u64    g_alias_base, g_alias_size;

#define BIONIC_MAP_ANONYMOUS 0x20
#define MMAP_PAGE       0x1000u
#define MMAP_BIG_ALIGN  MMAP_ARENA_ALIGN
#define MMAP_BIG_THRESH ((size_t)64 * 1024 * 1024)
#define BIONIC_PROT_NONE 0x0
#define BIONIC_PROT_WRITE 0x2
#define BIONIC_MADV_DONTNEED 4

static uint8_t *mmap_arena;    // 256MB-aligned usable base (published last)
static size_t   mmap_usable;   // usable bytes
static size_t   mmap_pages;    // usable / page
static uint8_t *mmap_used;     // 1 byte/page bitmap: reserved (address space)
static uint8_t *mmap_committed;// 1 byte/page bitmap: physically committed (overcommit only)
static size_t   g_committed_pages;   // running count of committed pages
static size_t   g_commit_peak;       // high-water mark (pages)
static Mutex    g_mmap_lock;   // zero-init == valid unlocked libnx mutex

// --- overcommit commit/decommit (caller holds g_mmap_lock) -------------------
// svcMapPhysicalMemory zero-fills and draws from the freed physical limit; it
// FAILS on already-mapped pages, so we only ever commit pages we track as
// uncommitted, in contiguous runs. Propagate failures rather than promising RW
// memory and letting the engine fault when it touches an unbacked page.
static int arena_commit_locked(size_t first, size_t cnt) {
  size_t i = 0;
  while (i < cnt) {
    if (mmap_committed[first + i]) { i++; continue; }
    size_t run = 0;
    while (i + run < cnt && !mmap_committed[first + i + run]) run++;
    u64 a = (u64)(uintptr_t)(mmap_arena + (first + i) * MMAP_PAGE);
    Result rc = svcMapPhysicalMemory((void *)a, (u64)run * MMAP_PAGE);
    if (R_SUCCEEDED(rc)) {
      for (size_t k = 0; k < run; k++) mmap_committed[first + i + k] = 1;
      g_committed_pages += run;
      if (g_committed_pages > g_commit_peak) {
        size_t prev = g_commit_peak;
        g_commit_peak = g_committed_pages;
        if ((g_commit_peak >> 16) != (prev >> 16))   // new 256MB high-water mark
          debugPrintf("[mmap] committed peak %u MB (live %u MB)\n",
                      (unsigned)((g_commit_peak * MMAP_PAGE) >> 20),
                      (unsigned)((g_committed_pages * MMAP_PAGE) >> 20));
      }
    } else {
      debugPrintf("[mmap] COMMIT FAIL %u KB @ 0x%lx rc=0x%x (committed %u MB peak %u MB)\n",
                  (unsigned)((run * MMAP_PAGE) >> 10), (unsigned long)a, rc,
                  (unsigned)((g_committed_pages * MMAP_PAGE) >> 20),
                  (unsigned)((g_commit_peak * MMAP_PAGE) >> 20));
      return 0;
    }
    i += run ? run : 1;
  }
  return 1;
}

static void arena_decommit_locked(size_t first, size_t cnt) {
  size_t i = 0;
  while (i < cnt) {
    if (!mmap_committed[first + i]) { i++; continue; }
    size_t run = 0;
    while (i + run < cnt && mmap_committed[first + i + run]) run++;
    u64 a = (u64)(uintptr_t)(mmap_arena + (first + i) * MMAP_PAGE);
    if (R_SUCCEEDED(svcUnmapPhysicalMemory((void *)a, (u64)run * MMAP_PAGE))) {
      for (size_t k = 0; k < run; k++) mmap_committed[first + i + k] = 0;
      g_committed_pages -= run;
    }
    i += run ? run : 1;
  }
}

// translate [addr,addr+len) to a clamped page range within the arena; returns 0 if
// outside the arena (e.g. a newlib-fallback pointer), else 1 with *first/*cnt set.
static int arena_page_range(void *addr, size_t len, size_t *first, size_t *cnt) {
  if (!mmap_arena || (uint8_t *)addr < mmap_arena) return 0;
  size_t off = (uint8_t *)addr - mmap_arena;
  if (off >= mmap_usable) return 0;
  size_t f = off / MMAP_PAGE;
  size_t c = (len + MMAP_PAGE - 1) / MMAP_PAGE;
  if (f + c > mmap_pages) c = mmap_pages - f;
  *first = f; *cnt = c;
  return 1;
}

// commit [addr,len) on demand (mprotect RW / anon mmap). no-op if not overcommit.
static int arena_commit_range(void *addr, size_t len) {
  if (!g_overcommit) return 1;
  size_t first, cnt;
  mutexLock(&g_mmap_lock);
  int ok = 1; // malloc-backed fallback maps already have physical backing
  if (arena_page_range(addr, len, &first, &cnt)) ok = arena_commit_locked(first, cnt);
  mutexUnlock(&g_mmap_lock);
  return ok;
}

// decommit [addr,len) (mprotect PROT_NONE / munmap). reclaims physical. Safe
// because re-use of a decommitted page goes through mprotect(RW) -> recommit.
static void arena_decommit_range(void *addr, size_t len) {
  if (!g_overcommit) return;
  size_t first, cnt;
  mutexLock(&g_mmap_lock);
  if (arena_page_range(addr, len, &first, &cnt)) arena_decommit_locked(first, cnt);
  mutexUnlock(&g_mmap_lock);
}

// madvise(MADV_DONTNEED): zero the committed pages but KEEP them committed. The
// Switch has no fault handler, so decommitting here would crash if the engine
// re-touches without an intervening mprotect(RW) (allowed on Linux). Zeroing
// preserves the "reads back as zero after DONTNEED" contract safely.
static void arena_dontneed_range(void *addr, size_t len) {
  if (!g_overcommit) return;
  size_t first, cnt;
  mutexLock(&g_mmap_lock);
  if (arena_page_range(addr, len, &first, &cnt)) {
    for (size_t i = 0; i < cnt; ) {
      if (!mmap_committed[first + i]) { i++; continue; }
      size_t run = 0;
      while (i + run < cnt && mmap_committed[first + i + run]) run++;
      memset(mmap_arena + (first + i) * MMAP_PAGE, 0, run * MMAP_PAGE);
      i += run;
    }
  }
  mutexUnlock(&g_mmap_lock);
}

// ===========================================================================
// Stack-region overcommit (OC) arena.
// Boot probe established: svcMapMemory can alias heap pages into the STACK
// region (the alias region is rejected, kernel err 0xdc01), and Unity reserves
// ~2.8GB of PROT_NONE blocks while committing only ~80MB via mprotect(RW) with
// ZERO decommits. So we satisfy the big PROT_NONE reservations from a cheap
// stack-region address window and alias a small bump-allocated heap commit-pool
// in on mprotect(RW). Tried BEFORE the heap-backed arena for big anon PROT_NONE
// maps; anything else (and overflow when the window fills) falls through to the
// heap-backed arena, so if OC setup fails the engine runs exactly as before.
// Because decommits are never observed, the pool is a no-reclaim bump allocator.
// ===========================================================================
static uint8_t *oc_base;        // stack-region window base (256MB-aligned)
static size_t   oc_pages;       // window size in pages (0 => OC disabled)
static uint8_t *oc_used;        // 1/page: address space reserved by an mmap
static uint8_t *oc_committed;   // 1/page: physically backed via svcMapMemory
static uint8_t *oc_pool;        // commit-pool base (heap, page-aligned)
static size_t   oc_pool_pages;  // pool capacity in pages
static size_t   oc_pool_bump;   // next free pool page (bump; no reclaim)
static size_t   oc_live_pages;  // committed pages (diagnostic)

// Called once from main() after the newlib heap exists. window = a reserved
// stack-region range; pool = a heap buffer. Returns 1 if OC is armed.
int oc_arena_init(void *window, size_t window_bytes, void *pool, size_t pool_bytes) {
  if (!window || !pool || !window_bytes || !pool_bytes) return 0;
  size_t wp = window_bytes / MMAP_PAGE;
  uint8_t *u = (uint8_t *)calloc(wp, 1);
  uint8_t *c = (uint8_t *)calloc(wp, 1);
  if (!u || !c) { free(u); free(c); return 0; }
  mutexLock(&g_mmap_lock);
  oc_base = (uint8_t *)window; oc_pages = wp; oc_used = u; oc_committed = c;
  oc_pool = (uint8_t *)pool; oc_pool_pages = pool_bytes / MMAP_PAGE;
  oc_pool_bump = 0; oc_live_pages = 0;
  mutexUnlock(&g_mmap_lock);
  return 1;
}

static int oc_contains(void *addr) {
  return oc_pages && (uint8_t *)addr >= oc_base &&
         (uint8_t *)addr < oc_base + oc_pages * MMAP_PAGE;
}

// Reserve address space in the OC window. Mirrors mmap_arena_alloc_locked's
// 256MB-aligned tail-overflow so Unity's 511MB over-map nets one 256MB slot.
// caller holds g_mmap_lock.
static void *oc_alloc_locked(size_t len, size_t *got) {
  *got = 0;
  if (!oc_pages) return NULL;
  size_t need = (len + MMAP_PAGE - 1) / MMAP_PAGE; if (!need) need = 1;
  const size_t step = MMAP_BIG_ALIGN / MMAP_PAGE;
  size_t kept = need > step ? need - step : need;
  for (size_t i = 0; i + need <= oc_pages; i += step) {        // pass 1: full over-map fits
    size_t run = 0; while (run < need && !oc_used[i + run]) run++;
    if (run == need) {
      for (size_t k = 0; k < need; k++) oc_used[i + k] = 1;
      *got = need * MMAP_PAGE; return oc_base + i * MMAP_PAGE;
    }
  }
  for (size_t i = 0; i < oc_pages; i += step) {                // pass 2: tail slot
    if (i + need <= oc_pages) continue;
    size_t avail = oc_pages - i; if (avail < kept) continue;
    size_t run = 0; while (run < avail && !oc_used[i + run]) run++;
    if (run == avail) {
      for (size_t k = 0; k < avail; k++) oc_used[i + k] = 1;
      *got = avail * MMAP_PAGE; return oc_base + i * MMAP_PAGE;
    }
  }
  return NULL;
}

// Commit [addr,len): alias contiguous bump-pool runs into the reserved OC range
// via svcMapMemory (which remaps the pool source away -- we only access via the
// OC address). Already-committed pages are skipped. caller holds g_mmap_lock.
static void oc_commit_locked(void *addr, size_t len) {
  if ((uint8_t *)addr < oc_base) return;
  size_t first = ((uint8_t *)addr - oc_base) / MMAP_PAGE;
  size_t cnt   = (len + MMAP_PAGE - 1) / MMAP_PAGE;
  if (first >= oc_pages) return;
  if (first + cnt > oc_pages) cnt = oc_pages - first;
  size_t i = 0;
  while (i < cnt) {
    if (oc_committed[first + i]) { i++; continue; }
    size_t run = 0;
    while (i + run < cnt && !oc_committed[first + i + run]) run++;
    if (oc_pool_bump + run > oc_pool_pages) {
      debugPrintf("[oc] *** COMMIT-POOL EXHAUSTED *** raise OC_POOL_BYTES in config.h "
                  "(and lower OVERCOMMIT_HEAP_MB by the same amount). "
                  "need %zu pages, %zu left (live %zu MB)\n",
                  run, oc_pool_pages - oc_pool_bump, (oc_live_pages * MMAP_PAGE) >> 20);
      return;   // can't back; touching it would fault (shouldn't happen at pool size)
    }
    void *dst = oc_base + (first + i) * MMAP_PAGE;
    void *src = oc_pool + oc_pool_bump * MMAP_PAGE;
    Result rc = svcMapMemory(dst, src, (u64)run * MMAP_PAGE);
    if (R_FAILED(rc)) {
      debugPrintf("[oc] svcMapMemory FAIL dst=%p run=%zu rc=0x%x\n", dst, run, rc);
      /* Что мешает: чужие отображения в диапазоне назначения (ожидаем страницы
       * TLS, тип 0x0C) и состояние источника. */
      for (u64 a = (u64)dst, e = a + (u64)run * MMAP_PAGE; a < e; ) {
        MemoryInfo mi; u32 pi;
        if (R_FAILED(svcQueryMemory(&mi, &pi, a)) || mi.addr + mi.size <= a) break;
        if (mi.type != MemType_Unmapped)
          debugPrintf("[oc]   dst занято: %p..%p type=0x%x attr=0x%x perm=0x%x\n",
                      (void *)mi.addr, (void *)(mi.addr + mi.size), mi.type, mi.attr, mi.perm);
        a = mi.addr + mi.size;
      }
      MemoryInfo si; u32 spi;
      if (R_SUCCEEDED(svcQueryMemory(&si, &spi, (u64)src)))
        debugPrintf("[oc]   src %p: блок %p..%p type=0x%x attr=0x%x perm=0x%x\n", src,
                    (void *)si.addr, (void *)(si.addr + si.size), si.type, si.attr, si.perm);
      return;
    }
    memset(dst, 0, run * MMAP_PAGE);   // freshly committed anon must read as zero
    for (size_t k = 0; k < run; k++) oc_committed[first + i + k] = 1;
    oc_pool_bump += run; oc_live_pages += run;
    if (((oc_live_pages * MMAP_PAGE) >> 24) != (((oc_live_pages - run) * MMAP_PAGE) >> 24))
      debugPrintf("[oc] committed %zu MB (pool %zu/%zu MB)\n",
                  (oc_live_pages * MMAP_PAGE) >> 20,
                  (oc_pool_bump * MMAP_PAGE) >> 20, (oc_pool_pages * MMAP_PAGE) >> 20);
    i += run;
  }
}

// munmap of an OC range: reclaim only UNCOMMITTED pages (the tail-overflow slack
// Unity trims after each over-map). Committed pages stay reserved+mapped (a small
// bounded leak) so a later reservation can't collide with a live alias.
static void oc_free_locked(void *addr, size_t len) {
  if ((uint8_t *)addr < oc_base) return;
  size_t first = ((uint8_t *)addr - oc_base) / MMAP_PAGE;
  size_t cnt   = (len + MMAP_PAGE - 1) / MMAP_PAGE;
  if (first >= oc_pages) return;
  if (first + cnt > oc_pages) cnt = oc_pages - first;
  for (size_t i = 0; i < cnt; i++)
    if (!oc_committed[first + i]) oc_used[first + i] = 0;
}

// caller holds g_mmap_lock
static void mmap_arena_init_locked(void) {
  if (mmap_arena) return;
  uint8_t *base; size_t usable;
  if (g_mmap_arena_base) {
    base   = (uint8_t *)g_mmap_arena_base;   // dedicated, already 256MB-aligned
    usable = g_mmap_arena_size;
  } else {
    // fallback (small heap / applet): memalign a modest arena (< 2GB newlib limit)
    const size_t want = (size_t)768 * 1024 * 1024 + MMAP_BIG_ALIGN;
    uint8_t *raw = memalign(MMAP_PAGE, want);
    if (!raw) fatal_error("mmap arena alloc (%u MB) failed", (unsigned)(want >> 20));
    base   = (uint8_t *)(((uintptr_t)raw + (MMAP_BIG_ALIGN - 1)) & ~(MMAP_BIG_ALIGN - 1));
    usable = (size_t)768 * 1024 * 1024;
  }
  size_t pages  = usable / MMAP_PAGE;
  uint8_t *used = (uint8_t *)calloc(pages, 1);
  if (!used) fatal_error("mmap bitmap alloc failed");
  if (g_overcommit) {
    mmap_committed = (uint8_t *)calloc(pages, 1);
    if (!mmap_committed) fatal_error("mmap commit-bitmap alloc failed");
  }
  mmap_usable = usable; mmap_pages = pages; mmap_used = used;
  mmap_arena  = base;   // publish last (alloc/free key off this)
  debugPrintf("[mmap] arena: %u MB %s at %p\n", (unsigned)(usable >> 20),
              g_overcommit ? "virtual (alias, on-demand commit)" : "256MB-aligned heap-backed",
              base);
}

// caller holds g_mmap_lock.
// Returns the mapped base and writes the number of bytes ACTUALLY reserved
// (in-arena) to *got. For big alignment over-maps (Unity reserves block+align,
// then munmaps the unaligned head/tail), the request is much larger than the
// ~256MB block Unity actually keeps. Normally we reserve the whole over-map and
// let the tail-munmap give it back. But for the LAST 256MB slot the full over-map
// runs past the arena end, so a plain "need contiguous pages" search fails even
// though the kept block fits. In that case we reserve only [slot, arena_end) -- the
// kept block lives there; Unity's tail-munmap targets addresses beyond our arena
// and is a harmless no-op. This removes the transient peak so each block costs
// exactly its 256MB slot (floor(arena/256MB) blocks fit, no 2x headroom needed).
static void *mmap_arena_alloc_locked(size_t len, size_t *got) {
  size_t need = (len + MMAP_PAGE - 1) / MMAP_PAGE;
  if (!need) need = 1;
  if (len >= MMAP_BIG_THRESH) {
    const size_t step = MMAP_BIG_ALIGN / MMAP_PAGE;   // 256MB in pages
    size_t kept = need > step ? need - step : need;   // pages Unity actually keeps
    // pass 1: full over-map fits within the arena (normal case for all but the last slot)
    for (size_t i = 0; i + need <= mmap_pages; i += step) {
      size_t run = 0;
      while (run < need && !mmap_used[i + run]) run++;
      if (run == need) {
        for (size_t k = 0; k < need; k++) mmap_used[i + k] = 1;
        *got = need * MMAP_PAGE;
        return mmap_arena + i * MMAP_PAGE;
      }
    }
    // pass 2: tail slot -- the over-map would spill past the arena end, but the kept
    // block fits in [slot, arena_end). Reserve only that; the spill is trimmed away.
    for (size_t i = 0; i < mmap_pages; i += step) {
      if (i + need <= mmap_pages) continue;          // handled by pass 1
      size_t avail = mmap_pages - i;
      if (avail < kept) continue;                    // kept block wouldn't fit
      size_t run = 0;
      while (run < avail && !mmap_used[i + run]) run++;
      if (run == avail) {
        for (size_t k = 0; k < avail; k++) mmap_used[i + k] = 1;
        *got = avail * MMAP_PAGE;                     // only the in-arena portion
        return mmap_arena + i * MMAP_PAGE;
      }
    }
  } else {
    // The page map contains only 0 and 1. Skip long occupied regions
    // with the vectorised libc scan while preserving first-fit order.
    for (size_t i = 0; need <= mmap_pages-i; ) {
      uint8_t *free_page=memchr(mmap_used+i,0,mmap_pages-i);
      if(!free_page)break;
      i=(size_t)(free_page-mmap_used);
      if(need>mmap_pages-i)break;
      uint8_t *occupied=memchr(free_page,1,need);
      if(!occupied){
        memset(free_page,1,need);
        *got=need*MMAP_PAGE;
        return mmap_arena+i*MMAP_PAGE;
      }
      i=(size_t)(occupied-mmap_used)+1;
    }
  }
  *got = 0;
  return NULL;
}

static void mmap_arena_free(void *addr, size_t len) {
  if (!mmap_arena || (uint8_t *)addr < mmap_arena) return;
  size_t off = (uint8_t *)addr - mmap_arena;
  if (off >= mmap_usable) return;
  size_t first = off / MMAP_PAGE;
  size_t cnt   = (len + MMAP_PAGE - 1) / MMAP_PAGE;
  mutexLock(&g_mmap_lock);
  for (size_t k = 0; k < cnt && first + k < mmap_pages; k++)
    mmap_used[first + k] = 0;
  mutexUnlock(&g_mmap_lock);
}

// Heap fallback must support sub-range munmap too. Unity over-maps, trims a
// prefix and suffix, and keeps the middle. Freeing the raw allocation on the
// first prefix trim returned LIVE shader/allocator pages to malloc (run 13:
// 0x878633000 was reused repeatedly while 0x87c000000 was still in use).
// Keep the backing until every page has been unmapped; duplicate trims must
// not decrement the live count twice. Partial trims retain physical backing.
#define MMAP_FALLBACK_MAX 4096
typedef struct {
  void *ptr;
  size_t len, live_pages;
  uint8_t *used;
} FallbackMap;
static FallbackMap g_fb[MMAP_FALLBACK_MAX];
static int   g_fb_n = 0;
static size_t g_fb_bytes = 0;
static Mutex g_fb_lock;

static void *mmap_fallback(size_t length, int flags, int fd, long offset) {
  if (!length || length > SIZE_MAX - (MMAP_PAGE - 1)) return NULL;
  size_t rounded = (length + MMAP_PAGE - 1) & ~(size_t)(MMAP_PAGE - 1);
  size_t pages = rounded / MMAP_PAGE;
  uint8_t *used = malloc(pages);
  if (!used) return NULL;
  void *q = memalign(MMAP_PAGE, rounded);
  if (!q) { free(used); return NULL; }
  memset(used, 1, pages);
  long got = 0;
  if (flags & BIONIC_MAP_ANONYMOUS) {
    memset(q, 0, rounded);
  } else {
    if (fd >= 0) {
      got = nx_pread(fd, q, length, offset);   /* атомарно: бандл читают и другие потоки */
      if (got < 0) got = 0;
    }
    if ((size_t)got < rounded) memset((char *)q + got, 0, rounded - got);
  }
  mutexLock(&g_fb_lock);
  if (g_fb_n == MMAP_FALLBACK_MAX) {
    mutexUnlock(&g_fb_lock);
    free(q); free(used);
    return NULL;
  }
  g_fb[g_fb_n++] = (FallbackMap){ q, rounded, pages, used };
  g_fb_bytes += rounded;
  const size_t total = g_fb_bytes;
  mutexUnlock(&g_fb_lock);
  debugPrintf("[mmap] fallback %u KB -> %p  anon=%d fd=%d off=0x%lx got=%ld (total %u MB)\n",
              (unsigned)(length >> 10), q, !!(flags & BIONIC_MAP_ANONYMOUS), fd, offset, got,
              (unsigned)(total >> 20));
  return q;
}

// Returns 1 if this address belongs to a fallback map, even for partial trims.
static int mmap_fallback_free(void *addr, size_t length) {
  mutexLock(&g_fb_lock);
  for (int i = 0; i < g_fb_n; i++) {
    FallbackMap *m = &g_fb[i];
    uintptr_t a = (uintptr_t)addr, base = (uintptr_t)m->ptr;
    if (a < base || a - base >= m->len) continue;
    size_t first = (a - base) / MMAP_PAGE;
    size_t count = length / MMAP_PAGE + (length % MMAP_PAGE != 0);
    size_t available = m->len / MMAP_PAGE - first;
    if (count > available) count = available;
    for (size_t p = first; p < first + count; p++) {
      if (m->used[p]) { m->used[p] = 0; m->live_pages--; }
    }
    if (!m->live_pages) {
      free(m->ptr);
      free(m->used);
      g_fb_bytes -= m->len;
      *m = g_fb[--g_fb_n];
    }
    mutexUnlock(&g_fb_lock);
    return 1;
  }
  mutexUnlock(&g_fb_lock);
  return 0;
}

void *mmap_fake(void *addr, size_t length, int prot, int flags, int fd, long offset) {
  (void)addr; (void)prot;
  if (length == 0) length = 1;

  // Big anonymous PROT_NONE reservations -> stack-region OC arena: cheap address
  // space now, physical aliased in on the later mprotect(RW). On a full window we
  // fall through to the heap-backed arena below (no behaviour change there).
  if (oc_pages && length >= MMAP_BIG_THRESH &&
      (flags & BIONIC_MAP_ANONYMOUS) && prot == BIONIC_PROT_NONE) {
    size_t ocres = 0;
    mutexLock(&g_mmap_lock);
    void *op = oc_alloc_locked(length, &ocres);
    mutexUnlock(&g_mmap_lock);
    if (op) {
      debugPrintf("[mmap] %u MB (prot=0x0 anon=1) -> %p  [OC reserve %u MB]\n",
                  (unsigned)(length >> 20), op, (unsigned)(ocres >> 20));
      return op;   // reserved-only; committed lazily via mprotect_fake
    }
    debugPrintf("[mmap] OC window full for %u MB -> heap-backed arena\n",
                (unsigned)(length >> 20));
  }

  size_t reserved = 0;
  mutexLock(&g_mmap_lock);
  mmap_arena_init_locked();
  void *p = mmap_arena_alloc_locked(length, &reserved);
  mutexUnlock(&g_mmap_lock);
  if (length >= MMAP_BIG_THRESH)
    debugPrintf("[mmap] %u MB (prot=0x%x anon=%d) -> %p  [reserved %u MB]\n",
                (unsigned)(length >> 20), prot, !!(flags & BIONIC_MAP_ANONYMOUS), p,
                (unsigned)(reserved >> 20));
  /* A file-backed map must be contiguous and fully readable. When the arena can
   * only give a tail-overflow reservation (reserved < length) we'd read just
   * `fill` bytes and leave the tail unfilled -- silently truncating the file in
   * RAM. For global-metadata.dat that nulls out System.Object (Class::Init NULL).
   * Hand any short-reserved file map to newlib, which backs the whole length. */
  if (p && !(flags & BIONIC_MAP_ANONYMOUS) && fd >= 0 && reserved < length) {
    mmap_arena_free(p, length);
    debugPrintf("[mmap] file fd=%d len=%zu: arena tail-overflow (reserved=%zu) -> newlib\n",
                fd, length, reserved);
    p = NULL;
  }
  if (!p) {
    // Arena exhausted (Unity's 9 pools fill it). Route the request to newlib's free
    // heap regardless of size -- il2cpp's resource-extraction maps can exceed 64MB,
    // and rejecting them is what NULL-derefs the engine. Only a genuinely huge map
    // (> newlib free) will fail, and we log that distinctly.
    void *q = mmap_fallback(length, flags, fd, offset);
    if (q) return q;
    /* Loud and unmistakable: this is the point where the game is about to be
     * handed a failure it probably does not check. A caller that ignores
     * MAP_FAILED (or a malloc that fails just after this) dereferences the
     * result and takes a Data Abort at address 0 -- which reads, in a crash
     * report, like a mysterious NULL deref deep in engine code rather than the
     * out-of-memory condition it actually is. Say so here, while we still know. */
    debugPrintf("[mmap] *** OUT OF MEMORY *** arena FULL and newlib fallback FAILED "
                "for %u MB. Raise OC_POOL_BYTES in config.h. A NULL/MAP_FAILED "
                "dereference in the engine is the likely next event.\n",
                (unsigned)(length >> 20));
    errno = ENOMEM; return (void *)-1;
  }

  // Never touch beyond what we actually reserved in-arena (tail over-maps reserve
  // less than the requested length; the spill lives past the arena and is trimmed).
  size_t fill = length < reserved ? length : reserved;

  if (g_overcommit) {
    // PROT_NONE reservation: address space only, no physical -- the whole point.
    // The engine commits the sub-ranges it uses later via mprotect(RW).
    if (prot == BIONIC_PROT_NONE) return p;
    // Otherwise commit now (anon RW, file maps): svcMapPhysicalMemory zero-fills,
    // so anon needs no memset; file maps read their contents over the zeros.
    if (!arena_commit_range(p, fill)) {
      arena_decommit_range(p, fill);
      mmap_arena_free(p, reserved);
      errno = ENOMEM;
      return (void *)-1;
    }
    if (!(flags & BIONIC_MAP_ANONYMOUS) && fd >= 0)
      nx_pread(fd, p, fill, offset);           /* атомарно: бандл читают и другие потоки */
    return p;
  }

  if (flags & BIONIC_MAP_ANONYMOUS) {
    memset(p, 0, fill);   // anonymous memory must read back as zero
  } else {
    // File-backed mapping: pull [offset, offset+fill) into RAM (no real mmap).
    long got = 0;
    if (fd >= 0) {
      got = nx_pread(fd, p, fill, offset);     /* атомарно: бандл читают и другие потоки */
      if (got < 0) got = 0;
    }
    if ((size_t)got < fill) memset((char *)p + got, 0, fill - (size_t)got);
    if (fd >= 0)
      debugPrintf("[mmap] file map fd=%d len=%zu reserved=%zu fill=%zu got=%ld%s\n",
                  fd, length, reserved, fill, got,
                  ((size_t)got < length) ? "  *** TRUNCATED ***" : "");
  }
  return p;
}

int munmap_fake(void *addr, size_t length) {
  if (mmap_fallback_free(addr, length)) return 0; // may only trim part of a map
  if (oc_contains(addr)) {                   // stack-region OC reservation
    mutexLock(&g_mmap_lock);
    oc_free_locked(addr, length);
    mutexUnlock(&g_mmap_lock);
    return 0;
  }
  arena_decommit_range(addr, length);       // reclaim physical (overcommit only)
  mmap_arena_free(addr, length);            // unreserve address space
  return 0;
}

// In overcommit mode mprotect drives commit/decommit: RW/R commits physical at
// the alias address, PROT_NONE decommits it (safe -- reuse re-mprotects to RW).
// In heap-backed mode the arena is always RW so this is a no-op.
int mprotect_fake(void *addr, size_t len, int prot) {
  /* Diagnostic (fires even heap-backed): measure Unity's commit pattern so we can
   * confirm it commits PROT_NONE reservations via mprotect(RW) and size the
   * overcommit commit-pool. Tracks cumulative RW-commit vs PROT_NONE-decommit
   * bytes that fall inside the mmap arena (= Unity's live committed footprint). */
  {
    static size_t rw_b = 0, none_b = 0;
    static unsigned rw_n = 0, none_n = 0, oth_n = 0;
    int in_arena = g_mmap_arena_base &&
                   (uint8_t *)addr >= (uint8_t *)g_mmap_arena_base &&
                   (uint8_t *)addr <  (uint8_t *)g_mmap_arena_base + g_mmap_arena_size;
    if (prot == BIONIC_PROT_NONE)       { none_n++; if (in_arena) none_b += len; }
    else if (prot & BIONIC_PROT_WRITE)  { rw_n++;   if (in_arena) rw_b   += len; }
    else                                  oth_n++;
    if (len >= 4u * 1024 * 1024 || ((rw_n + none_n) & 0x7F) == 0)
      debugPrintf("[mprot] addr=%p len=%zuKB prot=0x%x arena=%d | RW %u/%zuMB NONE %u/%zuMB oth %u  net=%zdMB\n",
                  addr, len >> 10, prot, in_arena, rw_n, rw_b >> 20, none_n, none_b >> 20, oth_n,
                  (ssize_t)(rw_b - none_b) >> 20);
  }
  if (oc_contains(addr)) {
    // OC reservation being committed/decommitted. Unity only ever commits (RW);
    // decommits aren't observed, so PROT_NONE here is left mapped (cheap + safe).
    if (prot != BIONIC_PROT_NONE) {
      mutexLock(&g_mmap_lock);
      oc_commit_locked(addr, len);
      mutexUnlock(&g_mmap_lock);
    }
    return 0;
  }
  if (!g_overcommit) return 0;
  if (prot == BIONIC_PROT_NONE) arena_decommit_range(addr, len);
  else if (!arena_commit_range(addr, len)) { errno = ENOMEM; return -1; }
  return 0;
}
// madvise(MADV_DONTNEED): overcommit zeroes-but-keeps (see arena_dontneed_range);
// heap-backed leaves pages as-is (always RW-backed).
int madvise_fake(void *addr, size_t len, int advice) {
  if (g_overcommit && advice == BIONIC_MADV_DONTNEED) arena_dontneed_range(addr, len);
  return 0;
}

// ---------------------------------------------------------------------------
// filesystem odds and ends
// ---------------------------------------------------------------------------

/* clock_gettime: номера часов у bionic и newlib разные.
 *   bionic: REALTIME 0, MONOTONIC 1, PROCESS/THREAD_CPUTIME 2/3, MONOTONIC_RAW 4,
 *           REALTIME_COARSE 5, MONOTONIC_COARSE 6, BOOTTIME 7, *_ALARM 8/9
 *   newlib: REALTIME_COARSE 0, REALTIME 1, CPUTIME 2/3, MONOTONIC 4
 * Раньше номер уходил в newlib как есть. Таймер Unity
 * (Baselib_Timer_GetTimeSinceStartupInSeconds) берёт CLOCK_BOOTTIME (7), которого
 * у newlib нет: вызов падал, и часы движка стояли на нуле. Time.time = 0,
 * WaitForSeconds не кончается, и ULTRAKILL навсегда застревала в сцене Bootstrap
 * с чёрным экраном. Монотонные часы ведём через CLOCK_MONOTONIC newlib -- на той
 * же базе считает сроки pthread_cond_timedwait_fake. */
int clock_gettime_fake(int clk, struct timespec *ts) {
  if (!ts) { errno = EFAULT; return -1; }
  switch (clk) {
    case 0: case 5: case 8:                  /* REALTIME, REALTIME_COARSE, REALTIME_ALARM */
      return clock_gettime(CLOCK_REALTIME, ts);
    default:                                 /* MONOTONIC*, BOOTTIME*, CPUTIME -> монотонные */
      return clock_gettime(CLOCK_MONOTONIC, ts);
  }
}
int clock_getres_fake(int clk, struct timespec *ts) {
  (void)clk;
  if (ts) { ts->tv_sec = 0; ts->tv_nsec = 1; }
  return 0;
}

char *realpath_fake(const char *path, char *resolved) {
  if (!path) return NULL;          /* POSIX: realpath(NULL,..) is an error, not a crash */
  if (!resolved) resolved = malloc(0x1000);
  strcpy(resolved, path);
  return resolved;
}
int strerror_r_fake(int err, char *buf, size_t len) { snprintf(buf, len, "%s", strerror(err)); return 0; }
/* perror: libunity берёт его из импорта; пишем в журнал вместо stderr */
void perror_fake(const char *s) {
  debugPrintf("[perror] %s%s%s\n", s && *s ? s : "", s && *s ? ": " : "", strerror(errno));
}
int statvfs_fake(const char *path, void *buf) { (void)path; memset(buf, 0, 0x70); return 0; }
int statfs_fake(const char *path, void *buf) { (void)path; memset(buf, 0, 0x78); return 0; }

// Synthetic /proc and /sys files. Unity reads /proc/meminfo (MemTotal) to size
// its allocator reservations and /proc/cpuinfo + /sys cpu range to count cores
// for the job system. We report ~1 GB (NOT the real ~3 GB) so the engine's big
// 256MB-block dynamic-heap reservations stay within our mmap arena -- the arena
// is the real backing and has headroom, but Unity must not try to reserve 3 GB
// of address space up front. 3 cores (homebrew gets 0-2).
static const char *synthetic_proc(const char *path) {
  if (!path) return NULL;
  if (!strcmp(path, "/proc/meminfo"))
    return "MemTotal:        524288 kB\n"
           "MemFree:         393216 kB\n"
           "MemAvailable:    393216 kB\n"
           "Buffers:              0 kB\n"
           "Cached:               0 kB\n"
           "SwapTotal:            0 kB\n"
           "SwapFree:             0 kB\n";
  if (!strcmp(path, "/proc/cpuinfo"))
    return nx_cpu_info();
  if (strstr(path, "cpu_capacity")) return "1024\n";
  if (strstr(path, "cpuinfo_max_freq") || strstr(path, "scaling_max_freq")) return "1785000\n";
  if (strstr(path, "cpuinfo_min_freq") || strstr(path, "scaling_min_freq")) return "1020000\n";
  if (strstr(path, "/cpu/possible") || strstr(path, "/cpu/present") || strstr(path, "/cpu/online"))
    return nx_cpu_list();
  if (!strncmp(path, "/proc/", 6) || !strncmp(path, "/sys/", 5)) return ""; // empty for the rest
  return NULL;
}

// fopen with the path redirects, synthetic /proc files and save-dir creation.
FILE *fopen_fake(const char *path, const char *mode) {
  if (mode && mode[0]=='r' && !strchr(mode,'+')) path = apk_read_path(path);
  /* Same root-relative redirect as open_fake: data is reached through stdio as
   * well as raw open(). See root_relative_redirect(). */
  char rrbuf[512];
  path = root_relative_redirect(path, rrbuf, sizeof rrbuf);
  path = casetest_redirect(path);
  const char *synth = synthetic_proc(path);
  if (synth) {
    size_t n = strlen(synth);
    return fmemopen((void *)strdup(synth), n ? n : 1, "r");
  }
  const int writing = strpbrk(mode, "wa+") != NULL;
  if (writing) nx_stat_cache_invalidate();   /* кэш stat */
  char hot[512];
  FILE *f = (!writing&&!cache_path(path,hot,sizeof hot))?fopen(hot,mode):NULL;
  if(!f)f=fopen(path,mode);
  if (!f && writing) {            // save file: create the subdir and retry
    mkdir_parents(path);
    f = fopen(path, mode);
  }
  if (!f && !writing && strchr(mode, 'r')) {
    char alt[320];
    if (basename_fallback(path, alt, sizeof(alt)))
      f = fopen(alt, mode);
  }
  if (!f)
    return NULL;
  debugPrintf("[io] fopen(%s,%s) -> %p\n", path, mode, (void *)f);
  return f;
}

// ---------------------------------------------------------------------------
// stdio over the fake bionic __sF (stdin/stdout/stderr). libc++_shared wires
// std::cout/cerr/cin to &__sF[1]/[2]/[0]; these wrappers absorb writes to those
// fake FILEs and forward everything else to newlib.
// ---------------------------------------------------------------------------

uint8_t fake_sF[3][0x100]; // referenced by imports.c (__sF / std{in,out,err})

static int is_fake_file(const void *f) {
  const uint8_t *p = f;
  const uint8_t *base = (const uint8_t *)fake_sF;
  return p >= base && p < base + sizeof(fake_sF);
}

size_t fwrite_fake(const void *ptr, size_t size, size_t n, FILE *f) {
  if (is_fake_file(f)) {
#if DEBUG_LOG
    static char buf[0x400];
    const size_t total = size * n < sizeof(buf) - 1 ? size * n : sizeof(buf) - 1;
    memcpy(buf, ptr, total); buf[total] = '\0';
    debugPrintf("stdio: %s", buf);
#endif
    return n;
  }
  return fwrite(ptr, size, n, f);
}
size_t fread_fake(void *ptr, size_t size, size_t n, FILE *f) {
  if (is_fake_file(f)) return 0;
  return fread(ptr, size, n, f);
}
int fputc_fake(int c, FILE *f) { if (is_fake_file(f)) return c; return fputc(c, f); }
int fputs_fake(const char *s, FILE *f) { if (is_fake_file(f)) { debugPrintf("stdio: %s", s); return 0; } return fputs(s, f); }
int fflush_fake(FILE *f) { if (is_fake_file(f) || f == NULL) return 0; return fflush(f); }
int fclose_fake(FILE *f) {
  if (is_fake_file(f)) return 0;
  int fd=fileno(f);
  nx_fd_lock(fd);
  /* Clear before releasing the native fd: open() can reuse its number as
   * soon as fclose completes, even while this operation lock is still held. */
  fd_ino_set(fd,NULL);
  int r=fclose(f);
  nx_stat_cache_invalidate();   /* буфер stdio дописан на диск */
  nx_fd_unlock(fd);
  return r;
}
int ferror_fake(FILE *f) { if (is_fake_file(f)) return 0; return ferror(f); }
int feof_fake(FILE *f) { if (is_fake_file(f)) return 1; return feof(f); }
int fileno_fake(FILE *f) { if (is_fake_file(f)) return ((const uint8_t *)f - &fake_sF[0][0]) / 0x100; return fileno(f); }
int fseek_fake(FILE *f, long off, int whence) { if (is_fake_file(f)) return -1; return fseek(f, off, whence); }
long ftell_fake(FILE *f) { if (is_fake_file(f)) return -1; return ftell(f); }
int getc_fake(FILE *f) { if (is_fake_file(f)) return -1; return getc(f); }
int fgetc_fake(FILE *f) { if (is_fake_file(f)) return -1; return fgetc(f); }
char *fgets_fake(char *s, int n, FILE *f) { if (is_fake_file(f)) return NULL; return fgets(s, n, f); }
int ungetc_fake(int c, FILE *f) { if (is_fake_file(f)) return -1; return ungetc(c, f); }
void setbuf_fake(FILE *f, char *buf) { if (is_fake_file(f)) return; setbuf(f, buf); }

int fprintf_fake(FILE *f, const char *fmt, ...) {
  va_list va; va_start(va, fmt);
  int ret;
  if (is_fake_file(f)) {
#if DEBUG_LOG
    static char buf[0x400];
    ret = vsnprintf(buf, sizeof(buf), fmt, va);
    debugPrintf("stdio: %s", buf);
#else
    ret = 0;
#endif
  } else {
    ret = vfprintf(f, fmt, va);
  }
  va_end(va);
  return ret;
}
int vfprintf_fake(FILE *f, const char *fmt, va_list va) {
  if (is_fake_file(f)) {
#if DEBUG_LOG
    static char buf[0x400];
    int ret = vsnprintf(buf, sizeof(buf), fmt, va);
    debugPrintf("stdio: %s", buf);
    return ret;
#else
    return 0;
#endif
  }
  return vfprintf(f, fmt, va);
}

// ---------------------------------------------------------------------------
// fd routing: the native_app_glue command pipe lives in the fake-fd layer
// (android_native.c). Real files (small fds from open()) pass through to newlib.
// ---------------------------------------------------------------------------

long read_fake(int fd, void *buf, size_t count) {
  if (fakefd_is_fake(fd)) return fakefd_read(fd, buf, count);
  /* fsdev can return fewer bytes than requested for a large read; il2cpp's
   * global-metadata.dat loader (and others) assume a single read() fills the
   * buffer. Loop until `count` is satisfied or we hit EOF/error so the metadata
   * is never silently truncated (a short read leaves System.Object et al.
   * unresolvable -> Class::Init(NULL)). */
  size_t total = 0;
  nx_fd_lock(fd);                       /* см. nx_pread: позиция общая у потоков */
  while (total < count) {
    long r = ref_read(fd, (char *)buf + total, count - total);
    if (r < 0) { if (total) break; nx_fd_unlock(fd); return -1; }
    if (r == 0) break; /* EOF */
    total += (size_t)r;
  }
  nx_fd_unlock(fd);
  if (count >= (1u << 20))
    debugPrintf("[io] read(fd=%d, %zu) -> %zu%s\n", fd, count, total,
                total < count ? "  *** SHORT READ ***" : "");
  watch_dump("read", fd, (long)count, 0, buf, (long)total);
  return (long)total;
}
long write_fake(int fd, const void *buf, size_t count) {
  if (fakefd_is_fake(fd)) return fakefd_write(fd, buf, count);
  if(fd>=0&&fd<FD_LOCK_MAX)mutexLock(&g_fd_lock[fd]);
  long r = fd>=0&&fd<FD_LOCK_MAX&&loc_out[fd].buf ? loc_append(fd,buf,count) : write(fd, buf, count);
  static unsigned copies;
  if(count==65536 && !(++copies%128))
    debugPrintf("[copy] fd=%d writes=%u offset=%lld result=%ld\n",fd,copies,(long long)lseek(fd,0,SEEK_CUR),r);
  nx_fd_unlock(fd);
  nx_stat_cache_invalidate();   /* размер файла изменился */
  return r;
}
int close_fake(int fd) {
  if (fd == g_watch_fd) { debugPrintf("[io] <<< close watched fd=%d\n", fd); g_watch_fd = -1; }
  if (fakefd_is_fake(fd)) return fakefd_close(fd);
  /* newlib __get_handle releases its table lock before _lseek_r uses the
   * returned handle. Closing concurrently can free it in that gap (crash in
   * _lseek_r+0x40, called by z_lseek). Share the operation lock so
   * close cannot invalidate a handle while read/seek/pread is using it. */
  nx_fd_lock(fd);
  if(fd>=0 && fd<FD_LOCK_MAX){free(windows[fd].p);windows[fd]=(RefWindow){0};}
  fd_ino_set(fd, NULL);
  int err=0;
  if(fd>=0&&fd<FD_LOCK_MAX&&loc_out[fd].buf){
    LocOut out=loc_out[fd];err=out.error;
    loc_out[fd]=(LocOut){0};free(out.buf);
    debugPrintf("[loc] writes=%u blocks=%u error=%d\n",out.writes,out.blocks,err);
  }
  int r=close(fd);
  nx_fd_unlock(fd);
  if(err){errno=err;return -1;}
  return r;
}
int pipe_fake(int fds[2]) { return fakefd_pipe(fds); }
int gethostname_fake(char *name, size_t len) { if (name && len) snprintf(name, len, "switch"); return 0; }
void *getservbyname_fake(const char *n, const char *p) { (void)n; (void)p; return NULL; }
unsigned if_nametoindex_fake(const char *n) { (void)n; return 0; }
char *if_indextoname_fake(unsigned i, char *buf) { (void)i; if (buf) buf[0] = 0; return buf; }
static volatile int g_h_errno = 0;
int *__get_h_errno_fake(void) { return (int *)&g_h_errno; }

// ---------------------------------------------------------------------------
// process control: fork/exec/etc. are unavailable; report failure.
// ---------------------------------------------------------------------------

int fork_fake(void) { errno = ENOSYS; return -1; }
int execvp_fake(const char *f, char *const argv[]) { (void)f; (void)argv; errno = ENOSYS; return -1; }
int waitpid_fake(int pid, int *status, int opts) { (void)pid; (void)opts; if (status) *status = 0; errno = ECHILD; return -1; }
int kill_fake(int pid, int sig) { (void)pid; (void)sig; return 0; }
int getpid_fake(void) { return 1; }
int sched_yield_fake(void) { svcSleepThread(0); return 0; }
// bionic struct passwd layout (pw_dir at +0x20, as the engine derefs).
struct bionic_passwd {
  char *pw_name;     /* 0x00 */
  char *pw_passwd;   /* 0x08 */
  uint32_t pw_uid;   /* 0x10 */
  uint32_t pw_gid;   /* 0x14 */
  char *pw_gecos;    /* 0x18 */
  char *pw_dir;      /* 0x20 */
  char *pw_shell;    /* 0x28 */
};
void *getpwuid_fake(int uid) {
  (void)uid;
  static struct bionic_passwd pw;
  static char nm[] = "switch", sh[] = "/bin/sh", empty[] = "";
  /* pw_dir must be writable storage filled at runtime -- a static initialiser
   * cannot call game_root(). */
  static char dir[256];
  if (!dir[0]) snprintf(dir, sizeof dir, "%s", game_root_unix());
  pw.pw_name = nm; pw.pw_passwd = empty; pw.pw_uid = 0; pw.pw_gid = 0;
  pw.pw_gecos = empty; pw.pw_dir = dir; pw.pw_shell = sh;
  return &pw;
}

// Unity computes its home/cache dir via getenv("HOME") (then getpwuid fallback).
// Serve the writable game root for HOME/TMPDIR; delegate everything else to newlib.
const char *managed_path(const char *p) {
  if (!p) return p;
  const char *c = strchr(p, ':');
  return (c && c[1] == '/') ? c + 1 : p;     // "sdmc:/switch/.." -> "/switch/.."
}
char *getenv_fake(const char *name) {
  if (name) {
    if (!strcmp(name, "HOME"))   return (char *)game_root_unix();
    if (!strcmp(name, "TMPDIR")) return (char *)game_root_unix();
  }
  return getenv(name);
}
// Report a Unix-rooted cwd ("/switch/ultrakill", no "sdmc:") so managed Path
// APIs don't treat it as relative in Path.Combine. newlib's *internal* cwd is
// unchanged, so relative file resolution still works via the default device.
char *getcwd_fake(char *buf, size_t size) {
  char *r = getcwd(buf, size);
  if (!r) return r;
  const char *c = strchr(r, ':');
  if (c && c[1] == '/') memmove(r, c + 1, strlen(c + 1) + 1);  // drop "sdmc:"
  return r;
}
int getrusage_fake(int who, void *usage) { (void)who; if (usage) memset(usage, 0, 144); return 0; }

// ---------------------------------------------------------------------------
// dlopen/dlsym over the already-loaded modules (no real dynamic loading).
// dlsym lets the engine look up its own exports / our shims.
// ---------------------------------------------------------------------------

/* Заглушки нативных плагинов игры, которые на Свитче не существуют. */
static int nx_discord_create_stub(void) { return 1; }            /* ServiceUnavailable */
static void *nx_moc_create_stub(void) {
  static uint8_t fake_moc[4096] __attribute__((aligned(64)));   /* не разыменовывается нами */
  return fake_moc;
}

void *dlopen_fake(const char *name, int flags) { (void)flags; debugPrintf("dlopen(%s)\n", name ? name : "(self)");  return (void *)0x1; }
int dlclose_fake(void *h) { (void)h; return 0; }
const char *dlerror_fake(void) { return NULL; }
void *dlsym_fake(void *handle, const char *symbol) {
  (void)handle;
  if (!symbol) return NULL;
  extern void *nx_aaudio_symbol(const char*);
  if(!strncmp(symbol,"AAudio",6))return nx_aaudio_symbol(symbol);
  /* 1) a real export from a loaded module (il2cpp/unity/main) */
  void *p = so_resolve_external(symbol);
  if (p) return p;
  /* 2) one of our libc/GLES/EGL shims (the engine dlopen()s libGLESv2.so etc.
   *    and dlsym()s glGetString/glGetIntegerv, which are shims, not exports) */
  uintptr_t shim = dynlib_find_export(symbol);
  if (shim) { debugPrintf("dlsym(%s) -> %p [shim]\n", symbol, (void *)shim); return (void *)shim; }
  /* 2b) Steamworks. Сборка игры зовёт steam_api через P/Invoke; Steam на
   *     Свитче нет, поэтому любая функция Steam отвечает нулём: SteamAPI_Init
   *     == false, и игра идёт по пути «без Steam». Основная заглушка -- в
   *     C#-слое (NxPort), это страховка для вызовов мимо неё. */
  if (!strncmp(symbol, "SteamAPI_", 9) || !strncmp(symbol, "SteamInternal_", 14) ||
      !strncmp(symbol, "SteamGameServer_", 16) || !strncmp(symbol, "SteamClient", 11)) {
    static int logged = 0;
    if (logged++ < 16) debugPrintf("dlsym(%s) -> ret0 [steam]\n", symbol);
    return (void *)&ret0;
  }
  /* 2c) Discord Game SDK: DiscordCreate должен вернуть ошибку (1 =
   *     ServiceUnavailable, как без запущенного Discord), иначе обёртка
   *     поверит в успех и разыменует пустой core. */
  if (!strcmp(symbol, "DiscordCreate")) {
    debugPrintf("dlsym(DiscordCreate) -> ServiceUnavailable [discord]\n");
    return (void *)&nx_discord_create_stub;
  }
  /* 2d) Intel Masked Occlusion Culling (в игре -- x86 SIMD). Пока заглушка:
   *     Create отдаёт фиктивный объект, все Test* -- 0 = VISIBLE, то есть
   *     программного отсечения нет. Порт на NEON (sse2neon) -- позже. */
  if (!strncmp(symbol, "MaskedOcclusionCulling_", 23)) {
    static int logged = 0;
    if (logged++ < 32) debugPrintf("dlsym(%s) -> stub [moc]\n", symbol);
    if (!strcmp(symbol + 23, "Create") || !strcmp(symbol + 23, "CreateWithAllocator"))
      return (void *)&nx_moc_create_stub;
    return (void *)&ret0;
  }
  /* 3) the full GLES/EGL API (~150 entry points) lives in mesa, beyond our
   *    static table -- resolve any gl or egl symbol via eglGetProcAddress. */
  if (!strncmp(symbol, "gl", 2) || !strncmp(symbol, "egl", 3)) {
    p = (void *)nx_egl_get_proc(symbol);
    if (p) { debugPrintf("dlsym(%s) -> %p [egl]\n", symbol, p); return p; }
  }
  debugPrintf("dlsym(%s) -> NULL\n", symbol);
  return NULL;
}

// ---------------------------------------------------------------------------
// pthread extras: rwlocks, semaphores, timed locks
// ---------------------------------------------------------------------------

typedef struct { RwLock lock; } FakeRwLock;

int pthread_rwlock_init_fake(void **storage, const void *attr) {
  (void)attr;if(!storage)return EINVAL;
  if(nx_sync_lookup(storage))return 0;
  FakeRwLock *l=calloc(1,sizeof(*l));if(!l)return ENOMEM;
  rwlockInit(&l->lock);
  FakeRwLock *winner=nx_sync_publish(storage,l);
  if(winner!=l)free(l);
  if(!winner)return ENOMEM;
  __atomic_store_n((uint32_t *)storage,0x4e580001u,__ATOMIC_RELEASE);
  return 0;
}
int pthread_rwlock_destroy_fake(void **storage) {
  if(!storage)return EINVAL;
  free(nx_sync_remove(storage));
  __atomic_store_n((uint32_t *)storage,0,__ATOMIC_RELEASE);
  return 0;
}
static FakeRwLock *get_rwlock(void **storage) {
  FakeRwLock *l=nx_sync_lookup(storage);if(l)return l;
  if(pthread_rwlock_init_fake(storage,NULL)!=0)return NULL;
  return nx_sync_lookup(storage);
}
int pthread_rwlock_rdlock_fake(void **rw) {
  FakeRwLock *f = get_rwlock(rw);
  if (!f) return ENOMEM;
  diag_wait_enter(DIAG_W_RWLOCK, &f->lock);
  rwlockReadLock(&f->lock);
  diag_wait_exit();
  return 0;
}
int pthread_rwlock_wrlock_fake(void **rw) {
  FakeRwLock *f = get_rwlock(rw);
  if (!f) return ENOMEM;
  diag_wait_enter(DIAG_W_RWLOCK, &f->lock);
  rwlockWriteLock(&f->lock);
  diag_wait_exit();
  return 0;
}
int pthread_rwlock_unlock_fake(void **rw) {
  FakeRwLock *l = get_rwlock(rw);
  if (!l) return ENOMEM;
  if (rwlockIsWriteLockHeldByCurrentThread(&l->lock)) rwlockWriteUnlock(&l->lock);
  else rwlockReadUnlock(&l->lock);
  return 0;
}

typedef struct { Semaphore sem; } FakeSem;
int sem_init_fake(void **s, int pshared, unsigned int value) { (void)pshared; FakeSem *fs = calloc(1, sizeof(*fs)); semaphoreInit(&fs->sem, value); *s = fs; return 0; }
int sem_destroy_fake(void **s) { if (s && *s) { free(*s); *s = NULL; } return 0; }
int sem_post_fake(void **s) { if (s && *s) semaphoreSignal(&((FakeSem *)*s)->sem); return 0; }
int sem_wait_fake(void **s) { if (s && *s) { Semaphore *sm=&((FakeSem *)*s)->sem; diag_wait_enter(DIAG_W_SEM,sm); semaphoreWait(sm); diag_wait_exit(); } return 0; }
int sem_trywait_fake(void **s) { if (s && *s && semaphoreTryWait(&((FakeSem *)*s)->sem)) return 0; errno = EAGAIN; return -1; }
int sem_getvalue_fake(void **s, int *val) { if (s && *s) *val = (int)((FakeSem *)*s)->sem.count; else *val = 0; return 0; }
// no native timed wait on libnx Semaphore; poll with a short backoff to the
// deadline. The engine uses it as a yield-with-timeout in its task scheduler.
int sem_timedwait_fake(void **s, const struct timespec *abs) {
  if(!s || !*s){errno=EINVAL;return -1;}
  Semaphore *sm=&((FakeSem*)*s)->sem;
  for(;;){
    if(semaphoreTryWait(sm))return 0;
    struct timespec now;
    if(!abs || clock_gettime(CLOCK_REALTIME,&now)){errno=EINVAL;return -1;}
    long ns=nx_wait_slice(*abs,now);
    if(ns<=0){errno=ns<0?EINVAL:NX_GUEST_TIMEOUT;return -1;}
    svcSleepThread(ns);
  }
}

/* Legacy signal acknowledgments for libraries without the Horizon GC bridge. They do not
 * suspend mutators or publish roots and are NOT a valid collector backend.
 * main.c leaves collection disabled when such an old library is loaded.
 * The patched Boehm uses nx_gc.c callbacks instead; unexpected signal-based
 * suspension with that backend fails rather than acknowledging a live thread. */
uintptr_t g_il2cpp_base = 0;

/* Смещения берутся из offsets.ini нашей сборки (nx_offsets.c); без них мост
 * молчит и сигналы GC уходят в пустоту, как обычный pthread_kill. */
#include "nx_offsets.h"
#include "nx_gc.h"
#include "nx_sync_registry.h"

int ldoe_gc_profile;
static unsigned paused_gc;
static int ldoe_signal(uintptr_t base,uintptr_t tid,int sig){
  int *signals=(int*)(base+0xad3e670);
  if(!sig || (sig!=signals[1] && sig!=signals[2]))return 0;
  uintptr_t **table=(uintptr_t**)(base+0xaf7d3c0);
  uint32_t hash=(uint32_t)(tid^(tid>>8));
  uintptr_t *rec=table[(hash^(hash>>16))&255];
  while(rec && rec[1]!=tid)rec=(uintptr_t*)rec[0];
  if(!rec)return ESRCH;
  uintptr_t count=__atomic_load_n((uintptr_t*)(base+0xaf7d390),__ATOMIC_ACQUIRE);
  void **ack=(void**)(base+0xaf7d3a0);
  if(sig==signals[1]){
    if(!paused_gc)nxb_gc_begin();
    uintptr_t sp;
    if(nx_gc_signal_frame(tid,&sp)){paused_gc=0;return EINVAL;}
    ++paused_gc;
    rec[3]=sp;
    __atomic_store_n(&rec[2],count,__ATOMIC_RELEASE);
    sem_post_fake(ack);
  }else{
    if(!paused_gc || nxb_gc_resume(tid)){paused_gc=0;return EINVAL;}
    __atomic_store_n(&rec[2],count|1,__ATOMIC_RELEASE);
    if(signals[0])sem_post_fake(ack);
    if(!--paused_gc)nxb_gc_end();
  }
  return 0;
}
int pthread_kill_gc(pthread_t t, int sig) {
  if(ldoe_gc_profile)return ldoe_signal(g_il2cpp_base,(uintptr_t)t,sig);
  (void)t;
  uintptr_t b = g_il2cpp_base;
  static uint32_t GC_SUSPEND_SIG_OFF, GC_RESTART_SIG_OFF, GC_START_ACK_OFF, GC_ACK_SEM_OFF;
  static int have = -1;
  if (have < 0) {
    GC_SUSPEND_SIG_OFF = nxo_get(NXO_GC_SUSPEND_SIG);
    GC_RESTART_SIG_OFF = nxo_get(NXO_GC_RESTART_SIG);
    GC_START_ACK_OFF   = nxo_get(NXO_GC_START_ACK);
    GC_ACK_SEM_OFF     = nxo_get(NXO_GC_ACK_SEM);
    have = GC_SUSPEND_SIG_OFF && GC_RESTART_SIG_OFF && GC_START_ACK_OFF && GC_ACK_SEM_OFF;
    if (!have) debugPrintf("[gc] offsets.ini без смещений GC: мост выключен\n");
  }
  if (b && sig && have) {
    int suspend_sig = *(volatile int *)(b + GC_SUSPEND_SIG_OFF);
    int restart_sig = *(volatile int *)(b + GC_RESTART_SIG_OFF);
    void **ack_sem  = (void **)(b + GC_ACK_SEM_OFF);
    /* Patched Boehm uses explicit Horizon callbacks; unexpected POSIX suspend
     * paths must never silently claim that a running thread was suspended. */
    if (nx_gc_backend_ready() && (sig == suspend_sig || sig == restart_sig)) return EINVAL;
    if (sig == suspend_sig) {            /* stop-the-world: ack the suspend */
      static int logged_s = 0;
      if (!logged_s) { logged_s = 1;
        debugPrintf("[gc] stop-world suspend sig=%d -> acking via sem@il2cpp+0x%x (first time)\n",
                    sig, (unsigned)GC_ACK_SEM_OFF); }
      sem_post_fake(ack_sem);
      return 0;
    }
    if (sig == restart_sig) {            /* start-the-world: ack iff handler would */
      static int logged_r = 0;
      if (!logged_r) { logged_r = 1;
        debugPrintf("[gc] start-world restart sig=%d gate=%d (first time)\n",
                    sig, *(volatile int *)(b + GC_START_ACK_OFF)); }
      if (*(volatile int *)(b + GC_START_ACK_OFF)) sem_post_fake(ack_sem);
      return 0;
    }
  }
  return 0;   /* any other signal: no-op, as before */
}

long nx_self_readv(int pid,const void *local,unsigned long nl,const void *remote,unsigned long nr,unsigned long flags){
  if(pid!=getpid_fake()){errno=ESRCH;return -1;}
  if(flags || nl>1024 || nr>1024){errno=EINVAL;return -1;}
  if((nl&&!local)||(nr&&!remote)){errno=EFAULT;return -1;}
  return syscall_fake(ARM64_SYS_PROCESS_VM_READV,(long)pid,(const struct nx_iovec*)local,nl,(const struct nx_iovec*)remote,nr);
}
