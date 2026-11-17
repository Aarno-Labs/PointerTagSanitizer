//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_PTHREADP_H
#define PTSAN_GLIBC_PTHREADP_H
#include_next <pthreadP.h>

// PTSan adds unwind cleanups that retire stack IDs. Run libc's handlers before
// that retirement, using glibc's existing combined exception/list machinery.
#if defined(__EXCEPTIONS) && !defined(__cplusplus)
#undef pthread_cleanup_push
#define pthread_cleanup_push(routine, arg)                                     \
  pthread_cleanup_combined_push(routine, arg)
#undef pthread_cleanup_pop
#define pthread_cleanup_pop(execute) pthread_cleanup_combined_pop(execute)
#endif

extern void ptsan_glibc_unsupported_robust_mutex(void)
    __attribute__((noreturn));

// Every lock/trylock/timedlock/unlock path checks the type before publishing
// list_op_pending. Reuse glibc's load and reject even pre-existing robust
// mutexes (for example, those received through shared memory).
static inline int ptsan_glibc_mutex_type(pthread_mutex_t *mutex) {
  int type = PTHREAD_MUTEX_TYPE(mutex);
  if (type & PTHREAD_MUTEX_ROBUST_NORMAL_NP)
    ptsan_glibc_unsupported_robust_mutex();
  return type;
}
#undef PTHREAD_MUTEX_TYPE
#define PTHREAD_MUTEX_TYPE(mutex) ptsan_glibc_mutex_type(mutex)
#endif
