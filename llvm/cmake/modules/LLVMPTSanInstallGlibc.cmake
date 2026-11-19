# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Upstream install replaces unchanged headers. Stage it first, then preserve
# timestamps in the sysroot so dependent runtimes do not rebuild on every make.
if(PTSAN_PLAIN)
  set(staging "${PTSAN_BINARY_DIR}/install-tree")
  execute_process(COMMAND "${PTSAN_MAKE}" -C "${PTSAN_BINARY_DIR}"
    "DESTDIR=${staging}" install COMMAND_ERROR_IS_FATAL ANY)
  file(GLOB_RECURSE files LIST_DIRECTORIES FALSE RELATIVE "${staging}" "${staging}/*")
  foreach(file IN LISTS files)
    if(IS_SYMLINK "${staging}/${file}")
      file(READ_SYMLINK "${staging}/${file}" target)
      get_filename_component(dir "${PTSAN_INSTALL_DIR}/${file}" DIRECTORY)
      file(MAKE_DIRECTORY "${dir}")
      file(CREATE_LINK "${target}" "${PTSAN_INSTALL_DIR}/${file}" SYMBOLIC)
    else()
      configure_file("${staging}/${file}" "${PTSAN_INSTALL_DIR}/${file}" COPYONLY)
    endif()
  endforeach()
  return()
endif()

file(MAKE_DIRECTORY "${PTSAN_INSTALL_DIR}")
set(files csu/crt1.o csu/crti.o csu/crtn.o)
if(PTSAN_SHARED)
  list(APPEND files libc_nonshared.a)
else()
  list(APPEND files libc.a math/libm.a resolv/libresolv.a math/s_scalbn.o
    stdlib/lshift.o stdlib/rshift.o stdlib/mul_1.o stdlib/addmul_1.o
    stdlib/submul_1.o stdlib/add_n.o stdlib/sub_n.o
    setjmp/__longjmp.o setjmp/__longjmp_cancel.o debug/____longjmp_chk.o)
endif()
foreach(file IN LISTS files)
  get_filename_component(name "${file}" NAME)
  configure_file("${PTSAN_BINARY_DIR}/${file}" "${PTSAN_INSTALL_DIR}/${name}" COPYONLY)
endforeach()
if(PTSAN_SHARED)
  configure_file("${PTSAN_BINARY_DIR}/elf/ld.so"
    "${PTSAN_INSTALL_DIR}/ld-linux-x86-64.so.2" COPYONLY)
  # Keep the SONAME a symlink so that reinstalling replaces the old link to
  # libc.so when that name becomes the linker script.
  configure_file("${PTSAN_BINARY_DIR}/libc.so" "${PTSAN_INSTALL_DIR}/libc-2.43.so" COPYONLY)
  file(CREATE_LINK "libc-2.43.so" "${PTSAN_INSTALL_DIR}/libc.so.6" SYMBOLIC)
  # Use glibc's normal linker group with paths relative to the staged libraries.
  # This lets -lc resolve application references such as pthread_atfork from
  # libc_nonshared.a. The checked math object must also follow the application
  # so its weak PTSan defaults cannot override application-selected flags.
  file(CONFIGURE OUTPUT "${PTSAN_INSTALL_DIR}/libc.so"
    CONTENT "GROUP ( libc.so.6 libc_nonshared.a s_scalbn.o AS_NEEDED ( ld-linux-x86-64.so.2 ) )\n")
  # Export only the runtime ABI needed by checked libc, not the static startup
  # wrappers that would otherwise be retained from the archive.
  execute_process(COMMAND "${PTSAN_NM}" -u "${PTSAN_INSTALL_DIR}/libc.so.6"
    OUTPUT_VARIABLE symbols COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" symbols "${symbols}")
  set(exports "")
  foreach(line IN LISTS symbols)
    if(line MATCHES "[ \t]([^ \t]*ptsan[^ \t]*|__wrap_[^ \t]+)$")
      string(APPEND exports "-Wl,--export-dynamic-symbol=${CMAKE_MATCH_1}\n")
    endif()
  endforeach()
  file(WRITE "${PTSAN_INSTALL_DIR}/exports.rsp.tmp" "${exports}")
  configure_file("${PTSAN_INSTALL_DIR}/exports.rsp.tmp"
    "${PTSAN_INSTALL_DIR}/exports.rsp" COPYONLY)
  file(REMOVE "${PTSAN_INSTALL_DIR}/exports.rsp.tmp")
endif()
