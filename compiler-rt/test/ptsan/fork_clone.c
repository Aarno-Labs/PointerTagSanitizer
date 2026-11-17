// RUN: %clang_ptsan -O2 %S/Musl/fork.c -o %t
// RUN: %run %t clone-child-tid
// RUN: not %run %t bad-child-tid 2>&1 | FileCheck %s
// CHECK: Found bad
