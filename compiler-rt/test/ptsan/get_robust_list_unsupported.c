// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: not %run %t 2>&1 | FileCheck %s
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: not %run %t.id32 2>&1 | FileCheck %s
//
// CHECK: PTSan does not support get_robust_list with a nonzero pid

#define _GNU_SOURCE

#include <linux/futex.h>
#include <stddef.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(void) {
  struct robust_list_head *head = NULL;
  size_t size = 0;
  return syscall(SYS_get_robust_list, syscall(SYS_gettid), &head, &size);
}
