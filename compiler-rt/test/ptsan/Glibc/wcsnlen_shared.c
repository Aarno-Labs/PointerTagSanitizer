// REQUIRES: glibc-shared
// RUN: %glibc_cc -fno-builtin -O2 %s -o %t
// RUN: %run %t
// RUN: not %run %t bad 2>&1 | FileCheck %s --check-prefix=BAD
//
// Shared glibc's native wcsnlen IFUNC cannot scan a tagged pointer.
// BAD: Found bad
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static volatile size_t result;

int main(int argc, char **argv) {
  if (argc > 1 && argv[1][0] == 'b') {
    wchar_t *partial = malloc(sizeof(*partial) - 1);
    assert(partial);
    memset(partial, 0, sizeof(*partial) - 1);
    result = wcsnlen(partial, 1);
    free(partial);
    return 0;
  }

  wchar_t *text = malloc(4 * sizeof(*text));
  assert(text && get_id(text));
  text[0] = L'a';
  text[1] = L'b';
  text[2] = L'c';
  text[3] = L'\0';
  result = wcsnlen(text, 4);
  assert(result == 3);
  result = wcsnlen(text, 2);
  assert(result == 2);
  result = wcsnlen(text + 4, 0);
  assert(result == 0);
  free(text);
  return 0;
}
