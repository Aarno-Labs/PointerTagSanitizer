// REQUIRES: glibc-static
// RUN: %glibc_cc %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t
// RUN: not %run %t cancel 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t random 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t time 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t seconds 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/time.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

// Exercise the real cancellation assembly without claiming thread-lifecycle
// support. A zero flag leaves cancellation enabled but not pending.
extern long __syscall_cancel_arch(volatile int *, long, long, long, long,
                                  long, long, long);

int main(int argc, char **argv) {
  char *buffer = malloc(8);
  assert(buffer && get_id(buffer));
  char mode = argc > 1 ? argv[1][0] : 'g';
  size_t size = mode == 'g' ? 8 : 9;
  volatile int cancel = 0;
  int fd = open("/dev/zero", O_RDONLY);
  assert(fd >= 0);
  if (mode == 'g' || mode == 'c') {
    assert(__syscall_cancel_arch(&cancel, SYS_read, fd, (long)buffer, size,
                                 0, 0, 0) == size);
    assert(buffer[7] == 0);
  }
  if (mode == 'r')
    getrandom(buffer, size, 0);
  if (mode == 't')
    clock_gettime(CLOCK_REALTIME, (struct timespec *)buffer);
  if (mode == 's')
    time((time_t *)(buffer + 1));
  if (mode == 'g') {
    struct timespec ts;
    struct timeval tv;
    time_t seconds;
    unsigned cpu, node;
    assert(clock_gettime(CLOCK_REALTIME, &ts) == 0);
    assert(gettimeofday(&tv, 0) == 0 && time(&seconds) > 0);
    assert(getcpu(&cpu, &node) == 0);
    assert(getrandom(buffer, 8, 0) == 8);
    errno = EDOM;
    assert(access("/dev/zero", R_OK) == 0 && errno == EDOM);
    assert(access("/ptsan-does-not-exist", R_OK) == -1 && errno == ENOENT);
    char *mapping = mmap(0, 4096, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(mapping != MAP_FAILED && get_id(mapping));
    mapping[0] = 42;
    assert(mprotect(mapping, 4096, PROT_READ) == 0 && mapping[0] == 42);
    assert(munmap(mapping, 4096) == 0);
    // Force a native allocator mapping and its raw __munmap path.
    void *large = malloc(4 * 1024 * 1024);
    assert(large);
    free(large);
  }
  assert(close(fd) == 0);
  free(buffer);
  return 0;
}
