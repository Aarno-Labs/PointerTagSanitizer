// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates Linux futex commands. Known operations check the common
// futex word and any timeout, second word, or robust-list slot they use.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for mode in address timeout second robust robust32; do \
// RUN:   not %run %t bad-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN: done
// RUN: for mode in command flag; do \
// RUN:   not %run %t unsupported-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for mode in address timeout second robust robust32; do \
// RUN:   not %run %t.id32 bad-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN: done
// RUN: for mode in command flag; do \
// RUN:   not %run %t.id32 unsupported-$mode 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
//
// BAD: Found bad
// REJECTED: PTSan does not support futex operation

#define _GNU_SOURCE

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

enum {
  TestFutexWait = 0,
  TestFutexWake = 1,
  TestFutexFd = 2,
  TestFutexRequeue = 3,
  TestFutexTrylockPi = 8,
  TestUnknownOperation = 0x7f,
  TestUnknownModifier = 2048,
  TestFutexRobustUnlock = 512,
  TestFutexRobustList32 = 1024,
};

static long call_futex(void *address, int operation, int value,
                       void *timeout_or_value, void *second_address,
                       int third_value) {
  return syscall(SYS_futex, address, operation, value, timeout_or_value,
                 second_address, third_value);
}

static int test_good(void) {
  int word = 0;
  char storage[sizeof(int) + 1] = {0};
  void *misaligned = storage + 1;
  (void)call_futex(misaligned, TestFutexFd, 0, NULL, NULL, 0);
  (void)call_futex(misaligned, TestFutexTrylockPi, 0, NULL, NULL, 0);

  const long wake = call_futex(&word, TestFutexWake, 1, NULL, NULL, 0);
  return wake < 0 ? 1 : 0;
}

static int test_bad(const char *mode) {
  int word = 0;
  void *small = NULL;
  void *address = &word;
  int operation = TestFutexWake;
  void *timeout_or_value = NULL;
  void *second_address = NULL;

  if (!strcmp(mode, "address")) {
    small = calloc(1, sizeof(int) - 1);
    address = small;
  } else if (!strcmp(mode, "timeout")) {
    small = calloc(1, sizeof(struct timespec) - 1);
    operation = TestFutexWait;
    timeout_or_value = small;
  } else if (!strcmp(mode, "second")) {
    small = calloc(1, sizeof(int) - 1);
    operation = TestFutexRequeue;
    second_address = small;
  } else if (!strcmp(mode, "robust")) {
    small = calloc(1, sizeof(unsigned long) - 1);
    operation = TestFutexWake | TestFutexRobustUnlock;
    second_address = small;
  } else if (!strcmp(mode, "robust32")) {
    small = calloc(1, sizeof(uint32_t) - 1);
    operation =
        TestFutexWake | TestFutexRobustUnlock | TestFutexRobustList32;
    second_address = small;
  } else {
    return 2;
  }

  if (!small) {
    return 1;
  }
  (void)call_futex(address, operation, 0, timeout_or_value, second_address, 0);
  free(small);
  return 0;
}

static int test_unsupported(const char *mode) {
  int word = 0;
  int operation = TestUnknownOperation;
  if (!strcmp(mode, "flag")) {
    operation = TestFutexWake | TestUnknownModifier;
  } else if (strcmp(mode, "command")) {
    return 1;
  }
  (void)call_futex(&word, operation, 0, NULL, NULL, 0);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return test_good();
  }
  if (!strncmp(argv[1], "unsupported-", 12)) {
    return test_unsupported(argv[1] + 12);
  }
  if (strncmp(argv[1], "bad-", 4)) {
    return 2;
  }
  return test_bad(argv[1] + 4);
}
