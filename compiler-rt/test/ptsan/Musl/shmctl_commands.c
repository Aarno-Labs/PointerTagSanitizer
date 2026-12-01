// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in status set limits info; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../shmctl_commands.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../shmctl_commands.c || exit 1; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in status set limits info; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../shmctl_commands.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../shmctl_commands.c || exit 1; \
// RUN: done

#include "../shmctl_commands.c"
