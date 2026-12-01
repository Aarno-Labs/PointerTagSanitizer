// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror %s -o %t
// RUN: %run %t good
// RUN: %run %t tid
// RUN: %run %t mm-libc
// RUN: %run %t mm-syscall
// RUN: for api in libc syscall; do \
// RUN:   for layout in int name auxv cookie shadow cfi tid dispatch \
// RUN:       mmsize mmauxv mmmap mmmapauxv; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../prctl_commands.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unknown-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN %S/../prctl_commands.c || exit 1; \
// RUN:   not %run %t unknown-mm-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN-MM %S/../prctl_commands.c || exit 1; \
// RUN: done
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror %s -o %t.id32
// RUN: %run %t.id32 good
// RUN: %run %t.id32 tid
// RUN: %run %t.id32 mm-libc
// RUN: %run %t.id32 mm-syscall
// RUN: for api in libc syscall; do \
// RUN:   for layout in int name auxv cookie shadow cfi tid dispatch \
// RUN:       mmsize mmauxv mmmap mmmapauxv; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %S/../prctl_commands.c || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unknown-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN %S/../prctl_commands.c || exit 1; \
// RUN:   not %run %t.id32 unknown-mm-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN-MM %S/../prctl_commands.c || exit 1; \
// RUN: done

#include "../prctl_commands.c"
