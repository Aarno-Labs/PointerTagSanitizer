// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#ifndef PTSAN_GLIBC_SHARED_WCSRTOMBS_H
#define PTSAN_GLIBC_SHARED_WCSRTOMBS_H

// This file is included before the glibc source. Load its normal compilation
// definitions before declaring the converter's local, checked wide scanners.
#include <libc-modules.h>
#include <libc-symbols.h>
#include <wchar.h>

static inline size_t ptsan_glibc_wcsnlen(const wchar_t *text, size_t max) {
  size_t length = 0;
  while (length < max && text[length])
    ++length;
  return length;
}

static inline size_t ptsan_glibc_wcslen(const wchar_t *text) {
  size_t length = 0;
  while (text[length])
    ++length;
  return length;
}

#define __wcsnlen ptsan_glibc_wcsnlen
#define __wcslen ptsan_glibc_wcslen

#endif
