//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#ifndef PTSAN_GLIBC_DL_AUXV_H
#define PTSAN_GLIBC_DL_AUXV_H
#include_next <dl-auxv.h>

// Called before TLS is installed. The rest of dl-support runs after runtime
// initialization and needs full pointer metadata in strict mode.
extern void _dl_aux_init(ElfW(auxv_t) *)
    __attribute__((disable_sanitizer_instrumentation, noinline));
#ifdef PTSAN_GLIBC_STARTUP
#include <list.h>
#include <ptsan-tls.h>

// Global initialization has encoded this root before native TLS setup runs.
// Slotinfo retains the native alias; checked namespace users need the original.
extern uintptr_t ptsan_get_address(const void *);
extern void __real___libc_setup_tls(void);
__attribute__((disable_sanitizer_instrumentation)) void
__wrap___libc_setup_tls(void) {
  struct link_map *encoded = GL(dl_ns)[LM_ID_BASE]._ns_loaded;
  GL(dl_ns)[LM_ID_BASE]._ns_loaded = (void *)ptsan_get_address(encoded);
  __real___libc_setup_tls();
  GL(dl_ns)[LM_ID_BASE]._ns_loaded = encoded;
}

size_t ptsan_glibc_tls_size(struct link_map *map) {
  return map->l_tls_blocksize;
}

// Reuse glibc's late startup body with checked stack/TLS state and the syscall
// exit hook. Native argv is forwarded unchanged to main's existing entry ABI.
#define MAIN_AUXVEC_DECL
#define MAIN_AUXVEC_PARAM
#include <libc_start_call_main.h>
#undef MAIN_AUXVEC_DECL
#undef MAIN_AUXVEC_PARAM

_Noreturn void ptsan_glibc_start_call_main(int (*main)(int, char **, char **),
                                           int argc, char **argv) {
  __libc_start_call_main(main, argc, argv);
}

#include <ptsan-main-thread.h>

#endif
#endif
