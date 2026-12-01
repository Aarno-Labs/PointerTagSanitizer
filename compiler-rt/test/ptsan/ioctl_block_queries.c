// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise fixed-output block-device ioctl queries through libc and raw
// syscall entry paths. Their legacy request numbers often encode no size.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in short int long u64; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in short int long u64; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN: done
//
// BAD: Found bad

#define _GNU_SOURCE

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#define TEST_BLKROGET _IO(0x12, 94)
#define TEST_BLKGETSIZE _IO(0x12, 96)
#define TEST_BLKRAGET _IO(0x12, 99)
#define TEST_BLKFRAGET _IO(0x12, 101)
#define TEST_BLKSECTGET _IO(0x12, 103)
#define TEST_BLKSSZGET _IO(0x12, 104)
#define TEST_BLKBSZGET _IOR(0x12, 112, size_t)
#define TEST_BLKGETSIZE64 _IOR(0x12, 114, size_t)
#define TEST_BLKIOMIN _IO(0x12, 120)
#define TEST_BLKIOOPT _IO(0x12, 121)
#define TEST_BLKALIGNOFF _IO(0x12, 122)
#define TEST_BLKPBSZGET _IO(0x12, 123)
#define TEST_BLKDISCARDZEROES _IO(0x12, 124)
#define TEST_BLKROTATIONAL _IO(0x12, 126)
#define TEST_BLKGETDISKSEQ _IOR(0x12, 128, uint64_t)
#define TEST_BLKGETZONESZ _IOR(0x12, 132, uint32_t)
#define TEST_BLKGETNRZONES _IOR(0x12, 133, uint32_t)

static long callIoctl(int raw, int fd, unsigned long request,
                      unsigned long argument) {
  if (raw) {
    return syscall(SYS_ioctl, fd, request, argument);
  }
  return ioctl(fd, request, (void *)argument);
}

static int expectEbadf(int raw, unsigned long request,
                       unsigned long argument) {
  errno = 0;
  return callIoctl(raw, -1, request, argument) != -1 || errno != EBADF;
}

static int testGoodApi(int raw) {
  uint16_t short_output = 0;
  uint32_t int_output = 0;
  unsigned long long_output = 0;
  uint64_t u64_output = 0;

  return expectEbadf(raw, TEST_BLKSECTGET,
                     (unsigned long)&short_output) ||
         expectEbadf(raw, TEST_BLKROTATIONAL,
                     (unsigned long)&short_output) ||
         expectEbadf(raw, TEST_BLKROGET, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKSSZGET, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKBSZGET, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKPBSZGET, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKIOMIN, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKIOOPT, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKALIGNOFF, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKDISCARDZEROES,
                     (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKGETZONESZ, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKGETNRZONES, (unsigned long)&int_output) ||
         expectEbadf(raw, TEST_BLKRAGET, (unsigned long)&long_output) ||
         expectEbadf(raw, TEST_BLKFRAGET, (unsigned long)&long_output) ||
         expectEbadf(raw, TEST_BLKGETSIZE, (unsigned long)&long_output) ||
         expectEbadf(raw, TEST_BLKGETSIZE64, (unsigned long)&u64_output) ||
         expectEbadf(raw, TEST_BLKGETDISKSEQ, (unsigned long)&u64_output);
}

static int testGood(void) {
  for (int raw = 0; raw != 2; ++raw) {
    if (testGoodApi(raw) != 0) {
      return 1;
    }
  }
  return 0;
}

static int testBad(int raw, const char *mode) {
  unsigned long request;
  size_t size;
  if (strstr(mode, "short")) {
    request = TEST_BLKROTATIONAL;
    size = sizeof(uint16_t);
  } else if (strstr(mode, "int")) {
    request = TEST_BLKBSZGET;
    size = sizeof(uint32_t);
  } else if (strstr(mode, "long")) {
    request = TEST_BLKGETSIZE;
    size = sizeof(unsigned long);
  } else {
    request = TEST_BLKGETSIZE64;
    size = sizeof(uint64_t);
  }

  void *argument = calloc(1, size - 1);
  if (!argument) {
    return 1;
  }
  (void)callIoctl(raw, -1, request, (unsigned long)argument);
  free(argument);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (strcmp(argv[1], "good") == 0) {
    return testGood();
  }
  if (strncmp(argv[1], "bad-", 4) != 0) {
    return 2;
  }
  return testBad(strstr(argv[1], "syscall") != NULL, argv[1]);
}
