//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %clang_ptsan_id32_plain -O2 %S/ptrdiff_last_element.c -o %t
// RUN: %run %t
// RUN: not %run %t empty 2>&1 | FileCheck %S/ptrdiff_last_element.c --check-prefix=EMPTY
