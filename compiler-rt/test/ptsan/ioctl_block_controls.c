// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise generic fixed-layout block-device controls through libc and raw
// syscall entry paths.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in int range geometry; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in int range geometry; do \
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

#define TEST_BLKROSET _IO(0x12, 93)
#define TEST_BLKRRPART _IO(0x12, 95)
#define TEST_BLKFLSBUF _IO(0x12, 97)
#define TEST_BLKRASET _IO(0x12, 98)
#define TEST_BLKFRASET _IO(0x12, 100)
#define TEST_BLKBSZSET _IOW(0x12, 113, size_t)
#define TEST_BLKDISCARD _IO(0x12, 119)
#define TEST_BLKSECDISCARD _IO(0x12, 125)
#define TEST_BLKZEROOUT _IO(0x12, 127)
#define TEST_HDIO_GETGEO 0x0301

struct TestHdGeometry {
  uint8_t heads;
  uint8_t sectors;
  uint16_t cylinders;
  unsigned long start;
};

static long callPointerIoctl(int raw, int fd, unsigned long request,
                             void *argument) {
  if (raw) {
    return syscall(SYS_ioctl, fd, request, argument);
  }
  return ioctl(fd, request, argument);
}

static long callImmediateIoctl(int raw, int fd, unsigned long request,
                               unsigned long argument) {
  if (raw) {
    return syscall(SYS_ioctl, fd, request, argument);
  }
  return ioctl(fd, request, argument);
}

static long callNoArgumentIoctl(int raw, int fd, unsigned long request) {
  if (raw) {
    return syscall(SYS_ioctl, fd, request, 0UL);
  }
  return ioctl(fd, request);
}

static int expectPointerEbadf(int raw, unsigned long request, void *argument) {
  errno = 0;
  return callPointerIoctl(raw, -1, request, argument) != -1 || errno != EBADF;
}

static int expectImmediateEbadf(int raw, unsigned long request,
                                unsigned long argument) {
  errno = 0;
  return callImmediateIoctl(raw, -1, request, argument) != -1 ||
         errno != EBADF;
}

static int expectNoArgumentEbadf(int raw, unsigned long request) {
  errno = 0;
  return callNoArgumentIoctl(raw, -1, request) != -1 || errno != EBADF;
}

static int testGoodApi(int raw) {
  int int_input = 0;
  uint64_t range[2] = {0, 0};
  struct TestHdGeometry geometry = {0};

  return expectPointerEbadf(raw, TEST_BLKROSET, &int_input) ||
         expectPointerEbadf(raw, TEST_BLKBSZSET, &int_input) ||
         expectPointerEbadf(raw, TEST_BLKDISCARD, range) ||
         expectPointerEbadf(raw, TEST_BLKSECDISCARD, range) ||
         expectPointerEbadf(raw, TEST_BLKZEROOUT, range) ||
         expectImmediateEbadf(raw, TEST_BLKRASET, 1) ||
         expectImmediateEbadf(raw, TEST_BLKFRASET, 1) ||
         expectNoArgumentEbadf(raw, TEST_BLKRRPART) ||
         expectNoArgumentEbadf(raw, TEST_BLKFLSBUF) ||
         expectPointerEbadf(raw, TEST_HDIO_GETGEO, &geometry);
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
  if (strstr(mode, "int")) {
    request = TEST_BLKBSZSET;
    size = sizeof(int);
  } else if (strstr(mode, "range")) {
    request = TEST_BLKDISCARD;
    size = 2 * sizeof(uint64_t);
  } else {
    request = TEST_HDIO_GETGEO;
    size = sizeof(struct TestHdGeometry);
  }

  void *argument = calloc(1, size - 1);
  if (!argument) {
    return 1;
  }
  (void)callPointerIoctl(raw, -1, request, argument);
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
