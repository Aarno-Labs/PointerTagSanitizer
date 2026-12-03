//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_PTSAN_MAIN_THREAD_H
#define PTSAN_GLIBC_PTSAN_MAIN_THREAD_H
#include <list.h>
#include <tls.h>

// Called once, before constructors or additional threads modify these lists.
__attribute__((noinline)) void *ptsan_glibc_init_main_thread(void) {
  struct pthread *self = THREAD_SELF;
  INIT_LIST_HEAD(&GL(dl_stack_used));
  INIT_LIST_HEAD(&GL(dl_stack_cache));
  INIT_LIST_HEAD(&GL(dl_stack_user));
  list_add(&self->list, &GL(dl_stack_user));
  self->specific[0] = &self->specific_1stblock[0];
  return &self->joinstate;
}

__attribute__((noinline)) void *ptsan_glibc_main_thread_robust_list(void) {
  return &THREAD_SELF->robust_head;
}

#endif // PTSAN_GLIBC_PTSAN_MAIN_THREAD_H
