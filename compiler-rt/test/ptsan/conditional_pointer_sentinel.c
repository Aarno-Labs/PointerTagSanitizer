// REQUIRES: x86_64-target-arch
// RUN: %clang_ptsan -mllvm -ptsan-sign-extend-id16 -O2 %s -o %t && %run %t
// RUN: %clang_ptsan -mllvm -ptsan-sign-extend-id16 -O3 -mllvm -ptsan-clear-ids-on-cmp=0 %s -o %t && %run %t
// RUN: %clang_ptsan -mllvm -ptsan-sign-extend-id16 -O2 -mllvm -ptsan-no-opts %s -o %t && %run %t
// RUN: %clang_ptsan -mllvm -ptsan-sign-extend-id16 -O2 -mllvm -ptsan-reoptimize=0 %s -o %t && %run %t
// RUN: %clang_ptsan -mllvm -ptsan-sign-extend-id16 -O2 -mllvm -ptsan-x86-inline-strip=0 %s -o %t && %run %t
// RUN: %clang_ptsan -O2 -mllvm -ptsan-sign-extend-id16 -DSENTINEL=-506 %s -o %t && %run %t
// RUN: %clang_ptsan_id32 -O2 %s -o %t && %run %t

// Signed-48 decoding must preserve loaded and selected negative sentinels. Keep the
// regression separate from the return/store checks: extra tagged uses can
// change the optimizer's choice and hide the invalid strip distribution.
#include <assert.h>

#ifndef SENTINEL
#define SENTINEL (-1)
#endif

__attribute__((noinline)) static void store(void **out, void *p) {
  *out = p;
  __asm__ volatile("" ::: "memory");
}

// Use the selected value in a comparison and at tagged return/store boundaries.
__attribute__((noinline)) void *choose(int failed, void *success, void *loaded,
                                     void **out) {
  void *p = failed ? (void *)SENTINEL : success;
  assert(p == loaded);
  *out = p;
  return p;
}

__attribute__((noinline)) static void fail(void **out) {
  *out = (void *)SENTINEL;
  __asm__ volatile("" ::: "memory");
}

__attribute__((noinline)) static void check_select(int argc) {
  int local;
  void *result;
  fail(&result);
  assert(result == (argc == 1 ? (void *)SENTINEL : &local));
}

// Distinct side effects keep this join a PHI instead of a select.
__attribute__((noinline)) static void check_phi(int failed, void *loaded) {
  int local;
  void *p;
  if (failed) {
    __asm__ volatile("" : : "r"(loaded) : "memory");
    p = (void *)SENTINEL;
  } else {
    __asm__ volatile("nop" ::: "memory");
    p = &local;
  }
  assert(p == loaded);
}

int main(int argc, char **argv) {
  check_select(argc);
  int local;
  void *result;
  fail(&result);
  check_phi(argc == 1, result);
  // Exercise both arms of a choice whose inputs cannot be propagated to loads.
  for (int i = 0; i < 2; ++i) {
    store(&result, i ? (void *)SENTINEL : &local);
    void *saved;
    void *returned = choose(i, &local, result, &saved);
    if (i) {
      assert(saved == (void *)SENTINEL);
      assert(returned == (void *)SENTINEL);
    } else {
      assert(saved == &local);
      assert(returned == &local);
    }
  }
  return 0;
}
