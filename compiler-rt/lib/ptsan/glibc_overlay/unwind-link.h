//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_UNWIND_LINK_H
#define PTSAN_GLIBC_UNWIND_LINK_H

// The shared experiment also links checked LLVM libunwind into the executable.
// Reuse glibc's static interface instead of loading a native libgcc_s.
#pragma push_macro("SHARED")
#undef SHARED
#include_next <unwind-link.h>
#pragma pop_macro("SHARED")
#ifdef SHARED
static inline void __libc_unwind_link_freeres(void) {}
#endif
#endif
