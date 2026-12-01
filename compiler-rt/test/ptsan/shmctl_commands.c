// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates Linux's finite shmctl command set. Structure commands use
// their documented layouts, IPC_RMID/SHM_LOCK/SHM_UNLOCK ignore their buffer,
// and unsupported commands are rejected explicitly.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in status set limits info; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: for api in libc syscall; do \
// RUN:   for layout in status set limits info; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
//
// BAD: Found bad
// REJECTED: PTSan does not support shmctl operation

#define _GNU_SOURCE

#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/syscall.h>
#include <unistd.h>

enum { TestUnknownCommand = 0x7fffffff };

static long call_shmctl(int raw, int shared_memory_id, int command,
                        void *buffer) {
  if (raw) {
    return syscall(SYS_shmctl, shared_memory_id, command, buffer);
  }
  return shmctl(shared_memory_id, command, (struct shmid_ds *)buffer);
}

static int remove_segment(int raw, int shared_memory_id) {
  char ignored_buffer[1];
  return call_shmctl(raw, shared_memory_id, IPC_RMID,
                     ignored_buffer + sizeof(ignored_buffer)) == 0
             ? 0
             : 1;
}

static int test_good_api(int raw) {
  const int shared_memory_id =
      shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
  if (shared_memory_id < 0) {
    return 1;
  }

  struct shmid_ds status = {0};
  if (call_shmctl(raw, shared_memory_id, IPC_STAT, &status) != 0) {
    (void)remove_segment(raw, shared_memory_id);
    return 2;
  }
  if (call_shmctl(raw, shared_memory_id, IPC_SET, &status) != 0) {
    (void)remove_segment(raw, shared_memory_id);
    return 3;
  }

  struct shminfo limits = {0};
  if (call_shmctl(raw, 0, IPC_INFO, &limits) < 0) {
    (void)remove_segment(raw, shared_memory_id);
    return 4;
  }

  struct shm_info info = {0};
  if (call_shmctl(raw, 0, SHM_INFO, &info) < 0) {
    (void)remove_segment(raw, shared_memory_id);
    return 5;
  }

  // These operations interpret the ID as an index. Their kernel result is
  // system-state dependent, but PTSan must recognize their shmid_ds layout.
  (void)call_shmctl(raw, shared_memory_id, SHM_STAT, &status);
  (void)call_shmctl(raw, shared_memory_id, SHM_STAT_ANY, &status);

  char ignored_buffer[1];
  void *ignored = ignored_buffer + sizeof(ignored_buffer);
  (void)call_shmctl(raw, shared_memory_id, SHM_LOCK, ignored);
  (void)call_shmctl(raw, shared_memory_id, SHM_UNLOCK, ignored);

  return remove_segment(raw, shared_memory_id) == 0 ? 0 : 6;
}

static int test_good(void) {
  for (int raw = 0; raw != 2; ++raw) {
    const int result = test_good_api(raw);
    if (result != 0) {
      return result;
    }
  }
  return 0;
}

static int test_bad(int raw, const char *layout) {
  int command;
  int shared_memory_id;
  size_t size;
  if (!strcmp(layout, "status")) {
    command = IPC_STAT;
    shared_memory_id = -1;
    size = sizeof(struct shmid_ds);
  } else if (!strcmp(layout, "set")) {
    command = IPC_SET;
    shared_memory_id = -1;
    size = sizeof(struct shmid_ds);
  } else if (!strcmp(layout, "limits")) {
    command = IPC_INFO;
    shared_memory_id = 0;
    size = sizeof(struct shminfo);
  } else if (!strcmp(layout, "info")) {
    command = SHM_INFO;
    shared_memory_id = 0;
    size = sizeof(struct shm_info);
  } else {
    return 2;
  }

  void *buffer = calloc(1, size - 1);
  if (!buffer) {
    return 1;
  }
  (void)call_shmctl(raw, shared_memory_id, command, buffer);
  free(buffer);
  return 0;
}

static int test_unsupported(int raw) {
  char buffer[1];
  (void)call_shmctl(raw, -1, TestUnknownCommand,
                    buffer + sizeof(buffer));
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
  const char *layout = strrchr(argv[1], '-');
  if (!layout) {
    return 2;
  }
  return test_bad(raw, layout + 1);
}
