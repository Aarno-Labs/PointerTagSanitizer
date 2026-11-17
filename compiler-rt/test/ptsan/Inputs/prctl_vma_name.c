// Name VM ranges without accessing their contents or changing PTSan metadata.
#define _GNU_SOURCE
#include "ptsan_test_interface.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PR_SET_VMA
#define PR_SET_VMA 0x53564d41
#endif
#ifndef PR_SET_VMA_ANON_NAME
#define PR_SET_VMA_ANON_NAME 0
#endif

#ifdef TEST_PUBLIC_PRCTL
#define CALL_PRCTL prctl
#else
#define CALL_PRCTL(...) syscall(SYS_prctl, __VA_ARGS__)
#endif

static long name_mapping(void *address, size_t size, const char *name) {
  return CALL_PRCTL(PR_SET_VMA, (unsigned long)PR_SET_VMA_ANON_NAME,
                   (unsigned long)address, size, (unsigned long)name);
}

int main(int argc, char **argv) {
  (void)argv;
  size_t page = sysconf(_SC_PAGESIZE);
  char *mapping = mmap(NULL, 2 * page, PROT_NONE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  assert(mapping != MAP_FAILED);
  PTSanID id = get_id(mapping);
  uint64_t bound = ptsan_get_size(id);
  if (argc > 3) {
    CALL_PRCTL(PR_SET_VMA, 1UL, 0UL, 0UL, 0UL);
    return 1;
  }
  if (argc > 1) {
    char *bad = malloc(4);
    assert(bad);
    memset(bad, 'x', 4);
    if (argc > 2)
      free(bad);
    name_mapping(mapping, page, bad);
    return 1;
  }

  // A zero-length range needs no mapped pages. Probe support without passing
  // a tagged address or name, so EINVAL cannot conceal failed pointer decoding.
  int supported = name_mapping(NULL, 0, NULL) == 0;
  assert(supported || errno == EINVAL);
  const int expected = supported ? 0 : -1;
  char short_name[] = "ptsan-vma";
  assert(name_mapping(mapping, 2 * page, short_name) == expected);
  // Include a derived address, a maximum-length name, and clearing a name.
  char name[80];
  memset(name, 'x', sizeof(name));
  name[79] = 0;
  assert(name_mapping(mapping + page, page, name) == expected);
  assert(name_mapping(mapping + page, page, NULL) == expected);
  // A full 80-byte nonterminated buffer is in bounds: preserve kernel EINVAL.
  name[79] = 'x';
  assert(name_mapping(mapping, page, name) == -1 && errno == EINVAL);
  assert(name_mapping(mapping + 1, page, short_name) == -1 && errno == EINVAL);
  // VM ranges may cross object bounds; leave acceptance to the kernel.
  (void)name_mapping(mapping + page, 2 * page, NULL);
  assert(get_id(mapping) == id && ptsan_get_size(id) == bound);
  assert(mprotect(mapping, 2 * page, PROT_READ | PROT_WRITE) == 0);
  mapping[0] = 42;
  assert(mapping[0] == 42);
  assert(munmap(mapping, 2 * page) == 0);
  return 0;
}
