// REQUIRES: x86_64-target-arch
// XFAIL: *
// RUN: %clang_ptsan_plain -O2 -mllvm -ptsan-abort-on-error %s -o %t
// RUN: not %run %t 2>&1 | FileCheck %s

// CHECK: Found bad

// An intercepted free invalidates PTSan's bounds metadata. With normal
// allocator attributes, optimization can reuse a pre-free metadata load.

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include <stdlib.h>

int main(void) {
  char *pointer = calloc(8, 1);
  if (!pointer)
    return 2;
  pointer[0] = 42;
  pointer = realloc(pointer, 32);
  if (!pointer || pointer[0] != 42)
    return 3;
  free(pointer);
  return *(volatile char *)pointer;
}
