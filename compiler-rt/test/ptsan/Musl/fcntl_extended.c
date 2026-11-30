// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for command in get set; do \
// RUN:     not %run %t bad-$api-$command 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../fcntl_extended.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../fcntl_extended.c || exit 1; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for command in get set; do \
// RUN:     not %run %t.id32 bad-$api-$command 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../fcntl_extended.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../fcntl_extended.c || exit 1; \
// RUN: done

#include "../fcntl_extended.c"
