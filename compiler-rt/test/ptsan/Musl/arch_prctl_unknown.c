// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// REQUIRES: x86_64-target-arch
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: not %run %t unsupported 2>&1 | \
// RUN:   FileCheck %S/../arch_prctl_unknown.c
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: not %run %t.id32 unsupported 2>&1 | \
// RUN:   FileCheck %S/../arch_prctl_unknown.c

#include "../arch_prctl_unknown.c"
