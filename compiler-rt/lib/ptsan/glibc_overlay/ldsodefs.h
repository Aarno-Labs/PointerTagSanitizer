//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_LDSODEFS_H
#define PTSAN_GLIBC_LDSODEFS_H
#include_next <ldsodefs.h>

// The tunables parser calls this before TLS, with kernel environment pointers.
extern uint64_t _dl_strtoul(const char *, char **)
    __attribute__((disable_sanitizer_instrumentation, noinline));
#endif
