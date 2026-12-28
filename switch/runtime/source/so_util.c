/* so_util.c -- utils to load and hook .so modules
 *
 * Copyright (C) 2021 Andy Nguyen, fgsfds
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 *
 * Supports loading multiple modules (libopenal.so as C++ runtime donor +
 * libGame.so), an arbitrary number of PT_LOAD segments, RELR/ANDROID_RELR
 * packed relocations and cross-module symbol resolution.
 */

#include <switch.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <elf.h>

#include "so_util.h"
#include "so_loader_platform.h"

// not in devkitA64's elf.h
#ifndef DT_RELR
#define DT_RELR    36
#define DT_RELRSZ  35
#define DT_RELRENT 37
#endif
#define DT_ANDROID_RELR    0x6fffe000
#define DT_ANDROID_RELRSZ  0x6fffe001
#define DT_ANDROID_RELRENT 0x6fffe003

static so_module *so_list = NULL;

static int so_range_in_file(uint64_t offset, uint64_t length, size_t file_size) {
  return offset <= file_size && length <= (uint64_t)file_size - offset;
}

static int so_range_in_load(uint64_t address, uint64_t length, uint64_t load_size) {
  return address <= load_size && length <= load_size - address;
}

static int so_validate_elf_image(const void *image, size_t image_size,
                                 size_t *load_size_out, const char **reason) {
  const unsigned char *bytes = image;
  const Elf64_Ehdr *eh;
  const Elf64_Phdr *ph;
  const Elf64_Shdr *sh;
  const char *shstr;
  size_t shstr_size;
  const Elf64_Shdr *dynsym = NULL;
  const Elf64_Shdr *dynstr = NULL;
  uint64_t load_end = 0;
  int have_load = 0, have_dynsym = 0, have_dynstr = 0;

#define SO_INVALID(message) do { if (reason) *reason = message; return 0; } while (0)
  if (load_size_out) *load_size_out = 0;
  if (image == NULL || image_size < sizeof(Elf64_Ehdr))
    SO_INVALID("truncated ELF header");
  eh = (const Elf64_Ehdr *)bytes;
  if (memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0 ||
      eh->e_ident[EI_CLASS] != ELFCLASS64 ||
      eh->e_ident[EI_DATA] != ELFDATA2LSB ||
      eh->e_ident[EI_VERSION] != EV_CURRENT || eh->e_version != EV_CURRENT ||
      eh->e_type != ET_DYN || eh->e_machine != EM_AARCH64)
    SO_INVALID("not a supported ELF64 little-endian AArch64 shared object");
  if (eh->e_ehsize != sizeof(Elf64_Ehdr) ||
      eh->e_phentsize != sizeof(Elf64_Phdr) ||
      eh->e_shentsize != sizeof(Elf64_Shdr) ||
      eh->e_phnum == 0 || eh->e_phnum > SO_MAX_SEGMENTS * 2 ||
      eh->e_shnum == 0 || eh->e_shstrndx >= eh->e_shnum)
    SO_INVALID("unsupported or malformed ELF table dimensions");
  if (!so_range_in_file(eh->e_phoff,
                        (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr), image_size) ||
      !so_range_in_file(eh->e_shoff,
                        (uint64_t)eh->e_shnum * sizeof(Elf64_Shdr), image_size))
    SO_INVALID("program/section header table exceeds file bounds");

  ph = (const Elf64_Phdr *)(bytes + eh->e_phoff);
  sh = (const Elf64_Shdr *)(bytes + eh->e_shoff);
  if (!so_range_in_file(sh[eh->e_shstrndx].sh_offset,
                        sh[eh->e_shstrndx].sh_size, image_size) ||
      sh[eh->e_shstrndx].sh_type != SHT_STRTAB)
    SO_INVALID("invalid section-name string table");
  shstr = (const char *)(bytes + sh[eh->e_shstrndx].sh_offset);
  shstr_size = (size_t)sh[eh->e_shstrndx].sh_size;

  for (int i = 0; i < eh->e_phnum; ++i) {
    if (ph[i].p_type == PT_LOAD) {
      uint64_t end;
      if (ph[i].p_filesz > ph[i].p_memsz ||
          !so_range_in_file(ph[i].p_offset, ph[i].p_filesz, image_size) ||
          ph[i].p_memsz > UINT64_MAX - ph[i].p_vaddr)
        SO_INVALID("invalid PT_LOAD bounds");
      end = ph[i].p_vaddr + ph[i].p_memsz;
      if (end > load_end) load_end = end;
      have_load = 1;
    } else if (ph[i].p_type == PT_DYNAMIC) {
      if (ph[i].p_filesz % sizeof(Elf64_Dyn) != 0 ||
          !so_range_in_file(ph[i].p_offset, ph[i].p_filesz, image_size))
        SO_INVALID("invalid PT_DYNAMIC bounds");
    }
  }
  if (!have_load || load_end == 0 || load_end > UINT64_MAX - 0xfff)
    SO_INVALID("missing or overflowing PT_LOAD range");
  load_end = (load_end + 0xfff) & ~UINT64_C(0xfff);

  for (int i = 0; i < eh->e_shnum; ++i) {
    const Elf64_Shdr *sec = &sh[i];
    const char *name;
    if (sec->sh_name >= shstr_size ||
        memchr(shstr + sec->sh_name, '\0', shstr_size - sec->sh_name) == NULL)
      SO_INVALID("invalid section name offset");
    if (sec->sh_type != SHT_NOBITS &&
        !so_range_in_file(sec->sh_offset, sec->sh_size, image_size))
      SO_INVALID("section data exceeds file bounds");
    if ((sec->sh_flags & SHF_ALLOC) &&
        !so_range_in_load(sec->sh_addr, sec->sh_size, load_end))
      SO_INVALID("allocated section exceeds PT_LOAD range");
    name = shstr + sec->sh_name;
    if (strcmp(name, ".dynsym") == 0) {
      if (sec->sh_type != SHT_DYNSYM || !(sec->sh_flags & SHF_ALLOC) ||
          sec->sh_entsize != sizeof(Elf64_Sym) ||
          sec->sh_size % sizeof(Elf64_Sym) != 0 ||
          !so_range_in_load(sec->sh_addr, sec->sh_size, load_end))
        SO_INVALID("invalid .dynsym section");
      dynsym = sec;
      have_dynsym = 1;
    } else if (strcmp(name, ".dynstr") == 0) {
      if (sec->sh_type != SHT_STRTAB || !(sec->sh_flags & SHF_ALLOC) ||
          sec->sh_size == 0 ||
          !so_range_in_load(sec->sh_addr, sec->sh_size, load_end))
        SO_INVALID("invalid .dynstr section");
      dynstr = sec;
      have_dynstr = 1;
    } else if (strcmp(name, ".rela.dyn") == 0 ||
               strcmp(name, ".rela.plt") == 0) {
      if (sec->sh_type != SHT_RELA || !(sec->sh_flags & SHF_ALLOC) ||
          sec->sh_entsize != sizeof(Elf64_Rela) ||
          sec->sh_size % sizeof(Elf64_Rela) != 0 ||
          !so_range_in_load(sec->sh_addr, sec->sh_size, load_end))
        SO_INVALID("invalid RELA section");
    } else if (strcmp(name, ".init_array") == 0) {
      if (sec->sh_type != SHT_INIT_ARRAY || !(sec->sh_flags & SHF_ALLOC) ||
          sec->sh_size % sizeof(uintptr_t) != 0 ||
          !so_range_in_load(sec->sh_addr, sec->sh_size, load_end))
        SO_INVALID("invalid .init_array section");
    }
  }
  if (!have_dynsym || !have_dynstr)
    SO_INVALID("missing .dynsym or .dynstr section");
  const size_t symbol_count = (size_t)(dynsym->sh_size / sizeof(Elf64_Sym));
  const Elf64_Sym *symbols = (const Elf64_Sym *)(bytes + dynsym->sh_offset);
  const char *dynstr_bytes = (const char *)(bytes + dynstr->sh_offset);
  const size_t dynstr_size = (size_t)dynstr->sh_size;
  for (size_t i = 0; i < symbol_count; ++i) {
    if (symbols[i].st_name >= dynstr_size ||
        memchr(dynstr_bytes + symbols[i].st_name, '\0',
               dynstr_size - symbols[i].st_name) == NULL)
      SO_INVALID("dynamic symbol name exceeds .dynstr bounds");
  }
  for (int i = 0; i < eh->e_shnum; ++i) {
    const Elf64_Shdr *sec = &sh[i];
    const char *name = shstr + sec->sh_name;
    if (strcmp(name, ".rela.dyn") != 0 && strcmp(name, ".rela.plt") != 0)
      continue;
    const Elf64_Rela *rela = (const Elf64_Rela *)(bytes + sec->sh_offset);
    const size_t count = (size_t)(sec->sh_size / sizeof(Elf64_Rela));
    for (size_t j = 0; j < count; ++j) {
      const uint32_t type = (uint32_t)ELF64_R_TYPE(rela[j].r_info);
      const size_t sym = (size_t)ELF64_R_SYM(rela[j].r_info);
      if (!so_range_in_load(rela[j].r_offset, sizeof(uintptr_t), load_end))
        SO_INVALID("relocation target exceeds PT_LOAD range");
      if (sym >= symbol_count)
        SO_INVALID("relocation symbol index exceeds .dynsym");
      if (type != R_AARCH64_ABS64 && type != R_AARCH64_RELATIVE &&
          type != R_AARCH64_GLOB_DAT && type != R_AARCH64_JUMP_SLOT)
        SO_INVALID("unsupported AArch64 RELA relocation type");
      if (type == R_AARCH64_RELATIVE && sym != 0)
        SO_INVALID("R_AARCH64_RELATIVE has nonzero symbol index");
    }
  }
  if (reason) *reason = NULL;
  if (load_size_out) *load_size_out = (size_t)load_end;
#undef SO_INVALID
  return 1;
}

