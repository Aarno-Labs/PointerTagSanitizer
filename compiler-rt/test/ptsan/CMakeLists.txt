set(PTSAN_LIT_TESTS_DIR ${CMAKE_CURRENT_SOURCE_DIR})

set(PTSAN_TESTSUITES)

set(PTSAN_TEST_ARCH ${PTSAN_SUPPORTED_ARCH})

foreach(arch ${PTSAN_TEST_ARCH})
  set(PTSAN_TEST_TARGET_ARCH ${arch})
  string(TOLOWER "-${arch}" PTSAN_TEST_CONFIG_SUFFIX)
  get_test_cc_for_arch(${arch} PTSAN_TEST_TARGET_CC PTSAN_TEST_TARGET_CFLAGS)
  string(TOUPPER ${arch} ARCH_UPPER_CASE)
  set(CONFIG_NAME ${ARCH_UPPER_CASE}Config)

  configure_lit_site_cfg(
    ${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in
    ${CMAKE_CURRENT_BINARY_DIR}/${CONFIG_NAME}/lit.site.cfg.py)
  list(APPEND PTSAN_TESTSUITES ${CMAKE_CURRENT_BINARY_DIR}/${CONFIG_NAME})
endforeach()

set(PTSAN_TEST_DEPS ${SANITIZER_COMMON_LIT_TEST_DEPS})
list(APPEND PTSAN_TEST_DEPS ptsan ptsan-runtime-validate)
list(APPEND PTSAN_TEST_DEPS opt llc)

add_lit_testsuite(check-ptsan "Running the Pointer Tag Sanitizer tests"
  ${PTSAN_TESTSUITES}
  DEPENDS ${PTSAN_TEST_DEPS})

# The musl tests use a separately built, PTSan-instrumented libc and its
# matching runtime. Keep them opt-in so the normal check-ptsan target
# neither requires those artifacts nor silently falls back to the host libc.
if(LLVM_ENABLE_PTSAN_DEPENDENCIES AND LLVM_INCLUDE_RUNTIMES AND
   PTSAN_MUSL_SOURCE_DIR AND NOT COMPILER_RT_STANDALONE_BUILD AND
   NOT LLVM_RUNTIMES_BUILD)
  set(PTSAN_MUSL_TEST_TARGET_ARCH "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  if(PTSAN_MUSL_TEST_TARGET_ARCH MATCHES "^(aarch64|arm64|ARM64)$")
    set(PTSAN_MUSL_TEST_TARGET_ARCH aarch64)
  elseif(PTSAN_MUSL_TEST_TARGET_ARCH MATCHES "^(x86_64|amd64|AMD64)$")
    set(PTSAN_MUSL_TEST_TARGET_ARCH x86_64)
  else()
    message(FATAL_ERROR
      "Unsupported PTSan musl test architecture '${PTSAN_MUSL_TEST_TARGET_ARCH}'")
  endif()
  # These dependency targets are defined after compiler-rt. Resolve their
  # paths at generation time, before any dependency artifacts need to exist.
  set(PTSAN_MUSL_TEST_COMPILER
    "$<TARGET_PROPERTY:ptsan-musl-strict,PTSAN_MUSL_COMPILER>")
  set(PTSAN_MUSL_TEST_CONFIGS "")
  foreach(mode strict nonstrict id32-strict id32-nonstrict id32-strict-indicator)
    string(APPEND PTSAN_MUSL_TEST_CONFIGS
      "    '${mode}': ('$<TARGET_PROPERTY:ptsan-musl-${mode},PTSAN_MUSL_CONFIG>', "
      "'$<TARGET_PROPERTY:ptsan-musl-${mode}-cxx,PTSAN_MUSL_CXX_CONFIG>'),\n")
  endforeach()
  set(PTSAN_MUSL_TEST_CONFIG_DIR
    ${CMAKE_CURRENT_BINARY_DIR}/Musl${PTSAN_MUSL_TEST_TARGET_ARCH}Config)

  configure_lit_site_cfg(
    ${CMAKE_CURRENT_SOURCE_DIR}/Musl/lit.site.cfg.py.in
    ${PTSAN_MUSL_TEST_CONFIG_DIR}/lit.site.cfg.py.in)
  file(GENERATE OUTPUT ${PTSAN_MUSL_TEST_CONFIG_DIR}/lit.site.cfg.py
    INPUT ${PTSAN_MUSL_TEST_CONFIG_DIR}/lit.site.cfg.py.in)

  add_lit_testsuite(check-ptsan-musl
    "Running the Pointer Tag Sanitizer tests with instrumented musl"
    ${PTSAN_MUSL_TEST_CONFIG_DIR}
    EXCLUDE_FROM_CHECK_ALL
    DEPENDS ${SANITIZER_COMMON_LIT_TEST_DEPS} ptsan-musl-cxx ptsan-musl-validate)
endif()

# Like the musl suite, this is opt-in and never falls back to the host libc.
if(LLVM_ENABLE_PTSAN_DEPENDENCIES AND LLVM_INCLUDE_RUNTIMES AND
   (PTSAN_BUILD_GLIBC OR PTSAN_GLIBC_SOURCE_DIR) AND
   NOT COMPILER_RT_STANDALONE_BUILD AND NOT LLVM_RUNTIMES_BUILD)
  # Match the default modes before the dependency targets are defined later in
  # the LLVM configure. An explicit cache value selects the same subset in both.
  if(NOT DEFINED PTSAN_GLIBC_MODES)
    set(PTSAN_GLIBC_MODES strict id32-strict id32-nonstrict
      id32-strict-shared id32-nonstrict-shared)
  endif()
  set(PTSAN_GLIBC_TEST_COMPILER "$<TARGET_FILE:clang>")
  set(PTSAN_GLIBC_TESTSUITES)
  foreach(PTSAN_GLIBC_TEST_MODE plain ${PTSAN_GLIBC_MODES})
    set(PTSAN_GLIBC_TEST_CONFIG_DIR
      "${CMAKE_CURRENT_BINARY_DIR}/Glibc-${PTSAN_GLIBC_TEST_MODE}")
    set(PTSAN_GLIBC_TEST_CONFIG
      "${LLVM_RUNTIME_OUTPUT_INTDIR}/ptsan-glibc-${PTSAN_GLIBC_TEST_MODE}")
    configure_lit_site_cfg(
      ${CMAKE_CURRENT_SOURCE_DIR}/Glibc/lit.site.cfg.py.in
      ${PTSAN_GLIBC_TEST_CONFIG_DIR}/lit.site.cfg.py.in)
    file(GENERATE OUTPUT ${PTSAN_GLIBC_TEST_CONFIG_DIR}/lit.site.cfg.py
      INPUT ${PTSAN_GLIBC_TEST_CONFIG_DIR}/lit.site.cfg.py.in)
    list(APPEND PTSAN_GLIBC_TESTSUITES "${PTSAN_GLIBC_TEST_CONFIG_DIR}")
  endforeach()
  add_lit_testsuite(check-ptsan-glibc
    "Running the Pointer Tag Sanitizer tests with instrumented glibc"
    ${PTSAN_GLIBC_TESTSUITES}
    EXCLUDE_FROM_CHECK_ALL
    DEPENDS ${SANITIZER_COMMON_LIT_TEST_DEPS} ptsan-glibc ptsan-glibc-validate)
endif()
