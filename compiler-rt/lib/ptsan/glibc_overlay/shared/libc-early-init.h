//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_LIBC_EARLY_INIT_H
#define PTSAN_GLIBC_SHARED_LIBC_EARLY_INIT_H
#include <ldsodefs.h>
#include_next <libc-early-init.h>

// dl-irel.h requires the ELF types and ElfW macro from ldsodefs.h.
#include <dl-irel.h>
#include <ptsan-main-thread.h>
#include <ptsan-tls.h>
#include <stdint.h>
#include <clone_internal.h>
#include <pthreadP.h>

#include "../../ptsan_instrumented_libc_abi.h"
extern void ptsan_register_signal_entries(const void *, const void *);
extern void ptsan_register_shared_constant_ranges(const struct dl_phdr_info *);
extern void ptsan_dynamic_initialize(void (*)(void), void *(*)(const char *),
                                     __typeof(__clone_internal) *,
                                     __typeof(__syscall_cancel_arch) *);
extern void ptsan_dynamic_set_kernel_pointers(void *, void *);
extern void *ptsan_dynamic_loader_globals(void *, size_t, void *, size_t);
extern void ptsan_dynamic_register_link_map(void *, size_t);
static void *ptsan_rtld_proxy;
// Keep the checked body out of the native entry before instrumentation.
static void ptsan_checked_early_init(_Bool) __attribute__((noinline));

// A link_map is the loader's record for one loaded file. Its program headers
// describe regions of that file. PT_NOTE identifies a region containing ELF
// notes. We can read our note in memory even if the file keeps both PTSan
// tables private. Return false if the file has no PTSan note (e.g. ld.so).
// This walk runs while tags are being set up and uses the loader's raw pointers.
__attribute__((disable_sanitizer_instrumentation, noinline)) static _Bool
ptsan_find_image_metadata(struct link_map *map, struct ptsan_image_metadata *image) {
  for (size_t i = 0; i < map->l_phnum; ++i) {
    const ElfW(Phdr) *phdr = &map->l_phdr[i];
    if (phdr->p_type != PT_NOTE) {
      continue;
    }
    // l_addr is the adjustment from link-time addresses to loaded addresses.
    uintptr_t cursor = map->l_addr + phdr->p_vaddr;
    uintptr_t end = cursor + phdr->p_filesz;
    while (end - cursor >= sizeof(ElfW(Nhdr))) {
      const ElfW(Nhdr) *header = (const ElfW(Nhdr) *)cursor;
      // The header gives byte counts. Skip padding to reach the next record.
      size_t name_size = ((size_t)header->n_namesz + 3) & ~(size_t)3;
      size_t desc_size = ((size_t)header->n_descsz + 3) & ~(size_t)3;
      size_t size = sizeof(*header) + name_size + desc_size;
      if (size > end - cursor) {
        break;
      }
      if (size == sizeof(struct ptsan_image_note) &&
          header->n_namesz == 10 && header->n_descsz == 32 &&
          header->n_type == PTSAN_IMAGE_NOTE_TYPE) {
        const struct ptsan_image_note *note = (const void *)cursor;
        const char name[] = "PTSAN-IMG";
        _Bool matches = 1;
        for (size_t j = 0; j < sizeof(name); ++j) {
          if (note->name[j] != name[j]) {
            matches = 0;
          }
        }
        if (matches) {
          image->init_begin = (const void *)(cursor + note->init_begin_offset);
          image->init_end = (const void *)(cursor + note->init_end_offset);
          image->signal_begin = (const void *)(cursor + note->signal_begin_offset);
          image->signal_end = (const void *)(cursor + note->signal_end_offset);
          return 1;
        }
      }
      cursor += size;
    }
  }
  return 0;
}

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_register_image_and_seed_externs(const struct link_map *map,
                                      const struct ptsan_image_metadata *image) {
  struct dl_phdr_info info = {
      .dlpi_addr = map->l_addr,
      .dlpi_phdr = map->l_phdr,
      .dlpi_phnum = map->l_phnum,
  };
  ptsan_register_shared_constant_ranges(&info);
  ptsan_register_signal_entries(image->signal_begin, image->signal_end);
  for (const struct ptsan_global_initializer *p = image->init_begin;
       p != image->init_end; ++p) {
    p->externs();
  }
}

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_assign_global_tags(const struct link_map *map,
                         const struct ptsan_image_metadata *image) {
  for (const struct ptsan_global_initializer *p = image->init_begin;
       p != image->init_end; ++p) {
    p->tags();
  }
}

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_replay_pointer_initializers(const struct link_map *map,
                                  const struct ptsan_image_metadata *image) {
  for (const struct ptsan_global_initializer *p = image->init_begin;
       p != image->init_end; ++p) {
    p->pointers();
  }
}

