/* so_util.h -- utils to load and hook .so modules
 *
 * Copyright (C) 2021 Andy Nguyen, fgsfds
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 */

#ifndef __SO_UTIL_H__
#define __SO_UTIL_H__

#include <stdint.h>
#include <stddef.h>
#include <elf.h>

#define ALIGN_MEM(x, align) (((x) + ((align) - 1)) & ~((align) - 1))

#define SO_MAX_SEGMENTS 8

typedef struct {
  char *symbol;
  uintptr_t func;
} DynLibFunction;

/* A host shim may satisfy a GNU-versioned import only when all three ABI
 * identifiers match. Name-only providers must not silently satisfy it. */
typedef struct {
  const char *symbol;
  const char *soname;
  const char *version;
  uintptr_t func;
} DynLibVersionFunction;

typedef struct so_module {
  struct so_module *next;
  char name[64];

  // entire LOAD zone
  void *load_base, *load_virtbase;
  size_t load_size;
  void *load_memrv; // VirtmemReservation *

  // copy of the unmodified program headers (link-time vaddrs),
  // needed for dl_iterate_phdr / exception unwinding
  Elf64_Phdr phdr[SO_MAX_SEGMENTS * 2];
  int phnum;

  // temporary file image
  void *so_base;
  size_t so_size;

  Elf64_Ehdr *elf_hdr;
  Elf64_Phdr *prog_hdr;
  Elf64_Shdr *sec_hdr;
  Elf64_Sym *syms;
  int num_syms;
  char *shstrtab;
  char *dynstrtab;

  // --- BEGIN no-process-handle (Ryujinx) fallback: code-memory mappings ---
  // Populated only when the loader gave us no own-process handle and we map the
  // segments via svcCreateCodeMemory/svcControlCodeMemory instead of
  // svcMapProcessCodeMemory. Empty (num=0) on real hardware launched via
  // hbmenu, where the normal path runs. Safe to delete with that path.
  struct {
    uint32_t handle;   // Handle to the code memory object
    void *dst;    // mapped runtime address (load_virtbase + seg)
    size_t size;  // mapped size
    int slave;    // 1 = MapSlave (RX), 0 = MapOwner (RW)
    int mapped;   // 1 while the owner/slave view is currently mapped
  } code_maps[SO_MAX_SEGMENTS * 2];
  int num_code_maps;
  // --- END no-process-handle fallback ---
  int finalized;
  int process_code_mapped;
  int symtab_stashed;
} so_module;

void hook_arm64(uintptr_t addr, uintptr_t dst);

void so_flush_caches(so_module *mod);
/* Releases the file image and invalidates ELF-header pointers; call after init arrays. */
void so_free_temp(so_module *mod);
/* Returns validated page-rounded PT_LOAD memory size, or a negative error. */
int so_measure_file(const char *filename, size_t *load_size_out);
int so_load(so_module *mod, const char *filename, void *base, size_t max_size);
int so_relocate(so_module *mod);
/* Returns unresolved strong imports; negative indicates invalid arguments or
 * malformed version metadata. */
int so_resolve(so_module *mod, DynLibFunction *funcs, int num_funcs, int taint_missing_imports);
/* Version-aware resolver. Unversioned imports use funcs; versioned imports may
 * only use an exact symbol/SONAME/version entry in versioned_funcs. */
int so_resolve_versioned(so_module *mod,
                         DynLibFunction *funcs, int num_funcs,
                         const DynLibVersionFunction *versioned_funcs,
                         size_t num_versioned_funcs,
                         int taint_missing_imports);
/* Enumerates DT_NEEDED names; returns -1 on malformed ELF, else callback result.
 * Callback name storage is owned by mod and expires at so_free_temp(). */
int so_for_each_needed(so_module *mod,
                       int (*callback)(const char *soname, void *userdata),
                       void *userdata);
/* Returns -1 if the temporary ELF metadata is unavailable, else 0. */
int so_execute_init_array(so_module *mod);
/* Executes .fini_array in reverse entry order; requires retained ELF metadata. */
int so_execute_fini_array(so_module *mod);
uintptr_t so_find_addr(so_module *mod, const char *symbol);
uintptr_t so_find_addr_rx(so_module *mod, const char *symbol);
// returns 0 instead of aborting when the symbol is missing
uintptr_t so_try_find_addr_rx(so_module *mod, const char *symbol);
DynLibFunction *so_find_import(DynLibFunction *funcs, int num_funcs, const char *name);

// module lookup helpers for the fake dlopen/dlsym/dladdr (Unity dlopens its own
// libs and il2cpp uses dladdr for stack traces / symbol resolution)
so_module *so_module_list(void);
so_module *so_find_module_by_name(const char *name);
so_module *so_find_module_by_addr(const void *addr);
// search a module's exports; if mod is NULL, search every loaded module
uintptr_t so_find_export_global(so_module *mod, const char *symbol);
/* Returns 0 on success; on failure, call so_unload() to roll back partial maps. */
int so_finalize(so_module *mod);
int so_unload(so_module *mod);

// dl_iterate_phdr() replacement operating on all loaded modules;
// required by the libunwind embedded in libc++_shared.so
int so_dl_iterate_phdr(int (*callback)(void *info, size_t size, void *data), void *data);
int so_dump_maps(char *buf, int bufsz);

#endif
