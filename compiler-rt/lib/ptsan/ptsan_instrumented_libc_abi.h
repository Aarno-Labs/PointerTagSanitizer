//===-- ptsan_instrumented_libc_abi.h --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// C-compatible metadata shared by the runtime and checked libc overlays.
//===----------------------------------------------------------------------===//
#ifndef PTSAN_INSTRUMENTED_LIBC_ABI_H
#define PTSAN_INSTRUMENTED_LIBC_ABI_H
#include <stdint.h>

// Keep in sync with the three initialization phases emitted by PTSanLowering.
struct ptsan_global_initializer {
  void (*externs)(void);
  void (*tags)(void);
  void (*pointers)(void);
};

// An ELF note is a binary record with an owner name, a numeric type, and a
// payload whose meaning the owner defines. This layout matches the note
// emitted by PointerTagSanitizer::emitGlibcImageNote. The name "PTSAN-IMG"
// takes 10 bytes including its terminator, plus two bytes of padding here.
// The payload locates two tables in this executable or shared library. Add
// each signed byte offset to the address of the note's first byte to get
// the start or one-past-the-end address of the corresponding table.
#define PTSAN_IMAGE_NOTE_TYPE 0x5054534eU
struct __attribute__((packed)) ptsan_image_note {
  uint32_t name_size;
  uint32_t desc_size;
  uint32_t type;
  char name[12];
  int64_t init_begin_offset;
  int64_t init_end_offset;
  int64_t signal_begin_offset;
  int64_t signal_end_offset;
};

struct ptsan_image_metadata {
  const struct ptsan_global_initializer *init_begin;
  const struct ptsan_global_initializer *init_end;
  const void *signal_begin;
  const void *signal_end;
};

#endif
