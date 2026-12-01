// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// PTSan enumerates Linux's finite prctl operation set. Scalar operations pass
// unchanged, and pointer operations use their documented slots.
//
// RUN: %clang_ptsan -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t %s
// RUN: %run %t good
// RUN: %run %t tid
// RUN: %run %t mm-libc
// RUN: %run %t mm-syscall
// RUN: for api in libc syscall; do \
// RUN:   for layout in int name auxv cookie shadow cfi tid dispatch \
// RUN:       mmsize mmauxv mmmap mmmapauxv; do \
// RUN:     not %run %t bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t unknown-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN %s || exit 1; \
// RUN:   not %run %t unknown-mm-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN-MM %s || exit 1; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -Wall -Wextra -Werror \
// RUN:   -mllvm -ptsan-abort-on-error -o %t.id32 %s
// RUN: %run %t.id32 good
// RUN: %run %t.id32 tid
// RUN: %run %t.id32 mm-libc
// RUN: %run %t.id32 mm-syscall
// RUN: for api in libc syscall; do \
// RUN:   for layout in int name auxv cookie shadow cfi tid dispatch \
// RUN:       mmsize mmauxv mmmap mmmapauxv; do \
// RUN:     not %run %t.id32 bad-$api-$layout 2>&1 | \
// RUN:       FileCheck --check-prefix=BAD %s || exit 1; \
// RUN:   done; \
// RUN:   not %run %t.id32 unknown-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN %s || exit 1; \
// RUN:   not %run %t.id32 unknown-mm-$api 2>&1 | \
// RUN:     FileCheck --check-prefix=UNKNOWN-MM %s || exit 1; \
// RUN: done
//
// BAD: Found bad
// UNKNOWN: PTSan does not support prctl operation
// UNKNOWN-MM: PTSan does not support PR_SET_MM operation

#define _GNU_SOURCE

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PR_SET_SYSCALL_USER_DISPATCH
#define PR_SET_SYSCALL_USER_DISPATCH 59
#endif
#ifndef PR_SYS_DISPATCH_EXCLUSIVE_ON
#define PR_SYS_DISPATCH_EXCLUSIVE_ON 1
#endif
#ifndef PR_SYS_DISPATCH_OFF
#define PR_SYS_DISPATCH_OFF 0
#endif
#ifndef SYSCALL_DISPATCH_FILTER_ALLOW
#define SYSCALL_DISPATCH_FILTER_ALLOW 0
#endif
#ifndef PR_SCHED_CORE
#define PR_SCHED_CORE 62
#define PR_SCHED_CORE_GET 0
#endif
#ifndef PR_GET_AUXV
#define PR_GET_AUXV 0x41555856
#endif
#ifndef PR_RISCV_SET_ICACHE_FLUSH_CTX
#define PR_RISCV_SET_ICACHE_FLUSH_CTX 71
#endif
#ifndef PR_PPC_GET_DEXCR
#define PR_PPC_GET_DEXCR 72
#define PR_PPC_SET_DEXCR 73
#endif
#ifndef PR_GET_SHADOW_STACK_STATUS
#define PR_GET_SHADOW_STACK_STATUS 74
#define PR_SET_SHADOW_STACK_STATUS 75
#define PR_LOCK_SHADOW_STACK_STATUS 76
#endif
#ifndef PR_TIMER_CREATE_RESTORE_IDS
#define PR_TIMER_CREATE_RESTORE_IDS 77
#define PR_TIMER_CREATE_RESTORE_IDS_GET 2
#endif
#ifndef PR_FUTEX_HASH
#define PR_FUTEX_HASH 78
#define PR_FUTEX_HASH_GET_SLOTS 2
#endif
#ifndef PR_RSEQ_SLICE_EXTENSION
#define PR_RSEQ_SLICE_EXTENSION 79
#define PR_RSEQ_SLICE_EXTENSION_GET 1
#endif
#ifndef PR_GET_CFI
#define PR_GET_CFI 80
#define PR_SET_CFI 81
#define PR_CFI_BRANCH_LANDING_PADS 0
#endif

enum { TestUnknownOperation = 0x7fffffff };

