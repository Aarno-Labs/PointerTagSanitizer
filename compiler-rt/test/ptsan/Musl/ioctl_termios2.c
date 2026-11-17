// RUN: %ptsan_musl_strict -O2 -DTEST_LIBC_TERMIOS -Wall -Wextra -Werror %S/../ioctl_termios2.c -o %t
// RUN: %run %t
// RUN: not %run %t 0 2>&1 | FileCheck %s
// RUN: not %run %t 1 2>&1 | FileCheck %s
// RUN: not %run %t 2 2>&1 | FileCheck %s
// RUN: not %run %t 3 2>&1 | FileCheck %s
// CHECK: Found bad
