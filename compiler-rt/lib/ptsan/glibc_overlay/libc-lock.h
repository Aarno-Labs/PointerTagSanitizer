//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_LIBC_LOCK_H
#define PTSAN_GLIBC_LIBC_LOCK_H
#include_next <libc-lock.h>

#if defined(__EXCEPTIONS) && !defined(__cplusplus)
// Checked libc frames must run their handlers before PTSan retires stack IDs.
// Reuse libc's exception cleanup, retaining the region's conditional deferral.
#undef __libc_cleanup_region_start
#define __libc_cleanup_region_start(DOIT, FCT, ARG)                            \
  {                                                                            \
    int _cleanup_start_doit = (DOIT);                                          \
    __libc_cleanup_push(FCT, ARG);                                             \
    __clframe.__do_it = _cleanup_start_doit;                                   \
    if (_cleanup_start_doit)                                                   \
      pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &__clframe.__cancel_type);
#undef __libc_cleanup_region_end
#define __libc_cleanup_region_end(DOIT)                                        \
  if (_cleanup_start_doit)                                                     \
    pthread_setcanceltype(__clframe.__cancel_type, NULL);                      \
  __libc_cleanup_pop(DOIT);                                                    \
  }
#endif
#endif
