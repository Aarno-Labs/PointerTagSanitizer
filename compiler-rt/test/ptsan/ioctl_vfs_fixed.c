// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise fixed-layout VFS ioctl requests through libc and raw syscall entry
// paths. The flags and version requests encode long but access only an int.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in int xattr label trim clone-range; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in int xattr label trim clone-range; do \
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

struct TestFileCloneRange {
  int64_t src_fd;
  uint64_t src_offset;
  uint64_t src_length;
  uint64_t dest_offset;
};

struct TestFstrimRange {
  uint64_t start;
  uint64_t length;
  uint64_t min_length;
};

struct TestFsxattr {
  uint32_t xflags;
  uint32_t extent_size;
  uint32_t nextents;
  uint32_t project_id;
  uint32_t cow_extent_size;
  unsigned char padding[8];
};

_Static_assert(sizeof(struct TestFileCloneRange) == 32,
               "unexpected file_clone_range ABI");
_Static_assert(sizeof(struct TestFstrimRange) == 24,
               "unexpected fstrim_range ABI");
_Static_assert(sizeof(struct TestFsxattr) == 28, "unexpected fsxattr ABI");

#define TEST_FIGETBSZ _IO(0x00, 2)
#define TEST_FITRIM _IOWR('X', 121, struct TestFstrimRange)
#define TEST_FICLONE _IOW(0x94, 9, int)
#define TEST_FICLONERANGE _IOW(0x94, 13, struct TestFileCloneRange)
#define TEST_FSLABEL_MAX 256
#define TEST_FS_IOC_GETFLAGS _IOR('f', 1, long)
#define TEST_FS_IOC_SETFLAGS _IOW('f', 2, long)
#define TEST_FS_IOC_GETVERSION _IOR('v', 1, long)
#define TEST_FS_IOC_SETVERSION _IOW('v', 2, long)
#define TEST_FS_IOC_FSGETXATTR _IOR('X', 31, struct TestFsxattr)
#define TEST_FS_IOC_FSSETXATTR _IOW('X', 32, struct TestFsxattr)
#define TEST_FS_IOC_GETFSLABEL _IOR(0x94, 49, char[TEST_FSLABEL_MAX])
#define TEST_FS_IOC_SETFSLABEL _IOW(0x94, 50, char[TEST_FSLABEL_MAX])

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
  int integer = 0;
  struct TestFsxattr xattr = {0};
  char label[TEST_FSLABEL_MAX] = {0};
  struct TestFstrimRange trim = {0};
  struct TestFileCloneRange clone_range = {0};

  if (expectEbadf(raw, TEST_FIGETBSZ, (unsigned long)&integer) ||
      expectEbadf(raw, TEST_FS_IOC_GETFLAGS, (unsigned long)&integer) ||
      expectEbadf(raw, TEST_FS_IOC_SETFLAGS, (unsigned long)&integer) ||
      expectEbadf(raw, TEST_FS_IOC_GETVERSION, (unsigned long)&integer) ||
      expectEbadf(raw, TEST_FS_IOC_SETVERSION, (unsigned long)&integer) ||
      expectEbadf(raw, TEST_FS_IOC_FSGETXATTR, (unsigned long)&xattr) ||
      expectEbadf(raw, TEST_FS_IOC_FSSETXATTR, (unsigned long)&xattr) ||
      expectEbadf(raw, TEST_FS_IOC_GETFSLABEL, (unsigned long)label) ||
      expectEbadf(raw, TEST_FS_IOC_SETFSLABEL, (unsigned long)label) ||
      expectEbadf(raw, TEST_FITRIM, (unsigned long)&trim) ||
      expectEbadf(raw, TEST_FICLONERANGE, (unsigned long)&clone_range) ||
      expectEbadf(raw, TEST_FICLONE, 0x1234)) {
    return 1;
  }
  return 0;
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
  if (strstr(mode, "clone-range")) {
    request = TEST_FICLONERANGE;
    size = sizeof(struct TestFileCloneRange);
  } else if (strstr(mode, "xattr")) {
    request = TEST_FS_IOC_FSGETXATTR;
    size = sizeof(struct TestFsxattr);
  } else if (strstr(mode, "label")) {
    request = TEST_FS_IOC_GETFSLABEL;
    size = TEST_FSLABEL_MAX;
  } else if (strstr(mode, "trim")) {
    request = TEST_FITRIM;
    size = sizeof(struct TestFstrimRange);
  } else {
    request = TEST_FS_IOC_GETFLAGS;
    size = sizeof(int);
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
