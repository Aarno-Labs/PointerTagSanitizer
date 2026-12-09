// REQUIRES: glibc-shared
// Put enough instrumented libraries ahead of libc to fill all 16 range slots
// if startup follows load order. Each copy has its own read-only segments.
// RUN: mkdir -p %t.libs
// RUN: %glibc_cc -fPIC -x c -c /dev/null -o %t.o
// RUN: %glibc_clang -shared -nostdlib %t.o -o %t.so
// RUN: /bin/sh -ec 'for i in $(seq 16); do cp %t.so %t.libs/lib$i.so; done'
// RUN: %glibc_cc %s -Wl,--push-state,--no-as-needed %t.libs/lib*.so -Wl,--pop-state -o %t
// RUN: %run %t

#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <string.h>

int main(void) {
  // Each pair of strings should share its own image's read-only segment ID.
  PTSanID app_id = get_id("first application string");
  assert(app_id && app_id != ptsan_default_id());
  assert(app_id == get_id("second application string"));
  const char *invalid = strerror(EINVAL);
  const char *no_memory = strerror(ENOMEM);
  assert(invalid != no_memory);
  PTSanID id = get_id(invalid);
  assert(id && id != ptsan_default_id());
  assert(id == get_id(no_memory));
  assert(id != app_id);
  return 0;
}
