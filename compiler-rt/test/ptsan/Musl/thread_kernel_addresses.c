//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Exercise public musl APIs whose thread operations pass immediate or retained
// addresses through futex and clone on both x86-64 and AArch64.
// Returning a worker and joining it also exercises tagless stack cleanup
// through SYS_munmap. The x86-only arch_prctl checks live in arch_prctl.c.
//
// RUN: %ptsan_musl_strict -DPTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID -pthread -o %t %s
// RUN: %run %t
// RUN: %ptsan_musl_id32_strict -DPTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID -pthread -o %t.id32 %s
// RUN: %run %t.id32

#define _GNU_SOURCE

#include "../Inputs/ptsan_test_interface.h"
#ifdef PTSAN_CHECK_ROBUST_LIST
#include <linux/futex.h>
#endif
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#ifdef PTSAN_CHECK_ROBUST_LIST
#include <sys/syscall.h>
#include <unistd.h>
#endif

struct thread_state {
  pthread_mutex_t mutex;
  pthread_cond_t condition;
  int worker_ready;
  int worker_can_exit;
};

static int check_clear_child_tid(void) {
  int *clear_child_tid = NULL;
  if (prctl(PR_GET_TID_ADDRESS, &clear_child_tid, 0UL, 0UL, 0UL) != 0) {
    return 1;
  }
#ifdef PTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID
  if (!get_id(clear_child_tid)) {
    return 1;
  }
#endif
  volatile int clear_child_tid_value = *clear_child_tid;
  (void)clear_child_tid_value;
  return 0;
}

#ifdef PTSAN_CHECK_ROBUST_LIST
static int check_robust_list(void) {
  for (int attempt = 0; attempt != 2; ++attempt) {
    struct robust_list_head *head = NULL;
    size_t size = 0;
    if (syscall(SYS_get_robust_list, 0, &head, &size) != 0 || !head ||
        size != sizeof(*head)) {
      return 1;
    }
#ifdef PTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID
    if (!get_id(head)) {
      return 1;
    }
#endif
    volatile long futex_offset = head->futex_offset;
    (void)futex_offset;
  }
  return 0;
}
#endif

static void *worker(void *argument) {
  if (check_clear_child_tid() != 0) {
    return (void *)11;
  }
#ifdef PTSAN_CHECK_ROBUST_LIST
  if (check_robust_list() != 0) {
    return (void *)12;
  }
#endif

  struct thread_state *state = (struct thread_state *)argument;
  if (pthread_mutex_lock(&state->mutex) != 0) {
    return (void *)1;
  }

  state->worker_ready = 1;
  if (pthread_cond_signal(&state->condition) != 0) {
    pthread_mutex_unlock(&state->mutex);
    return (void *)2;
  }

  while (!state->worker_can_exit) {
    if (pthread_cond_wait(&state->condition, &state->mutex) != 0) {
      pthread_mutex_unlock(&state->mutex);
      return (void *)3;
    }
  }

  if (pthread_mutex_unlock(&state->mutex) != 0) {
    return (void *)4;
  }
  return NULL;
}

int main(void) {
  if (check_clear_child_tid() != 0) {
    return 1;
  }
#ifdef PTSAN_CHECK_ROBUST_LIST
  if (check_robust_list() != 0) {
    return 13;
  }
#endif

  struct thread_state state;
  memset(&state, 0, sizeof(struct thread_state));
  if (pthread_mutex_init(&state.mutex, NULL) != 0) {
    return 2;
  }
  if (pthread_cond_init(&state.condition, NULL) != 0) {
    pthread_mutex_destroy(&state.mutex);
    return 3;
  }

  pthread_t thread;
  if (pthread_create(&thread, NULL, worker, &state) != 0) {
    pthread_cond_destroy(&state.condition);
    pthread_mutex_destroy(&state.mutex);
    return 4;
  }

  int result = 0;
  if (pthread_mutex_lock(&state.mutex) != 0) {
    result = 5;
  } else {
    while (!state.worker_ready) {
      if (pthread_cond_wait(&state.condition, &state.mutex) != 0) {
        result = 6;
        break;
      }
    }
    state.worker_can_exit = 1;
    if (pthread_cond_signal(&state.condition) != 0 && !result) {
      result = 7;
    }
    if (pthread_mutex_unlock(&state.mutex) != 0 && !result) {
      result = 8;
    }
  }

  void *worker_result = NULL;
  if (pthread_join(thread, &worker_result) != 0 && !result) {
    result = 9;
  }
  if (worker_result && !result) {
    result = 10;
  }
  if (pthread_cond_destroy(&state.condition) != 0 && !result) {
    result = 11;
  }
  if (pthread_mutex_destroy(&state.mutex) != 0 && !result) {
    result = 12;
  }
  return result;
}
