// REQUIRES: glibc-shared
// RUN: %glibc_cc -O1 %s -o %t
// RUN: not %run %t mremap 2>&1 | FileCheck %s --check-prefix=MREMAP
// RUN: not %run %t mprotect 2>&1 | FileCheck %s --check-prefix=MPROTECT
// RUN: not %run %t pkey_mprotect 2>&1 | FileCheck %s --check-prefix=PKEY
// RUN: not %run %t munmap 2>&1 | FileCheck %s --check-prefix=MUNMAP
// RUN: not %run %t mmap 2>&1 | FileCheck %s --check-prefix=MMAP
// MREMAP: PTSan rejected unsupported mremap before syscall
// MPROTECT: PTSan rejected unsupported mprotect before syscall
// PKEY: PTSan rejected unsupported pkey_mprotect before syscall
// MUNMAP: PTSan rejected unsupported munmap before syscall
// MMAP: PTSan rejected unsupported MAP_FIXED before syscall

#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  const char *message = strerror(EINVAL);
  PTSanID id = get_id(message);
  if (!id || id == ptsan_default_id()) {
    return 2;
  }
  size_t page_size = (size_t)sysconf(_SC_PAGESIZE);
  // Keep the ID: strict ID32 cannot decode an already raw address.
  uintptr_t page = (uintptr_t)message & ~(uintptr_t)(page_size - 1);
  if (!strcmp(argv[1], "mremap")) {
    return mremap((void *)page, 2 * page_size, page_size, 0) == MAP_FAILED;
  }
  if (!strcmp(argv[1], "mprotect")) {
    return mprotect((char *)page + 1, page_size, PROT_READ | PROT_WRITE);
  }
  if (!strcmp(argv[1], "pkey_mprotect")) {
    return syscall(SYS_pkey_mprotect, (char *)page + 1, page_size,
                   PROT_READ | PROT_WRITE, -1);
  }
  if (!strcmp(argv[1], "munmap")) {
    return munmap((char *)page + 1, page_size);
  }
  if (!strcmp(argv[1], "mmap")) {
    return mmap((void *)page, page_size, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED;
  }
  return 3;
}
