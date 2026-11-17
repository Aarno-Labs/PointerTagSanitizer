//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_ALLOCATOR_NOT_CANCEL_H
#define PTSAN_GLIBC_ALLOCATOR_NOT_CANCEL_H
// Heap trimming probes /proc with native strings and stack buffers.
#define __open_nocancel ptsan_glibc_allocator_open_nocancel
#define __open64_nocancel ptsan_glibc_allocator_open64_nocancel
#define __read_nocancel ptsan_glibc_allocator_read_nocancel
// Private copies must not retain the shared libc's original __GI aliases.
#ifdef SHARED
#pragma push_macro("hidden_proto")
#pragma push_macro("hidden_def")
#undef hidden_proto
#undef hidden_def
#define hidden_proto(name, ...)
#define hidden_def(name)
#endif
#include_next <not-cancel.h>
#include <sysdeps/unix/sysv/linux/open64_nocancel.c>
#include <sysdeps/unix/sysv/linux/read_nocancel.c>
#ifdef SHARED
#pragma pop_macro("hidden_def")
#pragma pop_macro("hidden_proto")
#endif
#endif