static long call_prctl(int raw, int operation, unsigned long argument2,
                       unsigned long argument3, unsigned long argument4,
                       unsigned long argument5) {
  if (raw) {
    return syscall(SYS_prctl, operation, argument2, argument3, argument4,
                   argument5, 0UL);
  }
  return prctl(operation, argument2, argument3, argument4, argument5);
}

static int test_good_api(int raw) {
  char original_name[16];
  if (call_prctl(raw, PR_GET_NAME, (unsigned long)original_name, 0, 0, 0)) {
    return 1;
  }
  char new_name[] = "ptsan-prctl";
  if (call_prctl(raw, PR_SET_NAME, (unsigned long)new_name, 0, 0, 0)) {
    return 2;
  }
  char returned_name[16];
  if (call_prctl(raw, PR_GET_NAME, (unsigned long)returned_name, 0, 0, 0) ||
      strcmp(returned_name, new_name)) {
    return 3;
  }
  if (call_prctl(raw, PR_SET_NAME, (unsigned long)original_name, 0, 0, 0)) {
    return 4;
  }

  int parent_signal = 0;
  if (call_prctl(raw, PR_GET_PDEATHSIG, (unsigned long)&parent_signal, 0, 0,
                 0)) {
    return 5;
  }

  unsigned char auxiliary[4096];
  (void)call_prctl(raw, PR_GET_AUXV, (unsigned long)auxiliary,
                   sizeof(auxiliary), 0, 0);

  uint64_t cookie = 0;
  (void)call_prctl(raw, PR_SCHED_CORE, PR_SCHED_CORE_GET, 0, 0,
                   (unsigned long)&cookie);

  unsigned long status = 0;
  (void)call_prctl(raw, PR_GET_SHADOW_STACK_STATUS, (unsigned long)&status, 0,
                   0, 0);
  (void)call_prctl(raw, PR_GET_CFI, PR_CFI_BRANCH_LANDING_PADS,
                   (unsigned long)&status, 0, 0);

  (void)call_prctl(raw, PR_RISCV_SET_ICACHE_FLUSH_CTX, 0, 0, 0, 0);
  (void)call_prctl(raw, PR_PPC_GET_DEXCR, 0, 0, 0, 0);
  (void)call_prctl(raw, PR_PPC_SET_DEXCR, 0, 0, 0, 0);
  (void)call_prctl(raw, PR_SET_SHADOW_STACK_STATUS, 0, 0, 0, 0);
  (void)call_prctl(raw, PR_LOCK_SHADOW_STACK_STATUS, 0, 0, 0, 0);
  (void)call_prctl(raw, PR_TIMER_CREATE_RESTORE_IDS,
                   PR_TIMER_CREATE_RESTORE_IDS_GET, 0, 0, 0);
  (void)call_prctl(raw, PR_FUTEX_HASH, PR_FUTEX_HASH_GET_SLOTS, 0, 0, 0);
  (void)call_prctl(raw, PR_RSEQ_SLICE_EXTENSION,
                   PR_RSEQ_SLICE_EXTENSION_GET, 0, 0, 0);
  (void)call_prctl(raw, PR_SET_CFI, PR_CFI_BRANCH_LANDING_PADS, 0, 0, 0);

  static const unsigned long mm_address_operations[] = {
      PR_SET_MM_START_CODE,  PR_SET_MM_END_CODE,  PR_SET_MM_START_DATA,
      PR_SET_MM_END_DATA,    PR_SET_MM_START_STACK,
      PR_SET_MM_START_BRK,   PR_SET_MM_BRK,       PR_SET_MM_ARG_START,
      PR_SET_MM_ARG_END,     PR_SET_MM_ENV_START, PR_SET_MM_ENV_END,
  };
  for (size_t index = 0;
       index != sizeof(mm_address_operations) / sizeof(*mm_address_operations);
       ++index) {
    (void)call_prctl(raw, PR_SET_MM, mm_address_operations[index], 0, 0, 0);
  }
  (void)call_prctl(raw, PR_SET_MM, PR_SET_MM_EXE_FILE, (unsigned long)-1, 0,
                   0);

  char dispatch_selector = SYSCALL_DISPATCH_FILTER_ALLOW;
  errno = 0;
  long dispatch = call_prctl(raw, PR_SET_SYSCALL_USER_DISPATCH,
                             PR_SYS_DISPATCH_EXCLUSIVE_ON, 0, 0,
                             (unsigned long)&dispatch_selector);
  if (dispatch == 0) {
    if (call_prctl(raw, PR_SET_SYSCALL_USER_DISPATCH, PR_SYS_DISPATCH_OFF, 0,
                   0, 0)) {
      return 6;
    }
  } else if (errno != EINVAL && errno != ENOSYS) {
    return 7;
  }
  return 0;
}

