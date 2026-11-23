// REQUIRES: glibc-shared
// RUN: %glibc_cc -fno-builtin -O2 %s -o %t
// RUN: %run %t
//
// The SSE4 scanner reads a full vector from a shorter logical accept set.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static char *volatile result;

int main(int argc, char **argv) {
  char *source = malloc(29);
  assert(source);
  memset(source, argc < 2 ? 'x' : argv[1][0], 28);
  source[28] = '\0';
  char accept[4] = {'z', 'a', 'b', '\0'};
  result = strpbrk(source + 16, accept);
  assert(result == NULL);
  free(source);
  return 0;
}
