// REQUIRES: glibc-instrumented
// RUN: %glibc_cc -fno-builtin %s -o %t
// RUN: %run %t
// RUN: not %run %t 1 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 2 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 3 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t 4 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

static volatile int result;

int main(int argc, char **argv) {
  pthread_spinlock_t *lock = malloc(sizeof(*lock));
  assert(lock && get_id(lock));

  if (argc > 1) {
    pthread_spinlock_t *short_lock = malloc(sizeof(*lock) - 1);
    assert(short_lock && get_id(short_lock));
    alarm(5);
    switch (argv[1][0]) {
    case '1':
      result = pthread_spin_init(short_lock, PTHREAD_PROCESS_PRIVATE);
      break;
    case '2':
      result = pthread_spin_lock(short_lock);
      break;
    case '3':
      result = pthread_spin_trylock(short_lock);
      break;
    case '4':
      result = pthread_spin_unlock(short_lock);
      break;
    default:
      return 2;
    }
    return 0;
  }

  assert(pthread_spin_init(lock, PTHREAD_PROCESS_PRIVATE) == 0);
  assert(pthread_spin_trylock(lock) == 0);
  assert(pthread_spin_trylock(lock) == EBUSY);
  assert(pthread_spin_unlock(lock) == 0);
  assert(pthread_spin_lock(lock) == 0);
  assert(pthread_spin_unlock(lock) == 0);
  assert(pthread_spin_destroy(lock) == 0);
  free(lock);
  return 0;
}
