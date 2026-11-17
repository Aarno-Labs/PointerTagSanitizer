//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef PTSAN_GLIBC_PTSAN_TLS_H
#define PTSAN_GLIBC_PTSAN_TLS_H
#include <tls.h>

// The loader owns this native DTV; checked stack reuse borrows its bounds.
__attribute__((disable_sanitizer_instrumentation)) void *
ptsan_glibc_dtv_bounds(void *memory, size_t *size) {
  dtv_t *base = (dtv_t *)memory - 1;
  *size = (base[0].counter + 2) * sizeof(*base);
  return base;
}

#endif // PTSAN_GLIBC_PTSAN_TLS_H
