//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Only explicitly modeled ioctl requests may reach the kernel.
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror -o %t.id16 %s
// RUN: not %run %t.id16 2>&1 | FileCheck %s
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror -o %t.id32 %s
// RUN: not %run %t.id32 2>&1 | FileCheck %s
//
// CHECK: PTSan does not support ioctl request

#include <sys/ioctl.h>

int main(void) {
  const unsigned request = _IO('P', 0x7f);
  (void)ioctl(-1, request, 0);
  return 0;
}
