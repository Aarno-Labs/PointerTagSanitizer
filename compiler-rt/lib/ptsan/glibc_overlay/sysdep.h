//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_SYSDEP_H
#define PTSAN_GLIBC_SYSDEP_H
#include_next <sysdep.h>

#ifndef __x86_64__
#error "The instrumented-glibc syscall boundary currently supports x86-64"
#endif

#ifdef __ASSEMBLER__
// Generated stubs enter with the normal C argument registers. Add the syscall
// number, zero unused slots, and align the stack for the seven-argument call.
// Leave the surrounding glibc errno conversion and symbol aliases intact.
#undef DO_CALL
#define DO_CALL(name, nargs, ulong1, ulong2)                                   \
  ZERO_EXTEND_##ulong1 ZERO_EXTEND_##ulong2.if nargs < 6;                      \
  xor % r9d, % r9d;                                                            \
  .endif;                                                                      \
  .if nargs < 5;                                                               \
  xor % r8d, % r8d;                                                            \
  .endif;                                                                      \
  .if nargs < 4;                                                               \
  xor % ecx, % ecx;                                                            \
  .endif;                                                                      \
  .if nargs < 3;                                                               \
  xor % edx, % edx;                                                            \
  .endif;                                                                      \
  .if nargs < 2;                                                               \
  xor % esi, % esi;                                                            \
  .endif;                                                                      \
  .if nargs < 1;                                                               \
  xor % edi, % edi;                                                            \
  .endif;                                                                      \
  pushq % r9;                                                                  \
  cfi_adjust_cfa_offset(8);                                                    \
  movq % r8, % r9;                                                             \
  movq % rcx, % r8;                                                            \
  movq % rdx, % rcx;                                                           \
  movq % rsi, % rdx;                                                           \
  movq % rdi, % rsi;                                                           \
  movl $SYS_ify(name), % edi;                                                  \
  call ptsan_glibc_syscall;                                                    \
  addq $8, % rsp;                                                              \
  cfi_adjust_cfa_offset(-8);
#else
extern long ptsan_glibc_syscall(long, long, long, long, long, long, long);

#define __ptsan_syscall0(n, ...) ptsan_glibc_syscall(n, 0, 0, 0, 0, 0, 0)
#define __ptsan_syscall1(n, a) __ptsan_syscall2(n, a, 0)
#define __ptsan_syscall2(n, a, b) __ptsan_syscall3(n, a, b, 0)
#define __ptsan_syscall3(n, a, b, c) __ptsan_syscall4(n, a, b, c, 0)
#define __ptsan_syscall4(n, a, b, c, d) __ptsan_syscall5(n, a, b, c, d, 0)
#define __ptsan_syscall5(n, a, b, c, d, e) __ptsan_syscall6(n, a, b, c, d, e, 0)
#define __ptsan_syscall6(n, a, b, c, d, e, f)                                  \
  ptsan_glibc_syscall((long)(n), (long)(a), (long)(b), (long)(c), (long)(d),   \
                      (long)(e), (long)(f))
#undef INTERNAL_SYSCALL
#define INTERNAL_SYSCALL(name, nr, args...)                                    \
  __ptsan_syscall##nr(SYS_ify(name), args)
#undef INTERNAL_SYSCALL_NCS
#define INTERNAL_SYSCALL_NCS(number, nr, args...)                              \
  __ptsan_syscall##nr(number, args)
#endif
#endif
