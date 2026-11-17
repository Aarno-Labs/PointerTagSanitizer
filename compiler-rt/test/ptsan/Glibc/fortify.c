// REQUIRES: glibc-static
// RUN: %glibc_cc -fno-builtin -D_FORTIFY_SOURCE=2 %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 3 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 4 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 5 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 6 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not --crash %run %t a 2>&1 | FileCheck %s --check-prefix=FORTIFY
// RUN: not --crash %run %t b 2>&1 | FileCheck %s --check-prefix=FORTIFY
// RUN: not --crash %run %t c 2>&1 | FileCheck %s --check-prefix=FORTIFY
// RUN: not --crash %run %t d 2>&1 | FileCheck %s --check-prefix=FORTIFY

// FORTIFY: buffer overflow detected
// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <string.h>

// Compile with -fno-builtin so direct boundary calls survive optimization.
extern void *copy(void *, const void *, size_t, size_t) asm("__memcpy_chk");
extern void *move(void *, const void *, size_t, size_t) asm("__memmove_chk");
extern void *pcopy(void *, const void *, size_t, size_t) asm("__mempcpy_chk");
extern void *fill(void *, int, size_t, size_t) asm("__memset_chk");
static void *volatile result;
static volatile size_t length = 4;

static void check_pointer(const void *actual, const void *expected) {
  assert(actual == expected && get_id(actual) == get_id(expected));
}

int main(int argc, char **argv) {
  char source[4] = "abc", dest[16] = {0};
  if (argc > 1) {
    switch (argv[1][0]) {
    case '1': result = copy(dest, source, 5, sizeof(dest)); break;
    case '2': result = copy(dest + 14, source, 4, (size_t)-1); break;
    case '3': result = move(dest + 14, source, 4, (size_t)-1); break;
    case '4': result = fill(dest + 14, 0, 4, (size_t)-1); break;
    case '5': result = pcopy(dest, source, 5, sizeof(dest)); break;
    case '6': *(char *)pcopy(source, "abc", 4, 4) = '!'; break;
    case 'a': result = copy(dest, source, 4, 3); break;
    case 'b': result = move(dest, source, 4, 3); break;
    case 'c': result = pcopy(dest, source, 4, 3); break;
    case 'd': result = fill(dest, 0, 4, 3); break;
    default: return 2;
    }
    return 0;
  }
  check_pointer(copy(dest, source, 4, 16), dest);
  assert(strcmp(dest, source) == 0);
  check_pointer(move(dest + 1, dest, 4, 15), dest + 1);
  assert(strcmp(dest, "aabc") == 0);
  check_pointer(pcopy(dest + 2, source, 4, 14), dest + 6);
  assert(strcmp(dest + 2, source) == 0);
  check_pointer(fill(dest, 'x', 3, 16), dest);
  assert(memcmp(dest, "xxx", 3) == 0);
  check_pointer(copy(dest + 16, source + 4, 0, 0), dest + 16);
  check_pointer(move(dest + 16, source + 4, 0, 0), dest + 16);
  check_pointer(pcopy(dest + 16, source + 4, 0, 0), dest + 16);
  check_pointer(fill(dest + 16, 0, 0, 0), dest + 16);

  // System headers generate real fortified calls for a dynamic byte count.
  check_pointer(memcpy(dest, source, length), dest);
  check_pointer(memmove(dest + 1, dest, length), dest + 1);
  check_pointer(mempcpy(dest + 2, source, length), dest + 6);
  check_pointer(memset(dest, 0, length), dest);
  assert(dest[0] == 0 && dest[3] == 0);
  return 0;
}
