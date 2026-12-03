//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise the shared syscall dispatcher with zero through six arguments,
// nested tagged buffers, raw success counts, errno, and mapping lifetimes.
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#ifndef SYS_openat2
#define SYS_openat2 437
#endif

// Keep this test independent of the kernel headers in the musl sysroot.
struct ptsan_iocb {
  uint64_t data;
  uint32_t key;
  uint32_t rw_flags;
  uint16_t opcode;
  int16_t priority;
  uint32_t fd;
  uint64_t buffer;
  uint64_t byte_count;
  int64_t offset;
  uint64_t reserved;
  uint32_t flags;
  uint32_t resfd;
};

struct ptsan_io_event {
  uint64_t data;
  uint64_t control;
  int64_t result;
  int64_t result2;
};

struct ptsan_open_how {
  uint64_t flags;
  uint64_t mode;
  uint64_t resolve;
};

struct ptsan_sched_attr {
  uint32_t size;
  uint32_t policy;
  uint64_t flags;
  int32_t nice;
  uint32_t priority;
  uint64_t runtime;
  uint64_t deadline;
  uint64_t period;
  uint32_t util_min;
  uint32_t util_max;
};

static void test_aio_read(int bad_buffer, int use_pgetevents) {
  unsigned long *context = malloc(sizeof(*context));
  assert(context && get_id(context) != 0);
  *context = 0;
  long setup_result = syscall(SYS_io_setup, 1, context);
  if (setup_result != 0) {
    assert(!bad_buffer);
    assert(errno != EFAULT);
    free(context);
    return;
  }

  static const char contents[] = "native AIO";
  int fd = -1;
  char path[] = "/tmp/ptsan-aio-XXXXXX";
  if (!bad_buffer) {
    fd = mkstemp(path);
    assert(fd >= 0);
    assert(unlink(path) == 0);
    assert(write(fd, contents, sizeof(contents)) == sizeof(contents));
  }

  char *buffer = malloc(bad_buffer ? 1 : sizeof(contents));
  struct ptsan_iocb *control = calloc(1, sizeof(*control));
  struct ptsan_iocb **controls = malloc(sizeof(*controls));
  assert(buffer && control && controls);
  assert(get_id(buffer) != 0 && get_id(control) != 0);
  control->opcode = 0; // IOCB_CMD_PREAD
  control->fd = fd;
  control->buffer = (uint64_t)(uintptr_t)buffer;
  control->byte_count = sizeof(contents);
  control->data = 0x12345678;
  controls[0] = control;

  long submit_result = syscall(SYS_io_submit, *context, 1, controls);
  if (bad_buffer) {
    // The PTSan bounds check above should abort before the syscall returns.
    return;
  }
  assert(submit_result == 1);
  assert(control->buffer == (uint64_t)(uintptr_t)buffer);

  struct ptsan_io_event *event = calloc(1, sizeof(*event));
  assert(event);
#ifdef SYS_io_pgetevents
  if (use_pgetevents) {
    uint64_t *signal_mask = calloc(1, sizeof(*signal_mask));
    assert(signal_mask && get_id(signal_mask) != 0);
    struct {
      void *mask;
      size_t size;
    } descriptor = {signal_mask, sizeof(*signal_mask)};
    assert(syscall(SYS_io_pgetevents, *context, 1, 1, event, NULL,
                   &descriptor) == 1);
    free(signal_mask);
  } else {
    assert(syscall(SYS_io_getevents, *context, 1, 1, event, NULL) == 1);
  }
#else
  assert(!use_pgetevents);
  assert(syscall(SYS_io_getevents, *context, 1, 1, event, NULL) == 1);
#endif
  assert(event->control == (uint64_t)(uintptr_t)control);
  assert(event->data == control->data);
  assert(event->result == sizeof(contents));
  assert(memcmp(buffer, contents, sizeof(contents)) == 0);
  assert(syscall(SYS_io_destroy, *context) == 0);

  close(fd);
  free(event);
  free(controls);
  free(control);
  free(buffer);
  free(context);
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "io-setup-bad") == 0) {
    unsigned long *context = malloc(sizeof(*context) - 1);
    assert(context);
    syscall(SYS_io_setup, 1, context);
    return 1;
  }

  if (argc > 1 && strcmp(argv[1], "io-submit-bad") == 0) {
    test_aio_read(1, 0);
    return 1;
  }

  if (argc > 1 && strcmp(argv[1], "openat2-bad") == 0) {
    char path[] = "/dev/null";
    void *how = calloc(1, sizeof(struct ptsan_open_how) - 1);
    assert(how);
    syscall(SYS_openat2, AT_FDCWD, path, how,
            sizeof(struct ptsan_open_how));
    return 1;
  }

  if (argc > 1 && strcmp(argv[1], "sched-getattr-bad") == 0) {
    void *attributes = calloc(1, 48 - 1);
    assert(attributes);
    syscall(SYS_sched_getattr, 0, attributes, 48, 0);
    return 1;
  }

  if (argc > 1 && strcmp(argv[1], "sched-setattr-bad") == 0) {
    uint32_t *attributes = calloc(1, 48 - 1);
    assert(attributes);
    *attributes = 48;
    syscall(SYS_sched_setattr, 0, attributes, 0);
    return 1;
  }

  if (argc > 1) {
    char *buffer = malloc(4);
    assert(buffer);
    syscall(SYS_write, -1, buffer, (size_t)5);
    return 1;
  }

  errno = EDOM;
  assert(syscall(SYS_getpid) == getpid());
  assert(errno == EDOM);
  assert(syscall(SYS_close, -1) == -1);
  assert(errno == EBADF);
  assert(syscall(-1L) == -1);
  assert(errno == ENOSYS);

