// REQUIRES: glibc-instrumented
// RUN: %glibc_cc %s -o %t
// RUN: %run %t

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <stdlib.h>
#include <ucontext.h>

static void child(void) {}

int main(void) {
  ucontext_t *ctx = malloc(sizeof(*ctx));
  char *stack = malloc(65536);
  if (!ctx || !stack)
    return 2;
  if (getcontext(ctx) != 0)
    return 3;

  ctx->uc_stack.ss_sp = stack;
  ctx->uc_stack.ss_size = 65536;
  ctx->uc_stack.ss_flags = 0;
  ctx->uc_link = NULL;
  makecontext(ctx, child, 0);

  free(stack);
  free(ctx);
  return 0;
}
