// REQUIRES: glibc-instrumented
// RUN: %glibc_cc %if glibc-strict %{ -DPTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID %} %s -o %t
// RUN: timeout 30 %run %t return
// RUN: timeout 30 %run %t exit
// RUN: timeout 30 %run %t detach
// RUN: timeout 30 %run %t cancel
// RUN: timeout 30 %run %t arena
// RUN: env GLIBC_TUNABLES=glibc.mem.decorate_maps=1 timeout 30 %run %t arena


// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

extern volatile uint64_t runtime_thread_count
    __asm__("_ZN7__ptsan11num_threadsE");
__attribute__((noinline, disable_sanitizer_instrumentation))
static uint64_t thread_count(void) {
  return __atomic_load_n(&runtime_thread_count, __ATOMIC_RELAXED);
}

#if defined(FORCE_CLONE_FALLBACK) || defined(FORCE_CLONE_FAILURE)
// Substitute only the native clone3 entry: exercise glibc's existing fallback
// or failure handling after PTSan has allocated its thread record.
int __clone3(void *args, size_t size, int (*callback)(void *), void *arg) {
#ifdef FORCE_CLONE_FAILURE
  errno = EAGAIN;
#else
  errno = ENOSYS;
#endif
  return -1;
}
#endif

static _Thread_local int tls = 7;
static pthread_key_t key;
struct state {
  char mode;
  int destructors;
  int *tls_pointer;
  int *stack_pointer;
};

static void destroy(void *arg) {
  struct state *state = arg;
  assert(tls == 19 && *state->tls_pointer == 19);
  // Native unwinder allocations must not disable tagging in user callbacks.
  int *heap = malloc(sizeof(*heap));
  assert(heap && get_id(heap));
  *heap = 42;
  free(heap);
  __atomic_store_n(&state->destructors, 1, __ATOMIC_RELEASE);
}

// glibc marks allocations from a secondary arena with NON_MAIN_ARENA (4).
// Check that native arena creation succeeded instead of silently falling back
// to the main heap after a misdecoded mprotect address.
__attribute__((noinline, disable_sanitizer_instrumentation))
static int from_thread_arena(void *pointer) {
  size_t *raw = (size_t *)ptsan_get_address(pointer);
  return (raw[-1] & 4) != 0;
}

static void *worker(void *arg) {
  struct state *state = arg;
  int local = 23;
  int *clear_child_tid = NULL;
  assert(prctl(PR_GET_TID_ADDRESS, &clear_child_tid, 0UL, 0UL, 0UL) == 0);
#ifdef PTSAN_EXPECT_TAGGED_CLEAR_CHILD_TID
  assert(get_id(clear_child_tid));
#endif
  volatile int clear_child_tid_value = *clear_child_tid;
  (void)clear_child_tid_value;
  if (state->mode == 'a') {
    void *blocks[64];
    for (int i = 0; i < 64; ++i) {
      blocks[i] = malloc(8192);
      assert(blocks[i] && from_thread_arena(blocks[i]));
      *(volatile int *)blocks[i] = i;
    }
    for (int i = 0; i < 64; ++i)
      free(blocks[i]);
  }
  assert(tls == 7);
  tls = 19;
  state->tls_pointer = &tls;
  state->stack_pointer = &local;
  assert(pthread_setspecific(key, state) == 0);
  if (state->mode == 'c') {
    assert(pthread_cancel(pthread_self()) == 0);
    pthread_testcancel();
    abort();
  }
  if (state->mode == 'e')
    pthread_exit(arg);
  return arg;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  uint64_t before = thread_count();
  assert(pthread_key_create(&key, destroy) == 0);
  // Repeated creation also exercises glibc's cached-stack reuse.
  for (int i = 0; i < 32; ++i) {
    struct state state = {.mode = argv[1][0]};
    pthread_t thread;
#ifdef FORCE_CLONE_FAILURE
    assert(pthread_create(&thread, NULL, worker, &state) == EAGAIN);
#else
    assert(pthread_create(&thread, NULL, worker, &state) == 0);
    if (state.mode == 'd') {
      assert(pthread_detach(thread) == 0);
      // glibc caches detached stacks, so an unmap is not an exit indicator.
      while (thread_count() != before)
        sched_yield();
    } else {
      void *result;
      assert(pthread_join(thread, &result) == 0);
      assert(result == (state.mode == 'c' ? PTHREAD_CANCELED : &state));
    }
    assert(__atomic_load_n(&state.destructors, __ATOMIC_ACQUIRE) == 1);
    assert(tls == 7);
    assert(get_id(state.tls_pointer) && get_id(state.stack_pointer));
    assert(ptsan_get_size(get_id(state.tls_pointer)) == 0);
    assert(ptsan_get_size(get_id(state.stack_pointer)) == 0);
#endif
    assert(thread_count() == before);
  }
#ifndef FORCE_CLONE_FAILURE
  // x86-64 glibc installs SIGSETXID (33) on first pthread_create. Querying and
  // restoring it exercises both directions of the libc signal-entry lookup.
  struct {
    void (*handler)(int);
    unsigned long flags;
    void (*restorer)(void);
    unsigned long mask;
  } action;
  assert(syscall(SYS_rt_sigaction, 33, NULL, &action, sizeof(action.mask)) == 0);
  assert(action.handler != NULL);
  assert(syscall(SYS_rt_sigaction, 33, &action, NULL, sizeof(action.mask)) == 0);
#endif
  assert(pthread_key_delete(key) == 0);
  return 0;
}
