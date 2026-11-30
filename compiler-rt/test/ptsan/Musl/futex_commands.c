// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: for mode in address timeout second robust robust32; do \
// RUN:   not %run %t bad-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %S/../futex_commands.c || exit 1; \
// RUN: done
// RUN: for mode in command flag; do \
// RUN:   not %run %t unsupported-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../futex_commands.c || exit 1; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: for mode in address timeout second robust robust32; do \
// RUN:   not %run %t.id32 bad-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %S/../futex_commands.c || exit 1; \
// RUN: done
// RUN: for mode in command flag; do \
// RUN:   not %run %t.id32 unsupported-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED \
// RUN:       %S/../futex_commands.c || exit 1; \
// RUN: done

#include "../futex_commands.c"
