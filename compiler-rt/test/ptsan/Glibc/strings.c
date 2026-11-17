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
// RUN: not %run %t c 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t d 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t e 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t f 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not --crash %run %t a 2>&1 | FileCheck %s --check-prefix=ASSERT

// ASSERT: PTSan glibc assertion probe
// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern char *__stpcpy(char *, const char *);
extern char *__stpncpy(char *, const char *, size_t);
extern char *__strncat(char *, const char *, size_t);
extern size_t __strnlen(const char *, size_t);
extern void *__mempcpy(void *, const void *, size_t);
extern void *__memrchr(const void *, int, size_t);
extern void *__rawmemchr(const void *, int);

static void *volatile found;

static void check_pointer(const void *actual, const void *expected) {
  assert(actual == expected && get_id(actual) == get_id(expected));
}

int main(int argc, char **argv) {
  char source[4] = "aba";
  char dest[16] = {0};
  char exact[4];
  if (argc > 1) {
    // Searches store their results so pure-function calls cannot disappear.
    switch (argv[1][0]) {
    case '1': found = mempcpy(dest, source, sizeof(source) + 1); break;
    case '2': found = __mempcpy(dest + 14, source, sizeof(source)); break;
    case '3': found = __memrchr(source, 'a', sizeof(source) + 1); break;
    case '4': found = __rawmemchr(source, 'z'); break;
    case '5':
    case '6':
      memset(dest, 'x', 14);
      dest[14] = '\0';
      if (argv[1][0] == '5') found = strcat(dest, source);
      else found = __strncat(dest, source, 3);
      break;
    case '7':
      source[3] = 'a';
      return __strnlen(source, sizeof(source) + 1);
    case '8':
      source[3] = 'a';
      found = __stpcpy(dest, source);
      break;
    case '9': {
      char *end = mempcpy(exact, source, sizeof(exact));
      *end = '!'; // The returned one-past pointer must retain exact's ID.
      break;
    }
    case 'c': source[3] = 'a'; return strcspn(source, "cd");
    case 'd': source[3] = 'a'; return strspn(source, "ab");
    case 'e': source[3] = 'a'; return strcspn(dest, source);
    case 'f': source[3] = 'a'; return strspn(dest, source);
    case 'a': assert(0 && "PTSan glibc assertion probe");
    default: return 2;
    }
    return 0;
  }

  // Exercise every terminator alignment without padding beyond the string.
  for (size_t length = 0; length < 16; ++length) {
    char *text = malloc(length + 1);
    assert(text);
    memset(text, 'a', length);
    text[length] = '\0';
    for (size_t offset = 0; offset <= length; ++offset) {
      const char *start = text + offset;
      assert(strcspn(start, "bc") == length - offset);
      assert(strspn(start, "ab") == length - offset);
      assert(strpbrk(start, "bc") == NULL);
      assert(strcspn(start, "") == length - offset);
      assert(strspn(start, "") == 0);
      if (offset < length)
        check_pointer(strpbrk(start, "ab"), start);
    }
    free(text);
  }

  check_pointer(__stpcpy(dest + 1, source), dest + 4);
  assert(memcmp(dest + 1, source, sizeof(source)) == 0);
  check_pointer(__stpncpy(dest, source, 8), dest + 3);
  assert(dest[3] == '\0' && dest[7] == '\0');
  check_pointer(stpncpy(dest, source, 2), dest + 2);
  check_pointer(strncpy(dest, source, 2), dest);
  assert(dest[0] == 'a' && dest[1] == 'b');

  check_pointer(mempcpy(exact, source, sizeof(exact)), exact + sizeof(exact));
  assert(memcmp(exact, source, sizeof(exact)) == 0);
  check_pointer(__mempcpy(dest + 1, source, 2), dest + 3);
  assert(dest[1] == 'a' && dest[2] == 'b');
  // Zero-length operations accept one-past pointers and perform no access.
  check_pointer(mempcpy(exact + 4, source + 4, 0), exact + 4);
  check_pointer(stpncpy(exact + 4, source + 4, 0), exact + 4);
  assert(__strnlen(source + 4, 0) == 0);
  assert(memrchr(source + 4, 'a', 0) == NULL);
  assert(__strnlen(source, 100) == 3 && strnlen(source, 2) == 2);

  check_pointer(strchr(source, '\0'), source + 3);
  check_pointer(index(source, 0x161), source); // Characters convert to byte.
  check_pointer(strrchr(source, 'a'), source + 2);
  check_pointer(rindex(source, '\0'), source + 3);
  assert(strchr(source, 'z') == NULL && strrchr(source, 'z') == NULL);
  check_pointer(memrchr(source, 'a', 4), source + 2);
  assert(__memrchr(source, 'z', 4) == NULL);
  char binary[] = {'a', '\0', 'b', (char)0xff};
  check_pointer(rawmemchr(binary, 'b'), binary + 2);
  check_pointer(__rawmemchr(binary, 0x1ff), binary + 3);

  strcpy(dest, "x");
  check_pointer(strcat(dest, source), dest);
  assert(strcmp(dest, "xaba") == 0);
  check_pointer(strncat(dest, source, 2), dest);
  assert(strcmp(dest, "xabaab") == 0);
  check_pointer(__strncat(dest, source, 100), dest);
  assert(strcmp(dest, "xabaababa") == 0);
  check_pointer(strncat(dest, source + 4, 0), dest);
  assert(strcmp(dest, "xabaababa") == 0);
  return 0;
}
