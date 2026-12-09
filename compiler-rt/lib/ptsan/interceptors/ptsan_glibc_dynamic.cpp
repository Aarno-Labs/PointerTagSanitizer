//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// Experimental startup-only shared glibc bridge. Reuse the instrumented-libc
// runtime and boundary bodies; the public entries use sanitizer interposition.
// This currently initializes exactly the executable and libc, not arbitrary
// shared objects. Compile natively with the same encoding as those images.
#include "ptsan.h"
#include "ptsan_interceptors.h"
#include "ptsan_ptr_utils.h"
#include "ptsan_thread.h"
#include "sanitizer_common/sanitizer_dense_map.h"
#include "sanitizer_common/sanitizer_placement_new.h"
#include <dlfcn.h>
#include <link.h>
#include <locale.h>
#include <malloc.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <sys/time.h>
using namespace __ptsan;
extern "C" void ptsan_glibc_initialize_globals(void (*)(int),
                                               const dl_phdr_info *);
extern "C" void __ptsan_finish_instrumented_libc_init();
static void *ptsan_dynamic_tag(void *base, size_t size) {
  return set_id(base, ptsan_get_next_global_id(base, size));
}
// Keep explicit metadata symbol references in native code: compiling them as
// ordinary C globals would create a second proxy for the same loader object.
extern "C" void *RtldProxy asm("_rtld_global.ptsan.ptr");
extern "C" void *RtldReadOnlyProxy asm("_rtld_global_ro.ptsan.ptr");
using LinkMapTable = DenseMap<void *, void *>;
static LinkMapTable *LinkMaps;
extern "C" void *ptsan_dynamic_loader_globals(void *rtld, size_t rtld_size,
                                              void *ro, size_t ro_size) {
  // Construct the table before registration and keep it live through teardown.
  alignas(LinkMapTable) static char storage[sizeof(LinkMapTable)];
  LinkMaps = new (storage) LinkMapTable();
  RtldProxy = ptsan_dynamic_tag(rtld, rtld_size);
  RtldReadOnlyProxy = ptsan_dynamic_tag(ro, ro_size);
  return RtldProxy;
}
extern "C" void ptsan_dynamic_register_link_map(void *map, size_t size) {
  LinkMaps->insert({map, ptsan_dynamic_tag(map, size)});
}
// Startup maps have process lifetime. Their native aliases stay with the
// loader, while checked libc uses the registered pointers.
extern "C" void *ptsan_dynamic_link_map(void *map) {
  if (auto *entry = LinkMaps->find(map))
    return entry->second;
  return map;
}
struct clone_args;
static int (*native_clone)(clone_args *, int (*)(void *), void *);
extern "C" int __real___clone_internal(clone_args *args,
                                       int (*callback)(void *), void *arg) {
  return native_clone(args, callback, arg);
}
using NativeCancel = long (*)(volatile int *, long, long, long, long, long,
                              long, long);
static NativeCancel native_cancel;
extern "C" long __real___syscall_cancel_arch(volatile void *cancel, long nr,
                                             long a, long b, long c, long d,
                                             long e, long f) {
  return native_cancel((volatile int *)cancel, nr, a, b, c, d, e, f);
}
static void initializeNativeFunctions(void *(*lookup)(const char *));
extern "C" void ptsan_dynamic_initialize(void (*libc_globals)(int),
                                         void *(*lookup)(const char *),
                                         decltype(native_clone) clone,
                                         NativeCancel cancel,
                                         const dl_phdr_info *libc_info) {
  native_clone = clone;
  native_cancel = cancel;
  initializeNativeFunctions(lookup);
  // Global initialization creates pointers that the checked libc will use.
  if (ClLAM)
    ptsan_enable_lam_u48();
  ptsan_glibc_initialize_globals(libc_globals, libc_info);
  PTSanThread::InitTLS();
  __ptsan_init();
  uselocale(LC_GLOBAL_LOCALE);
  __ptsan_finish_instrumented_libc_init();
}

