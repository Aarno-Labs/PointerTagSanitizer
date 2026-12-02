// REQUIRES: glibc-shared
// RUN: %glibc_cc %s -o %t
// RUN: %run %t

#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <string.h>

// These distinct constant strings reside in libc's read-only load segment.
int main(void) {
  const char *invalid = strerror(EINVAL);
  const char *no_memory = strerror(ENOMEM);
  assert(invalid != no_memory);
  PTSanID id = get_id(invalid);
  assert(id && id != ptsan_default_id());
  assert(id == get_id(no_memory));
  return 0;
}
