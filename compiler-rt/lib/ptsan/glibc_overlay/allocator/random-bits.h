// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#ifndef PTSAN_GLIBC_ALLOCATOR_RANDOM_BITS_H
#define PTSAN_GLIBC_ALLOCATOR_RANDOM_BITS_H

#include <sysdep.h>
#include <time.h>

// Native malloc's tcache fallback passes its own stack timespec to the clock.
// Keep glibc's random_bits implementation and use the native syscall for it.
#pragma push_macro("__clock_gettime64")
#undef __clock_gettime64
#define __clock_gettime64(clock, tp)                                           \
  INLINE_SYSCALL_CALL(clock_gettime, clock, tp)
#include_next <random-bits.h>
#pragma pop_macro("__clock_gettime64")

#endif
