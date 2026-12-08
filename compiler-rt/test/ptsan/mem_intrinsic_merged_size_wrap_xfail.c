//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// XFAIL: *
// RUN: %clang_ptsan -O2 -o %t %s
// RUN: %run %t
// RUN: not %run %t trigger > %t.out 2>&1
// RUN: %clang_ptsan_id32 -O2 -o %t.id32 %s
// RUN: %run %t.id32
// RUN: not %run %t.id32 trigger > %t.id32.out 2>&1
// RUN: FileCheck %s --check-prefix=ID16 < %t.out
// RUN: FileCheck %s --check-prefix=ID32 < %t.id32.out

// At -O2, the loop becomes four memsets at offsets 0 through 3. PTSan merges
// their checks into a range of size len + 3. With argc == 2, len is SIZE_MAX-2,
// so that size wraps to zero and the compiler check is skipped. The memset
// interceptor still reports "Found bad write access"; require a compiler check
// report here so the test remains XFAIL until the merge is fixed.
// ID16: Found bad {{RANGE|COMPOUND}} access
// ID32: Found bad {{RANGE|COMPOUND}} access

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

__attribute__((noinline)) static void clear_four(char *p, size_t len,
                                                 volatile int *tick) {
  for (int i = 0; i < 4; ++i) {
    memset(p + i, 0, len);
    *tick = i;
  }
}

int main(int argc, char **argv) {
  char *p = malloc(64);
  assert(p);
  volatile int tick = 0;
  if (argc > 1)
    clear_four(p, (size_t)argc - 5, &tick);
  free(p);
  return 0;
}
