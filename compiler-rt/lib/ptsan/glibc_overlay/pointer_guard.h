//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_POINTER_GUARD_H
#define PTSAN_GLIBC_POINTER_GUARD_H
#include_next <pointer_guard.h>

#if defined(__x86_64__) && !defined(__ASSEMBLER__) && !IS_IN(rtld)
// Preserve glibc's pointer guard. Register-only rotations must retain every
// bit of the obfuscated value; PTSan strips pointer operands of inline asm.
#undef PTR_MANGLE
#define PTR_MANGLE(var)                                                        \
  ((var) = (__typeof(var))__builtin_rotateleft64(                              \
       (uintptr_t)(var) ^ ((tcbhead_t __seg_fs *)0)->pointer_guard, 17))
#undef PTR_DEMANGLE
#define PTR_DEMANGLE(var)                                                      \
  ((var) = (__typeof(var))(__builtin_rotateright64((uintptr_t)(var), 17) ^     \
                           ((tcbhead_t __seg_fs *)0)->pointer_guard))
#endif

#endif // PTSAN_GLIBC_POINTER_GUARD_H
