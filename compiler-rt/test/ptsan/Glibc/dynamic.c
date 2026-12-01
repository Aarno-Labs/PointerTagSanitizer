// REQUIRES: glibc-shared
// RUN: %glibc_cc %s -o %t
// RUN: llvm-readelf -l -d %t | FileCheck %s --check-prefix=ELF --implicit-check-not=libresolv.so --implicit-check-not=libgcc_s.so
// RUN: env PTSAN_PROBE=present %run %t good | FileCheck %s --check-prefix=GOOD
// RUN: env PTSAN_PROBE=present %run %t stdio | FileCheck %s --check-prefix=STDIO
// RUN: env PTSAN_PROBE=present %run %t process | FileCheck %s --check-prefix=PROCESS
// RUN: not env PTSAN_PROBE=present %run %t bad 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: %if glibc-strict %{ not env PTSAN_PROBE=present %run %t raw 2>&1 | FileCheck %s --check-prefix=BAD %}
// RUN: %if !glibc-strict %{ env PTSAN_PROBE=present %run %t raw | FileCheck %s --check-prefix=GOOD %}
// RUN: not env PTSAN_PROBE=present %run %t heap 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: %if !glibc-lam %{ not env PTSAN_PROBE=present %run %t use-after-free 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BAD %}
// RUN: not env PTSAN_PROBE=present %run %t formatted-bad 2>&1 | FileCheck %s --check-prefix=BAD

// ELF: Requesting program interpreter: {{.*}}/glibc-{{(id32-)?(non)?strict(-lam)?}}-shared/libc/lib/ld-linux-x86-64.so.2
// ELF: (NEEDED){{.*}}[libc.so.6]
// GOOD: dynamic-glibc-ok
// PROCESS: dynamic-glibc-ok
// STDIO: dynamic-glibc-ok
// STDIO-NEXT: stdio-ok
// STDIO-NEXT: number=42 word=checked float=1.25
// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include <arpa/nameser.h>
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile int value = 17;
static _Thread_local int tls_value = 23;
static char message[] = "dynamic-glibc-ok\n";
static int constructed;
static int finished;
__attribute__((constructor)) static void before(void) {
  constructed = 1;
  ++tls_value;
}
static void on_exit_test(void) { finished = 1; }
__attribute__((destructor)) static void after(void) {
  if (!finished || value != 18 || tls_value != 25)
    _exit(90);
}
extern unsigned long ptsan_get_address(const void *);
int main(int argc, char **argv, char **envp) {
  if (!constructed || argc < 1 || !argv[0][0] || argv[argc] || ++value != 18 ||
      ++tls_value != 25)
    return 1;
  char mode = argc > 1 ? argv[1][0] : 'g';
  if (mode == 'b') {
    volatile int offset = sizeof(message);
    return message[offset];
  }
  int found = 0;
  for (char **p = envp; *p; ++p)
    if ((*p)[0] == 'P' && (*p)[1] == 'T' && (*p)[2] == 'S')
      found = 1;
  if (!found)
    return 2;
  if (strrchr(message, '-') != message + 13)
    return 3;
  char copy[sizeof(message)];
  memcpy(copy, message, sizeof(message));
  if (copy[0] != 'd' || copy[sizeof(message) - 1] != 0)
    return 4;
  pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_t *p = &mutex;
  if (mode == 'r')
    p = (void *)ptsan_get_address(p);
  unsigned char packet[4];
  ns_put32(0x12345678, packet);
  if (ns_get32(packet) != 0x12345678 || pthread_atfork(NULL, NULL, NULL) ||
      pthread_mutex_lock(p) || pthread_mutex_unlock(p)) {
    return 5;
  }
  char *heap = calloc(8, 1);
  if (!heap || heap[7])
    return 8;
  heap[0] = 42;
  heap = realloc(heap, 32);
  if (!heap || heap[0] != 42)
    return 9;
  heap[31] = 43;
  if (mode == 'h') {
    volatile int offset = 32;
    return heap[offset];
  }
  free(heap);
  if (mode == 'u')
    return *(volatile char *)heap;
  if (atexit(on_exit_test))
    return 6;
  if (write(1, message, sizeof(message) - 1) != sizeof(message) - 1)
    return 7;
  if (mode == 'p') {
    pid_t child = fork();
    if (child == 0)
      _exit(tls_value != 25);
    int status;
    if (child < 0 || waitpid(child, &status, 0) != child || status != 0)
      return 14;
  }
  if (mode == 'f') {
    char unterminated[4] = {'b', 'a', 'd', '!'};
    return printf("%s:%d\n", unterminated, 1);
  }
  if (mode == 'd') {
    // Software tagging forwards an encoded filename to the native loader,
    // whose _dl_name_match_p/strcmp currently faults on that ID. LAM permits
    // loading, but a late instrumented object has no initialized metadata.
    // Keep the marker to identify an earlier crash.
    if (argc != 3 || write(1, "dlopen-start\n", 13) != 13)
      return 13;
    void *handle = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!handle)
      return 12;
    int (*late_value)(void) = dlsym(handle, "late_value");
    return late_value && late_value() == 37 ? 0 : 19;
  }
  if (mode == 's') {
    // glibc generates these pointer tables through separate assembly rules.
    if (strcmp(strerror(EINVAL), "Invalid argument") ||
        strcmp(strsignal(SIGTERM), "Terminated"))
      return 18;
    // Static libm and shared libc must agree on errno and its TLS metadata.
    volatile double input = -1000.0;
    errno = 0;
    if (exp(input) != 0.0 || errno != ERANGE)
      return 15;
    char *mapping = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapping == MAP_FAILED)
      return 16;
    mapping[4095] = 42;
    if (mapping[4095] != 42 || munmap(mapping, 4096))
      return 17;

    char *env = getenv("PTSAN_PROBE");
    if (!env || env[0] != 'p')
      return 10;
    if (puts("stdio-ok") < 0 ||
        printf("number=%d word=%s float=%.2f\n", 42, "checked", 1.25) < 0)
      return 11;
  }
  return 0;
}