// The loader installed these addresses before PTSan initialization. Record
// the IDs recovered by the checked libc startup path.
extern "C" void ptsan_dynamic_set_kernel_pointers(void *clear_child_tid,
                                                   void *robust_list) {
  RememberKernelPointer(clear_child_tid);
  RememberKernelPointer(robust_list);
}

extern "C" char **ptsan_glibc_copy_arguments(int, char **, char **, char ***);
static char **NativeArgv;
extern "C" void ptsan_dynamic_arguments(int argc, char **argv, char **envp,
                                        char ***checked_argv,
                                        char ***checked_envp) {
  NativeArgv = ptsan_glibc_copy_arguments(argc, argv, envp, checked_envp);
  *checked_argv =
      (char **)ptsan_dynamic_tag(NativeArgv, (argc + 1) * sizeof(char *));
}
extern "C" char **ptsan_dynamic_main_argv() { return NativeArgv; }

extern "C" void *__libc_malloc(size_t);
extern "C" void *__libc_calloc(size_t, size_t);
extern "C" void *__libc_realloc(void *, size_t);
extern "C" void __libc_free(void *);
extern "C" void *__real_malloc(size_t n) { return __libc_malloc(n); }
extern "C" void *__real_calloc(size_t n, size_t s) {
  return __libc_calloc(n, s);
}
extern "C" void *__real_realloc(void *p, size_t n) {
  return __libc_realloc(p, n);
}
extern "C" void __real_free(void *p) { __libc_free(p); }

// Reuse the existing checked bodies for public dynamic calls. memcpy/memmove/
// memset keep their native symbols for backend-generated libcalls.
#define PTSAN_ARGUMENTS(...) __VA_ARGS__
#define CHECKED(ret, name, parameters, arguments)                              \
  extern "C" ret __wrap_##name parameters;                                     \
  INTERCEPTOR(ret, name, PTSAN_ARGUMENTS parameters) {                         \
    return __wrap_##name arguments;                                            \
  }
CHECKED(void *, malloc, (size_t n), (n))
CHECKED(void *, calloc, (size_t n, size_t s), (n, s))
CHECKED(void *, realloc, (void *p, size_t n), (p, n))
CHECKED(void, free, (void *p), (p))
CHECKED(void *, aligned_alloc, (size_t a, size_t n), (a, n))
CHECKED(void *, memalign, (size_t a, size_t n), (a, n))
CHECKED(int, posix_memalign, (void **p, size_t a, size_t n), (p, a, n))
CHECKED(int, pthread_spin_init, (pthread_spinlock_t *p, int s), (p, s))
CHECKED(int, pthread_spin_lock, (pthread_spinlock_t *p), (p))
CHECKED(int, pthread_spin_trylock, (pthread_spinlock_t *p), (p))
CHECKED(int, pthread_spin_unlock, (pthread_spinlock_t *p), (p))
CHECKED(void *, mmap,
        (void *p, size_t n, int prot, int flags, int fd, long off),
        (p, n, prot, flags, fd, off))
CHECKED(void *, mmap64,
        (void *p, size_t n, int prot, int flags, int fd, long off),
        (p, n, prot, flags, fd, off))
CHECKED(int, munmap, (void *p, size_t n), (p, n))
CHECKED(void *, mremap, (void *p, size_t old_n, size_t new_n, int flags, ...),
        (p, old_n, new_n, flags))
CHECKED(long, syscall, (long n, long a, long b, long c, long d, long e, long f),
        (n, a, b, c, d, e, f))