int so_measure_file(const char *filename, size_t *load_size_out) {
  FILE *fd;
  long file_size;
  void *image;
  size_t load_size = 0;
  const char *reason = NULL;

  if (!filename || !load_size_out)
    return -1;
  *load_size_out = 0;
  fd = fopen(filename, "rb");
  if (!fd)
    return -1;
  if (fseek(fd, 0, SEEK_END) != 0 ||
      (file_size = ftell(fd)) < (long)sizeof(Elf64_Ehdr) ||
      (uintmax_t)file_size > (uintmax_t)SIZE_MAX ||
      fseek(fd, 0, SEEK_SET) != 0) {
    fclose(fd);
    return -1;
  }
  image = malloc((size_t)file_size);
  if (!image) {
    fclose(fd);
    return -2;
  }
  if (fread(image, 1, (size_t)file_size, fd) != (size_t)file_size) {
    fclose(fd);
    free(image);
    return -1;
  }
  fclose(fd);
  const int valid = so_validate_elf_image(image, (size_t)file_size,
                                           &load_size, &reason);
  free(image);
  if (!valid) {
    debugPrintf("so_measure_file: rejected %s: %s\n", filename,
                reason ? reason : "invalid ELF");
    return -1;
  }
  *load_size_out = load_size;
  return 0;
}

// Ryujinx's direct-NRO launch (and any forwarder-less start) doesn't pass the
// process handle through the homebrew ABI, so envGetOwnProcessHandle() comes
// back INVALID_HANDLE. Fall back to the current-process pseudo handle, which
// the kernel/emulator resolves to us for the code-memory SVCs.
static Handle own_proc_handle(void) {
  const Handle h = envGetOwnProcessHandle();
  return (h == INVALID_HANDLE) ? CUR_PROCESS_HANDLE : h;
}

void hook_arm64(uintptr_t addr, uintptr_t dst) {
  if (addr == 0)
    return;
  uint32_t *hook = (uint32_t *)addr;
  hook[0] = 0x58000051u; // LDR X17, #0x8
  hook[1] = 0xd61f0220u; // BR X17
  *(uint64_t *)(hook + 2) = dst;
}

void so_flush_caches(so_module *mod) {
  // in the code-memory fallback the LOAD zone has unmapped gaps between
  // segments, so flush each mapped segment instead of the whole reservation
  // (cache maintenance on an unmapped VA would fault)
  if (mod->num_code_maps > 0) {
    for (int i = 0; i < mod->num_code_maps; i++) {
      armDCacheFlush(mod->code_maps[i].dst, mod->code_maps[i].size);
      armICacheInvalidate(mod->code_maps[i].dst, mod->code_maps[i].size);
    }
    return;
  }
  armDCacheFlush(mod->load_virtbase, mod->load_size);
  armICacheInvalidate(mod->load_virtbase, mod->load_size);
}

void so_free_temp(so_module *mod) {
  if (!mod)
    return;
  free(mod->so_base);
  mod->so_base = NULL;
  mod->elf_hdr = NULL;
  mod->prog_hdr = NULL;
  mod->sec_hdr = NULL;
  mod->shstrtab = NULL;
}

