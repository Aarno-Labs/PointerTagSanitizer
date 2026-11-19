//===-- ptsan_constants.h ---------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file is a part of PointerTagSanitizer.
//
// PTSan compile-time configuration constants.
//
//===----------------------------------------------------------------------===//

#pragma once
#include "ptsan.h"

#ifndef PTSAN_32_BIT_IDS
#define PTSAN_HAS_DEFAULT_ID 1
#endif

// Metadata covers every ID a load can extract, including bits from non-pointer
// words. LAM keeps bit 63 clear in allocated pointers but uses the full table.
constexpr u64 MetadataNumIDs = 1ULL << (sizeof(PTSanID) * 8);

inline u64 getIDSpaceSize() {
#if defined(__x86_64__) && !defined(PTSAN_32_BIT_IDS)
  if (ClLAM) {
    return MetadataNumIDs / 2;
  }
#endif
  return MetadataNumIDs;
}

#ifdef PTSAN_HAS_DEFAULT_ID
inline PTSanID getDefaultID() { return getIDSpaceSize() - 1; }
#else
// The final ID32 slot decodes negative 32-bit pointer sentinels.
constexpr u32 SentinelIDNo = MetadataNumIDs - 1;
#endif

// Bucket boundaries cover this aligned namespace; ID zero remains reserved.
#ifdef PTSAN_32_BIT_IDS
#define PTSAN_ID_SPACE_BEGIN                                                    \
  ((!ClStrictMode || ClSupportIndicatorBit) ? 0x80000000U : 0U)
#else
#define PTSAN_ID_SPACE_BEGIN 0U
#endif

inline bool isDefaultID(PTSanID id) {
#ifdef PTSAN_HAS_DEFAULT_ID
  return id == getDefaultID();
#else
  return false;
#endif
}
