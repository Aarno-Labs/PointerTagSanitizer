# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Native runtime using the private glibc headers, with checked-libc boundaries.
set(CMAKE_BUILD_TYPE Release CACHE STRING "")
set(CMAKE_C_COMPILER_TARGET x86_64-unknown-linux-gnu CACHE STRING "")
set(CMAKE_CXX_COMPILER_TARGET x86_64-unknown-linux-gnu CACHE STRING "")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY CACHE STRING "")
set(COMPILER_RT_DEFAULT_TARGET_ONLY ON CACHE BOOL "")
set(COMPILER_RT_SANITIZERS_TO_BUILD ptsan CACHE STRING "")
set(COMPILER_RT_PTSAN_USE_INSTRUMENTED_LIBC ON CACHE BOOL "")
set(COMPILER_RT_PTSAN_LIBC glibc CACHE STRING "")
# Shared glibc calls the C unwind personality supplied by compiler-rt.
set(COMPILER_RT_BUILTINS_HIDE_SYMBOLS OFF CACHE BOOL "")
set(COMPILER_RT_BUILD_XRAY OFF CACHE BOOL "")
set(COMPILER_RT_BUILD_LIBFUZZER OFF CACHE BOOL "")
set(COMPILER_RT_BUILD_PROFILE OFF CACHE BOOL "")
set(COMPILER_RT_BUILD_MEMPROF OFF CACHE BOOL "")
set(COMPILER_RT_INCLUDE_TESTS OFF CACHE BOOL "")
