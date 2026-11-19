# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Included once per glibc mode. Keep compilation and linking separate: ordinary
# static host-glibc PTSan links remain rejected by the Clang driver.
set(config "ptsan-glibc-${mode}")
set(libroot "${ptsan_config_root}/glibc-${mode}/libc/lib")
set(staticroot "${ptsan_config_root}/glibc-${static_mode}/libc/lib")
set(cxxroot "${ptsan_config_root}/glibc-${static_mode}/cxx")
ptsan_generate_config(${config}-c.cfg
  "${ptsan_config_header}@ptsan-glibc-toolchain.cfg\n${flags}\n-fno-pie\n")
ptsan_generate_config(${config}.cfg
  "${ptsan_config_header}@${config}-c.cfg\n-nostdinc++\n-isystem \"${cxxroot}/include/c++/v1\"\n")
set(link "${ptsan_config_header}@ptsan-glibc-toolchain.cfg
-nostdlib
-Wl,--gc-sections
-Wl,-T,\"${ptsan_config_root}/glibc-runtime/lib/linux/ptsan-init-ro.ld\"
-L\"${libroot}\"
-L\"${staticroot}\"
-L\"${cxxroot}/lib\"
-L\"${ptsan_config_root}/glibc-runtime/lib/linux\"
")
set(wraps)
if(shared)
  string(APPEND link "-no-pie
-Wl,-z,now
-Wl,--dynamic-linker,\"${libroot}/ld-linux-x86-64.so.2\"
-Wl,-rpath,\"${libroot}\"
@\"${libroot}/exports.rsp\"
-Wl,-l:crt1.o,-l:crti.o,-l:crtbegin.o
")
else()
  string(APPEND link "-static\n-Wl,-l:crt1.o,-l:crti.o,-l:crtbeginT.o\n")
  set(wraps __libc_start_main __libc_early_init
    malloc calloc realloc free __libc_malloc __libc_calloc __libc_realloc __libc_free
    aligned_alloc memalign __libc_memalign posix_memalign malloc_usable_size
    strlen strcmp strncmp memcmp bcmp __memcmpeq memchr strchrnul __strchrnul
    syscall __syscall_cancel_arch mmap mmap64 munmap mremap
    stpcpy __stpcpy stpncpy __stpncpy strcpy strncpy strcat strncat __strncat
    mempcpy __mempcpy strnlen __strnlen strchr index strrchr rindex
    memrchr __memrchr rawmemchr __rawmemchr strcspn strspn
    __memcpy_chk __memmove_chk __mempcpy_chk __memset_chk
    __mpn_lshift __mpn_rshift __mpn_mul_1 __mpn_addmul_1 __mpn_submul_1 __mpn_add_n __mpn_sub_n
    wcslen __wcslen wcschr __wcschr wcsrchr wmemchr __wmemchr
    wcscmp __wcscmp wmemcmp __wmemcmp wmemset __wmemset
    strcasecmp __strcasecmp strncasecmp __strncasecmp
    strcasecmp_l __strcasecmp_l strncasecmp_l __strncasecmp_l
    __longjmp ____longjmp_chk _dl_allocate_tls _dl_deallocate_tls __clone_internal __longjmp_cancel)
  if(strict)
    list(APPEND wraps __pthread_mutex_lock __pthread_mutex_unlock __libc_init_first
      __sigjmp_save _dl_allocate_tls_init __libc_setup_tls _dl_tls_get_addr_soft)
  endif()
endif()
foreach(name IN LISTS wraps)
  string(APPEND link "-Wl,--wrap=${name}\n")
endforeach()
foreach(language c cxx)
  set(language_link "${link}")
  set(libs "-Wl,--start-group\n")
  if(language STREQUAL "cxx")
    string(APPEND libs "-l:libc++.a\n-l:libc++abi.a\n-lm\n")
  endif()
  if(strict OR shared OR language STREQUAL "cxx")
    string(APPEND language_link "-Wl,--eh-frame-hdr,-u,_Unwind_GetIPInfo,-u,__gcc_personality_v0\n")
    string(APPEND libs "-l:libunwind.a\n")
  else()
    foreach(name __register_frame_info __deregister_frame_info _Unwind_Find_FDE)
      string(APPEND language_link "-Wl,--wrap=${name}\n")
    endforeach()
  endif()
  if(shared)
    string(APPEND libs "-l:s_scalbn.o\n-lm\n")
    foreach(name lshift rshift mul_1 addmul_1 submul_1 add_n sub_n)
      string(APPEND libs "-l:${name}.o\n-Wl,--defsym=__real___mpn_${name}=__mpn_${name}\n")
    endforeach()
    foreach(name __longjmp __longjmp_cancel ____longjmp_chk)
      string(APPEND libs "-l:${name}.o\n-Wl,--defsym=__real_${name}=${name}\n")
    endforeach()
    string(APPEND libs "-Wl,--whole-archive\n-l:libclang_rt.${runtime}_glibc_dynamic-x86_64.a\n-Wl,--no-whole-archive\n")
  endif()
  string(APPEND libs "-l:libclang_rt.${runtime}_glibc-x86_64.a\n")
  if(shared)
    string(APPEND libs "-l:libc.so\n-l:libc_nonshared.a\n-l:ld-linux-x86-64.so.2\n")
  else()
    string(APPEND libs "-l:libc.a\n")
  endif()
  string(APPEND libs "-lgcc\n-lgcc_eh\n-Wl,--end-group,-l:crtend.o,-l:crtn.o\n")
  ptsan_generate_config(${config}-${language}-link.cfg "${language_link}")
  # Response files appear AFTER application objects, preserving archive order.
  # They use library search paths from the config and contain no build paths.
  ptsan_generate_config(${config}-${language}-libs.rsp "${libs}")
  string(REPLACE "libclang_rt.${runtime}_glibc-x86_64.a"
    "libclang_rt.${runtime}_validate_glibc-x86_64.a" validated_libs "${libs}")
  ptsan_generate_config(${config}-${language}-validate-libs.rsp "${validated_libs}")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${ptsan_glibc_scripts}/LLVMPTSanGlibcToolchain.cmake.in")
file(READ "${ptsan_glibc_scripts}/LLVMPTSanGlibcToolchain.cmake.in" toolchain)
string(CONFIGURE "${toolchain}" toolchain @ONLY)
ptsan_generate_config(${config}.cmake "${toolchain}")
