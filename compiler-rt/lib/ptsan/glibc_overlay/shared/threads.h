//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_THREADS_H
#define PTSAN_GLIBC_SHARED_THREADS_H
#include <libc-modules.h>
#include <libc-symbols.h>
#include <pthreadP.h>
#include <clone_internal.h>

// Private native thread entries bind locally in shared libc. Keep checked
// callers on the same boundaries used by the static build.
extern __typeof(__clone_internal) __wrap___clone_internal;
extern __typeof(__syscall_cancel_arch) __wrap___syscall_cancel_arch;
#define __clone_internal(...) __wrap___clone_internal(__VA_ARGS__)
#define __syscall_cancel_arch(...) __wrap___syscall_cancel_arch(__VA_ARGS__)

#endif // PTSAN_GLIBC_SHARED_THREADS_H
