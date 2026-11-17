//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_ALLOCATOR_MMAN_H
#define PTSAN_GLIBC_ALLOCATOR_MMAN_H
#include_next <sys/mman.h>
#include <sysdep.h>

// Native arena addresses must not enter the checked shared syscall stubs.
// Only malloc searches this directory; other callers retain checked helpers.
#define __mprotect(addr, len, prot)                                            \
  INLINE_SYSCALL_CALL(mprotect, addr, len, prot)
#define __madvise(addr, len, advice)                                           \
  INLINE_SYSCALL_CALL(madvise, addr, len, advice)
#endif
