// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Known read actions validate their output buffer, and actions that ignore the
// buffer leave it unchanged. Unsupported actions are rejected explicitly.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   not %run %t bad-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   not %run %t unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   not %run %t.id32 bad-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
//
// BAD: Found bad
// REJECTED: PTSan does not support syslog action

#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/syscall.h>
#include <unistd.h>

enum {
  KernelLogRead = 2,
  KernelLogReadAll = 3,
  KernelLogReadClear = 4,
  KernelLogSizeBuffer = 10,
  TestUnknownAction = 0x7fffffff,
};

static long call_klogctl(int raw, int action, char *buffer, int length) {
  if (raw) {
    return syscall(SYS_syslog, action, buffer, length);
  }
  return klogctl(action, buffer, length);
}

static int test_good(void) {
  char buffer[16] = {0};
  char *ignored_buffer = buffer + sizeof(buffer);

  for (int raw = 0; raw != 2; ++raw) {
    (void)call_klogctl(raw, KernelLogRead, buffer, sizeof(buffer));
    (void)call_klogctl(raw, KernelLogReadAll, buffer, sizeof(buffer));
    (void)call_klogctl(raw, KernelLogReadClear, buffer, sizeof(buffer));

    (void)call_klogctl(raw, KernelLogSizeBuffer, ignored_buffer, 0);
    (void)call_klogctl(raw, KernelLogReadAll, ignored_buffer, -1);
  }
  return 0;
}

static int test_bad(int raw) {
  const int requested_size = 16;
  char *buffer = (char *)calloc(1, requested_size - 1);
  if (!buffer) {
    return 1;
  }
  (void)call_klogctl(raw, KernelLogReadAll, buffer, requested_size);
  free(buffer);
  return 0;
}

static int test_unsupported(int raw) {
  char buffer[1];
  (void)call_klogctl(raw, TestUnknownAction, buffer + sizeof(buffer), 0);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return test_good();
  }
  if (!strcmp(argv[1], "bad-libc")) {
    return test_bad(0);
  }
  if (!strcmp(argv[1], "bad-syscall")) {
    return test_bad(1);
  }
  if (!strcmp(argv[1], "unsupported-libc")) {
    return test_unsupported(0);
  }
  if (!strcmp(argv[1], "unsupported-syscall")) {
    return test_unsupported(1);
  }
  return 2;
}
