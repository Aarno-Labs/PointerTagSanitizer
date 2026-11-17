// REQUIRES: glibc-strict || glibc-shared
// RUN: %glibc_cc -fexceptions %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: timeout 30 %run %t exit
// RUN: timeout 30 %run %t cancel
// RUN: timeout 30 %run %t last
// RUN: timeout 30 %run %t return
// RUN: not timeout 30 %run %t stack 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not timeout 30 %run %t tls 2>&1 | FileCheck %s --check-prefix=BAD

// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ptsan_test_interface.h"
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>

static pthread_t initial;
static pthread_key_t key;
static __thread int local = 7;
static int *stack_pointer, *tls_pointer;
static int cleanup_calls, key_calls, automatic_calls;
static int result = 42;
static char mode;

extern volatile uint64_t runtime_thread_count
    __asm__("_ZN7__ptsan11num_threadsE");
__attribute__((noinline, disable_sanitizer_instrumentation))
static uint64_t thread_count(void) {
  return __atomic_load_n(&runtime_thread_count, __ATOMIC_ACQUIRE);
}

static void key_destructor(void *arg) {
  assert(arg == &result && local == 19 && *tls_pointer == 19);
  int *heap = (int *)malloc(sizeof(*heap));
  assert(heap && get_id(heap));
  *heap = 23;
  free(heap);
  if (++key_calls == 1)
    assert(pthread_setspecific(key, arg) == 0);
}

static void cleanup(void *arg) {
  assert(arg == &result && *stack_pointer == 23 && *tls_pointer == 19);
  ++cleanup_calls;
}

#ifdef __cplusplus
struct Guard {
  ~Guard() { ++automatic_calls; }
};
#endif

static void check_destructors(void) {
  assert(cleanup_calls == (mode == 'r' ? 0 : 1));
  assert(key_calls == (mode == 'r' ? 0 : 2));
#ifdef __cplusplus
  assert(automatic_calls == 1);
#endif
}

static void process_exit(void) {
  check_destructors();
  // The last-thread path must keep TLS metadata live through process exit.
  if (mode == 'l' || mode == 'r')
    assert(*tls_pointer == 19);
}

static void *join_initial(void *unused) {
  void *value;
  assert(pthread_join(initial, &value) == 0);
  assert(value == (mode == 'c' ? PTHREAD_CANCELED : &result));
  // glibc publishes the main thread's join result before its final SYS_exit.
  // Wait for runtime teardown before inspecting retired stack/TLS metadata.
  while (thread_count() != 1)
    sched_yield();
  check_destructors();
  assert(get_id(stack_pointer) && get_id(tls_pointer));
  assert(ptsan_get_size(get_id(stack_pointer)) == 0);
  assert(ptsan_get_size(get_id(tls_pointer)) == 0);
  if (mode == 's')
    result = *(volatile int *)stack_pointer;
  if (mode == 't')
    result = *(volatile int *)tls_pointer;
  exit(0);
}

int main(int argc, char **argv) {
  mode = argc > 1 ? argv[1][0] : 'e';
  int stack = 23;
  stack_pointer = &stack;
  local = 19;
  tls_pointer = &local;
  initial = pthread_self();
  assert(atexit(process_exit) == 0);
  assert(pthread_key_create(&key, key_destructor) == 0);
  assert(pthread_setspecific(key, &result) == 0);
#ifdef __cplusplus
  Guard guard;
#endif
  if (mode != 'l' && mode != 'r') {
    pthread_t worker;
    assert(pthread_create(&worker, NULL, join_initial, NULL) == 0);
  }
  pthread_cleanup_push(cleanup, &result);
  if (mode == 'c') {
    assert(pthread_cancel(initial) == 0);
    pthread_testcancel();
    abort();
  }
  if (mode != 'r')
    pthread_exit(&result);
  pthread_cleanup_pop(0);
  return 0;
}
