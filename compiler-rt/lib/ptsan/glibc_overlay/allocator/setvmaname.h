//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_ALLOCATOR_SETVMANAME_H
#define PTSAN_GLIBC_ALLOCATOR_SETVMANAME_H
// Arena names and addresses are native too. Reuse glibc's tunable and error
// handling without sending these arguments through checked setvmaname.o.
#define __is_decorate_maps_enabled ptsan_glibc_allocator_decorate_maps_enabled
#define __set_vma_name ptsan_glibc_allocator_set_vma_name
#include_next <setvmaname.h>
// arena.c selects this namespace just after including setvmaname.h. Preserve
// its shorthand while the included implementation uses fully qualified names.
#define TUNABLE_NAMESPACE malloc
#include <elf/dl-tunables.h>
#pragma push_macro("TUNABLE_GET")
#undef TUNABLE_GET
#define TUNABLE_GET TUNABLE_GET_FULL
#include <sysdeps/unix/sysv/linux/setvmaname.c>
#pragma pop_macro("TUNABLE_GET")
#endif
