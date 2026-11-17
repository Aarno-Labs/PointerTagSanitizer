// REQUIRES: glibc-static
// RUN: %glibc_cc -fno-builtin %s -o %t.o
// RUN: %glibc_link %t.o -o %t %glibc_libs
// RUN: %run %t


// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int compare(const void *a, const void *b) {
  return (*(const int *)a > *(const int *)b) - (*(const int *)a < *(const int *)b);
}

int main(void) {
  assert(strcmp(strerror(EINVAL), "Invalid argument") == 0);
  assert(strcmp(strerrordesc_np(EINVAL), "Invalid argument") == 0);
  assert(strcmp(strsignal(SIGTERM), "Terminated") == 0);

  FILE *file = tmpfile();
  assert(file);
  assert(fprintf(file, "%s %d\n", "abc", 42) == 7);
  rewind(file);
  char text[8];
  int value;
  assert(fscanf(file, "%7s %d", text, &value) == 2);
  assert(strcmp(text, "abc") == 0 && value == 42);
  rewind(file);
  char *line = NULL;
  size_t capacity = 0;
  assert(getline(&line, &capacity, file) == 7);
  assert(strcmp(line, "abc 42\n") == 0);
  free(line);
  assert(fclose(file) == 0);

  int values[] = {4, 1, 3, 2}, key = 3;
  qsort(values, 4, sizeof(*values), compare);
  assert(values[0] == 1 && values[3] == 4);
  assert(bsearch(&key, values, 4, sizeof(*values), compare) == values + 2);

  assert(setenv("PTSAN_GLIBC_PROBE", "value", 1) == 0);
  assert(strcmp(getenv("PTSAN_GLIBC_PROBE"), "value") == 0);
  assert(unsetenv("PTSAN_GLIBC_PROBE") == 0);
  assert(getenv("PTSAN_GLIBC_PROBE") == NULL);

  DIR *directory = opendir(".");
  assert(directory);
  struct dirent *entry = readdir(directory);
  assert(entry && entry->d_name[0]);
  assert(closedir(directory) == 0);
  return 0;
}
