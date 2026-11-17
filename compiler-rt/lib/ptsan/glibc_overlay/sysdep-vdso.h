//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SYSDEP_VDSO_H
#define PTSAN_GLIBC_SYSDEP_VDSO_H
#include_next <sysdep-vdso.h>

// Parse ldsodefs.h first, preserving the native rtld structure layout. Then
// select syscall fallbacks: kernel vDSO code cannot consume tagged pointers.
#undef HAVE_CLOCK_GETTIME64_VSYSCALL
#undef HAVE_CLOCK_GETTIME_VSYSCALL
#undef HAVE_CLOCK_GETRES64_VSYSCALL
#undef HAVE_CLOCK_GETRES_VSYSCALL
#undef HAVE_GETCPU_VSYSCALL
#undef HAVE_GETRANDOM_VSYSCALL
#undef INLINE_VSYSCALL
#define INLINE_VSYSCALL(name, nr, args...) INLINE_SYSCALL(name, nr, args)
#undef INTERNAL_VSYSCALL
#define INTERNAL_VSYSCALL(name, nr, args...) INTERNAL_SYSCALL(name, nr, args)

#endif // PTSAN_GLIBC_SYSDEP_VDSO_H