static int test_good(void) {
  for (int raw = 0; raw != 2; ++raw) {
    const int result = test_good_api(raw);
    if (result != 0) {
      return result;
    }
  }
  return 0;
}

static int test_tid(void) {
  int tid_word = 17;
  if (syscall(SYS_set_tid_address, &tid_word, 0L, 0L, 0L, 0L, 0L) < 0) {
    return 1;
  }
  for (int raw = 0; raw != 2; ++raw) {
    int *returned = NULL;
    if (call_prctl(raw, PR_GET_TID_ADDRESS, (unsigned long)&returned, 0, 0,
                   0) ||
        returned != &tid_word || *returned != tid_word) {
      return 2;
    }
  }

  if (syscall(SYS_set_tid_address, NULL, 0L, 0L, 0L, 0L, 0L) < 0) {
    return 3;
  }
  for (int raw = 0; raw != 2; ++raw) {
    int *returned = &tid_word;
    if (call_prctl(raw, PR_GET_TID_ADDRESS, (unsigned long)&returned, 0, 0,
                   0) ||
        returned != NULL) {
      return 4;
    }
  }
  return 0;
}

static int test_mm(int raw) {
  unsigned int map_size = 0;
  errno = 0;
  if (call_prctl(raw, PR_SET_MM, PR_SET_MM_MAP_SIZE,
                 (unsigned long)&map_size, 0, 0) != 0) {
    return errno == EINVAL ? 0 : 1;
  }
  if (map_size != sizeof(struct prctl_mm_map)) {
    return 2;
  }

  unsigned char *addresses = malloc(64);
  if (!addresses) {
    return 3;
  }
  uint64_t auxiliary[2] = {0, 0};
  struct prctl_mm_map map;
  memset(&map, 0, sizeof(map));
  map.start_code = (uintptr_t)(addresses + 0);
  map.end_code = (uintptr_t)(addresses + 1);
  map.start_data = (uintptr_t)(addresses + 2);
  map.end_data = (uintptr_t)(addresses + 3);
  map.start_brk = (uintptr_t)(addresses + 4);
  map.brk = (uintptr_t)(addresses + 5);
  map.start_stack = (uintptr_t)(addresses + 6);
  map.arg_start = (uintptr_t)(addresses + 7);
  map.arg_end = (uintptr_t)(addresses + 8);
  map.env_start = (uintptr_t)(addresses + 9);
  map.env_end = (uintptr_t)(addresses + 10);
  map.auxv = (void *)auxiliary;
  map.auxv_size = sizeof(auxiliary);
  map.exe_fd = (uint32_t)-1;

  if (call_prctl(raw, PR_SET_MM, PR_SET_MM_MAP, (unsigned long)&map,
                 sizeof(map), 0) != 0) {
    return 4;
  }
  return 0;
}

