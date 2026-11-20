# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

file(STRINGS "${PTSAN_SOURCE_DIR}/version.h" version REGEX "^#define VERSION ")
if(NOT version STREQUAL "#define VERSION \"2.43\"")
  message(FATAL_ERROR "The PTSan glibc overlays require glibc 2.43")
endif()
set(multiarch_args)
if(NOT PTSAN_MULTIARCH)
  set(multiarch_args --disable-multi-arch)
endif()
# glibc Make does not track changed flags or a compiler replaced at the same
# path. This step runs only when those configure inputs change, not each build.
if(EXISTS "${PTSAN_BINARY_DIR}/Makefile")
  execute_process(COMMAND "${PTSAN_MAKE}" -C "${PTSAN_BINARY_DIR}" clean
    COMMAND_ERROR_IS_FATAL ANY)
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "BISON=${PTSAN_BISON}"
    "${PTSAN_SOURCE_DIR}/configure" --prefix=/usr --libdir=/usr/lib
    ${multiarch_args} --disable-werror
    "--with-headers=${PTSAN_HEADERS}" "CC=${PTSAN_CLANG}" "CXX=${PTSAN_CLANG}++"
    "BUILD_CC=${PTSAN_BUILD_CC}" "CFLAGS=-O2 -g"
  WORKING_DIRECTORY "${PTSAN_BINARY_DIR}" COMMAND_ERROR_IS_FATAL ANY)
if(PTSAN_CONFIGPARMS)
  configure_file("${PTSAN_CONFIGPARMS}" "${PTSAN_BINARY_DIR}/configparms" COPYONLY)
endif()
