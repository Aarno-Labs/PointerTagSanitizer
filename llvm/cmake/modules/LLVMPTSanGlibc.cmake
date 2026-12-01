# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# glibc owns its configure/Make rules. CMake owns tool dependencies, variants,
# staging and application configurations, as it does for instrumented musl.
if(NOT PTSAN_GLIBC_SOURCE_DIR)
  return()
endif()
if(NOT ptsan_libc_arch STREQUAL "x86_64")
  message(FATAL_ERROR "Instrumented glibc currently requires native Linux x86-64")
endif()
find_program(PTSAN_GLIBC_BUILD_CC NAMES gcc REQUIRED)
find_package(BISON 3.0 REQUIRED)
get_filename_component(ptsan_bison_bindir "${BISON_EXECUTABLE}" DIRECTORY)
get_filename_component(ptsan_bison_prefix "${ptsan_bison_bindir}" DIRECTORY)
set(ptsan_glibc_make ${CMAKE_COMMAND} -E env
  "BISON_PKGDATADIR=${ptsan_bison_prefix}/share/bison" ${PTSAN_MAKE})
set(PTSAN_GLIBC_MODES
  "strict;id32-strict;id32-nonstrict;id32-strict-shared;id32-nonstrict-shared" CACHE STRING
  "Instrumented glibc modes: (id32-)?(strict|nonstrict)(-lam)?(-shared)?; ID32 and LAM are exclusive")
set(glibc_build_modes ${PTSAN_GLIBC_MODES})
foreach(mode IN LISTS PTSAN_GLIBC_MODES)
  if(NOT mode MATCHES "^(id32-)?(strict|nonstrict)(-lam)?(-shared)?$" OR
     mode MATCHES "^id32-.*-lam")
    message(FATAL_ERROR "Unsupported PTSAN_GLIBC_MODES entry '${mode}'")
  endif()
  # Shared builds use the matching static math and unwind libraries.
  if(mode MATCHES "-shared$")
    string(REGEX REPLACE "-shared$" "" static_mode "${mode}")
    list(APPEND glibc_build_modes "${static_mode}")
  endif()
endforeach()
list(REMOVE_DUPLICATES glibc_build_modes)

if(NOT EXISTS "${PTSAN_GLIBC_SOURCE_DIR}/configure")
  message(FATAL_ERROR "PTSAN_GLIBC_SOURCE_DIR must name a glibc 2.43 source tree")
endif()

# Upstream glibc Make expands these paths into whitespace-separated lists.
foreach(path "${PTSAN_GLIBC_SOURCE_DIR}" "${PTSAN_DEPENDENCIES_DIR}"
    "${ptsan_source}" "${LLVM_RUNTIME_OUTPUT_INTDIR}")
  if(path MATCHES "[ \t\n]")
    message(FATAL_ERROR "glibc Make requires paths without whitespace: ${path}")
  endif()
endforeach()

# glibc's --with-headers must not expose the host libc headers through Clang's
# include_next. Keep just Linux UAPI directories in this view. Symlinks preserve
# make's header dependency tracking when the kernel headers change.
set(ptsan_glibc_headers "${PTSAN_DEPENDENCIES_DIR}/linux-headers")
file(MAKE_DIRECTORY "${ptsan_glibc_headers}")
foreach(name linux asm asm-generic)
  unset(header_dir)
  foreach(dir IN LISTS PTSAN_LINUX_INCLUDE_DIRS)
    if(IS_DIRECTORY "${dir}/${name}")
      set(header_dir "${dir}/${name}")
      break()
    endif()
  endforeach()
  if(NOT header_dir)
    message(FATAL_ERROR "PTSAN_LINUX_INCLUDE_DIRS must provide ${name}/ headers")
  endif()
  file(CREATE_LINK "${header_dir}" "${ptsan_glibc_headers}/${name}" SYMBOLIC)
  install(DIRECTORY "${header_dir}"
    DESTINATION "${ptsan_install_root}/linux-headers" COMPONENT ptsan-dependencies)
