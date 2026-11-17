//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: %clang_ptsan -g -O2 -pthread -o cleanup-o2 %s
// RUN: ./cleanup-o2
// RUN: ./cleanup-o2 read
// RUN: %clang_ptsan_id32 -O2 -pthread -o cleanup-id32 %s
// RUN: ./cleanup-id32
// RUN: ./cleanup-id32 read
// RUN: %clang_ptsan -O2 -pthread -fexceptions -o cleanup-exceptions %s
// RUN: ./cleanup-exceptions sem
// RUN: %clang_ptsan_id32 -O2 -pthread -fexceptions -o cleanup-exceptions-id32 %s
// RUN: ./cleanup-exceptions-id32 sem

#define _DEFAULT_SOURCE 1
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <unistd.h>

static atomic_int cleanup_installed;
static atomic_int cleanup_ran;
static int block_in_read, block_in_sem, pipefd[2];
static sem_t sem;

static void cleanup(void *arg) {
  atomic_store_explicit(&cleanup_ran, 1, memory_order_relaxed);
  if (pthread_mutex_unlock(arg) != 0)
    abort();
}

static void *worker(void *arg) {
  pthread_mutex_t *mutex = arg;

  if (pthread_mutex_lock(mutex) != 0)
    abort();

  pthread_cleanup_push(cleanup, mutex);
  atomic_store_explicit(&cleanup_installed, 1, memory_order_release);

  for (;;) {
    if (block_in_sem) {
      sem_wait(&sem);
    } else if (block_in_read) {
      char byte;
      read(pipefd[0], &byte, 1);
    } else {
      pthread_testcancel();
    }
  }

  pthread_cleanup_pop(1);
  return 0;
}

int main(int argc, char **argv) {
  pthread_mutex_t mutex;
  pthread_t thread;
  void *result = 0;

  block_in_read = argc > 1 && argv[1][0] == 'r';
  block_in_sem = argc > 1 && argv[1][0] == 's';
  if (block_in_sem && sem_init(&sem, 0, 0) != 0)
    abort();
  if (block_in_read && pipe(pipefd) != 0)
    abort();

  if (pthread_mutex_init(&mutex, 0) != 0)
    abort();
  if (pthread_create(&thread, 0, worker, &mutex) != 0)
    abort();

  while (!atomic_load_explicit(&cleanup_installed, memory_order_acquire))
    ;

  // Let the syscall block so cancellation crosses the kernel signal frame.
  if (block_in_read || block_in_sem)
    usleep(100000);
  if (pthread_cancel(thread) != 0)
    abort();
  if (pthread_join(thread, &result) != 0)
    abort();
  if (result != PTHREAD_CANCELED)
    abort();
  if (!atomic_load_explicit(&cleanup_ran, memory_order_relaxed))
    abort();

  if (pthread_mutex_trylock(&mutex) != 0)
    abort();
  if (pthread_mutex_unlock(&mutex) != 0)
    abort();
  if (pthread_mutex_destroy(&mutex) != 0)
    abort();

  if (block_in_sem)
    sem_destroy(&sem);
  if (block_in_read) {
    close(pipefd[0]);
    close(pipefd[1]);
  }
  return 0;
}
