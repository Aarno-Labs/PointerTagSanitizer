// RUN: %ptsan_musl_strict %s -o %t
// RUN: %run %t
// RUN: not %run %t short 2>&1 | FileCheck %s
// RUN: not %run %t stale name 2>&1 | FileCheck %s
// RUN: %ptsan_musl_id32_strict %s -o %t.id32
// RUN: %run %t.id32
// RUN: not %run %t.id32 short 2>&1 | FileCheck %s
// RUN: not %run %t.id32 stale name 2>&1 | FileCheck %s
// RUN: %ptsan_musl_id32_strict_indicator %s -o %t.indicator
// RUN: %run %t.indicator
// RUN: not %run %t.indicator short 2>&1 | FileCheck %s
// RUN: not %run %t.indicator unsupported vma operation 2>&1 | FileCheck %s --check-prefix=REJECT
// CHECK: Found bad libc access
// REJECT: PTSan does not support PR_SET_VMA operation 1

#define TEST_PUBLIC_PRCTL
#include "../Inputs/prctl_vma_name.c"
