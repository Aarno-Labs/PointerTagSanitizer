// REQUIRES: glibc-baseline
// RUN: %glibc_native -O2 -g -pthread -fno-builtin %s -o %t
// RUN: env GLIBC_BASELINE_SMOKE=yes %run %t baseline


// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Exercise the installed static glibc before enabling PTSan instrumentation.
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <gnu/libc-version.h>
#include <pthread.h>
#include <semaphore.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

_Static_assert(__GLIBC__ == 2 && __GLIBC_MINOR__ == 43,
               "This baseline requires the glibc 2.43 headers");

static _Thread_local int tls_value = 17;
static int constructor_ran;
static pthread_key_t key;
static sem_t ready;
static int pipe_fds[2];
static volatile sig_atomic_t signal_seen;

__attribute__((constructor)) static void initialize(void) {
  assert(tls_value == 17);
  char *p = strdup("constructor");
  assert(p && strcmp(p, "constructor") == 0);
  free(p);
  constructor_ran = 1;
}

struct thread_result {
  int destructors;
  int cleanups;
};

static void destroy(void *arg) {
  struct thread_result *result = arg;
  assert(tls_value == 29);
  ++result->destructors;
}

static void cleanup(void *arg) {
  struct thread_result *result = arg;
  assert(tls_value == 29);
  ++result->cleanups;
}

static void *worker(void *arg) {
  assert(tls_value == 17);
  tls_value = 29;
  assert(pthread_setspecific(key, arg) == 0);
  return arg;
}

static void *cancel_worker(void *arg) {
  assert(tls_value == 17);
  tls_value = 29;
  assert(pthread_setspecific(key, arg) == 0);
  pthread_cleanup_push(cleanup, arg);
  assert(sem_post(&ready) == 0);
  char byte;
  (void)read(pipe_fds[0], &byte, 1);
  pthread_cleanup_pop(0);
  return NULL;
}

static void handle_signal(int sig) { signal_seen = sig; }

int main(int argc, char **argv) {
  assert(argc == 2 && strcmp(argv[1], "baseline") == 0);
  assert(constructor_ran);
  assert(strcmp(gnu_get_libc_version(), "2.43") == 0);
  const char *env = getenv("GLIBC_BASELINE_SMOKE");
  assert(env && strcmp(env, "yes") == 0);

  unsigned char *p = malloc(32);
  assert(p);
  memset(p, 0x5a, 32);
  p = realloc(p, 128);
  assert(p);
  for (int i = 0; i < 32; ++i)
    assert(p[i] == 0x5a);
  free(p);
  p = calloc(32, 4);
  assert(p);
  for (int i = 0; i < 128; ++i)
    assert(p[i] == 0);
  free(p);
  void *aligned = NULL;
  assert(posix_memalign(&aligned, 64, 123) == 0);
  assert(((uintptr_t)aligned & 63) == 0);
  free(aligned);

  FILE *file = tmpfile();
  assert(file);
  assert(fprintf(file, "baseline %d\n", 43) > 0);
  rewind(file);
  char buffer[32];
  assert(fgets(buffer, sizeof(buffer), file));
  assert(strcmp(buffer, "baseline 43\n") == 0);
  assert(fclose(file) == 0);

  assert(pipe(pipe_fds) == 0);
  assert(write(pipe_fds[1], "hello", 5) == 5);
  assert(read(pipe_fds[0], buffer, 5) == 5);
  assert(memcmp(buffer, "hello", 5) == 0);
  errno = 0;
  assert(close(-1) == -1 && errno == EBADF);
  struct timespec now;
  assert(clock_gettime(CLOCK_MONOTONIC, &now) == 0);

  assert(pthread_key_create(&key, destroy) == 0);
  for (int i = 0; i < 16; ++i) {
    struct thread_result result = {0};
    pthread_t thread;
    void *returned;
    assert(pthread_create(&thread, NULL, worker, &result) == 0);
    assert(pthread_join(thread, &returned) == 0);
    assert(returned == &result && result.destructors == 1);
    assert(tls_value == 17);
  }

  assert(sem_init(&ready, 0, 0) == 0);
  struct thread_result cancelled = {0};
  pthread_t thread;
  void *returned;
  assert(pthread_create(&thread, NULL, cancel_worker, &cancelled) == 0);
  while (sem_wait(&ready) != 0)
    assert(errno == EINTR);
  assert(pthread_cancel(thread) == 0);
  assert(pthread_join(thread, &returned) == 0);
  assert(returned == PTHREAD_CANCELED);
  assert(cancelled.cleanups == 1 && cancelled.destructors == 1);
  assert(sem_destroy(&ready) == 0);
  assert(pthread_key_delete(key) == 0);
  assert(close(pipe_fds[0]) == 0 && close(pipe_fds[1]) == 0);

  struct sigaction action = {.sa_handler = handle_signal};
  assert(sigemptyset(&action.sa_mask) == 0);
  assert(sigaction(SIGUSR1, &action, NULL) == 0);
  assert(raise(SIGUSR1) == 0 && signal_seen == SIGUSR1);
  jmp_buf jump;
  if (setjmp(jump) == 0)
    longjmp(jump, 1);

  printf("glibc %s: startup, allocation, stdio, syscalls, TLS, threads, "
         "cancellation, signals, setjmp: PASS\n", gnu_get_libc_version());
  return 0;
}
