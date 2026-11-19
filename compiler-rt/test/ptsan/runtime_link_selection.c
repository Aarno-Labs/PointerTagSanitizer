// RUN: %clang_ptsan_plain -### %s 2>&1 | FileCheck %s --check-prefix=DEFAULT --implicit-check-not='libclang_rt.ptsan_{{.*}}.a'
// RUN: %clang_ptsan_plain -fsanitize-ptsan-runtime-validate -### %s 2>&1 | FileCheck %s --check-prefix=VALIDATE
// RUN: %clang_ptsan_plain --target=x86_64-unknown-linux-gnu -mllvm -ptsan-lam -### %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %clang_ptsan_plain --target=x86_64-unknown-linux-gnu -mllvm -ptsan-lam -fsanitize-ptsan-runtime-validate -### %s 2>&1 | FileCheck %s --check-prefix=VALIDATE
// RUN: %clang_raw -target x86_64-unknown-linux-gnu -fsanitize=ptsan -fsyntax-only %s
// RUN: %clang_raw -target aarch64-unknown-linux-gnu -fsanitize=ptsan -fsyntax-only %s
// RUN: not %clang_raw -target aarch64_be-unknown-linux-gnu -fsanitize=ptsan -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=UNSUPPORTED-PTSAN
// RUN: not %clang_raw -target x86_64-linux-android -fsanitize=ptsan -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=UNSUPPORTED-LIBC
// UNSUPPORTED-LIBC: unsupported option '-fsanitize=ptsan' for target 'x86_64-unknown-linux-android'
// RUN: not %clang_raw -target aarch64-none-elf -fsanitize=ptsan -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=UNSUPPORTED-BAREMETAL
// RUN: not %clang_raw -target aarch64-unknown-linux-gnu -fsanitize=ptsan -mllvm -ptsan-lam -O2 -S -emit-llvm %s -o /dev/null 2>&1 | FileCheck %s --check-prefix=UNSUPPORTED-LAM

// DEFAULT: libclang_rt.ptsan.a
// VALIDATE: libclang_rt.ptsan_validate.a
// UNSUPPORTED-PTSAN: unsupported option '-fsanitize=ptsan' for target 'aarch64_be-unknown-linux-gnu'
// UNSUPPORTED-BAREMETAL: unsupported option '-fsanitize=ptsan' for target 'aarch64-unknown-none-elf'
// UNSUPPORTED-LAM: PTSan LAM mode requires an x86-64 target

int main(void) { return 0; }
