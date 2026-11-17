//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_TLS_H
#define PTSAN_GLIBC_TLS_H
#include_next <tls.h>

#if defined(PTSAN_GLIBC_STRICT) && !defined(__ASSEMBLER__)
// Hardware TLS slots stay raw; checked C uses the descriptor's tagged alias.
extern void *ptsan_glibc_self(__SIZE_TYPE__);
#undef THREAD_SELF
#define THREAD_SELF ((struct pthread *)ptsan_glibc_self(sizeof(struct pthread)))

// The checked stack-cache path borrows the native DTV only until its call to
// _dl_allocate_tls_init. Leave the ABI's stored pointer in native form.
extern void *ptsan_glibc_borrow_dtv(void *);
#undef GET_DTV
#define GET_DTV(descr)                                                         \
  ((dtv_t *)ptsan_glibc_borrow_dtv(((tcbhead_t *)(descr))->dtv))
#endif
#endif
