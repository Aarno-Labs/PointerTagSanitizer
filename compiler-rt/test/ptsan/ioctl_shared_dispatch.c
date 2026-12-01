//===-- ioctl_shared_dispatch.c -------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The host-libc ioctl interceptor and raw syscall entry use the same request
// whitelist and pointer handling.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror -o %t.id16 %s
// RUN: %run %t.id16
// RUN: not %run %t.id16 bounds 2>&1 | FileCheck %s --check-prefix=BOUNDS
// RUN: not %run %t.id16 unknown-libc 2>&1 | FileCheck %s --check-prefix=UNKNOWN
// RUN: not %run %t.id16 unknown-syscall 2>&1 | FileCheck %s --check-prefix=UNKNOWN
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror -o %t.id32 %s
// RUN: %run %t.id32
// RUN: not %run %t.id32 bounds 2>&1 | FileCheck %s --check-prefix=BOUNDS
// RUN: not %run %t.id32 unknown-libc 2>&1 | FileCheck %s --check-prefix=UNKNOWN
// RUN: not %run %t.id32 unknown-syscall 2>&1 | FileCheck %s --check-prefix=UNKNOWN
//
// BOUNDS: Found bad
// UNKNOWN: PTSan does not support ioctl request

#define _GNU_SOURCE

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

static int testSupportedRequests(void) {
  int master = open("/dev/ptmx", O_RDWR | O_NOCTTY);
  assert(master >= 0);

  struct winsize window;
  assert(ioctl(master, TIOCGWINSZ, &window) == 0);

  unsigned pty_number;
  assert(ioctl(master, TIOCGPTN, &pty_number) == 0);

  // Requests with no third argument still use the shared whitelist.
  assert(ioctl(-1, FIOCLEX) == -1);
  assert(errno == EBADF);
  return close(master);
}

static int testBounds(void) {
  void *short_buffer = malloc(sizeof(struct winsize) - 1);
  assert(short_buffer);
  (void)ioctl(-1, TIOCGWINSZ, short_buffer);
  free(short_buffer);
  return 1;
}

static int testUnknownRequest(int raw_syscall) {
  const unsigned request = _IO('P', 0x7f);
  if (raw_syscall) {
    (void)syscall(SYS_ioctl, -1, request, 0);
  } else {
    (void)ioctl(-1, request, 0);
  }
  return 1;
}

int main(int argc, char **argv) {
  if (argc == 1) {
    return testSupportedRequests();
  }
  if (strcmp(argv[1], "bounds") == 0) {
    return testBounds();
  }
  if (strcmp(argv[1], "unknown-libc") == 0) {
    return testUnknownRequest(0);
  }
  assert(strcmp(argv[1], "unknown-syscall") == 0);
  return testUnknownRequest(1);
}
