// DEFINE: %{compile} = %clang_ptsan_plain -O2 -fsanitize-ptsan-32-bit-ids -fsanitize-ptsan-strict-mode -S -emit-llvm %s -o -
// RUN: %{compile} --target=x86_64-linux-gnu '-DSTACK_REG="rsp"' '-DOUTPUT="=r"' | FileCheck %s
// RUN: %{compile} --target=x86_64-linux-gnu '-DSTACK_REG="rsp"' '-DOUTPUT="=&r"' | FileCheck %s
// RUN: %{compile} --target=aarch64-linux-gnu '-DSTACK_REG="sp"' '-DOUTPUT="=r"' | FileCheck %s
// RUN: %{compile} --target=aarch64-linux-gnu '-DSTACK_REG="sp"' '-DOUTPUT="=&r"' | FileCheck %s

// With no inputs, early-clobber reads the same stack pointer as a plain output.
// CHECK-LABEL: @stack_distance(
// CHECK: [[SP:%[^ ]+]] = {{.*}}call ptr asm sideeffect ""
// CHECK: [[BITS:%[^ ]+]] = ptrtoint ptr [[SP]] to i64
// CHECK: sub i64 [[BITS]],
__UINTPTR_TYPE__ stack_distance(void *base) {
  register void *sp asm(STACK_REG);
  asm volatile("" : OUTPUT(sp));
  return (__UINTPTR_TYPE__)sp - (__UINTPTR_TYPE__)base;
}
