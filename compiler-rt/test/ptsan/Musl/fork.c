//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Ordinary fork is permitted so the child can immediately replace its copied
// runtime state with exec. General fork-and-continue support is not guaranteed.
//
// RUN: %ptsan_musl_strict -Wall -Wextra -Werror -o %t %s
// RUN: %run %t fork
// RUN: %run %t underscore-fork
// RUN: %run %t syscall-fork
// RUN: %run %t clone-child-tid
// RUN: not %run %t bad-child-tid 2>&1 | FileCheck %s
// RUN: %ptsan_musl_id32_strict -Wall -Wextra -Werror -o %t.id32 %s
// RUN: %run %t.id32 clone-child-tid
// RUN: not %run %t.id32 bad-child-tid 2>&1 | FileCheck %s
// CHECK: Found bad

#define _GNU_SOURCE

#include <signal.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static int child_tid = -1;

static int waitForExecChild(pid_t pid, const char *self) {
  if (pid < 0) {
    return 1;
  }
  if (pid == 0) {
    execl(self, self, "child", NULL);
    _exit(127);
  }

  int status = 0;
  if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) ||
      WEXITSTATUS(status) != 0) {
    return 2;
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "child")) {
    return 0;
  }
  if (!strcmp(argv[1], "fork")) {
    return waitForExecChild(fork(), argv[0]);
  }
  if (!strcmp(argv[1], "underscore-fork")) {
    return waitForExecChild(_Fork(), argv[0]);
  }
  if (!strcmp(argv[1], "syscall-fork")) {
#ifdef SYS_fork
    return waitForExecChild((pid_t)syscall(SYS_fork), argv[0]);
#else
    return waitForExecChild(
        (pid_t)syscall(SYS_clone, SIGCHLD, 0, 0, 0, 0, 0), argv[0]);
#endif
  }
  if (!strcmp(argv[1], "clone-child-tid") ||
      !strcmp(argv[1], "bad-child-tid")) {
    int *tid = argv[1][0] == 'b' ? malloc(sizeof(int) - 1) : &child_tid;
    if (!tid)
      return 4;
    const int flags = CLONE_CHILD_SETTID | CLONE_CHILD_CLEARTID | SIGCHLD;
    // clone has five arguments; the sixth syscall slot must be ignored.
#ifdef __x86_64__
    pid_t pid = syscall(SYS_clone, flags, 0L, 0L, tid, 0L, 0x1234UL);
#else
    pid_t pid = syscall(SYS_clone, flags, 0L, 0L, 0L, tid, 0x1234UL);
#endif
    // The kernel writes only the child's copy, before returning from clone.
    if (pid == 0) {
      int *returned_tid = NULL;
      if (child_tid != syscall(SYS_gettid) ||
          syscall(SYS_prctl, PR_GET_TID_ADDRESS, &returned_tid, 0L, 0L, 0L,
                  0L) != 0 ||
          returned_tid != tid) {
        _exit(5);
      }
    }
    if (pid > 0 && child_tid != -1)
      return 6;
    return waitForExecChild(pid, argv[0]);
  }
  return 3;
}
