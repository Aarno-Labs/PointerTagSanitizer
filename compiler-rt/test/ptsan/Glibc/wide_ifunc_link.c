// REQUIRES: glibc-shared
// RUN: %glibc_cc %s -o %t
// RUN: llvm-nm -D %t | FileCheck %s --check-prefix=EXPORT
// RUN: %run %t
// EXPORT: __wrap___wcpncpy
// EXPORT: __wrap___wcsncpy
//
// Fortified glibc calls these wrappers even when the application does not
// reference any wide-string functions itself.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

int main(void) { return 0; }
