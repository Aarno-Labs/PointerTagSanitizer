//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_ALLOCATOR_LOWLEVELLOCK_H
#define PTSAN_GLIBC_ALLOCATOR_LOWLEVELLOCK_H
// Only native malloc.o searches this directory. Keep its contended lock paths
// native too; other callers still use the checked lowlevellock.o helpers.
#define __lll_lock_wait_private ptsan_glibc_allocator_lock_wait_private
#define __lll_lock_wait ptsan_glibc_allocator_lock_wait
#define __lll_lock_wake_private ptsan_glibc_allocator_lock_wake_private
#define __lll_lock_wake ptsan_glibc_allocator_lock_wake
#include_next <lowlevellock.h>
#include <nptl/lowlevellock.c>
#endif
