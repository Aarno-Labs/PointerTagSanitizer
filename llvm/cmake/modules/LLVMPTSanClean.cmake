# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# A compiler rebuild may change instrumentation without changing its pathname.
# On the first build there is nothing to clean yet.
if(EXISTS "${PTSAN_BINARY_DIR}/CMakeCache.txt")
  execute_process(COMMAND "${CMAKE_COMMAND}" --build "${PTSAN_BINARY_DIR}" --target clean
    COMMAND_ERROR_IS_FATAL ANY)
endif()
