// REQUIRES: glibc-static
// RUN: %glibc_cc %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include <assert.h>
#include <setjmp.h>

extern void __longjmp(long *, int) __attribute__((noreturn));
extern void ____longjmp_chk(long *, int) __attribute__((noreturn));

int main(int argc, char **argv) {
  if (argc > 1) {
    long undersized[1] = {0};
    if (argv[1][0] == '1')
      __longjmp(undersized, 1);
    if (argv[1][0] == '2')
      ____longjmp_chk(undersized, 1);
    return 2;
  }
  jmp_buf env;
  volatile int visited = 0;
  int value = setjmp(env);
  if (value == 0) {
    visited = 1;
    _longjmp(env, 0);
  }
  assert(value == 1 && visited == 1);
  return 0;
}
