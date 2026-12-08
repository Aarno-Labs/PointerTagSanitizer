//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: %clang_raw -O2 -S -emit-llvm %s -o - | FileCheck %s --check-prefix=IR
// RUN: %clang_ptsan_plain -O2 %s -o %t
// RUN: %run %t
// RUN: not %run %t empty 2>&1 | FileCheck %s --check-prefix=EMPTY

#include <assert.h>
#include <stdlib.h>

struct range {
  unsigned char *begin;
  unsigned char *end;
};

// At -O2, begin cancels. The index carries end's allocation ID, while the
// literal -1 base has no allocation ID (issue #7).
// IR-LABEL: define {{.*}}@flip_last(
// IR: [[END:%.*]] = load ptr,
// IR: [[INDEX:%.*]] = ptrtoint ptr [[END]] to i64
// IR: getelementptr i8, ptr inttoptr (i64 -1 to ptr), i64 [[INDEX]]
__attribute__((noinline)) static void flip_last(struct range *r) {
  r->begin[(r->end - r->begin) - 1] ^= 1;
}

// EMPTY: Found bad {{.*}} access
// EMPTY: Min-Base = -1,
int main(int argc, char **argv) {
  unsigned char *p = malloc(100);
  assert(p);
  struct range r = {p, argc > 1 ? p : p + 100};
  p[99] = 2;
  flip_last(&r);
  assert(p[99] == 3);
  free(p);
  return 0;
}
