// REQUIRES: ptsan-instrumented-musl
// RUN: split-file %s %t
// RUN: %ptsanxx_musl_strict -c %t/library.cpp -o %t/library.o
// RUN: llvm-ar rcs %t/libtls.a %t/library.o
// RUN: %ptsanxx_musl_strict %t/main.cpp %t/libtls.a -o %t/id16
// RUN: %run %t/id16
// RUN: %ptsanxx_musl_id32_strict -c %t/library.cpp -o %t/library.id32.o
// RUN: llvm-ar rcs %t/libtls.id32.a %t/library.id32.o
// RUN: %ptsanxx_musl_id32_strict %t/main.cpp %t/libtls.id32.a -o %t/id32
// RUN: %run %t/id32

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// musl links the library into the executable and runs its TLS destructor at
// thread exit without a loader link_map.

//--- library.cpp
static int destroyed;

struct Tracker {
  int value = 17;
  ~Tracker() { ++destroyed; }
};

static thread_local Tracker tracker;

extern "C" int touch_tls() { return tracker.value; }
extern "C" int destroyed_count() { return destroyed; }

//--- main.cpp
#include <pthread.h>

extern "C" int touch_tls();
extern "C" int destroyed_count();

static void *worker(void *) {
  return (void *)(long)(touch_tls() != 17);
}

int main() {
  pthread_t thread;
  void *result;
  if (pthread_create(&thread, nullptr, worker, nullptr) != 0)
    return 2;
  if (pthread_join(thread, &result) != 0)
    return 3;
  return result != nullptr || destroyed_count() != 1;
}
