// REQUIRES: glibc-instrumented
// RUN: %glibc_cc -fno-builtin -O2 %s -o %t
// RUN: %run %t good
// RUN: env GLIBC_TUNABLES=glibc.cpu.hwcaps=-Fast_Unaligned_Load %run %t good
// RUN: env GLIBC_TUNABLES=glibc.cpu.hwcaps=Fast_Unaligned_Load %run %t good
// RUN: not %run %t bad-haystack 2>&1 | FileCheck %s --check-prefix=BAD
// RUN: not %run %t bad-needle 2>&1 | FileCheck %s --check-prefix=BAD
// BAD: Found bad

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "ptsan_test_interface.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static char *volatile result;

static void check_match(const char *haystack_text, const char *needle_text,
                        ptrdiff_t expected_offset) {
  char *haystack = strdup(haystack_text);
  char *needle = strdup(needle_text);
  assert(haystack && needle);
  result = strstr(haystack, needle);
  if (expected_offset < 0) {
    assert(result == NULL);
  } else {
    assert(result == haystack + expected_offset);
    assert(get_id(result) == get_id(haystack));
  }
  free(needle);
  free(haystack);
}

int main(int argc, char **argv) {
  if (argc != 2)
    return 2;

  if (strcmp(argv[1], "bad-haystack") == 0) {
    char *haystack = malloc(3);
    assert(haystack);
    memcpy(haystack, "abc", 3);
    result = strstr(haystack, "z");
    return 0;
  }
  if (strcmp(argv[1], "bad-needle") == 0) {
    char *needle = malloc(2);
    assert(needle);
    memcpy(needle, "ab", 2);
    result = strstr("abc", needle);
    return 0;
  }
  if (strcmp(argv[1], "good") != 0)
    return 2;

  char *haystack = strdup("xaabcx");
  char *needle = strdup("abc");
  assert(haystack && needle);
  result = strstr(haystack + 1, needle);
  assert(result == haystack + 2 && get_id(result) == get_id(haystack));
  result = strstr(haystack, "zzz");
  assert(result == NULL);
  result = strstr(haystack + 3, "");
  assert(result == haystack + 3 && get_id(result) == get_id(haystack));
  free(needle);
  free(haystack);

  check_match("abcdef", "c", 2);
  check_match("zabz", "ab", 1);
  check_match("zabcz", "abc", 1);
  check_match("zabcdz", "abcd", 1);
  check_match("prefix-needle-suffix", "needle", 7);
  check_match("xxxxababababacyyyy", "ababac", 8);
  check_match("aaaaaaaaaaaaaaaa", "aaaaab", -1);
  check_match("short", "long needle", -1);
  return 0;
}