// --- BEGIN no-process-handle (Ryujinx) fallback -----------------------------
// When the loader provides no own-process handle, svcMapProcessCodeMemory +
// svcSetProcessMemoryPermission (which both need that handle) are unusable. Map
// each LOAD segment into its own code-memory object instead: writable segments
// via MapOwner (RW), executable/read-only via MapSlave (RX). Needs no process
// handle and works on HW 5.0+. Dormant on real hardware (handle is valid there).
static int so_finalize_codememory(so_module *mod) {
  // (.dynsym/.dynstr already heap-copied by so_stash_symtab before this runs)
  // svcCreateCodeMemory does NOT preserve the source bytes into the object
  // (the content must be written through a separate MapOwner view -- this is
  // exactly what libnx's jitCreate(JitType_CodeMemory) does). So for each
  // segment: create the object, map a writable owner view, copy the relocated
  // content in through it, then (for non-writable segments) drop the owner and
  // map an executable slave at the same address. A reusable scratch buffer
  // carries the content across svcCreateCodeMemory, which reprotects the source.
  size_t maxseg = 0;
  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type != PT_LOAD || p->p_memsz == 0) continue;
    const size_t s = ALIGN_MEM((uintptr_t)p->p_vaddr + p->p_memsz, 0x1000) - ((uintptr_t)p->p_vaddr & ~0xFFFull);
    if (s > maxseg) maxseg = s;
  }
  void *scratch = memalign(0x1000, maxseg);
  if (!scratch)
    return -1;

  mod->num_code_maps = 0;
  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i]; // pristine link-time vaddrs
    if (p->p_type != PT_LOAD || p->p_memsz == 0)
      continue;
    const uintptr_t vstart = (uintptr_t)p->p_vaddr & ~0xFFFull;
    const uintptr_t vend = ALIGN_MEM((uintptr_t)p->p_vaddr + p->p_memsz, 0x1000);
    const size_t size = vend - vstart;
    void *src = (void *)((uintptr_t)mod->load_base + vstart);
    void *dst = (void *)((uintptr_t)mod->load_virtbase + vstart);
    const int writable = (p->p_flags & PF_W) != 0;

    memcpy(scratch, src, size); // save the relocated content before it's borrowed

    Handle h = 0;
    Result rc = svcCreateCodeMemory(&h, src, size);
    if (R_FAILED(rc)) {
      // The API docs do not specify the output value on failure. Keep any
      // non-invalid handle in the rollback list rather than silently losing it.
      if (h != INVALID_HANDLE &&
          mod->num_code_maps < (int)(sizeof(mod->code_maps) / sizeof(mod->code_maps[0]))) {
        const int map_index = mod->num_code_maps++;
        mod->code_maps[map_index].handle = h;
        mod->code_maps[map_index].dst = dst;
        mod->code_maps[map_index].size = size;
        mod->code_maps[map_index].slave = 0;
        mod->code_maps[map_index].mapped = 0;
      }
      free(scratch);
      return -1;
    }
    if (mod->num_code_maps >= (int)(sizeof(mod->code_maps) / sizeof(mod->code_maps[0]))) {
      svcCloseHandle(h);
      free(scratch);
      return -1;
    }
    const int map_index = mod->num_code_maps++;
    mod->code_maps[map_index].handle = h;
    mod->code_maps[map_index].dst = dst;
    mod->code_maps[map_index].size = size;
    mod->code_maps[map_index].slave = 0;
    mod->code_maps[map_index].mapped = 0;
    rc = svcControlCodeMemory(h, CodeMapOperation_MapOwner, dst, size, Perm_Rw);
    if (R_FAILED(rc)) {
      free(scratch);
      return -1;
    }
    mod->code_maps[map_index].mapped = 1;
    memcpy(dst, scratch, size); // write the content through the owner view
    armDCacheFlush(dst, size);

    if (!writable) {
      rc = svcControlCodeMemory(h, CodeMapOperation_UnmapOwner, dst, size, Perm_None);
      if (R_FAILED(rc)) {
        free(scratch);
        return -1;
      }
      mod->code_maps[map_index].mapped = 0;
      rc = svcControlCodeMemory(h, CodeMapOperation_MapSlave, dst, size, Perm_Rx);
      if (R_FAILED(rc)) {
        free(scratch);
        return -1;
      }
      mod->code_maps[map_index].slave = 1;
      mod->code_maps[map_index].mapped = 1;
    }
  }
  free(scratch);
  // (mod->syms / mod->dynstrtab already point at heap copies made above)
  debugPrintf("%s: mapped %d segments via code memory (no process handle)\n", mod->name, mod->num_code_maps);
  return 0;
}
// --- END no-process-handle fallback -----------------------------------------

// Both finalize paths make load_base inaccessible (svcMapProcessCodeMemory
// borrows the source pages on real HW; svcCreateCodeMemory reprotects them in
// the fallback). mod->syms/dynstrtab point into load_base, so stash heap copies
// now -- while load_base is still plain RW -- and post-finalize symbol lookups
// read those instead.
static int so_stash_symtab(so_module *mod) {
  Elf64_Sym *symbols_copy = NULL;
  char *strings_copy = NULL;
  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    const char *sh = mod->shstrtab + mod->sec_hdr[i].sh_name;
    const size_t sz = mod->sec_hdr[i].sh_size;
    void *srcsec = (void *)((uintptr_t)mod->load_base + mod->sec_hdr[i].sh_addr);
    if (!strcmp(sh, ".dynsym")) {
      if (symbols_copy || sz == 0) goto fail;
      symbols_copy = (Elf64_Sym *)malloc(sz);
      if (!symbols_copy) goto fail;
      memcpy(symbols_copy, srcsec, sz);
    } else if (!strcmp(sh, ".dynstr")) {
      if (strings_copy || sz == 0) goto fail;
      strings_copy = (char *)malloc(sz);
      if (!strings_copy) goto fail;
      memcpy(strings_copy, srcsec, sz);
    }
  }
  if (!symbols_copy || !strings_copy) goto fail;
  mod->syms = symbols_copy;
  mod->dynstrtab = strings_copy;
  return 0;

fail:
  free(symbols_copy);
  free(strings_copy);
  return -1;
}

int so_finalize(so_module *mod) {
  Result rc = 0;

  if (!mod || !mod->load_base || mod->finalized || mod->symtab_stashed ||
      mod->num_code_maps != 0 || mod->process_code_mapped ||
      so_stash_symtab(mod) != 0)
    return -1;
  mod->symtab_stashed = 1;

  debugPrintf("%s: finalize stash symbols begin\n", mod->name);
  debugPrintf("%s: finalize stash symbols done\n", mod->name);

  mod->num_code_maps = 0;
  // Ryujinx (and any forwarder-less launch) leaves us without a process handle;
  // the svcMapProcessCodeMemory path below needs one, so fall back. (Delete this
  // branch + so_finalize_codememory to drop the workaround on real hardware.)
  if (envGetOwnProcessHandle() == INVALID_HANDLE) {
    if (so_finalize_codememory(mod) != 0)
      return -1;
    mod->finalized = 1;
    return 0;
  }

  // map the entire thing as code memory
  debugPrintf("%s: MapProcessCodeMemory dst=%p src=%p size=%u KB begin\n",
              mod->name, mod->load_virtbase, mod->load_base,
              (u32)(mod->load_size / 1024));
  rc = svcMapProcessCodeMemory(own_proc_handle(),(u64)mod->load_virtbase, (u64)mod->load_base, mod->load_size);
  if (R_FAILED(rc)) return -1;
  mod->process_code_mapped = 1;
  debugPrintf("%s: MapProcessCodeMemory done\n", mod->name);

  // the kernel never allows W -> X transitions on code memory, so the RX
  // segments must be set first, straight from the freshly-mapped state;
  // everything else (data segments AND the alignment gaps lld leaves
  // between segments) becomes RW afterwards. build a page map to emit
  // each permission exactly once per page.
  const size_t num_pages = mod->load_size / 0x1000;
  uint8_t *is_x_page = calloc(num_pages, 1);
  if (!is_x_page) return -1;

  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type != PT_LOAD || (p->p_flags & PF_X) != PF_X)
      continue;
    const size_t first = p->p_vaddr / 0x1000;
    const size_t last = (ALIGN_MEM(p->p_vaddr + p->p_memsz, 0x1000) / 0x1000) - 1;
    for (size_t pg = first; pg <= last && pg < num_pages; pg++)
      is_x_page[pg] = 1;
  }

  // pass 0 sets the executable runs to RX, pass 1 sets the rest to RW
  for (int want_x = 1; want_x >= 0; want_x--) {
    size_t pg = 0;
    while (pg < num_pages) {
      if (is_x_page[pg] != want_x) {
        pg++;
        continue;
      }
      size_t run_end = pg;
      while (run_end < num_pages && is_x_page[run_end] == want_x)
        run_end++;
      const u64 addr = (u64)mod->load_virtbase + pg * 0x1000;
      const u64 size = (run_end - pg) * 0x1000;
      debugPrintf("%s: SetPermission %s addr=%p size=%u KB begin\n",
                  mod->name, want_x ? "RX" : "RW", (void *)addr,
                  (u32)(size / 1024));
      rc = svcSetProcessMemoryPermission(own_proc_handle(),addr, size, want_x ? Perm_Rx : Perm_Rw);
      if (R_FAILED(rc)) {
        free(is_x_page);
        return -1;
      }
      debugPrintf("%s: SetPermission %s done\n",
                  mod->name, want_x ? "RX" : "RW");
      pg = run_end;
    }
  }

  free(is_x_page);
  mod->finalized = 1;
  return 0;
}

