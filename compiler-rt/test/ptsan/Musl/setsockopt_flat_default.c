// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: not %run %t bad-libc 2>&1 | FileCheck %s
// RUN: not %run %t bad-syscall 2>&1 | FileCheck %s
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: not %run %t.id32 bad-libc 2>&1 | FileCheck %s
// RUN: not %run %t.id32 bad-syscall 2>&1 | FileCheck %s
//
// CHECK: Found bad

#include "../setsockopt_flat_default.c"
