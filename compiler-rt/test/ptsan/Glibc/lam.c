// REQUIRES: glibc-lam
// RUN: %glibc_cc %s -o %t
// RUN: %run %t

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>

static void *thread_start(void *unused) {
  int *value = malloc(sizeof(*value));
  assert(value && get_id(value));
  *value = 42;
  assert(*value == 42);
  free(value);
  return 0;
}

int main(void) {
  int *value = malloc(sizeof(*value));
  assert(value && get_id(value));
  *value = 17;
  assert(*value == 17);
  free(value);

  pthread_t thread;
  assert(pthread_create(&thread, 0, thread_start, 0) == 0);
  assert(pthread_join(thread, 0) == 0);
  return 0;
}