int so_load(so_module *mod, const char *filename, void *base, size_t max_size) {
  int res = 0;
  long file_size;
  size_t validated_load_size = 0;
  const char *validation_error = NULL;

  if (!mod || !filename || !base || !max_size)
    return -1;
  memset(mod, 0, sizeof(*mod));
  strncpy(mod->name, filename, sizeof(mod->name) - 1);

  FILE *fd = fopen(filename, "rb");
  if (fd == NULL)
    return -1;

  if (fseek(fd, 0, SEEK_END) != 0 || (file_size = ftell(fd)) < (long)sizeof(Elf64_Ehdr) ||
      fseek(fd, 0, SEEK_SET) != 0) {
    fclose(fd);
    return -1;
  }
  mod->so_size = (size_t)file_size;

  mod->so_base = malloc(mod->so_size);
  if (!mod->so_base) {
    fclose(fd);
    return -2;
  }

  if (fread(mod->so_base, mod->so_size, 1, fd) != 1) {
    fclose(fd);
    res = -1;
    goto err_free_so;
  }
  fclose(fd);

  if (!so_validate_elf_image(mod->so_base, mod->so_size,
                             &validated_load_size, &validation_error)) {
    debugPrintf("so_load: rejected %s: %s\n", filename,
                validation_error ? validation_error : "invalid ELF");
    res = -1;
    goto err_free_so;
  }

  mod->elf_hdr = (Elf64_Ehdr *)mod->so_base;
  mod->prog_hdr = (Elf64_Phdr *)((uintptr_t)mod->so_base + mod->elf_hdr->e_phoff);
  mod->sec_hdr = (Elf64_Shdr *)((uintptr_t)mod->so_base + mod->elf_hdr->e_shoff);
  mod->shstrtab = (char *)((uintptr_t)mod->so_base + mod->sec_hdr[mod->elf_hdr->e_shstrndx].sh_offset);

  // save a pristine copy of the phdrs for dl_iterate_phdr
  mod->phnum = mod->elf_hdr->e_phnum;
  memcpy(mod->phdr, mod->prog_hdr, mod->phnum * sizeof(Elf64_Phdr));

  mod->load_size = validated_load_size;
  if (mod->load_size > max_size) {
    res = -3;
    goto err_free_so;
  }

  mod->load_base = base;
  if (!mod->load_base) goto err_free_so;
  memset(mod->load_base, 0, mod->load_size);

  // reserve virtual memory space for the entire LOAD zone
  virtmemLock();
  mod->load_virtbase = virtmemFindCodeMemory(mod->load_size, 0x1000);
  if (!mod->load_virtbase) {
    virtmemUnlock();
    res = -5;
    goto err_free_so;
  }
  mod->load_memrv = virtmemAddReservation(mod->load_virtbase, mod->load_size);
  if (!mod->load_memrv) {
    virtmemUnlock();
    res = -5;
    goto err_free_so;
  }
  virtmemUnlock();

  debugPrintf("%s: load base = %p, size = %u KB\n", filename, mod->load_virtbase, (u32)(mod->load_size / 1024));

  // copy segments to where they belong, then fix up the runtime phdrs to
  // point into the virtual address space
  for (int i = 0; i < mod->elf_hdr->e_phnum; i++) {
    Elf64_Phdr *p = &mod->prog_hdr[i];
    if (p->p_type == PT_LOAD) {
      memcpy((void *)((uintptr_t)mod->load_base + p->p_vaddr),
             (void *)((uintptr_t)mod->so_base + p->p_offset),
             p->p_filesz);
    }
    p->p_vaddr += (Elf64_Addr)mod->load_virtbase;
  }

  mod->syms = NULL;
  mod->dynstrtab = NULL;

  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    char *sh_name = mod->shstrtab + mod->sec_hdr[i].sh_name;
    if (strcmp(sh_name, ".dynsym") == 0) {
      mod->syms = (Elf64_Sym *)((uintptr_t)mod->load_base + mod->sec_hdr[i].sh_addr);
      mod->num_syms = mod->sec_hdr[i].sh_size / sizeof(Elf64_Sym);
    } else if (strcmp(sh_name, ".dynstr") == 0) {
      mod->dynstrtab = (char *)((uintptr_t)mod->load_base + mod->sec_hdr[i].sh_addr);
    }
  }

  if (mod->syms == NULL || mod->dynstrtab == NULL) {
    res = -2;
    goto err_free_load;
  }

  // register in the global module list (append, load order matters for resolution)
  mod->next = NULL;
  if (!so_list) {
    so_list = mod;
  } else {
    so_module *m = so_list;
    while (m->next) m = m->next;
    m->next = mod;
  }

  return 0;

err_free_load:
  virtmemLock();
  virtmemRemoveReservation(mod->load_memrv);
  virtmemUnlock();
err_free_so:
  free(mod->so_base);
  mod->so_base = NULL;

  return res;
}

// find a dynamic tag in the file image; returns 0 if missing
static Elf64_Xword so_dynamic_tag(so_module *mod, Elf64_Sxword tag) {
  for (int i = 0; i < mod->phnum; i++) {
    if (mod->phdr[i].p_type == PT_DYNAMIC) {
      const Elf64_Dyn *dyn = (const Elf64_Dyn *)((uintptr_t)mod->so_base + mod->phdr[i].p_offset);
      const size_t count = mod->phdr[i].p_filesz / sizeof(Elf64_Dyn);
      for (size_t j = 0; j < count; ++j) {
        if (dyn[j].d_tag == DT_NULL)
          break;
        if (dyn[j].d_tag == tag)
          return dyn[j].d_un.d_val;
      }
    }
  }
  return 0;
}

