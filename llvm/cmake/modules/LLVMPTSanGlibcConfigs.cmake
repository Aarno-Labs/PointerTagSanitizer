# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

set(config "ptsan-glibc-${mode}")
set(libroot "${ptsan_config_root}/glibc-${mode}/libc/lib")
set(staticroot "${ptsan_config_root}/glibc-${static_mode}/libc/lib")
set(cxxroot "${ptsan_config_root}/glibc-${static_mode}/cxx")
set(common "@ptsan-glibc-toolchain.cfg
${flags}
-fno-pie
-resource-dir=\"${ptsan_config_root}/glibc-runtime\"
-B\"${libroot}\"
--start-no-unused-arguments
-Wl,--gc-sections
-L\"${libroot}\"
-L\"${staticroot}\"
")
set(wraps)
if(shared)
  string(APPEND common "-no-pie
-static-libgcc
-Wl,-z,now
-Wl,--dynamic-linker,\"${libroot}/ld-linux-x86-64.so.2\"
-Wl,-rpath,\"${libroot}\"
@\"${libroot}/exports.rsp\"
-Wl,-u,__wrap_strstr
-Wl,-u,__wrap___wcscpy
-Wl,-u,__wrap___wcpcpy
-Wl,-u,__wrap___wcpncpy
-Wl,-u,__wrap___wcscat
-Wl,-u,__wrap_wcsncat
-Wl,-u,__wrap___wcsncpy
")
else()
  string(APPEND common "-static\n")
  set(wraps __libc_start_main __libc_early_init
    malloc calloc realloc free __libc_malloc __libc_calloc __libc_realloc __libc_free
    aligned_alloc memalign __libc_memalign posix_memalign malloc_usable_size
    pthread_spin_init pthread_spin_lock pthread_spin_trylock pthread_spin_unlock
    strlen strcmp strncmp memcmp bcmp __memcmpeq memchr strchrnul __strchrnul
    syscall __syscall_cancel_arch mmap mmap64 munmap mremap
    stpcpy __stpcpy stpncpy __stpncpy strcpy strncpy strcat strncat __strncat
    mempcpy __mempcpy strnlen __strnlen strchr index strrchr rindex strstr
    memrchr __memrchr rawmemchr __rawmemchr strcspn strspn strpbrk
    __memcpy_chk __memmove_chk __mempcpy_chk __memset_chk
    __mpn_lshift __mpn_rshift __mpn_mul_1 __mpn_addmul_1 __mpn_submul_1 __mpn_add_n __mpn_sub_n
    wcslen __wcslen wcschr __wcschr wcsrchr wmemchr __wmemchr
    wcscmp __wcscmp wmemcmp __wmemcmp wmemset __wmemset __wmemset_chk
    wcscpy __wcscpy wcpcpy __wcpcpy wcpncpy __wcpncpy
    wcscat __wcscat wcsncat wcsncpy __wcsncpy wcsncmp
    strcasecmp __strcasecmp strncasecmp __strncasecmp
    strcasecmp_l __strcasecmp_l strncasecmp_l __strncasecmp_l
    __longjmp ____longjmp_chk _dl_allocate_tls _dl_deallocate_tls __clone_internal __longjmp_cancel)
  if(strict)
    list(APPEND wraps __pthread_mutex_lock __pthread_mutex_unlock __libc_init_first
      __sigjmp_save _dl_allocate_tls_init __libc_setup_tls _dl_tls_get_addr_soft)
  endif()
endif()
foreach(name IN LISTS wraps)
  string(APPEND common "-Wl,--wrap=${name}\n")
endforeach()
if(shared)
  foreach(name lshift rshift mul_1 addmul_1 submul_1 add_n sub_n)
    string(APPEND common "-l:${name}.o\n-Wl,--defsym=__real___mpn_${name}=__mpn_${name}\n")
  endforeach()
  foreach(name __longjmp __longjmp_cancel ____longjmp_chk)
    string(APPEND common "-l:${name}.o\n-Wl,--defsym=__real_${name}=${name}\n")
  endforeach()
  string(APPEND common "-L\"${ptsan_config_root}/glibc-runtime/lib/linux\"\n"
    "-Wl,--whole-archive,-l:libclang_rt.${runtime}_glibc_dynamic-x86_64.a,--no-whole-archive\n")
endif()

foreach(language c cxx)
  set(options "${ptsan_config_header}")
  set(suffix "-c")
  if(language STREQUAL "cxx")
    set(suffix "")
    string(APPEND options "-nostdinc++\n-isystem \"${cxxroot}/include/c++/v1\"\n-stdlib=libc++\n")
  endif()
  string(APPEND options "${common}")
  if(strict OR shared OR language STREQUAL "cxx")
    string(APPEND options "-L\"${cxxroot}/lib\"\n--rtlib=compiler-rt\n--unwindlib=libunwind\n"
      "-Wl,--eh-frame-hdr,-u,_Unwind_GetIPInfo,-u,__gcc_personality_v0\n")
  else()
    foreach(name __register_frame_info __deregister_frame_info _Unwind_Find_FDE)
      string(APPEND options "-Wl,--wrap=${name}\n")
    endforeach()
  endif()
  ptsan_generate_config(${config}${suffix}.cfg "${options}--end-no-unused-arguments\n")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${ptsan_glibc_scripts}/LLVMPTSanGlibcToolchain.cmake.in")
file(READ "${ptsan_glibc_scripts}/LLVMPTSanGlibcToolchain.cmake.in" toolchain)
string(CONFIGURE "${toolchain}" toolchain @ONLY)
ptsan_generate_config(${config}.cmake "${toolchain}")