#ifdef SYS_time
  time_t seconds;
  assert(syscall(SYS_time, &seconds) == seconds && seconds > 0);
  assert(syscall(SYS_time, NULL) > 0);
#endif

  int pipes[2];
  assert(syscall(SYS_pipe2, pipes, 0) == 0);
  char message[] = "shared syscall";
  struct iovec vectors[] = {{message, 6}, {message + 6, sizeof(message) - 6}};
  assert(syscall(SYS_writev, pipes[1], vectors, 2) == sizeof(message));
  char output[sizeof(message)];
  assert(syscall(SYS_read, pipes[0], output, sizeof(output)) == sizeof(output));
  assert(memcmp(message, output, sizeof(message)) == 0);
  assert(syscall(SYS_close, pipes[0]) == 0);
  assert(syscall(SYS_close, pipes[1]) == 0);

  test_aio_read(0, 0);
#ifdef SYS_io_pgetevents
  test_aio_read(0, 1);
#endif

  char path[] = "/dev/null";
  long fd = syscall(SYS_openat, AT_FDCWD, path, O_RDONLY, 0);
  assert(fd >= 0);
  struct ptsan_open_how how = {.flags = O_RDONLY};
  long openat2_fd = syscall(SYS_openat2, AT_FDCWD, path, &how, sizeof(how));
  if (openat2_fd < 0) {
    assert(errno == ENOSYS);
  } else {
    assert(syscall(SYS_close, openat2_fd) == 0);
  }
  struct statx status;
  assert(syscall(SYS_statx, AT_FDCWD, path, 0, STATX_TYPE, &status) == 0);
  assert(syscall(SYS_close, fd) == 0);

  size_t mask_size = 4096;
  void *mask = malloc(mask_size);
  assert(mask && get_id(mask) != 0);
  long mask_bytes = syscall(SYS_sched_getaffinity, 0, mask_size, mask);
  assert(mask_bytes > 0 && mask_bytes <= mask_size);
  assert(syscall(SYS_sched_setaffinity, 0, (size_t)mask_bytes, mask) == 0);
  free(mask);

  struct ptsan_sched_attr *attributes = calloc(1, sizeof(*attributes));
  assert(attributes && get_id(attributes) != 0);
  assert(syscall(SYS_sched_getattr, 0, attributes, sizeof(*attributes), 0) ==
         0);
  assert(attributes->size >= 48 && attributes->size <= sizeof(*attributes));
  assert(syscall(SYS_sched_setattr, 0, attributes, 0) == 0);
  free(attributes);

  size_t page_size = sysconf(_SC_PAGESIZE);
  errno = EDOM;
  char *mapping = (char *)syscall(SYS_mmap, NULL, page_size,
                                 PROT_READ | PROT_WRITE,
                                 MAP_PRIVATE | MAP_ANONYMOUS, -1, (long)0);
  assert(mapping != MAP_FAILED && get_id(mapping) != 0);
  assert(errno == EDOM);
  mapping[0] = 42;
  assert(syscall(SYS_mprotect, mapping, page_size, PROT_READ) == 0);
  assert(mapping[0] == 42);
  assert(syscall(SYS_munmap, mapping, page_size) == 0);
  return 0;
}
