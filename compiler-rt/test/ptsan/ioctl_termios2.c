// RUN: %clang_ptsan -O2 %s -o %t
// RUN: %run %t
// RUN: not %run %t 0 2>&1 | FileCheck %s
// RUN: not %run %t 1 2>&1 | FileCheck %s
// RUN: not %run %t 2 2>&1 | FileCheck %s
// RUN: not %run %t 3 2>&1 | FileCheck %s
// CHECK: Found bad

#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

// Linux x86-64/AArch64 TCGETS2, TCSETS2, TCSETSW2, TCSETSF2 use a flat
// 44-byte kernel buffer, not sizeof(libc's struct termios).
static const unsigned requests[] = {
    0x802c542a, 0x402c542b, 0x402c542c, 0x402c542d};

int main(int argc, char **argv) {
  uint32_t settings[11];
  if (argc > 1) {
    unsigned index = atoi(argv[1]);
    assert(index < 4);
    void *short_buffer = malloc(sizeof(settings) - 1);
    assert(short_buffer);
    // Bounds checking must precede the kernel's invalid-fd error.
    syscall(SYS_ioctl, -1, requests[index], short_buffer);
    free(short_buffer);
    return 0;
  }

  int fd = open("/dev/ptmx", O_RDWR | O_NOCTTY);
  assert(fd >= 0 && isatty(fd));
  for (unsigned i = 0; i < 4; ++i)
    assert(syscall(SYS_ioctl, fd, requests[i], settings) == 0);
#ifdef TEST_LIBC_TERMIOS
  // Public termios conversion is covered with instrumented libc. Host mode
  // has no tcsetattr interceptor, so it exercises the shared syscall directly.
  struct termios user_settings;
  assert(tcgetattr(fd, &user_settings) == 0);
  assert(tcsetattr(fd, TCSANOW, &user_settings) == 0);
  assert(tcsetattr(fd, TCSADRAIN, &user_settings) == 0);
  assert(tcsetattr(fd, TCSAFLUSH, &user_settings) == 0);
#endif
  assert(close(fd) == 0);

  fd = open("/dev/null", O_RDONLY);
  assert(fd >= 0);
  assert(isatty(fd) == 0 && errno == ENOTTY);
  assert(close(fd) == 0);
  return 0;
}
