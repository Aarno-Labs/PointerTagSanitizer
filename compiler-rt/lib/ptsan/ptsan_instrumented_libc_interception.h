//===-- ptsan_instrumented_libc_interception.h --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Direct calls shared by the instrumented-libc boundary implementations.
//===----------------------------------------------------------------------===//
#ifndef PTSAN_INSTRUMENTED_LIBC_INTERCEPTION_H
#define PTSAN_INSTRUMENTED_LIBC_INTERCEPTION_H

#include "interception/interception.h"

#ifdef PTSAN_INSTRUMENTED_LIBC
// Boundary helpers call __real_* directly, including the shared glibc bridge.
// Define this before shared helpers are parsed so they also call directly.
#undef REAL
#define REAL(name) __real_##name
#undef DECLARE_REAL
#define DECLARE_REAL(ret, name, ...) \
  extern "C" ret REAL(name)(__VA_ARGS__);
#endif

#endif // PTSAN_INSTRUMENTED_LIBC_INTERCEPTION_H
