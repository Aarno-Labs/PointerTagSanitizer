//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_SHARED_INIT_FIRST_H
#define PTSAN_GLIBC_SHARED_INIT_FIRST_H
static void ptsan_checked_init_first(int, char **, char **)
    __attribute__((noinline));
extern void ptsan_dynamic_arguments(int, char **, char **, char ***, char ***);
__attribute__((constructor, disable_sanitizer_instrumentation,
               noinline)) static void
ptsan_dynamic_init_first(int argc, char **argv, char **envp) {
  char **checked_argv, **checked_envp;
  ptsan_dynamic_arguments(argc, argv, envp, &checked_argv, &checked_envp);
  ptsan_checked_init_first(argc, checked_argv, checked_envp);
}
// Replace the original constructor with the checked body called above.
#define _init_first ptsan_checked_init_first
#define constructor unused

#endif // PTSAN_GLIBC_SHARED_INIT_FIRST_H
