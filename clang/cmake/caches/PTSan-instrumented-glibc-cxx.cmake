# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Static C++ libraries for the checked glibc application ABI.
include("${CMAKE_CURRENT_LIST_DIR}/PTSan-glibc-cxx.cmake")
set(CMAKE_C_COMPILER_TARGET x86_64-unknown-linux-gnu CACHE STRING "")
set(CMAKE_CXX_COMPILER_TARGET x86_64-unknown-linux-gnu CACHE STRING "")
set(CMAKE_ASM_COMPILER_TARGET x86_64-unknown-linux-gnu CACHE STRING "")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY CACHE STRING "")
set(CMAKE_PROJECT_Runtimes_INCLUDE
  "${CMAKE_CURRENT_LIST_DIR}/../../../llvm/cmake/modules/LLVMPTSanConfigureUnwind.cmake"
  CACHE FILEPATH "")
set(LLVM_ENABLE_PER_TARGET_RUNTIME_DIR OFF CACHE BOOL "")
set(LIBCXX_ENABLE_SHARED OFF CACHE BOOL "")
set(LIBCXX_ENABLE_STATIC_ABI_LIBRARY ON CACHE BOOL "")
set(LIBCXXABI_ENABLE_SHARED OFF CACHE BOOL "")
set(LIBCXXABI_ENABLE_STATIC_UNWINDER ON CACHE BOOL "")
set(LIBUNWIND_ENABLE_SHARED OFF CACHE BOOL "")
