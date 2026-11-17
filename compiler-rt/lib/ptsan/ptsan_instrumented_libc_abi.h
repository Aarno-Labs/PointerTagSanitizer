//===-- ptsan_instrumented_libc_abi.h --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// C-compatible metadata shared by the runtime and checked libc overlays.
//===----------------------------------------------------------------------===//
#ifndef PTSAN_INSTRUMENTED_LIBC_ABI_H
#define PTSAN_INSTRUMENTED_LIBC_ABI_H

// Keep in sync with the three initialization phases emitted by PTSanLowering.
struct ptsan_global_initializer {
  void (*externs)(void);
  void (*tags)(void);
  void (*pointers)(void);
};

#endif
