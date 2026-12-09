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

// Each image owns its local initializer table; runtime phases span both images.
#include "../../ptsan_instrumented_libc_abi.h"
extern const struct ptsan_global_initializer __start_ptsan_global_init[]
    __attribute__((visibility("hidden")));
extern const struct ptsan_global_initializer __stop_ptsan_global_init[]
    __attribute__((visibility("hidden")));
extern const char __start_ptsan_signal_entries[]
    __attribute__((visibility("hidden")));
extern const char __stop_ptsan_signal_entries[]
    __attribute__((visibility("hidden")));
extern void ptsan_register_signal_entries(const void *, const void *);
extern void ptsan_dynamic_initialize(void (*)(int), void *(*)(const char *),
                                     __typeof(__clone_internal) *,
                                     __typeof(__syscall_cancel_arch) *,
                                     const struct dl_phdr_info *);
extern void ptsan_dynamic_set_kernel_pointers(void *, void *);
extern void *ptsan_dynamic_loader_globals(void *, size_t, void *, size_t);
extern void ptsan_dynamic_register_link_map(void *, size_t);
static void *ptsan_rtld_proxy;
// Keep the checked body out of the native entry before instrumentation.
static void ptsan_checked_early_init(_Bool) __attribute__((noinline));

__attribute__((disable_sanitizer_instrumentation, noinline)) static void
ptsan_libc_globals(int phase) {
  for (const struct ptsan_global_initializer *p = __start_ptsan_global_init;
       p != __stop_ptsan_global_init; ++p) {
    if (phase == 0)
      p->externs();
    if (phase == 1)
      p->tags();
    if (phase == 2)
      p->pointers();
  }
  if (phase == 2) {
    ptsan_rtld_proxy = ptsan_dynamic_loader_globals(
        &_rtld_global, sizeof(_rtld_global), (void *)&_rtld_global_ro,
        sizeof(_rtld_global_ro));
    for (struct link_map *map = GL(dl_ns)[LM_ID_BASE]._ns_loaded; map;
         map = map->l_next)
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
  // The main namespace's libc map exists before TLS and remains loaded.
  const struct link_map *libc_map = GL(dl_ns)[LM_ID_BASE].libc_map;
  struct dl_phdr_info libc_info = {
      .dlpi_addr = libc_map->l_addr,
      .dlpi_phdr = libc_map->l_phdr,
      .dlpi_phnum = libc_map->l_phnum,
  };
  ptsan_dynamic_initialize(ptsan_libc_globals, ptsan_libc_native_lookup,
                           __clone_internal, __syscall_cancel_arch, &libc_info);
  ptsan_register_signal_entries(__start_ptsan_signal_entries,
                                __stop_ptsan_signal_entries);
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