int so_for_each_needed(so_module *mod,
                       int (*callback)(const char *soname, void *userdata),
                       void *userdata) {
  const Elf64_Phdr *dynamic_phdr = NULL;
  const Elf64_Dyn *dyn;
  size_t dyn_count, needed_count = 0;
  Elf64_Xword strtab_vaddr = 0, strtab_size = 0;
  size_t strtab_offset = 0;
  size_t *needed_offsets = NULL;
  int have_strtab = 0, have_strsz = 0, have_null = 0;
  int have_strtab_offset = 0, result = 0;

  if (!mod || !mod->so_base || mod->phnum <= 0 ||
      mod->phnum > SO_MAX_SEGMENTS * 2 || !callback)
    return -1;

  for (int i = 0; i < mod->phnum; ++i) {
    if (mod->phdr[i].p_type == PT_DYNAMIC) {
      if (dynamic_phdr || mod->phdr[i].p_filesz % sizeof(Elf64_Dyn) != 0 ||
          !so_range_in_file(mod->phdr[i].p_offset, mod->phdr[i].p_filesz,
                            mod->so_size))
        return -1;
      dynamic_phdr = &mod->phdr[i];
    }
  }
  if (!dynamic_phdr)
    return 0;

  dyn = (const Elf64_Dyn *)((uintptr_t)mod->so_base + dynamic_phdr->p_offset);
  dyn_count = dynamic_phdr->p_filesz / sizeof(Elf64_Dyn);
  for (size_t i = 0; i < dyn_count; ++i) {
    if (dyn[i].d_tag == DT_NULL) {
      have_null = 1;
      break;
    }
    if (dyn[i].d_tag == DT_STRTAB) {
      if (have_strtab) return -1;
      strtab_vaddr = dyn[i].d_un.d_ptr;
      have_strtab = 1;
    } else if (dyn[i].d_tag == DT_STRSZ) {
      if (have_strsz) return -1;
      strtab_size = dyn[i].d_un.d_val;
      have_strsz = 1;
    } else if (dyn[i].d_tag == DT_NEEDED) {
      if (needed_count == SIZE_MAX / sizeof(*needed_offsets)) return -1;
      needed_count++;
    }
  }
  if (!have_null)
    return -1;
  if (!needed_count)
    return 0;
  if (!have_strtab || !have_strsz || !strtab_size || strtab_size > SIZE_MAX)
    return -1;

  for (int i = 0; i < mod->phnum; ++i) {
    const Elf64_Phdr *load = &mod->phdr[i];
    if (load->p_type != PT_LOAD)
      continue;
    if (!so_range_in_file(load->p_offset, load->p_filesz, mod->so_size))
      return -1;
    if (strtab_vaddr >= load->p_vaddr) {
      const uint64_t delta = strtab_vaddr - load->p_vaddr;
      if (delta <= load->p_filesz && strtab_size <= load->p_filesz - delta) {
        strtab_offset = (size_t)(load->p_offset + delta);
        have_strtab_offset = 1;
        break;
      }
    }
  }
  if (!have_strtab_offset ||
      !so_range_in_file(strtab_offset, strtab_size, mod->so_size))
    return -1;

  needed_offsets = malloc(needed_count * sizeof(*needed_offsets));
  if (!needed_offsets)
    return -1;

  const char *strtab = (const char *)mod->so_base + strtab_offset;
  size_t next = 0;
  for (size_t i = 0; i < dyn_count && dyn[i].d_tag != DT_NULL; ++i) {
    if (dyn[i].d_tag == DT_NEEDED) {
      const Elf64_Xword offset = dyn[i].d_un.d_val;
      if (offset >= strtab_size ||
          memchr(strtab + offset, '\0', (size_t)(strtab_size - offset)) == NULL) {
        result = -1;
        goto cleanup;
      }
      needed_offsets[next++] = (size_t)offset;
    }
  }

  for (size_t i = 0; i < needed_count; ++i) {
    result = callback(strtab + needed_offsets[i], userdata);
    if (result != 0)
      goto cleanup;
  }

cleanup:
  free(needed_offsets);
  return result;
}

// RELR/ANDROID_RELR packed relative relocations (used by libGame.so);
// each location gets the load base added to the value stored in the file
static int so_process_relr(so_module *mod, const Elf64_Xword *relr, size_t relrsz) {
  uint64_t where = 0;
  if (!mod || !relr || relrsz % sizeof(Elf64_Xword) != 0)
    return -1;
  const size_t count = relrsz / sizeof(Elf64_Xword);
  for (size_t i = 0; i < count; i++) {
    const Elf64_Xword entry = relr[i];
    if ((entry & 1) == 0) {
      // even entry: address of the next relocation
      where = entry;
      if (!so_range_in_load(where, sizeof(uint64_t), mod->load_size))
        return -1;
      *(uint64_t *)((uintptr_t)mod->load_base + where) += (uint64_t)mod->load_virtbase;
      where += 8;
    } else {
      // odd entry: bitmap for the next 63 words
      for (int bit = 1; bit < 64; bit++) {
        if (entry & (1ull << bit)) {
          const uint64_t target = where + (uint64_t)(bit - 1) * 8;
          if (!so_range_in_load(target, sizeof(uint64_t), mod->load_size))
            return -1;
          *(uint64_t *)((uintptr_t)mod->load_base + target) += (uint64_t)mod->load_virtbase;
        }
      }
      if (where > UINT64_MAX - 63u * 8u)
        return -1;
      where += 63 * 8;
    }
  }
  return 0;
}

int so_relocate(so_module *mod) {
  int deferred_abs64 = 0;

  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    char *sh_name = mod->shstrtab + mod->sec_hdr[i].sh_name;
    if (strcmp(sh_name, ".rela.dyn") == 0 || strcmp(sh_name, ".rela.plt") == 0) {
      Elf64_Rela *rels = (Elf64_Rela *)((uintptr_t)mod->load_base + mod->sec_hdr[i].sh_addr);
      for (size_t j = 0; j < mod->sec_hdr[i].sh_size / sizeof(Elf64_Rela); j++) {
        uintptr_t *ptr = (uintptr_t *)((uintptr_t)mod->load_base + rels[j].r_offset);
        Elf64_Sym *sym = &mod->syms[ELF64_R_SYM(rels[j].r_info)];

        int type = ELF64_R_TYPE(rels[j].r_info);
        switch (type) {
          case R_AARCH64_ABS64:
            if (sym->st_shndx == SHN_UNDEF) {
              // Imported absolute relocations (notably RTTI/type_info vtable
              // references) must be resolved after all modules are loaded.
              *ptr = rels[j].r_addend;
              deferred_abs64++;
            } else {
              *ptr = (uintptr_t)mod->load_virtbase + sym->st_value + rels[j].r_addend;
            }
            break;

          case R_AARCH64_RELATIVE:
            // sometimes the value of r_addend is also at *ptr
            *ptr = (uintptr_t)mod->load_virtbase + rels[j].r_addend;
            break;

          case R_AARCH64_GLOB_DAT:
          case R_AARCH64_JUMP_SLOT:
          {
            if (sym->st_shndx != SHN_UNDEF)
              *ptr = (uintptr_t)mod->load_virtbase + sym->st_value + rels[j].r_addend;
            break;
          }

          default:
            fatal_error("Error: unknown relocation type:\n%x\n", type);
            break;
        }
      }
    }
  }

  // packed relative relocations, if present (lld emits these for newer libs)
  Elf64_Xword relr_off = so_dynamic_tag(mod, DT_RELR);
  Elf64_Xword relr_size = so_dynamic_tag(mod, DT_RELRSZ);
  if (!relr_off) {
    relr_off = so_dynamic_tag(mod, DT_ANDROID_RELR);
    relr_size = so_dynamic_tag(mod, DT_ANDROID_RELRSZ);
  }
  if (relr_off && relr_size) {
    const Elf64_Xword relr_ent = so_dynamic_tag(mod, DT_RELRENT);
    const Elf64_Xword android_relr_ent = so_dynamic_tag(mod, DT_ANDROID_RELRENT);
    if ((relr_ent && relr_ent != sizeof(Elf64_Xword)) ||
        (android_relr_ent && android_relr_ent != sizeof(Elf64_Xword)) ||
        relr_size > SIZE_MAX || relr_size % sizeof(Elf64_Xword) != 0 ||
        !so_range_in_load(relr_off, relr_size, mod->load_size))
      return -1;
    debugPrintf("%s: processing %u bytes of RELR relocations\n", mod->name, (u32)relr_size);
    if (so_process_relr(mod, (const Elf64_Xword *)((uintptr_t)mod->load_base + relr_off),
                        (size_t)relr_size) != 0)
      return -1;
  }

  if (deferred_abs64)
    debugPrintf("%s: deferred %d ABS64 imports\n", mod->name, deferred_abs64);

  return 0;
}

// look up an exported (defined) symbol in a single module;
// returns its virtual (runtime) address or 0
static uintptr_t so_lookup_export(so_module *mod, const char *name) {
  for (int i = 0; i < mod->num_syms; i++) {
    if (mod->syms[i].st_shndx == SHN_UNDEF)
      continue;
    if (ELF64_ST_BIND(mod->syms[i].st_info) == STB_LOCAL)
      continue;
    const char *sname = mod->dynstrtab + mod->syms[i].st_name;
    if (sname[0] == name[0] && strcmp(sname, name) == 0)
      return (uintptr_t)mod->load_virtbase + mod->syms[i].st_value;
  }
  return 0;
}

