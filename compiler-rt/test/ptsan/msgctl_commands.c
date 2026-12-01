// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates Linux's finite msgctl command set. Structure commands use
// their documented layouts, IPC_RMID ignores its buffer, and unsupported
// commands are rejected explicitly.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: for api in libc syscall; do \
// RUN:   for layout in status info; do \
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
// RUN:   for layout in status info; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unsupported-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=REJECTED %s || exit 1; \
// RUN: done
//
// BAD: Found bad
// REJECTED: PTSan does not support msgctl operation

#define _GNU_SOURCE

#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/syscall.h>
#include <unistd.h>

enum { TestUnknownCommand = 0x7fffffff };

static long call_msgctl(int raw, int queue_id, int command, void *buffer) {
  if (raw) {
    return syscall(SYS_msgctl, queue_id, command, buffer);
  }
  return msgctl(queue_id, command, (struct msqid_ds *)buffer);
}

static int remove_queue(int raw, int queue_id) {
  char ignored_buffer[1];
  return call_msgctl(raw, queue_id, IPC_RMID,
                     ignored_buffer + sizeof(ignored_buffer)) == 0
             ? 0
             : 1;
}

static int test_good_api(int raw) {
  const int queue_id = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
  if (queue_id < 0) {
    return 1;
  }

  struct msqid_ds status = {0};
  if (call_msgctl(raw, queue_id, IPC_STAT, &status) != 0) {
    (void)remove_queue(raw, queue_id);
    return 2;
  }
  if (call_msgctl(raw, queue_id, IPC_SET, &status) != 0) {
    (void)remove_queue(raw, queue_id);
    return 3;
  }

  struct msginfo info = {0};
  if (call_msgctl(raw, 0, IPC_INFO, &info) < 0 ||
      call_msgctl(raw, 0, MSG_INFO, &info) < 0) {
    (void)remove_queue(raw, queue_id);
    return 4;
  }

  // These operations interpret queue_id as an index. Their kernel result is
  // system-state dependent, but PTSan must recognize their msqid_ds layout.
  (void)call_msgctl(raw, queue_id, MSG_STAT, &status);
  (void)call_msgctl(raw, queue_id, MSG_STAT_ANY, &status);

  return remove_queue(raw, queue_id) == 0 ? 0 : 5;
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

static int test_bad(int raw, int info_layout) {
  const size_t size =
      info_layout ? sizeof(struct msginfo) : sizeof(struct msqid_ds);
  void *buffer = calloc(1, size - 1);
  if (!buffer) {
    return 1;
  }
  (void)call_msgctl(raw, info_layout ? 0 : -1,
                    info_layout ? IPC_INFO : IPC_STAT, buffer);
  free(buffer);
  return 0;
}

static int test_unsupported(int raw) {
  char buffer[1];
  (void)call_msgctl(raw, -1, TestUnknownCommand,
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
  const int info_layout = strstr(argv[1], "-info") != NULL;
  return test_bad(raw, info_layout);
}
