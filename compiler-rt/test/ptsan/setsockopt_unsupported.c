// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Known pointer-bearing options that PTSan cannot translate must fail with a
// clear diagnostic. The flat default is only for options without an audited
// exceptional layout.
//
// RUN: %clang_ptsan -O2 -o %t %s
// RUN: for api in libc syscall; do \
// RUN:   for option in 0 1 2 3 4 5 6 7; do \
// RUN:     not %run %t $api $option 2>&1 | \
// RUN:       FileCheck %s --check-prefix=SOCKET-ERROR || exit 1; \
// RUN:   done; \
// RUN: done
// RUN: %clang_ptsan_id32 -O2 -o %t.id32 %s
// RUN: for api in libc syscall; do \
// RUN:   for option in 0 1 2 3 4 5 6 7; do \
// RUN:     not %run %t.id32 $api $option 2>&1 | \
// RUN:       FileCheck %s --check-prefix=SOCKET-ERROR || exit 1; \
// RUN:   done; \
// RUN: done
//
// SOCKET-ERROR: PTSan does not support socket option level {{[0-9]+}},
// SOCKET-ERROR-SAME: option {{[0-9]+}}
// SOCKET-ERROR-SAME: because its layout contains nested or retained pointers

#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

// Keep these stable Linux UAPI values local so the test does not depend on the
// libc's kernel-header version.
enum {
  TestSolIp = 0,
  TestSolIpv6 = 41,
  TestSolRds = 276,
  TestSolXdp = 283,
  TestIptSoSetReplace = 64,
  TestIp6tSoSetReplace = 64,
  TestArptSoSetReplace = 96,
  TestEbtSoSetEntries = 128,
  TestEbtSoSetCounters = 129,
  TestRdsGetMr = 2,
  TestRdsGetMrForDest = 7,
  TestXdpUmemReg = 4,
};

struct SocketOption {
  int level;
  int option;
};

static const struct SocketOption UnsupportedOptions[] = {
    {TestSolIp, TestIptSoSetReplace},  {TestSolIpv6, TestIp6tSoSetReplace},
    {TestSolIp, TestArptSoSetReplace}, {TestSolIp, TestEbtSoSetEntries},
    {TestSolIp, TestEbtSoSetCounters}, {TestSolRds, TestRdsGetMr},
    {TestSolRds, TestRdsGetMrForDest}, {TestSolXdp, TestXdpUmemReg},
};

int main(int argc, char **argv) {
  if (argc != 3) {
    return 2;
  }

  char *end;
  unsigned long index = strtoul(argv[2], &end, 10);
  if (*end ||
      index >= sizeof(UnsupportedOptions) / sizeof(UnsupportedOptions[0])) {
    return 2;
  }

  int raw;
  if (!strcmp(argv[1], "libc")) {
    raw = 0;
  } else if (!strcmp(argv[1], "syscall")) {
    raw = 1;
  } else {
    return 2;
  }

  int value = 0;
  const struct SocketOption socket_option = UnsupportedOptions[index];
  if (raw) {
    (void)syscall(SYS_setsockopt, -1, socket_option.level, socket_option.option,
                  &value, sizeof(value), 0);
  } else {
    (void)setsockopt(-1, socket_option.level, socket_option.option, &value,
                     sizeof(value));
  }
  return 0;
}
