// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates Linux fcntl commands. F_GETDELEG and F_SETDELEG are known
// pointer commands even when the build host's Linux headers predate them.
//
// RUN: %clang_ptsan -O2 -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for command in get set; do \
// RUN:     not %run %t bad-$api-$command 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan -O2 -DTEST_FCNTL64 -mllvm -ptsan-abort-on-error \
// RUN:   -o %t.64 %s
// RUN: %run %t.64 good
// RUN: for command in get set; do \
// RUN:   not %run %t.64 bad-libc-$command 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN: done
// RUN: not %run %t.64 unsupported-libc 2>&1 | \
// RUN:   FileCheck --check-prefix=REJECTED %s
// RUN: %clang_ptsan_id32 -O2 -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for command in get set; do \
// RUN:     not %run %t.id32 bad-$api-$command 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -DTEST_FCNTL64 -mllvm -ptsan-abort-on-error \
// RUN:   -o %t.id32.64 %s
// RUN: %run %t.id32.64 good
// RUN: for command in get set; do \
// RUN:   not %run %t.id32.64 bad-libc-$command 2>&1 | \
// RUN:     FileCheck --check-prefix=BAD %s || exit 1; \
// RUN: done
// RUN: not %run %t.id32.64 unsupported-libc 2>&1 | \
// RUN:   FileCheck --check-prefix=REJECTED %s
//
// BAD: Found bad
// REJECTED: PTSan does not support fcntl command

#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

enum {
  TestFDupfdQuery = 1027,
  TestFCreatedQuery = 1028,
  TestFGetDeleg = 1039,
  TestFSetDeleg = 1040,
  TestUnknownCommand = 0x7fffffff,
};

struct TestDelegation {
  uint32_t flags;
  uint16_t type;
  uint16_t padding;
};

_Static_assert(sizeof(struct TestDelegation) == 8, "unexpected delegation ABI");

static long call_fcntl(int raw, int fd, int command, unsigned long argument) {
  if (raw) {
    return syscall(SYS_fcntl, fd, command, argument);
  }
#ifdef TEST_FCNTL64
  return fcntl64(fd, command, argument);
#else
  return fcntl(fd, command, argument);
#endif
}

static int expect_ebadf(int raw, int command, unsigned long argument) {
  errno = 0;
  if (call_fcntl(raw, -1, command, argument) != -1 || errno != EBADF) {
    return 1;
  }
  return 0;
}

static int test_negative_owner(void) {
  int descriptors[2];
  if (pipe(descriptors) != 0) {
    return 1;
  }

  const pid_t group = getpgrp();
  if (group <= 0 || call_fcntl(0, descriptors[0], F_SETOWN,
                               (unsigned long)-group) == -1) {
    close(descriptors[0]);
    close(descriptors[1]);
    return 2;
  }

  errno = 0;
  const long owner = call_fcntl(0, descriptors[0], F_GETOWN, 0);
  const int saved_errno = errno;
  close(descriptors[0]);
  close(descriptors[1]);
  return owner == -group && saved_errno == 0 ? 0 : 3;
}

static int test_good(void) {
  struct TestDelegation delegation = {0};
  if (test_negative_owner() != 0) {
    return 1;
  }
  for (int raw = 0; raw != 2; ++raw) {
    if (expect_ebadf(raw, TestFDupfdQuery, 0) ||
        expect_ebadf(raw, TestFCreatedQuery, 0) ||
        expect_ebadf(raw, TestFGetDeleg, (unsigned long)&delegation) ||
        expect_ebadf(raw, TestFSetDeleg, (unsigned long)&delegation)) {
      return 1;
    }
  }
  return 0;
}

static int test_unsupported(int raw) {
  unsigned long argument = 0;
  (void)call_fcntl(raw, -1, TestUnknownCommand, (unsigned long)&argument);
  return 0;
}

static int test_bad(int raw, int command) {
  void *argument = calloc(1, sizeof(struct TestDelegation) - 1);
  if (!argument) {
    return 1;
  }
  (void)call_fcntl(raw, -1, command, (unsigned long)argument);
  free(argument);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return test_good();
  }
  if (!strcmp(argv[1], "unsupported-libc")) {
    return test_unsupported(0);
  }
  if (!strcmp(argv[1], "unsupported-syscall")) {
    return test_unsupported(1);
  }
  if (strncmp(argv[1], "bad-", 4)) {
    return 2;
  }

  const int raw = strstr(argv[1], "syscall") != NULL;
  const int command = strstr(argv[1], "-set") ? TestFSetDeleg : TestFGetDeleg;
  return test_bad(raw, command);
}
