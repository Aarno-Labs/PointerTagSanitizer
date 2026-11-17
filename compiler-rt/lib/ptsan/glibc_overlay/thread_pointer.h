//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_THREAD_POINTER_H
#define PTSAN_GLIBC_THREAD_POINTER_H
#include_next <thread_pointer.h>

#ifdef PTSAN_GLIBC_STRICT
#include <tls.h>
// Checked start_thread derives its rseq area from TP. Retain the containing
// stack/TLS allocation's ID; native bootstrap objects keep the hardware TP.
#define __thread_pointer() THREAD_SELF
#endif
#endif
