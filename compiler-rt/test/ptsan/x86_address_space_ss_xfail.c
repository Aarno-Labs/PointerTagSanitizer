// REQUIRES: x86_64-target-arch
// XFAIL: *
// RUN: %clang_ptsan_plain -O2 -fno-crash-diagnostics -c %s -o %t.o
// RUN: %clang_ptsan_plain -O2 -fsanitize-ptsan-32-bit-ids -fno-crash-diagnostics -c %s -o %t.o

// A load from the x86 SS address space currently asserts in SCEVExpander.
typedef int __attribute__((address_space(258))) ss_int;

int read_word(ss_int *p) { return *p; }
