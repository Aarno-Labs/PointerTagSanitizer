// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror -Wno-alloc-size %s -o %t
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for buffer in value length; do \
// RUN:     not %run %t bad-$buffer-$api 2>&1 | \
// RUN:       FileCheck %S/../getsockopt_flat_default.c || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror -Wno-alloc-size %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for buffer in value length; do \
// RUN:     not %run %t.id32 bad-$buffer-$api 2>&1 | \
// RUN:       FileCheck %S/../getsockopt_flat_default.c || exit 1; \
// RUN:   done; \
// RUN: done

#include "../getsockopt_flat_default.c"
