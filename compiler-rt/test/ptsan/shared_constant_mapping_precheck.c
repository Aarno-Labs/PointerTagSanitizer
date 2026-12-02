// RUN: %clang_ptsan_plain -O1 %s -o %t
// RUN: not %run %t mremap 2>&1 | FileCheck %s --check-prefix=MREMAP
// RUN: not %run %t mremap-fixed 2>&1 | FileCheck %s --check-prefix=MREMAP
// RUN: not %run %t shmat-remap 2>&1 | FileCheck %s --check-prefix=SHMAT
// RUN: not %run %t mprotect 2>&1 | FileCheck %s --check-prefix=MPROTECT
// RUN: not %run %t munmap 2>&1 | FileCheck %s --check-prefix=MUNMAP
// RUN: not %run %t mmap 2>&1 | FileCheck %s --check-prefix=MMAP
// RUN: %clang_ptsan_id32_plain -O1 %s -o %t.id32
// RUN: not %run %t.id32 mremap 2>&1 | FileCheck %s --check-prefix=MREMAP
// RUN: not %run %t.id32 mremap-fixed 2>&1 | FileCheck %s --check-prefix=MREMAP
// RUN: not %run %t.id32 shmat-remap 2>&1 | FileCheck %s --check-prefix=SHMAT
// RUN: not %run %t.id32 mprotect 2>&1 | FileCheck %s --check-prefix=MPROTECT
// RUN: not %run %t.id32 munmap 2>&1 | FileCheck %s --check-prefix=MUNMAP
// RUN: not %run %t.id32 mmap 2>&1 | FileCheck %s --check-prefix=MMAP
// MREMAP: PTSan rejected unsupported mremap before syscall
// SHMAT: PTSan does not support SHM_REMAP attachments
// MPROTECT: PTSan rejected unsupported mprotect before syscall
// MUNMAP: PTSan rejected unsupported munmap before syscall
// MMAP: PTSan rejected unsupported MAP_FIXED before syscall

#define _GNU_SOURCE
#include "Inputs/ptsan_test_interface.h"
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <unistd.h>

static const char ConstantData[] = "shared constant";

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  PTSanID id = get_id(ConstantData);
  if (!id || id == ptsan_default_id()) {
    return 2;
  }
  size_t page_size = (size_t)sysconf(_SC_PAGESIZE);
  uintptr_t page = ptsan_get_address(ConstantData) &
                   ~(uintptr_t)(page_size - 1);
  if (!strcmp(argv[1], "mremap")) {
    return mremap((void *)page, 2 * page_size, page_size, 0) == MAP_FAILED;
  }
  if (!strcmp(argv[1], "mremap-fixed")) {
    void *source = mmap(0, page_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (source == MAP_FAILED) {
      return 4;
    }
    void *raw_source = (void *)(uintptr_t)ptsan_get_address(source);
    return mremap(raw_source, page_size, page_size,
                   MREMAP_MAYMOVE | MREMAP_FIXED, (void *)page) == MAP_FAILED;
  }
  if (!strcmp(argv[1], "shmat-remap")) {
    return shmat(-1, (void *)page, SHM_REMAP) == (void *)-1;
  }
  if (!strcmp(argv[1], "mprotect")) {
    return mprotect((char *)page + 1, page_size, PROT_READ | PROT_WRITE);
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
