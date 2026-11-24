// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Verify that host-glibc setsockopt uses the shared nested-pointer handling.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -Wno-alloc-size -o %t %s
// RUN: %run %t good
// RUN: %run %t errors
// RUN: not %run %t bad-filter 2>&1 | FileCheck %S/Musl/socket_filter.c
// RUN: not %run %t bad-fanout-filter 2>&1 | FileCheck %S/Musl/socket_filter.c
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -Wno-alloc-size -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: %run %t.id32 errors
// RUN: not %run %t.id32 bad-filter 2>&1 | FileCheck %S/Musl/socket_filter.c
// RUN: not %run %t.id32 bad-fanout-filter 2>&1 | FileCheck %S/Musl/socket_filter.c

#include "Musl/socket_filter.c"
