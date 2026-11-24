// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// SOL_ALG/ALG_SET_KEY is the flat option used by OpenSSL's AF_ALG tests. It is
// intentionally outside PTSan's historical socket-option allowlist.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: not %run %t bad-libc 2>&1 | FileCheck %s
// RUN: not %run %t bad-syscall 2>&1 | FileCheck %s
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: not %run %t.id32 bad-libc 2>&1 | FileCheck %s
// RUN: not %run %t.id32 bad-syscall 2>&1 | FileCheck %s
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
  TestAlgSetKey = 1,
};

static int call_setsockopt(int raw, const void *value, socklen_t value_size) {
  if (raw) {
    return syscall(SYS_setsockopt, -1, TestSolAlg, TestAlgSetKey, value,
                   value_size, 0);
  }
  return setsockopt(-1, TestSolAlg, TestAlgSetKey, value, value_size);
}

static int expect_ebadf(int raw) {
  int key = 0;
  errno = 0;
  if (call_setsockopt(raw, &key, sizeof(key)) != -1 || errno != EBADF) {
    return 1;
  }
  return 0;
}

static int bad_range(int raw) {
  void *key = malloc(sizeof(int) - 1);
  if (!key) {
    return 1;
  }
  return call_setsockopt(raw, key, sizeof(int));
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return expect_ebadf(0) || expect_ebadf(1);
  }
  if (!strcmp(argv[1], "bad-libc")) {
    return bad_range(0);
  }
  if (!strcmp(argv[1], "bad-syscall")) {
    return bad_range(1);
  }
  return 2;
}
