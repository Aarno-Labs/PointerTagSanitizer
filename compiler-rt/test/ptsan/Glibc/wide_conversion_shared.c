// REQUIRES: glibc-shared
// RUN: %glibc_cc -fno-builtin -O2 %s -o %t
// RUN: %run %t
//
// The converter scans tagged input before passing it to gconv.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include <wchar.h>

int main(void) {
  wchar_t *source = malloc(4 * sizeof(*source));
  assert(source);
  source[0] = L'a';
  source[1] = L'b';
  source[2] = L'c';
  source[3] = L'\0';
  char result[8] = {};
  assert(wcstombs(result, source, sizeof(result)) == 3);
  assert(result[0] == 'a' && result[1] == 'b' && result[2] == 'c');
  const wchar_t *cursor = source;
  mbstate_t state = {};
  char bounded[8] = {};
  assert(wcsnrtombs(bounded, &cursor, 4, sizeof(bounded), &state) == 3);
  assert(bounded[0] == 'a' && bounded[1] == 'b' && bounded[2] == 'c');
  free(source);
  return 0;
}
