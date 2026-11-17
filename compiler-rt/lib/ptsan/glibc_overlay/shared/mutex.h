//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_MUTEX_H
#define PTSAN_GLIBC_SHARED_MUTEX_H
#include <libc-modules.h>
#include <libc-symbols.h>
#include <pthreadP.h>
extern pthread_mutex_t *ptsan_dynamic_loader_lock(pthread_mutex_t *);
// Function-like renaming leaves glibc's version/alias declarations bound
// to the native entry, while the original function body remains checked.
#ifdef PTSAN_MUTEX_LOCK
static int ptsan_checked_mutex_lock(pthread_mutex_t *)
    __attribute__((noinline));
__attribute__((disable_sanitizer_instrumentation, noinline)) int
___pthread_mutex_lock(pthread_mutex_t *mutex) {
  return ptsan_checked_mutex_lock(ptsan_dynamic_loader_lock(mutex));
}
#define ___pthread_mutex_lock(mutex) ptsan_checked_mutex_lock(mutex)
#else
static int ptsan_checked_mutex_unlock(pthread_mutex_t *)
    __attribute__((noinline));
__attribute__((disable_sanitizer_instrumentation, noinline)) int
___pthread_mutex_unlock(pthread_mutex_t *mutex) {
  return ptsan_checked_mutex_unlock(ptsan_dynamic_loader_lock(mutex));
}
#define ___pthread_mutex_unlock(mutex) ptsan_checked_mutex_unlock(mutex)
#endif

#endif // PTSAN_GLIBC_SHARED_MUTEX_H
