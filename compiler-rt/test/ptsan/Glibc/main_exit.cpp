// REQUIRES: glibc-strict || glibc-shared
// RUN: %glibc_cxx -fexceptions %s -o %t.o
// RUN: %glibcxx_link %t.o -o %t %glibcxx_libs
// RUN: timeout 30 %run %t exit
// RUN: timeout 30 %run %t cancel
// RUN: timeout 30 %run %t last
// RUN: timeout 30 %run %t return
// RUN: not timeout 30 %run %t stack 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not timeout 30 %run %t tls 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "main_exit.c"
