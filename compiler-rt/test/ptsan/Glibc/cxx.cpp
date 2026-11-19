// XFAIL: glibc-shared && glibc-strict
// The pre-CMake strict shared build also fails in this C++ lifecycle test.
// Keep it visible alongside the passing shared exception/cancellation tests.
// REQUIRES: glibc-instrumented
// RUN: %glibc_cxx %s -o %t
// RUN: %run %t


// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Exercise C++/glibc boundaries beyond the shared exception/unwind tests.
#include <atomic>
#include <cassert>
#include <cstdint>
#include <future>
#include <memory>
#include <pthread.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>

static std::atomic<int> destroyed{0};
struct ThreadLocal {
  std::string value = std::string(100, 'x');
  ~ThreadLocal() { assert(value.size() == 100); ++destroyed; }
};
static thread_local ThreadLocal local;

struct Base { virtual ~Base() = default; };
struct Other { virtual ~Other() = default; };
struct Derived : Base, Other { int value = 42; };
struct alignas(128) Aligned { int value = 17; };

static const std::string &initialized() {
  static std::string value(100, 'y');
  return value;
}

int main() {
  std::unique_ptr<Base> base(new Derived);
  assert(typeid(*base) == typeid(Derived));
  auto *other = dynamic_cast<Other *>(base.get());
  assert(other && dynamic_cast<Derived *>(other)->value == 42);
  assert(dynamic_cast<ThreadLocal *>(base.get()) == nullptr);
  auto aligned = std::make_unique<Aligned>();
  assert(reinterpret_cast<uintptr_t>(aligned.get()) % 128 == 0);
  assert(aligned->value == 17);
  auto array = std::make_unique<std::string[]>(3);
  array[2] = "hello";
  std::ostringstream stream;
  stream << array[2] << ' ' << 42;
  assert(stream.str() == "hello 42");

  std::thread first([] { assert(local.value.size() == initialized().size()); });
  std::thread second([] { assert(local.value.size() == initialized().size()); });
  first.join();
  second.join();
  assert(destroyed == 2);
  std::promise<void> worker_exited;
  auto result = std::async(std::launch::async, [&]() -> int {
    worker_exited.set_value_at_thread_exit();
    assert(local.value.size() == 100);
    throw std::runtime_error("worker exception");
  });
  try {
    result.get();
    assert(false);
  } catch (const std::runtime_error &error) {
    assert(std::string(error.what()) == "worker exception");
  }
  // The exceptional result can become ready before the thread exits.
  worker_exited.get_future().wait();
  assert(destroyed == 3);

  std::atomic<bool> ready{false};
  std::thread cancelled([&] {
    ThreadLocal guard;
    assert(local.value == guard.value);
    ready = true;
    for (;;) pthread_testcancel();
  });
  while (!ready) std::this_thread::yield();
  assert(pthread_cancel(cancelled.native_handle()) == 0);
  cancelled.join();
  // Forced unwinding runs both the automatic and thread-local destructors.
  assert(destroyed == 5);

  std::thread exited([] {
    ThreadLocal guard;
    assert(local.value == guard.value);
    pthread_exit(nullptr);
  });
  exited.join();
  assert(destroyed == 7);
}