endforeach()
set(ptsan_glibc_plain "${PTSAN_DEPENDENCIES_DIR}/glibc-plain")
set(ptsan_glibc_runtime "${PTSAN_DEPENDENCIES_DIR}/glibc-runtime")
set(ptsan_glibc_overlay "${ptsan_source}/compiler-rt/lib/ptsan/glibc_overlay")
set(ptsan_glibc_scripts "${CMAKE_CURRENT_LIST_DIR}")

function(ptsan_add_glibc mode)
  set(root "${PTSAN_DEPENDENCIES_DIR}/glibc-${mode}")
  set(binary "${root}/build")
  set(install "${root}/libc/lib")
  set(configparms "")
  # Static PTSan startup runs before __libc_start_main applies glibc's IFUNC
  # relocations. Shared glibc's loader resolves them before checked startup.
  set(multiarch FALSE)
  if(mode STREQUAL "plain" OR shared)
    set(multiarch TRUE)
  endif()
  set(build_targets lib)
  set(build_libs COMMAND ${ptsan_glibc_make} -C <BINARY_DIR>
    -j${PTSAN_LIBC_BUILD_JOBS} --output-sync=target math/others)
  if(NOT shared)
    # Clang links sanitizer executables with -lresolv. Supply the checked archive
    # so that shared applications also resolve it inside this toolchain.
    list(APPEND build_libs resolv/others)
  endif()
  set(install_commands ${CMAKE_COMMAND}
    -DPTSAN_BINARY_DIR=${binary} -DPTSAN_INSTALL_DIR=${install}
    -DPTSAN_SHARED=${shared} -DPTSAN_NM=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-nm
    -P "${ptsan_glibc_scripts}/LLVMPTSanInstallGlibc.cmake")
  set(byproducts "${install}/libc.a")
  if(mode STREQUAL "plain")
    set(build_targets all)
    set(build_libs)
    set(install_commands ${CMAKE_COMMAND}
      -DPTSAN_BINARY_DIR=${binary} -DPTSAN_INSTALL_DIR=${root}/sysroot
      -DPTSAN_MAKE=${PTSAN_MAKE} -DPTSAN_PLAIN=TRUE
      -P "${ptsan_glibc_scripts}/LLVMPTSanInstallGlibc.cmake")
    set(byproducts "${root}/sysroot/usr/lib/libc.a")
  else()
    configure_file("${ptsan_glibc_scripts}/LLVMPTSanGlibcConfig.cmake.in"
      "${root}/configparms" @ONLY)
    set(configparms "${root}/configparms")
    if(shared)
      set(byproducts "${install}/libc.so" "${install}/exports.rsp")
    endif()
  endif()
  ExternalProject_Add(ptsan-glibc-${mode}-libc-build
    SOURCE_DIR "${PTSAN_GLIBC_SOURCE_DIR}"
    BINARY_DIR "${binary}"
    PREFIX "${root}/external-project"
    DOWNLOAD_COMMAND "" UPDATE_COMMAND ""
    EXCLUDE_FROM_ALL TRUE
    DEPENDS ${ptsan_tools} llvm-nm
    CONFIGURE_COMMAND ${CMAKE_COMMAND}
      -DPTSAN_SOURCE_DIR=<SOURCE_DIR> -DPTSAN_BINARY_DIR=<BINARY_DIR>
      -DPTSAN_CLANG=${ptsan_clang} -DPTSAN_MAKE=${PTSAN_MAKE}
      -DPTSAN_BUILD_CC=${PTSAN_GLIBC_BUILD_CC} -DPTSAN_BISON=${BISON_EXECUTABLE}
      -DPTSAN_HEADERS=${ptsan_glibc_headers} -DPTSAN_CONFIGPARMS=${configparms}
      -DPTSAN_MULTIARCH=${multiarch}
      -P "${ptsan_glibc_scripts}/LLVMPTSanConfigureGlibc.cmake"
    BUILD_COMMAND ${ptsan_glibc_make} -C <BINARY_DIR>
      -j${PTSAN_LIBC_BUILD_JOBS} --output-sync=target ${build_targets}
      ${build_libs}
    INSTALL_COMMAND ${install_commands}
    BUILD_ALWAYS TRUE
    BUILD_BYPRODUCTS ${byproducts}
    USES_TERMINAL_CONFIGURE TRUE USES_TERMINAL_BUILD TRUE USES_TERMINAL_INSTALL TRUE)
  ExternalProject_Add_StepDependencies(ptsan-glibc-${mode}-libc-build configure
    "${PTSAN_GLIBC_SOURCE_DIR}/configure" "$<TARGET_FILE:clang>" ${configparms}
    "${ptsan_glibc_scripts}/LLVMPTSanConfigureGlibc.cmake")
  if(shared)
    ExternalProject_Add_StepDependencies(ptsan-glibc-${mode}-libc-build configure
      "${ptsan_glibc_scripts}/PTSanGlibc.map"
      "${ptsan_source}/compiler-rt/lib/ptsan/ptsan-init-ro.ld")
  endif()
  # Preserve the installed-artifact ordering without propagating an always-run
  # ExternalProject's completion stamp into every dependent configure step.
  add_custom_target(ptsan-glibc-${mode}-libc
    DEPENDS ptsan-glibc-${mode}-libc-build)