CHECKED(void *, _dl_allocate_tls, (void *p), (p))
CHECKED(void *, _dl_allocate_tls_init, (void *p, bool main), (p, main))
CHECKED(void, _dl_deallocate_tls, (void *p, bool free_memory), (p, free_memory))
CHECKED(size_t, malloc_usable_size, (void *p), (p))
CHECKED(size_t, strlen, (const char *p), (p))
CHECKED(size_t, strnlen, (const char *p, size_t n), (p, n))
CHECKED(int, strcmp, (const char *a, const char *b), (a, b))
CHECKED(int, strncmp, (const char *a, const char *b, size_t n), (a, b, n))
CHECKED(int, memcmp, (const void *a, const void *b, size_t n), (a, b, n))
CHECKED(int, bcmp, (const void *a, const void *b, size_t n), (a, b, n))
CHECKED(void *, memchr, (const void *p, int c, size_t n), (p, c, n))
CHECKED(void *, memrchr, (const void *p, int c, size_t n), (p, c, n))
CHECKED(void *, rawmemchr, (const void *p, int c), (p, c))
CHECKED(char *, strchr, (const char *p, int c), (p, c))
CHECKED(char *, strstr, (const char *h, const char *n), (h, n))
CHECKED(char *, strchrnul, (const char *p, int c), (p, c))
CHECKED(char *, index, (const char *p, int c), (p, c))
CHECKED(char *, rindex, (const char *p, int c), (p, c))
CHECKED(char *, strrchr, (const char *p, int c), (p, c))
CHECKED(char *, strcpy, (char *d, const char *s), (d, s))
CHECKED(char *, strncpy, (char *d, const char *s, size_t n), (d, s, n))
CHECKED(char *, stpcpy, (char *d, const char *s), (d, s))
CHECKED(char *, stpncpy, (char *d, const char *s, size_t n), (d, s, n))
CHECKED(char *, strcat, (char *d, const char *s), (d, s))
CHECKED(char *, strncat, (char *d, const char *s, size_t n), (d, s, n))
CHECKED(size_t, strcspn, (const char *s, const char *set), (s, set))
CHECKED(size_t, strspn, (const char *s, const char *set), (s, set))
CHECKED(char *, strpbrk, (const char *s, const char *set), (s, set))
CHECKED(void *, mempcpy, (void *d, const void *s, size_t n), (d, s, n))
CHECKED(size_t, wcslen, (const wchar_t *p), (p))
CHECKED(size_t, wcsnlen, (const wchar_t *p, size_t n), (p, n))
CHECKED(wchar_t *, wcschr, (const wchar_t *p, wchar_t c), (p, c))
CHECKED(wchar_t *, wcsrchr, (const wchar_t *p, wchar_t c), (p, c))
CHECKED(wchar_t *, wmemchr, (const wchar_t *p, wchar_t c, size_t n), (p, c, n))
CHECKED(int, wcscmp, (const wchar_t *a, const wchar_t *b), (a, b))
CHECKED(int, wmemcmp, (const wchar_t *a, const wchar_t *b, size_t n), (a, b, n))
CHECKED(wchar_t *, wmemset, (wchar_t * p, wchar_t c, size_t n), (p, c, n))
CHECKED(wchar_t *, __wmemset_chk,
        (wchar_t * p, wchar_t c, size_t n, size_t d), (p, c, n, d))
CHECKED(wchar_t *, wcscpy, (wchar_t *d, const wchar_t *s), (d, s))
CHECKED(wchar_t *, wcpcpy, (wchar_t *d, const wchar_t *s), (d, s))
CHECKED(wchar_t *, wcpncpy, (wchar_t *d, const wchar_t *s, size_t n),
        (d, s, n))
CHECKED(wchar_t *, wcscat, (wchar_t *d, const wchar_t *s), (d, s))
CHECKED(wchar_t *, wcsncat, (wchar_t *d, const wchar_t *s, size_t n),
        (d, s, n))
CHECKED(wchar_t *, wcsncpy, (wchar_t *d, const wchar_t *s, size_t n),
        (d, s, n))
CHECKED(int, wcsncmp, (const wchar_t *a, const wchar_t *b, size_t n), (a, b, n))
CHECKED(int, strcasecmp, (const char *a, const char *b), (a, b))
CHECKED(int, strncasecmp, (const char *a, const char *b, size_t n), (a, b, n))
CHECKED(int, strcasecmp_l, (const char *a, const char *b, locale_t l),
        (a, b, l))
CHECKED(int, strncasecmp_l,
        (const char *a, const char *b, size_t n, locale_t l), (a, b, n, l))
#undef CHECKED
#undef PTSAN_ARGUMENTS

