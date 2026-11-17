// dlsym_rtld_next_test.c

// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: %clang_ptsan -g -O2 -o %exe %s
// RUN: ./%exe > out.txt
// RUN: cat out.txt | FileCheck %s
// RUN: %if x86_64-target-arch %{ %clang_ptsan -g -O2 -mllvm -ptsan-sign-extend-id16 -o %exe %s %}
// RUN: %if x86_64-target-arch %{ ./%exe > out.txt && cat out.txt | FileCheck %s %}


// CHECK: dlsym error: ./a.out: undefined symbol: ompt_start_tool
// CHECK: No next ompt_start_tool found

#define _GNU_SOURCE
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <threads.h>

extern thread_local int ptsan_in_libc;

__attribute__((noinline))
static void *do_lookup(void) {
  dlerror();

  void *p = dlsym(RTLD_NEXT, "ompt_start_tool");

  const char *e = dlerror();
  if (e) {
    printf("dlsym error: %s\n", e);
  } else {
    printf("dlsym returned %p\n", p);
  }
  return p;
}

__attribute__((noinline))
__attribute__((weak))
void *ompt_start_tool(unsigned int omp_version, const char *runtime_version) {
  (void)omp_version;
  (void)runtime_version;

  // This is the exact pattern from libomp.
  void *next = do_lookup();
  if (next) {
    printf("Found next ompt_start_tool at %p\n", next);
  } else {
    printf("No next ompt_start_tool found\n");
  }
  return NULL;
}

__attribute__((noinline))
int main(int argc, char **argv) {
  (void)ompt_start_tool(0, "test");
  // The same conditional sentinel also feeds a comparison. Strip placement
  // must preserve RTLD_NEXT both inside the loop and when hoisted out of it.
  for (volatile int i = 0; i < 2; ++i) {
    void *handle = i == argc - 1 ? RTLD_NEXT : RTLD_DEFAULT;
    assert(handle != argv);
    assert(dlsym(handle, "puts"));
  }
  return 0;
}