#ifndef SHT_GNU_versym
#define SHT_GNU_versym 0x6fffffff
#endif
#ifndef SHT_GNU_verneed
#define SHT_GNU_verneed 0x6ffffffe
#endif

static const Elf64_Shdr *so_find_section_type(so_module *mod, Elf64_Word type,
                                               size_t *index_out) {
  const Elf64_Shdr *found = NULL;
  if (!mod || !mod->elf_hdr || !mod->sec_hdr || !mod->shstrtab)
    return NULL;
  for (size_t i = 0; i < mod->elf_hdr->e_shnum; ++i) {
    const Elf64_Shdr *section = &mod->sec_hdr[i];
    if (section->sh_type != type)
      continue;
    if (found)
      return NULL;
    found = section;
    if (index_out)
      *index_out = i;
  }
  return found;
}

static const Elf64_Shdr *so_find_section_name(so_module *mod, const char *name,
                                               size_t *index_out) {
  if (!mod || !mod->elf_hdr || !mod->sec_hdr || !mod->shstrtab || !name)
    return NULL;
  for (size_t i = 0; i < mod->elf_hdr->e_shnum; ++i) {
    if (strcmp(mod->shstrtab + mod->sec_hdr[i].sh_name, name) == 0) {
      if (index_out)
        *index_out = i;
      return &mod->sec_hdr[i];
    }
  }
  return NULL;
}

static int so_copy_dynstr(char *dst, size_t capacity, const char *dynstr,
                          size_t dynstr_size, Elf64_Word offset) {
  const char *start;
  const char *end;
  size_t length;
  if (!dst || capacity == 0 || !dynstr || offset >= dynstr_size)
    return -1;
  start = dynstr + offset;
  end = memchr(start, '\0', dynstr_size - offset);
  if (!end)
    return -1;
  length = (size_t)(end - start);
  if (length >= capacity)
    return -1;
  memcpy(dst, start, length + 1);
  return 0;
}

/* Return 0 for an unversioned symbol, 1 for a required version, or -1 for
 * malformed GNU version metadata. This runs before so_free_temp(). */
static int so_get_required_symbol_version(so_module *mod, size_t symbol_index,
                                          char *soname, size_t soname_capacity,
                                          char *version, size_t version_capacity) {
  size_t dynsym_index = 0, dynstr_index = 0;
  const Elf64_Shdr *dynsym;
  const Elf64_Shdr *dynstr_section;
  const Elf64_Shdr *versym_section;
  const Elf64_Shdr *verneed_section;
  const Elf64_Versym *versyms;
  const char *dynstr;
  size_t dynstr_size, offset = 0, entry_count;
  unsigned int version_index;
  int matched = 0, saw_versym = 0, saw_verneed = 0;
  char found_soname[256], found_version[256];

  if (!mod || !mod->so_base || !mod->elf_hdr || !mod->sec_hdr ||
      !mod->shstrtab || symbol_index >= (size_t)mod->num_syms)
    return -1;
  for (size_t i = 0; i < mod->elf_hdr->e_shnum; ++i) {
    if (mod->sec_hdr[i].sh_type == SHT_GNU_versym) saw_versym++;
    if (mod->sec_hdr[i].sh_type == SHT_GNU_verneed) saw_verneed++;
  }
  if (saw_versym == 0)
    return 0;
  if (saw_versym != 1 || saw_verneed > 1)
    return -1;
  dynsym = so_find_section_name(mod, ".dynsym", &dynsym_index);
  dynstr_section = so_find_section_name(mod, ".dynstr", &dynstr_index);
  versym_section = so_find_section_type(mod, SHT_GNU_versym, NULL);
  verneed_section = so_find_section_type(mod, SHT_GNU_verneed, NULL);
  if (!dynsym || !dynstr_section || !versym_section ||
      dynsym->sh_type != SHT_DYNSYM || dynsym->sh_link != dynstr_index ||
      versym_section->sh_link != dynsym_index ||
      versym_section->sh_entsize != sizeof(Elf64_Versym) ||
      versym_section->sh_size != (uint64_t)mod->num_syms * sizeof(Elf64_Versym) ||
      versym_section->sh_offset > mod->so_size ||
      versym_section->sh_size > mod->so_size - versym_section->sh_offset)
    return -1;

  versyms = (const Elf64_Versym *)((const unsigned char *)mod->so_base +
                                   versym_section->sh_offset);
  version_index = (unsigned int)(versyms[symbol_index] & 0x7fffu);
  if (version_index <= 1)
    return 0;
  if (!verneed_section || verneed_section->sh_link != dynstr_index ||
      verneed_section->sh_offset > mod->so_size ||
      verneed_section->sh_size > mod->so_size - verneed_section->sh_offset ||
      dynstr_section->sh_offset > mod->so_size ||
      dynstr_section->sh_size > mod->so_size - dynstr_section->sh_offset)
    return -1;

  dynstr_size = (size_t)dynstr_section->sh_size;
  dynstr = (const char *)mod->so_base + dynstr_section->sh_offset;
  entry_count = verneed_section->sh_info;
  if (entry_count == 0 ||
      entry_count > verneed_section->sh_size / sizeof(Elf64_Verneed))
    return -1;

  for (size_t i = 0; i < entry_count; ++i) {
    const Elf64_Verneed *need;
    size_t aux_offset;
    if (offset > verneed_section->sh_size ||
        sizeof(Elf64_Verneed) > verneed_section->sh_size - offset)
      return -1;
    need = (const Elf64_Verneed *)((const unsigned char *)mod->so_base +
                                   verneed_section->sh_offset + offset);
    if (need->vn_version != VER_NEED_CURRENT || need->vn_cnt == 0 ||
        need->vn_aux < sizeof(Elf64_Verneed) ||
        need->vn_aux > verneed_section->sh_size - offset)
      return -1;
    aux_offset = offset + need->vn_aux;
    for (size_t j = 0; j < need->vn_cnt; ++j) {
      const Elf64_Vernaux *aux;
      if (aux_offset > verneed_section->sh_size ||
          sizeof(Elf64_Vernaux) > verneed_section->sh_size - aux_offset)
        return -1;
      aux = (const Elf64_Vernaux *)((const unsigned char *)mod->so_base +
                                    verneed_section->sh_offset + aux_offset);
      if ((aux->vna_other & 0x7fffu) == version_index) {
        char candidate_soname[256], candidate_version[256];
        if (so_copy_dynstr(candidate_soname, sizeof(candidate_soname), dynstr,
                           dynstr_size, need->vn_file) != 0 ||
            so_copy_dynstr(candidate_version, sizeof(candidate_version), dynstr,
                           dynstr_size, aux->vna_name) != 0)
          return -1;
        if (matched && (strcmp(found_soname, candidate_soname) != 0 ||
                        strcmp(found_version, candidate_version) != 0))
          return -1;
        memcpy(found_soname, candidate_soname, strlen(candidate_soname) + 1);
        memcpy(found_version, candidate_version, strlen(candidate_version) + 1);
        matched = 1;
      }
      if (j + 1 < need->vn_cnt) {
        if (aux->vna_next < sizeof(Elf64_Vernaux) ||
            aux->vna_next > verneed_section->sh_size - aux_offset)
          return -1;
        aux_offset += aux->vna_next;
      }
    }
    if (i + 1 < entry_count) {
      if (need->vn_next < sizeof(Elf64_Verneed) ||
          need->vn_next > verneed_section->sh_size - offset)
        return -1;
      offset += need->vn_next;
    }
  }
  if (!matched || !soname || !version ||
      strlen(found_soname) >= soname_capacity ||
      strlen(found_version) >= version_capacity)
    return -1;
  memcpy(soname, found_soname, strlen(found_soname) + 1);
  memcpy(version, found_version, strlen(found_version) + 1);
  return 1;
}

