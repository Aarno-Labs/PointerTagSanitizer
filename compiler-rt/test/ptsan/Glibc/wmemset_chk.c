// REQUIRES: glibc-instrumented
// RUN: %glibc_cc -fno-builtin -D_FORTIFY_SOURCE=2 %s -o %t
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not --crash %run %t 2 2>&1 | FileCheck %s --check-prefix=FORTIFY
// RUN: not --crash %run %t 3 2>&1 | FileCheck %s --check-prefix=FORTIFY

// BAD: Found bad
// FORTIFY: buffer overflow detected

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <wchar.h>

extern wchar_t *fill(wchar_t *, wchar_t, size_t, size_t) asm("__wmemset_chk");
static wchar_t *volatile result;
static volatile size_t count = 3;

static void check_pointer(const void *actual, const void *expected) {
  assert(actual == expected && get_id(actual) == get_id(expected));
}

int main(int argc, char **argv) {
  wchar_t *dest = malloc(4 * sizeof(wchar_t));
  assert(dest);
  if (argc > 1) {
    switch (argv[1][0]) {
    case '1':
      result = fill(dest + 2, L'x', 3, (size_t)-1);
      break;
    case '2':
      result = fill(dest, L'x', 3, 2);
      break;
    case '3': {
      wchar_t small[2];
      result = wmemset(small, L'x', count);
      break;
    }
    default:
      return 2;
    }
    return 0;
  }

  check_pointer(fill(dest, L'x', 3, 4), dest);
  assert(dest[0] == L'x' && dest[2] == L'x');
  check_pointer(fill(dest + 4, L'x', 0, 0), dest + 4);
  wchar_t local[4];
  check_pointer(wmemset(local, L'y', count), local);
  assert(local[0] == L'y' && local[2] == L'y');
  free(dest);
  return 0;
}
