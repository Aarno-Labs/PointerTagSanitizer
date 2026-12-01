// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise variable-tail VFS ioctl requests through libc and raw syscall entry
// paths. Counts rejected by Linux must not make PTSan validate the unused tail.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in fiemap dedupe; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in fiemap dedupe; do \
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

struct TestFiemapExtent {
  uint64_t logical;
  uint64_t physical;
  uint64_t length;
  uint64_t reserved64[2];
  uint32_t flags;
  uint32_t reserved[3];
};

struct TestFiemap {
  uint64_t start;
  uint64_t length;
  uint32_t flags;
  uint32_t mapped_extents;
  uint32_t extent_count;
  uint32_t reserved;
  struct TestFiemapExtent extents[];
};

struct TestFileDedupeRangeInfo {
  int64_t dest_fd;
  uint64_t dest_offset;
  uint64_t bytes_deduped;
  int32_t status;
  uint32_t reserved;
};

struct TestFileDedupeRange {
  uint64_t src_offset;
  uint64_t src_length;
  uint16_t dest_count;
  uint16_t reserved1;
  uint32_t reserved2;
  struct TestFileDedupeRangeInfo info[];
};

_Static_assert(sizeof(struct TestFiemapExtent) == 56,
               "unexpected fiemap_extent ABI");
_Static_assert(sizeof(struct TestFiemap) == 32, "unexpected fiemap ABI");
_Static_assert(sizeof(struct TestFileDedupeRangeInfo) == 32,
               "unexpected file_dedupe_range_info ABI");
_Static_assert(sizeof(struct TestFileDedupeRange) == 24,
               "unexpected file_dedupe_range ABI");

#define TEST_FS_IOC_FIEMAP _IOWR('f', 11, struct TestFiemap)
#define TEST_FIDEDUPERANGE _IOWR(0x94, 54, struct TestFileDedupeRange)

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
  const size_t fiemap_size =
      sizeof(struct TestFiemap) + 2 * sizeof(struct TestFiemapExtent);
  struct TestFiemap *fiemap = calloc(1, fiemap_size);
  const size_t dedupe_size = sizeof(struct TestFileDedupeRange) +
                             2 * sizeof(struct TestFileDedupeRangeInfo);
  struct TestFileDedupeRange *dedupe = calloc(1, dedupe_size);
  if (!fiemap || !dedupe) {
    free(fiemap);
    free(dedupe);
    return 1;
  }

  fiemap->extent_count = 2;
  dedupe->dest_count = 2;
  int failed =
      expectEbadf(raw, TEST_FS_IOC_FIEMAP, (unsigned long)fiemap) ||
      expectEbadf(raw, TEST_FIDEDUPERANGE, (unsigned long)dedupe);
  free(fiemap);
  free(dedupe);

  struct TestFiemap empty_fiemap = {0};
  struct TestFileDedupeRange empty_dedupe = {0};
  failed |=
      expectEbadf(raw, TEST_FS_IOC_FIEMAP, (unsigned long)&empty_fiemap) ||
      expectEbadf(raw, TEST_FIDEDUPERANGE, (unsigned long)&empty_dedupe);

  struct TestFiemap rejected_fiemap = {.extent_count = UINT32_MAX};
  const size_t dedupe_count_end =
      __builtin_offsetof(struct TestFileDedupeRange, dest_count) +
      sizeof(uint16_t);
  void *rejected_dedupe = calloc(1, dedupe_count_end);
  if (!rejected_dedupe) {
    return 1;
  }
  const uint16_t rejected_dedupe_count = UINT16_MAX;
  memcpy((char *)rejected_dedupe +
             __builtin_offsetof(struct TestFileDedupeRange, dest_count),
         &rejected_dedupe_count, sizeof(rejected_dedupe_count));
  failed |= expectEbadf(raw, TEST_FS_IOC_FIEMAP,
                        (unsigned long)&rejected_fiemap) ||
            expectEbadf(raw, TEST_FIDEDUPERANGE,
                        (unsigned long)rejected_dedupe);
  free(rejected_dedupe);
  return failed;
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
  if (strstr(mode, "fiemap")) {
    request = TEST_FS_IOC_FIEMAP;
    size = sizeof(struct TestFiemap) + 2 * sizeof(struct TestFiemapExtent);
  } else {
    request = TEST_FIDEDUPERANGE;
    size = sizeof(struct TestFileDedupeRange) +
           2 * sizeof(struct TestFileDedupeRangeInfo);
  }

  void *argument = calloc(1, size - 1);
  if (!argument) {
    return 1;
  }
  if (request == TEST_FS_IOC_FIEMAP) {
    ((struct TestFiemap *)argument)->extent_count = 2;
  } else {
    ((struct TestFileDedupeRange *)argument)->dest_count = 2;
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