static uintptr_t so_resolve_symbol(so_module *mod, DynLibFunction *funcs, int num_funcs, const char *name) {
  // The import table takes priority over module exports: the C++ runtime
  // donor (the APK's libopenal.so) exports the full OpenAL API alongside
  // its statically-linked libc++, and the AL calls must go to the native
  // openal-soft from the table. Everything not in the table (std::, __cxa_,
  // RTTI data) falls through to the donor's exports.
  for (int k = 0; k < num_funcs; k++) {
    if (funcs[k].symbol && strcmp(name, funcs[k].symbol) == 0)
      return funcs[k].func;
  }

  for (so_module *m = so_list; m; m = m->next) {
    if (m == mod)
      continue;
    const uintptr_t addr = so_lookup_export(m, name);
    if (addr)
      return addr;
  }

  return 0;
}

static uintptr_t so_resolve_versioned_symbol(
    so_module *mod, DynLibFunction *funcs, int num_funcs,
    const DynLibVersionFunction *versioned_funcs, size_t num_versioned_funcs,
    const char *name, size_t symbol_index, int *metadata_error) {
  char soname[256], version[256];
  const int version_result = so_get_required_symbol_version(
      mod, symbol_index, soname, sizeof(soname), version, sizeof(version));
  if (version_result < 0) {
    if (metadata_error) *metadata_error = 1;
    debugPrintf("%s: malformed GNU version metadata for import %s\n", mod->name, name);
    return 0;
  }
  if (version_result == 0)
    return so_resolve_symbol(mod, funcs, num_funcs, name);

  for (size_t i = 0; i < num_versioned_funcs; ++i) {
    const DynLibVersionFunction *provider = &versioned_funcs[i];
    if (provider->symbol && provider->soname && provider->version &&
        provider->func && strcmp(name, provider->symbol) == 0 &&
        strcmp(soname, provider->soname) == 0 &&
        strcmp(version, provider->version) == 0)
      return provider->func;
  }
  debugPrintf("%s: no exact provider for %s@%s from %s\n",
              mod->name, name, version, soname);
  return 0;
}

int so_resolve_versioned(so_module *mod, DynLibFunction *funcs, int num_funcs,
                         const DynLibVersionFunction *versioned_funcs,
                         size_t num_versioned_funcs,
                         int taint_missing_imports) {
  int missing = 0;
  int resolved_abs64 = 0;
  int metadata_error = 0;
  if (!mod || !mod->elf_hdr || !mod->syms || !mod->dynstrtab ||
      num_funcs < 0 || (num_funcs > 0 && !funcs) ||
      (num_versioned_funcs > 0 && !versioned_funcs))
    return -1;
  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    char *sh_name = mod->shstrtab + mod->sec_hdr[i].sh_name;
    if (strcmp(sh_name, ".rela.dyn") == 0 || strcmp(sh_name, ".rela.plt") == 0) {
      Elf64_Rela *rels = (Elf64_Rela *)((uintptr_t)mod->load_base + mod->sec_hdr[i].sh_addr);
      for (size_t j = 0; j < mod->sec_hdr[i].sh_size / sizeof(Elf64_Rela); j++) {
        uintptr_t *ptr = (uintptr_t *)((uintptr_t)mod->load_base + rels[j].r_offset);
        Elf64_Sym *sym = &mod->syms[ELF64_R_SYM(rels[j].r_info)];

        int type = ELF64_R_TYPE(rels[j].r_info);
        switch (type) {
          case R_AARCH64_ABS64:
          case R_AARCH64_GLOB_DAT:
          case R_AARCH64_JUMP_SLOT:
          {
            if (sym->st_shndx == SHN_UNDEF) {
              char *name = mod->dynstrtab + sym->st_name;
              const size_t symbol_index = (size_t)ELF64_R_SYM(rels[j].r_info);
              uintptr_t addr = so_resolve_versioned_symbol(
                  mod, funcs, num_funcs, versioned_funcs, num_versioned_funcs,
                  name, symbol_index, &metadata_error);
              if (addr) {
                *ptr = addr + rels[j].r_addend;
                if (type == R_AARCH64_ABS64)
                  resolved_abs64++;
              } else if (ELF64_ST_BIND(sym->st_info) == STB_WEAK) {
                *ptr = (uintptr_t)rels[j].r_addend;
              } else {
                missing++;
                debugPrintf("%s: unresolved import (name/version mismatch or missing provider): %s\n",
                            mod->name, name);
                // make it crash in an obvious location for debugging
                if (taint_missing_imports)
                  *ptr = rels[j].r_offset;
              }
            }

            break;
          }

          default:
            break;
        }
      }
    }
  }

  if (missing)
    debugPrintf("%s: %d unresolved imports\n", mod->name, missing);
  if (resolved_abs64)
    debugPrintf("%s: resolved %d ABS64 imports\n", mod->name, resolved_abs64);

  if (metadata_error)
    return -2;
  return missing;
}

int so_resolve(so_module *mod, DynLibFunction *funcs, int num_funcs,
               int taint_missing_imports) {
  return so_resolve_versioned(mod, funcs, num_funcs, NULL, 0,
                              taint_missing_imports);
}

int so_execute_init_array(so_module *mod) {
  if (!mod || !mod->so_base || !mod->elf_hdr || !mod->sec_hdr || !mod->shstrtab)
    return -1;
  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    char *sh_name = mod->shstrtab + mod->sec_hdr[i].sh_name;
    if (strcmp(sh_name, ".init_array") == 0) {
      void (**init_array)(void) = (void *)((uintptr_t)mod->load_virtbase + mod->sec_hdr[i].sh_addr);
      const size_t n = mod->sec_hdr[i].sh_size / sizeof(uintptr_t);
      debugPrintf("%s: .init_array has %u entries\n", mod->name, (u32)n);
      for (size_t j = 0; j < n; j++) {
        // bionic skips both the 0 and -1 placeholder slots some objects emit
        const uintptr_t fn = (uintptr_t)init_array[j];
        if (fn != 0 && fn != (uintptr_t)-1) {
          if ((j & 63u) == 0)
            debugPrintf("  init[%u] off=%p\n", (u32)j, (void *)(fn - (uintptr_t)mod->load_virtbase));
          ((void (*)(void))fn)();
        }
      }
      debugPrintf("%s: .init_array done\n", mod->name);
    }
  }
  return 0;
}

int so_execute_fini_array(so_module *mod) {
  if (!mod || !mod->so_base || !mod->elf_hdr || !mod->sec_hdr || !mod->shstrtab)
    return -1;
  for (int i = 0; i < mod->elf_hdr->e_shnum; i++) {
    char *sh_name = mod->shstrtab + mod->sec_hdr[i].sh_name;
    if (strcmp(sh_name, ".fini_array") == 0) {
      void (**fini_array)(void) = (void *)((uintptr_t)mod->load_virtbase + mod->sec_hdr[i].sh_addr);
      const size_t n = mod->sec_hdr[i].sh_size / sizeof(uintptr_t);
      debugPrintf("%s: .fini_array has %u entries\n", mod->name, (u32)n);
      for (size_t j = n; j > 0; ) {
        --j;
        const uintptr_t fn = (uintptr_t)fini_array[j];
        if (fn != 0 && fn != (uintptr_t)-1)
          ((void (*)(void))fn)();
      }
      debugPrintf("%s: .fini_array done\n", mod->name);
    }
  }
  return 0;
}

