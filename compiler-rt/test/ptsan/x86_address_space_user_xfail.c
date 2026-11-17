// REQUIRES: x86_64-target-arch
// XFAIL: *
// RUN: %clang_ptsan_plain -O2 -fno-crash-diagnostics -c %s -o %t.o
// RUN: %clang_ptsan_plain -O2 -fsanitize-ptsan-32-bit-ids -fno-crash-diagnostics -c %s -o %t.o

// A load from x86 user-defined address space 1 currently asserts in SCEVExpander.
typedef int __attribute__((address_space(1))) user_int;

int read_word(user_int *p) { return *p; }
