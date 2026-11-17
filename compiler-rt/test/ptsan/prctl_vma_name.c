// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error %s -o %t
// RUN: %run %t
// RUN: not %run %t short 2>&1 | FileCheck %s
// RUN: not %run %t stale name 2>&1 | FileCheck %s
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error %s -o %t.id32
// RUN: %run %t.id32
// RUN: not %run %t.id32 short 2>&1 | FileCheck %s
// RUN: not %run %t.id32 stale name 2>&1 | FileCheck %s
// RUN: not %run %t.id32 unsupported vma operation 2>&1 | FileCheck %s --check-prefix=REJECT
// CHECK: Found bad libc access
// REJECT: PTSan does not support PR_SET_VMA operation 1

#include "Inputs/prctl_vma_name.c"
