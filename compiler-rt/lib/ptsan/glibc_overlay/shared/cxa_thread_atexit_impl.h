//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_CXA_THREAD_ATEXIT_IMPL_H
#define PTSAN_GLIBC_SHARED_CXA_THREAD_ATEXIT_IMPL_H
#include <libc-modules.h>
#include <libc-symbols.h>
#include <ldsodefs.h>
#include <stdint.h>

extern void *ptsan_dynamic_link_map(void *);
extern uintptr_t ptsan_get_address(const void *);

// Mirror glibc's main-map fallback before translating the pointer so its
// existing assignment to lm_cache stores a registered map in either case.
static struct link_map *ptsan_cxa_thread_link_map(ElfW(Addr) address) {
  struct link_map *map =
      _dl_find_dso_for_object(ptsan_get_address((const void *)address));
  if (map == NULL)
    map = GL(dl_ns)[LM_ID_BASE]._ns_loaded;
  return ptsan_dynamic_link_map(map);
}

#define _dl_find_dso_for_object(address) ptsan_cxa_thread_link_map(address)

#endif // PTSAN_GLIBC_SHARED_CXA_THREAD_ATEXIT_IMPL_H
