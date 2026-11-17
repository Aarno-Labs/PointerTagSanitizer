// REQUIRES: glibc-static
// REQUIRES: glibc-strict
// RUN: %glibc_cc -mllvm -ptsan-randomize-ids=0 %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: env GLIBC_TUNABLES=glibc.pthread.mutex_spin_count=23:glibc.pthread.stack_cache_size=33554432:glibc.cpu.hwcaps=-AVX2:glibc.malloc.perturb=73 %run %t
// RUN: not env GLIBC_TUNABLES=glibc.pthread.mutex_spin_count=23:glibc.pthread.stack_cache_size=33554432:glibc.cpu.hwcaps=-AVX2:glibc.malloc.perturb=73 %run %t stale 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include <assert.h>
#include <link.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include "ptsan_test_interface.h"

extern struct { int spin_count; } __mutex_aconf;
extern size_t __nptl_stack_cache_maxsize;
extern size_t _dl_stack_cache_actsize;
static _Thread_local int value = 37;
static int *borrowed;

static int visit(struct dl_phdr_info *info, size_t size, void *data) {
  if (!info->dlpi_tls_modid)
    return 0;
  uintptr_t base = ptsan_get_address(info->dlpi_tls_data);
  uintptr_t offset = ptsan_get_address(&value) - base;
  borrowed = (int *)((char *)info->dlpi_tls_data + offset);
  assert(*borrowed == 37);
  *borrowed = 42;
  assert(value == 42);
  return 1;
}

static void *worker(void *arg) {
  assert(dl_iterate_phdr(visit, NULL) == 1);
  return NULL;
}

int main(int argc, char **argv) {
  assert(__mutex_aconf.spin_count == 23);
  // Use a nondefault limit large enough to retain the worker stack.
  assert(__nptl_stack_cache_maxsize == 33554432);
#ifdef PTSAN_TEST_32_BIT_IDS
  void *p = malloc(16);
  assert(get_id(p) && !(get_id(p) & UINT32_C(0x80000000)));
  free(p);
#endif
  assert(dl_iterate_phdr(visit, NULL) == 1);
  pthread_t thread;
  assert(pthread_create(&thread, NULL, worker, NULL) == 0);
  assert(pthread_join(thread, NULL) == 0);
  assert(_dl_stack_cache_actsize > 0);
  if (argc > 1)
    return *(volatile int *)borrowed;
  return 0;
}
