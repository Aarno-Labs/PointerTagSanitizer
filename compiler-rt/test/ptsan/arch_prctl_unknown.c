// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates the finite arch_prctl operation set and rejects anything
// outside it.
//
// REQUIRES: x86_64-target-arch
// RUN: %clang_ptsan -O2 -o %t %s
// RUN: %run %t good
// RUN: not %run %t unsupported 2>&1 | FileCheck %s
// RUN: %clang_ptsan_id32 -O2 -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: not %run %t.id32 unsupported 2>&1 | FileCheck %s
//
// CHECK: PTSan does not support arch_prctl operation

#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

enum {
  ArchGetCpuid = 0x1011,
  UnknownArchPrctlOperation = 0x7fffffff,
};

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return syscall(SYS_arch_prctl, ArchGetCpuid, 0) < 0 ? 2 : 0;
  }
  if (strcmp(argv[1], "unsupported")) {
    return 3;
  }
  unsigned long value = 0;
  (void)syscall(SYS_arch_prctl, UnknownArchPrctlOperation,
                (unsigned long)&value);
  return 0;
}
