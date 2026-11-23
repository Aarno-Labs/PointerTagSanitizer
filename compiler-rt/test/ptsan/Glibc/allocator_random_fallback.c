// REQUIRES: glibc-strict
// RUN: %glibc_native -DLAUNCHER %s -o %t.launch
// RUN: %glibc_cc %s -o %t
// RUN: %run %t.launch %t
//
// glibc initializes the allocator's tcache key before main. An unavailable
// random word forces its clock-based fallback on every run.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#ifdef LAUNCHER
#  include <errno.h>
#  include <linux/filter.h>
#  include <linux/seccomp.h>
#  include <stddef.h>
#  include <stdint.h>
#  include <sys/prctl.h>
#  include <sys/syscall.h>
#  include <unistd.h>

int main(int argc, char **argv) {
  struct sock_filter filter[] = {
      BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
      BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_getrandom, 0, 3),
      BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
               offsetof(struct seccomp_data, args[1])),
      BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, sizeof(uintptr_t), 0, 1),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EAGAIN),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
  };
  struct sock_fprog program = {sizeof(filter) / sizeof(filter[0]), filter};
  if (argc != 2 || prctl(PR_SET_NO_NEW_PRIVS, 1UL, 0UL, 0UL, 0UL) ||
      prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program))
    return 1;
  return execv(argv[1], argv + 1);
}
#else
#  include <time.h>

int main(void) {
  struct timespec now;
  return clock_gettime(CLOCK_MONOTONIC, &now) != 0;
}
#endif
