// This file is derived from musl libc 1.2.6's src/string/memmem.c.
// Copyright (c) 2005-2020 Rich Felker, et al.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to
// deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
// sell copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "sanitizer_common/sanitizer_libc.h"

using namespace __sanitizer;

namespace __ptsan {
namespace {

static char *findTwoBytes(const u8 *haystack, uptr haystack_size,
                          const u8 *needle) {
  const u16 needle_word = needle[0] << 8 | needle[1];
  u16 haystack_word = haystack[0] << 8 | haystack[1];
  haystack += 2;
  haystack_size -= 2;
  while (haystack_size) {
    if (haystack_word == needle_word) {
      return (char *)haystack - 2;
    }
    --haystack_size;
    haystack_word = haystack_word << 8 | *haystack++;
  }
  return haystack_word == needle_word ? (char *)haystack - 2 : nullptr;
}

static char *findThreeBytes(const u8 *haystack, uptr haystack_size,
                            const u8 *needle) {
  const u32 needle_word =
      (u32)needle[0] << 24 | needle[1] << 16 | needle[2] << 8;
  u32 haystack_word =
      (u32)haystack[0] << 24 | haystack[1] << 16 | haystack[2] << 8;
  haystack += 3;
  haystack_size -= 3;
  while (haystack_size) {
    if (haystack_word == needle_word) {
      return (char *)haystack - 3;
    }
    --haystack_size;
    haystack_word = (haystack_word | *haystack++) << 8;
  }
  return haystack_word == needle_word ? (char *)haystack - 3 : nullptr;
}

static char *findFourBytes(const u8 *haystack, uptr haystack_size,
                           const u8 *needle) {
  const u32 needle_word = (u32)needle[0] << 24 | needle[1] << 16 |
                          needle[2] << 8 | needle[3];
  u32 haystack_word = (u32)haystack[0] << 24 | haystack[1] << 16 |
                       haystack[2] << 8 | haystack[3];
  haystack += 4;
  haystack_size -= 4;
  while (haystack_size) {
    if (haystack_word == needle_word) {
      return (char *)haystack - 4;
    }
    --haystack_size;
    haystack_word = haystack_word << 8 | *haystack++;
  }
  return haystack_word == needle_word ? (char *)haystack - 4 : nullptr;
}

static uptr maxValue(uptr left, uptr right) {
  return left > right ? left : right;
}

static void addByte(uptr *bytes, u8 value) {
  bytes[value / (8 * sizeof(*bytes))] |=
      (uptr)1 << (value % (8 * sizeof(*bytes)));
}

static bool containsByte(const uptr *bytes, u8 value) {
  return bytes[value / (8 * sizeof(*bytes))] &
         (uptr)1 << (value % (8 * sizeof(*bytes)));
}

static char *findTwoWay(const u8 *haystack, const u8 *haystack_end,
                        const u8 *needle, uptr needle_size) {
  uptr bytes[32 / sizeof(uptr)] = {};
  uptr shift[256];
  for (uptr i = 0; i < needle_size; ++i) {
    addByte(bytes, needle[i]);
    shift[needle[i]] = i + 1;
  }

  // The maximal-suffix construction uses -1 as a position immediately before
  // the needle. Unsigned wrap makes suffix + offset name the first byte when
  // suffix is this sentinel.
  uptr left = ~(uptr)0;
  uptr right = 0;
  uptr offset = 1;
  uptr period = 1;
  while (right + offset < needle_size) {
    if (needle[left + offset] == needle[right + offset]) {
      if (offset == period) {
        right += period;
        offset = 1;
      } else {
        ++offset;
      }
    } else if (needle[left + offset] > needle[right + offset]) {
      right += offset;
      offset = 1;
      period = right - left;
    } else {
      left = right++;
      offset = period = 1;
    }
  }
  uptr maximal_suffix = left;
  const uptr first_period = period;

  left = ~(uptr)0;
  right = 0;
  offset = period = 1;
  while (right + offset < needle_size) {
    if (needle[left + offset] == needle[right + offset]) {
      if (offset == period) {
        right += period;
        offset = 1;
      } else {
        ++offset;
      }
    } else if (needle[left + offset] < needle[right + offset]) {
      right += offset;
      offset = 1;
      period = right - left;
    } else {
      left = right++;
      offset = period = 1;
    }
  }
  if (left + 1 > maximal_suffix + 1) {
    maximal_suffix = left;
  } else {
    period = first_period;
  }

  uptr periodic_memory;
  if (internal_memcmp(needle, needle + period, maximal_suffix + 1)) {
    periodic_memory = 0;
    period = maxValue(maximal_suffix, needle_size - maximal_suffix - 1) + 1;
  } else {
    periodic_memory = needle_size - period;
  }
  uptr memory = 0;

  for (;;) {
    if ((uptr)(haystack_end - haystack) < needle_size) {
      return nullptr;
    }

    if (containsByte(bytes, haystack[needle_size - 1])) {
      offset = needle_size - shift[haystack[needle_size - 1]];
      if (offset) {
        if (offset < memory) {
          offset = memory;
        }
        haystack += offset;
        memory = 0;
        continue;
      }
    } else {
      haystack += needle_size;
      memory = 0;
      continue;
    }

    for (offset = maxValue(maximal_suffix + 1, memory);
         offset < needle_size && needle[offset] == haystack[offset];
         ++offset) {
    }
    if (offset < needle_size) {
      haystack += offset - maximal_suffix;
      memory = 0;
      continue;
    }

    for (offset = maximal_suffix + 1;
         offset > memory && needle[offset - 1] == haystack[offset - 1];
         --offset) {
    }
    if (offset <= memory) {
      return (char *)haystack;
    }
    haystack += period;
    memory = periodic_memory;
  }
}

} // namespace

char *muslMemmem(const char *haystack_data, uptr haystack_size,
                 const char *needle_data, uptr needle_size) {
  const u8 *haystack = (const u8 *)haystack_data;
  const u8 *needle = (const u8 *)needle_data;
  if (!needle_size) {
    return (char *)haystack;
  }
  if (haystack_size < needle_size) {
    return nullptr;
  }

  haystack = (const u8 *)internal_memchr(haystack, needle[0], haystack_size);
  if (!haystack || needle_size == 1) {
    return (char *)haystack;
  }
  haystack_size -= haystack - (const u8 *)haystack_data;
  if (haystack_size < needle_size) {
    return nullptr;
  }
  if (needle_size == 2) {
    return findTwoBytes(haystack, haystack_size, needle);
  }
  if (needle_size == 3) {
    return findThreeBytes(haystack, haystack_size, needle);
  }
  if (needle_size == 4) {
    return findFourBytes(haystack, haystack_size, needle);
  }
  return findTwoWay(haystack, haystack + haystack_size, needle, needle_size);
}

} // namespace __ptsan