static int test_bad(int raw, const char *layout) {
  int operation;
  unsigned long argument2 = 0;
  unsigned long argument3 = 0;
  unsigned long argument4 = 0;
  unsigned long argument5 = 0;
  size_t size;

  if (!strcmp(layout, "mmmapauxv")) {
    const size_t auxiliary_size = sizeof(uint64_t);
    void *allocation = malloc(auxiliary_size - 1);
    if (!allocation) {
      return 1;
    }
    struct prctl_mm_map map;
    memset(&map, 0, sizeof(map));
    map.auxv = allocation;
    map.auxv_size = auxiliary_size;
    map.exe_fd = (uint32_t)-1;
    (void)call_prctl(raw, PR_SET_MM, PR_SET_MM_MAP, (unsigned long)&map,
                     sizeof(map), 0);
    free(allocation);
    return 0;
  }

  if (!strcmp(layout, "int")) {
    operation = PR_GET_PDEATHSIG;
    size = sizeof(int);
  } else if (!strcmp(layout, "name")) {
    operation = PR_GET_NAME;
    size = 16;
  } else if (!strcmp(layout, "auxv")) {
    operation = PR_GET_AUXV;
    size = sizeof(unsigned long);
    argument3 = size;
  } else if (!strcmp(layout, "cookie")) {
    operation = PR_SCHED_CORE;
    size = sizeof(uint64_t);
    argument2 = PR_SCHED_CORE_GET;
  } else if (!strcmp(layout, "shadow")) {
    operation = PR_GET_SHADOW_STACK_STATUS;
    size = sizeof(unsigned long);
  } else if (!strcmp(layout, "cfi")) {
    operation = PR_GET_CFI;
    size = sizeof(unsigned long);
    argument2 = PR_CFI_BRANCH_LANDING_PADS;
  } else if (!strcmp(layout, "tid")) {
    operation = PR_GET_TID_ADDRESS;
    size = sizeof(int *);
  } else if (!strcmp(layout, "dispatch")) {
    operation = PR_SET_SYSCALL_USER_DISPATCH;
    size = sizeof(char);
    argument2 = PR_SYS_DISPATCH_EXCLUSIVE_ON;
  } else if (!strcmp(layout, "mmsize")) {
    operation = PR_SET_MM;
    size = sizeof(unsigned int);
    argument2 = PR_SET_MM_MAP_SIZE;
  } else if (!strcmp(layout, "mmauxv")) {
    operation = PR_SET_MM;
    size = sizeof(uint64_t);
    argument2 = PR_SET_MM_AUXV;
    argument4 = size;
  } else if (!strcmp(layout, "mmmap")) {
    operation = PR_SET_MM;
    size = sizeof(struct prctl_mm_map);
    argument2 = PR_SET_MM_MAP;
    argument4 = size;
  } else {
    return 2;
  }

  void *allocation = malloc(size == 1 ? 1 : size - 1);
  if (!allocation) {
    return 1;
  }
  void *buffer = size == 1 ? (char *)allocation + 1 : allocation;
  if (!strcmp(layout, "cookie")) {
    argument5 = (unsigned long)buffer;
  } else if (!strcmp(layout, "cfi")) {
    argument3 = (unsigned long)buffer;
  } else if (!strcmp(layout, "dispatch")) {
    argument5 = (unsigned long)buffer;
  } else if (!strncmp(layout, "mm", 2)) {
    argument3 = (unsigned long)buffer;
  } else {
    argument2 = (unsigned long)buffer;
  }
  (void)call_prctl(raw, operation, argument2, argument3, argument4, argument5);
  free(allocation);
  return 0;
}

static int test_unknown(int raw) {
  (void)call_prctl(raw, TestUnknownOperation, 0, 0, 0, 0);
  return 0;
}

static int test_unknown_mm(int raw) {
  (void)call_prctl(raw, PR_SET_MM, TestUnknownOperation, 0, 0, 0);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  if (!strcmp(argv[1], "good")) {
    return test_good();
  }
  if (!strcmp(argv[1], "tid")) {
    return test_tid();
  }

  const int raw = strstr(argv[1], "syscall") != NULL;
  if (!strncmp(argv[1], "mm-", 3)) {
    _exit(test_mm(raw));
  }
  if (!strncmp(argv[1], "bad-", 4)) {
    const char *layout = strrchr(argv[1], '-');
    return layout ? test_bad(raw, layout + 1) : 2;
  }
  if (!strncmp(argv[1], "unknown-mm-", 11)) {
    return test_unknown_mm(raw);
  }
  if (!strncmp(argv[1], "unknown-", 8)) {
    return test_unknown(raw);
  }
  return 2;
}