typedef void (*ptsan_image_visitor)(const struct link_map *,
                                    const struct ptsan_image_metadata *);

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_visit_image(struct link_map *map, ptsan_image_visitor visit) {
  struct ptsan_image_metadata image;
  if (ptsan_find_image_metadata(map, &image)) {
    visit(map, &image);
  }
}

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_for_each_startup_image(ptsan_image_visitor visit) {
  struct link_map *main_map = GL(dl_ns)[LM_ID_BASE]._ns_loaded;
  struct link_map *libc_map = GL(dl_ns)[LM_ID_BASE].libc_map;
  // Give the executable and libc first use of the fixed-size range table.
  // Other libraries can precede libc in the loader's list.
  ptsan_visit_image(main_map, visit);
  ptsan_visit_image(libc_map, visit);
  for (struct link_map *map = main_map->l_next; map; map = map->l_next) {
    if (map != libc_map) {
      ptsan_visit_image(map, visit);
    }
  }
}

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_startup_globals(void) {
  // A pointer such as p = &values[1] needs the tag assigned by the image
  // defining values, even when the image containing p is visited first.
  ptsan_for_each_startup_image(ptsan_register_image_and_seed_externs);
  ptsan_for_each_startup_image(ptsan_assign_global_tags);
  ptsan_for_each_startup_image(ptsan_replay_pointer_initializers);

  // The loader also owns objects that instrumented libc will access. Give
  // libc tagged pointers to those objects, including the maps it uses when
  // registering TLS destructors.
  ptsan_rtld_proxy = ptsan_dynamic_loader_globals(
      &_rtld_global, sizeof(_rtld_global), (void *)&_rtld_global_ro,
      sizeof(_rtld_global_ro));
  for (struct link_map *map = GL(dl_ns)[LM_ID_BASE]._ns_loaded; map;
       map = map->l_next) {
    ptsan_dynamic_register_link_map(map, sizeof(*map));
  }
}

// Runtime backends resolve within the startup libc and loader. This native
// lookup neither loads libraries nor changes the public dlsym/dlopen boundary.
__attribute__((disable_sanitizer_instrumentation, noinline)) static void *
ptsan_libc_native_lookup(const char *name) {
  // The loader's link_map is private. Identify its startup mapping by the
  // known native _rtld_global object, without searching the executable.
  struct link_map *loader = GL(dl_ns)[LM_ID_BASE]._ns_loaded;
  uintptr_t rtld = (uintptr_t)&_rtld_global;
  while (loader && !(loader->l_map_start <= rtld && rtld < loader->l_map_end))
    loader = loader->l_next;
  if (loader == NULL)
    return NULL;
  struct link_map *maps[] = {GL(dl_ns)[LM_ID_BASE].libc_map, loader};
  struct link_map *map = maps[0];
  struct r_scope_elem scope = {.r_list = maps, .r_nlist = 2};
  struct r_scope_elem *scopes[] = {&scope, NULL};
  const ElfW(Sym) *symbol = NULL;
  lookup_t result = GLRO(dl_lookup_symbol_x)(name, map, &symbol, scopes, NULL,
                                             0, DL_LOOKUP_RETURN_NEWEST, NULL);
  if (symbol == NULL)
    return NULL;
  ElfW(Addr) address = (ElfW(Addr))DL_SYMBOL_ADDRESS(result, symbol);
  if (ELFW(ST_TYPE)(symbol->st_info) == STT_GNU_IFUNC)
    address = elf_ifunc_invoke(address);
  return (void *)address;
}

__attribute__((disable_sanitizer_instrumentation, noinline)) void
__libc_early_init(_Bool initial) {
  // All startup images are mapped before the loader runs their constructors.
  ptsan_dynamic_initialize(ptsan_startup_globals, ptsan_libc_native_lookup,
                           __clone_internal, __syscall_cancel_arch);
  ptsan_dynamic_set_kernel_pointers(
      ptsan_glibc_init_main_thread(), ptsan_glibc_main_thread_robust_list());
  ptsan_checked_early_init(initial);
}
#define __libc_early_init ptsan_checked_early_init

#include <unistd.h>
#define MAIN_AUXVEC_DECL
#define MAIN_AUXVEC_PARAM
#include <libc_start_call_main.h>
#undef MAIN_AUXVEC_DECL
#undef MAIN_AUXVEC_PARAM
extern char **ptsan_dynamic_main_argv(void);
_Noreturn void ptsan_glibc_start_call_main(int (*main)(int, char **, char **),
                                           int argc, char **argv) {
  __libc_start_call_main(main, argc, ptsan_dynamic_main_argv());
}

// Only these three known native loader objects may recover their metadata.
__attribute__((disable_sanitizer_instrumentation, noinline)) pthread_mutex_t *
ptsan_dynamic_loader_lock(pthread_mutex_t *mutex) {
  if (mutex == &GL(dl_load_lock).mutex ||
      mutex == &GL(dl_load_write_lock).mutex ||
      mutex == &GL(dl_load_tls_lock).mutex)
    return (void *)((uintptr_t)ptsan_rtld_proxy +
                    ((uintptr_t)mutex - (uintptr_t)&_rtld_global));
  return mutex;
}

#endif // PTSAN_GLIBC_SHARED_LIBC_EARLY_INIT_H