// Eagerly resolve the native backends before checked startup can call them.
// The __real_* entry points are the ABI used by the shared static wrapper
// bodies.
#define NATIVE_FUNCTIONS(M)                                                    \
  M(int, _dl_find_object, (void *pc, struct dl_find_object *out), (pc, out))   \
  M(void *, _dl_allocate_tls, (void *p), (p))                                  \
  M(void *, _dl_allocate_tls_init, (void *p, bool main), (p, main))            \
  M(void, _dl_deallocate_tls, (void *p, bool free_memory), (p, free_memory))   \
  M(size_t, malloc_usable_size, (void *p), (p))                                \
  M(void *, aligned_alloc, (size_t a, size_t n), (a, n))                       \
  M(void *, memalign, (size_t a, size_t n), (a, n))                            \
  M(int, posix_memalign, (void **p, size_t a, size_t n), (p, a, n))            \
  M(int, pthread_spin_init, (pthread_spinlock_t *p, int s), (p, s))            \
  M(int, pthread_spin_lock, (pthread_spinlock_t *p), (p))                      \
  M(int, pthread_spin_trylock, (pthread_spinlock_t *p), (p))                   \
  M(int, pthread_spin_unlock, (pthread_spinlock_t *p), (p))                    \
  M(wchar_t *, wcsrchr, (const wchar_t *p, wchar_t c), (p, c))                 \
  M(int, wmemcmp, (const wchar_t *a, const wchar_t *b, size_t n), (a, b, n))   \
  M(wchar_t *, wmemset, (wchar_t * p, wchar_t c, size_t n), (p, c, n))         \
  M(char *, __stpcpy, (char *d, const char *s), (d, s))                        \
  M(char *, __stpncpy, (char *d, const char *s, size_t n), (d, s, n))          \
  M(void *, memrchr, (const void *p, int c, size_t n), (p, c, n))              \
  M(char *, stpcpy, (char *d, const char *s), (d, s))                          \
  M(char *, stpncpy, (char *d, const char *s, size_t n), (d, s, n))
#define NATIVE(ret, name, parameters, arguments)                               \
  static ret(*native_##name) parameters;                                       \
  extern "C" ret __real_##name parameters { return native_##name arguments; }
NATIVE_FUNCTIONS(NATIVE)
#undef NATIVE
static void initializeNativeFunctions(void *(*lookup)(const char *)) {
#define INIT(ret, name, parameters, arguments)                                 \
  native_##name = reinterpret_cast<decltype(native_##name)>(lookup(#name));    \
  CHECK(native_##name);
  NATIVE_FUNCTIONS(INIT)
#undef INIT
}
#undef NATIVE_FUNCTIONS

// The unwinder consumes native ELF addresses. Only its output buffer is an
// encoded C object; the PC and returned ELF metadata retain the loader ABI.
INTERCEPTOR(int, _dl_find_object, void *pc, struct dl_find_object *out) {
  check_range_and_report(0, out, sizeof(*out), "write");
  return native__dl_find_object(pc, clear_id(out));
}

// The shared time/gettimeofday IFUNCs can point directly into the kernel vDSO.
// Use the same checked syscall boundary as the instrumented static build.
extern "C" long __wrap_syscall(long, long, long, long, long, long, long);
INTERCEPTOR(long, time, long *result) {
  return __wrap_syscall(SYS_time, (long)result, 0, 0, 0, 0, 0);
}
INTERCEPTOR(int, gettimeofday, struct timeval *tv, void *tz) {
  return __wrap_syscall(SYS_gettimeofday, (long)tv, (long)tz, 0, 0, 0, 0);
}

// glibc exports this alias as a separate IFUNC, so it needs its own boundary.
INTERCEPTOR(int, __gettimeofday, struct timeval *tv, void *tz) {
  return __wrap_syscall(SYS_gettimeofday, (long)tv, (long)tz, 0, 0, 0, 0);
}

// Static libm uses these private spellings; the public entries are aliases.
extern "C" double ldexp(double, int);
extern "C" double __ldexp(double x, int exponent) { return ldexp(x, exponent); }
extern "C" long double frexpl(long double, int *);
extern "C" long double __frexpl(long double x, int *exponent) {
  return frexpl(x, exponent);
}
