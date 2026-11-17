// RUN: %ptsan_musl_id32_strict %s -O2 -DPTSAN_TEST_32_BIT_IDS -mllvm -ptsan-abort-on-error -o %t
// RUN: %t
// RUN: not %t bad 2>&1 | FileCheck %s
// CHECK: Found bad POINT access
//
// A literal/encoded select and a loaded sentinel must compare consistently
// with unconditional decoding. Reserving a decode bias must not grant access.
#include "../Inputs/ptsan_test_interface.h"
#include <assert.h>
#include <stdint.h>

static void *volatile sentinel = (void *)(intptr_t)-1;

__attribute__((noinline))
static int matches(void *value, void *pointer, int canceled) {
  return value == (canceled ? (void *)(intptr_t)-1 : pointer);
}

int main(int argc, char **argv) {
  int object = 42;
  void *value = sentinel;
  assert(matches(value, &object, 1));
  assert(!matches(value, &object, 0));
  assert(matches(&object, &object, 0));
  assert(!matches(&object, &object, 1));
  assert(ptsan_get_address(value) == UINTPTR_MAX);
  assert(ptsan_get_size(UINT32_MAX) == 0);
  if (argc > 1)
    return *(volatile unsigned char *)value;
  return 0;
}
