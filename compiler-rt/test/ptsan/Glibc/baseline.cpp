// REQUIRES: glibc-baseline
// RUN: %glibc_native --driver-mode=g++ -O2 -g -pthread -fno-builtin %s -o %t
// RUN: env GLIBC_BASELINE_SMOKE=yes %run %t baseline


// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// The first baseline uses the host's static libstdc++ and libgcc unwinder.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <gnu/libc-version.h>
#include <string>
#include <thread>
#include <vector>

static_assert(__GLIBC__ == 2 && __GLIBC_MINOR__ == 43,
              "This baseline requires the glibc 2.43 headers");

static thread_local int tls_value = 17;

struct Cleanup {
  int &count;
  ~Cleanup() { ++count; }
};

static void exercise() {
  int destroyed = 0;
  try {
    Cleanup object{destroyed};
    std::vector<std::string> values{"glibc", "baseline"};
    assert(values[0] + " " + values[1] == "glibc baseline");
    throw 42;
  } catch (int value) {
    assert(value == 42 && destroyed == 1);
  }
}

int main() {
  assert(std::strcmp(gnu_get_libc_version(), "2.43") == 0);
  exercise();
  std::thread worker([] {
    assert(tls_value == 17);
    tls_value = 29;
    exercise();
  });
  worker.join();
  assert(tls_value == 17);
  std::puts("glibc 2.43: static C++ containers, exceptions, thread, TLS: PASS");
}
