// REQUIRES: glibc-static
// RUN: %glibc_cc -fno-builtin %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 3 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 4 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 5 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include <assert.h>
#include <locale.h>
#include <stdlib.h>
#include <strings.h>

extern int __strcasecmp(const char *, const char *);
extern int __strncasecmp(const char *, const char *, size_t);
extern int __strcasecmp_l(const char *, const char *, locale_t);
extern int __strncasecmp_l(const char *, const char *, size_t, locale_t);
static volatile int result;

int main(int argc, char **argv) {
  locale_t original = newlocale(LC_ALL_MASK, "C", NULL);
  assert(original);
  locale_t locale = duplocale(original);
  assert(locale);
  freelocale(original);
  char short_text[1] = {'a'};
  if (argc > 1) {
    switch (argv[1][0]) {
    case '1': result = strcasecmp(short_text, "aa"); break;
    case '2': result = strncasecmp("aa", short_text, 2); break;
    case '3': result = __strcasecmp_l(short_text, "aa", locale); break;
    case '4': result = __strncasecmp_l("aa", short_text, 2, locale); break;
    case '5': {
      locale_t invalid = (locale_t)malloc(1);
      assert(invalid);
      result = strcasecmp_l("a", "A", invalid);
      break;
    }
    default: return 2;
    }
    return 0;
  }
  locale_t saved = uselocale(locale);
  assert(saved);
  assert(strcasecmp("AbC", "abc") == 0);
  assert(__strcasecmp("a", "B") < 0);
  assert(strncasecmp("ABCx", "abcY", 3) == 0);
  assert(__strncasecmp("ABCx", "abcY", 4) < 0);
  assert(strcasecmp_l("AbC", "abc", locale) == 0);
  assert(__strcasecmp_l("b", "A", locale) > 0);
  assert(strncasecmp_l("ABCx", "abcY", 3, locale) == 0);
  assert(__strncasecmp_l("ABCx", "abcY", 4, locale) < 0);
  assert(strncasecmp(short_text + 1, short_text + 1, 0) == 0);
  assert(strncasecmp_l(short_text + 1, short_text + 1, 0, locale) == 0);
  assert(strncasecmp("a", "B", 100) < 0);
  assert(strcasecmp_l("\xff", "\xfe", locale) > 0);
  assert(uselocale(saved) == locale);
  freelocale(locale);
  assert(setlocale(LC_ALL, "C") != NULL);
  assert(strcasecmp("a", "A") == 0);
  return 0;
}
