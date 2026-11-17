// REQUIRES: glibc-static
// RUN: %glibc_cc -fno-builtin %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 3 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 4 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 5 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 6 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 7 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 8 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 9 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

extern size_t __wcslen(const wchar_t *);
extern wchar_t *__wcschr(const wchar_t *, wchar_t);
extern wchar_t *__wmemchr(const wchar_t *, wchar_t, size_t);
extern int __wcscmp(const wchar_t *, const wchar_t *);
extern int __wmemcmp(const wchar_t *, const wchar_t *, size_t);
extern wchar_t *__wmemset(wchar_t *, wchar_t, size_t);
static volatile uintptr_t result;

static void check_pointer(const void *actual, const void *expected) {
  assert(actual == expected && get_id(actual) == get_id(expected));
}

int main(int argc, char **argv) {
  wchar_t text[] = L"aba", dest[16], short_text[2] = {L'a', L'a'};
  if (argc > 1) {
    switch (argv[1][0]) {
    case '1': result = wcslen(short_text); break;
    case '2': result = (uintptr_t)wcschr(short_text, L'z'); break;
    case '3': result = (uintptr_t)wcsrchr(short_text, L'a'); break;
    case '4': result = (uintptr_t)__wmemchr(short_text, L'z', 3); break;
    case '5': result = __wcscmp(short_text, L"aa"); break;
    case '6': result = __wmemcmp(short_text, L"aaa", 3); break;
    case '7': result = (uintptr_t)__wmemset(short_text, 0, 3); break;
    case '8': result = (uintptr_t)wcscpy(short_text, text); break;
    case '9': {
      wchar_t *partial = malloc(sizeof(wchar_t) - 1);
      assert(partial);
      memset(partial, 0, sizeof(wchar_t) - 1);
      result = __wcslen(partial);
      break;
    }
    default: return 2;
    }
    return 0;
  }
  assert(wcslen(text) == 3 && __wcslen(text) == 3);
  assert(wcsnlen(text, 100) == 3 && wcsnlen(text, 2) == 2);
  check_pointer(wcscpy(dest, text), dest);
  assert(wcscmp(dest, text) == 0 && __wcscmp(L"a", L"b") < 0);
  assert(wcscmp(L"\x7fffffff", L"\xffffffff") > 0);
  check_pointer(wcschr(dest, L'b'), dest + 1);
  check_pointer(__wcschr(dest, L'\0'), dest + 3);
  check_pointer(wcsrchr(dest, L'a'), dest + 2);
  assert(wcschr(dest, L'z') == NULL && wcsrchr(dest, L'z') == NULL);
  check_pointer(wmemchr(short_text, L'a', 100), short_text);
  check_pointer(__wmemchr(text, L'\0', 4), text + 3);
  check_pointer(wmemcpy(dest, text, 4), dest);
  check_pointer(wmemmove(dest + 1, dest, 4), dest + 1);
  assert(wmemcmp(dest + 1, text, 4) == 0);
  assert(__wmemcmp(L"a", L"b", 1) < 0);
  check_pointer(wmemset(dest, 0x1234, 2), dest);
  assert(dest[0] == 0x1234 && dest[1] == 0x1234);
  check_pointer(__wmemset(dest, 0, 16), dest);
  check_pointer(wcsncpy(dest, text, 8), dest);
  assert(dest[3] == 0 && dest[7] == 0);
  assert(wmemchr(text + 4, L'a', 0) == NULL);
  assert(wmemcmp(text + 4, dest + 16, 0) == 0);
  check_pointer(wmemset(dest + 16, 0, 0), dest + 16);

  char narrow[16];
  assert(mbstowcs(dest, "abc", 16) == 3);
  assert(wcstombs(narrow, dest, 16) == 3);
  assert(strcmp(narrow, "abc") == 0);
  return 0;
}
