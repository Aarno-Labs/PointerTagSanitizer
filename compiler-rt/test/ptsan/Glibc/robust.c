// REQUIRES: glibc-static
// RUN: %glibc_cc %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t l
// RUN: not %run %t l robust 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t l pi 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: %run %t t
// RUN: not %run %t t robust 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t t pi 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: %run %t d
// RUN: not %run %t d robust 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t d pi 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: %run %t c
// RUN: not %run %t c robust 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t c pi 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: %run %t u
// RUN: not %run %t u robust 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t u pi 2>&1 | FileCheck %s --check-prefix=ROBUST
// RUN: not %run %t s 2>&1 | FileCheck %s --check-prefix=ROBUST

// ROBUST: PTSan does not support robust mutex

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include <assert.h>
#include <linux/futex.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

// Exercise each public entry, including the shared clock/timed-lock code.
// Robust attributes may be constructed, but operating on the mutex must
// stop before publishing any kernel-visible pointers. The guard must also
// apply to mutexes whose initialization happened elsewhere.
int main(int argc, char **argv) {
  assert(argc >= 2);
  if (argv[1][0] == 's') {
    struct robust_list_head head = {0};
    head.list.next = &head.list;
    syscall(SYS_set_robust_list, &head, sizeof(head));
    return 2;
  }
  int robust = argc > 2;
  pthread_mutexattr_t attr;
  pthread_mutex_t mutex;
  assert(pthread_mutexattr_init(&attr) == 0);
  if (robust) {
    assert(pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST) == 0);
    if (argv[2][0] == 'p')
      assert(pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT) == 0);
  }
  assert(pthread_mutex_init(&mutex, &attr) == 0);
  assert(pthread_mutexattr_destroy(&attr) == 0);
  struct timespec deadline = {0};
  switch (argv[1][0]) {
  case 'l':
    assert(pthread_mutex_lock(&mutex) == 0);
    break;
  case 't':
    assert(pthread_mutex_trylock(&mutex) == 0);
    break;
  case 'd':
    assert(pthread_mutex_timedlock(&mutex, &deadline) == 0);
    break;
  case 'c':
    assert(pthread_mutex_clocklock(&mutex, CLOCK_MONOTONIC, &deadline) == 0);
    break;
  case 'u':
    // The unsupported robust unlock must be rejected even without a prior
    // lock call here; checking only mutex creation/acquisition is insufficient.
    if (!robust)
      assert(pthread_mutex_lock(&mutex) == 0);
    break;
  default:
    return 2;
  }
  assert(pthread_mutex_unlock(&mutex) == 0);
  assert(pthread_mutex_destroy(&mutex) == 0);
  return 0;
}