endfunction()

ptsan_add_glibc(plain)
ptsan_generate_config(ptsan-glibc-toolchain.cfg
  "${ptsan_config_header}\
--target=x86_64-unknown-linux-gnu
--sysroot=\"${ptsan_config_root}/glibc-plain/sysroot\"
--gcc-install-dir=\"@PTSAN_GCC_INSTALL_DIR@\"
-L\"@PTSAN_GCC_INSTALL_DIR@\"
-isystem \"@PTSAN_CLANG_BUILTIN_HEADERS@\"
-idirafter \"${ptsan_config_root}/linux-headers\"
" TOOLCHAIN)
ptsan_generate_config(ptsan-glibc-plain.cfg
  "${ptsan_config_header}@ptsan-glibc-toolchain.cfg\n-static\n-fno-pie\n-no-pie\n-B\"${ptsan_config_root}/glibc-plain/sysroot/usr/lib\"\n-L\"${ptsan_config_root}/glibc-plain/sysroot/usr/lib\"\n")
set(ptsan_glibc_plain_config "${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-toolchain.cfg")
add_custom_command(OUTPUT "${ptsan_glibc_plain_config}"
    "${ptsan_install_config_dir}/ptsan-glibc-toolchain.cfg"
  COMMAND ${CMAKE_COMMAND} -DPTSAN_CLANG=$<TARGET_FILE:clang>
    -DPTSAN_LIBC_TARGET=x86_64-unknown-linux-gnu
    "-DPTSAN_INSTALL_BUILTIN_HEADERS=<CFGDIR>/../${ptsan_install_resource_dir}/include"
    -DPTSAN_CONFIG_INPUT=${ptsan_glibc_plain_config}.in
    -DPTSAN_CONFIG_OUTPUT=${ptsan_glibc_plain_config}
    -DPTSAN_INSTALL_CONFIG_OUTPUT=${ptsan_install_config_dir}/ptsan-glibc-toolchain.cfg
    -P "${ptsan_glibc_scripts}/LLVMPTSanConfigureLibc.cmake"
  DEPENDS clang "${ptsan_glibc_plain_config}.in"
    "${ptsan_install_config_dir}/ptsan-glibc-toolchain.cfg.in"
    "${ptsan_glibc_scripts}/LLVMPTSanConfigureLibc.cmake"
  VERBATIM)
add_custom_target(ptsan-glibc-plain
  DEPENDS ptsan-glibc-plain-libc "${ptsan_glibc_plain_config}")
install(DIRECTORY "${ptsan_glibc_plain}/sysroot/"
  DESTINATION "${ptsan_install_root}/glibc-plain/sysroot"
  USE_SOURCE_PERMISSIONS COMPONENT ptsan-dependencies)

set(ptsan_glibc_runtime_flags
  "--config=${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-plain.cfg -ffunction-sections -fdata-sections")
ptsan_add_cmake_project(ptsan-glibc-runtime "${ptsan_source}/compiler-rt"
  "${ptsan_glibc_runtime}" "${ptsan_caches}/PTSan-instrumented-glibc-runtime.cmake"
  DEPENDS ptsan-glibc-plain
  CMAKE_ARGS -DCOMPILER_RT_BUILD_BUILTINS=ON -DLLVM_CMAKE_DIR=${LLVM_BINARY_DIR}/lib/cmake/llvm
    -DLLVM_CONFIG_PATH=${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-config
    "-DCMAKE_C_FLAGS=${ptsan_glibc_runtime_flags}"
    "-DCMAKE_CXX_FLAGS=${ptsan_glibc_runtime_flags}"
  CONFIGURE_DEPENDS "${ptsan_glibc_plain_config}"
  TARGETS ptsan builtins)
ptsan_add_libc_validation_target(ptsan-glibc)
install(DIRECTORY "${ptsan_glibc_runtime}/lib/linux/"
  DESTINATION "${ptsan_install_root}/glibc-runtime/lib/linux"
  COMPONENT ptsan-dependencies FILES_MATCHING PATTERN "libclang_rt.ptsan*_glibc*.a*"
    PATTERN "libclang_rt.builtins*.a"
    PATTERN "ptsan-init-ro.ld" PATTERN "*_lam_*" EXCLUDE)

add_custom_target(ptsan-glibc)
foreach(mode IN LISTS glibc_build_modes)
  set(shared FALSE)
  set(strict FALSE)
  set(flags "-fsanitize=ptsan")
  set(runtime ptsan)
  if(mode MATCHES "^id32-")
    set(id_flags "-fsanitize-ptsan-32-bit-ids -mllvm -ptsan-stack-temporal-safety=${PTSAN_ID32_STACK_TEMPORAL_SAFETY}")
    set(runtime ptsan_32bit)
  elseif(mode MATCHES "-lam(-shared)?$")
    set(id_flags "-mllvm -ptsan-lam -mllvm -ptsan-sign-extend-id16")
  else()
    set(id_flags "-mllvm -ptsan-sign-extend-id16")
  endif()
  string(APPEND flags " ${id_flags}")
  if(mode MATCHES "^(id32-)?strict")
    set(strict TRUE)
    string(APPEND flags " -fsanitize-ptsan-strict-mode")
    if(mode MATCHES "^id32-")
      set(runtime ptsan_32bit_strict)
    endif()
  endif()
  set(static_mode "${mode}")
  if(mode MATCHES "-shared$")
    set(shared TRUE)
    string(REGEX REPLACE "-shared$" "" static_mode "${mode}")
  endif()
  set(root "${PTSAN_DEPENDENCIES_DIR}/glibc-${mode}")
  ptsan_add_glibc(${mode})

  if(NOT shared)
    set(cxx_flags "--config=${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-plain.cfg ${flags}")
    ptsan_add_cmake_project(ptsan-glibc-${mode}-unwind "${ptsan_source}/runtimes"
      "${root}/cxx-build" "${ptsan_caches}/PTSan-instrumented-glibc-cxx.cmake"
      DEPENDS ptsan-glibc-plain
      CMAKE_ARGS "-DCMAKE_C_FLAGS=${cxx_flags}" "-DCMAKE_CXX_FLAGS=${cxx_flags}"
        "-DCMAKE_ASM_FLAGS=--config=${ptsan_glibc_plain_config}"
        -DCMAKE_INSTALL_PREFIX=${root}/cxx
      CONFIGURE_DEPENDS "${ptsan_glibc_plain_config}"
        "${ptsan_glibc_scripts}/LLVMPTSanConfigureUnwind.cmake"
      TARGETS install-unwind)
    install(DIRECTORY "${root}/cxx/" DESTINATION "${ptsan_install_root}/glibc-${mode}/cxx"
      COMPONENT ptsan-dependencies)
  endif()

  include("${ptsan_glibc_scripts}/LLVMPTSanGlibcConfigs.cmake")
  add_custom_target(ptsan-glibc-${mode}
    DEPENDS ptsan-glibc-${mode}-libc ptsan-glibc-runtime)
  if(strict OR shared)
    add_dependencies(ptsan-glibc-${mode} ptsan-glibc-${static_mode}-unwind)
  endif()
  if(shared)
    add_dependencies(ptsan-glibc-${mode} ptsan-glibc-${static_mode}-libc)
    add_custom_target(ptsan-glibc-${mode}-cxx
      DEPENDS ptsan-glibc-${mode} ptsan-glibc-${static_mode}-cxx)
  else()
    # Build C++ in the same runtimes tree after its unwinder is installed.
    add_custom_target(ptsan-glibc-${mode}-cxx
      COMMAND ${CMAKE_COMMAND} -E env --unset=DESTDIR
        ${CMAKE_COMMAND} --build "${root}/cxx-build" --target install-cxxabi install-cxx
      DEPENDS ptsan-glibc-${mode} ptsan-glibc-${mode}-unwind
      USES_TERMINAL VERBATIM)
  endif()
  set_target_properties(ptsan-glibc-${mode} PROPERTIES
    PTSAN_GLIBC_COMPILER "${ptsan_clang}"
    PTSAN_GLIBC_CONFIG "${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-${mode}")
  install(DIRECTORY "${root}/libc/" DESTINATION "${ptsan_install_root}/glibc-${mode}/libc"
    USE_SOURCE_PERMISSIONS COMPONENT ptsan-dependencies)
  if(mode IN_LIST PTSAN_GLIBC_MODES)
    add_dependencies(ptsan-glibc ptsan-glibc-${mode}-cxx)
  endif()
endforeach()
add_dependencies(ptsan-dependencies ptsan-glibc)

# Optional integration tests use glibc's own runner and per-test inputs.
set(PTSAN_GLIBC_UPSTREAM_TESTS "" CACHE STRING "Upstream glibc subdir/test names to compare")
set(PTSAN_GLIBC_UPSTREAM_MODE id32-strict CACHE STRING "Static glibc mode for upstream tests")
if(PTSAN_GLIBC_UPSTREAM_TESTS)
  if(NOT PTSAN_GLIBC_UPSTREAM_MODE IN_LIST PTSAN_GLIBC_MODES OR
     PTSAN_GLIBC_UPSTREAM_MODE MATCHES "shared")
    message(FATAL_ERROR "PTSAN_GLIBC_UPSTREAM_MODE must select a configured static mode")
  endif()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_custom_target(check-ptsan-glibc-upstream
    COMMAND ${Python3_EXECUTABLE} "${ptsan_source}/utils/ptsan_glibc/check-upstream.py"
      --source "${PTSAN_GLIBC_SOURCE_DIR}" --plain "${ptsan_glibc_plain}/build"
      --build "${PTSAN_DEPENDENCIES_DIR}/glibc-${PTSAN_GLIBC_UPSTREAM_MODE}/build"
      --compiler "${ptsan_clang}"
      --config-prefix "${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-${PTSAN_GLIBC_UPSTREAM_MODE}"
      --make "${PTSAN_MAKE}" --readelf "${LLVM_RUNTIME_OUTPUT_INTDIR}/llvm-readelf"
      --output "${PTSAN_DEPENDENCIES_DIR}/glibc-upstream-tests"
      ${PTSAN_GLIBC_UPSTREAM_TESTS}
    DEPENDS ptsan-glibc-${PTSAN_GLIBC_UPSTREAM_MODE} llvm-readelf
    USES_TERMINAL VERBATIM)
endif()
