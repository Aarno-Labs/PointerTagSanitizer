//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error %s -o %t
// RUN: %run %t
// RUN: not %run %t bad 2>&1 | FileCheck %s
// RUN: not %run %t io-setup-bad 2>&1 | FileCheck %s --check-prefix=IO-SETUP-BAD
// RUN: not %run %t io-submit-bad 2>&1 | FileCheck %s --check-prefix=IO-SUBMIT-BAD
// RUN: not %run %t openat2-bad 2>&1 | FileCheck %s --check-prefix=OPENAT2-BAD
// RUN: not %run %t sched-getattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: not %run %t sched-setattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: %clang_ptsan_plain -O2 -mllvm -ptsan-abort-on-error %s -o %t.plain
// RUN: %run %t.plain
// RUN: not %run %t.plain bad 2>&1 | FileCheck %s
// RUN: not %run %t.plain io-setup-bad 2>&1 | FileCheck %s --check-prefix=IO-SETUP-BAD
// RUN: not %run %t.plain io-submit-bad 2>&1 | FileCheck %s --check-prefix=IO-SUBMIT-BAD
// RUN: not %run %t.plain openat2-bad 2>&1 | FileCheck %s --check-prefix=OPENAT2-BAD
// RUN: not %run %t.plain sched-getattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: not %run %t.plain sched-setattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD

// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error %s -o %t
// RUN: %run %t
// RUN: not %run %t bad 2>&1 | FileCheck %s
// RUN: not %run %t io-setup-bad 2>&1 | FileCheck %s --check-prefix=IO-SETUP-BAD
// RUN: not %run %t io-submit-bad 2>&1 | FileCheck %s --check-prefix=IO-SUBMIT-BAD
// RUN: not %run %t openat2-bad 2>&1 | FileCheck %s --check-prefix=OPENAT2-BAD
// RUN: not %run %t sched-getattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: not %run %t sched-setattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: %clang_ptsan_id32_plain -O2 -mllvm -ptsan-abort-on-error %s -o %t.plain
// RUN: %run %t.plain
// RUN: not %run %t.plain bad 2>&1 | FileCheck %s
// RUN: not %run %t.plain io-setup-bad 2>&1 | FileCheck %s --check-prefix=IO-SETUP-BAD
// RUN: not %run %t.plain io-submit-bad 2>&1 | FileCheck %s --check-prefix=IO-SUBMIT-BAD
// RUN: not %run %t.plain openat2-bad 2>&1 | FileCheck %s --check-prefix=OPENAT2-BAD
// RUN: not %run %t.plain sched-getattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// RUN: not %run %t.plain sched-setattr-bad 2>&1 | FileCheck %s --check-prefix=SCHED-ATTR-BAD
// CHECK: Found bad libc access
// CHECK: Alloc size  0x4
// CHECK: Access size 0x5
// IO-SETUP-BAD: Found bad libc access
// IO-SUBMIT-BAD: Found bad libc access
// OPENAT2-BAD: Found bad libc access
// SCHED-ATTR-BAD: Found bad libc access

#include "Inputs/syscall_public.c"
