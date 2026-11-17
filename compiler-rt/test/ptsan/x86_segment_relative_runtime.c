// REQUIRES: x86_64-target-arch
// RUN: split-file %s %t.dir
// RUN: %clang_raw -O2 -c %t.dir/native.c -o %t.native.o
// RUN: %clang_ptsan -O2 %t.dir/main.c %S/x86_segment_relative.c %t.native.o -o %t
// RUN: %run %t
// RUN: not %run %t bad 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: %clang_ptsan_id32 -O2 %t.dir/main.c %S/x86_segment_relative.c %t.native.o -o %t.id32
// RUN: %run %t.id32
// RUN: not %run %t.id32 bad 2>&1 | FileCheck %s --check-prefix=BAD

// Exercise actual FS accesses using offsets to storage in the current thread.
// Pointer values stored there keep their IDs, so a subsequent ordinary
// dereference must still detect a one-past-the-allocation pointer.
// BAD: Found bad POINT access

//--- native.c
static _Thread_local int scalar;
static _Thread_local int *pointer;

long native_scalar_offset(void) {
  return (unsigned long)&scalar - (unsigned long)__builtin_thread_pointer();
}

long native_pointer_offset(void) {
  return (unsigned long)&pointer - (unsigned long)__builtin_thread_pointer();
}

//--- main.c
#include <assert.h>
#include <stdlib.h>

typedef int __attribute__((address_space(257))) fs_int;
typedef int * __attribute__((address_space(257))) fs_pointer;
long native_scalar_offset(void);
long native_pointer_offset(void);
int fs_load(fs_int *p);
void fs_store(fs_int *p, int value);
void fs_store_pointer(fs_pointer *slot, int *value);
int fs_load_pointer(fs_pointer *slot);

int main(int argc, char **argv) {
  fs_int *scalar = (fs_int *)native_scalar_offset();
  fs_store(scalar, 42);
  assert(fs_load(scalar) == 42);

  int *value = malloc(sizeof(*value));
  assert(value);
  *value = 73;
  fs_pointer *slot = (fs_pointer *)native_pointer_offset();
  fs_store_pointer(slot, argc > 1 ? value + 1 : value);
  assert(fs_load_pointer(slot) == 73);
  free(value);
  return 0;
}
