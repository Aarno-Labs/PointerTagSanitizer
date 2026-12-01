// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <stdlib.h>
#include <ucontext.h>

void makecontext(ucontext_t *ctx, void (*func)(void), int argc, ...) {
  if (ctx->uc_stack.ss_size != 65536 || argc != 0 || !func)
    abort();
  ((char *)ctx->uc_stack.ss_sp)[0] = 1;
}
