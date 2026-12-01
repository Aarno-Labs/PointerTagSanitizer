// REQUIRES: glibc-instrumented
// RUN: %glibc_cc -fno-builtin %s -o %t
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 3 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 4 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 5 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 6 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 7 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 8 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <wchar.h>

extern wchar_t *__wcsncpy_chk(wchar_t *, const wchar_t *, size_t, size_t);
extern wchar_t *__wcpncpy_chk(wchar_t *, const wchar_t *, size_t, size_t);
static volatile int comparison;

static void check_pointer(const void *actual, const void *expected) {
  assert(actual == expected && get_id(actual) == get_id(expected));
}

int main(int argc, char **argv) {
  wchar_t *source = malloc(4 * sizeof(wchar_t));
  wchar_t *dest = malloc(12 * sizeof(wchar_t));
  wchar_t *short_dest = malloc(2 * sizeof(wchar_t));
  assert(source && dest && short_dest);
  source[0] = L'a';
  source[1] = L'b';
  source[2] = L'c';
  source[3] = L'\0';
  short_dest[0] = L'a';
  short_dest[1] = L'b';

  if (argc > 1) {
    switch (argv[1][0]) {
    case '1':
      wcscpy(short_dest, source);
      break;
    case '2':
      wcpcpy(short_dest, source);
      break;
    case '3':
      wcpncpy(short_dest, source, 3);
      break;
    case '4':
      short_dest[1] = L'\0';
      wcscat(short_dest, source);
      break;
    case '5':
      short_dest[1] = L'\0';
      wcsncat(short_dest, source, 2);
      break;
    case '6':
      wcsncpy(short_dest, source, 3);
      break;
    case '7':
      comparison = wcsncmp(short_dest, source, 3);
      break;
    case '8':
      wcscpy(dest, short_dest);
      break;
    default:
      return 2;
    }
    return 0;
  }

  check_pointer(wcscpy(dest, source), dest);
  assert(wcscmp(dest, source) == 0);
  check_pointer(wcpcpy(dest, source), dest + 3);
  check_pointer(wcpncpy(dest, source, 6), dest + 3);
  assert(dest[4] == L'\0' && dest[5] == L'\0');
  check_pointer(wcpncpy(dest, source, 2), dest + 2);
  dest[0] = L'x';
  dest[1] = L'\0';
  check_pointer(wcscat(dest, source), dest);
  assert(wcscmp(dest, L"xabc") == 0);
  dest[1] = L'\0';
  check_pointer(wcsncat(dest, source, 2), dest);
  assert(wcscmp(dest, L"xab") == 0);
  check_pointer(wcsncpy(dest, source, 6), dest);
  assert(wcscmp(dest, source) == 0 && dest[5] == L'\0');
  assert(wcsncmp(source, L"abd", 2) == 0);
  assert(wcsncmp(source, L"abd", 3) < 0);
  assert(wcsncmp(source, source, 4) == 0);
  short_dest[0] = L'z';
  assert(wcsncmp(short_dest, source, 12) > 0);
  check_pointer(__wcsncpy_chk(dest, source, 6, 12), dest);
  check_pointer(__wcpncpy_chk(dest, source, 6, 12), dest + 3);
  check_pointer(wcpncpy(dest + 12, source, 0), dest + 12);
  check_pointer(wcsncpy(dest + 12, source, 0), dest + 12);
  assert(wcsncmp(dest + 12, source, 0) == 0);
  free(short_dest);
  free(dest);
  free(source);
  return 0;
}
