//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_TUNABLES_H
#define PTSAN_GLIBC_TUNABLES_H
#include_next <elf/dl-tunables.h>

// Native callers include glibc's own header. Checked callers transfer numeric
// values by value, so no stack address crosses the native getter boundary.
static __attribute__((disable_sanitizer_instrumentation, noinline)) uint64_t
ptsan_glibc_tunable_number(tunable_id_t id) {
  uint64_t value = 0;
  __tunable_get_val(id, &value, NULL);
  return value;
}

#undef TUNABLE_GET_FULL
#define TUNABLE_GET_FULL(top, ns, name, type, callback)                        \
  ({                                                                           \
    _Static_assert(__builtin_classify_type((type)0) == 1,                      \
                   "checked string tunables need an explicit boundary");       \
    tunable_id_t id = TUNABLE_ENUM_NAME(top, ns, name);                        \
    type result = (type)ptsan_glibc_tunable_number(id);                        \
    tunable_callback_t cb = (callback);                                        \
    if (cb && __tunable_is_initialized(id)) {                                  \
      tunable_val_t value = {.numval = result};                                \
      cb(&value);                                                              \
    }                                                                          \
    result;                                                                    \
  })
#endif
