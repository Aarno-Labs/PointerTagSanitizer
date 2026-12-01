// REQUIRES: glibc-instrumented
// RUN: %glibc_cxx %s -o %t
// RUN: %run %t

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

struct Item {
  Item();
};

static int attempts;

Item::Item() {
  if (++attempts == 1)
    throw 1;
}

static Item &get_item() {
  static Item item;
  return item;
}

int main() {
  try {
    get_item();
    return 2;
  } catch (int) {
  }
  get_item();
  return attempts == 2 ? 0 : 3;
}
