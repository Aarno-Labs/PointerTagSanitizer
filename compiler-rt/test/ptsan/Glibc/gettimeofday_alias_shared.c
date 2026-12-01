// REQUIRES: glibc-shared
// RUN: %glibc_cc -fno-builtin %s -o %t
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <stdlib.h>
#include <sys/time.h>

extern int __gettimeofday(struct timeval *, void *);
static volatile int result;

int main(int argc, char **argv) {
  struct timeval *tv = malloc(sizeof(*tv));
  struct timezone *tz = malloc(sizeof(*tz));
  assert(tv && tz && get_id(tv) && get_id(tz));

  if (argc > 1) {
    if (argv[1][0] == '1') {
      void *partial = malloc(sizeof(*tv) - 1);
      assert(partial);
      result = __gettimeofday(partial, NULL);
    } else if (argv[1][0] == '2') {
      void *partial = malloc(sizeof(*tz) - 1);
      assert(partial);
      result = __gettimeofday(tv, partial);
    }
    return 0;
  }

  assert(__gettimeofday(tv, tz) == 0);
  assert(tv->tv_sec > 0);
  assert(gettimeofday(tv, tz) == 0);
  assert(__gettimeofday(tv, NULL) == 0);
  assert(__gettimeofday(NULL, tz) == 0);
  assert(__gettimeofday(NULL, NULL) == 0);
  free(tz);
  free(tv);
  return 0;
}
