// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates the finite seccomp syscall operation set.
//
// RUN: %clang_ptsan -O2 -o %t %s
// RUN: not %run %t 2>&1 | FileCheck %s
// RUN: %clang_ptsan_id32 -O2 -o %t.id32 %s
// RUN: not %run %t.id32 2>&1 | FileCheck %s
//
// CHECK: PTSan does not support seccomp operation

#include <stddef.h>
#include <sys/syscall.h>
#include <unistd.h>

enum { TestUnknownOperation = 999 };

int main(void) {
  return syscall(SYS_seccomp, TestUnknownOperation, 0, NULL);
}
