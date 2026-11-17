//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_LOADER_DL_MINIMAL_MALLOC_H
#define PTSAN_GLIBC_SHARED_LOADER_DL_MINIMAL_MALLOC_H
#include_next <dl-minimal-malloc.h>
#include <dl-new-hash.h>
#include <first-versions.h>

// Loader allocations keep native pointers even after public malloc is
// interposed. Use its existing direct libc lookup, as dl-mutex.c does.
static void *ptsan_loader_allocator(const char *name, const char *version,
                                    unsigned int version_hash) {
  struct link_map *map = GL(dl_ns)[LM_ID_BASE].libc_map;
  const ElfW(Sym) *sym =
      _dl_lookup_direct(map, name, _dl_new_hash(name), version, version_hash);
  assert(sym != NULL);
  return DL_SYMBOL_ADDRESS(map, sym);
}
void __rtld_malloc_init_real(struct link_map *main_map) {
#define PTSAN_ALLOCATOR(name)                                                  \
  __rtld_##name = ptsan_loader_allocator(                                      \
      "__libc_" #name, FIRST_VERSION_libc___libc_##name##_STRING,              \
      FIRST_VERSION_libc___libc_##name##_HASH)
  PTSAN_ALLOCATOR(malloc);
  PTSAN_ALLOCATOR(calloc);
  PTSAN_ALLOCATOR(realloc);
  PTSAN_ALLOCATOR(free);
#undef PTSAN_ALLOCATOR
}
#define __rtld_malloc_init_real(map) ptsan_unused_malloc_init_real(map)

#endif // PTSAN_GLIBC_SHARED_LOADER_DL_MINIMAL_MALLOC_H