uintptr_t so_find_addr(so_module *mod, const char *symbol) {
  for (int i = 0; i < mod->num_syms; i++) {
    char *name = mod->dynstrtab + mod->syms[i].st_name;
    if (strcmp(name, symbol) == 0)
      return (uintptr_t)mod->load_base + mod->syms[i].st_value;
  }

  fatal_error("Error: could not find symbol:\n%s\n", symbol);
  return 0;
}

uintptr_t so_find_addr_rx(so_module *mod, const char *symbol) {
  const uintptr_t addr = so_try_find_addr_rx(mod, symbol);
  if (!addr)
    fatal_error("Error: could not find symbol:\n%s\n", symbol);
  return addr;
}

uintptr_t so_try_find_addr_rx(so_module *mod, const char *symbol) {
  for (int i = 0; i < mod->num_syms; i++) {
    // skip undefined symbols (SHN_UNDEF): a module's IMPORTS appear in its
    // dynsym with st_value 0, which would resolve to the module base and look
    // like a real export. dlsym(glGetString) hit exactly this (the engine
    // imports GL, so it matched at libcri_ware+0 and jumped into garbage).
    if (mod->syms[i].st_shndx == 0)
      continue;
    char *name = mod->dynstrtab + mod->syms[i].st_name;
    if (strcmp(name, symbol) == 0)
      return (uintptr_t)mod->load_virtbase + mod->syms[i].st_value;
  }
  return 0;
}

DynLibFunction *so_find_import(DynLibFunction *funcs, int num_funcs, const char *name) {
  for (int i = 0; i < num_funcs; ++i)
    if (!strcmp(funcs[i].symbol, name))
      return &funcs[i];
  return NULL;
}

// --- module lookup helpers (fake dlopen/dlsym/dladdr) ----------------------

so_module *so_module_list(void) {
  return so_list;
}

static const char *so_path_basename(const char *path) {
  const char *base = path;
  for (const char *p = path; *p != '\0'; ++p)
    if (*p == '/' || *p == '\\')
      base = p + 1;
  return base;
}

so_module *so_find_module_by_name(const char *name) {
  if (!name)
    return NULL;
  const char *requested_base = so_path_basename(name);
  for (so_module *m = so_list; m; m = m->next) {
    // so_load stores the provided filename, while Bionic may request either
    // that full path or only the APK library's soname. Match basenames exactly
    // rather than accepting an unsafe arbitrary substring.
    if (!strcmp(m->name, name) ||
        !strcmp(so_path_basename(m->name), requested_base))
      return m;
  }
  return NULL;
}

so_module *so_find_module_by_addr(const void *addr) {
  const uintptr_t a = (uintptr_t)addr;
  for (so_module *m = so_list; m; m = m->next) {
    const uintptr_t base = (uintptr_t)m->load_virtbase;
    if (a >= base && a < base + m->load_size)
      return m;
  }
  return NULL;
}

uintptr_t so_find_export_global(so_module *mod, const char *symbol) {
  if (mod)
    return so_try_find_addr_rx(mod, symbol);
  for (so_module *m = so_list; m; m = m->next) {
    const uintptr_t addr = so_try_find_addr_rx(m, symbol);
    if (addr)
      return addr;
  }
  return 0;
}

int so_unload(so_module *mod) {
  if (!mod || mod->load_base == NULL || mod->load_memrv == NULL)
    return -1;

  if (mod->so_base) {
    // someone forgot to free the temp data
    so_free_temp(mod);
  }

  if (mod->num_code_maps > 0) {
    // Roll back in reverse creation order; retain failed records for retry.
    while (mod->num_code_maps > 0) {
      const int i = mod->num_code_maps - 1;
      if (mod->code_maps[i].mapped) {
        const Result rc = svcControlCodeMemory(mod->code_maps[i].handle,
            mod->code_maps[i].slave ? CodeMapOperation_UnmapSlave : CodeMapOperation_UnmapOwner,
            mod->code_maps[i].dst, mod->code_maps[i].size, Perm_None);
        if (R_FAILED(rc)) return -2;
        mod->code_maps[i].mapped = 0;
      }
      const Result close_rc = svcCloseHandle(mod->code_maps[i].handle);
      if (R_FAILED(close_rc)) return -2;
      mod->num_code_maps--;
    }
  } else if (mod->process_code_mapped) {
    const Result rc = svcUnmapProcessCodeMemory(own_proc_handle(),
        (u64)mod->load_virtbase, (u64)mod->load_base, mod->load_size);
    if (R_FAILED(rc)) return -2;
    mod->process_code_mapped = 0;
  }

  // release virtual address range
  virtmemLock();
  virtmemRemoveReservation(mod->load_memrv);
  virtmemUnlock();

  // remove from list
  if (so_list == mod) {
    so_list = mod->next;
  } else {
    for (so_module *m = so_list; m; m = m->next) {
      if (m->next == mod) {
        m->next = mod->next;
        break;
      }
    }
  }

  if (mod->symtab_stashed) {
    free(mod->syms);
    free(mod->dynstrtab);
  }
  mod->syms = NULL;
  mod->num_syms = 0;
  mod->dynstrtab = NULL;
  mod->load_base = NULL;
  mod->load_virtbase = NULL;
  mod->load_memrv = NULL;
  mod->finalized = 0;
  mod->process_code_mapped = 0;
  mod->symtab_stashed = 0;

  return 0;
}

// matches the layout bionic/libunwind expect
struct so_dl_phdr_info {
  Elf64_Addr dlpi_addr;
  const char *dlpi_name;
  const Elf64_Phdr *dlpi_phdr;
  Elf64_Half dlpi_phnum;
};

// Render a /proc/self/maps-style listing of the loaded modules so the engine
// can locate libil2cpp's mapping when it resolves the il2cpp_* API by name.
int so_dump_maps(char *buf, int bufsz) {
  int n = 0;
  for (so_module *mod = so_list; mod && n < bufsz - 256; mod = mod->next) {
    uintptr_t start = (uintptr_t)mod->load_virtbase;
    uintptr_t end = start + mod->load_size;
    n += snprintf(buf + n, bufsz - n,
                  "%012lx-%012lx r-xp 00000000 00:01 2 /switch/xdive/%s\n",
                  (unsigned long)start, (unsigned long)end, mod->name);
  }
  return n;
}

int so_dl_iterate_phdr(int (*callback)(void *info, size_t size, void *data), void *data) {
  int ret = 0;
  static int log_n = 0;     // throttle: the native unwinder calls this constantly
  int dolog = log_n++ < 4;
  if (dolog) debugPrintf("dl_iterate_phdr: enumerating modules\n");
  for (so_module *mod = so_list; mod; mod = mod->next) {
    struct so_dl_phdr_info info;
    info.dlpi_addr = (Elf64_Addr)mod->load_virtbase;
    info.dlpi_name = mod->name;
    info.dlpi_phdr = mod->phdr; // link-time vaddrs + dlpi_addr = runtime
    info.dlpi_phnum = mod->phnum;
    if (dolog) debugPrintf("  dl_iterate_phdr: %s base=%p phnum=%d\n", mod->name, mod->load_virtbase, mod->phnum);
    ret = callback(&info, sizeof(info), data);
    if (ret)
      break;
  }
  return ret;
}
