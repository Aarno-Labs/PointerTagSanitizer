// REQUIRES: glibc-shared
// RUN: %glibc_cc -O2 %s -o %t
// RUN: llvm-nm -D %t | FileCheck %s --check-prefix=EXPORT
// RUN: %run %t
// EXPORT: __wrap_strstr
//
// Checked libc calls __wrap_strstr internally. Its definition must be linked
// into the executable even when the application does not call strstr.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

int main(void) { return 0; }
