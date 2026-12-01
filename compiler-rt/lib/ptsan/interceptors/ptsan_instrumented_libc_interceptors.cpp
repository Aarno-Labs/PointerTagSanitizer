//===-- ptsan_instrumented_libc_interceptors.cpp ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The normal PTSan runtime intercepts libc so it can strip pointer IDs before
// entering uninstrumented code.  A libc built with PTSan needs the opposite:
// pointers must retain their IDs so libc can validate and propagate them.
//
// Allocation and memory boundaries are shared by instrumented musl and glibc;
// startup and thread-layout hooks remain libc-specific. The
// initial static implementation mostly uses the linker's --wrap support;
// memcpy/memmove/memset references are redirected by the PTSan pass instead.
// This avoids dlsym-based interception and its dependency on a dynamic loader.
// Raw musl syscall boundaries live in ptsan_linux_syscalls.cpp.
//
//===----------------------------------------------------------------------===//

#include "../ptsan.h"
#include "../ptsan_bounds.h"
#include "../ptsan_ptr_utils.h"
#include "../ptsan_thread.h"
#include "../ptsan_signal.h"
#include "../ptsan_musl_internal.h"
#include "../ptsan_instrumented_libc_abi.h"
#include "ptsan_interceptors.h"

#include "sanitizer_common/sanitizer_linux.h"

#include <elf.h>
#include <link.h>
#ifdef PTSAN_GLIBC_INTERCEPTION
#include <linux/sched.h>
#endif
#include <locale.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/types.h>

using namespace __ptsan;
using namespace __sanitizer;

SANITIZER_INTERFACE_ATTRIBUTE THREADLOCAL u32 ptsan_in_libc = 0;

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void ptsan_enable_libc_instr() {
  ptsan_in_libc = 0;
}

namespace __ptsan {
void InitializeInterceptors() {}
#ifdef PTSAN_GLIBC_INTERCEPTION
char *muslMemmem(const char *haystack, uptr haystack_size,
                 const char *needle, uptr needle_size);
#endif
} // namespace __ptsan

#ifdef PTSAN_MUSL_INTERCEPTION
DECLARE_REAL(int, __libc_start_main, int (*main)(int, char **, char **),
             int argc, char **argv, void (*init)(), void (*fini)(),
             void (*ldso_fini)())
#endif
DECLARE_REAL(void *, malloc, uptr size)
DECLARE_REAL(void *, calloc, uptr nmemb, uptr size)
DECLARE_REAL(void *, __libc_malloc, uptr size)
DECLARE_REAL(void *, __libc_calloc, uptr nmemb, uptr size)
DECLARE_REAL(void *, aligned_alloc, uptr alignment, uptr size)
#ifdef PTSAN_GLIBC_INTERCEPTION
DECLARE_REAL(void *, memalign, uptr alignment, uptr size)
DECLARE_REAL(void *, __libc_memalign, uptr alignment, uptr size)
#endif
DECLARE_REAL(int, posix_memalign, void **result, uptr alignment, uptr size)
DECLARE_REAL(void *, realloc, void *ptr, uptr size)
DECLARE_REAL(void *, __libc_realloc, void *ptr, uptr size)
DECLARE_REAL(void, free, void *ptr)
DECLARE_REAL(void, __libc_free, void *ptr)
DECLARE_REAL(uptr, malloc_usable_size, void *ptr)
DECLARE_REAL(void *, memccpy, void *dest, const void *source, int character,
             uptr size)
DECLARE_REAL(char *, stpcpy, char *dest, const char *source)
DECLARE_REAL(char *, __stpcpy, char *dest, const char *source)
DECLARE_REAL(uptr, strlcpy, char *dest, const char *source, uptr size)
DECLARE_REAL(char *, stpncpy, char *dest, const char *source, uptr size)
DECLARE_REAL(char *, __stpncpy, char *dest, const char *source, uptr size)
#ifdef PTSAN_MUSL_INTERCEPTION
DECLARE_REAL(char *, strstr, const char *haystack, const char *needle)
#endif
DECLARE_REAL(NORETURN void, longjmp, jmp_buf environment, int value)
DECLARE_REAL(NORETURN void, _longjmp, jmp_buf environment, int value)
DECLARE_REAL(NORETURN void, siglongjmp, sigjmp_buf environment, int value)
DECLARE_REAL(int, munmap, void *address, uptr size)
using PhdrCallback = int (*)(struct dl_phdr_info *, size_t, void *);
DECLARE_REAL(int, dl_iterate_phdr, PhdrCallback callback, void *data)
DECLARE_REAL(int, __pthread_create, void *thread, void *attr,
             void *(*callback)(void *), void *arg)
DECLARE_REAL(int, __clone, int (*callback)(void *), void *stack, int flags,
             void *arg, ...)
DECLARE_REAL(void *, __copy_tls, unsigned char *memory)
DECLARE_REAL(NORETURN void, __unmapself, void *base, uptr size)

extern "C" {
extern char *__progname;
extern char *__progname_full;
extern char **__environ;
extern volatile int __thread_list_lock;
extern void *ThreadListLockProxy asm("__thread_list_lock.ptsan.ptr");
extern void *MainTSDProxy asm("__pthread_tsd_main.ptsan.ptr");

void _init() __attribute__((weak));
extern void (*const __init_array_start)(void);
extern void (*const __init_array_end)(void);
void __ptsan_finish_instrumented_libc_init();
}

// These functions are not linker-wrapped. Bind their REAL declarations to
// the raw symbols directly; in particular, do not redirect intrinsic libcalls.
extern "C" {
void *REAL(memcpy)(void *dest, const void *src, uptr size) asm("memcpy");
void *REAL(memmove)(void *dest, const void *src, uptr size) asm("memmove");
void *REAL(memset)(void *dest, int value, uptr size) asm("memset");
void *REAL(__tls_get_addr)(const uptr *index) asm("__tls_get_addr");
}

static int CapturedArgc;
static char **CapturedArgv;
#ifdef PTSAN_MUSL_INTERCEPTION
static int (*CapturedMain)(int, char **, char **);
static char **InitialEnvironment;
#endif

extern "C" {
extern const ptsan_global_initializer __start_ptsan_global_init[]
    __attribute__((weak, visibility("hidden")));
extern const ptsan_global_initializer __stop_ptsan_global_init[]
    __attribute__((weak, visibility("hidden")));
}

static void initializeGlobals(void (*additional)(int) = nullptr,
                              const dl_phdr_info *libc_info = nullptr) {
  InitializeSharedConstantRanges(libc_info);
  for (auto *module = __start_ptsan_global_init;
       module != __stop_ptsan_global_init; ++module)
    module->externs();
  if (additional)
    additional(0);
  for (auto *module = __start_ptsan_global_init;
       module != __stop_ptsan_global_init; ++module)
    module->tags();
  if (additional)
    additional(1);
  for (auto *module = __start_ptsan_global_init;
       module != __stop_ptsan_global_init; ++module)
    module->pointers();
  if (additional)
    additional(2);
}

#ifdef PTSAN_GLIBC_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void
ptsan_glibc_initialize_globals(void (*libc_globals)(int),
                               const dl_phdr_info *libc_info) {
  __ptsan_init_ids();
  initializeGlobals(libc_globals, libc_info);
}
#endif

