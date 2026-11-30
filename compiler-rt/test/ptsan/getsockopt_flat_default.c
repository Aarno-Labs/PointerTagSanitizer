// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// SOL_ALG is intentionally outside PTSan's historical socket-option
// allowlist. The invalid descriptor lets this test exercise the boundary
// without depending on support for a particular algorithm socket.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for buffer in value length; do \
// RUN:     not %run %t bad-$buffer-$api 2>&1 | FileCheck %s || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for buffer in value length; do \
// RUN:     not %run %t.id32 bad-$buffer-$api 2>&1 | FileCheck %s || exit 1; \
// RUN:   done; \
// RUN: done
//
// CHECK: Found bad

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

// Keep these Linux UAPI values local so the test does not depend on the
// libc's kernel-header version.
enum {
  TestSolAlg = 279,
  TestAlgOption = 1,
};

static int call_getsockopt(int raw, void *value, socklen_t *value_size) {
  if (raw) {
    return syscall(SYS_getsockopt, -1, TestSolAlg, TestAlgOption, value,
                   value_size);
  }
  return getsockopt(-1, TestSolAlg, TestAlgOption, value, value_size);
}

static int expect_ebadf(int raw) {
  int value;
  socklen_t value_size = sizeof(value);
  errno = 0;
  if (call_getsockopt(raw, &value, &value_size) != -1 || errno != EBADF) {
    return 1;
  }

  errno = 0;
  if (call_getsockopt(raw, NULL, NULL) != -1 || errno != EBADF) {
    return 1;
  }
  return 0;
}

static int bad_value_range(int raw) {
  void *value = malloc(sizeof(int) - 1);
  if (!value) {
    return 1;
  }
  socklen_t value_size = sizeof(int);
  return call_getsockopt(raw, value, &value_size);
}

static int bad_length_range(int raw) {
  int value;
  socklen_t *value_size = malloc(sizeof(socklen_t) - 1);
  if (!value_size) {
    return 1;
  }
  return call_getsockopt(raw, &value, value_size);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return expect_ebadf(0) || expect_ebadf(1);
  }

  const int raw = strstr(argv[1], "syscall") != NULL;
  if (!strncmp(argv[1], "bad-value-", strlen("bad-value-"))) {
    return bad_value_range(raw);
  }
  if (!strncmp(argv[1], "bad-length-", strlen("bad-length-"))) {
    return bad_length_range(raw);
  }
  return 2;
}
