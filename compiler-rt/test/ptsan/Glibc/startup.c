// REQUIRES: glibc-static
// RUN: %glibc_cc %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t bad 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static volatile int global = 42;
static _Thread_local int local = 17;
static int initialized;

__attribute__((constructor)) static void ctor(void) {
  initialized = global + local;
}

static void at_exit(void) {
  assert(initialized == 59 && local == 17);
}

int main(int argc, char **argv) {
  volatile int stack = initialized;
  assert(stack == 59 && atexit(at_exit) == 0);
  char *data = malloc(8);
  assert(data);
  memset(data, 0, 8);
  memfrob(data, argc > 1 ? 9 : 8);
  assert(data[7] == 42);
  free(data);
  return 0;
}