#ifdef PTSAN_MUSL_INTERCEPTION
static int callMain(int argc, char **argv, char **envp) {
  // Musl saved this raw envp before __libc_start_init. Reuse its startup ID,
  // not the current environ, which application constructors may have changed.
  return CapturedMain(argc, argv, copy_id(envp, InitialEnvironment));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int __wrap___libc_start_main(
    int (*main)(int, char **, char **), int argc, char **argv, void (*init)(),
    void (*fini)(), void (*ldso_fini)()) {
  __ptsan_init_ids();
  initializeGlobals();
  // TLS does not exist yet. Keep musl's startup inputs raw:
  // its uninstrumented __init_libc reads argv[0] to initialize program names.
  CapturedArgc = argc;
  CapturedArgv = argv;
  CapturedMain = main;
  return REAL(__libc_start_main)(callMain, argc, argv, init, fini, ldso_fini);
}

#endif

static void initializeStartupStrings(bool copy_vectors = false) {
  // Treat the initial argument/environment strings as one process-lifetime
  // object, asserting contiguity below. Perl computes its length across strings
  // and overwrites it for $0; both operations need a shared ID and bounds.
  // XXX: If it ever matters, we can add a cli arg to give each entry
  // its own bounds
  char **env = __environ;
  if (copy_vectors) {
    // A native dynamic loader retains the original argv/envp vectors. Give
    // checked libc its own vectors without changing the shared string storage.
    uptr env_count = 0;
    while (env[env_count])
      ++env_count;
    uptr argv_bytes = (CapturedArgc + 1) * sizeof(char *);
    uptr env_bytes = (env_count + 1) * sizeof(char *);
    auto **argv_copy = (char **)MmapOrDie(argv_bytes, "PTSan argv");
    auto **env_copy = (char **)MmapOrDie(env_bytes, "PTSan environ");
    internal_memcpy(argv_copy, CapturedArgv, argv_bytes);
    internal_memcpy(env_copy, env, env_bytes);
    CapturedArgv = argv_copy;
    env = env_copy;
  }
  char *begin = CapturedArgc > 0 ? CapturedArgv[0] : env[0];
  uptr end = (uptr)begin;
  for (int i = 0; i < CapturedArgc; ++i) {
    char *str = CapturedArgv[i];
    CHECK_EQ((uptr)str, end);
    end += internal_strlen(str) + 1;
  }
  uptr count = 0;
  for (; env[count]; ++count) {
    CHECK_EQ((uptr)env[count], end);
    end += internal_strlen(env[count]) + 1;
  }

  PTSanID id = begin ? ptsan_get_next_global_id(begin, end - (uptr)begin) : 0;
  for (int i = 0; i < CapturedArgc; ++i) {
    char *str = CapturedArgv[i];
    CapturedArgv[i] = set_id(str, id);
  }
  for (uptr i = 0; i < count; ++i) {
    env[i] = set_id(env[i], id);
  }

#ifdef PTSAN_MUSL_INTERCEPTION
  // __init_libc already saved raw aliases of argv[0]. The short name points
  // inside the full name, so both must retain that string's ID. With no argv
  // entries musl instead uses AT_EXECFN (or an empty-string fallback).
  PTSanID nameID;
  if (CapturedArgc > 0) {
    CHECK(__progname_full == clear_id(CapturedArgv[0]));
    nameID = get_id(CapturedArgv[0]);
  } else {
    uptr name_sz = internal_strlen(__progname_full) + 1;
    nameID = ptsan_get_next_global_id(__progname_full, name_sz);
  }
  __progname_full = set_id(__progname_full, nameID);
  __progname = set_id(__progname, nameID);
#endif

  // Include the terminating null slot, even for an empty environment. Public
  // environ aliases this same variable, so both names see the tagged array.
  PTSanID arrayID = ptsan_get_next_global_id(env, (count + 1) * sizeof(char *));
  __environ = set_id(env, arrayID);
#ifdef PTSAN_MUSL_INTERCEPTION
  InitialEnvironment = __environ;
#endif
}

#ifdef PTSAN_GLIBC_INTERCEPTION
// Shared startup borrows the existing startup-string policy. Return the raw
// argv vector for main's entry ABI and the tagged environment for libc.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE char **
ptsan_glibc_copy_arguments(int argc, char **argv, char **envp,
                           char ***checked_envp) {
  CapturedArgc = argc;
  CapturedArgv = argv;
  __environ = envp;
  initializeStartupStrings(true);
  *checked_envp = __environ;
  return CapturedArgv;
}
#endif

static size_t *initializeAuxiliaryVector(size_t *auxv) {
  // The kernel placed key/value pairs after envp's null slot. __init_libc
  // saved this array as a raw pointer; register the terminating pair too.
  uptr count = 0;
  uptr phnum = 0;
  uptr phent = 0;
  for (; auxv[count] != AT_NULL; count += 2) {
    if (auxv[count] == AT_PHNUM) {
      phnum = auxv[count + 1];
    }
    if (auxv[count] == AT_PHENT) {
      phent = auxv[count + 1];
    }
  }

  // Entry order is not significant; collect the table dimensions before
  // registering pointer-valued payloads. All other values remain untouched.
  for (uptr i = 0; i < count; i += 2) {
    void *ptr = (void *)auxv[i + 1];
    uptr size;
    switch (auxv[i]) {
    case AT_EXECFN:
#ifdef PTSAN_MUSL_INTERCEPTION
      // With no argv[0], musl uses AT_EXECFN as the full program name.
      // Argument initialization already registered that backing string.
      if (ptr == clear_id(__progname_full)) {
        auxv[i + 1] = (size_t)copy_id(ptr, __progname_full);
        continue;
      }
#endif
      [[fallthrough]];
    case AT_PLATFORM:
    case AT_BASE_PLATFORM:
      size = internal_strlen((const char *)ptr) + 1;
      break;
    case AT_RANDOM:
      size = 16;
      break;
    case AT_PHDR:
      size = phnum * phent;
      break;
    default:
      continue;
    }
    PTSanID id = ptsan_get_next_global_id(ptr, size);
    auxv[i + 1] = (size_t)set_id(ptr, id);
  }
  PTSanID id = ptsan_get_next_global_id(auxv, (count + 2) * sizeof(size_t));
  return set_id(auxv, id);
}

#ifdef PTSAN_MUSL_INTERCEPTION
static void initializeStartupMemory() {
  initializeStartupStrings();
  ptsan_musl_set_auxv(initializeAuxiliaryVector(ptsan_musl_get_auxv()));
}

struct PhdrCallbackContext {
  PhdrCallback callback;
  void *data;
};

static int callPhdrCallback(struct dl_phdr_info *info, size_t size, void *data) {
  auto *context = (PhdrCallbackContext *)data;
  auto *raw_info = clear_id(info);
  const auto *phdrs = clear_id(raw_info->dlpi_phdr);
  for (uptr i = 0; i < raw_info->dlpi_phnum; ++i) {
    if (phdrs[i].p_type == PT_PHDR) {
      // musl subtracts p_vaddr from AT_PHDR, which contains a pointer ID after
      // startup. dlpi_addr is a numeric load bias: decode the original pointer
      // before subtracting, since arithmetic may corrupt an encoded ID.
      raw_info->dlpi_addr = reinterpret_cast<uptr>(phdrs) - phdrs[i].p_vaddr;
      break;
    }
  }

  // Preserve musl's tagged stack object and pointer fields for checked callers.
  return context->callback(info, size, context->data);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_dl_iterate_phdr(PhdrCallback callback, void *data) {
  // Shared-constant discovery also calls here during runtime initialization.
  // Forward the callback without allocating IDs or forcing initialization;
  // decoding the still-raw AT_PHDR pointer leaves its address unchanged.
  PhdrCallbackContext context = {callback, data};
  return REAL(dl_iterate_phdr)(callPhdrCallback, &context);
}

// Finish the libc-dependent runtime setup before ordinary application
// constructors. Global proxies and initializer pointers are already tagged.
__attribute__((constructor(2))) static void finishPTSanInitialization() {
  // This global is defined in the uninstrumented __init_tls object. Publish
  // its ID after early global initialization has populated extern proxies.
  void *lock = (void *)&__thread_list_lock;
  ThreadListLockProxy = set_id(
      lock, ptsan_get_next_global_id(lock, sizeof(__thread_list_lock)));
  PTSanThread *thread = GetCurrentThread();
  thread->ClearChildTidID = get_id(ThreadListLockProxy);
  // The uninstrumented __init_tp saved a raw global-locale address.
  // Let instrumented musl install the normal tagged global-locale pointer.
  uselocale(LC_GLOBAL_LOCALE);
  __ptsan_finish_instrumented_libc_init();
}

// musl does not process .preinit_array.  __libc_start_init runs after musl has
// initialized TLS and its own process state, but before application constructors.
// The allocator and ordinary globals were initialized before __init_libc;
// initialize thread-local IDs and the libc-dependent runtime here.
//
// This is musl's libc_start_init, with the PTSan initialization call added.
// Keep the constructor iteration in sync with musl src/env/__libc_start_main.c.
extern "C" __attribute__((visibility("hidden"))) void __libc_start_init() {
  PTSanThread::InitTLS();
  ptsan_enable_libc_instr();
  __ptsan_init();
  void *self = ptsan_musl_self();
  ptsan_musl_init_main_thread(
      set_id(self, ptsan_get_next_global_id(self, ptsan_musl_thread_size())));
  initializeStartupMemory();
  if (_init) {
    _init();
  }
  uptr current = (uptr)&__init_array_start;
  const uptr end = (uptr)&__init_array_end;
  for (; current < end; current += sizeof(void (*)())) {
    (*(void (**)())current)();
  }
}

#else
// Preserve the allocation ID for child descriptors. Only the initial thread
// needs a process-lifetime descriptor ID; its storage comes from native TLS.
static THREADLOCAL void *GlibcSelf;
static THREADLOCAL void *GlibcTLS;
extern "C" void ptsan_register_tls(void (*)(), void (*)(), void (*)());
static void initializeGlibcTLS() {}
static void destroyGlibcTLS() {
  if (GlibcTLS) {
    ptsan_mark_ptr_freed(GlibcTLS, FREE_TY::NONE);
    GlibcTLS = nullptr;
  }
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *ptsan_glibc_self(uptr size) {
  if (!GlibcSelf) {
    void *self = __builtin_thread_pointer();
    GlibcSelf = set_id(self, ptsan_get_next_global_id(self, size));
  }
  return GlibcSelf;
}

// dl-tls.o calls these internal aliases with a native loader lock. Restrict
// metadata recovery to this known object; public application mutexes still
// enter their checked implementation with the original pointer.
extern "C" pthread_mutex_t _dl_load_tls_lock;
static pthread_mutex_t *LoaderTLSLock;
static pthread_mutex_t *loaderLockArgument(pthread_mutex_t *mutex) {
  return mutex == &_dl_load_tls_lock ? LoaderTLSLock : mutex;
}
DECLARE_REAL(int, __pthread_mutex_lock, pthread_mutex_t *)
DECLARE_REAL(int, __pthread_mutex_unlock, pthread_mutex_t *)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___pthread_mutex_lock(pthread_mutex_t *mutex) {
  return REAL(__pthread_mutex_lock)(loaderLockArgument(mutex));
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___pthread_mutex_unlock(pthread_mutex_t *mutex) {
  return REAL(__pthread_mutex_unlock)(loaderLockArgument(mutex));
}

DECLARE_REAL(int, __libc_start_main, int (*main)(int, char **, char **),
             int argc, char **argv, void (*init)(), void (*fini)(),
             void (*ldso_fini)(), void *stack_end)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___libc_start_main(int (*main)(int, char **, char **), int argc,
                         char **argv, void (*init)(), void (*fini)(),
                         void (*ldso_fini)(), void *stack_end) {
  __ptsan_init_ids();
  // Checked static glibc can use tagged globals before __ptsan_init runs.
  if (ClLAM)
    ptsan_enable_lam_u48();
  initializeGlobals();
  CapturedArgc = argc;
  CapturedArgv = argv;
  ptsan_register_tls(initializeGlibcTLS, initializeGlibcTLS, destroyGlibcTLS);
  if (ClStrictMode)
    LoaderTLSLock = set_id(&_dl_load_tls_lock,
                           ptsan_get_next_global_id(&_dl_load_tls_lock,
                                                    sizeof(_dl_load_tls_lock)));
  return REAL(__libc_start_main)(main, argc, argv, init, fini, ldso_fini,
                                 stack_end);
}

DECLARE_REAL(void, __libc_init_first, int, char **, char **)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void
__wrap___libc_init_first(int argc, char **argv, char **envp) {
  PTSanID id = ptsan_get_next_global_id(argv, (argc + 1) * sizeof(char *));
  REAL(__libc_init_first)(argc, set_id(argv, id), envp);
}

extern "C" {
extern const ElfW(Ehdr) * _dl_sysinfo_dso;
extern const ElfW(Phdr) * _dl_phdr;
extern const char *_dl_platform;
extern ElfW(auxv_t) * _dl_auxv;
}
static void initializeGlibcVDSO() {
  const auto *header = _dl_sysinfo_dso;
  if (!header)
    return;
  const auto *phdr = (const ElfW(Phdr) *)((uptr)header + header->e_phoff);
  uptr size = sizeof(*header);
  for (unsigned i = 0; i < header->e_phnum; ++i)
    if (phdr[i].p_type == PT_LOAD)
      size = Max(size, (uptr)(phdr[i].p_vaddr + phdr[i].p_memsz));
  _dl_sysinfo_dso =
      set_id(header, ptsan_get_next_global_id((void *)header, size));
}

static void initializeGlibcStartupMemory() {
  initializeStartupStrings();
  initializeGlibcVDSO();
  auto *auxv = _dl_auxv;
  _dl_auxv = (ElfW(auxv_t) *)initializeAuxiliaryVector((size_t *)auxv);
  for (; auxv->a_type != AT_NULL; ++auxv) {
    switch (auxv->a_type) {
    case AT_PHDR:
      _dl_phdr = (const ElfW(Phdr) *)auxv->a_un.a_val;
      break;
    case AT_PLATFORM:
      _dl_platform = (const char *)auxv->a_un.a_val;
      break;
    case AT_SYSINFO_EHDR:
      auxv->a_un.a_val = (uptr)_dl_sysinfo_dso;
      break;
    }
  }
}

// Supplied by the strict dl-support overlay; non-strict builds omit it.
extern "C" void *ptsan_glibc_init_main_thread() SANITIZER_WEAK_ATTRIBUTE;

// Static glibc calls this after establishing TLS and before libc constructors.
// Keep the earlier bootstrap objects native; initialize the shared runtime
// here.
DECLARE_REAL(void, __libc_early_init, bool initial)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void
__wrap___libc_early_init(bool initial) {
  PTSanThread::InitTLS();
  __ptsan_init();
  // Replace the native TLS image's locale alias with its instrumented one,
  // just as the musl initialization path does.
  if (ClStrictMode) {
    CHECK(ptsan_glibc_init_main_thread);
    int *clear_child_tid = (int *)ptsan_glibc_init_main_thread();
    PTSanThread *thread = GetCurrentThread();
    thread->ClearChildTidID = get_id(clear_child_tid);
    uselocale(LC_GLOBAL_LOCALE);
    initializeGlibcStartupMemory();
  }
  __ptsan_finish_instrumented_libc_init();
  REAL(__libc_early_init)(initial);
}

// glibc's cancellation support pulls in native libgcc unwinding. Its CRT frame
// registry owns raw allocations, just like the runtime's own native metadata.
DECLARE_REAL(void, __register_frame_info, const void *begin, void *object)
DECLARE_REAL(void *, __deregister_frame_info, const void *begin)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void
__wrap___register_frame_info(const void *begin, void *object) {
  InLibcGuard guard;
  REAL(__register_frame_info)(begin, object);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___deregister_frame_info(const void *begin) {
  InLibcGuard guard;
  return REAL(__deregister_frame_info)(begin);
}
#endif

static bool bypassAllocatorMetadata() {
  // Do not touch the TLS counter before musl has initialized TLS.
  return !ptsan_initialized || ptsan_init_is_running || ptsan_in_libc;
}

static void *allocatorResult(void *ptr) {
#ifdef PTSAN_MUSL_INTERCEPTION
  // Musl returns an alias into its tagged backing mapping; glibc is native.
  return clear_id(ptr);
#else
  return ptr;
#endif
}

static void *tagAllocation(void *ptr, uptr size, uptr alignment) {
  if (!ptr || bypassAllocatorMetadata()) {
    return ptr;
  }

  // Keep the backing mapping's ID alive for allocator metadata. Callers get
  // a separate ID covering only the allocation returned by malloc.
  return tag_with_next_id(allocatorResult(ptr), size, FREE_TY::MALLOC,
                          alignment);
}

static void checkMemoryRange(const void *ptr, uptr size, const char *kind) {
  // Metadata is ready before musl startup, in both strict and non-strict modes.
  // These checks do not depend on the later libc-dependent runtime setup.
  check_range_and_report(0, ptr, size, kind);
}

#ifdef PTSAN_GLIBC_INTERCEPTION
// glibc implements these four operations in assembly on x86-64.
DECLARE_REAL(int, pthread_spin_init, pthread_spinlock_t *, int)
DECLARE_REAL(int, pthread_spin_lock, pthread_spinlock_t *)
DECLARE_REAL(int, pthread_spin_trylock, pthread_spinlock_t *)
DECLARE_REAL(int, pthread_spin_unlock, pthread_spinlock_t *)
static pthread_spinlock_t *spinLockArgument(pthread_spinlock_t *lock) {
  checkMemoryRange((const void *)lock, sizeof(*lock), "write");
  return clear_id(lock);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_pthread_spin_init(pthread_spinlock_t *lock, int pshared) {
  return REAL(pthread_spin_init)(spinLockArgument(lock), pshared);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_pthread_spin_lock(pthread_spinlock_t *lock) {
  return REAL(pthread_spin_lock)(spinLockArgument(lock));
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_pthread_spin_trylock(pthread_spinlock_t *lock) {
  return REAL(pthread_spin_trylock)(spinLockArgument(lock));
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_pthread_spin_unlock(pthread_spinlock_t *lock) {
  return REAL(pthread_spin_unlock)(spinLockArgument(lock));
}
#endif

template <typename T> static T *allocatorArgument(T *ptr) {
#ifdef PTSAN_GLIBC_INTERCEPTION
  // The initial glibc allocator is native. Musl's no-checks allocator instead
  // consumes encoded pointers and propagates their IDs internally.
  return clear_id(ptr);
#else
  return ptr;
#endif
}

typedef void *(*MallocExecutor)(uptr);
typedef void *(*CallocExecutor)(uptr, uptr);
typedef void *(*ReallocExecutor)(void *, uptr);
typedef void (*FreeExecutor)(void *);

static void *wrapMalloc(uptr size, MallocExecutor executor) {
  if (bypassAllocatorMetadata()) {
    return executor(size);
  }

  u32 old_in_libc = ptsan_in_libc++;
  void *ptr = executor(size);
  ptsan_in_libc = old_in_libc;
  return tagAllocation(ptr, size, alignof(max_align_t));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap_malloc(uptr size) {
  return wrapMalloc(size, REAL(malloc));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap___libc_malloc(uptr size) {
  return wrapMalloc(size, REAL(__libc_malloc));
}

static void *wrapCalloc(uptr nmemb, uptr size, CallocExecutor executor) {
  if (bypassAllocatorMetadata()) {
    return executor(nmemb, size);
  }

  u32 old_in_libc = ptsan_in_libc++;
  void *ptr = executor(nmemb, size);
  ptsan_in_libc = old_in_libc;

  uptr total;
  if (__builtin_mul_overflow(nmemb, size, &total)) {
    return ptr;
  }
  return tagAllocation(ptr, total, alignof(max_align_t));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap_calloc(uptr nmemb,
                                                             uptr size) {
  return wrapCalloc(nmemb, size, REAL(calloc));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap___libc_calloc(uptr nmemb,
                                                                    uptr size) {
  return wrapCalloc(nmemb, size, REAL(__libc_calloc));
}

static void *wrapAlignedAlloc(uptr alignment, uptr size,
                              void *(*executor)(uptr, uptr)) {
  if (bypassAllocatorMetadata()) {
    return executor(alignment, size);
  }

  u32 old_in_libc = ptsan_in_libc++;
  void *ptr = executor(alignment, size);
  ptsan_in_libc = old_in_libc;
  // Glibc memalign rounds non-power-of-two requests upward.
  if (ptr)
    alignment = RoundUpToPowerOfTwo(Max(alignment, uptr(1)));
  return tagAllocation(ptr, size, alignment);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_aligned_alloc(uptr alignment, uptr size) {
  return wrapAlignedAlloc(alignment, size, REAL(aligned_alloc));
}

#ifdef PTSAN_GLIBC_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap_memalign(uptr alignment,
                                                               uptr size) {
  return wrapAlignedAlloc(alignment, size, REAL(memalign));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___libc_memalign(uptr alignment, uptr size) {
  return wrapAlignedAlloc(alignment, size, REAL(__libc_memalign));
}
#endif

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_posix_memalign(void **result, uptr alignment, uptr size) {
  if (bypassAllocatorMetadata()) {
    return REAL(posix_memalign)(result, alignment, size);
  }

  checkMemoryRange(result, sizeof(void *), "write");

  u32 old_in_libc = ptsan_in_libc++;
  // Musl is instrumented: preserve the caller's ID for its output-slot write.
  int error = REAL(posix_memalign)(allocatorArgument(result), alignment, size);
  ptsan_in_libc = old_in_libc;
  if (error) {
    return error;
  }

  void **raw_result = (void **)clear_id(result);
  *raw_result = tagAllocation(*raw_result, size, alignment);
  return 0;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_malloc_usable_size(void *ptr) {
  // Musl's no-checks implementation strips accesses, not the pointer's ID.
  if (bypassAllocatorMetadata()) {
    return REAL(malloc_usable_size)(ptr);
  }

  ptsan_validate_allocation(ptr, FREE_TY::MALLOC);
  u32 old_in_libc = ptsan_in_libc++;
  uptr size = REAL(malloc_usable_size)(allocatorArgument(ptr));
  ptsan_in_libc = old_in_libc;
  return size;
}

static void *wrapRealloc(void *ptr, uptr size, ReallocExecutor executor) {
  // Keep the application ID here while musl resizes or replaces the storage.
  // tag_realloc updates its lifetime after the no-checks implementation returns.
  if (bypassAllocatorMetadata()) {
    return executor(ptr, size);
  }

  ptsan_validate_allocation(ptr, FREE_TY::MALLOC);
  u32 old_in_libc = ptsan_in_libc++;
  void *new_ptr = executor(allocatorArgument(ptr), size);
  ptsan_in_libc = old_in_libc;
  return tag_realloc(allocatorResult(new_ptr), ptr, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *__wrap_realloc(void *ptr,
                                                              uptr size) {
  return wrapRealloc(ptr, size, REAL(realloc));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___libc_realloc(void *ptr, uptr size) {
  return wrapRealloc(ptr, size, REAL(__libc_realloc));
}

static void wrapFree(void *ptr, FreeExecutor executor) {
  // Musl consumes encoded pointers even in its trusted allocator TUs.
  if (!ptr) {
    return;
  }
  if (bypassAllocatorMetadata()) {
    executor(ptr);
    return;
  }

  // Do not recycle the decode bias while musl still consumes this encoding.
  ptsan_validate_allocation(ptr, FREE_TY::MALLOC);
  u32 old_in_libc = ptsan_in_libc++;
  executor(allocatorArgument(ptr));
  ptsan_in_libc = old_in_libc;
  ptsan_mark_ptr_freed(ptr, FREE_TY::MALLOC);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void __wrap_free(void *ptr) {
  wrapFree(ptr, REAL(free));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void __wrap___libc_free(void *ptr) {
  wrapFree(ptr, REAL(__libc_free));
}

#ifdef PTSAN_MUSL_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int __wrap_munmap(void *address,
                                                           uptr size) {
  // The syscall handler validates and retires metadata only after Linux
  // accepts the request, so failed calls retain their normal errno behavior.
  return REAL(munmap)(address, size);
}
#endif

using LongjmpFunction = NORETURN void (*)(jmp_buf, int);

static NORETURN void wrapLongjmp(LongjmpFunction function, jmp_buf environment,
                                 int value) {
  checkMemoryRange(environment, sizeof(jmp_buf), "read");
  function(clear_id(environment), value);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap_longjmp(jmp_buf environment, int value) {
  wrapLongjmp(REAL(longjmp), environment, value);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap__longjmp(jmp_buf environment, int value) {
  wrapLongjmp(REAL(_longjmp), environment, value);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap_siglongjmp(sigjmp_buf environment, int value) {
  // Musl's C siglongjmp forwards to the wrapped assembly longjmp boundary.
  // Keep the encoding until that boundary performs validation and decoding.
  REAL(siglongjmp)(environment, value);
}

#ifdef PTSAN_MUSL_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___sigsetjmp_tail(sigjmp_buf environment, int value) {
  // Musl's assembly passes a raw buffer here on both returns. Keep this
  // internal mask transfer unchecked, using the same raw syscall as musl.
  auto *mask = (__sanitizer_sigset_t *)environment->__ss;
  internal_sigprocmask(SIG_SETMASK, value ? mask : nullptr,
                      value ? nullptr : mask);
  return value;
}
#else
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___sigjmp_save(sigjmp_buf environment, int save_mask) {
  // Glibc's setjmp assembly also passes a raw buffer to its C tail. The
  // bootstrap cancellation buffer has space only for registers and this flag.
  environment->__mask_was_saved =
      save_mask && internal_sigprocmask(
                       SIG_BLOCK, nullptr,
                       (__sanitizer_sigset_t *)&environment->__saved_mask) == 0;
  return 0;
}
#endif

// The descriptor is an instrumented C object; the resolver and its DTV use
// native addresses. The result remains a raw TLS ABI address (for example,
// dlpi_tls_data), not a capability granting access to an entire TLS module.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_musl_tls_get_addr(const uptr *index) {
  checkMemoryRange(index, 2 * sizeof(*index), "read");
  return REAL(__tls_get_addr)(clear_id(index));
}

// No-checks callers own any necessary validation. Preserve the destination
// representation on return while passing raw addresses to musl's assembly.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_strip_memcpy(void *dest, const void *src, uptr size) {
  REAL(memcpy)(clear_id(dest), clear_id(src), size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_strip_memmove(void *dest, const void *src, uptr size) {
  REAL(memmove)(clear_id(dest), clear_id(src), size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_strip_memset(void *dest, int value, uptr size) {
  REAL(memset)(clear_id(dest), value, size);
  return dest;
}

#ifdef PTSAN_32_BIT_IDS
// Selected only by mixed-decoding, no-checks callers. Ordinary callers retain
// the encoded-only helpers above; the destination representation is unchanged.
static void *decode_maybe_raw(const void *ptr) {
  uptr bits = (uptr)ptr;
  return (bits >> 63) == 0 || bits == ~(uptr)0
             ? (void *)ptr : (void *)clear_id(ptr);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_raw_strip_memcpy(void *dest, const void *src, uptr size) {
  REAL(memcpy)(decode_maybe_raw(dest), decode_maybe_raw(src), size);
  return dest;
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_raw_strip_memmove(void *dest, const void *src, uptr size) {
  REAL(memmove)(decode_maybe_raw(dest), decode_maybe_raw(src), size);
  return dest;
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_raw_strip_memset(void *dest, int value, uptr size) {
  REAL(memset)(decode_maybe_raw(dest), value, size);
  return dest;
}
#endif

// musl's architecture-specific memory primitives are assembly and therefore
// cannot be PTSan-instrumented.  Keep these three narrow boundary wrappers even
// when the rest of libc is instrumented.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memcpy(void *dest, const void *src, uptr size) {
  checkMemoryRange(dest, size, "write");
  checkMemoryRange(src, size, "read");
  REAL(memcpy)(clear_id(dest), clear_id(src), size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memmove(void *dest, const void *src, uptr size) {
  checkMemoryRange(dest, size, "write");
  checkMemoryRange(src, size, "read");
  REAL(memmove)(clear_id(dest), clear_id(src), size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memset(void *dest, int value, uptr size) {
  checkMemoryRange(dest, size, "write");
  REAL(memset)(clear_id(dest), value, size);
  return dest;
}

// Cache both objects' remaining bounds once. The bounds only ensure that PTSan
// reports before an invalid byte is read; they never change the comparison's
// result or termination point.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_memcmp(const void *left, const void *right, uptr size) {
  const uptr left_bytes = bytes_remaining(left);
  const uptr right_bytes = bytes_remaining(right);
  if (size > left_bytes) {
    report_scan_read(left, left_bytes);
  }
  if (size > right_bytes) {
    report_scan_read(right, right_bytes);
  }

  const unsigned char *raw_left = (const unsigned char *)clear_id(left);
  const unsigned char *raw_right = (const unsigned char *)clear_id(right);
  for (uptr index = 0; index < size; ++index) {
    if (raw_left[index] != raw_right[index]) {
      return (int)raw_left[index] - (int)raw_right[index];
    }
  }
  return 0;
}

// Clang can lower equality-only memcmp calls to glibc's bcmp entry point.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int __wrap_bcmp(const void *,
                                                         const void *, uptr)
    __attribute__((alias("__wrap_memcmp")));

#ifdef PTSAN_GLIBC_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___memcmpeq(const void *, const void *, uptr)
    __attribute__((alias("__wrap_memcmp")));
#endif

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int __wrap_strcmp(const char *left,
                                                           const char *right) {
  const unsigned char *raw_left = (const unsigned char *)clear_id(left);
  const unsigned char *raw_right = (const unsigned char *)clear_id(right);
  const uptr left_bytes = bytes_remaining(left);
  const uptr right_bytes = bytes_remaining(right);

  for (uptr index = 0;; ++index) {
    if (index >= left_bytes) {
      report_scan_read(left, index);
    }
    if (index >= right_bytes) {
      report_scan_read(right, index);
    }

    const unsigned char left_value = raw_left[index];
    const unsigned char right_value = raw_right[index];
    if (left_value != right_value || left_value == '\0') {
      return (int)left_value - (int)right_value;
    }
  }
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_strncmp(const char *left, const char *right, uptr size) {
  const unsigned char *raw_left = (const unsigned char *)clear_id(left);
  const unsigned char *raw_right = (const unsigned char *)clear_id(right);
  const uptr left_bytes = bytes_remaining(left);
  const uptr right_bytes = bytes_remaining(right);

  for (uptr index = 0; index < size; ++index) {
    if (index >= left_bytes) {
      report_scan_read(left, index);
    }
    if (index >= right_bytes) {
      report_scan_read(right, index);
    }

    const unsigned char left_value = raw_left[index];
    const unsigned char right_value = raw_right[index];
    if (left_value != right_value || left_value == '\0') {
      return (int)left_value - (int)right_value;
    }
  }
  return 0;
}

// These musl routines deliberately use word-at-a-time reads that may cross an
// object's logical access range. Validate the logical operation here, then
// keep those implementation reads outside PTSan's object model.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_strlen(const char *source) {
  return find_cstring_character(source, '\0');
}

using StpcpyFunction = char *(*)(char *, const char *);

static char *wrapStpcpy(StpcpyFunction function, char *dest,
                        const char *source) {
  // Check the logical copy before entering the optimized implementation.
  const uptr length = find_cstring_character(source, 0);
  checkMemoryRange(dest, length + 1, "write");
#ifdef PTSAN_GLIBC_INTERCEPTION
  return copy_id(function(clear_id(dest), clear_id(source)), dest);
#else
  // Musl's no-checks C body propagates IDs itself.
  return function(dest, source);
#endif
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_stpcpy(char *dest, const char *source) {
  return wrapStpcpy(REAL(stpcpy), dest, source);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap___stpcpy(char *dest, const char *source) {
  return wrapStpcpy(REAL(__stpcpy), dest, source);
}

static char *wrapStrchrnul(const char *source, int character) {
  const uptr offset = find_cstring_character(source, character);
  return set_id((char *)(get_addr(source) + offset), get_id(source));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strchrnul(const char *source, int character) {
  return wrapStrchrnul(source, character);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap___strchrnul(const char *source, int character) {
  return wrapStrchrnul(source, character);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr __wrap_strlcpy(char *dest,
                                                             const char *source,
                                                             uptr size) {
  // Preserve IDs in the no-checks body, including its call to checked strlen.
  const uptr source_length = find_cstring_character(source, 0);
  const uptr write_size = size < source_length + 1 ? size : source_length + 1;
  checkMemoryRange(dest, write_size, "write");
  return REAL(strlcpy)(dest, source, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memchr(const void *source, int character, uptr size) {
  const uptr offset = find_bounded_character(source, character, size);
  if (offset == size) {
    return nullptr;
  }
  return set_id((void *)(get_addr(source) + offset), get_id(source));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memccpy(void *dest, const void *source, int character, uptr size) {
  // The no-checks body may read whole words past the matching byte. It still
  // preserves the destination ID on a non-null result.
  const uptr offset = find_bounded_character(source, character, size);
  const uptr copy_size = offset == size ? size : offset + 1;
  checkMemoryRange(dest, copy_size, "write");
  return REAL(memccpy)(dest, source, character, size);
}

using StpncpyFunction = char *(*)(char *, const char *, uptr);

static char *wrapStpncpy(StpncpyFunction function, char *dest,
                         const char *source, uptr size) {
  // Read through NUL or size; padding still writes the full destination.
  // Musl propagates IDs in C, while glibc's native body needs raw arguments.
  find_bounded_character(source, '\0', size);
  checkMemoryRange(dest, size, "write");
#ifdef PTSAN_GLIBC_INTERCEPTION
  return copy_id(function(clear_id(dest), clear_id(source), size), dest);
#else
  return function(dest, source, size);
#endif
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_stpncpy(char *dest, const char *source, uptr size) {
  return wrapStpncpy(REAL(stpncpy), dest, source, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap___stpncpy(char *dest, const char *source, uptr size) {
  return wrapStpncpy(REAL(__stpncpy), dest, source, size);
}

#ifdef PTSAN_GLIBC_INTERCEPTION
// These are native assembly in glibc. Compose the existing checked primitives
// and retain the caller's allocation ID on interior-pointer results.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strcpy(char *dest, const char *source) {
  __wrap_stpcpy(dest, source);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strncpy(char *dest, const char *source, uptr size) {
  __wrap_stpncpy(dest, source, size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_mempcpy(void *dest, const void *source, uptr size) {
  __wrap_memcpy(dest, source, size);
  return copy_id((char *)clear_id(dest) + size, dest);
}

// Preserve fortify's object-size check before the shared allocation checks.
extern "C" NORETURN void __chk_fail();
static void checkFortifySize(uptr size, uptr dest_size) {
  if (size > dest_size)
    __chk_fail();
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___memcpy_chk(void *dest, const void *source, uptr size, uptr dest_size) {
  checkFortifySize(size, dest_size);
  return __wrap_memcpy(dest, source, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___memmove_chk(void *dest, const void *source, uptr size,
                     uptr dest_size) {
  checkFortifySize(size, dest_size);
  return __wrap_memmove(dest, source, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___mempcpy_chk(void *dest, const void *source, uptr size,
                     uptr dest_size) {
  checkFortifySize(size, dest_size);
  return __wrap_mempcpy(dest, source, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___memset_chk(void *dest, int value, uptr size, uptr dest_size) {
  checkFortifySize(size, dest_size);
  return __wrap_memset(dest, value, size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strcat(char *dest, const char *source) {
  const uptr length = __wrap_strlen(dest);
  __wrap_stpcpy(copy_id(clear_id(dest) + length, dest), source);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strncat(char *dest, const char *source, uptr size) {
  const uptr length = __wrap_strlen(dest);
  const uptr count = find_bounded_character(source, '\0', size);
  checkMemoryRange(dest, length + count + 1, "write");
  char *tail = clear_id(dest) + length;
  REAL(memcpy)(tail, clear_id(source), count);
  tail[count] = '\0';
  return dest;
}

// glibc's span scanners read four bytes at a time past a logical match.
// Validate the set once, then reuse the bounded byte scanner for the source.
static uptr wrapStringSpan(const char *source, const char *set, bool reject) {
  const uptr length = __wrap_strlen(set);
  if (!reject && length == 0)
    return 0;
  bool table[256] = {};
  const auto *raw_set = (const unsigned char *)clear_id(set);
  for (uptr i = 0; i < length; ++i)
    table[raw_set[i]] = true;
  return find_matching_byte(source, UINT64_MAX, [&](unsigned char value) {
    return value == '\0' || table[value] == reject;
  });
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_strcspn(const char *source, const char *reject) {
  return wrapStringSpan(source, reject, true);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_strspn(const char *source, const char *accept) {
  return wrapStringSpan(source, accept, false);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strpbrk(const char *source, const char *accept) {
  const uptr offset = wrapStringSpan(source, accept, true);
  const uptr address = get_addr(source) + offset;
  if (*(const char *)address == '\0')
    return nullptr;
  return set_id((char *)address, get_id(source));
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr __wrap_strnlen(const char *source,
                                                             uptr size) {
  return find_bounded_character(source, '\0', size);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *__wrap_strchr(const char *source,
                                                             int character) {
  char *result = wrapStrchrnul(source, character);
  return (unsigned char)*clear_id(result) == (unsigned char)character ? result
                                                                      : nullptr;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strstr(const char *haystack, const char *needle) {
  const uptr needle_length = __wrap_strlen(needle);
  if (needle_length == 0) {
    return (char *)haystack;
  }
  const uptr haystack_length = __wrap_strlen(haystack);
  if (haystack_length < needle_length) {
    return nullptr;
  }
#ifdef PTSAN_GLIBC_INTERCEPTION
  // glibc's strstr IFUNC can select either native assembly or instrumented C,
  // and its assembly implementation can jump back into C. Both strings have
  // been checked above, so search their untagged bounded ranges locally.
  return copy_id(muslMemmem(clear_id(haystack), haystack_length,
                            clear_id(needle), needle_length),
                 haystack);
#else
  return REAL(strstr)(haystack, needle);
#endif
}

DECLARE_REAL(void *, memrchr, const void *source, int character, uptr size)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_memrchr(const void *source, int character, uptr size) {
  // Reverse search starts at the last byte, so the full range must be valid.
  checkMemoryRange(source, size, "read");
  return copy_id(REAL(memrchr)(clear_id(source), character, size), source);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE char *
__wrap_strrchr(const char *source, int character) {
  return (char *)__wrap_memrchr(source, character, __wrap_strlen(source) + 1);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap_rawmemchr(const void *source, int character) {
  const uptr offset = find_bounded_character(source, character, UINT64_MAX);
  return copy_id((char *)clear_id(source) + offset, source);
}

// Only get_cached_stack borrows a DTV from checked C. Retire its temporary
// metadata before the native initializer can resize or replace the allocation.
extern "C" void *ptsan_glibc_dtv_bounds(void *,
                                        uptr *) SANITIZER_WEAK_ATTRIBUTE;
static THREADLOCAL void *BorrowedDTV;
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
ptsan_glibc_borrow_dtv(void *memory) {
  CHECK(!BorrowedDTV);
  CHECK(ptsan_glibc_dtv_bounds);
  uptr size;
  void *base = ptsan_glibc_dtv_bounds(memory, &size);
  PTSanID id = ptsan_get_next_nonstack_id(base, size, FREE_TY::NONE, 1);
  BorrowedDTV = set_id(base, id);
  return set_id(memory, id);
}

DECLARE_REAL(void *, _dl_allocate_tls_init, void *, bool)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap__dl_allocate_tls_init(void *memory, bool main_thread) {
  // The initial call installs our own TLS image, overwriting TLS guards.
  if (main_thread)
    return REAL(_dl_allocate_tls_init)(memory, true);
  if (BorrowedDTV) {
    ptsan_mark_ptr_freed(BorrowedDTV, FREE_TY::NONE);
    BorrowedDTV = nullptr;
  }
  InLibcGuard guard;
  return REAL(_dl_allocate_tls_init)(clear_id(memory), main_thread);
}

// Checked loader traversal passes an encoded map to the native TLS lookup.
DECLARE_REAL(void *, _dl_tls_get_addr_soft, void *)
extern "C" uptr ptsan_glibc_tls_size(void *) SANITIZER_WEAK_ATTRIBUTE;
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap__dl_tls_get_addr_soft(void *map) {
  CHECK(ptsan_glibc_tls_size);
  const uptr size = ptsan_glibc_tls_size(map);
  void *memory = REAL(_dl_tls_get_addr_soft)(clear_id(map));
  if (!memory)
    return nullptr;
  // This static build has one TLS module. Retire its borrowed view at thread
  // exit, including when glibc retains the underlying stack in its cache.
  if (!GlibcTLS)
    GlibcTLS = set_id(
        memory, ptsan_get_next_nonstack_id(memory, size, FREE_TY::NONE, 1));
  CHECK_EQ(get_addr(GlibcTLS), (uptr)memory);
  CHECK_EQ(ptsan_bounds[get_id(GlibcTLS)].span, size);
  return GlibcTLS;
}

// dl-tls.o remains native. Its DTV allocations and frees must keep the
// runtime's raw allocator representation, including after process startup.
DECLARE_REAL(void *, _dl_allocate_tls, void *)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap__dl_allocate_tls(void *memory) {
  InLibcGuard guard;
  return REAL(_dl_allocate_tls)(clear_id(memory));
}
DECLARE_REAL(void, _dl_deallocate_tls, void *, bool)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void
__wrap__dl_deallocate_tls(void *memory, bool free_memory) {
  InLibcGuard guard;
  REAL(_dl_deallocate_tls)(clear_id(memory), free_memory);
}

static int glibcThreadStart(void *arg) {
  // Enable LAM before entering the checked glibc thread callback.
  if (ClLAM)
    ptsan_enable_lam_u48();
  auto *thread = (PTSanThread *)arg;
  SetCurrentThread(thread);
  PTSanThread::InitTLS();
  if (ClStrictMode)
    uselocale(LC_GLOBAL_LOCALE);
  // glibc's start_thread normally exits through the shared SYS_exit handler.
  const int result = thread->ThreadStartC11();
  FinishInstrumentedLibcThread();
  return result;
}

DECLARE_REAL(int, __clone_internal, struct clone_args *, int (*)(void *),
             void *)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___clone_internal(struct clone_args *args, int (*callback)(void *),
                        void *arg) {
  checkMemoryRange(args, sizeof(*args), "read");
  struct clone_args raw = *clear_id(args);
  const uptr pthread_flags = CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SYSVSEM |
                             CLONE_SIGHAND | CLONE_THREAD | CLONE_SETTLS |
                             CLONE_PARENT_SETTID | CLONE_CHILD_CLEARTID;
  CHECK_EQ(raw.flags, pthread_flags);
  checkMemoryRange((void *)raw.stack, raw.stack_size, "write");
  checkMemoryRange((void *)raw.parent_tid, sizeof(int), "write");
  checkMemoryRange((void *)raw.child_tid, sizeof(int), "write");
  int *tagged_child_tid = (int *)raw.child_tid;
  raw.stack = (uptr)clear_id((void *)raw.stack);
  raw.parent_tid = (uptr)clear_id((void *)raw.parent_tid);
  raw.child_tid = (uptr)clear_id((void *)raw.child_tid);
  raw.pidfd = (uptr)clear_id((void *)raw.pidfd);
  // x86-64's native TLS access uses the TCB pointers at FS:0 and FS:16.
  // glibc initialized these from pd, which may point into a tagged user stack.
  struct TCBHead {
    void *tcb, *dtv, *self;
  };
  auto *tcb = (TCBHead *)raw.tls;
  checkMemoryRange(tcb, sizeof(*tcb), "write");
  tcb = clear_id(tcb);
  tcb->tcb = clear_id(tcb->tcb);
  tcb->self = clear_id(tcb->self);
  raw.tls = (uptr)tcb;
  const uptr selfOffset = (uptr)&GlibcSelf - (uptr)__builtin_thread_pointer();
  *(void **)((uptr)tcb + selfOffset) = arg;
  auto *thread =
      PTSanThread::Create(reinterpret_cast<thread_callback_t>(callback), arg);
  thread->ClearChildTidID = get_id(tagged_child_tid);
  int result = REAL(__clone_internal)(&raw, glibcThreadStart, thread);
  if (result < 0)
    thread->Release();
  return result;
}

// libgcc lazily allocates its frame index here, after CRT registration.
// Keep only that native allocation scope raw; unwinding later calls back into
// instrumented glibc and application cleanup handlers.
DECLARE_REAL(const void *, _Unwind_Find_FDE, const void *, void *)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE const void *
__wrap__Unwind_Find_FDE(const void *pc, void *bases) {
  checkMemoryRange(bases, 3 * sizeof(void *), "write");
  InLibcGuard guard;
  return REAL(_Unwind_Find_FDE)(pc, clear_id(bases));
}

// Public glibc longjmp keeps the environment tagged through C cleanup and
// signal-mask restoration. Check the full saved environment, then decode only
// at the machine-state restore boundary (including its fortified variant).
DECLARE_REAL(NORETURN void, __longjmp, jmp_buf, int)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap___longjmp(jmp_buf environment, int value) {
  wrapLongjmp(REAL(__longjmp), environment, value);
}
DECLARE_REAL(NORETURN void, ____longjmp_chk, jmp_buf, int)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap_____longjmp_chk(jmp_buf environment, int value) {
  wrapLongjmp(REAL(____longjmp_chk), environment, value);
}

// Cancellation uses a smaller private buffer. Its native restore reads only
// the machine registers, not the full public jmp_buf or saved signal mask.
DECLARE_REAL(NORETURN void, __longjmp_cancel, __jmp_buf, int)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap___longjmp_cancel(__jmp_buf environment, int value) {
  checkMemoryRange(environment, sizeof(__jmp_buf), "read");
  REAL(__longjmp_cancel)(clear_id(environment), value);
}

// Locale objects contain tagged table pointers. Keep conversion in glibc's
// instrumented C functions instead of passing that object to native assembly.
extern "C" int REAL(tolower)(int) asm("tolower");
extern "C" int REAL(tolower_l)(int, locale_t) asm("tolower_l");
static int compareCase(const char *left, const char *right, uptr size,
                       locale_t locale) {
  const uptr left_bytes = bytes_remaining(left);
  const uptr right_bytes = bytes_remaining(right);
  for (uptr i = 0; i < size; ++i) {
    if (i == left_bytes)
      report_scan_read(left, i);
    if (i == right_bytes)
      report_scan_read(right, i);
    const unsigned char a = clear_id(left)[i], b = clear_id(right)[i];
    const int lower_a = locale ? REAL(tolower_l)(a, locale) : REAL(tolower)(a);
    const int lower_b = locale ? REAL(tolower_l)(b, locale) : REAL(tolower)(b);
    if (lower_a != lower_b || a == 0)
      return lower_a - lower_b;
  }
  return 0;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_strcasecmp(const char *left, const char *right) {
  return compareCase(left, right, UINT64_MAX, nullptr);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_strncasecmp(const char *left, const char *right, uptr size) {
  return compareCase(left, right, size, nullptr);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_strcasecmp_l(const char *left, const char *right, locale_t locale) {
  return compareCase(left, right, UINT64_MAX, locale);
}
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_strncasecmp_l(const char *left, const char *right, uptr size,
                     locale_t locale) {
  return compareCase(left, right, size, locale);
}

static uptr findWideCharacter(const wchar_t *source, wchar_t character) {
  return find_matching_element(source, UINT64_MAX, [=](wchar_t value) {
    return value == character || value == L'\0';
  });
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_wcslen(const wchar_t *source) {
  return findWideCharacter(source, L'\0');
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr
__wrap_wcsnlen(const wchar_t *source, uptr size) {
  return find_matching_element(
      source, size, [](wchar_t value) { return value == L'\0'; });
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcschr(const wchar_t *source, wchar_t character) {
  const uptr offset = findWideCharacter(source, character);
  const wchar_t *raw = clear_id(source) + offset;
  return *raw == character ? copy_id((wchar_t *)raw, source) : nullptr;
}

DECLARE_REAL(wchar_t *, wcsrchr, const wchar_t *, wchar_t)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcsrchr(const wchar_t *source, wchar_t character) {
  __wrap_wcslen(source);
  return copy_id(REAL(wcsrchr)(clear_id(source), character), source);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wmemchr(const wchar_t *source, wchar_t character, uptr size) {
  const uptr offset = find_matching_element(
      source, size, [=](wchar_t value) { return value == character; });
  return offset == size ? nullptr
                        : copy_id((wchar_t *)clear_id(source) + offset, source);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_wcscmp(const wchar_t *left, const wchar_t *right) {
  const uptr left_count = bytes_remaining(left) / sizeof(wchar_t);
  const uptr right_count = bytes_remaining(right) / sizeof(wchar_t);
  for (uptr i = 0;; ++i) {
    if (i == left_count)
      report_scan_read(left, i * sizeof(wchar_t), sizeof(wchar_t));
    if (i == right_count)
      report_scan_read(right, i * sizeof(wchar_t), sizeof(wchar_t));
    const wchar_t a = clear_id(left)[i], b = clear_id(right)[i];
    if (a != b)
      return a < b ? -1 : 1;
    if (a == L'\0')
      return 0;
  }
}

static uptr wideBytes(uptr count) {
  CHECK_LE(count, UINTPTR_MAX / sizeof(wchar_t));
  return count * sizeof(wchar_t);
}

#ifdef PTSAN_GLIBC_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcscpy(wchar_t *dest, const wchar_t *source) {
  const uptr length = __wrap_wcslen(source);
  __wrap_memcpy(dest, source, wideBytes(length + 1));
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcpcpy(wchar_t *dest, const wchar_t *source) {
  const uptr length = __wrap_wcslen(source);
  __wrap_memcpy(dest, source, wideBytes(length + 1));
  return copy_id(clear_id(dest) + length, dest);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcpncpy(wchar_t *dest, const wchar_t *source, uptr size) {
  const uptr length = __wrap_wcsnlen(source, size);
  checkMemoryRange(dest, wideBytes(size), "write");
  if (length)
    REAL(memcpy)(clear_id(dest), clear_id(source), wideBytes(length));
  if (length < size)
    REAL(memset)(clear_id(dest) + length, 0, wideBytes(size - length));
  return copy_id(clear_id(dest) + length, dest);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcscat(wchar_t *dest, const wchar_t *source) {
  const uptr dest_length = __wrap_wcslen(dest);
  __wrap_wcscpy(copy_id(clear_id(dest) + dest_length, dest), source);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcsncat(wchar_t *dest, const wchar_t *source, uptr size) {
  const uptr dest_length = __wrap_wcslen(dest);
  const uptr source_length = __wrap_wcsnlen(source, size);
  checkMemoryRange(dest, wideBytes(dest_length + source_length + 1), "write");
  wchar_t *tail = clear_id(dest) + dest_length;
  if (source_length)
    REAL(memcpy)(tail, clear_id(source), wideBytes(source_length));
  tail[source_length] = L'\0';
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wcsncpy(wchar_t *dest, const wchar_t *source, uptr size) {
  __wrap_wcpncpy(dest, source, size);
  return dest;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_wcsncmp(const wchar_t *left, const wchar_t *right, uptr size) {
  const uptr left_count = bytes_remaining(left) / sizeof(wchar_t);
  const uptr right_count = bytes_remaining(right) / sizeof(wchar_t);
  for (uptr i = 0; i < size; ++i) {
    if (i == left_count)
      report_scan_read(left, i * sizeof(wchar_t), sizeof(wchar_t));
    if (i == right_count)
      report_scan_read(right, i * sizeof(wchar_t), sizeof(wchar_t));
    const wchar_t a = clear_id(left)[i], b = clear_id(right)[i];
    if (a != b || a == L'\0')
      return a > b ? 1 : (a < b ? -1 : 0);
  }
  return 0;
}
#endif

DECLARE_REAL(int, wmemcmp, const wchar_t *, const wchar_t *, uptr)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_wmemcmp(const wchar_t *left, const wchar_t *right, uptr size) {
  const uptr bytes = wideBytes(size);
  checkMemoryRange(left, bytes, "read");
  checkMemoryRange(right, bytes, "read");
  return REAL(wmemcmp)(clear_id(left), clear_id(right), size);
}

DECLARE_REAL(wchar_t *, wmemset, wchar_t *, wchar_t, uptr)
extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap_wmemset(wchar_t *dest, wchar_t value, uptr size) {
  checkMemoryRange(dest, wideBytes(size), "write");
  REAL(wmemset)(clear_id(dest), value, size);
  return dest;
}

#ifdef PTSAN_GLIBC_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE wchar_t *
__wrap___wmemset_chk(wchar_t *dest, wchar_t value, uptr size, uptr dest_size) {
  checkFortifySize(size, dest_size);
  return __wrap_wmemset(dest, value, size);
}
#endif

// glibc's floating-point conversion uses native GMP limb operations. Its
// x86-64 ABI uses unsigned-long limbs and a positive signed-long count.
static uptr mpnBytes(sptr count) {
  CHECK_GT(count, 0);
  CHECK_LE((uptr)count, UINTPTR_MAX / sizeof(uptr));
  return count * sizeof(uptr);
}

template <typename Function, typename Scalar>
static uptr wrapMpn(Function function, uptr *dest, const uptr *source,
                    sptr count, Scalar value) {
  const uptr size = mpnBytes(count);
  checkMemoryRange(dest, size, "write");
  checkMemoryRange(source, size, "read");
  return function(clear_id(dest), clear_id(source), count, value);
}

#define MPN_SCALAR(name, type)                                                 \
  DECLARE_REAL(uptr, name, uptr *, const uptr *, sptr, type)                   \
  extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr __wrap_##name(                 \
      uptr *dest, const uptr *source, sptr count, type value) {                \
    return wrapMpn(REAL(name), dest, source, count, value);                    \
  }
MPN_SCALAR(__mpn_lshift, unsigned int)
MPN_SCALAR(__mpn_rshift, unsigned int)
MPN_SCALAR(__mpn_mul_1, uptr)
MPN_SCALAR(__mpn_addmul_1, uptr)
MPN_SCALAR(__mpn_submul_1, uptr)
#undef MPN_SCALAR

#define MPN_PAIR(name)                                                         \
  DECLARE_REAL(uptr, name, uptr *, const uptr *, const uptr *, sptr)           \
  extern "C" SANITIZER_INTERFACE_ATTRIBUTE uptr __wrap_##name(                 \
      uptr *dest, const uptr *left, const uptr *right, sptr count) {           \
    const uptr size = mpnBytes(count);                                         \
    checkMemoryRange(dest, size, "write");                                     \
    checkMemoryRange(left, size, "read");                                      \
    checkMemoryRange(right, size, "read");                                     \
    return REAL(name)(clear_id(dest), clear_id(left), clear_id(right), count); \
  }
MPN_PAIR(__mpn_add_n)
MPN_PAIR(__mpn_sub_n)
#undef MPN_PAIR

// Static glibc also calls these names internally; share the same boundaries.
#define STRING_ALIAS(name, target)                                             \
  extern "C" SANITIZER_INTERFACE_ATTRIBUTE __typeof(__wrap_##target)           \
      __wrap_##name __attribute__((alias("__wrap_" #target)));
STRING_ALIAS(__mempcpy, mempcpy)
STRING_ALIAS(__strncat, strncat)
STRING_ALIAS(__strnlen, strnlen)
STRING_ALIAS(__memrchr, memrchr)
STRING_ALIAS(__rawmemchr, rawmemchr)
STRING_ALIAS(index, strchr)
STRING_ALIAS(rindex, strrchr)
STRING_ALIAS(__wcslen, wcslen)
STRING_ALIAS(__wcsnlen, wcsnlen)
STRING_ALIAS(__wcschr, wcschr)
STRING_ALIAS(__wmemchr, wmemchr)
STRING_ALIAS(__wcscmp, wcscmp)
STRING_ALIAS(__wmemcmp, wmemcmp)
STRING_ALIAS(__wmemset, wmemset)
STRING_ALIAS(__wcscpy, wcscpy)
STRING_ALIAS(__wcpcpy, wcpcpy)
STRING_ALIAS(__wcpncpy, wcpncpy)
STRING_ALIAS(__wcscat, wcscat)
STRING_ALIAS(__wcsncpy, wcsncpy)
STRING_ALIAS(__strcasecmp, strcasecmp)
STRING_ALIAS(__strncasecmp, strncasecmp)
STRING_ALIAS(__strcasecmp_l, strcasecmp_l)
STRING_ALIAS(__strncasecmp_l, strncasecmp_l)
#undef STRING_ALIAS
#endif // PTSAN_GLIBC_INTERCEPTION

extern "C" SANITIZER_INTERFACE_ATTRIBUTE pid_t __wrap_vfork() {
  Report("PTSan does not support vfork process creation\n");
  internal__exit(1);
}

#ifdef PTSAN_MUSL_INTERCEPTION
extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___clone(int (*callback)(void *), void *stack, int flags, void *arg,
               ...) {
  // Pinned musl uses this exact flag set beneath pthread_create. Match it
  // exactly so a changed thread-creation contract fails closed.
  const int musl_pthread_flags = CLONE_VM | CLONE_FS | CLONE_FILES |
                                 CLONE_SIGHAND | CLONE_THREAD | CLONE_SYSVSEM |
                                 CLONE_SETTLS | CLONE_PARENT_SETTID |
                                 CLONE_CHILD_CLEARTID | CLONE_DETACHED;
  const bool is_musl_pthread = flags == musl_pthread_flags;

  // Public clone and posix_spawn may use the same restricted execution model
  // as vfork: shared memory, with the parent suspended until child exit/exec.
  const bool is_vfork_like =
      (flags & (CLONE_VM | CLONE_VFORK | CLONE_THREAD)) ==
      (CLONE_VM | CLONE_VFORK);

  if (!(flags & CLONE_VM)) {
    Report("PTSan does not support fork-like process creation\n");
    internal__exit(1);
  }
  if (!is_musl_pthread && !is_vfork_like) {
    Report("PTSan does not support this shared-memory clone mode\n");
    internal__exit(1);
  }

  void *parent_tid = nullptr;
  void *tls = nullptr;
  void *child_tid = nullptr;

  // Some internal musl callers pass only the four required arguments. Decode
  // only as far as the flags say the caller populated the optional positions.
  va_list arguments;
  va_start(arguments, arg);
  if (flags & (CLONE_CHILD_SETTID | CLONE_CHILD_CLEARTID)) {
    parent_tid = va_arg(arguments, void *);
    tls = va_arg(arguments, void *);
    child_tid = va_arg(arguments, void *);
  } else if (flags & CLONE_SETTLS) {
    parent_tid = va_arg(arguments, void *);
    tls = va_arg(arguments, void *);
  } else if (flags & (CLONE_PIDFD | CLONE_PARENT_SETTID)) {
    parent_tid = va_arg(arguments, void *);
  }
  va_end(arguments);

  // musl clone assembly stores arg on x86-64, and callback plus arg on
  // AArch64, below the aligned stack pointer.
  const uptr aligned_stack = get_addr(stack) & ~(uptr)15;
#if defined(__aarch64__)
  constexpr uptr saved_bytes = 2 * sizeof(void *);
#elif defined(__x86_64__)
  constexpr uptr saved_bytes = sizeof(void *);
#else
#error "Unsupported architecture for the PTSan musl clone boundary"
#endif
  void *argument_slot =
      set_id((void *)(aligned_stack - saved_bytes), get_id(stack));
  checkMemoryRange(argument_slot, saved_bytes, "write");

  if (flags & (CLONE_PIDFD | CLONE_PARENT_SETTID)) {
    checkMemoryRange(parent_tid, sizeof(pid_t), "write");
  }
  if (flags & (CLONE_CHILD_SETTID | CLONE_CHILD_CLEARTID)) {
    checkMemoryRange(child_tid, sizeof(pid_t), "write");
  }

  if (is_musl_pthread) {
    ptsan_musl_init_child_thread(clear_id(tls), tls);

    // Pinned musl passes its private start_args object as the clone callback
    // argument. Its first two fields are the callback and argument installed
    // by pthread_create; PTSan's wrapper supplied the thread record as the
    // latter.
    struct MuslStartArgs {
      void *Callback;
      void *Argument;
    };
    checkMemoryRange(arg, sizeof(MuslStartArgs), "read");
    const auto *start_args = (const MuslStartArgs *)clear_id(arg);
    auto *thread = (PTSanThread *)start_args->Argument;
    thread->ClearChildTidID = get_id(child_tid);
  }

  const bool track_child_tid =
      is_vfork_like && (flags & CLONE_CHILD_CLEARTID);
  PTSanThread *current_thread = nullptr;
  PTSanID saved_child_tid_id = 0;
  if (track_child_tid) {
    current_thread = GetCurrentThread();
    saved_child_tid_id = current_thread->ClearChildTidID;
    current_thread->ClearChildTidID = get_id(child_tid);
  }

  stack = clear_id(stack);
  parent_tid = clear_id(parent_tid);
  tls = clear_id(tls);
  child_tid = clear_id(child_tid);

  // arg is an opaque cookie delivered to instrumented code in the child, so
  // preserve its ID across this assembly boundary.
  const int result =
      REAL(__clone)(callback, stack, flags, arg, parent_tid, tls, child_tid);
  if (track_child_tid) {
    current_thread->ClearChildTidID = saved_child_tid_id;
  }
  return result;
}

// __copy_tls shares an uninstrumented object with musl's pre-TLS startup code.
// The startup call is local to that object; linker wrapping catches the later
// cross-object call from pthread_create. Keep the backing allocation's ID;
// __clone restores the raw ABI self slot before starting the child.
extern "C" SANITIZER_INTERFACE_ATTRIBUTE void *
__wrap___copy_tls(unsigned char *memory) {
  return copy_id(REAL(__copy_tls)(clear_id(memory)), memory);
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE NORETURN void
__wrap___unmapself(void *base, uptr size) {
  // Detached threads unmap their own stack and exit directly in assembly.
  // There is no return path on which to retire the backing allocation's ID.
  // This blocks singals permanently for this thread -- until its final exit
  FinishInstrumentedLibcThread();
  // Decode before retirement makes that ID available to another thread.
  void *raw = clear_id(base);
  ptsan_retire_mmap_if_exact_direct(base, size);
  REAL(__unmapself)(raw, size);
}

static PTSanThread *PTSanThreadInit(void *arg, bool c11) {
  ptsan_in_libc++;
  PTSanThread *thread = (PTSanThread *)arg;
  SetCurrentThread(thread);
  thread->InitTLS();
  // musl's C11 trampoline leaves application signals blocked.
  if (!c11) {
    SetSigProcMask(&thread->starting_sigset_, nullptr);
  }
  if (ClLAM) {
    ptsan_enable_lam_u48();
  }
  ptsan_in_libc--;
  return thread;
}

static void *PTSanThreadStartFunc(void *arg) {
  return PTSanThreadInit(arg, false)->ThreadStart();
}

static int PTSanThreadStartC11Func(void *arg) {
  return PTSanThreadInit(arg, true)->ThreadStartC11();
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap___pthread_create(void *thread, void *attr, void *(*callback)(void *),
                       void *arg) {
  ptsan_in_libc++;
  // pthread_create's object provides a weak, one-slot TSD array for programs
  // that do not use pthread keys. If key support is linked, its strong proxy
  // has the full array bounds. Preserve those bounds when musl installs the
  // array in the main thread during its first transition to threaded mode.
  const bool initialize_main_tsd = !ptsan_musl_is_threaded();

  // AdjustStackSize uses dl_iterate_phdr.  Its callback is part of this
  // uninstrumented runtime, while musl passes it a pointer to an instrumented
  // stack object.  PTSan's TLS is small, so musl's normal stack sizing is
  // sufficient and avoids that callback boundary.
  PTSanThread *ptsan_thread = PTSanThread::Create(callback, arg);
  if (ptsan_musl_is_c11_thread(attr)) {
    // musl casts this back to int (*)(void *) in start_c11. It also blocks
    // application signals before clone, so no additional mask is needed.
    int result = REAL(__pthread_create)(
        thread, attr,
        reinterpret_cast<void *(*)(void *)>(PTSanThreadStartC11Func),
        ptsan_thread);
    if (initialize_main_tsd && ptsan_musl_is_threaded()) {
      ptsan_musl_set_current_tsd(MainTSDProxy);
    }
    if (result != 0) {
      ptsan_thread->Release();
    }
    ptsan_in_libc--;
    return result;
  }

  // Construction immediately blocks signals in the parent, so the child starts
  // with application handlers deferred, including asynchronously sent SIGSEGV/
  // SIGBUS. Scope exit restores the parent's original mask.
  ScopedSignalBlock block;

  // Pass the pre-blocking mask to the child. PTSanThreadInit restores it after
  // installing the child's PTSan thread record and initializing tagged TLS.
  block.copySavedMask(&ptsan_thread->starting_sigset_);
  int result = REAL(__pthread_create)(thread, attr, PTSanThreadStartFunc,
                                     ptsan_thread);
  if (initialize_main_tsd && ptsan_musl_is_threaded()) {
    ptsan_musl_set_current_tsd(MainTSDProxy);
  }
  if (result != 0) {
    ptsan_thread->Release();
  }
  ptsan_in_libc--;
  return result;
}

extern "C" SANITIZER_INTERFACE_ATTRIBUTE int
__wrap_pthread_create(void *thread, void *attr, void *(*callback)(void *),
                     void *arg) {
  // pthread_create is an alias, not a call to __pthread_create. Wrap both
  // names so pthread and C11 callers share the same initialization.
  return __wrap___pthread_create(thread, attr, callback, arg);
}

#endif // PTSAN_MUSL_INTERCEPTION
