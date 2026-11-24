// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: for api in libc syscall; do \
// RUN:   for option in 0 1 2 3 4 5 6 7; do \
// RUN:     not %run %t $api $option 2>&1 | \
// RUN:       FileCheck %S/../setsockopt_unsupported.c \
// RUN:         --check-prefix=SOCKET-ERROR || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: for api in libc syscall; do \
// RUN:   for option in 0 1 2 3 4 5 6 7; do \
// RUN:     not %run %t.id32 $api $option 2>&1 | \
// RUN:       FileCheck %S/../setsockopt_unsupported.c \
// RUN:         --check-prefix=SOCKET-ERROR || exit 1; \
// RUN:   done; \
// RUN: done

#include "../setsockopt_unsupported.c"
