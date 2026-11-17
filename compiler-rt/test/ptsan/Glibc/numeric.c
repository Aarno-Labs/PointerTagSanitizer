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
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCALAR(name, type) extern unsigned long name(unsigned long *, const unsigned long *, long, type)
SCALAR(__mpn_lshift, unsigned int);
SCALAR(__mpn_rshift, unsigned int);
SCALAR(__mpn_mul_1, unsigned long);
SCALAR(__mpn_addmul_1, unsigned long);
SCALAR(__mpn_submul_1, unsigned long);
#undef SCALAR
extern unsigned long __mpn_add_n(unsigned long *, const unsigned long *, const unsigned long *, long);
extern unsigned long __mpn_sub_n(unsigned long *, const unsigned long *, const unsigned long *, long);
static volatile unsigned long result;

int main(int argc, char **argv) {
  unsigned long a[2] = {3, 0}, b[2] = {4, 0}, dest[4] = {1, 0};
  if (argc > 1) {
    switch (argv[1][0]) {
    case '1': result = __mpn_lshift(dest, a, 3, 1); break;
    case '2': result = __mpn_rshift(dest, a, 3, 1); break;
    case '3': result = __mpn_mul_1(dest, a, 3, 1); break;
    case '4': result = __mpn_addmul_1(dest, a, 3, 1); break;
    case '5': result = __mpn_submul_1(dest, a, 3, 1); break;
    case '6': result = __mpn_add_n(dest, a, b, 3); break;
    case '7': result = __mpn_sub_n(dest, a, b, 3); break;
    case '8': result = __mpn_lshift(a, dest, 3, 1); break;
    case '9': result = __mpn_add_n(dest, dest, a, 3); break;
    default: return 2;
    }
    return 0;
  }
  assert(__mpn_lshift(dest, a, 2, 1) == 0 && dest[0] == 6);
  assert(__mpn_rshift(dest, a, 2, 1) == (1UL << 63) && dest[0] == 1);
  assert(__mpn_addmul_1(dest, a, 2, 7) == 0 && dest[0] == 22);
  assert(__mpn_submul_1(dest, a, 2, 7) == 0 && dest[0] == 1);
  assert(__mpn_mul_1(dest, a, 2, 7) == 0 && dest[0] == 21);
  assert(__mpn_add_n(dest, a, b, 2) == 0 && dest[0] == 7);
  assert(__mpn_sub_n(dest, b, a, 2) == 0 && dest[0] == 1);
  assert(__mpn_lshift(a, a, 2, 1) == 0 && a[0] == 6);

  char out[128], *end, *allocated;
  double values[] = {0, 1.25, -123.456, 1e-200, 1e200, 0x1p-1074};
  for (unsigned i = 0; i < sizeof(values) / sizeof(*values); ++i) {
    assert(snprintf(out, sizeof(out), "%.17g", values[i]) > 0);
    assert(strtod(out, &end) == values[i] && *end == '\0');
  }
  assert(asprintf(&allocated, "%s:%d:%.2f", "abc", 42, 1.25) == 11);
  assert(strcmp(allocated, "abc:42:1.25") == 0);
  free(allocated);
  char text[] = "123,4.5,word", *save;
  assert(strtol(strtok_r(text, ",", &save), &end, 10) == 123 && !*end);
  assert(strtod(strtok_r(NULL, ",", &save), &end) == 4.5 && !*end);
  assert(strcmp(strtok_r(NULL, ",", &save), "word") == 0);
  assert(strtok_r(NULL, ",", &save) == NULL);
  return 0;
}
