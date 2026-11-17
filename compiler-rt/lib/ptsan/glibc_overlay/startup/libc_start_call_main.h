//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_STARTUP_LIBC_START_CALL_MAIN_H
#define PTSAN_GLIBC_STARTUP_LIBC_START_CALL_MAIN_H
// Only native libc-start searches this directory. The late call-main body
// is compiled with PTSan in dl-support (static) or libc_early_init (shared),
// after TLS and runtime initialization.
extern _Noreturn void ptsan_glibc_start_call_main(int (*main)(int, char **,
                                                              char **),
                                                  int argc, char **argv);
#define __libc_start_call_main ptsan_glibc_start_call_main

#endif // PTSAN_GLIBC_STARTUP_LIBC_START_CALL_MAIN_H
