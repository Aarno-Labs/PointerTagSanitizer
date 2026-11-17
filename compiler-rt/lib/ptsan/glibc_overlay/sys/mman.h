//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_SYS_MMAN_H
#define PTSAN_GLIBC_SYS_MMAN_H
#include_next <sys/mman.h>

#ifdef PTSAN_GLIBC_STRICT
// Checked libc callers need mapping IDs too. Native allocator/bootstrap
// objects do not use this overlay and retain the raw internal entry points.
#define __mmap mmap
#define __mmap64 mmap64
#define __munmap munmap
#endif
#endif
